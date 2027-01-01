#if defined(RECLAW_LOWMEM)
#include <malloc.h>
#endif
#include <set>
#include "RenderComponent.h"
#include <algorithm>
#include <cstdlib>
#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"
#include "../../Graphics2D/Image.h"

#include "../../Resource/Loaders/PidLoader.h"

#include "PositionComponent.h"

#include "../../Scene/ActorSceneNode.h"
#include "../../Scene/TilePlaneSceneNode.h"
#include "../../Scene/HUDSceneNode.h"

#include "../../Events/Events.h"
#include "../Actor.h"

#include <algorithm>
#include <cctype>

const char* ActorRenderComponent::g_Name = "ActorRenderComponent";
const char* TilePlaneRenderComponent::g_Name = "TilePlaneRenderComponent";
const char* HUDRenderComponent::g_Name = "HUDRenderComponent";

//=================================================================================================
// BaseRenderComponent Implementation
//
//=================================================================================================

bool BaseRenderComponent::VInit(TiXmlElement* pXmlData)
{
    assert(pXmlData != NULL);

    WapPal* palette = g_pApp->GetCurrentPalette();
    m_HasImagePathElements = false;
    m_AllImageDirsEmpty = true;

    for (TiXmlElement* pImagePathElem = pXmlData->FirstChildElement("ImagePath");
        pImagePathElem; pImagePathElem = pImagePathElem->NextSiblingElement("ImagePath"))
    {
        m_HasImagePathElements = true;

        if (palette == NULL)
        {
            LOG_ERROR("Attempting to create BaseRenderComponent without existing palette");
            return false;
        }

        const char* imagesPath = pImagePathElem->GetText();
        assert(imagesPath != NULL);

        // Get all files residing in given directory
        // !!! THIS ASSUMES THAT WE ONLY WANT IMAGES FROM THIS DIRECTORY. IT IGNORES ALL NESTED DIRECTORIES !!!
        // Maybe add recursive algo to libwap
        std::string imageDir = std::string(imagesPath);
        //imageDir = imageDir.substr(0, imageDir.find("*")); // Get rid of everything after '*' including '*'
        imageDir = imageDir.substr(0, imageDir.find_last_of("/")); // Get rid of filenames - get just path to the final directory
        std::vector<std::string> matchingPathNames =
            g_pApp->GetResourceCache()->GetAllFilesInDirectory(imageDir.c_str());

        // Skip if directory is empty — some level props (decorations) may have empty image directories
        if (matchingPathNames.empty())
        {
            continue;
        }

        m_AllImageDirsEmpty = false;

        // (custom levels: another level's boss or object keeps its own colours)
        WapPal* dirPalette = PidResourceLoader::GetPaletteFor(imageDir, palette);

        // Remove all images which dont conform to the given pattern
        // This affects probably only object with "DoNothing" logic
        // Compute everything in lowercase to assure compatibility with everything in the engine
        std::string imageDirLowercase(imagesPath);
        std::transform(imageDirLowercase.begin(), imageDirLowercase.end(), imageDirLowercase.begin(), (int(*)(int)) std::tolower);
        //LOG("ImageDir: " + imageDir);
        for (auto iter = matchingPathNames.begin(); iter != matchingPathNames.end(); /*++iter*/)
        {
            if (!WildcardMatch(imageDirLowercase.c_str(), (*iter).c_str()))
            {
                iter = matchingPathNames.erase(iter);
            }
            else
            {
                iter++;
            }
        }

        for (std::string& imagePath : matchingPathNames)
        {
            // Only load known image formats
            if (!WildcardMatch("*.pid", imagePath.c_str()))
            {
                continue;
            }

            shared_ptr<Image> image = PidResourceLoader::LoadAndReturnImage(imagePath.c_str(), dirPalette);
            if (!image)
            {
                // One bad picture (e.g. a damaged file in an unpacked Assets
                // folder) must not take the whole plane / actor with it.
                LOG_WARNING("Failed to load image: " + imagePath);
                continue;
            }

            std::string imageNameKey = StripPathAndExtension(imagePath);

            // Check if we dont already have the image loaded
            if (m_ImageMap.count(imageNameKey) > 0)
            {
                LOG_WARNING("Trying to load existing image: " + imagePath);
                continue;
            }

            // HACK: all animation frames should be in format frameXXX
            /*if (imageNameKey.find("chest") != std::string::npos)
            {
                imageNameKey.replace(0, 5, "frame");
            }
            // HACK: all animation frames should be in format frameXXX (length = 8)
            if (imageNameKey.find("frame") != std::string::npos && imageNameKey.length() != 8)
            {
                int imageNameNumStr = std::stoi(std::string(imageNameKey).erase(0, 5));
                imageNameKey = "frame" + Util::ConvertToThreeDigitsString(imageNameNumStr);
            }*/
            // Just reconstruct it...
            if (imageNameKey.length() > 3 /* Hack for checkpointflag */ ||
                std::string(pXmlData->Parent()->ToElement()->Attribute("Type")) == "GAME_CHECKPOINTFLAG")
            {
                std::string tmp = imageNameKey;
                // (only the digits: names of custom levels' pictures can hold anything)
                tmp.erase(std::remove_if(tmp.begin(), tmp.end(), [](unsigned char c) { return !std::isdigit(c); }), tmp.end());
                if (!tmp.empty())
                {
                    int imageNum = std::atoi(tmp.c_str());
                    imageNameKey = "frame" + Util::ConvertToThreeDigitsString(imageNum);
                }
                else
                {
                    //LOG(imagePath);
                }
            }

            m_ImageMap.insert(std::make_pair(imageNameKey, image));
        }
    }

    // Only warn if actor specified ImagePath elements with files but none were loaded
    // Don't warn if all image directories were empty (expected for some decorations)
    if (m_HasImagePathElements && m_ImageMap.empty() && !m_AllImageDirsEmpty)
    {
        LOG_WARNING("Image map for render component is empty. Actor type: " + std::string(pXmlData->Parent()->ToElement()->Attribute("Type")));
    }

    /*for (auto it : m_ImageMap)
    {
        LOG(it.first);
    }*/

    const bool ok = VDelegateInit(pXmlData);
    m_ImageMap.Share();
    return ok;
}

void SharedImageMap::Share()
{
#if defined(RECLAW_LOWMEM) || defined(__3DS__)
    if (!m_pMap || m_pMap->empty()) return;
    // by the first picture: maps that start with it
    static auto* s_Maps = new std::multimap<const Image*, std::weak_ptr<ImageMap>>;
    // Purge stale keys even if the allocator never reuses their addresses.
    static unsigned sinceSweep = 0;
    if (++sinceSweep == 256)
    {
        sinceSweep = 0;
        for (auto it = s_Maps->begin(); it != s_Maps->end(); )
            if (it->second.expired()) it = s_Maps->erase(it);
            else ++it;
    }
    const Image* key = m_pMap->begin()->second.get();
    auto range = s_Maps->equal_range(key);
    for (auto it = range.first; it != range.second; )
    {
        std::shared_ptr<ImageMap> map = it->second.lock();
        if (!map) { it = s_Maps->erase(it); continue; }
        if (map == m_pMap) return;
        if (*map == *m_pMap) { m_pMap = map; return; }
        ++it;
    }
    s_Maps->insert(std::make_pair(key, std::weak_ptr<ImageMap>(m_pMap)));
#endif
}

TiXmlElement* BaseRenderComponent::VGenerateXml()
{
    return NULL;
}

void BaseRenderComponent::VPostInit()
{
    shared_ptr<SceneNode> pNode = GetSceneNode();
    if (pNode)
    {
        shared_ptr<EventData_New_Render_Component> pEvent(new EventData_New_Render_Component(m_pOwner->GetGUID(), pNode));
        IEventMgr::Get()->VTriggerEvent(pEvent);
    }

    m_pPositionComponent = m_pOwner->GetPositionComponent().get();
    assert(m_pPositionComponent != NULL);
}

void BaseRenderComponent::VOnChanged()
{

}

shared_ptr<SceneNode> BaseRenderComponent::GetSceneNode()
{
    if (!m_pSceneNode)
    {
        m_pSceneNode = VCreateSceneNode();
    }

    return m_pSceneNode;
}

weak_ptr<Image> BaseRenderComponent::GetImage(std::string imageName)
{
    if (m_ImageMap.count(imageName) > 0)
    {
        return m_ImageMap[imageName];
    }

    return weak_ptr<Image>();
}

weak_ptr<Image> BaseRenderComponent::GetImage(uint32 imageId)
{
    return weak_ptr<Image>();
}

bool BaseRenderComponent::HasImage(std::string imageName)
{
    if (m_ImageMap.count(imageName) > 0)
    {
        return true;
    }

    return false;
}

bool BaseRenderComponent::HasImage(int32 imageId)
{
    return false;
}

//=================================================================================================
// [ActorComponent::BaseRenderComponent::ActorRenderComponent]
// 
//      ActorRenderComponent Implementation
//
//=================================================================================================

ActorRenderComponent::ActorRenderComponent()
    :
    m_Alpha(255)
{
    // Everything is visible by default, should be explicitly stated that its not visible
    m_IsVisible = true;
    m_IsMirrored = false;
    m_IsInverted = false;
    m_ZCoord = 0;
    m_ColorMod.r = m_ColorMod.g = m_ColorMod.b = m_ColorMod.a = 255;
}

bool ActorRenderComponent::VDelegateInit(TiXmlElement* pXmlData)
{
    if (TiXmlElement* pElem = pXmlData->FirstChildElement("Visible"))
    {
        if (std::string(pElem->GetText()) == "true")
        {
            m_IsVisible = true;
        }
        else
        {
            m_IsVisible = false;
        }
    }
    if (pXmlData->FirstChildElement("Mirrored") &&
        std::string(pXmlData->FirstChildElement("Mirrored")->GetText()) == "true")
    {
        m_IsMirrored = true;
    }
    if (pXmlData->FirstChildElement("Inverted") &&
        std::string(pXmlData->FirstChildElement("Inverted")->GetText()) == "true")
    {
        m_IsInverted = true;
    }
    if (TiXmlElement* pElem = pXmlData->FirstChildElement("ZCoord"))
    {
        m_ZCoord = (int32)std::strtoul(pElem->GetText(), NULL, 10);     // (custom levels: Z below 0 comes as 4294967295)
    }

    if (!m_IsVisible)
    {
        if (!m_ImageMap.empty())
        {
            m_CachedImage = m_ImageMap.begin()->second;
            m_IsCachedImageExpired = false;
        }
        else
        {
            LOG_WARNING("Invisible actor has no dummy image !");
        }
    }

    if (m_IsVisible)
    {
        if (m_ImageMap.empty())
        {
            if (m_HasImagePathElements && !m_AllImageDirsEmpty)
            {
                LOG_WARNING("Creating actor render component without valid image.");
            }
            return true;
        }
        m_CachedImage = m_ImageMap.begin()->second;
        m_IsCachedImageExpired = false;
    }

    // Hacky. Rebuild image names which dont have "frame" in it after initialization
    if (!m_ImageMap.empty() && m_ImageMap.begin()->first.find("frame") == std::string::npos)
    {
        ImageMap normalizedImageMap;
        int currImageIdx = 1;
        for (auto& it : m_ImageMap)
        {
            std::string imageKey = "frame" + Util::ConvertToThreeDigitsString(currImageIdx);
            normalizedImageMap.insert(std::make_pair(imageKey, it.second));
            currImageIdx++;
        }
        m_ImageMap.clear();
        m_ImageMap = normalizedImageMap;
    }

    //LOG("---------------------");

    return true;
}

SDL_Rect ActorRenderComponent::VGetPositionRect()
{
    SDL_Rect positionRect = { 0 };

    if (!m_IsVisible)
    {
        return positionRect;
    }

    shared_ptr<Image> currentImage = GetCurrentImage().lock();
    if (!currentImage)
    {
        return positionRect;
    }

    Point position = m_pPositionComponent->GetPosition();

    positionRect = {
            (int)position.GetX() - currentImage->GetWidth() / 2 + currentImage->GetOffsetX(),
            (int)position.GetY() - currentImage->GetHeight() / 2 + currentImage->GetOffsetY(),
            currentImage->GetWidth(),
            currentImage->GetHeight()
    };

    return positionRect;
}

shared_ptr<SceneNode> ActorRenderComponent::VCreateSceneNode()
{
    shared_ptr<PositionComponent> pPositionComponent = m_pOwner->GetPositionComponent();
    if (!pPositionComponent)
    {
        // can't render without a transform
        return shared_ptr<SceneNode>();
    }

    Point pos(pPositionComponent->GetX(), pPositionComponent->GetY());
    shared_ptr<SceneNode> pActorNode(new SDL2ActorSceneNode(m_pOwner->GetGUID(), this, RenderPass_Actor, pos, m_ZCoord));

    return pActorNode;
}

void ActorRenderComponent::VCreateInheritedXmlElements(TiXmlElement* pBaseElement)
{

}

void ActorRenderComponent::SetImage(std::string imageName, int32 offsetX, int32 offsetY) {
    m_FrameOffsetX = offsetX;
    m_FrameOffsetY = offsetY;
    m_CurrentImageName.assign(std::move(imageName));
    m_IsCachedImageExpired = true;
}

void ActorRenderComponent::UpdateCurrentImage() {
    // Hack.. only 2, 3, 4
    /*if (m_pOwner->GetName() == "LEVEL_TORCH2")
    {
        imageName = imageName.substr(7);
        int num = std::stoi(imageName) + 1;
        imageName = ToStr(num);
    }
    else if (m_pOwner->GetName() == "Level4_SpringBoard")
    {
        imageName = imageName.substr(5);
    }*/

    // Hacks
    /*if (m_pOwner->GetName() == "StaticImage")
    {
        LOG("Map:");
        for (auto& it : m_ImageMap)
        {
            LOG("Image: " + it.first);
        }
    }
    else */if (m_pOwner->GetName() == "Level6_GroundBlower")
    {
        SetAlpha(255);
    }

    m_IsCachedImageExpired = false;
    const auto image = m_ImageMap.find(m_CurrentImageName);
    if (m_ImageMap.end() != image)
    {
        m_CachedImage = image->second;
    }
    else
    {
        // Known... Treasure chest HUD
        if (m_CurrentImageName == "frame000")
        {
            return;
        }
        else if (m_pOwner->GetName() == "Level6_GroundBlower")
        {
            // This actor is missing a frame with empty image
            SetAlpha(0);
            return;
        }

        LOG("Actor: " + m_pOwner->GetName() + " ImageName: " + m_CurrentImageName);
        /*LOG("Images: ");
        for (auto im : m_ImageMap)
        {
            LOG("Image: " + im.first);
        }*/
        return;
        assert(false);

        // Try 01, 02, 03...
        std::string newImageName = m_CurrentImageName.substr(6);
        if (m_ImageMap.count(newImageName) > 0)
        {
            LOG("Setting: " + newImageName);
            m_CachedImage = m_ImageMap[newImageName];
            return;
        }

        newImageName = m_CurrentImageName.substr(5);
        if (m_ImageMap.count(newImageName) > 0)
        {
            LOG("Setting: " + newImageName);
            m_CachedImage = m_ImageMap[newImageName];
            return;
        }

        LOG("NewImageName: " + newImageName);
        LOG_ERROR("Trying to set nonexistant image: " + m_CurrentImageName + " to render component of actor: " +
            m_pOwner->GetName());

        /*LOG("Actor has following images: ");
        for (auto iter : m_ImageMap)
        {
            LOG("Image: " + iter.first);
        }*/
    }
}

weak_ptr<Image> ActorRenderComponent::GetCurrentImage() {
    if (m_IsCachedImageExpired) {
        UpdateCurrentImage();
    }
    return m_CachedImage;
}

//=================================================================================================
// [ActorComponent::BaseRenderComponent::TilePlaneRenderComponent]
// 
//      TilePlaneRenderComponent Implementation
//
//=================================================================================================

void TilePlaneRenderComponent::ProcessMainPlaneTiles(const TileList& tileList)
{
    const int tilesCount = tileList.size();
    int currentTileIdx = 0;
    const int columns = m_PlaneProperties.tilesOnAxisX;
    auto* logic = g_pApp->GetGameLogic();
    const auto level = logic->GetCurrentLevelData();
    const bool inferLadderTops = level && level->IsCustomLevel() && columns > 0 &&
        g_pApp->GetLevelMetadata(level->GetLevelNumber())->tileIdToTopLadderEndMap.empty();

    while (currentTileIdx < tilesCount)
    {
        TileList continuousTiles = GetAllContinuousTiles(tileList, currentTileIdx);
        assert(continuousTiles.size() >= 1);

        // Discard all empty tiles
        if (continuousTiles[0] > -1)
        {
            int tileWidth = m_PlaneProperties.tilePixelWidth;
            TileInfo firstTileInfo = GetTileInfo(tileList, currentTileIdx);
            int currentX = firstTileInfo.x;
            int currentY = firstTileInfo.y;

            shared_ptr<EventData_Collideable_Tile_Created> pEvent(
                new EventData_Collideable_Tile_Created(firstTileInfo.tileId, currentX, currentY, continuousTiles.size()));
            IEventMgr::Get()->VTriggerEvent(pEvent);

            // A custom tileset may reuse one rung for the entire ladder.
            // Only cap a single column with clear space above and another rung below.
            if (inferLadderTops && continuousTiles.size() == 1 && currentTileIdx >= columns &&
                currentTileIdx < tilesCount - columns && tileList[currentTileIdx - columns] < 0 &&
                tileList[currentTileIdx + columns] == firstTileInfo.tileId)
            {
                logic->AddExposedLadderTop(firstTileInfo.tileId, currentX, currentY);
            }

            /*for (int tileId : continuousTiles)
            {
                shared_ptr<EventData_Collideable_Tile_Created> pEvent(
                    new EventData_Collideable_Tile_Created(tileId, currentX, currentY, 1));
                IEventMgr::Get()->VTriggerEvent(pEvent);

                currentX += tileWidth;
            }*/
        }

        currentTileIdx += continuousTiles.size();
    }
}

TileList TilePlaneRenderComponent::GetAllContinuousTiles(const TileList& tileList, int fromTileIdx)
{
    const int tilesCount = tileList.size();

    TileList continuousTileList;

    // First tile always belongs in the list
    TileInfo currentTile = GetTileInfo(tileList, fromTileIdx);
    continuousTileList.push_back(currentTile.tileId);

    // We already have the first tile, check next one
    int currentTileIdx = fromTileIdx + 1;

    // Continue adding tiles as long as its ID and Y position matches the first tile
    while (true)
    {
        // Keep track of the idx so we do not step out of bounds
        if (currentTileIdx >= tilesCount)
        {
            break;
        }

        TileInfo nextTile = GetTileInfo(tileList, currentTileIdx);
        if ((nextTile.tileId == currentTile.tileId) && (nextTile.y == currentTile.y))
        {
            continuousTileList.push_back(nextTile.tileId);
            currentTile = nextTile;
            currentTileIdx++;
        }
        else
        {
            break;
        }
    }

    return continuousTileList;
}

TileInfo TilePlaneRenderComponent::GetTileInfo(const TileList& tileList, int tileIdx)
{
    assert(tileIdx < (int)tileList.size());

    TileInfo tileInfo;

    tileInfo.tileId = tileList[tileIdx];
    tileInfo.x = (tileIdx * m_PlaneProperties.tilePixelWidth) % m_PlaneProperties.planePixelWidth;
    tileInfo.y = ((tileIdx / m_PlaneProperties.tilesOnAxisX) * m_PlaneProperties.tilePixelHeight) % m_PlaneProperties.planePixelHeight;

    return tileInfo;
}

bool TilePlaneRenderComponent::VDelegateInit(TiXmlElement* pXmlData)
{
    TiXmlElement* pPlaneProperties = pXmlData->FirstChildElement("PlaneProperties");
    if (!pPlaneProperties)
    {
        LOG_ERROR("Could not locate PlaneProperties.");
        return false;
    }

    // If anyone knows a better way, tell me
    //-------------------------------------------------------------------------
    // Fill plane properties
    //-------------------------------------------------------------------------
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("PlaneName"))
    {
        m_PlaneProperties.name = node->GetText() ? node->GetText() : "";
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("MainPlane"))
    {
        m_PlaneProperties.isMainPlane = std::string(node->GetText()) == "true";
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("NoDraw"))
    {
        m_PlaneProperties.isDrawable = std::string(node->GetText()) != "true";
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("WrappedX"))
    {
        m_PlaneProperties.isWrappedX = std::string(node->GetText()) == "true";
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("WrappedY"))
    {
        m_PlaneProperties.isWrappedY = std::string(node->GetText()) == "true";
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("TileAutoSized"))
    {
        m_PlaneProperties.isTileAutosized = std::string(node->GetText()) == "true";
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("TilePixelSize"))
    {
        node->Attribute("width", &m_PlaneProperties.tilePixelWidth);
        node->Attribute("height", &m_PlaneProperties.tilePixelHeight);
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("PlanePixelSize"))
    {
        node->Attribute("width", &m_PlaneProperties.planePixelWidth);
        node->Attribute("height", &m_PlaneProperties.planePixelHeight);
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("MoveSpeedPercentage"))
    {
        node->Attribute("x", &m_PlaneProperties.movementPercentX);
        node->Attribute("y", &m_PlaneProperties.movementPercentY);
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("FillColor"))
    {
        m_PlaneProperties.fillColor = std::stoi(node->GetText());
    }
    if (TiXmlElement* node = pPlaneProperties->FirstChildElement("ZCoord"))
    {
        m_PlaneProperties.zCoord = std::stoi(node->GetText());
    }
    
    int behindAction = m_PlaneProperties.zCoord < 0;
    pPlaneProperties->Attribute("behindAction", &behindAction);
    m_PlaneProperties.behindAction = behindAction != 0;
    m_PlaneProperties.tilesOnAxisX = m_PlaneProperties.planePixelWidth / m_PlaneProperties.tilePixelWidth;
    m_PlaneProperties.tilesOnAxisY = m_PlaneProperties.planePixelHeight / m_PlaneProperties.tilePixelHeight;

    // Filler tile - for the background plane

    WapPal* pPallette = g_pApp->GetCurrentPalette();
    m_PlaneProperties.fillColor &= 0xFF;   // (custom levels: values past the palette)
    WAP_ColorRGBA wapColor = pPallette->colors[m_PlaneProperties.fillColor];
    SDL_Color fillColor = { wapColor.r, wapColor.g, wapColor.b, wapColor.a };

    m_pFillImage.reset(Image::CreateImageFromColor(
        fillColor,
        m_PlaneProperties.tilePixelWidth,
        m_PlaneProperties.tilePixelHeight,
        g_pApp->GetRenderer()));
    assert(m_pFillImage != nullptr);

    //-------------------------------------------------------------------------
    // Fill plane tiles
    //-------------------------------------------------------------------------

    TiXmlElement* pTileElements = pXmlData->FirstChildElement("Tiles");
    if (!pTileElements)
    {
        LOG_ERROR("Tiles are missing.");
        return false;
    }
    int32 tileIdx = 0;
    LOG_WARNING("Plane " + m_PlaneProperties.name + ": " + ToStr((int)m_ImageMap.size()) + " tile pictures");

    TileList tileList;
#if defined(RECLAW_LOWMEM)
    // (memory: the lists at their final size, not doubled while growing)
    {
        const int64_t tiles = (int64_t)m_PlaneProperties.tilesOnAxisX * m_PlaneProperties.tilesOnAxisY;
        if (tiles > 0 && tiles < (1 << 22))
        {
            if (m_PlaneProperties.isMainPlane) tileList.reserve((size_t)tiles);
            m_TileImageList.reserve((size_t)tiles);
        }
    }
#endif
    // The tiles come one element each, or (small consoles: one element per
    // tile took tens of MB) as one text of numbers: <Tiles compact="1">.
    const char* pCompact = pTileElements->Attribute("compact") ? pTileElements->GetText() : nullptr;
    if (pTileElements->Attribute("compact") && !pCompact) pCompact = "";
    size_t repeat = 0;
    int32 lastId = 0;
    const bool runs = pTileElements->Attribute("runs") != nullptr;
    TiXmlElement* pTileNode = pCompact ? nullptr : pTileElements->FirstChildElement();
    for (;;)
    {
        std::string tileFileName;
        if (repeat)
        {
            --repeat;
            if (m_PlaneProperties.isMainPlane) tileList.push_back(lastId);
            m_TileImageList.push_back(m_TileImageList[tileIdx - 1]);
            ++tileIdx;
            continue;
        }
        if (pCompact)
        {
            while (*pCompact == ' ') ++pCompact;
            if (!*pCompact) break;
            const char* end = pCompact;
            while (*end && *end != ' ') ++end;
            const char* star = runs ? std::find(pCompact, end, '*') : end;
            if (star != end)
            {
                const unsigned long count = std::strtoul(star + 1, nullptr, 10);
                const int64_t total = int64_t(m_PlaneProperties.tilesOnAxisX) * m_PlaneProperties.tilesOnAxisY;
                if (!count || int64_t(count) + tileIdx > total) return false;
                repeat = count - 1;
            }
            tileFileName.assign(pCompact, star);
            pCompact = end;
        }
        else
        {
            if (!pTileNode) break;
            tileFileName = pTileNode->GetText() ? pTileNode->GetText() : "";
            pTileNode = pTileNode->NextSiblingElement();
        }

        // Temporarily keep track of the tiles stored
        int32 tileId = std::stoi(tileFileName);
        lastId = tileId;
        if (m_PlaneProperties.isMainPlane) tileList.push_back(tileId);

        // Convert to three digits, e.g. "2" -> "002" or "15" -> "015"
        if (tileFileName.length() == 1) 
        { 
            tileFileName = "00" + tileFileName; 
        }
        else if (tileFileName.length() == 2)
        { 
            tileFileName = "0" + tileFileName; 
        }

        auto findIt = m_ImageMap.find(tileFileName);
        if (findIt == m_ImageMap.end())
        {
            // A few pictures have no zeros in front: 74.PID in level 1, 65.PID (the
            // top of a ladder) in level 14
            findIt = m_ImageMap.find(ToStr(tileId));
        }
        if (findIt != m_ImageMap.end())
        {
            m_TileImageList.push_back(findIt->second.get());
        }
        else if (tileFileName == "0-1" || tileFileName == "-1")
        {
            m_TileImageList.push_back(NULL);
        }
        else if (tileId == (int32)0xEEEEEEEE && !(m_PlaneProperties.name == "Front" && m_PlaneProperties.fillColor == 0))
        {
            // WAP's "filled" tile: the plane's fill colour, on every plane (CLAW.EXE 0x4d1caa)
            // (level 7's front, filled with colour 0, stays empty: a black band below the ground)
            m_TileImageList.push_back(m_pFillImage.get());
        }
        else if (m_PlaneProperties.name == "Background") // Use fill color, only aplicable to background
        {
            assert(m_pFillImage != nullptr);

            m_TileImageList.push_back(m_pFillImage.get());
        }
        else if (m_PlaneProperties.name == "Front") // Empty image on front plane most likely. First occurance on level 7
        {
            m_TileImageList.push_back(NULL);
        }
        else if (m_PlaneProperties.name == "Action") // Fill image ?. First occurance on level 8
        {
            // A tile whose picture is missing stays empty (it was a solid
            // square, e.g. above the stairs in level 14).
            static std::set<std::string> s_Reported;
            if (s_Reported.insert(tileFileName).second)
            {
                LOG_WARNING("Action plane: no picture for tile " + tileFileName + " (left empty)");
            }
            m_TileImageList.push_back(NULL);
        }
        else
        {
            static std::set<std::string> s_ReportedOther;
            if (s_ReportedOther.insert(m_PlaneProperties.name + "/" + tileFileName).second)
            {
                LOG_ERROR("Could not find plane tile: " + tileFileName + " on plane: " + m_PlaneProperties.name);
            }
            m_TileImageList.push_back(NULL);
        }

        tileIdx++;
    }

#if defined(RECLAW_LOWMEM)
    m_TileImageList.shrink_to_fit();
    const int heapBeforeCollision = mallinfo().uordblks;
#endif
    if (m_PlaneProperties.isMainPlane)
    {
        ProcessMainPlaneTiles(tileList);
    }
#if defined(RECLAW_LOWMEM)
    LOG_WARNING("Plane " + m_PlaneProperties.name + ": " + ToStr(m_PlaneProperties.tilesOnAxisX) + "x" +
                ToStr(m_PlaneProperties.tilesOnAxisY) + " tiles (" + ToStr((int)(m_TileImageList.Bytes() / 1024)) +
                " KB list), collision " + ToStr((mallinfo().uordblks - heapBeforeCollision) / 1024) + " KB");
#endif

    if (m_TileImageList.empty())
    {
        LOG_ERROR("No tiles on plane were loaded.");
        return false;
    }

    // The scene culls a plane by this rectangle in world (camera) space. A
    // plane scrolling at N% of the camera covers 100/N times its own size
    // there: level 13's background (30016 px at 50%) reaches x = 60032, so
    // cutting it at 30016 left the Red Tail area (x ~ 37000) with no sky.
    const int moveX = m_PlaneProperties.movementPercentX > 0 ? m_PlaneProperties.movementPercentX : 100;
    const int moveY = m_PlaneProperties.movementPercentY > 0 ? m_PlaneProperties.movementPercentY : 100;
    int planeWidth = (int)((int64_t)m_PlaneProperties.planePixelWidth * 100 / std::min(moveX, 100));
    int planeHeight = (int)((int64_t)m_PlaneProperties.planePixelHeight * 100 / std::min(moveY, 100)) * 2;
    // Wrapped planes are endless. Not INT32_MAX: newer SDL2 (MSYS2 2.32 on
    // Windows) treats x + w overflowing as "no intersection", so wrapped
    // background / front planes were never drawn.
    const int kEndless = 1 << 28;
    if (m_PlaneProperties.isWrappedX)
    {
        planeWidth = kEndless;
    }
    if (m_PlaneProperties.isWrappedY)
    {
        planeHeight = kEndless;
    }
    
    m_PositionRect = { 0, 0, planeWidth, planeHeight };

    return true;
}

SDL_Rect TilePlaneRenderComponent::VGetPositionRect()
{
    return m_PositionRect;
}

shared_ptr<SceneNode> TilePlaneRenderComponent::VCreateSceneNode()
{
    shared_ptr<PositionComponent> pPositionComponent = m_pOwner->GetPositionComponent();
    if (!pPositionComponent)
    {
        // can't render without a transform
        return shared_ptr<SceneNode>();
    }

    RenderPass renderPass;
    if (m_PlaneProperties.name == "Background")
    {
        renderPass = RenderPass_Background;
    }
    else if (m_PlaneProperties.name == "Action")
    {
        renderPass = RenderPass_Action;
    }
    else if (m_PlaneProperties.name == "Front")
    {
        renderPass = RenderPass_Foreground;
    }
    else
    {
        renderPass = m_PlaneProperties.isMainPlane ? RenderPass_Action :
            (m_PlaneProperties.behindAction ? RenderPass_Background : RenderPass_Foreground);
        LOG_WARNING("Plane " + m_PlaneProperties.name + " assigned to " +
                    (renderPass == RenderPass_Action ? "action" : renderPass == RenderPass_Background ? "background" : "foreground"));
    }

    Point pos(pPositionComponent->GetX(), pPositionComponent->GetY());
    shared_ptr<SceneNode> pTilePlaneNode(new SDL2TilePlaneSceneNode(m_pOwner->GetGUID(), this, renderPass, pos));

    return pTilePlaneNode;
}

void TilePlaneRenderComponent::VCreateInheritedXmlElements(TiXmlElement* pBaseElement)
{

}

//=================================================================================================
// [ActorComponent::BaseRenderComponent::ActorRenderComponent::HUDRenderComponent]
// 
//      HUDRenderComponent Implementation
//
//=================================================================================================

HUDRenderComponent::HUDRenderComponent()
    :
    m_IsAnchoredRight(false),
    m_IsAnchoredBottom(false)
{ }

bool HUDRenderComponent::VDelegateInit(TiXmlElement* pXmlData)
{
    if (!ActorRenderComponent::VDelegateInit(pXmlData))
    {
        return false;
    }

    if (TiXmlElement* pElem = pXmlData->FirstChildElement("AnchorRight"))
    {
        m_IsAnchoredRight = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = pXmlData->FirstChildElement("AnchorBottom"))
    {
        m_IsAnchoredBottom = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = pXmlData->FirstChildElement("HUDElementKey"))
    {
        m_HUDElementKey = pElem->GetText();
    }

    return true;
}

SDL_Rect HUDRenderComponent::VGetPositionRect()
{
    // HACK: Always visible
    return { 0, 0, 1000000, 1000000 };
}

shared_ptr<SceneNode> HUDRenderComponent::VCreateSceneNode()
{
    shared_ptr<PositionComponent> pPositionComponent = m_pOwner->GetPositionComponent();
    if (!pPositionComponent)
    {
        // can't render without a transform
        return shared_ptr<SceneNode>();
    }

    Point pos(pPositionComponent->GetX(), pPositionComponent->GetY());
    shared_ptr<SDL2HUDSceneNode> pHUDNode(new SDL2HUDSceneNode(m_pOwner->GetGUID(), this, RenderPass_HUD, pos, IsVisible()));

    shared_ptr<EventData_New_HUD_Element> pEvent(new EventData_New_HUD_Element(m_pOwner->GetGUID(), m_HUDElementKey, pHUDNode));
    IEventMgr::Get()->VTriggerEvent(pEvent);

    return pHUDNode;
}

void HUDRenderComponent::VCreateInheritedXmlElements(TiXmlElement* pBaseElement)
{

}
