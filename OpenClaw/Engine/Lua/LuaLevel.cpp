#include "LuaLevel.h"
#if defined(RECLAW_PSP) && defined(RECLAW_LOWMEM)
#include <malloc.h>
#endif

#include "../SharedDefines.h"
#include "../GameApp/BaseGameApp.h"
#include "../GameApp/BaseGameLogic.h"
#include "../Actor/Actor.h"
#include "../Actor/ActorTemplates.h"
#include "../Actor/Components/PositionComponent.h"
#include "../Actor/Components/RenderComponent.h"
#include "../Actor/Components/KinematicComponent.h"
#include "../Actor/Components/ControllableComponent.h"
#include "../Actor/Components/ControllerComponents/AmmoComponent.h"
#include "../Actor/Components/ControllerComponents/HealthComponent.h"
#include "../Actor/Components/ControllerComponents/LifeComponent.h"
#include "../Actor/Components/ControllerComponents/ScoreComponent.h"
#include "../Events/EventMgr.h"
#include "../Events/Events.h"
#include "../Graphics2D/Image.h"
#include "../Physics/ClawPhysics.h"
#include "../Resource/ResourceCache.h"
#include "../Resource/Loaders/AniLoader.h"
#include "../Resource/Loaders/PidLoader.h"
#if defined(RECLAW_PSP)
#include "../Resource/Loaders/WavLoader.h"
#endif
#include "../Scene/SceneNodes.h"
#include "../UserInterface/HumanView.h"
#include "../Util/Converters.h"
#include "../Util/Util.h"

const char* LuaLogicComponent::g_Name = "LuaLogicComponent";

#if !defined(RECLAW_LUA)

// Platforms without Lua: the objects of scripts are left out of the level
namespace LuaLevel
{
    void Load(const std::string&, const WapWwd*) { }
    void Unload() { }
    bool IsLoaded() { return false; }
    TiXmlElement* ObjectToXml(const WwdObject*) { return NULL; }
    void OnLevelLoaded() { }
}
LuaLogicComponent::~LuaLogicComponent() { }
bool LuaLogicComponent::VInit(TiXmlElement*) { return true; }
void LuaLogicComponent::VPostInit() { }
void LuaLogicComponent::VUpdate(uint32) { }
bool LuaLogicComponent::MeleeTargets(const SDL_Rect&, bool) { return false; }

#else

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

extern "C"
{
#include "../../../ThirdParty/lua51/lua.h"
#include "../../../ThirdParty/lua51/lauxlib.h"
#include "../../../ThirdParty/lua51/lualib.h"
}

namespace fs = std::filesystem;

static const char* const s_Prelude =
#include "LuaPrelude.inc"
;

namespace
{
    lua_State* s_L = NULL;
    int s_Entry = LUA_NOREF;                       // the prelude's table of entry points
    fs::path s_Folder;                             // Custom/NAME
    std::string s_ImageSet1;                       // of the level's .WWD
    std::map<int, LuaLogicComponent*> s_Objects;   // by the script object's id
    std::set<std::string> s_Reported;
    std::map<std::string, ImageMap> s_Images;
    shared_ptr<SceneNode> s_CameraBefore;
    uint32 s_StepMs = 16;
    uint32 s_Time = 0;

    const char* const kLogics =
        " AmbientSound AmmoPowerup AniRope Aquatis BearSailor BossStager BossWarp BreakPlank CannonSwitch Chameleon ConveyorBelt CrabNest"
        " CrazyHook CrumblingPeg CrumblingPegNoRespawn CutThroat Elevator EndOfLevelPowerup Fish Flare FloorSpike FloorSpike2 FloorSpike3"
        " FloorSpike4 GlitterlessPowerup GooVent GroundBlower HealthPowerup HermitCrab Katherine Laser LavaGeyser LavaHand LavaMouth"
        " MagicPowerup Marrow Mercat Officer Omar OneWayStartElevator Parrot PathElevator PegLeg PunkRat Rat Raux RedTailPirate"
        " RobberThief SawBlade SawBlade2 SawBlade3 SawBlade4 Seagull Shake Siren SkullCannon Soldier SpecialPowerup SpringBoard"
        " Stalactite StartElevator StopElevator SuperCheckpoint TigerGuard TogglePeg TogglePeg2 TogglePeg3 TogglePeg4 TowerCannonLeft"
        " TowerCannonRight TownGuard1 TownGuard2 TreasurePowerup TriggerElevator OneWayTriggerElevator StartSteppingStone SteppingStone"
        " OneTimeStartSteppingStone MarrowFloor RedTailSpikes GooCoverup TProjectile WaterRock Wolvington ";
    // Functions the scripts may call that this layer does not have yet
    const char* const kApi = 
        " ActivateDebugText BasePickupsVals BnW CameraToPoint CastGet CastSet ChangeResolution CheatsUsed"
        " ClawGivePowerup ClawJump CreateHUDObject CreatePalette CustomPowerup DirExists Earthquake EnemySound"
        " EscapeMagicChars ExitLevel FileExists Game GetASCIIZ GetAvailableID GetBoss GetCameraPoint GetCameraPos"
        " GetClawAttackType GetClawPath GetCurrentPalette GetCurrentPowerup GetCurrentPowerupTime GetCursesState"
        " GetCursorPos GetDetailsState GetEmptyID GetFPS GetFileSize GetFirstPalette GetFrontPlane GetFullMapPath"
        " GetGameControls GetGameType GetImage GetImgStr GetInterface GetKeyInput GetLevelName GetLogicAddr GetMainPlane"
        " GetMapHeight GetMapName GetMapWidth GetMouseWheelEvent GetMusicState GetMusicTracks GetMusicVolume GetPlane"
        " GetPlayerName GetPlugin GetRealTime GetResolution GetRespawnPoint GetSoundVolume GetTileA GetTreasuresNb"
        " GetVKInput HEX InMapBoundaries IncludeAssets InfosDisplay InputPress InputRelease IsCHCustomLevel"
        " IsCustomLevel JumpToLevel KeyPressed KillClawByDeathTile LevelBasedData LoadAsset LoadAssetB LoadAssetC"
        " LoadAverageCLT LoadBaseLevDefaults LoadCLT LoadFolder LoadLightCLT LoadPaletteFile LoadSingleFile"
        " LoopThroughInterfaces MakeScreenshot MapAnisFolder MapImagesFolder MapMusicFile MapSoundsFolder"
        " MultClawClimbSpeed MultClawSpeed MultiMessage PlanesCount PlayAreaRect PrivateCast"
        " PrivateChamAdd PrivateCopyCast RegisterCheat RemoveSound ReplaceSound ResetMultiMessage RestoreSound"
        " SafeRequire SendMPMessage SendMultiPlayerMessage SetBoss SetBossFightPoint SetCameraPoint SetCameraPos"
        " SetCameraToPointSpeed SetCatnipJumpHeight SetClawFallSpeedCap SetClawsDynamiteDmg SetClawsMagicDmg"
        " SetClawsPistolDmg SetDeathType SetHighDetails SetImgCLT SetImgClt SetImgColor SetImgFlag SetJordanJumpHeight"
        " SetLowDetails SetMusic SetMusicSpeed SetMusicVolume SetNormalJumpHeight SetRespawnPoint SetRunningJumpHeight"
        " SetRunningSpeedTime StopMusic StopSound StunClaw SwapSound _CurrentPowerup _PowerupTime _TeleportX _TeleportY"
        " _chameleon _nResult nRes snRes ";

    bool InList(const char* list, const char* word)
    {
        return word && *word && std::strstr(list, (std::string(" ") + word + " ").c_str()) != NULL;
    }

    std::string Upper(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::toupper(c); });
        return s;
    }

    BaseGameLogic* Logic() { return g_pApp->GetGameLogic(); }
    StrongActorPtr GetActor(int id) { return id > 0 ? MakeStrongPtr(Logic()->VGetActor((uint32)id)) : StrongActorPtr(); }

    template <class T> shared_ptr<T> ClawPart()
    {
        StrongActorPtr pClaw = Logic()->GetClawActor();
        return pClaw ? MakeStrongPtr(pClaw->GetComponent<T>()) : shared_ptr<T>();
    }

    void ReportOnce(const std::string& text)
    {
        if (s_Reported.insert(text).second) LOG_WARNING("Lua: " + text);
    }

    // A file or folder below dir whatever the case of its name ("" when none)
    fs::path FindNoCase(const fs::path& dir, const std::string& name)
    {
        std::error_code ec;
        const std::string wanted = Upper(name);
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            if (Upper(it->path().filename().string()) == wanted) return it->path();
        }
        return fs::path();
    }

    std::vector<char> ReadFile(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return std::vector<char>((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    }

    // FRAME012, BUTTON02, 3 -> 12, 2, 3 (-1: no number)
    int FrameNumber(const std::string& stem)
    {
        size_t begin = stem.size();
        while (begin > 0 && std::isdigit((unsigned char)stem[begin - 1])) --begin;
        // CHECKEDFLAG uses FRAME0001. FrameKey accepts 0..999, regardless of padding.
        while (begin + 1 < stem.size() && stem[begin] == '0') ++begin;
        if (begin == stem.size() || stem.size() - begin > 3) return -1;
        return std::stoi(stem.substr(begin));
    }

    std::string FrameKey(int frame) { return "frame" + Util::ConvertToThreeDigitsString(frame); }

    shared_ptr<Image> LoadBmp(const fs::path& path)
    {
        SDL_Surface* pSurface = SDL_LoadBMP(path.string().c_str());
        if (!pSurface) return shared_ptr<Image>();
        // (as the pictures of the game: colour 0 of the palette is see-through)
        if (pSurface->format->palette) SDL_SetColorKey(pSurface, SDL_TRUE, 0);
        SDL_Texture* pTexture = SDL_CreateTextureFromSurface(g_pApp->GetRenderer(), pSurface);
        SDL_FreeSurface(pSurface);
        return pTexture ? shared_ptr<Image>(new Image(pTexture)) : shared_ptr<Image>();
    }

    // The pictures of an image set: LEVEL_*, GAME_* from the REZ, CUSTOM_* from the level's folder
    const ImageMap& LoadImages(const std::string& set)
    {
        auto found = s_Images.find(set);
        if (found != s_Images.end()) return found->second;
        ImageMap& images = s_Images[set];
        WapPal* pPalette = g_pApp->GetCurrentPalette();

        if (set.compare(0, 7, "CUSTOM_") == 0)
        {
            const fs::path root = FindNoCase(s_Folder, "IMAGES");
            fs::path dir = root.empty() ? root : FindNoCase(root, set.substr(7));
            if (dir.empty() && !root.empty())
            {
                // (A_B: folder B in A)
                dir = root;
                std::stringstream parts(set.substr(7));
                for (std::string part; !dir.empty() && std::getline(parts, part, '_');) dir = FindNoCase(dir, part);
            }
            std::error_code ec;
            if (!dir.empty())
            for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
            {
                const std::string ext = Upper(it->path().extension().string());
                const int frame = FrameNumber(it->path().stem().string());
                if (frame < 0) continue;
                shared_ptr<Image> pImage;
                if (ext == ".BMP") pImage = LoadBmp(it->path());
                else if (ext == ".PID" && pPalette)
                {
                    std::vector<char> data = ReadFile(it->path());
                    if (WapPid* pPid = data.empty() ? NULL : WAP_PidLoadFromData(data.data(), data.size(), pPalette))
                    {
                        pImage.reset(Image::CreateImage(pPid, g_pApp->GetRenderer()));
                        WAP_PidDestroy(pPid);
                    }
                }
                if (pImage) images[FrameKey(frame)] = pImage;
            }
        }
        else
        {
            std::string base, rest;
            if (set.compare(0, 6, "LEVEL_") == 0)
            {
                base = "/LEVEL" + ToStr(Logic()->GetCurrentLevelData()->GetLevelNumber()) + "/IMAGES/";
                rest = set.substr(6);
            }
            else if (set.compare(0, 5, "GAME_") == 0)
            {
                base = "/GAME/IMAGES/";
                rest = set.substr(5);
            }
            else
            {
                // (ACTION, BACK, FRONT: the tiles)
                base = "/LEVEL" + ToStr(Logic()->GetCurrentLevelData()->GetLevelNumber()) + "/TILES/";
                rest = set;
            }
            std::string nested = rest;
            std::replace(nested.begin(), nested.end(), '_', '/');
            for (const std::string& dir : { rest, nested })
            {
                if (dir.empty() || !images.empty()) break;
                for (const std::string& file : g_pApp->GetResourceCache()->GetAllFilesInDirectory((base + dir).c_str()))
                {
                    if (!WildcardMatch("*.pid", file.c_str())) continue;
                    const int frame = FrameNumber(StripPathAndExtension(file));
                    if (frame < 0) continue;
                    if (shared_ptr<Image> pImage = PidResourceLoader::LoadAndReturnImage(file.c_str(), pPalette)) images[FrameKey(frame)] = pImage;
                }
            }
        }
        if (images.empty()) ReportOnce("no pictures: " + set);
        return images;
    }

    int AddActors(TiXmlElement& root)
    {
        int first = 0;
        for (TiXmlElement* pElem = root.FirstChildElement("Actor"); pElem; pElem = pElem->NextSiblingElement("Actor"))
        {
            StrongActorPtr pActor = Logic()->VCreateActor(pElem, NULL);
            if (!pActor) continue;
            IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_New_Actor(pActor->GetGUID())));
            if (!first) first = (int)pActor->GetGUID();
        }
        return first;
    }

    void AddText(TiXmlElement* pParent, const char* name, const std::string& text)
    {
        TiXmlElement* pElem = new TiXmlElement(name);
        pElem->LinkEndChild(new TiXmlText(text.c_str()));
        pParent->LinkEndChild(pElem);
    }

    TiXmlElement* MakeActorXml(int id, const std::string& name, int x, int y, int z, bool mirrored, bool inverted)
    {
        TiXmlElement* pActor = new TiXmlElement("Actor");
        pActor->SetAttribute("Type", ("Lua:" + name).c_str());
        pActor->LinkEndChild(CreatePositionComponent(x, y));

        TiXmlElement* pRender = new TiXmlElement("ActorRenderComponent");
        AddText(pRender, "Visible", "true");
        AddText(pRender, "Mirrored", mirrored ? "true" : "false");
        AddText(pRender, "Inverted", inverted ? "true" : "false");
        AddText(pRender, "ZCoord", ToStr(z));
        pActor->LinkEndChild(pRender);

        TiXmlElement* pKinematic = new TiXmlElement("KinematicComponent");
        for (const char* param : { "Speed", "MinPosition", "MaxPosition" })
        {
            XML_ADD_2_PARAM_ELEMENT(param, "x", 0, "y", 0, pKinematic);
        }
        pActor->LinkEndChild(pKinematic);

        TiXmlElement* pLogic = new TiXmlElement("LuaLogicComponent");
        AddText(pLogic, "ObjectId", ToStr(id));
        pActor->LinkEndChild(pLogic);
        return pActor;
    }

    //------------------------------------------------------------------ Lua -> engine ("__native")
    // No C++ object with a destructor may be alive where Lua can raise an error:
    // the arguments are taken with lua_to* (no errors), never luaL_check*.

    const char* Str(lua_State* L, int i) { const char* s = lua_tostring(L, i); return s ? s : ""; }
    int Int(lua_State* L, int i) { return (int)lua_tonumber(L, i); }

    int FieldInt(lua_State* L, int t, const char* name)
    {
        lua_getfield(L, t, name);
        const int v = Int(L, -1);
        lua_pop(L, 1);
        return v;
    }
    int FlagsField(lua_State* L, int t, const char* name)
    {
        lua_getfield(L, t, name);
        int v = 0;
        if (lua_istable(L, -1)) v = FieldInt(L, lua_gettop(L), "flags");
        lua_pop(L, 1);
        return v;
    }
    WwdRect FieldRect(lua_State* L, int t, const char* name)
    {
        WwdRect r;
        std::memset(&r, 0, sizeof(r));
        lua_getfield(L, t, name);
        if (lua_istable(L, -1))
        {
            const int i = lua_gettop(L);
            r.left = FieldInt(L, i, "Left");
            r.top = FieldInt(L, i, "Top");
            r.right = FieldInt(L, i, "Right");
            r.bottom = FieldInt(L, i, "Bottom");
        }
        lua_pop(L, 1);
        return r;
    }

    int N_missing(lua_State* L) { ReportOnce(std::string("not supported yet: ") + Str(L, 1)); return 0; }
    int N_error(lua_State* L) { LOG_ERROR(std::string("Lua: ") + Str(L, 1)); return 0; }
    int N_text(lua_State* L)
    {
        if (HumanView* pView = g_pApp->GetHumanView()) pView->ShowToast(Str(L, 1));
        return 0;
    }
    int N_isLogic(lua_State* L) { lua_pushboolean(L, lua_type(L, 1) == LUA_TSTRING && InList(kLogics, lua_tostring(L, 1))); return 1; }
    int N_isApi(lua_State* L) { lua_pushboolean(L, lua_type(L, 1) == LUA_TSTRING && InList(kApi, lua_tostring(L, 1))); return 1; }
    int N_step(lua_State* L) { lua_pushnumber(L, s_StepMs); return 1; }
    int N_time(lua_State* L) { lua_pushnumber(L, s_Time); return 1; }
    int N_folder(lua_State* L) { lua_pushstring(L, s_Folder.string().c_str()); return 1; }
    int N_input(lua_State* L) { ReportOnce("not supported yet: GetInput"); lua_pushnumber(L, 0); return 1; }
    int N_deaths(lua_State* L) { ReportOnce("not supported yet: Attempt"); lua_pushnumber(L, 1); return 1; }

    // setImages(id, set) -> { frame numbers }
    int N_setImages(lua_State* L)
    {
        std::vector<int> frames;
        auto it = s_Objects.find(Int(L, 1));
        if (it != s_Objects.end())
        {
            const ImageMap& images = LoadImages(Str(L, 2));
            it->second->SetImages(images);
            for (auto& image : images) frames.push_back(std::stoi(image.first.substr(5)));
        }
        std::sort(frames.begin(), frames.end());
        lua_newtable(L);
        for (size_t i = 0; i < frames.size(); ++i)
        {
            lua_pushnumber(L, frames[i]);
            lua_rawseti(L, -2, (int)i + 1);
        }
        return 1;
    }

    // loadAni(name) -> { { image, ms, sound } ... } or nil
    int N_loadAni(lua_State* L)
    {
        WapAni* pAni = NULL;
        {
            std::string name = Str(L, 1), path;
            if (name.compare(0, 6, "LEVEL_") == 0) path = "/LEVEL" + ToStr(Logic()->GetCurrentLevelData()->GetLevelNumber()) + "/ANIS/" + name.substr(6);
            else if (name.compare(0, 5, "GAME_") == 0) path = "/GAME/ANIS/" + name.substr(5);
            for (int nested = 0; nested < 2 && !path.empty() && !pAni; ++nested)
            {
                if (nested) std::replace(path.begin(), path.end(), '_', '/');
                if (!g_pApp->GetResourceCache()->Match(path + ".ANI").empty()) pAni = AniResourceLoader::LoadAndReturnAni((path + ".ANI").c_str());
            }
        }
        if (!pAni || pAni->animationFramesCount == 0) return 0;
        lua_newtable(L);
        for (uint32 i = 0; i < pAni->animationFramesCount; ++i)
        {
            lua_newtable(L);
            lua_pushnumber(L, pAni->animationFrames[i].imageFileId); lua_setfield(L, -2, "image");
            lua_pushnumber(L, pAni->animationFrames[i].duration); lua_setfield(L, -2, "ms");
            if (pAni->animationFrames[i].eventFilePath && *pAni->animationFrames[i].eventFilePath)
            {
                lua_pushstring(L, pAni->animationFrames[i].eventFilePath); lua_setfield(L, -2, "sound");
            }
            lua_rawseti(L, -2, (int)i + 1);
        }
        return 1;
    }

    // createActor(id, name, x, y, z): an object made by a script
    int N_createActor(lua_State* L)
    {
        TiXmlElement root("Objects");
        root.LinkEndChild(MakeActorXml(Int(L, 1), Str(L, 2), Int(L, 3), Int(L, 4), Int(L, 5), false, false));
        AddActors(root);
        return 0;
    }

    // spawn(logic, fields, x, y) -> actor id: an object with a logic of the game
    int N_spawn(lua_State* L)
    {
#if defined(RECLAW_PSP) && defined(RECLAW_LOWMEM)
        // A wave builds XML and physics bodies before its first update.
        // Leave space for these small allocations on a crowded PSP heap.
        for (;;)
        {
            const auto heap = mallinfo();
            if (heap.uordblks < 14 * 1024 * 1024 || heap.fordblks >= 384 * 1024 ||
                !ResourceCache::GiveBackMemory()) break;
        }
#endif
        int actorId = 0;
        {
            std::string logic = Str(L, 1), image, name, sound;
            lua_getfield(L, 2, "__image"); image = Str(L, -1); lua_pop(L, 1);
            lua_getfield(L, 2, "__name"); name = Str(L, -1); lua_pop(L, 1);

            WwdObject o;
            std::memset(&o, 0, sizeof(o));
            o.name = &name[0]; o.logic = &logic[0]; o.imageSet = &image[0]; o.sound = &sound[0];
            o.nameLength = (uint32)name.size(); o.logicLength = (uint32)logic.size(); o.imageSetLength = (uint32)image.size();
            o.id = FieldInt(L, 2, "ID");
            o.x = Int(L, 3); o.y = Int(L, 4); o.z = FieldInt(L, 2, "Z"); o.i = FieldInt(L, 2, "I");
            o.addFlags = FlagsField(L, 2, "Flags"); o.drawFlags = FlagsField(L, 2, "DrawFlags"); o.userFlags = FieldInt(L, 2, "UserFlags");
            o.score = FieldInt(L, 2, "Score"); o.points = FieldInt(L, 2, "Points"); o.powerup = FieldInt(L, 2, "Powerup");
            o.damage = FieldInt(L, 2, "Damage"); o.smarts = FieldInt(L, 2, "Smarts"); o.health = FieldInt(L, 2, "Health");
            o.moveRect = FieldRect(L, 2, "MoveRect"); o.hitRect = FieldRect(L, 2, "HitRect"); o.attackRect = FieldRect(L, 2, "AttackRect");
            o.clipRect = FieldRect(L, 2, "ClipRect"); o.userRect1 = FieldRect(L, 2, "UserRect1"); o.userRect2 = FieldRect(L, 2, "UserRect2");
            o.minX = FieldInt(L, 2, "XMin"); o.maxX = FieldInt(L, 2, "XMax"); o.minY = FieldInt(L, 2, "YMin"); o.maxY = FieldInt(L, 2, "YMax");
            o.speedX = FieldInt(L, 2, "SpeedX"); o.speedY = FieldInt(L, 2, "SpeedY");
            o.tweakX = FieldInt(L, 2, "XTweak"); o.tweakY = FieldInt(L, 2, "YTweak");
            o.counter = FieldInt(L, 2, "Counter"); o.speed = FieldInt(L, 2, "Speed");
            o.width = FieldInt(L, 2, "Width"); o.height = FieldInt(L, 2, "Height");
            o.direction = FieldInt(L, 2, "Direction"); o.faceDir = FieldInt(L, 2, "FacingDir");
            o.timeDelay = FieldInt(L, 2, "TimeDelay"); o.frameDelay = FieldInt(L, 2, "FrameDelay");

            // a level of this one object
            WwdPlane plane;
            std::memset(&plane, 0, sizeof(plane));
            plane.properties.flags = WAP_PLANE_FLAG_MAIN_PLANE;
            plane.objects = &o;
            plane.objectsCount = 1;
            WapWwd level;
            std::memset(&level, 0, sizeof(level));
            level.properties.numPlanes = 1;
            std::strncpy(level.properties.imageSet1, s_ImageSet1.c_str(), sizeof(level.properties.imageSet1) - 1);
            level.planes = &plane;

            TiXmlElement root("Objects");
            try
            {
                WwdObjectsToXml(&level, Logic()->GetCurrentLevelData()->GetLevelNumber(), &root, 0, 1);
                actorId = AddActors(root);
            }
            catch (const std::exception& e)
            {
                LOG_ERROR("Lua: " + logic + " could not be made: " + e.what());
            }
            if (!actorId) ReportOnce("nothing made for logic " + logic);
        }
        lua_pushnumber(L, actorId);
        return 1;
    }

    // actorState(actor id) -> alive, x, y, health, has health
    int N_actorState(lua_State* L)
    {
        double x = 0, y = 0;
        int health = 0;
        bool alive = false, hasHealth = false;
        if (StrongActorPtr pActor = GetActor(Int(L, 1)))
        {
            alive = true;
            if (auto pPosition = pActor->GetPositionComponent()) { x = pPosition->GetX(); y = pPosition->GetY(); }
            if (auto pHealth = MakeStrongPtr(pActor->GetComponent<HealthComponent>())) { hasHealth = true; health = pHealth->GetHealth(); }
        }
        lua_pushboolean(L, alive);
        lua_pushnumber(L, x);
        lua_pushnumber(L, y);
        lua_pushnumber(L, health);
        lua_pushboolean(L, hasHealth);
        return 5;
    }

    int N_moveActor(lua_State* L)
    {
        if (StrongActorPtr pActor = GetActor(Int(L, 1)))
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Teleport_Actor(pActor->GetGUID(), Point(lua_tonumber(L, 2), lua_tonumber(L, 3)))));
        return 0;
    }
    int N_destroyActor(lua_State* L)
    {
        if (StrongActorPtr pActor = GetActor(Int(L, 1)))
            IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Destroy_Actor(pActor->GetGUID())));
        return 0;
    }

    // claw() -> x, y, health, score
    int N_claw(lua_State* L)
    {
        auto pPosition = ClawPart<PositionComponent>();
        auto pHealth = ClawPart<HealthComponent>();
        auto pScore = ClawPart<ScoreComponent>();
        lua_pushnumber(L, pPosition ? pPosition->GetX() : 0);
        lua_pushnumber(L, pPosition ? pPosition->GetY() : 0);
        lua_pushnumber(L, pHealth ? pHealth->GetHealth() : 0);
        lua_pushnumber(L, pScore ? (double)pScore->GetScore() : 0);
        return 4;
    }
    int N_moveClaw(lua_State* L)
    {
        if (StrongActorPtr pClaw = Logic()->GetClawActor())
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Teleport_Actor(pClaw->GetGUID(), Point(lua_tonumber(L, 1), lua_tonumber(L, 2)))));
        return 0;
    }
    int N_setHealth(lua_State* L)
    {
        auto pHealth = ClawPart<HealthComponent>();
        auto pPosition = ClawPart<PositionComponent>();
        if (pHealth && pPosition && Int(L, 1) != pHealth->GetHealth())
            pHealth->AddHealth(Int(L, 1) - pHealth->GetHealth(), DamageType_None, pPosition->GetPosition(), INVALID_ACTOR_ID);
        return 0;
    }
    int N_damageClaw(lua_State* L)
    {
        auto pHealth = ClawPart<HealthComponent>();
        auto pPosition = ClawPart<PositionComponent>();
        if (pHealth && pPosition && Int(L, 1) > 0)
            pHealth->AddHealth(-Int(L, 1), DamageType_MeleeAttack, pPosition->GetPosition(), INVALID_ACTOR_ID);
        return 0;
    }
    int N_freezeClaw(lua_State* L)
    {
        const bool freeze = lua_toboolean(L, 1) != 0;
        if (auto pControl = ClawPart<ClawControllableComponent>())
        {
            pControl->SetFrozen(freeze);
            if (freeze) Logic()->VGetGamePhysics()->VSetLinearSpeedEx(Logic()->GetClawActor()->GetGUID(), Point(0, 0));
        }
        return 0;
    }
    // player(field [, value]) -> value
    int N_player(lua_State* L)
    {
        const char* field = Str(L, 1);
        const bool set = lua_isnumber(L, 2) != 0;
        const int value = std::max(0, Int(L, 2));
        int now = 0;
        if (std::strcmp(field, "Lives") == 0)
        {
            if (auto pLives = ClawPart<LifeComponent>())
            {
                if (set) pLives->SetCurrentLives((uint32)value);
                now = pLives->GetLives();
            }
        }
        else if (auto pAmmo = ClawPart<AmmoComponent>())
        {
            const AmmoType type = field[0] == 'P' ? AmmoType_Pistol : field[0] == 'M' ? AmmoType_Magic : AmmoType_Dynamite;
            if (set) pAmmo->SetAmmo(type, value);
            now = (int)pAmmo->GetRemainingAmmo(type);
        }
        lua_pushnumber(L, now);
        return 1;
    }
    int N_clawIsOn(lua_State* L)
    {
        auto it = s_Objects.find(Int(L, 1));
        bool on = it != s_Objects.end() && it->second->IsClawOn();
        // (the lift a logic of the game made in its place)
        if (StrongActorPtr pNative = on ? StrongActorPtr() : GetActor(Int(L, 2)))
        {
            auto pKinematic = MakeStrongPtr(pNative->GetComponent<KinematicComponent>());
            on = pKinematic && pKinematic->IsCarryingClaw();
        }
        lua_pushboolean(L, on);
        return 1;
    }

    // camera(actor id, object id), camera(nil): back to Claw
    int N_camera(lua_State* L)
    {
        HumanView* pView = g_pApp->GetHumanView();
        shared_ptr<CameraNode> pCamera = pView ? pView->GetCamera() : shared_ptr<CameraNode>();
        if (!pCamera) return 0;
        StrongActorPtr pTarget = GetActor(Int(L, 1));
        if (!pTarget)
        {
            auto it = s_Objects.find(Int(L, 2));
            if (it != s_Objects.end()) pTarget = it->second->GetOwnerActor();
        }
        auto pRender = pTarget ? MakeStrongPtr(pTarget->GetComponent<ActorRenderComponent>()) : shared_ptr<ActorRenderComponent>();
        if (pRender)
        {
            if (!s_CameraBefore) s_CameraBefore = pCamera->GetTarget();
            pCamera->SetTarget(pRender->GetScneNodePublicTest());
        }
        else if (s_CameraBefore)
        {
            pCamera->SetTarget(s_CameraBefore);
            s_CameraBefore.reset();
        }
        return 0;
    }
    int N_onScreen(lua_State* L)
    {
        bool visible = true;
        HumanView* pView = g_pApp->GetHumanView();
        if (shared_ptr<CameraNode> pCamera = pView ? pView->GetCamera() : shared_ptr<CameraNode>())
        {
            const Point pos = pCamera->GetPosition();
            const double x = lua_tonumber(L, 1), y = lua_tonumber(L, 2), margin = lua_tonumber(L, 3);
            visible = x > pos.x - margin && x < pos.x + pCamera->GetWidth() + margin && y > pos.y - margin && y < pos.y + pCamera->GetHeight() + margin;
        }
        lua_pushboolean(L, visible);
        return 1;
    }

    bool IsPickup(int type) { return type > PickupType_None && type < PickupType_Max; }
    int N_pickup(lua_State* L)
    {
        if (IsPickup(Int(L, 1))) ActorTemplates::CreateActorPickup(PickupType(Int(L, 1)), Point(lua_tonumber(L, 2), lua_tonumber(L, 3)));
        else ReportOnce("no such goodie: " + ToStr(Int(L, 1)));
        return 0;
    }
    int N_treasure(lua_State* L)
    {
        if (IsPickup(Int(L, 1)) && Int(L, 2) > 0) Logic()->GetCurrentLevelData()->AddTotalPickups(PickupType(Int(L, 1)), Int(L, 2));
        return 0;
    }
    int N_sound(lua_State* L)
    {
        std::string name = Str(L, 1), path;
        if (name.compare(0, 6, "LEVEL_") == 0) path = "/LEVEL" + ToStr(Logic()->GetCurrentLevelData()->GetLevelNumber()) + "/SOUNDS/" + name.substr(6);
        else if (name.compare(0, 5, "GAME_") == 0) path = "/GAME/SOUNDS/" + name.substr(5);
        else if (name.compare(0, 5, "CLAW_") == 0) path = "/CLAW/SOUNDS/" + name.substr(5);
        for (int nested = 0; nested < 2 && !path.empty(); ++nested)
        {
            if (nested) std::replace(path.begin(), path.end(), '_', '/');
            if (!g_pApp->GetResourceCache()->Match(path + ".WAV").empty())
            {
                Util::PlaySimpleSound(path + ".WAV");
                return 0;
            }
        }
        ReportOnce("no sound: " + name);
        return 0;
    }

    const luaL_Reg kNative[] =
    {
        { "missing", N_missing }, { "error", N_error }, { "text", N_text }, { "isLogic", N_isLogic }, { "isApi", N_isApi },
        { "step", N_step }, { "time", N_time }, { "folder", N_folder }, { "input", N_input }, { "deaths", N_deaths },
        { "setImages", N_setImages }, { "loadAni", N_loadAni }, { "createActor", N_createActor }, { "spawn", N_spawn },
        { "actorState", N_actorState }, { "moveActor", N_moveActor }, { "destroyActor", N_destroyActor },
        { "claw", N_claw }, { "moveClaw", N_moveClaw }, { "setHealth", N_setHealth }, { "damageClaw", N_damageClaw },
        { "player", N_player }, { "freezeClaw", N_freezeClaw }, { "clawIsOn", N_clawIsOn }, { "camera", N_camera }, { "onScreen", N_onScreen },
        { "pickup", N_pickup }, { "treasure", N_treasure }, { "sound", N_sound }, { NULL, NULL }
    };

    //------------------------------------------------------------------ engine -> Lua

    // A script that never ends must not hang the game
    void OnTooLong(lua_State* L, lua_Debug*) { luaL_error(L, "the script runs too long"); }

    // The entry point of that name on the stack; false when no scripts are loaded
    bool PushEntry(const char* name)
    {
        if (!s_L) return false;
        lua_rawgeti(s_L, LUA_REGISTRYINDEX, s_Entry);
        lua_getfield(s_L, -1, name);
        lua_remove(s_L, -2);
        return true;
    }
    bool Call(int args, int results)
    {
        lua_Hook before = lua_gethook(s_L);
        if (!before) lua_sethook(s_L, OnTooLong, LUA_MASKCOUNT, 20000000);
        const bool ok = lua_pcall(s_L, args, results, 0) == 0;
        if (!before) lua_sethook(s_L, NULL, 0, 0);
        if (!ok)
        {
            LOG_ERROR(std::string("Lua: ") + Str(s_L, -1));
            lua_pop(s_L, 1);
        }
        return ok;
    }

    void SetInt(const char* name, double v) { lua_pushnumber(s_L, v); lua_setfield(s_L, -2, name); }
    void SetRect(const char* name, const WwdRect& r)
    {
        if (!r.left && !r.top && !r.right && !r.bottom) return;
        lua_newtable(s_L);
        SetInt("Left", (int32_t)r.left); SetInt("Top", (int32_t)r.top); SetInt("Right", (int32_t)r.right); SetInt("Bottom", (int32_t)r.bottom);
        lua_setfield(s_L, -2, name);
    }

    // LOGICS/*.lua; a script in a subfolder is named Folder:Script
    void AddScripts(const fs::path& dir, const std::string& prefix, std::map<std::string, fs::path>& scripts, int depth)
    {
        std::error_code ec;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            std::error_code ec2;
            const std::string name = it->path().stem().string();
            if (it->is_directory(ec2)) { if (depth < 4) AddScripts(it->path(), prefix + it->path().filename().string() + ":", scripts, depth + 1); }
            else if (Upper(it->path().extension().string()) == ".LUA") scripts[prefix + name] = it->path();
        }
    }
}

namespace LuaLevel
{
    bool IsLoaded() { return s_L != NULL; }

    void Unload()
    {
        if (!s_L) return;
        lua_close(s_L);
        s_L = NULL;
        s_Entry = LUA_NOREF;
        s_Objects.clear();
        s_Images.clear();
        s_Reported.clear();
        s_CameraBefore.reset();
#if defined(RECLAW_PSP)
        WavResourceLoader::ReserveCustomAmbience(false);
#endif
    }

    void Load(const std::string& wwdPath, const WapWwd* pWwd)
    {
        Unload();
        s_Folder = fs::path(wwdPath).replace_extension();
        std::error_code ec;
        if (!fs::is_directory(s_Folder, ec)) s_Folder = FindNoCase(fs::path(wwdPath).parent_path(), fs::path(wwdPath).stem().string());
        const fs::path logics = s_Folder.empty() ? fs::path() : FindNoCase(s_Folder, "LOGICS");
        std::map<std::string, fs::path> scripts;
        if (!logics.empty()) AddScripts(logics, "", scripts, 0);
        if (scripts.empty()) return;

        s_ImageSet1 = pWwd->properties.imageSet1;
        s_Time = 0;
        s_L = luaL_newstate();
        if (!s_L) return;
#if defined(RECLAW_PSP)
        if (!WavResourceLoader::ReserveCustomAmbience(true))
            LOG_WARNING("PSP audio: could not reserve custom ambience buffer");
#endif
        const luaL_Reg libs[] = { { "", luaopen_base }, { LUA_TABLIBNAME, luaopen_table }, { LUA_STRLIBNAME, luaopen_string },
                                  { LUA_MATHLIBNAME, luaopen_math }, { LUA_DBLIBNAME, luaopen_debug } };
        for (const luaL_Reg& lib : libs)
        {
            lua_pushcfunction(s_L, lib.func);
            lua_pushstring(s_L, lib.name);
            lua_call(s_L, 1, 0);
        }
        lua_newtable(s_L);
        luaL_register(s_L, NULL, kNative);
        lua_setglobal(s_L, "__native");
        if (luaL_loadbuffer(s_L, s_Prelude, std::strlen(s_Prelude), "=ReClaw") != 0 || lua_pcall(s_L, 0, 1, 0) != 0)
        {
            LOG_ERROR(std::string("Lua: ") + Str(s_L, -1));
            Unload();
            return;
        }
        s_Entry = luaL_ref(s_L, LUA_REGISTRYINDEX);

        // main.lua first: the others see its globals
        std::vector<std::pair<std::string, fs::path>> ordered(scripts.begin(), scripts.end());
        std::stable_partition(ordered.begin(), ordered.end(), [](const std::pair<std::string, fs::path>& s) { return Upper(s.first) == "MAIN"; });
        int loaded = 0;
        for (auto& script : ordered)
        {
            const std::vector<char> code = ReadFile(script.second);
            // (compiled chunks are not checked by Lua 5.1: a broken one could do anything)
            size_t begin = code.size() >= 3 && std::memcmp(code.data(), "\xEF\xBB\xBF", 3) == 0 ? 3 : 0;
            if (begin == code.size() || code[begin] == LUA_SIGNATURE[0]) { ReportOnce("not a text script: " + script.first); continue; }
            if (!PushEntry("script")) return;
            lua_pushstring(s_L, script.first.c_str());
            if (luaL_loadbuffer(s_L, code.data() + begin, code.size() - begin, ("=" + script.first + ".lua").c_str()) != 0)
            {
                LOG_ERROR(std::string("Lua: ") + Str(s_L, -1));
                lua_pop(s_L, 3);
                continue;
            }
            if (Call(2, 0)) ++loaded;
        }
        LOG_WARNING("Lua: " + ToStr(loaded) + " of " + ToStr((int)ordered.size()) + " scripts of the level loaded");
    }

    TiXmlElement* ObjectToXml(const WwdObject* o)
    {
        if (!PushEntry("has")) return NULL;
        lua_pushstring(s_L, o->name);
        if (!Call(1, 1)) return NULL;
        const bool known = lua_toboolean(s_L, -1) != 0;
        lua_pop(s_L, 1);
        if (!known) { ReportOnce(std::string("no script for the object ") + o->name); return NULL; }

        PushEntry("object");
        lua_newtable(s_L);
        SetInt("ID", o->id); SetInt("X", o->x); SetInt("Y", o->y); SetInt("Z", o->z);
        if (o->i > 0) SetInt("I", o->i);
        SetInt("Flags", o->addFlags); SetInt("DrawFlags", o->drawFlags); SetInt("UserFlags", o->userFlags);
        SetInt("Score", o->score); SetInt("Points", o->points); SetInt("Powerup", o->powerup); SetInt("Damage", o->damage);
        SetInt("Smarts", o->smarts); SetInt("Health", o->health);
        SetRect("MoveRect", o->moveRect); SetRect("HitRect", o->hitRect); SetRect("AttackRect", o->attackRect);
        SetRect("ClipRect", o->clipRect); SetRect("UserRect1", o->userRect1); SetRect("UserRect2", o->userRect2);
        SetInt("XMin", o->minX); SetInt("XMax", o->maxX); SetInt("YMin", o->minY); SetInt("YMax", o->maxY);
        SetInt("SpeedX", o->speedX); SetInt("SpeedY", o->speedY); SetInt("XTweak", o->tweakX); SetInt("YTweak", o->tweakY);
        SetInt("Counter", o->counter); SetInt("Speed", o->speed); SetInt("Width", o->width); SetInt("Height", o->height);
        SetInt("Direction", o->direction); SetInt("FacingDir", o->faceDir); SetInt("TimeDelay", o->timeDelay); SetInt("FrameDelay", o->frameDelay);
        SetInt("ObjectTypeFlags", o->objectType); SetInt("HitTypeFlags", o->hitTypeFlags);
        SetInt("MoveResX", o->moveResX); SetInt("MoveResY", o->moveResY);
        lua_newtable(s_L);
        const int user[8] = { o->userValue1, o->userValue2, o->userValue3, o->userValue4, o->userValue5, o->userValue6, o->userValue7, o->userValue8 };
        for (int i = 0; i < 8; ++i) { lua_pushnumber(s_L, user[i]); lua_rawseti(s_L, -2, i + 1); }
        lua_setfield(s_L, -2, "User");
        lua_pushstring(s_L, o->name);
        lua_pushstring(s_L, o->imageSet);
        if (!Call(3, 1)) return NULL;
        const int id = Int(s_L, -1);
        lua_pop(s_L, 1);
        return MakeActorXml(id, o->name, o->x, o->y, o->z, (o->drawFlags & WAP_OBJECT_DRAW_FLAG_MIRROR) != 0,
                            (o->drawFlags & WAP_OBJECT_DRAW_FLAG_INVERT) != 0);
    }

    void OnLevelLoaded()
    {
        if (PushEntry("loaded"))
        {
            Call(0, 0);
#if defined(RECLAW_LOWMEM)
            lua_gc(s_L, LUA_GCCOLLECT, 0);
            LOG_WARNING("Lua: " + ToStr((int)s_Objects.size()) + " scripted actors, " +
                        ToStr(lua_gc(s_L, LUA_GCCOUNT, 0)) + " KiB");
#endif
        }
    }
}

//=====================================================================================================================
// LuaLogicComponent
//=====================================================================================================================

LuaLogicComponent::~LuaLogicComponent()
{
    auto it = s_Objects.find(m_Id);
    if (it != s_Objects.end() && it->second == this) s_Objects.erase(it);
}

bool LuaLogicComponent::VInit(TiXmlElement* pData)
{
    ParseValueFromXmlElem(&m_Id, pData->FirstChildElement("ObjectId"));
    return m_Id > 0;
}

void LuaLogicComponent::VPostInit()
{
    m_pPosition = m_pOwner->GetPositionComponent().get();
    m_pRender = MakeStrongPtr(m_pOwner->GetComponent<ActorRenderComponent>()).get();
    m_pKinematic = MakeStrongPtr(m_pOwner->GetComponent<KinematicComponent>()).get();
    m_pKinematic->SetScripted();
    s_Objects[m_Id] = this;
    if (PushEntry("ready"))
    {
        lua_pushnumber(s_L, m_Id);
        Call(1, 0);
    }
}

void LuaLogicComponent::SetImages(const ImageMap& images) { m_pRender->SetImages(images); }
bool LuaLogicComponent::IsClawOn() const { return m_pKinematic->IsCarryingClaw(); }

bool LuaLogicComponent::MeleeTargets(const SDL_Rect& attack, bool strike)
{
    bool found = false;
    for (const auto& entry : s_Objects)
    {
        auto* object = entry.second;
        SDL_Rect box = object->m_HitRect;
        if (object->m_Gone || box.w <= 0 || box.h <= 0) continue;
        const Point pos = object->m_pPosition->GetPosition();
        box.x += (int)pos.x;
        box.y += (int)pos.y;
        if (!SDL_HasIntersection(&box, &attack)) continue;
        if (!strike) return true;
        // Deliver hit() from the next script step, outside the actor traversal.
        object->m_Struck = true;
        found = true;
    }
    return found;
}

void LuaLogicComponent::MakeGround(const SDL_Rect& rect)
{
    ActorBodyDef body;
    body.pActor = m_pOwner;
    body.bodyType = b2_kinematicBody;
    body.position = m_pPosition->GetPosition();
    body.size = Point(rect.w, rect.h);
    body.collisionFlag = CollisionFlag_None;
    body.collisionMask = 0;
    ActorFixtureDef part;
    part.size = Point(rect.w, rect.h);
    part.offset = Point(rect.x + rect.w / 2.0, rect.y + rect.h / 2.0);
    part.fixtureType = FixtureType_Ground;
    part.collisionFlag = CollisionFlag(CollisionFlag_All | CollisionFlag_Ground);
    part.collisionMask = CollisionFlag_Controller | CollisionFlag_Pickup | CollisionFlag_DynamicActor;
    body.fixtureList.push_back(part);
    Logic()->VGetGamePhysics()->VAddActorBody(&body);
    m_HasGround = true;
}

void LuaLogicComponent::VUpdate(uint32 msDiff)
{
    if (m_Gone || msDiff == 0 || !PushEntry("step")) return;
    s_StepMs = msDiff;
    // (one clock for all objects: the first of them moves it)
    if (s_Objects.begin()->second == this) s_Time += msDiff;

    lua_pushnumber(s_L, m_Id);
    lua_pushboolean(s_L, m_Struck);
    m_Struck = false;
    if (!Call(2, 13)) { m_Gone = true; return; }
    const int top = lua_gettop(s_L) - 12;
    m_Gone = lua_toboolean(s_L, top) != 0;
    const Point target(lua_tonumber(s_L, top + 1), lua_tonumber(s_L, top + 2));
    const int frame = Int(s_L, top + 3);
    const bool hidden = lua_toboolean(s_L, top + 4) != 0;
    const bool mirror = lua_toboolean(s_L, top + 5) != 0;
    const bool invert = lua_toboolean(s_L, top + 6) != 0;
    const bool ground = (Int(s_L, top + 7) & 128) != 0;
    const bool hittable = Int(s_L, top + 8) != 0;
    const SDL_Rect rect = { Int(s_L, top + 9), Int(s_L, top + 10), Int(s_L, top + 11) - Int(s_L, top + 9), Int(s_L, top + 12) - Int(s_L, top + 10) };
    lua_settop(s_L, top - 1);
    if (m_Gone)
    {
        IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Destroy_Actor(m_pOwner->GetGUID())));
        return;
    }

    if (frame >= 0 && frame < 1000)
    {
        const std::string key = FrameKey(frame);
        if (key != m_pRender->GetCurrentImageName() && m_pRender->HasImage(key)) m_pRender->SetImage(key);
    }
    m_pRender->SetVisible(!hidden);
    m_pRender->SetMirrored(mirror);
    m_pRender->SetInverted(invert);

    m_HitRect = hittable ? rect : SDL_Rect{};
    if (!m_HasGround && ground && rect.w > 0 && rect.h > 0) MakeGround(rect);

    const Point now = m_pPosition->GetPosition();
    const Point way(target.x - now.x, target.y - now.y);
    const bool jump = fabs(way.x) > 64 || fabs(way.y) > 64;
    if (m_HasGround && !jump)
    {
        // the physics moves it (and Claw with it) there in this step
        const double toSpeed = 1000.0 / msDiff / METERS_TO_PIXELS;
        m_pKinematic->SetScriptedSpeed(Point(way.x * toSpeed, way.y * toSpeed));
    }
    else if (fabs(way.x) > DBL_EPSILON || fabs(way.y) > DBL_EPSILON)
    {
        if (m_HasGround) m_pKinematic->SetScriptedSpeed(Point(0, 0));
        m_pPosition->SetPosition(target);
        if (m_HasGround) Logic()->VGetGamePhysics()->VSetPosition(m_pOwner->GetGUID(), target);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Move_Actor(m_pOwner->GetGUID(), target)));
    }
}

#endif // RECLAW_LUA
