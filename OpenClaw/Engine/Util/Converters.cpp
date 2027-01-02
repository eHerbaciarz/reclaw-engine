#include <algorithm>
#include "../Actor/Components/PickupComponents/PickupComponent.h"
#include <cstring>
#include <cstdio>
#include "Converters.h"
#include "../GameApp/BaseGameLogic.h"
#include "../Events/Events.h"
#include "../Lua/LuaLevel.h"

void FixupWwdObject(WwdObject* pObj, int levelNumber);

// The level's objects [begin, end) as actor XML, appended to root.
static void WwdObjectsToXmlRange(WapWwd* wapWwd, int levelNumber, TiXmlElement* root, uint32 begin, uint32 end,
                                 std::string imagesRootPath, std::vector<std::string>& notLoadedActorList,
                                 std::vector<LevelCoin>* coins = nullptr, LevelScenery* scenery = nullptr)
{
    int mainPlaneIdx = -1;
    for (uint16 planeIdx = 0; planeIdx < wapWwd->properties.numPlanes; ++planeIdx)
    {
        if (wapWwd->planes[planeIdx].properties.flags & WAP_PLANE_FLAG_MAIN_PLANE) mainPlaneIdx = planeIdx;
    }
    if (mainPlaneIdx < 0) return;
    WwdObject* wwdActors = wapWwd->planes[mainPlaneIdx].objects;
    uint32 actorsCount = wapWwd->planes[mainPlaneIdx].objectsCount;

    for (uint32 actorIdx = begin; actorIdx < end && actorIdx < actorsCount; actorIdx++)
    {
        WwdObject actorProperties = wwdActors[actorIdx];

        WwdObject* wwdObject = &actorProperties;
        FixupWwdObject(wwdObject, levelNumber);

        std::string name = actorProperties.name;
        std::string logic = actorProperties.logic;
        std::string imageSet = actorProperties.imageSet;
        std::string sound = actorProperties.sound;

        // Recreate these ordinary static pickups from the same template on approach.
        if (coins && imageSet == "GAME_TREASURE_COINS" &&
            (!scenery || (name.empty() && sound.empty() && !(wwdObject->drawFlags & WAP_OBJECT_DRAW_FLAG_NO_DRAW))) &&
            (logic == "TreasurePowerup" || logic == "GlitterlessPowerup"))
        {
            coins->push_back(LevelCoin{ (int)wwdObject->x, (int)wwdObject->y, (int)wwdObject->z,
                                        (unsigned)wwdObject->drawFlags, 0 });
            continue;
        }

        // Only the plain visual logics in WwdObjectToXml. Leave named, hidden,
        // scripted and interactive objects in their original creation order.
        if (scenery && name.empty() && sound.empty() && !(wwdObject->drawFlags & WAP_OBJECT_DRAW_FLAG_NO_DRAW) &&
            (imageSet.find("GAME_") == 0 || imageSet.find("LEVEL_") == 0) &&
            (logic == "DoNothing" || logic == "DoNothingNormal" || logic == "GooCoverup" ||
             logic == "AniCycle" || logic == "AniCycleNormal" || logic == "BehindAniCandy" ||
             logic == "FrontAniCandy" || logic == "BehindCandy" || logic == "FrontCandy"))
        {
            unsigned kind = 0;
            while (kind < scenery->kinds.size() &&
                   (scenery->kinds[kind].logic != logic || scenery->kinds[kind].image != imageSet)) ++kind;
            if (kind == scenery->kinds.size()) scenery->kinds.push_back({logic, imageSet});
            scenery->items.push_back({wwdObject->x, wwdObject->y, wwdObject->z, wwdObject->i,
                                      wwdObject->drawFlags, kind, 0});
            continue;
        }

        // An object of a script (CrazyHook levels)
        if (logic == "CustomLogic")
        {
            if (TiXmlElement* pElem = LuaLevel::ObjectToXml(&actorProperties)) root->LinkEndChild(pElem);
            else notLoadedActorList.push_back(logic + " (" + name + ")");
            continue;
        }

        // Get image set of actor, e.g. /LEVEL1/IMAGES/SOLDIER/*.PID
        // TODO: This is code duplication. Fix it
        std::string tmpImagesRootPath = imagesRootPath;
        std::string tmpImageSet = wwdObject->imageSet;
        bool imageSetValid = false;

        if (tmpImageSet.find("LEVEL_") == 0)
        {
            // Remove "LEVEL_" from tmpImageSet, e.g. "LEVEL_SOLDIER" -> "SOLDIER"
            tmpImageSet.erase(0, strlen("LEVEL_"));
            tmpImagesRootPath = "/LEVEL" + ToStr(levelNumber) + "/IMAGES/";
            imageSetValid = true;
        }
        else if (tmpImageSet.find("GAME_") == 0)
        {
            // Remove "GAME_" from tmpImageSet, e.g. "GAME_TREASURE_COINS" -> "TREASURE_COINS"
            tmpImageSet.erase(0, strlen("GAME_"));
            tmpImagesRootPath = std::string("/GAME/IMAGES/");
            std::replace(tmpImageSet.begin(), tmpImageSet.end(), '_', '/');
            imageSetValid = true;

        }


        if (imageSetValid)
        {
            //std::replace(tmpImageSet.begin(), tmpImageSet.end(), '_', '/');
            tmpImageSet += "/*";
            tmpImageSet = tmpImagesRootPath + tmpImageSet;
        }

        // CursePowerup: multiplayer-only, CLAW.EXE 0x472600 deletes it unless the game is
        // a multiplayer one with curses on. JumpSwitch: CLAW.EXE 0x455440 gives it only
        // the base no-op object methods (a 10x10 box nobody reacts to), so it does nothing.
        // Sign (3 down arrows on level 12): no such logic is registered in CLAW.EXE, so the
        // game never creates these editor marks.
        if (logic == "CursePowerup" || logic == "JumpSwitch" || logic == "Sign")
        {
            continue;
        }


        // Here should be any objects that cant for some reason by created in that function
        if (logic.find("StackedCrates") != std::string::npos)
        {
            // CLAW.EXE 0x490b20: one crate for each item set in the object, from the
            // bottom up; the height some levels give is not used
            std::vector<int> items;
            for (int item : { (int)wwdObject->powerup,
                              (int)wwdObject->userRect1.left, (int)wwdObject->userRect1.top,
                              (int)wwdObject->userRect1.right, (int)wwdObject->userRect1.bottom,
                              (int)wwdObject->userRect2.left, (int)wwdObject->userRect2.top,
                              (int)wwdObject->userRect2.right, (int)wwdObject->userRect2.bottom })
            {
                if (item > 0) { items.push_back(item); }
            }
            if (items.empty()) { items.push_back(PickupType_Default); }

            for (int crateIdx = 0; crateIdx < (int)items.size(); crateIdx++)
            {
                std::vector<PickupType> loot;
                if (items[crateIdx] == PickupType_Default) { loot.push_back(PickupType_Default); }
                AddWwdLoot(loot, items[crateIdx]);

                int positionOffset = -(crateIdx * 40);

                std::string crateImageSet = "/LEVEL" + ToStr(levelNumber) + "/IMAGES/CRATES/*";
                root->LinkEndChild(ActorTemplates::CreateXmlData_CrateActor(
                    crateImageSet,
                    Point(wwdObject->x, wwdObject->y + positionOffset),
                    loot,
                    5, wwdObject->z + crateIdx,
                    wwdObject->id, crateIdx, wwdObject->y));
            }
        }
        else if (levelNumber == 3 && sound == "LEVEL_AMBIENT_ANVIL")
        {
            continue;
        }
        else if (logic == "BreakPlank")
        {
            Point position = Point(wwdObject->x, wwdObject->y);
            ActorPrototype proto = ActorPrototype_None;

            switch (levelNumber)
            {
                case 5: proto = ActorPrototype_Level5_CrumblingPeg; break;
                case 11: proto = ActorPrototype_Level11_BreakPlank; break;
                case 12: proto = ActorPrototype_Level12_CrumblingPeg; break;
                default: proto = ActorPrototype_Level5_CrumblingPeg; break;   // (custom levels)
            }

            // Temporary hack
            assert(
                proto == ActorPrototype_Level5_CrumblingPeg 
                || proto == ActorPrototype_Level11_BreakPlank
                || proto == ActorPrototype_Level12_CrumblingPeg
            );

            int crumbleDelay = wwdObject->counter;
            int width = wwdObject->width;

            for (int pegIdx = 0; pegIdx < width; pegIdx++)
            {
                TiXmlElement* peg = ActorTemplates::CreateXmlData_CrumblingPeg(proto, position, tmpImageSet, crumbleDelay);
                // Patrol rays look for Ground. Keep the original All bit for
                // contacts and let the floor disappear with the plank.
                if (levelNumber == 5 && !ClawLevelUtil::IsCustomLevel())
                {
                    SetTiXmlNodeValue(peg, "Actor.PhysicsComponent.CollisionFlag", int(CollisionFlag_All | CollisionFlag_Ground));
                }
                root->LinkEndChild(peg);

                position.x += 64;
            }
        }
        // (on any level: custom levels put Aquatis elsewhere too)
        else if (logic == "AquatisCrack" || logic == "AquatisDynamite" ||
             logic == "Tentacle" || logic == "AquatisStalactite")
        {
            // Aquatis encounter (AquatisEncounter.cpp)
            ActorPrototype aqProto = ActorPrototype_Level12_AquatisCrack;
            if (logic == "AquatisDynamite") aqProto = ActorPrototype_Level12_AquatisDynamite;
            else if (logic == "Tentacle") aqProto = ActorPrototype_Level12_AquatisTentacle;
            else if (logic == "AquatisStalactite") aqProto = ActorPrototype_Level12_AquatisStalactite;

            TiXmlElement* pAqElem = ActorTemplates::CreateXmlData_Actor(aqProto, Point(wwdObject->x, wwdObject->y));
            if (pAqElem && aqProto == ActorPrototype_Level12_AquatisStalactite)
            {
                if (TiXmlElement* pComp = pAqElem->FirstChildElement("AquatisStalactiteComponent"))
                {
                    if (TiXmlElement* pOrder = pComp->FirstChildElement("Order"))
                    {
                        pComp->RemoveChild(pOrder);
                    }
                    TiXmlElement* pOrder = new TiXmlElement("Order");
                    pOrder->LinkEndChild(new TiXmlText(ToStr(wwdObject->smarts).c_str()));
                    pComp->LinkEndChild(pOrder);
                }
            }
            if (pAqElem)
            {
                root->LinkEndChild(pAqElem);
            }
            continue;
        }
        else if (logic == "Shake")   // (custom levels use it on any level)
        {
            // CLAW.EXE 0x48b970: shakes the view while Claw is in its attack rectangle
            if (TiXmlElement* pElem = ActorTemplates::CreateXmlData_Actor(ActorPrototype_Level12_ShakeArea, Point(wwdObject->x, wwdObject->y)))
            {
                TiXmlElement* pComp = pElem->FirstChildElement("ShakeAreaComponent");
                if (TiXmlElement* pRect = pComp ? pComp->FirstChildElement("Area") : NULL)
                {
                    pRect->SetAttribute("left", wwdObject->attackRect.left);
                    pRect->SetAttribute("top", wwdObject->attackRect.top);
                    pRect->SetAttribute("right", wwdObject->attackRect.right);
                    pRect->SetAttribute("bottom", wwdObject->attackRect.bottom);
                }
                root->LinkEndChild(pElem);
            }
            continue;
        }
        else
        {
            if (TiXmlElement* pActorElem = WwdObjectToXml(&actorProperties, imagesRootPath, levelNumber))
            {
                // CLAW.EXE: every logic keeps the Z the level gives an object
                // and uses its own default only for Z = 0. Some prototypes
                // here had a fixed Z (crumbling pegs 1000 = behind the L14
                // lava falls, which are also 1000).
                // (enemies and bosses keep their own Z for now - not checked
                // against CLAW.EXE yet)
                if (actorProperties.z != 0 && !pActorElem->FirstChildElement("EnemyAIComponent"))
                {
                    TiXmlElement* pRender = pActorElem->FirstChildElement("ActorRenderComponent");
                    TiXmlElement* pZ = pRender ? pRender->FirstChildElement("ZCoord") : NULL;
                    if (pZ && pZ->GetText() && std::atoi(pZ->GetText()) != actorProperties.z)
                    {
                        if (getenv("RECLAW_ZTRACE"))
                            LOG_WARNING(std::string("Z ") + actorProperties.logic + " " + pZ->GetText() + " -> " + ToStr(actorProperties.z));
                        pZ->Clear();
                        pZ->LinkEndChild(new TiXmlText(ToStr(actorProperties.z).c_str()));
                    }
                }
                // The map's own flags (hidden, mirrored, upside down): custom levels hide pegs,
                // blowers and belts, and some of the prototypes always show them
                TiXmlElement* pLook = pActorElem->FirstChildElement("ActorRenderComponent");
                if (pLook && ClawLevelUtil::IsCustomLevel() && !pActorElem->FirstChildElement("EnemyAIComponent"))
                {
                    const struct { int flag; const char* name; const char* value; } looks[] = {
                        { WAP_OBJECT_DRAW_FLAG_NO_DRAW, "Visible", "false" },
                        { WAP_OBJECT_DRAW_FLAG_MIRROR, "Mirrored", "true" },
                        { WAP_OBJECT_DRAW_FLAG_INVERT, "Inverted", "true" } };
                    for (const auto& look : looks)
                    {
                        if (!(actorProperties.drawFlags & look.flag)) { continue; }
                        TiXmlElement* pElem = pLook->FirstChildElement(look.name);
                        if (!pElem)
                        {
                            pElem = new TiXmlElement(look.name);
                            pLook->LinkEndChild(pElem);
                        }
                        pElem->Clear();
                        pElem->LinkEndChild(new TiXmlText(look.value));
                    }
                }
                root->LinkEndChild(pActorElem);
            }
            else
            {
                notLoadedActorList.push_back(actorProperties.logic);
            }
        }
    }

}

static std::string WwdImagesRootPath(WapWwd* wapWwd)
{
    std::string imagesRootPath = wapWwd->properties.imageSet1;
    std::replace(imagesRootPath.begin(), imagesRootPath.end(), '\\', '/');
    imagesRootPath += '/';
    imagesRootPath.insert(0, 1, '/');
    return imagesRootPath;
}

uint32 WwdObjectCount(WapWwd* wapWwd)
{
    for (uint16 planeIdx = 0; planeIdx < wapWwd->properties.numPlanes; ++planeIdx)
    {
        if (wapWwd->planes[planeIdx].properties.flags & WAP_PLANE_FLAG_MAIN_PLANE) return wapWwd->planes[planeIdx].objectsCount;
    }
    return 0;
}

void WwdObjectsToXml(WapWwd* wapWwd, int levelNumber, TiXmlElement* root, uint32 begin, uint32 end,
                     std::vector<LevelCoin>* coins, LevelScenery* scenery)
{
    std::vector<std::string> notLoaded;
    WwdObjectsToXmlRange(wapWwd, levelNumber, root, begin, end, WwdImagesRootPath(wapWwd), notLoaded, coins, scenery);
    for (const std::string& logic : notLoaded)
    {
        LOG_ERROR("NOT LOADED: " + logic);
    }
}

TiXmlElement* WwdToXml(WapWwd* wapWwd, int levelNumber, bool includeObjects)
{
    TiXmlDocument xmlDoc;

    //----- [Level]
    TiXmlElement* root = new TiXmlElement("Level");
    //xmlDoc.LinkEndChild(root);

    //---- [Level::LevelProperties]
    TiXmlElement* levelProperties = new TiXmlElement("LevelProperties");
    root->LinkEndChild(levelProperties);

    XML_ADD_TEXT_ELEMENT("LevelName", wapWwd->properties.levelName, levelProperties);
    XML_ADD_TEXT_ELEMENT("Author", wapWwd->properties.author, levelProperties);
    XML_ADD_TEXT_ELEMENT("Created", wapWwd->properties.birth, levelProperties);
    XML_ADD_TEXT_ELEMENT("RezFile", wapWwd->properties.rezFile, levelProperties);
    XML_ADD_TEXT_ELEMENT("TileDirectory", wapWwd->properties.imageDirectoryPath, levelProperties);
    XML_ADD_TEXT_ELEMENT("Palette", wapWwd->properties.rezPalettePath, levelProperties);
    XML_ADD_TEXT_ELEMENT("LaunchApp", wapWwd->properties.launchApp, levelProperties);
    XML_ADD_TEXT_ELEMENT("ImageSet1", wapWwd->properties.imageSet1, levelProperties);
    XML_ADD_TEXT_ELEMENT("ImageSet2", wapWwd->properties.imageSet2, levelProperties);
    XML_ADD_TEXT_ELEMENT("ImageSet3", wapWwd->properties.imageSet3, levelProperties);
    XML_ADD_TEXT_ELEMENT("ImageSet4", wapWwd->properties.imageSet4, levelProperties);
    XML_ADD_TEXT_ELEMENT("Prefix1", wapWwd->properties.prefix1, levelProperties);
    XML_ADD_TEXT_ELEMENT("Prefix2", wapWwd->properties.prefix1, levelProperties);
    XML_ADD_TEXT_ELEMENT("Prefix3", wapWwd->properties.prefix1, levelProperties);
    XML_ADD_TEXT_ELEMENT("Prefix4", wapWwd->properties.prefix1, levelProperties);

    XML_ADD_TEXT_ELEMENT("UseZCoords", ToStr((wapWwd->properties.flags & 2) != 0).c_str(), levelProperties);

    TiXmlElement* spawnPos = new TiXmlElement("Spawn");
    spawnPos->SetAttribute("x", wapWwd->properties.startX);
    spawnPos->SetAttribute("y", wapWwd->properties.startY);
    levelProperties->LinkEndChild(spawnPos);

    XML_ADD_TEXT_ELEMENT("PlanesCount", ToStr(wapWwd->properties.numPlanes).c_str(), levelProperties);

    TiXmlElement* tileDescRootElem = new TiXmlElement("TileDescriptions");
    levelProperties->LinkEndChild(tileDescRootElem);
    int numTileDescriptions = wapWwd->tileDescriptionsCount;
    for (int tileDescIdx = 0; tileDescIdx < numTileDescriptions; tileDescIdx++)
    {
        WwdTileDescription& wwdTileDesc = wapWwd->tileDescriptions[tileDescIdx];

        TiXmlElement* tileDescElem = new TiXmlElement("TileDescription");
        tileDescRootElem->LinkEndChild(tileDescElem);

        XML_ADD_TEXT_ELEMENT("TileId", ToStr(tileDescIdx).c_str(), tileDescElem);
        XML_ADD_2_PARAM_ELEMENT("Size", "width", wwdTileDesc.width, "height", wwdTileDesc.height, tileDescElem);

        // This is Monolith's hack which I dont get
        if (levelNumber == 5 && tileDescIdx == 509)
        {
            wwdTileDesc.insideAttrib = WAP_TILE_ATTRIBUTE_CLEAR;
            wwdTileDesc.outsideAttrib = WAP_TILE_ATTRIBUTE_CLEAR;
        }
        // ???????????
        if (levelNumber == 11 && tileDescIdx == 39)
        {
            wwdTileDesc.insideAttrib = WAP_TILE_ATTRIBUTE_CLEAR;
            wwdTileDesc.outsideAttrib = WAP_TILE_ATTRIBUTE_CLEAR;
        }

        if (wwdTileDesc.type == WAP_TILE_TYPE_SINGLE)
        {
            XML_ADD_TEXT_ELEMENT("Type", "single", tileDescElem);
            XML_ADD_TEXT_ELEMENT("InsideAttrib", ToStr(wwdTileDesc.insideAttrib).c_str(), tileDescElem);
            TiXmlElement* rectElem = new TiXmlElement("TileRect");
            rectElem->SetAttribute("left", 0);
            rectElem->SetAttribute("top", 0);
            rectElem->SetAttribute("right", wwdTileDesc.width);
            rectElem->SetAttribute("bottom", wwdTileDesc.height);
            tileDescElem->LinkEndChild(rectElem);
        }
        else
        {
            XML_ADD_TEXT_ELEMENT("Type", "double", tileDescElem);
            XML_ADD_TEXT_ELEMENT("InsideAttrib", ToStr(wwdTileDesc.insideAttrib).c_str(), tileDescElem);
            XML_ADD_TEXT_ELEMENT("OutsideAttrib", ToStr(wwdTileDesc.outsideAttrib).c_str(), tileDescElem);
            TiXmlElement* rectElem = new TiXmlElement("TileRect");
            rectElem->SetAttribute("left", wwdTileDesc.rect.left);
            rectElem->SetAttribute("top", wwdTileDesc.rect.top);
            rectElem->SetAttribute("right", wwdTileDesc.rect.right);
            rectElem->SetAttribute("bottom", wwdTileDesc.rect.bottom);
            tileDescElem->LinkEndChild(rectElem);
        }
    }

    int mainPlaneIdx = -1;
    int actionZ = 0;
    for (uint32 i = 0; i < wapWwd->properties.numPlanes; ++i)
    {
        if (wapWwd->planes[i].properties.flags & WAP_PLANE_FLAG_MAIN_PLANE)
        {
            actionZ = wapWwd->planes[i].properties.coordZ;
            break;
        }
    }

    std::string tileRootDirPath = wapWwd->properties.imageDirectoryPath;
    std::replace(tileRootDirPath.begin(), tileRootDirPath.end(), '\\', '/');
    // Level 2 does not have /LEVEL2/TILES but only LEVEL2/TILES
    if (tileRootDirPath[0] != '/')
    {
        tileRootDirPath.insert(0, "/");
    }

    //---- [Level::Actor type=Plane]
    for (uint16 planeIdx = 0; planeIdx < wapWwd->properties.numPlanes; ++planeIdx)
    {
        WwdPlane wwdPlane = wapWwd->planes[planeIdx];

        TiXmlElement* plane = new TiXmlElement("Actor");
        plane->SetAttribute("Type", "Plane");
        root->LinkEndChild(plane);

        //---- [Level::Actor::PositionComponent::Images]
        INSERT_POSITION_COMPONENT(0, 0, plane);

        TiXmlElement* planeRenderComponentElem = new TiXmlElement("TilePlaneRenderComponent");
        plane->LinkEndChild(planeRenderComponentElem);

        //---- [Level::Actor::TilePlaneRenderComponent::Images]
        // The plane's own tile set (BACK / ACTION / FRONT) as the level file
        // names it; the plane name only when that is missing (edited levels).
        std::string tileDirName;
        if (wwdPlane.properties.imageSetsCount > 0 && wwdPlane.imageSets && wwdPlane.imageSets[0] && wwdPlane.imageSets[0][0])
        {
            tileDirName = wwdPlane.imageSets[0];
            std::transform(tileDirName.begin(), tileDirName.end(), tileDirName.begin(), ::toupper);
        }
        else
        {
            std::string planeName = wwdPlane.properties.name;
            std::transform(planeName.begin(), planeName.end(), planeName.begin(), ::tolower);
            if (planeName == "background") { tileDirName = "BACK"; }
            else if (planeName == "action") { tileDirName = "ACTION"; }
            else if (planeName == "front") { tileDirName = "FRONT"; }
            else
            {
                tileDirName = (wwdPlane.properties.flags & WAP_PLANE_FLAG_MAIN_PLANE) ? "ACTION" : (mainPlaneIdx < 0 ? "BACK" : "FRONT");
                LOG_ERROR("Unknown tile plane name: " + std::string(wwdPlane.properties.name) + ", using " + tileDirName);
            }
        }
        std::string planeImageDirPath = tileRootDirPath + "/" + tileDirName + "/*";
        XML_ADD_TEXT_ELEMENT("ImagePath", planeImageDirPath.c_str(), planeRenderComponentElem);

        //[Level::Actor::TilePlaneRenderComponent::PlaneProperties]
        TiXmlElement* planeProperties = new TiXmlElement("PlaneProperties");
        planeRenderComponentElem->LinkEndChild(planeProperties);

        XML_ADD_TEXT_ELEMENT("PlaneName", wwdPlane.properties.name, planeProperties);
        // Edited WWDs can have multiple named layers on either side of Action.
        // Keep their names and use file order to break ties in Z.
        const int z = wwdPlane.properties.coordZ;
        planeProperties->SetAttribute("behindAction", z < actionZ || (z == actionZ && mainPlaneIdx < 0) ? 1 : 0);

        XML_ADD_TEXT_ELEMENT("MainPlane", ToStr((wwdPlane.properties.flags & WAP_PLANE_FLAG_MAIN_PLANE) != 0).c_str(), planeProperties);
        XML_ADD_TEXT_ELEMENT("NoDraw", ToStr((wwdPlane.properties.flags & WAP_PLANE_FLAG_NO_DRAW) != 0).c_str(), planeProperties);
        XML_ADD_TEXT_ELEMENT("WrappedX", ToStr((wwdPlane.properties.flags & WAP_PLANE_FLAG_X_WRAPPING) != 0).c_str(), planeProperties);
        XML_ADD_TEXT_ELEMENT("WrappedY", ToStr((wwdPlane.properties.flags & WAP_PLANE_FLAG_Y_WRAPPING) != 0).c_str(), planeProperties);
        XML_ADD_TEXT_ELEMENT("TileAutoSized", ToStr((wwdPlane.properties.flags & WAP_PLANE_FLAG_AUTO_TILE_SIZE) != 0).c_str(), planeProperties);

        XML_ADD_TEXT_ELEMENT("TotalTileCount", ToStr(wwdPlane.tilesCount).c_str(), planeProperties);

        TiXmlElement* tileSize = new TiXmlElement("TilePixelSize");
        tileSize->SetAttribute("width", wwdPlane.properties.tilePixelWidth);
        tileSize->SetAttribute("height", wwdPlane.properties.tilePixelHeight);
        planeProperties->LinkEndChild(tileSize);

        TiXmlElement* planeSize = new TiXmlElement("PlanePixelSize");
        planeSize->SetAttribute("width", wwdPlane.properties.pixelWidth);
        planeSize->SetAttribute("height", wwdPlane.properties.pixelHeight);
        planeProperties->LinkEndChild(planeSize);


        TiXmlElement* moveSpeed = new TiXmlElement("MoveSpeedPercentage");
        moveSpeed->SetAttribute("x", wwdPlane.properties.movementPercentX);
        moveSpeed->SetAttribute("y", wwdPlane.properties.movementPercentY);
        planeProperties->LinkEndChild(moveSpeed);

        XML_ADD_TEXT_ELEMENT("FillColor", ToStr(wwdPlane.properties.fillColor).c_str(), planeProperties);
        XML_ADD_TEXT_ELEMENT("ImageSetsCount", ToStr(wwdPlane.properties.imageSetsCount).c_str(), planeProperties);
        XML_ADD_TEXT_ELEMENT("ZCoord", ToStr(wwdPlane.properties.coordZ).c_str(), planeProperties);

        //[Level::Actor::TilePlaneRenderComponent::Tiles]
        TiXmlElement* tiles = new TiXmlElement("Tiles");
        planeRenderComponentElem->LinkEndChild(tiles);

        uint32 tilesCount = wwdPlane.tilesCount;
        int32* pTiles = wwdPlane.tiles;
#if defined(RECLAW_LOWMEM) || defined(__3DS__)
        // (small consoles: an element per tile took tens of MB - the PS2 ran
        // out of memory here; one text of numbers instead)
        {
            std::string text;
            text.reserve(std::min<size_t>((size_t)tilesCount * 4, 65536));
            char num[32];
            for (uint32 first = 0, end; first < tilesCount; first = end)
            {
                end = first + 1;
                while (end < tilesCount && pTiles[end] == pTiles[first]) ++end;
                if (first) text += ' ';
                if (end > first + 1) snprintf(num, sizeof(num), "%d*%u", (int)pTiles[first], (unsigned)(end - first));
                else snprintf(num, sizeof(num), "%d", (int)pTiles[first]);
                text += num;
            }
            tiles->SetAttribute("runs", 1);
            tiles->SetAttribute("compact", 1);
            tiles->LinkEndChild(new TiXmlText(text.c_str()));
        }
#else
        for (uint32 tileIdx = 0; tileIdx < tilesCount; ++tileIdx)
        {
            XML_ADD_TEXT_ELEMENT("Tile", ToStr(pTiles[tileIdx]).c_str(), tiles);
        }
#endif

        if (wwdPlane.properties.flags & WAP_PLANE_FLAG_MAIN_PLANE)
        {
            mainPlaneIdx = planeIdx;
        }
    }

    // There has to be a main plane in the game
    assert(mainPlaneIdx != -1);

    //---- [Level::Actors]
    TiXmlElement* actorsElem = new TiXmlElement("Actors");
    root->LinkEndChild(actorsElem);

    WwdObject* wwdActors = wapWwd->planes[mainPlaneIdx].objects;
    uint32 actorsCount = wapWwd->planes[mainPlaneIdx].objectsCount;

    std::string imagesRootPath = wapWwd->properties.imageSet1;
    std::replace(imagesRootPath.begin(), imagesRootPath.end(), '\\', '/');
    imagesRootPath += '/';
    imagesRootPath.insert(0, 1, '/');

    std::vector<std::string> notLoadedActorList;

    // CLAW.EXE: a boss object's SpeedX/SpeedY is where its gem flies to.
    // (custom levels: every boss has his own; 0,0: it stays where he fell, 0x43e2e0)
    EndLevelPickupComponent::ClearBossGemTargets();
    for (uint32 actorIdx = 0; actorIdx < actorsCount; actorIdx++)
    {
        const WwdObject& o = wwdActors[actorIdx];
        static const char* kBosses[] = { "Raux", "Katherine", "Wolvington", "Gabriel", "Marrow", "Aquatis", "RedTail", "Omar" };
        for (const char* boss : kBosses)
        {
            if (o.logic && strcmp(o.logic, boss) == 0)
            {
                EndLevelPickupComponent::AddBossGemTarget(Point(o.x, o.y), Point(o.speedX, o.speedY));
            }
        }
    }

    if (includeObjects)
    {
        WwdObjectsToXmlRange(wapWwd, levelNumber, root, 0, actorsCount, imagesRootPath, notLoadedActorList);
    }

    if (notLoadedActorList.size() > 0)
    {
        // sort | uniq
        std::sort(notLoadedActorList.begin(), notLoadedActorList.end());
        notLoadedActorList.erase(unique(notLoadedActorList.begin(), notLoadedActorList.end()), notLoadedActorList.end());

        LOG_ERROR("Failed to load certain actors:");
        for (const std::string& actorLogic : notLoadedActorList)
        {
            LOG_ERROR("NOT LOADED: " + actorLogic);
        }

        // A custom level still starts, without these objects (FAIL quits the game)
        BaseGameLogic* pLogic = g_pApp->GetGameLogic();
        if (!(pLogic && pLogic->GetCurrentLevelData() && pLogic->GetCurrentLevelData()->IsCustomLevel()))
        {
            FAIL("Failed to load level " + ToStr(levelNumber) + " due to unimplemented actor prototypes");
        }
    }

    root->LinkEndChild(CreateClawActor(wapWwd));

    // Create HUD
    root->LinkEndChild(CreateHUDElement("/GAME/IMAGES/INTERFACE/TREASURECHEST/*", 150, "/GAME/ANIS/INTERFACE/CHEST.ANI", Point(20, 20), false, false, "score"));
    root->LinkEndChild(CreateHUDElement("/GAME/IMAGES/INTERFACE/STOPWATCH/*", 125, "", Point(20, 60), false, false, "stopwatch", false));
    root->LinkEndChild(CreateHUDElement("/GAME/IMAGES/INTERFACE/HEALTHHEART/*", 125, "", Point(-33, 15), true, false, "health"));
    root->LinkEndChild(CreateHUDElement("/GAME/IMAGES/INTERFACE/WEAPONS/PISTOL/*", 0, "/GAME/ANIS/INTERFACE/PISTOL.ANI", Point(-26, 45), true, false, "pistol", true));
    root->LinkEndChild(CreateHUDElement("/GAME/IMAGES/INTERFACE/WEAPONS/MAGIC/*", 0, "/GAME/ANIS/INTERFACE/MAGIC.ANI", Point(-26, 45), true, false, "magic", false));
    root->LinkEndChild(CreateHUDElement("/GAME/IMAGES/INTERFACE/WEAPONS/DYNAMITE/*", 0, "/GAME/ANIS/INTERFACE/DYNAMITE.ANI", Point(-26, 45), true, false, "dynamite", false));
    root->LinkEndChild(CreateHUDElement("/GAME/IMAGES/INTERFACE/LIVESHEAD/*", 0, "/GAME/ANIS/INTERFACE/LIVES.ANI", Point(-18, 75), true, false, "lives"));

    // Boss Bar
    HUDElementDef def;
    def.imageSet = "/GAME/IMAGES/BOSSBAR/*";
    def.isPositionProtortional = true;
    def.positionProportion = Point(0.5, 0.8);
    def.isAnchoredRight = false;
    def.isAnchoredBottom = false;
    def.HUDElemKey = "bossbar";
    def.isVisible = false;

    root->LinkEndChild(CreateHUDElement(def));

    //xmlDoc.Print();


    //xmlDoc.SaveFile("LEVEL1.xml");
    return root;
}

void FixupWwdObject(WwdObject* pObj, int levelNumber)
{
    std::string logic = pObj->logic;
    std::string image = pObj->imageSet;
}
