#include "../Graphics2D/Stereo3D.h"
#include <SDL2/SDL.h>
#include <cmath>
#include "Scene.h"
#include "TilePlaneSceneNode.h"
#include "../Actor/Components/RenderComponent.h"
#include "../Graphics2D/Image.h"
#include "../GameApp/BaseGameApp.h"

SDL2TilePlaneSceneNode::SDL2TilePlaneSceneNode(const uint32 actorId,
    BaseRenderComponent* pRenderComponent,
    RenderPass renderPass,
    Point position)
    : SceneNode(actorId, pRenderComponent, renderPass, position)
{

}

SDL2TilePlaneSceneNode::~SDL2TilePlaneSceneNode()
{

}

void SDL2TilePlaneSceneNode::VRender(Scene* pScene)
{
    TilePlaneRenderComponent* pRenderComponent = static_cast<TilePlaneRenderComponent*>(m_pRenderComponent);

    const TilePlaneProperties* pProperties = pRenderComponent->GetTilePlaneProperties();
    const TileImageList* pImageList = pRenderComponent->GetTileImageList();

    // Options > Graphics > "No front plane" (as in CLAW.EXE)
    if (!pProperties->isDrawable || (VGetProperties()->GetRenderPass() == RenderPass_Foreground && !BaseGameApp::FrontPlane()))
    {
        return;
    }

    shared_ptr<CameraNode> camera = pScene->GetCamera();
    SDL_Renderer* renderer = pScene->GetRenderer();

    // Multiple times user variables
    int32 tilePixelWidth = pProperties->tilePixelWidth;
    int32 tilePixelHeight = pProperties->tilePixelHeight;

    const int32_t numTilesPadding = 0;

    const SDL_Rect cameraRect = camera->GetCameraRect();

    float movementRatioX = pProperties->movementPercentX / 100.0f;
    float movementRatioY = pProperties->movementPercentY / 100.0f;

    // Planes that scroll at another speed (background, front) move with the
    // middle of the view, as in CLAW.EXE: the plane's point under the middle
    // of the screen is the middle's level position times the plane's speed.
    // (It was the top-left corner's: in level 1 the front plane (125 %
    // vertically) came 60 px lower and the background (50 %) 160 px further
    // left than in the original - MK's recording 07.12; a wider or narrower
    // view keeps the same spot in the middle.) A plane that does not wrap
    // has nothing before its start.
    float parallaxCameraPosX = ((float) cameraRect.x + cameraRect.w / 2.0f) * movementRatioX - cameraRect.w / 2.0f;
    float parallaxCameraPosY = ((float) cameraRect.y + cameraRect.h / 2.0f) * movementRatioY - cameraRect.h / 2.0f;
    if (movementRatioX != 1.0f && !pProperties->isWrappedX && parallaxCameraPosX < 0.0f) parallaxCameraPosX = 0.0f;
    if (movementRatioY != 1.0f && !pProperties->isWrappedY && parallaxCameraPosY < 0.0f) parallaxCameraPosY = 0.0f;

    // (floor: the position can be negative on a wrapping plane)
    int32_t startCol = (int32_t)std::floor(parallaxCameraPosX / tilePixelWidth) - numTilesPadding;
    int32_t startRow = (int32_t)std::floor(parallaxCameraPosY / tilePixelHeight) - numTilesPadding;

    // We need to add 2 due to startCol/startRow + colTilesToRender/rowTilesToRender float->int casting
    int32_t colTilesToRender = (uint32_t)(cameraRect.w / tilePixelWidth) + 2 + numTilesPadding;
    int32_t rowTilesToRender = (uint32_t)(cameraRect.h / tilePixelHeight) + 2 + numTilesPadding;

    // Some planes (Back, Front) repeat themselves, which means they can be rendered
    // even when out of bounds
    int32_t maxTileIdxX = pProperties->tilesOnAxisX;
    int32_t maxTileIdxY = pProperties->tilesOnAxisY;
    int32_t minTileIdxX = 0;
    int32_t minTileIdxY = 0;
    // (a wrapping plane repeats on the negative side too)
    if (pProperties->isWrappedX)
    {
        maxTileIdxX = INT32_MAX;
        minTileIdxX = INT32_MIN;
    }
    if (pProperties->isWrappedY)
    {
        maxTileIdxY = INT32_MAX;
        minTileIdxY = INT32_MIN;
    }

    // 3DS 3D slider: planes behind the action plane sink into the screen
    // (the slower they scroll, the deeper), planes in front come out of it.
    float depth = 0.0f;
    if (!pProperties->isMainPlane)
    {
        if (pProperties->movementPercentX < 100) depth = 0.4f + 0.6f * (100 - pProperties->movementPercentX) / 100.0f;
        else depth = -0.4f;
    }
    const int eyeShift = Stereo3D::Offset(depth);

    int32_t row, col;
    for (row = startRow; row < (startRow + rowTilesToRender) && row <= maxTileIdxY; row++)
    {
        if (row < minTileIdxY)
        {
            continue;
        }
        const int rowTileIndex = ((row % pProperties->tilesOnAxisY) + pProperties->tilesOnAxisY) % pProperties->tilesOnAxisY;

        for (col = startCol; col < (startCol + colTilesToRender) && col <= maxTileIdxX; col++)
        {
            // Dont render anything out of bounds
            if (col < minTileIdxX)
            {
                continue;
            }
            const int colTileIndex = ((col % pProperties->tilesOnAxisX) + pProperties->tilesOnAxisX) % pProperties->tilesOnAxisX;

            Image* image = (*pImageList)[rowTileIndex * pProperties->tilesOnAxisX + colTileIndex];

            if (image && image->GetTexture() != NULL)
            {
                int32_t x = col * tilePixelWidth - parallaxCameraPosX + eyeShift;
                int32_t y = row * tilePixelHeight - parallaxCameraPosY;

                // Draw the tile at its native size, clipped to its grid cell,
                // like the original engine. Some tile images are not exactly
                // cell-sized (e.g. one pixel wider with a stray edge column);
                // stretching them into the cell made that column visible as
                // thin vertical lines (level 13 vines).
                // Source pixels can be smaller (converter) or larger (filters)
                // than the logical grid. Clip in level coordinates first.
                const int w = image->GetWidth(), h = image->GetHeight();
                int texW, texH;
                if (w <= 0 || h <= 0 || SDL_QueryTexture(image->GetTexture(), NULL, NULL, &texW, &texH) != 0)
                    continue;
                const int cellW = std::min<int32_t>(w, tilePixelWidth), cellH = std::min<int32_t>(h, tilePixelHeight);
                SDL_Rect srcRect = { 0, 0, std::max(1, cellW * texW / w), std::max(1, cellH * texH / h) };
                SDL_Rect tileRect = { x, y, cellW, cellH };

                SDL_RenderCopy(renderer, image->GetTexture(), &srcRect, &tileRect);
#ifdef OPENCLAW_STARTUP_TRACE
                extern int g_PerfTilesDrawn;
                ++g_PerfTilesDrawn;
#endif
            }
        }
    }
}
