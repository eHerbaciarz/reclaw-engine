#include "Scene.h"
#include "ActorSceneNode.h"
#include "../Actor/Components/RenderComponent.h"
#include "../Graphics2D/Image.h"
#include "../GameApp/BaseGameApp.h"

SDL2ActorSceneNode::SDL2ActorSceneNode(const uint32 actorId,
    BaseRenderComponent* pRenderComponent,
    RenderPass renderPass,
    Point position,
    int32 zCoord)
    : SceneNode(actorId, pRenderComponent, renderPass, position, zCoord)
{
    
}

SDL2ActorSceneNode::~SDL2ActorSceneNode()
{

}

void SDL2ActorSceneNode::VRender(Scene* pScene)
{
    // In Claw every actor is a rectangle which simplifies stuff A LOT. Keep this is mind
    // in case of engine transition to another project.
    ActorRenderComponent* arc = static_cast<ActorRenderComponent*>(m_pRenderComponent);
    
    shared_ptr<Image> actorImage = MakeStrongPtr(arc->GetCurrentImage());
    if (!actorImage)
    {
        LOG_WARNING("Trying to render actor without active image. ActorId: " + ToStr(m_Properties.GetActorId()));
        return;
    }

    if (!arc->IsVisible())
    {
        return;
    }

    shared_ptr<CameraNode> pCamera = pScene->GetCamera();
    if (!pCamera)
    {
        LOG_ERROR("Trying to render without active camera. ActorId: " + ToStr(m_Properties.GetActorId()));
        return;
    }

    //LOG("Rendering actorId: " + ToStr(m_Properties.GetActorId()));

    // Actor rect: Top-Left coordinates of actors rectangle and its width-height. It is up to
    // render component to provide us correct data. This just renders stuff without assuming anything.
    // Also image offset is taken into account when calculating position rect.
    // For more info go to VGetPositionRect()'s definition.
    // const SDL_Rect actorWorldRect = arc->VGetPositionRect();
    const SDL_Rect cameraRect = pCamera->GetCameraRect();
    // (the picture's own offset and the one its animation frame has)
    int32 offsetX = actorImage->GetOffsetX() + arc->GetFrameOffsetX();
    int32 offsetY = actorImage->GetOffsetY() + arc->GetFrameOffsetY();
    if (arc->IsMirrored()) offsetX = -offsetX;
    if (arc->IsInverted()) offsetY = -offsetY;
    // Interpolate between the previous and current logic-tick position so motion is
    // smooth when the display refreshes faster than the fixed logic rate.
    const Point renderPos = m_Properties.GetInterpolatedPosition(g_pApp->GetInterpolationAlpha(), g_pApp->GetLogicTick());
    SDL_Rect renderRect =
    {
        (int)renderPos.x - actorImage->GetWidth() / 2  + offsetX - cameraRect.x,
        (int)renderPos.y - actorImage->GetHeight() / 2 + offsetY - cameraRect.y,
        actorImage->GetWidth(),
        actorImage->GetHeight()
    };

    // Do not render anything which is not seen
    if (renderRect.x > cameraRect.w ||
        renderRect.y > cameraRect.h ||
        renderRect.x + renderRect.w < 0 ||
        renderRect.y + renderRect.h < 0) {
        return;
    }

    SDL_SetTextureAlphaMod(actorImage->GetTexture(), arc->GetAlpha());

    SDL_Color colorMod = arc->GetColorMod();
    SDL_SetTextureColorMod(actorImage->GetTexture(), colorMod.r, colorMod.g, colorMod.b);

    SDL_Renderer* renderer = pScene->GetRenderer();
#if defined(RECLAW_PS2) || defined(RECLAW_PSP)
    if (actorImage->DrawRope(renderer, renderRect, arc->IsMirrored())) return;
#endif
#if (defined(__PSL1GHT__) && !defined(RECLAW_PS3_GPU)) || (defined(__3DS__) && !defined(RECLAW_3DS_GPU))
    // SDL's software renderer: SDL_RenderCopyEx makes and rotates a temporary
    // copy of the picture on every call, even unflipped. A plain copy, of the
    // mirrored picture (made once) when mirrored.
    if (!arc->IsInverted())
    {
        SDL_Texture* tex = actorImage->GetTexture();
        if (arc->IsMirrored())
        {
            if (SDL_Texture* m = actorImage->GetMirroredTexture(renderer))
            {
                Uint8 a = 255, cr = 255, cg = 255, cb = 255;
                SDL_GetTextureAlphaMod(tex, &a);
                SDL_GetTextureColorMod(tex, &cr, &cg, &cb);
                SDL_SetTextureAlphaMod(m, a);
                SDL_SetTextureColorMod(m, cr, cg, cb);
                tex = m;
            }
            else tex = NULL;
        }
        if (tex)
        {
            SDL_RenderCopy(renderer, tex, NULL, &renderRect);
            return;
        }
    }
#endif
    SDL_RenderCopyEx(renderer, actorImage->GetTexture(), NULL, &renderRect, 0, NULL, 
        arc->IsMirrored() ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
}
