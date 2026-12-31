#include "../Platform/VideoMode.h"
#include "../PortFeatures.h"
#include "KeyScancode.h"
#include "../GameApp/Difficulty.h"
#include "../Util/StartupTrace.h"
#include <cstdio>
#include "../Util/MemStats.h"
#include <set>
#include "UserInterface.h"
#include "TouchPad.h"
#include <algorithm>
#include <map>
#include "../GameApp/GameLanguages.h"
#include "GameFont.h"
#include "../GameApp/ReclawVersion.h"
#include "../GameApp/ReclawFeatureFlags.h"
#include <SDL2/SDL_ttf.h>
#include "ControlsScreen.h"
#include "CreditsScreen.h"
#include "../Util/PortSettings.h"

#include "../Graphics2D/Image.h"
#include "../Graphics2D/CrtEffect.h"
#include "../Race/Race.h"
#include "../Platform/Platform.h"
#include "Lang.h"
#include "Subtitles.h"
#include "CheatCode.h"
#include "../Video/Native/MoviePlayer.h"
#include "../GameApp/BaseGameApp.h"
#include "../GameApp/BaseGameLogic.h"
#include "../GameApp/GameSaves.h"
#include "../GameApp/HapticFeedback.h"
#include "../Resource/Loaders/PcxLoader.h"
#include "../Resource/ResourceMgr.h"
#include "../Resource/Loaders/PngLoader.h"
#include "../Resource/Loaders/PidLoader.h"
#include "../Resource/Loaders/PalLoader.h"
#include "../Resource/ResourceMgr.h"
#include "../Audio/Audio.h"

#include <cctype>
#include "../BossModes/BossModes.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

std::map<std::string, MenuPage> g_StringToMenuPageEnumMap =
{
    { "MenuPage_Main",                          MenuPage_Main },
    { "MenuPage_SinglePlayer",                  MenuPage_SinglePlayer },
    { "MenuPage_Multiplayer",                   MenuPage_Multiplayer },
    { "MenuPage_ReplayMovies",                  MenuPage_ReplayMovies },
    { "MenuPage_Options",                       MenuPage_Options },
    { "MenuPage_Credits",                       MenuPage_Credits },
    { "MenuPage_Help",                          MenuPage_Help },
    { "MenuPage_QuitGame",                      MenuPage_QuitGame },
    { "MenuPage_Help_TouchScreen",              MenuPage_Help_TouchScreen },
    { "MenuPage_SinglePlayer_NewGame",          MenuPage_SinglePlayer_NewGame },
    { "MenuPage_SinglePlayer_NewGame_ResetConfirm", MenuPage_SinglePlayer_NewGame_ResetConfirm },
    { "MenuPage_SinglePlayer_LoadGame",         MenuPage_SinglePlayer_LoadGame },
    { "MenuPage_SinglePlayer_LoadCustomLevel",  MenuPage_SinglePlayer_LoadCustomLevel },
    { "MenuPage_SinglePlayer_UploadScores",     MenuPage_SinglePlayer_UploadScores },
    { "MenuPage_SinglePlayer_SaveData",         MenuPage_SinglePlayer_SaveData },
    { "MenuPage_SinglePlayer_SaveData_ResetConfirm", MenuPage_SinglePlayer_SaveData_ResetConfirm },
    { "MenuPage_SinglePlayer_LoadGame_Level1",  MenuPage_SinglePlayer_LoadGame_Level1 },
    { "MenuPage_SinglePlayer_LoadGame_Level2",  MenuPage_SinglePlayer_LoadGame_Level2 },
    { "MenuPage_SinglePlayer_LoadGame_Level3",  MenuPage_SinglePlayer_LoadGame_Level3 },
    { "MenuPage_SinglePlayer_LoadGame_Level4",  MenuPage_SinglePlayer_LoadGame_Level4 },
    { "MenuPage_SinglePlayer_LoadGame_Level5",  MenuPage_SinglePlayer_LoadGame_Level5 },
    { "MenuPage_SinglePlayer_LoadGame_Level6",  MenuPage_SinglePlayer_LoadGame_Level6 },
    { "MenuPage_SinglePlayer_LoadGame_Level7",  MenuPage_SinglePlayer_LoadGame_Level7 },
    { "MenuPage_SinglePlayer_LoadGame_Level8",  MenuPage_SinglePlayer_LoadGame_Level8 },
    { "MenuPage_SinglePlayer_LoadGame_Level9",  MenuPage_SinglePlayer_LoadGame_Level9 },
    { "MenuPage_SinglePlayer_LoadGame_Level10", MenuPage_SinglePlayer_LoadGame_Level10 },
    { "MenuPage_SinglePlayer_LoadGame_Level11", MenuPage_SinglePlayer_LoadGame_Level11 },
    { "MenuPage_SinglePlayer_LoadGame_Level12", MenuPage_SinglePlayer_LoadGame_Level12 },
    { "MenuPage_SinglePlayer_LoadGame_Level13", MenuPage_SinglePlayer_LoadGame_Level13 },
    { "MenuPage_SinglePlayer_LoadGame_Level14", MenuPage_SinglePlayer_LoadGame_Level14 },
    { "MenuPage_Options_EditPlayers",           MenuPage_Options_EditPlayers },
    { "MenuPage_Options_Difficulty",            MenuPage_Options_Difficulty },
    { "MenuPage_Options_Controls",              MenuPage_Options_Controls },
    { "MenuPage_Options_Display",               MenuPage_Options_Display },
    { "MenuPage_Options_Language",              MenuPage_Options_Language },
    { "MenuPage_Cheats",                        MenuPage_Cheats },
    { "MenuPage_Options_Audio",                 MenuPage_Options_Audio },
    { "MenuPage_Options_Graphics",              MenuPage_Options_Graphics },
    { "MenuPage_Multiplayer_LevelRacing",       MenuPage_Multiplayer_LevelRacing },
    { "MenuPage_Multiplayer_EditMacros",        MenuPage_Multiplayer_EditMacros },

    // Ingame menu
    { "MenuPage_EndGame",                       MenuPage_EndGame },
    { "MenuPage_EndLife",                       MenuPage_EndLife }
};

std::map<std::string, SDL_Scancode> g_StringToSDLKeyCodeMap =
{
    { "Escape", SDL_SCANCODE_ESCAPE },
    { "Space",  SDL_SCANCODE_SPACE },
    { "Enter",  SDL_SCANCODE_RETURN },
    { "A", SDL_SCANCODE_A },
    { "B", SDL_SCANCODE_B },
    { "C", SDL_SCANCODE_C },
    { "D", SDL_SCANCODE_D },
    { "E", SDL_SCANCODE_E },
    { "F", SDL_SCANCODE_F },
    { "G", SDL_SCANCODE_G },
    { "H", SDL_SCANCODE_H },
    { "I", SDL_SCANCODE_I },
    { "J", SDL_SCANCODE_J },
    { "K", SDL_SCANCODE_K },
    { "L", SDL_SCANCODE_L },
    { "M", SDL_SCANCODE_M },
    { "N", SDL_SCANCODE_N },
    { "O", SDL_SCANCODE_O },
    { "P", SDL_SCANCODE_P },
    { "Q", SDL_SCANCODE_Q },
    { "R", SDL_SCANCODE_R },
    { "S", SDL_SCANCODE_S },
    { "T", SDL_SCANCODE_T },
    { "U", SDL_SCANCODE_U },
    { "V", SDL_SCANCODE_V },
    { "W", SDL_SCANCODE_W },
    { "X", SDL_SCANCODE_X },
    { "Y", SDL_SCANCODE_Y },
    { "Z", SDL_SCANCODE_Z },
    { "0", SDL_SCANCODE_0 },
    { "1", SDL_SCANCODE_1 },
    { "2", SDL_SCANCODE_2 },
    { "3", SDL_SCANCODE_3 },
    { "4", SDL_SCANCODE_4 },
    { "5", SDL_SCANCODE_5 },
    { "6", SDL_SCANCODE_6 },
    { "7", SDL_SCANCODE_7 },
    { "8", SDL_SCANCODE_8 },
    { "LeftArrow", SDL_SCANCODE_LEFT },
    { "RightArrow", SDL_SCANCODE_RIGHT },
};

std::map<std::string, MenuItemType> g_StringToMenuItemType =
{
    { "Text",       MenuItemType_Text },
    { "Button",     MenuItemType_Button },
    { "Slider",     MenuItemType_Slider },
    { "Image",      MenuItemType_Image },
};

static SDL_Rect GetScreenRect()
{
    Point windowSize = g_pApp->GetWindowSize();
    Point scale = g_pApp->GetScale();
    int targetWidth = (int)(windowSize.x / scale.x);
    int targetHeight = (int)(windowSize.y / scale.y);

    return { 0, 0, targetWidth, targetHeight };
}

static shared_ptr<Image> TryLoadPcxImageFromXmlElement(TiXmlElement* pElem)
{
    if (pElem == NULL)
    {
        return nullptr;
    }

    std::string imagePath = pElem->GetText();
    // This should not happen
    assert(!imagePath.empty());

    return PcxResourceLoader::LoadAndReturnImage(imagePath.c_str(), true, Image::ColorKeyFromTopLeft());
}

static shared_ptr<Image> LoadImageFromXmlElement(TiXmlElement* pElem, std::string* pResolvedPath = nullptr)
{
    if (pElem == NULL)
    {
        return nullptr;
    }

    std::string imagePath = pElem->GetText();
#if defined(RECLAW_LOWMEM)
    LOWMEM_TRACE("menu:       picture " + imagePath);
#endif
    // Length has to be atleast 5: A.BCD - one char for name, dot and 3 chars extension
    if (imagePath.length() <= 5)
    {
        return nullptr;
    }

    // Pictures made for the port come per platform / language:
    // "{platform}" -> switch, playstation, xbox, pc, 3ds, wiiu; "{lang}" -> pl, en
    for (size_t pos; (pos = imagePath.find("{platform}")) != std::string::npos;)
        imagePath.replace(pos, 10, Platform::ControlsStyle());
    for (size_t pos; (pos = imagePath.find("{lang}")) != std::string::npos;)
        imagePath.replace(pos, 6, Lang::Get() == Lang::Polish ? "pl" : "en");   // (texts of the port: its language)

    // Transform to lowercase to support all naming conventions
    std::transform(imagePath.begin(), imagePath.end(), imagePath.begin(), (int(*)(int)) std::tolower);

    // "/dir/028_*.pcx": file names differ between releases, so the first file
    // in the directory matching the pattern is used.
    if (imagePath.find('*') != std::string::npos)
    {
        std::string dir = imagePath.substr(0, imagePath.find_last_of('/'));
        std::vector<std::string> files = g_pApp->GetResourceMgr()->VGetAllFilesInDirectory(dir.c_str());
        std::sort(files.begin(), files.end());
        std::string match;
        for (std::string file : files)
        {
            std::transform(file.begin(), file.end(), file.begin(), (int(*)(int)) std::tolower);
            if (WildcardMatch(imagePath.c_str(), file.c_str()))
            {
                match = file;
                break;
            }
        }
        if (match.empty())
        {
            LOG_WARNING("No image matches " + imagePath);
            return nullptr;
        }
        imagePath = match;
    }

    // We are ASSUMING here that all PCXs are from original CLAW.REZ archive
    // For our own purpose we will use PNGs or JPEGs
    std::string extension = imagePath.substr(imagePath.length() - 4);
    shared_ptr<Image> pImage;
    if (extension == ".pcx")
    {
        pImage = PcxResourceLoader::LoadAndReturnImage(imagePath.c_str(), true, Image::ColorKeyFromTopLeft());
    }
    else if (extension == ".png")
    {
        pImage = PngResourceLoader::LoadAndReturnImage(imagePath.c_str());
    }
    else if (extension == ".pid")
    {
        pImage = PidResourceLoader::LoadAndReturnImage(imagePath.c_str(), g_pApp->GetCurrentPalette());
    }
    else if (extension == ".jpg")
    {
        assert(false && "Unsupported");
    }
    else if (extension == ".jpeg")
    {
        assert(false && "Unsupported");
    }
    LOWMEM_TRACE(pImage ? "menu:       picture ok" : "menu:       picture MISSING");

    if (pResolvedPath) *pResolvedPath = imagePath;
    return pImage;
}

static MenuItemType StringToMenuItemTypeEnum(const std::string& str)
{
    if (str == "Text")
    {
        return MenuItemType_Text;
    }
    else if (str == "Button")
    {
        return MenuItemType_Button;
    }
    else if (str == "Slider")
    {
        return MenuItemType_Slider;
    }
    
    LOG_ERROR("Conflicting string: " + str);
    assert(false && "Unknown menu item type string");

    return MenuItemType_None;
}

static MenuPage StringToMenuPageEnum(const std::string& str)
{
    auto findIt = g_StringToMenuPageEnumMap.find(str);
    if (findIt == g_StringToMenuPageEnumMap.end())
    {
        LOG_ERROR("Conflicting string: " + str);
        assert(false && "Unknown menu page string");
        return MenuPage_Main;   // (an unknown page used to read past the map's end)
    }

    return findIt->second;
}

static SDL_Scancode StringToSDLKeycode(const std::string& str)
{
    auto findIt = g_StringToSDLKeyCodeMap.find(str);
    if (findIt == g_StringToSDLKeyCodeMap.end())
    {
        LOG_ERROR("Conflicting string: " + str);
        assert(false && "Unknown hotkey string");
    }

    return findIt->second;
}

static MenuItemState StringToMenuItemStateEnum(const std::string& str)
{
    if (str == "Active")
    {
        return MenuItemState_Active;
    }
    else if (str == "Disabled")
    {
        return MenuItemState_Disabled;
    }
    else if (str == "Inactive")
    {
        return MenuItemState_Inactive;
    }

    LOG_ERROR("Conflicting string: " + str);
    assert(false && "Unknown menu item state string");

    return MenuItemState_None;
}

static MenuItemType StringToMenuItemType(const std::string& str)
{
    auto findIt = g_StringToMenuItemType.find(str);
    if (findIt == g_StringToMenuItemType.end())
    {
        LOG_ERROR("Conflicting string: " + str);
        assert(false && "Unknown menu item type");
    }

    return findIt->second;
}

static IEventDataPtr XmlElemToGeneratedEvent(TiXmlElement* pElem)
{
    if (pElem == NULL)
    {
        return nullptr;
    }

    IEventDataPtr pEventData;
    std::string eventType;
    ParseValueFromXmlElem(&eventType, pElem->FirstChildElement("Type"));
    if (eventType == "SwitchPage")
    {
        std::string pageName;
        ParseValueFromXmlElem(&pageName, pElem->FirstChildElement("PageName"));

        pEventData.reset(new EventData_Menu_SwitchPage(pageName));
    }
    else if (eventType == "LoadGame")
    {
        bool isNewGame;
        int levelNumber, checkpointNumber;
        ParseValueFromXmlElem(&isNewGame, pElem->FirstChildElement("IsNewGame"));
        ParseValueFromXmlElem(&levelNumber, pElem->FirstChildElement("LevelNumber"));
        ParseValueFromXmlElem(&checkpointNumber, pElem->FirstChildElement("CheckpointNumber"));

        pEventData.reset(new EventData_Menu_LoadGame(levelNumber, isNewGame, checkpointNumber));
        //pEventData.reset(new EventData_Finished_Level());
    }
    else if (eventType == "QuitGame")
    {
        pEventData.reset(new EventData_Quit_Game());
    }
    else if (eventType == "ChangeSoundEnabled")
    {
        bool isEnabled;
        bool isMusic;
        ParseValueFromXmlElem(&isEnabled, pElem->FirstChildElement("IsEnabled"));
        ParseValueFromXmlElem(&isMusic, pElem->FirstChildElement("IsMusic"));

        pEventData.reset(new EventData_Sound_Enabled_Changed(isEnabled, isMusic));
    }
    else if (eventType == "ModifyMenuItemVisibility")
    {
        std::string menuItemName;
        bool isVisible;
        ParseValueFromXmlElem(&menuItemName, pElem->FirstChildElement("MenuItemName"));
        ParseValueFromXmlElem(&isVisible, pElem->FirstChildElement("IsVisible"));

        pEventData.reset(new EventData_Menu_Modifiy_Item_Visibility(menuItemName, isVisible));
    }
    else if (eventType == "PlaySound")
    {
        std::string soundName;
        int volume = 100;
        bool isMusic;
        int loops = 0;
        ParseValueFromXmlElem(&soundName, pElem->FirstChildElement("SoundName"));
        ParseValueFromXmlElem(&volume, pElem->FirstChildElement("Volume"));
        ParseValueFromXmlElem(&isMusic, pElem->FirstChildElement("IsMusic"));
        ParseValueFromXmlElem(&loops, pElem->FirstChildElement("Loops"));

        SoundInfo soundInfo(soundName);
        soundInfo.soundVolume = volume;
        soundInfo.isMusic = isMusic;
        soundInfo.loops = loops;
        pEventData.reset(new EventData_Request_Play_Sound(soundInfo));
    }
    else if (eventType == "ModifyMenuItemState")
    {
        std::string menuItemName;
        std::string menuItemState;
        ParseValueFromXmlElem(&menuItemName, pElem->FirstChildElement("MenuItemName"));
        ParseValueFromXmlElem(&menuItemState, pElem->FirstChildElement("State"));

        pEventData.reset(new EventData_Menu_Modify_Item_State(menuItemName, menuItemState));
    }
    else if (eventType == "ModifyVolume")
    {
        int deltaVolume;
        if (!ParseValueFromXmlElem(&deltaVolume, pElem->FirstChildElement("DeltaVolume")))
        {
            LOG_ERROR("No delta volume defined in ModifyVolume event !");
            return nullptr;
        }
        bool isMusic;
        if (!ParseValueFromXmlElem(&isMusic, pElem->FirstChildElement("IsMusic")))
        {
            LOG_ERROR("No sound specification (sound X music) defined in ModifyVolume event !");
            return nullptr;
        }

        pEventData.reset(new EventData_Set_Volume(deltaVolume, true, isMusic));
    }
    else if (eventType == "ResumeGame")
    {
        pEventData.reset(new EventData_IngameMenu_Resume_Game());
    }
    else if (eventType == "EndLife")
    {
        pEventData.reset(new EventData_IngameMenu_End_Life());
    }
    else if (eventType == "EndGame")
    {
        pEventData.reset(new EventData_IngameMenu_End_Game());
    }
    else if (eventType == "ResetProgress")
    {
        pEventData.reset(new EventData_Reset_Save_Progress());
    }
    else if (eventType == "ResetProgressFromManageSaves")
    {
        pEventData.reset(new EventData_Reset_Save_Progress_From_Manage_Saves());
    }
    else if (eventType == "ExportSaveData")
    {
        pEventData.reset(new EventData_Export_Save_Data());
    }
    else if (eventType == "ImportSaveData")
    {
        pEventData.reset(new EventData_Import_Save_Data());
    }
    else if (eventType == "OpenCheats")
    {
        pEventData.reset(new EventData_Menu_Open_Cheats());
    }
    else if (eventType == "Cheat")
    {
        std::string action;
        ParseValueFromXmlElem(&action, pElem->FirstChildElement("Action"));
        pEventData.reset(new EventData_Menu_Open_Cheats(action));
    }
    else if (eventType == "SetViewZoom")
    {
        int percent = 100;
        ParseValueFromXmlElem(&percent, pElem->FirstChildElement("Percent"));
        pEventData.reset(new EventData_Menu_Set_View_Zoom(percent));
    }
    else if (eventType == "SetCrt")
    {
        bool enabled = false;
        ParseValueFromXmlElem(&enabled, pElem->FirstChildElement("IsEnabled"));
        pEventData.reset(new EventData_Menu_Set_Crt(enabled));
    }
    else if (eventType == "SetDifficulty")
    {
        int difficulty = 2;
        ParseValueFromXmlElem(&difficulty, pElem->FirstChildElement("Difficulty"));
        pEventData.reset(new EventData_Menu_Set_Difficulty(difficulty));
    }
    else if (eventType == "SetRumble")
    {
        // Options > Controls > Vibration: <IsEnabled>true</IsEnabled>
        bool enabled = true;
        ParseValueFromXmlElem(&enabled, pElem->FirstChildElement("IsEnabled"));
        pEventData.reset(new EventData_Menu_Set_Rumble(enabled ? 1 : 0));
    }
    else if (eventType == "ModifyRumble")
    {
        // Options > Controls > vibration slider: <Delta>10</Delta> (percent)
        int delta = 0;
        ParseValueFromXmlElem(&delta, pElem->FirstChildElement("Delta"));
        pEventData.reset(new EventData_Menu_Set_Rumble(-1, -1, delta));
    }
    else if (eventType == "SetMenuFont")
    {
        // <IsReclaw>true</IsReclaw>: set at once (drawing reads it every frame)
        bool reclaw = false, shadow = false;
        ParseValueFromXmlElem(&reclaw, pElem->FirstChildElement("IsReclaw"));
        ParseValueFromXmlElem(&shadow, pElem->FirstChildElement("IsShadow"));
        pEventData.reset(new EventData_Menu_Set_Menu_Font(reclaw, shadow));
    }
    else if (eventType == "SetFpsCounter")
    {
        bool enabled = false;
        ParseValueFromXmlElem(&enabled, pElem->FirstChildElement("IsEnabled"));
        pEventData.reset(new EventData_Menu_Set_Fps_Counter(enabled));
    }
    else if (eventType == "SetFrontPlane")
    {
        bool enabled = true;
        ParseValueFromXmlElem(&enabled, pElem->FirstChildElement("IsEnabled"));
        pEventData.reset(new EventData_Menu_Set_Front_Plane(enabled));
    }
    else if (eventType == "SetFilter")
    {
        int kind = 0;
        ParseValueFromXmlElem(&kind, pElem->FirstChildElement("Kind"));
        pEventData.reset(new EventData_Menu_Set_Filter(kind));
    }
    else if (eventType == "SetAspect")
    {
        bool classic = false;
        ParseValueFromXmlElem(&classic, pElem->FirstChildElement("Classic"));
        pEventData.reset(new EventData_Menu_Set_Aspect(classic));
    }
    else if (eventType == "SetSmooth")
    {
        bool enabled = true;
        ParseValueFromXmlElem(&enabled, pElem->FirstChildElement("IsEnabled"));
        pEventData.reset(new EventData_Menu_Set_Smooth(enabled));
    }
    else if (eventType == "SetSubtitles")
    {
        bool enabled = true;
        ParseValueFromXmlElem(&enabled, pElem->FirstChildElement("IsEnabled"));
        pEventData.reset(new EventData_Menu_Set_Subtitles(enabled));
    }
    else if (eventType == "OpenLanguage")
    {
        pEventData.reset(new EventData_Menu_Open_Language());
    }
    else if (eventType == "OpenVideoMode")
    {
        // Options > Graphics > TV picture (PS2, Dreamcast)
        pEventData.reset(new EventData_Menu_Open_Language("videomode"));
    }
    else if (eventType == "NextChoice")
    {
        // <Setting>font / view / difficulty / resolution</Setting>: its next value
        std::string setting;
        ParseValueFromXmlElem(&setting, pElem->FirstChildElement("Setting"));
        pEventData.reset(new EventData_Menu_Open_Language("choice:" + setting));
    }
    else if (eventType == "OpenShaders")
    {
        // Options > Graphics > Shaders: the list (through the Language delegate)
        pEventData.reset(new EventData_Menu_Open_Language("shaders"));
    }
    else if (eventType == "CycleLanguage")
    {
        // Options > Language: <Setting>game / subtitles / movies</Setting>
        std::string setting;
        ParseValueFromXmlElem(&setting, pElem->FirstChildElement("Setting"));
        pEventData.reset(new EventData_Menu_Open_Language("cycle:" + setting));
    }
    else if (eventType == "SetLanguage")
    {
        std::string code;
        ParseValueFromXmlElem(&code, pElem->FirstChildElement("Language"));
        pEventData.reset(new EventData_Menu_Open_Language(code));
    }
    else if (eventType == "BossModes")
    {
        pEventData.reset(new EventData_Menu_Boss_Modes(0));
    }
    else if (eventType == "StartRace")
    {
        pEventData.reset(new EventData_Menu_Start_Race());
    }
    else if (eventType == "LoadCustomLevel")
    {
        pEventData.reset(new EventData_Menu_Load_Custom_Level());
    }
    else if (eventType == "PlayMovies")
    {
        int movieIndex = -1;
        ParseValueFromXmlElem(&movieIndex, pElem->FirstChildElement("MovieIndex"));
        pEventData.reset(new EventData_Menu_Play_Movies(movieIndex));
    }
    else if (eventType == "StartNewGame")
    {
        pEventData.reset(new EventData_Start_New_Game());
    }
    else if (eventType == "ToggleFullscreen")
    {
        pEventData.reset(new EventData_Menu_ToggleFullscreen());
    }
    else if (eventType == "ToggleAspectRatio")
    {
        pEventData.reset(new EventData_Menu_ToggleAspectRatio());
    }
    else
    {
        return nullptr;
    }

    return pEventData;
}

Point g_MenuScale = Point(1.0, 1.0);
Point g_MenuOffset = Point(0.0, 0.0);  // Horizontal offset for centering menus in widescreen

//-----------------------------------------------------------------------------
//
// ScreenElementMenu implementation
//
//-----------------------------------------------------------------------------

ScreenElementMenu::ScreenElementMenu(SDL_Renderer* pRenderer)
    :
    m_pRenderer(pRenderer),
    m_bIsVisible(true),
    m_MenuType(MenuType_None),
    m_ClawFrameIdx(0),
    m_ClawAccumMs(0),
    m_ClawIdleMs(0),
    m_ClawX(0.0f),
    m_ClawPhase(ClawPhase_WalkIn)
{
    IEventMgr::Get()->VAddListener(MakeDelegate(
        this, &ScreenElementMenu::SwitchPageDelegate), EventData_Menu_SwitchPage::sk_EventType);
    IEventMgr::Get()->VAddListener(MakeDelegate(
        this, &ScreenElementMenu::ModifyMenuItemVisibilityDelegate), EventData_Menu_Modifiy_Item_Visibility::sk_EventType);
    IEventMgr::Get()->VAddListener(MakeDelegate(
        this, &ScreenElementMenu::ModifyMenuItemStateDelegate), EventData_Menu_Modify_Item_State::sk_EventType);
}

ScreenElementMenu::~ScreenElementMenu()
{
    m_MenuPageMap.clear();
    m_LazyPages.clear();
    m_RetiredPages.clear();

    IEventMgr::Get()->VRemoveListener(MakeDelegate(
        this, &ScreenElementMenu::SwitchPageDelegate), EventData_Menu_SwitchPage::sk_EventType);
    IEventMgr::Get()->VRemoveListener(MakeDelegate(
        this, &ScreenElementMenu::ModifyMenuItemVisibilityDelegate), EventData_Menu_Modifiy_Item_Visibility::sk_EventType);
    IEventMgr::Get()->VRemoveListener(MakeDelegate(
        this, &ScreenElementMenu::ModifyMenuItemStateDelegate), EventData_Menu_Modify_Item_State::sk_EventType);

    if (m_MenuType == MenuType_IngameMenu)
    {
        IEventMgr::Get()->VRemoveListener(MakeDelegate(
            this, &ScreenElementMenu::IngameMenuResumeGameDelegate), EventData_IngameMenu_Resume_Game::sk_EventType);
        IEventMgr::Get()->VRemoveListener(MakeDelegate(
            this, &ScreenElementMenu::IngameMenuEndLifeDelegate), EventData_IngameMenu_End_Life::sk_EventType);
        IEventMgr::Get()->VRemoveListener(MakeDelegate(
            this, &ScreenElementMenu::IngameMenuEndGameDelegate), EventData_IngameMenu_End_Game::sk_EventType);
    }
}

void ScreenElementMenu::VOnUpdate(uint32 msDiff)
{
    if (m_bIsVisible && m_MenuType == MenuType_IngameMenu)
    {
        if (g_pApp && g_pApp->GetGameLogic())
        {
            g_pApp->GetGameLogic()->SetRunning(false);
        }
    }

    m_RetiredPages.clear();   // (pages left during the last event)
    assert(m_pActiveMenuPage);
    m_pActiveMenuPage->VOnUpdate(msDiff);

    // Claw character animation (main menu only)
    if (m_MenuType == MenuType_MainMenu && !m_ClawFrames.empty() && m_ClawPhase != ClawPhase_Done)
    {
        const int   WALK_FRAME_COUNT = 10;
        const int   IDLE_FRAME_START = 10;
        const uint32 WALK_FRAME_MS   = 80;
        const uint32 IDLE_FRAME_MS   = 110;
        const float CLAW_WALK_SPEED  = 0.35f;   // design-px per ms
        const float CLAW_FINAL_X     = 30.0f;   // left edge of sprite at rest
        const uint32 CLAW_IDLE_DELAY = 10000;   // ms before walk-out starts

        m_ClawAccumMs += msDiff;

        if (m_ClawPhase == ClawPhase_WalkIn)
        {
            m_ClawX += CLAW_WALK_SPEED * (float)msDiff;
            if (m_ClawX >= CLAW_FINAL_X)
            {
                m_ClawX      = CLAW_FINAL_X;
                m_ClawPhase  = ClawPhase_Idle;
                m_ClawFrameIdx = 0;
                m_ClawAccumMs  = 0;
                m_ClawIdleMs   = 0;
            }
            else if (m_ClawAccumMs >= WALK_FRAME_MS)
            {
                m_ClawFrameIdx = (m_ClawFrameIdx + m_ClawAccumMs / WALK_FRAME_MS) % WALK_FRAME_COUNT;
                m_ClawAccumMs  = m_ClawAccumMs % WALK_FRAME_MS;
            }
        }
        else if (m_ClawPhase == ClawPhase_Idle)
        {
            m_ClawIdleMs += msDiff;
            if (m_ClawAccumMs >= IDLE_FRAME_MS)
            {
                int idleCount = (int)m_ClawFrames.size() - IDLE_FRAME_START;
                if (idleCount > 0)
                    m_ClawFrameIdx = (m_ClawFrameIdx + m_ClawAccumMs / IDLE_FRAME_MS) % idleCount;
                m_ClawAccumMs = m_ClawAccumMs % IDLE_FRAME_MS;
            }
            if (m_ClawIdleMs >= CLAW_IDLE_DELAY)
            {
                m_ClawPhase    = ClawPhase_WalkOut;
                m_ClawFrameIdx = 0;
                m_ClawAccumMs  = 0;
            }
        }
        else if (m_ClawPhase == ClawPhase_WalkOut)
        {
            m_ClawX += CLAW_WALK_SPEED * (float)msDiff;
            if (m_ClawAccumMs >= WALK_FRAME_MS)
            {
                m_ClawFrameIdx = (m_ClawFrameIdx + m_ClawAccumMs / WALK_FRAME_MS) % WALK_FRAME_COUNT;
                m_ClawAccumMs  = m_ClawAccumMs % WALK_FRAME_MS;
            }
            if (m_ClawX > 640.0f)
                m_ClawPhase = ClawPhase_Done;
        }
    }
}

// "0.2 alfa" in the bottom-right corner of the main menu and "by Herbaciarz"
// in the bottom-left: the original game shows its version and the player's
// name there in small white letters.
static void RenderCornerText(SDL_Renderer* pRenderer, const std::string& text, bool right,
                             SDL_Texture*& pTex, int& w, int& h, int& texPx, std::string& texText)
{
    int px = std::max(10, (int)(16 * g_MenuScale.y));
    if (!pTex || texPx != px || texText != text)
    {
        if (pTex) { SDL_DestroyTexture(pTex); pTex = nullptr; }
        texPx = px;
        texText = text;
        if (!TTF_WasInit() && TTF_Init() != 0) return;
        TTF_Font* pFont = TTF_OpenFont(Platform::BundlePath("subtitles.ttf").c_str(), px);
        if (!pFont) return;
        // Thick letters like the original's "1.4.5.4".
        TTF_SetFontStyle(pFont, TTF_STYLE_BOLD);
        SDL_Surface* pWhite = TTF_RenderUTF8_Blended(pFont, text.c_str(), SDL_Color{ 255, 255, 255, 255 });
        SDL_Surface* pShadow = TTF_RenderUTF8_Blended(pFont, text.c_str(), SDL_Color{ 0, 0, 0, 160 });
        TTF_CloseFont(pFont);
        if (pWhite && pShadow)
        {
            SDL_Surface* pBoth = SDL_CreateRGBSurfaceWithFormat(0, pWhite->w + 1, pWhite->h + 1, 32, SDL_PIXELFORMAT_ARGB8888);
            if (pBoth)
            {
                SDL_SetSurfaceBlendMode(pShadow, SDL_BLENDMODE_BLEND);
                SDL_SetSurfaceBlendMode(pWhite, SDL_BLENDMODE_BLEND);
                SDL_Rect sh = { 1, 1, pShadow->w, pShadow->h };  // dark edge below-right
                SDL_BlitSurface(pShadow, NULL, pBoth, &sh);
                SDL_BlitSurface(pWhite, NULL, pBoth, NULL);
                pTex = SDL_CreateTextureFromSurface(pRenderer, pBoth);
                w = pBoth->w;
                h = pBoth->h;
                SDL_FreeSurface(pBoth);
            }
        }
        if (pWhite) SDL_FreeSurface(pWhite);
        if (pShadow) SDL_FreeSurface(pShadow);
        if (!pTex) return;
    }
    int left = (int)g_MenuOffset.x;
    int rightEdge = (int)(g_MenuOffset.x + 640 * g_MenuScale.x);
    int bottom = (int)(g_MenuOffset.y + 480 * g_MenuScale.y);
    int margin = (int)(4 * g_MenuScale.y);
    SDL_Rect r = { right ? rightEdge - w - margin : left + margin, bottom - h - margin, w, h };
    SDL_RenderCopy(pRenderer, pTex, NULL, &r);
}

static void RenderVersion(SDL_Renderer* pRenderer)
{
    static SDL_Texture* s_pVer = nullptr;
    static int s_VW = 0, s_VH = 0, s_VPx = 0;
    static std::string s_VText;
    RenderCornerText(pRenderer, std::string(RECLAW_VERSION " ") + Lang::Tr(RECLAW_STAGE_PL, RECLAW_STAGE_EN),
                     true, s_pVer, s_VW, s_VH, s_VPx, s_VText);
    static SDL_Texture* s_pBy = nullptr;
    static int s_BW = 0, s_BH = 0, s_BPx = 0;
    static std::string s_BText;
    RenderCornerText(pRenderer, "by " RECLAW_AUTHOR, false, s_pBy, s_BW, s_BH, s_BPx, s_BText);
}

void ScreenElementMenu::VOnRender(uint32 msDiff)
{
    // Menu DOES NOT use renderer scaling
    SDL_RenderSetScale(m_pRenderer, 1.0f, 1.0f);

    // Boss modes: on the way to the next boss level only a black screen
    if (BossModes::MenuHidden())
    {
        SDL_SetRenderDrawColor(m_pRenderer, 0, 0, 0, 255);
        SDL_RenderClear(m_pRenderer);
        SDL_RenderSetScale(m_pRenderer, (float)g_pApp->GetGameConfig()->scale, (float)g_pApp->GetGameConfig()->scale);
        return;
    }

    assert(m_pBackground != nullptr);
    assert(m_pBackground->GetTexture() != NULL);

    // Recalculate menu scale and offset each frame (resolution can change dynamically)
    Point windowSize = g_pApp->GetWindowSize();
    const double MENU_DESIGN_WIDTH = 640.0;
    const double MENU_DESIGN_HEIGHT = 480.0;

    // Scale uniformly based on height (menu items are designed for 640x480)
    // Ensure valid window size before calculating (avoid division by zero or bad early values)
    if (windowSize.y > 0 && windowSize.x > 0)
    {
        double uniformScale = windowSize.y / MENU_DESIGN_HEIGHT;
        g_MenuScale.Set(uniformScale, uniformScale);
        g_MenuOffset.Set((windowSize.x - MENU_DESIGN_WIDTH * uniformScale) / 2.0, 0.0);
    }

    // Only clear screen for main menu (not ingame menu which shows game behind it)
    if (m_MenuType != MenuType_IngameMenu)
    {
        SDL_SetRenderDrawColor(m_pRenderer, 0, 0, 0, 255);
        SDL_RenderClear(m_pRenderer);

        // Check if background is widescreen (wider than standard 640px)
        int bgWidth = m_pBackground->GetWidth();
        int bgHeight = m_pBackground->GetHeight();
        bool isWidescreenBackground = (bgWidth > 700); // Widescreen if wider than ~4:3

        SDL_Rect destRect;
        if (isWidescreenBackground)
        {
            // Widescreen background: scale to fill height, center horizontally
            double bgScale = windowSize.y / (double)bgHeight;
            int scaledWidth = (int)(bgWidth * bgScale);
            int scaledHeight = (int)(bgHeight * bgScale);
            destRect.x = (int)((windowSize.x - scaledWidth) / 2.0);
            destRect.y = 0;
            destRect.w = scaledWidth;
            destRect.h = scaledHeight;
        }
        else
        {
            // Standard 4:3 background: center within window
            destRect.x = (int)g_MenuOffset.x;
            destRect.y = 0;
            destRect.w = (int)(bgWidth * g_MenuScale.x);
            destRect.h = (int)(bgHeight * g_MenuScale.y);
        }
        SDL_RenderCopy(m_pRenderer, m_pBackground->GetTexture(), NULL, &destRect);
    }
    else
    {
        // Ingame menu: render semi-transparent background covering full screen
        SDL_RenderCopy(m_pRenderer, m_pBackground->GetTexture(), NULL, NULL);
    }

    // Draw Claw character (main menu only, persists across page switches)
    if (m_MenuType == MenuType_MainMenu && !m_ClawFrames.empty() && m_ClawPhase != ClawPhase_Done)
    {
        const int IDLE_FRAME_START = 10;
        int frameIdx;
        if (m_ClawPhase == ClawPhase_Idle)
            frameIdx = IDLE_FRAME_START + m_ClawFrameIdx;
        else
            frameIdx = m_ClawFrameIdx;  // walk frames 0-9

        if (frameIdx >= (int)m_ClawFrames.size())
            frameIdx = (int)m_ClawFrames.size() - 1;

        shared_ptr<Image> pClaw = m_ClawFrames[frameIdx];
        const int CLAW_DESIGN_Y = 10;
        int clawW = (int)(pClaw->GetWidth()  * g_MenuScale.x);
        int clawH = (int)(pClaw->GetHeight() * g_MenuScale.y);
        int clawScreenX = (int)(g_MenuOffset.x + m_ClawX * g_MenuScale.x);
        int clawScreenY = (int)(g_MenuOffset.y + CLAW_DESIGN_Y * g_MenuScale.y);
        SDL_Rect clawDest = { clawScreenX, clawScreenY, clawW, clawH };
        SDL_RenderCopy(m_pRenderer, pClaw->GetTexture(), NULL, &clawDest);
    }

    assert(m_pActiveMenuPage);
    m_pActiveMenuPage->VOnRender(msDiff);

    // Version in the bottom-right corner, white like in the original game.
    if (m_MenuType == MenuType_MainMenu)
    {
        RenderVersion(m_pRenderer);
    }

    // Restore scale
    Point scale = Point(g_pApp->GetGameConfig()->scale, g_pApp->GetGameConfig()->scale);
    SDL_RenderSetScale(m_pRenderer, (float)scale.x, (float)scale.y);
}

bool ScreenElementMenu::VOnEvent(SDL_Event& evt)
{
    return m_pActiveMenuPage->VOnEvent(evt);
}

void ScreenElementMenu::VSetVisible(bool visible)
{
    if (visible == m_bIsVisible)
    {
        return;
    }

    if (visible)
    {
        // Network race: the other console keeps racing, so the world does
        // not stop (only this player's controls do, as in any menu).
        if (g_pApp && g_pApp->GetGameLogic() && !Race::IsNetwork())
        {
            g_pApp->GetGameLogic()->SetRunning(false);
        }

        if (!m_MenuEnterSound.empty())
        {
            // Play some music
            SoundInfo soundInfo(m_MenuEnterSound);
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
                new EventData_Request_Play_Sound(soundInfo)));
        }

        // Use SwitchPage event ?
        ActivatePage(m_DefaultMenuPage);
    }
    else
    {
        if (g_pApp && g_pApp->GetGameLogic())
        {
            g_pApp->GetGameLogic()->SetRunning(true);
        }
    }

    m_bIsVisible = visible;
}

void ScreenElementMenu::PlayBackgroundMusic()
{
    if (m_BackgroundMusicPath.empty())
    {
        return;
    }

    SoundInfo soundInfo(m_BackgroundMusicPath);
    soundInfo.isMusic = true;
    soundInfo.loops = -1;
    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
        new EventData_Request_Play_Sound(soundInfo)));
}

bool ScreenElementMenu::Initialize(TiXmlElement* pElem)
{
    assert(m_pRenderer != NULL);

    std::string menuTypeStr;
    DO_AND_CHECK(ParseValueFromXmlElem(&menuTypeStr, pElem->FirstChildElement("MenuType")));
    if (menuTypeStr == "MenuType_MainMenu")
    {
        m_MenuType = MenuType_MainMenu;
    }
    else if (menuTypeStr == "MenuType_IngameMenu")
    {
        m_MenuType = MenuType_IngameMenu;
    }
    
    assert(m_MenuType != MenuType_None);

    if (m_MenuType == MenuType_IngameMenu)
    {
        IEventMgr::Get()->VAddListener(MakeDelegate(
            this, &ScreenElementMenu::IngameMenuResumeGameDelegate), EventData_IngameMenu_Resume_Game::sk_EventType);
        IEventMgr::Get()->VAddListener(MakeDelegate(
            this, &ScreenElementMenu::IngameMenuEndLifeDelegate), EventData_IngameMenu_End_Life::sk_EventType);
        IEventMgr::Get()->VAddListener(MakeDelegate(
            this, &ScreenElementMenu::IngameMenuEndGameDelegate), EventData_IngameMenu_End_Game::sk_EventType);
    }

    std::string defaultMenuPageName;
    ParseValueFromXmlElem(&defaultMenuPageName, pElem->FirstChildElement("StartingPage"));
    m_DefaultMenuPage = StringToMenuPageEnum(defaultMenuPageName);

    //
    // ---------- Background Image ----------
    //
    std::string backgroundImagePath;
    ParseValueFromXmlElem(&backgroundImagePath, pElem->FirstChildElement("BackgroundImage"));

    // This is hack for now
    if (backgroundImagePath == "IngameMenuBackground")
    {
#if defined(RECLAW_LOWMEM) || defined(__3DS__)
        // (one colour, stretched over the screen when drawn: 1.2 MB for a moment
        // and 0.6 MB of the picture memory for a whole screen of it)
        Point windowSize(8, 8);
#else
        Point windowSize = g_pApp->GetWindowSize();
#endif
        m_pBackground = shared_ptr<Image>(new Image(Util::CreateSDLTextureRect(
            (int)windowSize.x, (int)windowSize.y, COLOR_BLACK, m_pRenderer, 127)));
    }
    else
    {
        m_pBackground = PcxResourceLoader::LoadAndReturnImage(backgroundImagePath.c_str());
    }
    STARTUP_TRACE(std::string("menu: background ") + backgroundImagePath + (m_pBackground ? " ok" : " MISSING"));
    if (!m_pBackground)
    {
        LOG_ERROR("Menu background could not be loaded: " + backgroundImagePath);
        return false;
    }
    LOG("Menu background loaded: " + backgroundImagePath + " (" + ToStr(m_pBackground->GetWidth()) + "x" + ToStr(m_pBackground->GetHeight()) + ")");

    //
    // ---------- Background Music ----------
    //
    ParseValueFromXmlElem(&m_BackgroundMusicPath, pElem->FirstChildElement("BackgroundMusic"));
    // (started at the end, when the menu is ready: on the PS3 building it took
    // seconds and the music played over a black screen)

    //
    // ---------- Enter Menu Sound ----------
    //
    ParseValueFromXmlElem(&m_MenuEnterSound, pElem->FirstChildElement("MenuEnterSound"));

    // Load all menu pages
    for (TiXmlElement* pMenuPageElem = pElem->FirstChildElement("MenuPage");
        pMenuPageElem != NULL;
        pMenuPageElem = pMenuPageElem->NextSiblingElement("MenuPage"))
    {
        std::string pageName;
        ParseValueFromXmlElem(&pageName, pMenuPageElem->FirstChildElement("PageName"));
        assert(!pageName.empty());
        MenuPage pageType = StringToMenuPageEnum(pageName);
#if defined(RECLAW_LOWMEM) || defined(__3DS__)
        if (pageType != m_DefaultMenuPage
#if defined(__3DS__)
            && m_MenuType == MenuType_IngameMenu
#endif
        )
        {
            m_LazyPages[pageType] = shared_ptr<TiXmlNode>(pMenuPageElem->Clone());
            continue;
        }
#endif
        shared_ptr<ScreenElementMenuPage> pPage(new ScreenElementMenuPage(m_pRenderer));
        STARTUP_TRACE("menu: page " + pageName);
        const Uint32 pageT0 = SDL_GetTicks();
        const bool pageOk = pPage->Initialize(pMenuPageElem);
        STARTUP_TRACE("menu: page " + pageName + (pageOk ? " ok" : " FAILED"));
        if (!pageOk)
        {
            LOG_ERROR("Could not initialize menu page: " + pageName);
            return false;
        }
        // (the menu took seconds to appear on the PS3: which page)
        const Uint32 pageMs = SDL_GetTicks() - pageT0;
        if (pageMs >= 100) LOG_WARNING("menu page " + pageName + " built in " + std::to_string(pageMs) + " ms");

        m_MenuPageMap.insert(std::make_pair(pageType, pPage));
    }

    m_pActiveMenuPage = m_MenuPageMap[m_DefaultMenuPage];
    assert(m_pActiveMenuPage != nullptr);

    // Calculate menu scale and offset for centering
    // Menu items are designed for 640x480, scale uniformly based on height
    Point windowSize = g_pApp->GetWindowSize();
    const double MENU_DESIGN_WIDTH = 640.0;
    const double MENU_DESIGN_HEIGHT = 480.0;

    double uniformScale = windowSize.y / MENU_DESIGN_HEIGHT;
    g_MenuScale.Set(uniformScale, uniformScale);
    g_MenuOffset.Set((windowSize.x - MENU_DESIGN_WIDTH * uniformScale) / 2.0, 0.0);

    // Load Claw character frames for the main menu walk-in animation
    if (m_MenuType == MenuType_MainMenu)
    {
        WapPal* pPal = nullptr;
        bool bOwnsPal = false;
        {
            Resource pcxRes("/states/menu/screens/menu.pcx");
            shared_ptr<ResourceHandle> pcxHandle = g_pApp->GetResourceCache()->GetHandle(&pcxRes);
            if (pcxHandle && pcxHandle->GetSize() > 769 &&
                (uint8_t)pcxHandle->GetDataBuffer()[pcxHandle->GetSize() - 769] == 0x0C)
            {
                char* palStart = pcxHandle->GetDataBuffer() + pcxHandle->GetSize() - 768;
                pPal = WAP_PalLoadFromData(palStart, 768);
                bOwnsPal = (pPal != nullptr);
            }
        }
        if (!pPal)
            pPal = PalResourceLoader::LoadAndReturnPal("/level1/palettes/main.pal");

        for (int i = 1; i <= 18; i++)
        {
            char path[64];
            snprintf(path, sizeof(path), "/states/menu/images/claw/frame%03d.pid", i);
            shared_ptr<Image> pFrame = PidResourceLoader::LoadAndReturnImage(path, pPal);
            if (pFrame)
                m_ClawFrames.push_back(pFrame);
        }
        // Start Claw off-screen to the left
        if (!m_ClawFrames.empty())
            m_ClawX = -(float)m_ClawFrames[0]->GetWidth();

        if (bOwnsPal)
            WAP_PalDestroy(pPal);
    }

    STARTUP_TRACE("menu: built");
    PlayBackgroundMusic();
    return true;
}

bool ScreenElementMenu::ActivatePage(MenuPage pageType)
{
    // A page built on entry (small consoles) is dropped when it is left; an
    // item of it may be handling this very event, so it is freed on the next
    // update.
    auto retirePrevious = [this, pageType]()
    {
        if (!m_pActiveMenuPage) return;
        for (auto it = m_MenuPageMap.begin(); it != m_MenuPageMap.end(); ++it)
        {
            if (it->second == m_pActiveMenuPage && it->first != pageType && m_LazyPages.count(it->first))
            {
                m_RetiredPages.push_back(it->second);
                m_MenuPageMap.erase(it);
                return;
            }
        }
    };

    auto findIt = m_MenuPageMap.find(pageType);
    if (findIt == m_MenuPageMap.end())
    {
        auto lazyIt = m_LazyPages.find(pageType);
        if (lazyIt == m_LazyPages.end() || !lazyIt->second || !lazyIt->second->ToElement())
        {
            return false;
        }
        retirePrevious();   // (first: the memory is needed for the new page)
        if (!m_RetiredPages.empty() && m_RetiredPages.back() == m_pActiveMenuPage) m_pActiveMenuPage.reset();
#if defined(RECLAW_LOWMEM)
        // The files in the resource cache (PS2, level 1: 1.6 MB) leave it
        // first - the pause menu's Cheats page ran out of memory in a level
        // (24 MB of 26 in use) and the game restarted. Whatever is still in
        // use stays; the rest is read again when needed.
        if (g_pApp && g_pApp->GetResourceMgr()) g_pApp->GetResourceMgr()->VFlush();
#endif
        shared_ptr<ScreenElementMenuPage> pPage(new ScreenElementMenuPage(m_pRenderer));
        STARTUP_TRACE("menu: building page " + ToStr((int)pageType) + ", " + MemStats::Report());
        bool ok = false;
        try
        {
            ok = pPage->Initialize(lazyIt->second->ToElement());
        }
        catch (const std::exception& e)
        {
            LOG_ERROR(std::string("Exception while building a menu page: ") + e.what());
        }
        if (!ok)
        {
            LOG_ERROR("Could not build menu page " + ToStr((int)pageType));
            if (!m_pActiveMenuPage) m_pActiveMenuPage = m_MenuPageMap[m_DefaultMenuPage];
            return false;
        }
        findIt = m_MenuPageMap.insert(std::make_pair(pageType, pPage)).first;
    }
    else if (findIt->second != m_pActiveMenuPage)
    {
        retirePrevious();
    }
    m_pActiveMenuPage = findIt->second;
    m_pActiveMenuPage->OnPageLoaded();
    if (m_LazyPages.count(pageType))
    {
        RefreshActivePageVisibility();
    }
    return true;
}

void ScreenElementMenu::SwitchPageDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Menu_SwitchPage> pCastEventData = 
        static_pointer_cast<EventData_Menu_SwitchPage>(pEventData);

    MenuPage pageType = StringToMenuPageEnum(pCastEventData->GetNewPageName());
    if (!ActivatePage(pageType))
    {
        LOG_ERROR("Could not switch to page: " + pCastEventData->GetNewPageName() + ", Probably not implemented yet");
    }
}

void ScreenElementMenu::RefreshActivePageVisibility()
{
    if (!m_pActiveMenuPage)
        return;
    for (auto& pItem : m_pActiveMenuPage->GetMenuItems())
    {
        pItem->ReEvaluateVisibilityCondition();
    }
    m_pActiveMenuPage->ApplyAutoLayout();
}

void ScreenElementMenu::FocusVisibleItem(const std::string& namePrefix)
{
    if (!m_pActiveMenuPage)
        return;
    const auto& items = m_pActiveMenuPage->GetMenuItems();
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (items[i]->GetName().compare(0, namePrefix.size(), namePrefix) == 0 && items[i]->VIsVisible())
        {
            m_pActiveMenuPage->FocusItem((int)i);
            return;
        }
    }
}

void ScreenElementMenu::HoldFocusAfterResize()
{
    if (m_pActiveMenuPage) m_pActiveMenuPage->HoldFocus();
}

void ScreenElementMenuPage::HoldFocus()
{
    m_HoldFocusUntil = SDL_GetTicks() + 300;
}

void ScreenElementMenu::SetMenuItemVisibleOnAllPages(const std::string& menuItemName, bool visible)
{
    for (auto& kv : m_MenuPageMap)
    {
        if (shared_ptr<ScreenElementMenuItem> pItem = kv.second->FindMenuItemByName(menuItemName))
        {
            pItem->VSetVisible(visible);
        }
    }
}

void ScreenElementMenu::ModifyMenuItemVisibilityDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Menu_Modifiy_Item_Visibility> pCastEventData =
        static_pointer_cast<EventData_Menu_Modifiy_Item_Visibility>(pEventData);

    std::string menuItemName = pCastEventData->GetMenuItemName();
    bool isVisible = pCastEventData->GetIsVisible();

    shared_ptr<ScreenElementMenuItem> pMenuItem = m_pActiveMenuPage->FindMenuItemByName(menuItemName);
    if (pMenuItem)
    {
        pMenuItem->VSetVisible(isVisible);
    }
    else
    {
        LOG_ERROR("Could not find menu item: " + menuItemName);
    }
}

void ScreenElementMenu::ModifyMenuItemStateDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Menu_Modify_Item_State> pCastEventData =
        static_pointer_cast<EventData_Menu_Modify_Item_State>(pEventData);

    MenuItemState state = StringToMenuItemStateEnum(pCastEventData->GetMenuItemState());
    shared_ptr<ScreenElementMenuItem> pMenuItem =
        m_pActiveMenuPage->FindMenuItemByName(pCastEventData->GetMenuItemName());
    if (pMenuItem)
    {
        pMenuItem->SetState(state);
    }
    else
    {
        LOG_ERROR("Could not find menu item: " + pCastEventData->GetMenuItemName());
    }
}

void ScreenElementMenu::IngameMenuResumeGameDelegate(IEventDataPtr pEventData)
{
    VSetVisible(false);
}

void ScreenElementMenu::IngameMenuEndLifeDelegate(IEventDataPtr pEventData)
{
    VSetVisible(false);
}

void ScreenElementMenu::IngameMenuEndGameDelegate(IEventDataPtr pEventData)
{
    VSetVisible(false);
}

//-----------------------------------------------------------------------------
//
// ScreenElementMenuPage implementation
//
//-----------------------------------------------------------------------------

// (pages that exist: the ReClaw font pictures of the last shown one are dropped)
static std::set<ScreenElementMenuPage*> s_LivePages;

ScreenElementMenuPage::ScreenElementMenuPage(SDL_Renderer* pRenderer)
    :
    m_pBackground(NULL),
    m_pRenderer(pRenderer),
    m_NumColumns(1),
    m_ItemsInColumn(0),
    m_CoinFrameIdx(0),
    m_AnimAccumMs(0),
    m_bMouseMode(false),
    m_LastMouseX(-1),
    m_LastMouseY(-1)
{
    s_LivePages.insert(this);

}

ScreenElementMenuPage::~ScreenElementMenuPage()
{
    s_LivePages.erase(this);
    m_MenuItems.clear();
}

void ScreenElementMenuPage::VOnUpdate(uint32 msDiff)
{
    for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
    {
        pMenuItem->VOnUpdate(msDiff);
    }

    // Advance coin animation frames
    m_AnimAccumMs += msDiff;

    const uint32 COIN_FRAME_MS = 80;

    if (!m_CoinFrames.empty() && m_AnimAccumMs >= COIN_FRAME_MS)
    {
        m_CoinFrameIdx = (m_CoinFrameIdx + m_AnimAccumMs / COIN_FRAME_MS) % (int)m_CoinFrames.size();
    }

    // Clamp accumulator to avoid runaway on long frames
    if (m_AnimAccumMs >= COIN_FRAME_MS)
    {
        m_AnimAccumMs = m_AnimAccumMs % COIN_FRAME_MS;
    }

}

void ScreenElementMenuPage::VOnRender(uint32 msDiff)
{
    if (m_pBackground)
    {
        assert(m_pBackground->GetTexture() != NULL);

        // Render page background centered like main menu background
        SDL_Rect backgroundRect = GetScreenRect();
        SDL_Rect destRect;
        destRect.x = (int)g_MenuOffset.x;
        destRect.y = (int)g_MenuOffset.y;
        destRect.w = (int)(m_pBackground->GetWidth() * g_MenuScale.x);
        destRect.h = (int)(m_pBackground->GetHeight() * g_MenuScale.y);
        SDL_RenderCopy(m_pRenderer, m_pBackground->GetTexture(), &backgroundRect, &destRect);
    }

    for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
    {
        if (pMenuItem->VIsVisible())
        {
            pMenuItem->VOnRender(msDiff);
        }
    }

    shared_ptr<ScreenElementMenuItem> pActive = GetActiveMenuItem();
    if (m_HoldFocusUntil != 0)
    {
        int mouseX = 0, mouseY = 0;
        g_pApp->GetMouseState(&mouseX, &mouseY);
        if (m_bMouseMode && pActive)
        {
            const SDL_Rect r = pActive->GetMenuItemRect();
            const SDL_Point at = { (int)((mouseX - g_MenuOffset.x) / g_MenuScale.x), (int)((mouseY - g_MenuOffset.y) / g_MenuScale.y) };
            if (!SDL_PointInRect(&at, &r))
                g_pApp->WarpMouse((int)(g_MenuOffset.x + (r.x + r.w / 2) * g_MenuScale.x),
                                  (int)(g_MenuOffset.y + (r.y + r.h / 2) * g_MenuScale.y));
        }
        m_LastMouseX = mouseX;
        m_LastMouseY = mouseY;
        if ((int32)(SDL_GetTicks() - m_HoldFocusUntil) >= 0) m_HoldFocusUntil = 0;
    }

    // Draw spinning coins flanking the active menu item
    if (pActive && pActive->VIsVisible() && !m_CoinFrames.empty())
    {
        SDL_Rect itemRect = pActive->GetMenuItemRect();

        int screenX = (int)(g_MenuOffset.x + itemRect.x * g_MenuScale.x);
        int screenY = (int)(g_MenuOffset.y + itemRect.y * g_MenuScale.y);
        int screenW = (int)(itemRect.w * g_MenuScale.x);
        int screenH = (int)(itemRect.h * g_MenuScale.y);

        shared_ptr<Image> pCoin = m_CoinFrames[m_CoinFrameIdx];
        int coinW = (int)(pCoin->GetWidth() * g_MenuScale.x);
        int coinH = (int)(pCoin->GetHeight() * g_MenuScale.y);
        int coinY = screenY + (screenH - coinH) / 2;
        const int COIN_GAP = 4;

        SDL_Rect leftCoin  = { screenX - coinW - COIN_GAP, coinY, coinW, coinH };
        SDL_Rect rightCoin = { screenX + screenW + COIN_GAP, coinY, coinW, coinH };

        SDL_RenderCopy(m_pRenderer, pCoin->GetTexture(), NULL, &leftCoin);
        SDL_RenderCopy(m_pRenderer, pCoin->GetTexture(), NULL, &rightCoin);
    }
}

bool ScreenElementMenuPage::VOnEvent(SDL_Event& evt)
{
    int activeMenuItemIdx = GetActiveMenuItemIdx();
    // A page may legitimately have no focusable item (e.g. the game-over screen,
    // which is display text plus page-level KeyboardEvents). In that case skip
    // item-focus navigation but still let page KeyboardEvents be handled below.
    bool hasActiveItem = (activeMenuItemIdx >= 0);

    if (evt.type == SDL_KEYDOWN)
    {
        if (evt.key.repeat != 0)
        {
            return false;
        }

        // Any keyboard input switches to keyboard mode
        m_bMouseMode = false;

        SDL_Keycode keyCode = ReclawEventScancode(evt.key.keysym);
        if (keyCode == SDL_SCANCODE_DOWN)
        {
            if (hasActiveItem) MoveToMenuItemIdx(activeMenuItemIdx, 1);
            return true;
        }
        else if (keyCode == SDL_SCANCODE_UP)
        {
            if (hasActiveItem) MoveToMenuItemIdx(activeMenuItemIdx, -1);
            return true;
        }
        else if (keyCode == SDL_SCANCODE_LEFT)
        {
            // Let the active item consume left/right first (e.g. volume sliders
            // adjust their value). Only navigate columns if it doesn't.
            if (shared_ptr<ScreenElementMenuItem> pActiveItem = GetActiveMenuItem())
            {
                if (pActiveItem->TryHandleKey(evt.key.keysym.sym))
                {
                    return true;
                }
            }
            if (hasActiveItem) MoveToMenuItemInColumn(activeMenuItemIdx, -1);
            return true;
        }
        else if (keyCode == SDL_SCANCODE_RIGHT)
        {
            if (shared_ptr<ScreenElementMenuItem> pActiveItem = GetActiveMenuItem())
            {
                if (pActiveItem->TryHandleKey(evt.key.keysym.sym))
                {
                    return true;
                }
            }
            if (hasActiveItem) MoveToMenuItemInColumn(activeMenuItemIdx, 1);
            return true;
        }
        else if (m_KeyToEventMap.find(keyCode) != m_KeyToEventMap.end())
        {
            // HACK:
            if (keyCode == SDL_SCANCODE_ESCAPE ||
                keyCode == SDL_SCANCODE_SPACE ||
                keyCode == SDL_SCANCODE_RETURN)
            {
                SoundInfo soundInfo(SOUND_MENU_SELECT_MENU_ITEM);
                IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
                    new EventData_Request_Play_Sound(soundInfo)));
            }
            IEventMgr::Get()->VQueueEvent(m_KeyToEventMap[keyCode]);
            return true;
        }
        else if (keyCode == SDL_SCANCODE_SPACE ||
                 keyCode == SDL_SCANCODE_RETURN ||
                 keyCode == SDL_SCANCODE_KP_ENTER)
        {
            if (shared_ptr<ScreenElementMenuItem> pActiveMenuItem = GetActiveMenuItem())
            {
                if (!pActiveMenuItem->Press())
                {
                    LOG_WARNING("No event is assigned to button: " + pActiveMenuItem->GetName());
                }
                return true;
            }
            else
            {
                LOG_WARNING("Could not find any active menu item !");
            }
        }
    }
    else if (evt.type == SDL_MOUSEMOTION)
    {
        // Cursor position comes from the engine-owned pointer state (fed by the
        // Pointer Events bridge) in WASM; SDL_GetMouseState only tracks native mouse.
        int mouseX, mouseY;
#ifdef __EMSCRIPTEN__
        mouseX = g_pApp->GetPointerX();
        mouseY = g_pApp->GetPointerY();
#else
        g_pApp->GetMouseState(&mouseX, &mouseY);
#endif

        // While a slider is grabbed, drag updates its volume from the pointer X.
        if (shared_ptr<ScreenElementMenuItem> pSlider = m_pDraggedSlider.lock())
        {
            int menuX = (int)((mouseX - g_MenuOffset.x) / g_MenuScale.x);
            pSlider->SetVolumeFromPointerX(menuX);
            m_LastMouseX = mouseX;
            m_LastMouseY = mouseY;
            return true;
        }

        if (m_HoldFocusUntil != 0) return true;   // (see HoldFocus())

        if (mouseX != m_LastMouseX || mouseY != m_LastMouseY)
        {
            m_LastMouseX = mouseX;
            m_LastMouseY = mouseY;
            m_bMouseMode = true;

            SDL_Rect hoverPoint;
            hoverPoint.x = (int)((mouseX - g_MenuOffset.x) / g_MenuScale.x);
            hoverPoint.y = (int)((mouseY - g_MenuOffset.y) / g_MenuScale.y);
            hoverPoint.w = 1;
            hoverPoint.h = 1;

            for (int i = 0; i < (int)m_MenuItems.size(); i++)
            {
                if (!m_MenuItems[i]->CanBeFocused()) continue;
                SDL_Rect itemRect = m_MenuItems[i]->GetMenuItemRect();
                if (SDL_HasIntersection(&hoverPoint, &itemRect))
                {
                    if (i != activeMenuItemIdx)
                    {
                        FocusMenuItemAtIdx(i, true);
#ifdef __EMSCRIPTEN__
                        // Match gamepad menu-navigation haptic (light).
                        if (g_pApp->WasLastInputTouch())
                            HapticFeedback::Trigger(HapticPreset::Light);
#endif
                    }
                    return true;
                }
            }
        }
    }
    else if (evt.type == SDL_MOUSEBUTTONDOWN)
    {
        if (evt.button.button == SDL_BUTTON_LEFT)
        {
            m_bMouseMode = true;

            int mouseX, mouseY;
#ifdef __EMSCRIPTEN__
            mouseX = g_pApp->GetPointerX();
            mouseY = g_pApp->GetPointerY();
#else
            g_pApp->GetMouseState(&mouseX, &mouseY);
#endif

            SDL_Rect clickPoint;
            clickPoint.x = (int)((mouseX - g_MenuOffset.x) / g_MenuScale.x);
            clickPoint.y = (int)((mouseY - g_MenuOffset.y) / g_MenuScale.y);
            clickPoint.w = 1;
            clickPoint.h = 1;

            // Volume sliders first: a click on the track sets the volume and starts
            // a drag. Checked before the button loop so a track click doesn't fall
            // through to the on/off button sitting behind the slider.
            for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
            {
                if (!pMenuItem->IsSlider() || !pMenuItem->VIsVisible())
                {
                    continue;
                }
                SDL_Rect trackRect = pMenuItem->GetSliderTrackRect();
                if (SDL_HasIntersection(&clickPoint, &trackRect))
                {
                    pMenuItem->SetVolumeFromPointerX(clickPoint.x);
                    m_pDraggedSlider = pMenuItem;
#ifdef __EMSCRIPTEN__
                    if (g_pApp->WasLastInputTouch())
                        HapticFeedback::Trigger(HapticPreset::Light);
#endif
                    return true;
                }
            }

            for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
            {
                SDL_Rect itemRect = pMenuItem->GetMenuItemRect();
                if (SDL_HasIntersection(&clickPoint, &itemRect))
                {
                    if (pMenuItem->CanBeFocused())
                    {
                        DeactivateAllMenuItems();
#ifdef __EMSCRIPTEN__
                        // Match gamepad menu-select haptic (medium).
                        if (g_pApp->WasLastInputTouch())
                            HapticFeedback::Trigger(HapticPreset::Medium);
#endif
                        pMenuItem->Press();
                        return true;
                    }
                }
            }

            // A page with nothing to press (GAME OVER): a tap or a click
            // anywhere does what Enter does there
            bool anyButton = false;
            for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
            {
                if (pMenuItem->CanBeFocused()) { anyButton = true; break; }
            }
            auto enterIt = m_KeyToEventMap.find(SDL_SCANCODE_RETURN);
            if (!anyButton && enterIt != m_KeyToEventMap.end())
            {
                IEventMgr::Get()->VQueueEvent(enterIt->second);
                return true;
            }
        }
    }
    else if (evt.type == SDL_MOUSEBUTTONUP)
    {
        // End any slider drag.
        if (!m_pDraggedSlider.expired())
        {
            m_pDraggedSlider.reset();
            return true;
        }
    }

    for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
    {
        if (pMenuItem->VOnEvent(evt))
        {
            return true;
        }
    }

    return false;
}

bool ScreenElementMenuPage::Initialize(TiXmlElement* pElem)
{
    std::string pageName;
    ParseValueFromXmlElem(&pageName, pElem->FirstChildElement("PageName"));
    m_PageType = StringToMenuPageEnum(pageName);

    // Parse column layout (optional)
    if (pElem->FirstChildElement("Columns"))
    {
        ParseValueFromXmlElem(&m_NumColumns, pElem->FirstChildElement("Columns"));
    }
    if (pElem->FirstChildElement("ItemsInColumn"))
    {
        ParseValueFromXmlElem(&m_ItemsInColumn, pElem->FirstChildElement("ItemsInColumn"));
    }

    // This can be nullptr
    m_pBackground = LoadImageFromXmlElement(pElem->FirstChildElement("BackgroundImage"));

    // Load all menu items
    for (TiXmlElement* pMenuItemElem = pElem->FirstChildElement("MenuItem");
        pMenuItemElem != NULL;
        pMenuItemElem = pMenuItemElem->NextSiblingElement("MenuItem"))
    {
        // <Only>touch</Only> / <Only>notouch</Only>: an item for the builds with /
        // without on-screen controls (not made at all elsewhere: no memory taken)
        std::string only;
        if (ParseValueFromXmlElem(&only, pMenuItemElem->FirstChildElement("Only")) &&
            (only == "pc" ? !BaseGameApp::ResolutionSupported() : (only == "touch") != TouchPad::HasScreen()))
        {
            continue;
        }

        shared_ptr<ScreenElementMenuItem> pItem(new ScreenElementMenuItem(m_pRenderer));
        const Uint32 itemT0 = SDL_GetTicks();
#if defined(RECLAW_LOWMEM)
        {
            std::string traceName;
            ParseValueFromXmlElem(&traceName, pMenuItemElem->FirstChildElement("Name"));
            char sp[32];
            snprintf(sp, sizeof(sp), ", sp %p", __builtin_frame_address(0));
            LOWMEM_TRACE("menu:   item " + traceName + ", " + MemStats::Report() + sp);
        }
#endif
        bool itemOk = false;
        try
        {
            itemOk = pItem->Initialize(pMenuItemElem);
        }
        catch (const std::exception& e)
        {
            LOG_ERROR(std::string("Exception while building a menu item: ") + e.what());
        }
        catch (...)
        {
            LOG_ERROR("Unknown exception while building a menu item");
        }
#if defined(RECLAW_LOWMEM)
        LOWMEM_TRACE(std::string("menu:   item ") + (itemOk ? "ok" : "FAILED"));
#endif
        if (!itemOk)
        {
            std::string failedName;
            ParseValueFromXmlElem(&failedName, pMenuItemElem->FirstChildElement("Name"));
            LOG_ERROR("Could not initialize menu item " + failedName);
            return false;
        }
        const Uint32 itemMs = SDL_GetTicks() - itemT0;
        if (itemMs >= 40)
        {
            std::string itemName;
            ParseValueFromXmlElem(&itemName, pMenuItemElem->FirstChildElement("Name"));
            LOG_WARNING("  menu item " + itemName + " built in " + std::to_string(itemMs) + " ms");
        }

        m_MenuItems.push_back(pItem);
    }

    // <AutoLayout top="210" step="35" bottom="400" />: the buttons of the page
    // (items with <NoAutoLayout /> excepted) are put in rows from `top` down,
    // `step` apart, keeping their order. Items that shared a row (on / off
    // pairs) stay together; rows whose items are all hidden from the start
    // (other platforms) are left out. With too many rows the step shrinks so
    // that the last one is at most at `bottom`. Adding an item to such a page
    // needs no other position changes.
    if (TiXmlElement* pLayout = pElem->FirstChildElement("AutoLayout"))
    {
        m_bHasAutoLayout = true;
        pLayout->QueryIntAttribute("top", &m_LayoutTop);
        pLayout->QueryIntAttribute("step", &m_LayoutStep);
        pLayout->QueryIntAttribute("bottom", &m_LayoutBottom);
        ApplyAutoLayout();
    }

    // Load coin animation frames (/STATES/MENU/IMAGES/COINS/FRAME001.PID .. FRAME009.PID)
    // The coin PIDs require the palette embedded in MENU.PCX (the menu background image).
    // Level palettes produce wrong colors — the menu state uses its own distinct palette.
    WapPal* pMenuPalette = nullptr;
    {
        Resource pcxRes("/states/menu/screens/menu.pcx");
        shared_ptr<ResourceHandle> pcxHandle = g_pApp->GetResourceCache()->GetHandle(&pcxRes);
        if (pcxHandle && pcxHandle->GetSize() > 769 &&
            (uint8_t)pcxHandle->GetDataBuffer()[pcxHandle->GetSize() - 769] == 0x0C)
        {
            // PCX extended palette: 0x0C marker + 768 bytes of RGB
            char* palStart = pcxHandle->GetDataBuffer() + pcxHandle->GetSize() - 768;
            pMenuPalette = WAP_PalLoadFromData(palStart, 768);
        }
    }
    bool bOwnsMenuPalette = (pMenuPalette != nullptr);
    if (!pMenuPalette)
    {
        LOG_WARNING("Could not extract palette from MENU.PCX, falling back to level1 palette");
        pMenuPalette = PalResourceLoader::LoadAndReturnPal("/level1/palettes/main.pal");
    }
    for (int i = 1; i <= 9; i++)
    {
        char path[64];
        snprintf(path, sizeof(path), "/states/menu/images/coins/frame%03d.pid", i);
        shared_ptr<Image> pFrame = PidResourceLoader::LoadAndReturnImage(path, pMenuPalette);
        if (pFrame)
        {
            m_CoinFrames.push_back(pFrame);
        }
    }
    if (bOwnsMenuPalette)
    {
        WAP_PalDestroy(pMenuPalette);
    }

    // Load all key events
    for (TiXmlElement* pKeyboardEvent = pElem->FirstChildElement("KeyboardEvent");
        pKeyboardEvent != NULL;
        pKeyboardEvent = pKeyboardEvent->NextSiblingElement("KeyboardEvent"))
    {
        std::string keyStr;
        DO_AND_CHECK(ParseValueFromXmlElem(&keyStr, pKeyboardEvent->FirstChildElement("KeyType")));

        auto findIt = g_StringToSDLKeyCodeMap.find(keyStr);
        if (findIt == g_StringToSDLKeyCodeMap.end())
        {
            LOG_ERROR("Failed to find corresponding SDL key to : " + keyStr);
            return false;
        }

        IEventDataPtr pGeneratedEvent = 
            XmlElemToGeneratedEvent(pKeyboardEvent->FirstChildElement("GeneratedEvent"));
        if (pGeneratedEvent == nullptr)
        {
            LOG_ERROR("Failed to create generated event for menu keyboard key: " + keyStr);
            return false;
        }

        m_KeyToEventMap.insert(std::make_pair(findIt->second, pGeneratedEvent));
    }

    return true;
}

void ScreenElementMenuPage::DeactivateAllMenuItems()
{
    for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
    {
        if (pMenuItem->GetState() == MenuItemState_Active)
        {
            pMenuItem->SetState(MenuItemState_Inactive);
        }
    }
}

int ScreenElementMenuPage::GetActiveMenuItemIdx()
{
    int idx = 0;
    for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
    {
        if (pMenuItem->GetState() == MenuItemState_Active)
        {
            return idx;
        }
        idx++;
    }

    return -1;
}

shared_ptr<ScreenElementMenuItem> ScreenElementMenuPage::GetActiveMenuItem()
{
    for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
    {
        if (pMenuItem->GetState() == MenuItemState_Active)
        {
            return pMenuItem;
        }
    }

    return nullptr;
}

bool ScreenElementMenuPage::MoveToMenuItemIdx(int oldIdx, int idxIncrement, bool playSound)
{
    if (m_MenuItems.empty())
    {
        return false;
    }

    DeactivateAllMenuItems();

    // Moving up
    int buttonIdx = oldIdx + idxIncrement;
    int tryCount = 0;

    while (true)
    {
        // No focusable item on this page (e.g. the game-over screen, which only
        // has display text). Bail gracefully instead of asserting/crashing.
        if (tryCount > (int)m_MenuItems.size())
        {
            return false;
        }

        // At first button and we pressed "up" -> move to last button
        if (buttonIdx < 0 && idxIncrement < 0)
        {
            buttonIdx = m_MenuItems.size() - 1;
        }
        // At last button
        if (buttonIdx >= (int)m_MenuItems.size() && idxIncrement > 0)
        {
            buttonIdx = 0;
        }

        if (m_MenuItems[buttonIdx]->Focus())
        {
            break;
        }

        buttonIdx += idxIncrement;
        tryCount++;
    }

    if (playSound)
    {
        SoundInfo soundInfo(SOUND_MENU_CHANGE_MENU_ITEM);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(soundInfo)));
    }

    return true;
}

bool ScreenElementMenuPage::MoveToMenuItemInColumn(int oldIdx, int columnOffset, bool playSound)
{
    // If no column layout is defined, do nothing
    if (m_NumColumns <= 1 || m_ItemsInColumn == 0)
    {
        return false;
    }

    if (m_MenuItems.empty())
    {
        return false;
    }

    DeactivateAllMenuItems();

    // Calculate current column and row
    int currentColumn = oldIdx / m_ItemsInColumn;
    int currentRow = oldIdx % m_ItemsInColumn;

    // Calculate target column (with wrapping)
    int targetColumn = currentColumn + columnOffset;
    if (targetColumn < 0)
    {
        targetColumn = m_NumColumns - 1;
    }
    else if (targetColumn >= m_NumColumns)
    {
        targetColumn = 0;
    }

    // Calculate target index
    int targetIdx = (targetColumn * m_ItemsInColumn) + currentRow;

    // Make sure target index is within bounds
    if (targetIdx >= (int)m_MenuItems.size())
    {
        // If we're out of bounds, try to find the last item in the target column
        targetIdx = (targetColumn * m_ItemsInColumn) + m_ItemsInColumn - 1;
        while (targetIdx >= (int)m_MenuItems.size() && targetIdx >= targetColumn * m_ItemsInColumn)
        {
            targetIdx--;
        }
    }

    // Try to focus the target item, if it can't be focused, try adjacent items in the same column
    int tryCount = 0;
    int direction = (targetIdx > oldIdx) ? -1 : 1; // Try going up first in the target column

    while (tryCount < m_ItemsInColumn)
    {
        if (targetIdx >= 0 && targetIdx < (int)m_MenuItems.size())
        {
            if (m_MenuItems[targetIdx]->Focus())
            {
                if (playSound)
                {
                    SoundInfo soundInfo(SOUND_MENU_CHANGE_MENU_ITEM);
                    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
                        new EventData_Request_Play_Sound(soundInfo)));
                }
                return true;
            }
        }

        // Try next item in the same column
        targetIdx += direction;

        // If we've gone outside the column, switch direction
        int targetCol = targetIdx / m_ItemsInColumn;
        if (targetCol != targetColumn)
        {
            if (direction == -1)
            {
                direction = 1;
                targetIdx = (targetColumn * m_ItemsInColumn) + currentRow + 1;
            }
            else
            {
                break; // We've tried both directions
            }
        }

        tryCount++;
    }

    // If we couldn't find any focusable item in target column, stay on current item
    if (oldIdx >= 0 && oldIdx < (int)m_MenuItems.size())
    {
        m_MenuItems[oldIdx]->Focus();
    }

    return false;
}

bool ScreenElementMenuPage::FocusMenuItemAtIdx(int idx, bool playSound)
{
    if (idx < 0 || idx >= (int)m_MenuItems.size())
        return false;
    if (!m_MenuItems[idx]->CanBeFocused())
        return false;

    DeactivateAllMenuItems();
    m_MenuItems[idx]->Focus();

    if (playSound)
    {
        SoundInfo soundInfo(SOUND_MENU_CHANGE_MENU_ITEM);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(soundInfo)));
    }
    return true;
}

void ScreenElementMenuPage::ApplyAutoLayout()
{
    if (!m_bHasAutoLayout) return;
    int top = m_LayoutTop, step = m_LayoutStep, bottom = m_LayoutBottom;
    std::vector<double> rows;
    std::map<double, bool> rowShown;
    for (auto& pItem : m_MenuItems)
    {
        if (!pItem->IsButton() || !pItem->TakesPartInLayout()) continue;
        double y = pItem->GetLayoutY();
        if (std::find(rows.begin(), rows.end(), y) == rows.end()) rows.push_back(y);
        rowShown[y] = rowShown[y] || pItem->VIsVisible();
    }
    rows.erase(std::remove_if(rows.begin(), rows.end(), [&](double y) { return !rowShown[y]; }), rows.end());
    std::sort(rows.begin(), rows.end());
    if (rows.size() > 1 && top + step * (int)(rows.size() - 1) > bottom)
    {
        step = std::max(32, (bottom - top) / (int)(rows.size() - 1)); // letters ~30 px tall: never closer
        // (too many rows even so: the first ones higher, so the last stays on the screen)
        const int last = 440;
        if (top + step * (int)(rows.size() - 1) > last) top = std::max(100, last - step * (int)(rows.size() - 1));
    }
    std::map<double, double> newY;
    for (size_t i = 0; i < rows.size(); ++i) newY[rows[i]] = top + step * (double)i;
    for (auto& pItem : m_MenuItems)
    {
        if (!pItem->IsButton() || !pItem->TakesPartInLayout()) continue;
        auto it = newY.find(pItem->GetLayoutY());
        if (it != newY.end()) pItem->SetLayoutY(it->second);
    }
}

void ScreenElementMenuPage::OnPageLoaded()
{
    // ReClaw font pictures: only the shown page keeps them (memory)
    {
        static ScreenElementMenuPage* s_pLastPage = nullptr;
        if (s_pLastPage && s_pLastPage != this && s_LivePages.count(s_pLastPage))
        {
            for (auto& pItem : s_pLastPage->m_MenuItems) pItem->DropReclawImages();
        }
        s_pLastPage = this;
    }
    for (shared_ptr<ScreenElementMenuItem> pItem : m_MenuItems)
    {
        pItem->ReEvaluateVisibilityCondition();
        pItem->ReEvaluateStateCondition();
    }
    ApplyAutoLayout();

    // Focus on first active button
    MoveToMenuItemIdx(m_MenuItems.size() - 1, 1, false);
}

shared_ptr<ScreenElementMenuItem> ScreenElementMenuPage::FindMenuItemByName(std::string name)
{
    for (shared_ptr<ScreenElementMenuItem> pMenuItem : m_MenuItems)
    {
        if (pMenuItem->GetName() == name)
        {
            return pMenuItem;
        }
    }

    return nullptr;
}

//-----------------------------------------------------------------------------
//
// ScreenElementMenuItem implementation
//
//-----------------------------------------------------------------------------

ScreenElementMenuItem::ScreenElementMenuItem(SDL_Renderer* pRenderer)
    :
    m_pRenderer(pRenderer),
    m_State(MenuItemState_None),
    m_Hotkey(SDL_SCANCODE_UNKNOWN),
    m_bVisible(true)
{

}

ScreenElementMenuItem::~ScreenElementMenuItem()
{

}

shared_ptr<Image> ScreenElementMenuItem::GetReclawImage(MenuItemState state)
{
    if (state != MenuItemState_Active && state != MenuItemState_Disabled) state = MenuItemState_Inactive;
    auto it = m_ReclawImages.find(state);
    if (it != m_ReclawImages.end()) return it->second;
    int look = state == MenuItemState_Active ? 1 : (state == MenuItemState_Disabled ? 2 : 0);

    // The text must fit where the game's picture was: a list in two columns
    // (levels) ran into the next column. Left-aligned items get the picture's
    // width (and a little), centred ones the menu's width. Worked out once,
    // the same size for every state.
    if (m_ReclawFitSize == 0)
    {
        // (lists of left-aligned items - the levels - are dense: a smaller
        // size to start with, so most of them share it)
        const int base = m_bCentered ? m_ReclawSize : std::min(m_ReclawSize, 21);
        m_ReclawFitSize = base;
        shared_ptr<Image> pProbe = MenuFont::Render(m_ReclawText, 0, base);
        shared_ptr<Image> pClassic = m_Images[MenuItemState_Inactive];
        if (!pClassic) for (auto& kv : m_Images) if (kv.second) { pClassic = kv.second; break; }
        int maxW = 600;
        if (ReclawTrackX() > 0) maxW = ReclawTrackX() - 12;
        if (!m_bCentered && pClassic && pClassic->GetWidth() > 0) maxW = pClassic->GetWidth() + 4;
        if (pProbe && pProbe->GetWidth() > maxW)
        {
            m_ReclawFitSize = std::max(12, base * maxW / pProbe->GetWidth());
        }
        else if (pProbe && look == 0)
        {
            m_ReclawImages[state] = pProbe;
            return pProbe;
        }
    }

    shared_ptr<Image> pImage = MenuFont::Render(m_ReclawText, look, m_ReclawFitSize);
    m_ReclawImages[state] = pImage;   // (also a failed one: not tried again every frame)
    return pImage;
}

// Where the ReClaw text goes, in menu coordinates: centred where the
// original picture is (centred items) or from its left edge.
bool ScreenElementMenuItem::GetReclawRect(shared_ptr<Image>& pImage, SDL_Rect& rect)
{
    pImage = GetReclawImage(m_State);
    if (!pImage) return false;

    shared_ptr<Image> pClassic = m_Images[MenuItemState_Inactive];
    if (!pClassic) for (auto& kv : m_Images) if (kv.second) { pClassic = kv.second; break; }
    int cw = pClassic ? pClassic->GetWidth() : 0;
    int ch = pClassic ? pClassic->GetHeight() : 35;
    int cy = (int)m_Position.y + (pClassic ? m_DrawOffsetY : 0) + ch / 2;

    rect.w = pImage->GetWidth();
    rect.h = pImage->GetHeight();
    rect.x = m_bCentered ? (int)m_Position.x + cw / 2 - rect.w / 2 : (int)m_Position.x;
    // Sound and music: the picture's left part is the text, the rest the
    // volume track (drawn from the picture) - the text centred in the left part
    if (ReclawTrackX() > 0)
    {
        rect.x = (int)m_Position.x + (ReclawTrackX() - 8) / 2 - rect.w / 2;
    }
    rect.y = cy - rect.h / 2;
    return true;
}

// Where the volume track begins in the sound / music picture (0: no track)
int ScreenElementMenuItem::ReclawTrackX()
{
    if (m_Name.compare(0, 6, "SOUND_") != 0 && m_Name.compare(0, 6, "MUSIC_") != 0) return 0;
    shared_ptr<Image> pClassic = m_Images[MenuItemState_Inactive];
    if (!pClassic || pClassic->GetWidth() < 400) return 0;
    return 300;
}

void ScreenElementMenuItem::VOnUpdate(uint32 msDiff)
{
    // Visual feedback for volume sliders - move the knob based on current volume
    // This is necessary because the XML system doesn't handle slider positioning automatically
    if (m_Name == "SOUND_KNOB")
    {
        int soundVolume = g_pApp->GetAudio()->GetSoundVolume();
        // Move the knob horizontally based on volume (0-100% -> 0-200 pixels)
        m_Position.SetX(m_DefaultPosition.x + (soundVolume * 2));
    }
    else if (m_Name == "MUSIC_KNOB")
    {
        int musicVolume = g_pApp->GetAudio()->GetMusicVolume();
        // Move the knob horizontally based on volume (0-100% -> 0-200 pixels)
        // Now both sliders use DeltaVolume: 10, so they have the same step size
        m_Position.SetX(m_DefaultPosition.x + (musicVolume * 2));
    }
    else if (m_Name == "RUMBLE_KNOB")
    {
        // Options > Controls: vibration strength 0-100 % -> 0-200 pixels
        m_Position.SetX(m_DefaultPosition.x + (HapticFeedback::GetStrength() * 2));
    }
}

// Volume 0-100 maps to knob X in [m_DefaultPosition.x, m_DefaultPosition.x + 200]
// (see VOnUpdate). SLIDER_TRACK_PIXELS is that 200px span.
static const int SLIDER_TRACK_PIXELS = 200;

// The touch controls' visibility: the space between text and track (the coin), the knob's
// size, and what the track and the sample button take beside the text.
static const int TOUCH_TRACK_GAP = 34, TOUCH_KNOB = 16, TOUCH_SAMPLE = 34;
static const int TOUCH_SIDE = TOUCH_TRACK_GAP + SLIDER_TRACK_PIXELS + TOUCH_KNOB + 14 + TOUCH_SAMPLE;

SDL_Rect ScreenElementMenuItem::GetSliderTrackRect()
{
    if (IsTouchOpacity())
    {
        const SDL_Rect text = GetMenuItemRect();
        SDL_Rect track = { text.x + text.w + TOUCH_TRACK_GAP, text.y + text.h / 2 - 16,
                           SLIDER_TRACK_PIXELS + TOUCH_KNOB, 32 };
        return track;
    }

    int knobW, knobH;
    SDL_QueryTexture(m_Images[m_State]->GetTexture(), NULL, NULL, &knobW, &knobH);

    // Track spans the full volume range plus the knob width, with a little vertical
    // padding around the knob so it's comfortable to grab with a pointer.
    const int vPad = knobH / 2;
    SDL_Rect track;
    track.x = (int)m_DefaultPosition.x;
    track.y = (int)m_DefaultPosition.y - vPad;
    track.w = SLIDER_TRACK_PIXELS + knobW;
    track.h = knobH + vPad * 2;
    return track;
}

void ScreenElementMenuItem::SetVolumeFromPointerX(int menuX)
{
    if (!IsSlider())
    {
        return;
    }
    if (IsTouchOpacity())
    {
        const int percent = (menuX - GetSliderTrackRect().x - TOUCH_KNOB / 2) * 100 / SLIDER_TRACK_PIXELS;
        TouchPad::SetOpacity((max(0, min(100, percent)) + 5) / 10 * 10);
        return;
    }

    // Options > Controls: the vibration strength slider (10 % steps)
    if (m_Name == "RUMBLE_KNOB")
    {
        if (!HapticFeedback::IsEnabled()) return;
        int knobW, knobH;
        SDL_QueryTexture(m_Images[m_State]->GetTexture(), NULL, NULL, &knobW, &knobH);
        int strength = ((menuX - (int)m_DefaultPosition.x - knobW / 2) * 100) / SLIDER_TRACK_PIXELS;
        strength = ((strength + 5) / 10) * 10;
        strength = max((int)HapticFeedback::kMinStrength, min((int)HapticFeedback::kMaxStrength, strength));
        // (dragging: a buzz only when the value really changes)
        if (strength != HapticFeedback::GetStrength())
        {
            IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Menu_Set_Rumble(-1, strength)));
        }
        return;
    }

    // Ignore slider input when the corresponding channel is toggled off — a muted
    // channel's volume can't be adjusted (matches the on/off button gating it).
    bool isMusic = (m_Name == "MUSIC_KNOB");
    if (isMusic ? !g_pApp->GetAudio()->IsMusicActive()
                : !g_pApp->GetAudio()->IsSoundActive())
    {
        return;
    }

    // Center the knob under the pointer: subtract half the knob width so the
    // grabbed point tracks the cursor rather than the knob's left edge.
    int knobW, knobH;
    SDL_QueryTexture(m_Images[m_State]->GetTexture(), NULL, NULL, &knobW, &knobH);
    int relX = menuX - (int)m_DefaultPosition.x - knobW / 2;

    int volume = (relX * 100) / SLIDER_TRACK_PIXELS;
    volume = max(0, min(100, volume));

    // Snap to the same 10% steps the keyboard/gamepad use (DeltaVolume: 10), so
    // dragging lands on the same discrete values rather than arbitrary ones.
    volume = ((volume + 5) / 10) * 10;
    volume = max(0, min(100, volume));

    IEventMgr::Get()->VQueueEvent(IEventDataPtr(
        new EventData_Set_Volume(volume, false /*absolute*/, isMusic)));
}

void ScreenElementMenuItem::VOnRender(uint32 msDiff)
{
    RenderItem(msDiff);
    if (IsTouchOpacity()) RenderTouchOpacity();
}

// The slider beside the text, and a button as visible as it will be in the game.
void ScreenElementMenuItem::RenderTouchOpacity()
{
    const SDL_Rect track = GetSliderTrackRect();
    const float cy = track.y + track.h / 2.0f;
    auto box = [&](float x, float y, float w, float h, SDL_Color c)
    {
        SDL_Rect r = { (int)(g_MenuOffset.x + x * g_MenuScale.x), (int)(g_MenuOffset.y + y * g_MenuScale.y),
                       std::max(1, (int)(w * g_MenuScale.x)), std::max(1, (int)(h * g_MenuScale.y)) };
        SDL_SetRenderDrawColor(m_pRenderer, c.r, c.g, c.b, c.a);
        SDL_RenderFillRect(m_pRenderer, &r);
    };
    const SDL_Color edge = { 40, 20, 5, 220 }, gold = { 226, 182, 92, 255 }, light = { 250, 224, 150, 255 };
    const SDL_Color dark = { 110, 78, 34, 255 }, white = { 255, 255, 255, 255 };
    const bool active = m_State == MenuItemState_Active;
    const float x0 = track.x + TOUCH_KNOB / 2.0f, len = (float)SLIDER_TRACK_PIXELS;
    const float knob = x0 + len * TouchPad::Opacity() / 100.0f;
    SDL_SetRenderDrawBlendMode(m_pRenderer, SDL_BLENDMODE_BLEND);
    box(x0 - 2, cy - 5, len + 4, 10, edge);
    box(x0, cy - 3, len, 6, dark);
    if (knob > x0) box(x0, cy - 3, knob - x0, 6, gold);
    box(knob - TOUCH_KNOB / 2.0f, cy - 12, (float)TOUCH_KNOB, 24, edge);
    box(knob - TOUCH_KNOB / 2.0f + 2, cy - 10, TOUCH_KNOB - 4.0f, 20, active ? white : light);

    TouchPad::DrawSample(m_pRenderer,
        (float)(g_MenuOffset.x + (track.x + track.w + 14 + TOUCH_SAMPLE / 2.0) * g_MenuScale.x),
        (float)(g_MenuOffset.y + cy * g_MenuScale.y), (float)(TOUCH_SAMPLE / 2.0 * g_MenuScale.y));
}

// Options > Controls: the vibration slider has no picture of its own (the
// sound and music tracks are part of the game's pictures), so its track is
// drawn here in the ReClaw style - a gold bar with - and + at its ends -
// under the game's own knob. Dimmed while vibration is off.
static void RenderRumbleTrack(SDL_Renderer* pRenderer, float x0, float x1, float cy, bool enabled)
{
    auto box = [&](float x, float y, float w, float h, SDL_Color c)
    {
        SDL_Rect rr = { (int)(g_MenuOffset.x + x * g_MenuScale.x), (int)(g_MenuOffset.y + y * g_MenuScale.y),
                        std::max(1, (int)(w * g_MenuScale.x)), std::max(1, (int)(h * g_MenuScale.y)) };
        SDL_SetRenderDrawColor(pRenderer, c.r, c.g, c.b, c.a);
        SDL_RenderFillRect(pRenderer, &rr);
    };
    const Uint8 a = enabled ? 255 : 110;
    const SDL_Color edge = { 40, 20, 5, (Uint8)(enabled ? 200 : 90) }, gold = { 226, 182, 92, a }, light = { 250, 224, 150, a };
    SDL_SetRenderDrawBlendMode(pRenderer, SDL_BLENDMODE_BLEND);
    // - (left of the bar) and + (right of it)
    box(x0 - 15, cy - 2.5f, 10, 5, edge);
    box(x0 - 14, cy - 1.5f, 8, 3, gold);
    box(x1 + 5, cy - 2.5f, 10, 5, edge);
    box(x1 + 7.5f, cy - 5.5f, 5, 11, edge);
    box(x1 + 6, cy - 1.5f, 8, 3, gold);
    box(x1 + 8.5f, cy - 4.5f, 3, 9, gold);
    // the bar
    box(x0, cy - 3.5f, x1 - x0, 7, edge);
    box(x0 + 1, cy - 2.5f, x1 - x0 - 2, 5, gold);
    box(x0 + 1, cy - 2.5f, x1 - x0 - 2, 1.5f, light);
}

void ScreenElementMenuItem::RenderItem(uint32 msDiff)
{
    if (m_Name == "RUMBLE_KNOB" && m_Images[m_State])
    {
        int knobW, knobH;
        SDL_QueryTexture(m_Images[m_State]->GetTexture(), NULL, NULL, &knobW, &knobH);
        const bool enabled = HapticFeedback::IsEnabled();
        RenderRumbleTrack(m_pRenderer, m_DefaultPosition.x, m_DefaultPosition.x + SLIDER_TRACK_PIXELS + knobW,
                          m_DefaultPosition.y + m_DrawOffsetY + knobH / 2.0f, enabled);
        SDL_Texture* pKnob = m_Images[m_State]->GetTexture();
        SDL_SetTextureAlphaMod(pKnob, enabled ? 255 : 110);
        SDL_Rect r = { (int)(g_MenuOffset.x + (m_Position.x + m_Images[m_State]->GetOffsetX()) * g_MenuScale.x),
                       (int)(g_MenuOffset.y + (m_Position.y + m_DrawOffsetY) * g_MenuScale.y),
                       (int)(knobW * g_MenuScale.x), (int)(knobH * g_MenuScale.y) };
        SDL_RenderCopy(m_pRenderer, pKnob, NULL, &r);
        SDL_SetTextureAlphaMod(pKnob, 255);
        return;
    }

    // Credits and controls: the whole screen written in the chosen font (the
    // picture from ASSETS when it cannot be)
    if (m_FontScreen != 0)
    {
        if (m_FontScreenMade != MenuFont::Current())
        {
            m_FontScreenMade = MenuFont::Current();
            m_FontScreenImage = m_FontScreen == 1 ? CreditsScreen::Build() : ControlsScreen::Build();
        }
        if (m_FontScreenImage && m_FontScreenImage->GetTexture())
        {
            SDL_Rect r = { (int)(g_MenuOffset.x + m_Position.x * g_MenuScale.x), (int)(g_MenuOffset.y + m_Position.y * g_MenuScale.y),
                           (int)(m_FontScreenImage->GetWidth() * g_MenuScale.x), (int)(m_FontScreenImage->GetHeight() * g_MenuScale.y) };
            SDL_RenderCopy(m_pRenderer, m_FontScreenImage->GetTexture(), NULL, &r);
            return;
        }
    }

    // Options > Graphics > Font: ReClaw
    if ((MenuFont::IsReclaw() || m_bTextFallback) && !m_ReclawText.empty())
    {
        shared_ptr<Image> pImage;
        SDL_Rect r;
        if (GetReclawRect(pImage, r))
        {
            if (ReclawTrackX() > 0)
            {
                // The volume track drawn in the ReClaw style (gold bar with a
                // dark edge, - and + at its ends) where the picture's track is;
                // the knob is still the game's own.
                shared_ptr<Image> pClassic = m_Images[MenuItemState_Inactive];
                const int lw = pClassic->GetWidth(), lh = pClassic->GetHeight();
                const float x0 = m_Position.x + ReclawTrackX() + 2, x1 = m_Position.x + lw - 2;
                const float cy = m_Position.y + m_DrawOffsetY + lh / 2.0f;
                auto box = [&](float x, float y, float w, float h, SDL_Color c)
                {
                    SDL_Rect rr = { (int)(g_MenuOffset.x + x * g_MenuScale.x), (int)(g_MenuOffset.y + y * g_MenuScale.y),
                                    std::max(1, (int)(w * g_MenuScale.x)), std::max(1, (int)(h * g_MenuScale.y)) };
                    SDL_SetRenderDrawColor(m_pRenderer, c.r, c.g, c.b, c.a);
                    SDL_RenderFillRect(m_pRenderer, &rr);
                };
                const SDL_Color edge = { 40, 20, 5, 200 }, gold = { 226, 182, 92, 255 }, light = { 250, 224, 150, 255 };
                SDL_SetRenderDrawBlendMode(m_pRenderer, SDL_BLENDMODE_BLEND);
                // - and +
                box(x0 - 1, cy - 2.5f, 10, 5, edge);
                box(x0, cy - 1.5f, 8, 3, gold);
                box(x1 - 9, cy - 2.5f, 10, 5, edge);
                box(x1 - 6.5f, cy - 5.5f, 5, 11, edge);
                box(x1 - 8, cy - 1.5f, 8, 3, gold);
                box(x1 - 5.5f, cy - 4.5f, 3, 9, gold);
                // the bar
                box(x0 + 11, cy - 3.5f, (x1 - 12) - (x0 + 11), 7, edge);
                box(x0 + 12, cy - 2.5f, (x1 - 13) - (x0 + 12), 5, gold);
                box(x0 + 12, cy - 2.5f, (x1 - 13) - (x0 + 12), 1.5f, light);
            }
            r.x = (int)(g_MenuOffset.x + r.x * g_MenuScale.x);
            r.y = (int)(g_MenuOffset.y + r.y * g_MenuScale.y);
            r.w = (int)(r.w * g_MenuScale.x);
            r.h = (int)(r.h * g_MenuScale.y);
            SDL_RenderCopy(m_pRenderer, pImage->GetTexture(), NULL, &r);
            return;
        }
    }

    // Greyed out without a picture of its own: the normal picture, darkened.
    bool greyed = false;
    if (m_State == MenuItemState_Disabled && !m_Images[MenuItemState_Disabled] && m_Images[MenuItemState_Inactive])
    {
        greyed = true;
    }
    shared_ptr<Image> pCurrImage = greyed ? m_Images[MenuItemState_Inactive] : m_Images[m_State];
    bool shadowPass = false;
    if (MenuFont::IsShaded())
    {
        // Font: Shaded - the game's letters with a shadow (made beside them)
        auto it = m_ShadedImages.find(greyed ? MenuItemState_Inactive : m_State);
        if (it != m_ShadedImages.end() && it->second) pCurrImage = it->second;
        // the release's own pictures (STEROWANIE, POWROT...): the shadow is
        // the same picture in black, drawn first, 3 px down and right
        else shadowPass = !m_bTextFallback;
    }
    if (pCurrImage == nullptr)
    {
        // (a picture that could not be made: another state's, or nothing -
        // drawing a missing one closed the game)
        for (auto& kv : m_Images) if (kv.second) { pCurrImage = kv.second; break; }
        static std::set<std::string> s_Reported;
        if (s_Reported.insert(m_Name).second)
            LOG_WARNING("Menu item " + m_Name + ": no picture for state " + ToStr(m_State));
        if (pCurrImage == nullptr) return;
    }

    SDL_Rect renderRect;
    renderRect.x = (int)(g_MenuOffset.x + (m_Position.x + pCurrImage->GetOffsetX()) * g_MenuScale.x);
    renderRect.y = (int)(g_MenuOffset.y + (m_Position.y + m_DrawOffsetY) * g_MenuScale.y);
    renderRect.w = (int)(pCurrImage->GetWidth() * g_MenuScale.x);
    renderRect.h = (int)(pCurrImage->GetHeight() * g_MenuScale.y);

    if (shadowPass && pCurrImage->GetTexture())
    {
        SDL_Texture* t = pCurrImage->GetTexture();
        SDL_Rect shadow = renderRect;
        shadow.x += (int)(3 * g_MenuScale.x + 0.5);
        shadow.y += (int)(3 * g_MenuScale.y + 0.5);
        SDL_SetTextureColorMod(t, 0, 0, 0);
        SDL_SetTextureAlphaMod(t, 210);
        SDL_RenderCopy(m_pRenderer, t, NULL, &shadow);
        SDL_SetTextureColorMod(t, 255, 255, 255);
        SDL_SetTextureAlphaMod(t, 255);
    }
    if (greyed)
    {
        SDL_SetTextureColorMod(pCurrImage->GetTexture(), 95, 95, 95);
        SDL_SetTextureAlphaMod(pCurrImage->GetTexture(), 200);
    }
    SDL_RenderCopy(m_pRenderer, pCurrImage->GetTexture(), NULL, &renderRect);
    if (greyed)
    {
        SDL_SetTextureColorMod(pCurrImage->GetTexture(), 255, 255, 255);
        SDL_SetTextureAlphaMod(pCurrImage->GetTexture(), 255);
    }
}

bool ScreenElementMenuItem::TryHandleKey(SDL_Keycode key)
{
    // Fire this item's per-key events (e.g. a slider's Left/Right -> ModifyVolume).
    // Returns true if the item had events bound to the key and consumed it.
    if (m_State != MenuItemState_Active)
    {
        return false;
    }
    if (IsTouchOpacity() && (key == SDLK_LEFT || key == SDLK_RIGHT))
    {
        TouchPad::SetOpacity(TouchPad::Opacity() + (key == SDLK_RIGHT ? 10 : -10));
        return true;
    }

    auto findIt = m_KeyToEventMap.find(SDL_GetScancodeFromKey(key));
    if (findIt == m_KeyToEventMap.end())
    {
        return false;
    }

    for (IEventDataPtr pEvent : findIt->second)
    {
        IEventMgr::Get()->VQueueEvent(pEvent);
    }
    return true;
}

bool ScreenElementMenuItem::VOnEvent(SDL_Event& evt)
{
    if (evt.type == SDL_KEYDOWN && 
        ReclawEventScancode(evt.key.keysym) == m_Hotkey &&
        m_bVisible)
    {
        return Press();
    }

    // Does not make sense to try to process event on inactive menu item
    if (m_State != MenuItemState_Active)
    {
        return false;
    }

    if (evt.type == SDL_KEYDOWN)
    {
        auto findIt = m_KeyToEventMap.find(ReclawEventScancode(evt.key.keysym));
        if (findIt != m_KeyToEventMap.end())
        {
            for (IEventDataPtr pEvent : findIt->second)
            {
                IEventMgr::Get()->VQueueEvent(pEvent);
            }
        }
    }

    return false;
}


#if defined(RECLAW_LOWMEM)
// (PS2: building one menu item ends the menu without an error - where)
#define ITEM_STEP(what) LOWMEM_TRACE(std::string("menu:     ") + (what))
#else
#define ITEM_STEP(what) do { } while (0)
#endif
bool ScreenElementMenuItem::Initialize(TiXmlElement* pElem)
{
    SetPointIfDefined(&m_Position, pElem->FirstChildElement("Position"), "x", "y");
    SetPointIfDefined(&m_DefaultPosition, pElem->FirstChildElement("Position"), "x", "y");
    ParseValueFromXmlElem(&m_Name, pElem->FirstChildElement("Name"));

    std::string menuItemStateStr;
    if (!ParseValueFromXmlElem(&menuItemStateStr, pElem->FirstChildElement("State")))
    {
        LOG_ERROR("No default state for menu item: " + m_Name);
        return false;
    }
    m_State = StringToMenuItemStateEnum(menuItemStateStr);

    if (TiXmlElement* pStateConditionElem = pElem->FirstChildElement("StateCondition"))
    {
        std::string conditionForStateStr, conditionTypeStr;
        ParseValueFromXmlElem(&conditionForStateStr, pStateConditionElem->FirstChildElement("ConditionForState"));
        ParseValueFromXmlElem(&conditionTypeStr, pStateConditionElem->FirstChildElement("ConditionType"));
        if (conditionTypeStr == "CheckpointReached")
        {
            int level = -1;
            int checkpoint = -1;
            ParseValueFromXmlElem(&level, pStateConditionElem->FirstChildElement("Level"));
            ParseValueFromXmlElem(&checkpoint, pStateConditionElem->FirstChildElement("Checkpoint"));
            assert(level != -1 && checkpoint != -1);

            m_StateCondition.conditionType = conditionTypeStr;
            m_StateCondition.conditionForState = conditionForStateStr;
            m_StateCondition.defaultState = menuItemStateStr;
            m_StateCondition.level = level;
            m_StateCondition.checkpoint = checkpoint;

            if (g_pApp->GetGameLogic()->GetGameSaveMgr()->HasCheckpointSave(level, checkpoint))
            {
                m_State = StringToMenuItemStateEnum(conditionForStateStr);
            }
        }
        else if (conditionTypeStr == "MovieUnlocked")
        {
            // Story movie of a chapter: unlocked once <Level> has been reached
            // (0 = always), and only when the movies were found at all.
            int level = 0;
            ParseValueFromXmlElem(&level, pStateConditionElem->FirstChildElement("Level"));
            // (checked again on every page opening: the difficulty may change)
            m_StateCondition.conditionType = conditionTypeStr;
            m_StateCondition.conditionForState = conditionForStateStr;
            m_StateCondition.defaultState = menuItemStateStr;
            m_StateCondition.level = level;
            // Levels past the last one (the ending) stay locked for now.
            if (MoviePlayer::IsAvailable() && level <= LEVELS_COUNT &&
                (level <= 0 || g_pApp->GetGameLogic()->GetGameSaveMgr()->HasCheckpointSave(level, 0)))
            {
                m_State = StringToMenuItemStateEnum(conditionForStateStr);
            }
        }
        else if (conditionTypeStr == "MultipleLanguages")
        {
            // Options > Language: only with several data/<language>/ folders.
            if (GameLanguages::CanChoose())
            {
                m_State = StringToMenuItemStateEnum(conditionForStateStr);
            }
        }
        else if (conditionTypeStr == "MoviesAvailable")
        {
            // Re-evaluate when returning from the language/settings page.
            m_StateCondition.conditionType = conditionTypeStr;
            m_StateCondition.conditionForState = conditionForStateStr;
            m_StateCondition.defaultState = menuItemStateStr;
            if (MoviePlayer::IsAvailable())
            {
                m_State = StringToMenuItemStateEnum(conditionForStateStr);
            }
        }
        else if (conditionTypeStr == "Experimental")
        {
            // Experimental modes (alpha): usable only with experimental=1 in
            // port_settings.txt (or switched on in the cheats screen).
            m_StateCondition.conditionType = conditionTypeStr;
            m_StateCondition.conditionForState = conditionForStateStr;
            m_StateCondition.defaultState = menuItemStateStr;
            if (PortSettings::GetBool("experimental", false))
            {
                m_State = StringToMenuItemStateEnum(conditionForStateStr);
            }
        }
        else if (conditionTypeStr == "SaveDataExists")
        {
            m_StateCondition.conditionType = conditionTypeStr;
            m_StateCondition.conditionForState = conditionForStateStr;
            m_StateCondition.defaultState = menuItemStateStr;

            if (g_pApp->GetGameLogic()->GetGameSaveMgr()->HasProgress())
            {
                m_State = StringToMenuItemStateEnum(conditionForStateStr);
            }
        }
    }

    if (TiXmlElement* pVisibilityConditionElem = pElem->FirstChildElement("VisibilityCondition"))
    {
        std::string conditionTypeStr;
        ParseValueFromXmlElem(&conditionTypeStr, pVisibilityConditionElem->FirstChildElement("ConditionType"));
        m_VisibilityConditionType = conditionTypeStr;
        
        // This element is visible only when certain condition is met
        // so it is safe to assume it is not visible by default
        m_bVisible = false;

        if (conditionTypeStr == "SoundOn")
        {
            if (g_pApp->GetAudio()->IsSoundActive())
            {
                m_bVisible = true;
            }
        }
        else if (conditionTypeStr == "SoundOff")
        {
            if (!g_pApp->GetAudio()->IsSoundActive())
            {
                m_bVisible = true;
            }
        }
        else if (conditionTypeStr == "MusicOn")
        {
            if (g_pApp->GetAudio()->IsMusicActive())
            {
                m_bVisible = true;
            }
        }
        else if (conditionTypeStr == "MusicOff")
        {
            if (!g_pApp->GetAudio()->IsMusicActive())
            {
                m_bVisible = true;
            }
        }
        // TODO: Implement these ones
        else if (conditionTypeStr == "VoiceOn")
        {
            m_bVisible = true;
        }
        else if (conditionTypeStr == "VoiceOn")
        {
            m_bVisible = false;
        }
        else if (conditionTypeStr == "AmbientOn")
        {
            m_bVisible = true;
        }
        else if (conditionTypeStr == "AmbientOff")
        {
            m_bVisible = false;
        }
        else if (conditionTypeStr == "GraphicsOptions" || conditionTypeStr == "AspectWide" || conditionTypeStr == "AspectClassic" ||
                 conditionTypeStr.compare(0, 7, "Filter:") == 0 || conditionTypeStr == "CrtOn" || conditionTypeStr == "CrtOff" ||
                 conditionTypeStr == "PcOnly" || conditionTypeStr.compare(0, 11, "Resolution:") == 0 || conditionTypeStr == "Shaders" || conditionTypeStr == "VideoModes")
        {
            ReEvaluateVisibilityCondition();
        }
        else if (conditionTypeStr == "SmoothOn")
        {
            m_bVisible = BaseGameApp::SmoothSupported() && BaseGameApp::Smooth();
        }
        else if (conditionTypeStr == "SmoothOff")
        {
            m_bVisible = BaseGameApp::SmoothSupported() && !BaseGameApp::Smooth();
        }
        else if (conditionTypeStr == "SubtitlesOn")
        {
            m_bVisible = Subtitles::IsEnabled();
        }
        else if (conditionTypeStr == "SubtitlesOff")
        {
            m_bVisible = !Subtitles::IsEnabled();
        }
        else if (conditionTypeStr == "CheatsUnlocked")
        {
            m_bVisible = CheatCode::IsUnlocked();
        }
        else if (conditionTypeStr == "Experimental")
        {
            // Experimental modes (alpha): shown only with experimental=1 in
            // port_settings.txt (or switched on in the cheats screen).
            m_bVisible = PortSettings::GetBool("experimental", false);
        }
        else if (conditionTypeStr == "WebOnly")
        {
            // Browser-only features (file export/import, fullscreen/aspect
            // toggles driven by JavaScript). Hidden in native builds.
#ifdef __EMSCRIPTEN__
            m_bVisible = true;
#endif
        }
        else if (conditionTypeStr == "FullscreenOn")
        {
#ifdef __EMSCRIPTEN__
            m_bVisible = (bool)EM_ASM_INT({ return document.fullscreenElement ? 1 : 0; });
#elif defined(RECLAW_DESKTOP_FULLSCREEN)
            m_bVisible = g_pApp->IsFullscreen();
#endif
        }
        else if (conditionTypeStr == "FullscreenOff")
        {
#ifdef __EMSCRIPTEN__
            m_bVisible = (bool)EM_ASM_INT({ return document.fullscreenElement ? 0 : 1; });
#elif defined(RECLAW_DESKTOP_FULLSCREEN)
            m_bVisible = !g_pApp->IsFullscreen();
#else
            m_bVisible = true;
#endif
        }
        else if (conditionTypeStr == "WidescreenOn")
        {
#ifdef __EMSCRIPTEN__
            m_bVisible = (bool)EM_ASM_INT({ return window.forceOriginalAspect ? 0 : 1; });
#else
            m_bVisible = true;
#endif
        }
        else if (conditionTypeStr == "WidescreenOff")
        {
#ifdef __EMSCRIPTEN__
            m_bVisible = (bool)EM_ASM_INT({ return window.forceOriginalAspect ? 1 : 0; });
#endif
        }
        else if (conditionTypeStr.compare(0, 9, "ViewZoom:") == 0 ||
                 conditionTypeStr == "RumbleOn" || conditionTypeStr == "RumbleOff")
        {
            ReEvaluateVisibilityCondition();
        }
        else if (conditionTypeStr.compare(0, 18, "LanguageAvailable:") == 0 ||
                 conditionTypeStr.compare(0, 5, "Cheat") == 0 || conditionTypeStr == "SpecialModeUnlocked" ||
                 conditionTypeStr == "NewModesAvailable" ||
                 conditionTypeStr == "FrontOn" || conditionTypeStr == "FrontOff" ||
                 conditionTypeStr == "PcFullscreenOn" || conditionTypeStr == "PcFullscreenOff" ||
                 conditionTypeStr == "PcOnly")
        {
            ReEvaluateVisibilityCondition();
        }
    }
    ITEM_STEP("types");
    std::string menuItemTypeStr;
    ParseValueFromXmlElem(&menuItemTypeStr, pElem->FirstChildElement("Type"));
    m_Type = StringToMenuItemType(menuItemTypeStr);

    ParseValueFromXmlElem(&m_bVisible, pElem->FirstChildElement("IsVisible"));
    if (pElem->FirstChildElement("NoAutoLayout")) m_bAutoLayout = false;

    // (an item drawn in the game's letters below does not need its pictures)
    bool usesGameFont = false;
    if (TiXmlElement* pFontElem = pElem->FirstChildElement("GameFontText"))
    {
        const char* t = Lang::Code() == "pl" ? pFontElem->GetText() : pFontElem->Attribute("en");
        usesGameFont = t && GameFont::Available();
        // menus with small letters lack some letters: then the pictures stay
        // (texts in another language than the game data: the ordinary font below)
        if (usesGameFont && GameFont::MixedCase() && !Lang::Mismatch()) usesGameFont = GameFont::Covers(Lang::Tr(t, t));
        if (t && Lang::Mismatch()) usesGameFont = true;
    }
    // Texts in another language than the game data (Options > Language >
    // interface): the release's pictures say the wrong thing, so an item
    // with a known picture text is drawn in letters (the game's ones when
    // it has all of them, else an ordinary font)
    std::string pictureText;
    if (Lang::Mismatch())
    {
        if (TiXmlElement* pImgElem = pElem->FirstChildElement("InactiveImage"))
            if (pImgElem->GetText())
                if (const char* t = MenuFont::PictureText(pImgElem->GetText(), Lang::Code() == "pl"))
                {
                    pictureText = t;
                    usesGameFont = true;
                }
    }
    if (!usesGameFont)
    {
        if (shared_ptr<Image> pImage = LoadImageFromXmlElement(pElem->FirstChildElement("DisabledImage")))
        {
            m_Images.insert(std::make_pair(MenuItemState_Disabled, pImage));
        }
        std::string inactivePath, activePath;
        if (shared_ptr<Image> pImage = LoadImageFromXmlElement(pElem->FirstChildElement("InactiveImage"), &inactivePath))
        {
            m_Images.insert(std::make_pair(MenuItemState_Inactive, pImage));
        }
        if (shared_ptr<Image> pImage = LoadImageFromXmlElement(pElem->FirstChildElement("ActiveImage"), &activePath))
        {
            // The release's selected pictures have a red rim; made from the
            // normal picture instead, with the same light glow as the items
            // drawn in the game's letters (one look in the whole menu)
            auto isPcx = [](const std::string& p) { return p.size() > 4 && p.compare(p.size() - 4, 4, ".pcx") == 0; };
            if (isPcx(inactivePath) && isPcx(activePath) && inactivePath != activePath)
            {
                if (shared_ptr<Image> pGlow = GameFont::ActivePicture(inactivePath, activePath))
                {
                    pGlow->SetOffset(pImage->GetOffsetX(), pImage->GetOffsetY());
                    pImage = pGlow;
                }
            }
            m_Images.insert(std::make_pair(MenuItemState_Active, pImage));
        }
    }

    ITEM_STEP("images");
    // <GameFontText>SKRZYŻUJ SZPADY PONOWNIE</GameFontText> (Polish): with the
    // Polish release the item is drawn in the game's own menu letters instead
    // of the pictures above. <GameFontUnderline>: letter to underline (default
    // 0, -1 none, -2 all).
    // The element's text is Polish; en="..." gives the English one (items
    // without it keep their pictures in the English release). Other
    // languages: the English text through lang/<code>/menu/strings.txt (the
    // English one when it is not translated). pictureText: the text of a
    // picture item, see above.
    if (pElem->FirstChildElement("GameFontText") || !pictureText.empty())
    {
        TiXmlElement* pFontElem = pElem->FirstChildElement("GameFontText");
        std::string translated;
        const char* fontText = pFontElem ? pFontElem->GetText() : nullptr;
        if (pFontElem && Lang::Code() != "pl")
        {
            fontText = pFontElem->Attribute("en");
            if (fontText && Lang::Code() != "en") fontText = (translated = Lang::Tr(fontText, fontText)).c_str();
        }
        // <GameFontValue>1280x720</GameFontValue>: after the text, the same in every language
        std::string value;
        if (fontText && ParseValueFromXmlElem(&value, pElem->FirstChildElement("GameFontValue")))
        {
            std::transform(value.begin(), value.end(), value.begin(), ::toupper);
            fontText = (translated = std::string(fontText) + ": " + value).c_str();
        }
        // no text in this language (no en="..."): the picture's text
        if (!fontText && !pictureText.empty()) fontText = pictureText.c_str();
        if (fontText && GameFont::Available())
        {
            int underline = 0;
            ParseValueFromXmlElem(&underline, pElem->FirstChildElement("GameFontUnderline"));
            std::string text = fontText;
            const std::pair<MenuItemState, GameFont::Look> looks[] = {
                { MenuItemState_Inactive, GameFont::Look::Normal },
                { MenuItemState_Active, GameFont::Look::Active },
                { MenuItemState_Disabled, GameFont::Look::Disabled },
            };
            for (const auto& l : looks)
            {
                // <GameFontScale>: size in percent (small notes)
                int scale = 100;
                ParseValueFromXmlElem(&scale, pElem->FirstChildElement("GameFontScale"));
                GameFont::Pixels px;
                if (!GameFont::RenderPixels(text, l.second, underline, px)) continue;
                // the shadow only for Font: Shaded (Classic is the game's letters
                // as they are - smaller items too, e.g. POZIOM TRUDNOŚCI)
                if (scale != 100) px = GameFont::Scale(px, scale);
                {
                    const int d = scale != 100 ? 2 : 3;
                    GameFont::Pixels shaded = GameFont::WithShadow(px, d, d, scale != 100 ? 200 : 210);
                    if (shared_ptr<Image> pShaded = GameFont::ToImage(shaded))
                        m_ShadedImages[l.first] = pShaded;   // Font: Shaded
                }
                if (shared_ptr<Image> pImage = GameFont::ToImage(px))
                {
                    m_Images[l.first] = pImage;
                    m_DrawOffsetY = -GameFont::ExtraTop() * scale / 100;
                }
            }
        }
        if (fontText && m_Images.empty())
        {
            // The game's letters could not be made (an unknown release of
            // the game): the text in an ordinary font, so the menu still works
            // (and drawn in the ReClaw font when that text is known, below).
            m_bTextFallback = true;
            static TTF_Font* s_pFallback = TTF_OpenFont(Platform::BundlePath("subtitles.ttf").c_str(), 30);
            if (!s_pFallback) s_pFallback = TTF_OpenFont(Platform::SplashFont().c_str(), 30);
            const std::pair<MenuItemState, SDL_Color> looks[] = {
                { MenuItemState_Inactive, SDL_Color{ 230, 190, 90, 255 } },
                { MenuItemState_Active, SDL_Color{ 255, 255, 255, 255 } },
                { MenuItemState_Disabled, SDL_Color{ 120, 110, 90, 255 } },
            };
            for (const auto& l : looks)
            {
                if (!s_pFallback) break;
                if (SDL_Surface* surface = TTF_RenderUTF8_Blended(s_pFallback, fontText, l.second))
                {
                    if (SDL_Texture* texture = SDL_CreateTextureFromSurface(g_pApp->GetRenderer(), surface))
                    {
                        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
                        m_Images[l.first] = shared_ptr<Image>(new Image(texture));
                    }
                    SDL_FreeSurface(surface);
                }
            }
        }
    }

    ITEM_STEP("gamefont text");
    // <GameFontCredits />: the credits screen in the game's menu letters.
    if (pElem->FirstChildElement("GameFontCredits"))
    {
        m_FontScreen = 1;   // (made when drawn, again for another font)
    }

    // <GameFontControls />: the controls screen in the game's menu letters.
    if (pElem->FirstChildElement("GameFontControls"))
    {
        m_FontScreen = 2;
    }

    ITEM_STEP("credits/controls");
    // Options > Graphics > Font: ReClaw - the text this item shows
    if ((m_Type == MenuItemType_Button || m_Type == MenuItemType_Text) &&
        !pElem->FirstChildElement("GameFontCredits") && !pElem->FirstChildElement("GameFontControls"))
    {
        const std::string code = Lang::Code();
        const bool polish = code == "pl";
        // Sentence case ("Nowa gra", "Nouvelle partie"); Title Case only in
        // English and German ("New Game", "Neues Spiel").
        const bool sentenceCase = code != "en" && code != "de";
        if (TiXmlElement* pFontElem = pElem->FirstChildElement("GameFontText"))
        {
            const char* t = polish ? pFontElem->GetText() : pFontElem->Attribute("en");
            if (t && !polish && code != "en") t = Lang::Tr(t, t);
            if (t) m_ReclawText = MenuFont::Prettify(t, sentenceCase);
            std::string value;
            if (t && ParseValueFromXmlElem(&value, pElem->FirstChildElement("GameFontValue"))) m_ReclawText += ": " + value;
        }
        // The Japanese release's quit question and its Yes / No are in
        // Japanese ("終了しますか？", "はい(Y)", "いいえ(N)"): those pictures
        // stay (no English text for them in the ReClaw font) unless the
        // texts are in another language (Options > Language > interface)
        bool japanesePicture = false;
        if (!Lang::Mismatch() && m_ReclawText.empty())
        {
            auto it = m_Images.find(MenuItemState_Inactive);
            TiXmlElement* pImgElem = pElem->FirstChildElement("InactiveImage");
            if (it != m_Images.end() && pImgElem && pImgElem->GetText())
            {
                std::string path = pImgElem->GetText();
                std::transform(path.begin(), path.end(), path.begin(), ::toupper);
                const int w = it->second->GetWidth(), h = it->second->GetHeight();
                japanesePicture = (path.find("/QUIT/005_AREYOUSURE.PCX") != std::string::npos && w == 228 && h == 31) ||
                                  (path.find("/QUIT/001_YES.PCX") != std::string::npos && w == 120 && h == 35) ||
                                  (path.find("/QUIT/003_NO.PCX") != std::string::npos && w == 140 && h == 35);
            }
        }
        if (m_ReclawText.empty() && !japanesePicture)
        {
            const char* names[] = { "InactiveImage", "ActiveImage", "DisabledImage" };
            for (const char* n : names)
            {
                TiXmlElement* pImgElem = pElem->FirstChildElement(n);
                if (!pImgElem || !pImgElem->GetText()) continue;
                if (const char* t = MenuFont::PictureText(pImgElem->GetText(), polish))
                {
                    m_ReclawText = t;
                    break;
                }
            }
        }
        m_ReclawSize = m_Type == MenuItemType_Text ? 38 : 30;
        int scale = 100;
        ParseValueFromXmlElem(&scale, pElem->FirstChildElement("GameFontScale"));
        if (scale != 100) m_ReclawSize = m_ReclawSize * scale / 100;
    }

    ITEM_STEP("reclaw text");
    // <Position x="320" y="100" align="center" />: x is the item's centre, so
    // texts of any length (e.g. translated releases) stay centred.
    if (TiXmlElement* pPosElem = pElem->FirstChildElement("Position"))
    {
        const char* align = pPosElem->Attribute("align");
        if (align && std::string(align) == "center") m_bCentered = true;
        if (align && std::string(align) == "center" && !m_Images.empty())
        {
            auto it = m_Images.find(MenuItemState_Inactive);
            if (it == m_Images.end()) it = m_Images.begin();
            int width = it->second->GetWidth();
            if (IsTouchOpacity()) width += TOUCH_SIDE;   // text and slider centred together
            m_Position.x -= width / 2;
            m_DefaultPosition.x -= width / 2;
        }
    }

    /*for (TiXmlElement* pMenuItemImageElem = pElem->FirstChildElement("MenuItemImage");
        pMenuItemImageElem != NULL;
        pMenuItemImageElem = pMenuItemImageElem->NextSiblingElement("MenuItemImage"))
    {
        shared_ptr<MenuItemImage> pMenuItemImage(new MenuItemImage);
        pMenuItemImage->pImage = LoadImageFromXmlElement(pMenuItemImageElem->FirstChildElement("Image"));
        ParseValueFromXmlElem(&pMenuItemImage->imageTag, pMenuItemImageElem->FirstChildElement("ImageTag"));

        std::string stateStr;
        pMenuItemImage->currentState = StringToMenuItemStateEnum(stateStr);

        if (pMenuItemImage->pImage == nullptr)
        {
            LOG_ERROR("Failed to load image with tag: " + pMenuItemImage->imageTag);
            return false;
        }

        m_MenuItemImageList.push_back(pMenuItemImage);
    }*/

    ITEM_STEP("position");
    std::string hotkeyStr;
    if (ParseValueFromXmlElem(&hotkeyStr, pElem->FirstChildElement("Hotkey")))
    {
        m_Hotkey = StringToSDLKeycode(hotkeyStr);
    }

    for (TiXmlElement* pGeneratedEventElem = pElem->FirstChildElement("GeneratedEvent");
         pGeneratedEventElem != NULL;
         pGeneratedEventElem = pGeneratedEventElem->NextSiblingElement("GeneratedEvent"))
    {
        IEventDataPtr pEvent = XmlElemToGeneratedEvent(pGeneratedEventElem);
        if (pEvent == nullptr)
        {
            LOG_ERROR("Failed to create generated event for menu item: " + m_Name);
            return false;
        }
        m_GeneratedEventList.push_back(pEvent);
    }

    ITEM_STEP("events");
    if (TiXmlElement* pStateEnterEventsElem = pElem->FirstChildElement("StateEnterEvents"))
    {
        for (TiXmlElement* pEventElem = pStateEnterEventsElem->FirstChildElement("Event");
            pEventElem != NULL;
            pEventElem = pEventElem->NextSiblingElement("Event"))
        {
            std::string forStateStr;
            if (!ParseValueFromXmlElem(&forStateStr, pEventElem->FirstChildElement("ForState")))
            {
                LOG_ERROR("StateEnterEvent is missing state element !");
                return false;
            }
            MenuItemState forState = StringToMenuItemStateEnum(forStateStr);

            IEventDataPtr pEvent = XmlElemToGeneratedEvent(pEventElem);
            if (pEvent == nullptr)
            {
                LOG_ERROR("Failed to create generated event for menu item: " + m_Name);
                return false;
            }
            
            m_StateEnterEventMap[forState].push_back(pEvent);
        }
    }

    if (TiXmlElement* pStateEnterEventsElem = pElem->FirstChildElement("StateLeaveEvents"))
    {
        for (TiXmlElement* pEventElem = pStateEnterEventsElem->FirstChildElement("Event");
            pEventElem != NULL;
            pEventElem = pEventElem->NextSiblingElement("Event"))
        {
            std::string forStateStr;
            if (!ParseValueFromXmlElem(&forStateStr, pEventElem->FirstChildElement("ForState")))
            {
                LOG_ERROR("StateEnterEvent is missing state element !");
                return false;
            }
            MenuItemState forState = StringToMenuItemStateEnum(forStateStr);

            IEventDataPtr pEvent = XmlElemToGeneratedEvent(pEventElem);
            if (pEvent == nullptr)
            {
                LOG_ERROR("Failed to create generated event for menu item: " + m_Name);
                return false;
            }

            m_StateLeaveEventMap[forState].push_back(pEvent);
        }
    }

    if (TiXmlElement* pKeyAllKeyEventsElem = pElem->FirstChildElement("KeyEvents"))
    {
        for (TiXmlElement* pKeyEventElem = pKeyAllKeyEventsElem->FirstChildElement("KeyEvent");
            pKeyEventElem != NULL;
            pKeyEventElem = pKeyEventElem->NextSiblingElement("KeyEvent"))
        {
            std::string keyStr;
            if (!ParseValueFromXmlElem(&keyStr, pKeyEventElem->FirstChildElement("Key")))
            {
                LOG_ERROR("KeyEvent has no Key defined !");
                return false;
            }
            SDL_Scancode keyCode = StringToSDLKeycode(keyStr);

            for (TiXmlElement* pEventElem = pKeyEventElem->FirstChildElement("Event");
                pEventElem != NULL;
                pEventElem = pEventElem->NextSiblingElement("Event"))
            {
                IEventDataPtr pEvent = XmlElemToGeneratedEvent(pEventElem);
                if (pEvent == nullptr)
                {
                    LOG_ERROR("Failed to create KeyEvent for menu item: " + m_Name);
                    return false;
                }

                m_KeyToEventMap[keyCode].push_back(pEvent);
            }
        }
    }

    ITEM_STEP("key events");
    if (m_Images.empty())
    {
        // nothing drawn for this item (no text in this language and no font):
        // its own pictures rather than no menu at all
        const char* names[] = { "InactiveImage", "ActiveImage", "DisabledImage" };
        const MenuItemState states[] = { MenuItemState_Inactive, MenuItemState_Active, MenuItemState_Disabled };
        for (int i = 0; i < 3; ++i)
            if (shared_ptr<Image> pImage = LoadImageFromXmlElement(pElem->FirstChildElement(names[i])))
                m_Images.insert(std::make_pair(states[i], pImage));
        if (!m_Images.empty()) LOG_WARNING("Menu item " + m_Name + ": no text for it, its pictures instead");
    }
    if (m_Images.empty())
    {
        LOG_ERROR("No images for menu item: " + m_Name);
        return false;
    }

    return true;
}

bool ScreenElementMenuItem::Press()
{
    if (CanBeFocused())
    {
        // the slider's text: only chosen (the slider is moved with left / right or a finger)
        if (IsTouchOpacity()) return Focus();
        if (m_GeneratedEventList.empty())
        {
            LOG_WARNING("No press events for item: " + m_Name);
        }

        Focus();

        STARTUP_TRACE(("menu: " + m_Name + " chosen").c_str());
        for (IEventDataPtr pEvent : m_GeneratedEventList)
        {
            IEventMgr::Get()->VQueueEvent(pEvent);
        }
        
        SoundInfo soundInfo(SOUND_MENU_SELECT_MENU_ITEM);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(soundInfo)));

        return true;
    }

    return false;
}

bool ScreenElementMenuItem::SetState(MenuItemState state)
{
    if (m_Images.find(state) != m_Images.end())
    {
        if (state != m_State)
        {
            OnStateChanged(state, m_State);
        }

        m_State = state;
        return true;
    }

    return false;
}

bool ScreenElementMenuItem::CanBeFocused()
{
    if (!m_bVisible)
    {
        return false;
    }

    // Only buttons at this time can be focued
    if (m_Type != MenuItemType_Button)
    {
        return false;
    }

    return (m_Images.find(MenuItemState_Active) != m_Images.end() &&
            m_State != MenuItemState_Disabled);
}

bool ScreenElementMenuItem::Focus()
{
    if (!CanBeFocused())
    {
        return false;
    }

    SetState(MenuItemState_Active);
    return true;
}

void ScreenElementMenuItem::OnStateChanged(MenuItemState newState, MenuItemState oldState)
{
    auto stateEnterFindIt = m_StateEnterEventMap.find(newState);
    if (stateEnterFindIt != m_StateEnterEventMap.end())
    {
        for (IEventDataPtr pEvent : stateEnterFindIt->second)
        {
            IEventMgr::Get()->VQueueEvent(pEvent);
        }
    }

    auto stateLeaveFindIt = m_StateLeaveEventMap.find(oldState);
    if (stateLeaveFindIt != m_StateLeaveEventMap.end())
    {
        for (IEventDataPtr pEvent : stateLeaveFindIt->second)
        {
            IEventMgr::Get()->VQueueEvent(pEvent);
        }
    }
}

void ScreenElementMenuItem::ReEvaluateStateCondition()
{
    if (m_StateCondition.conditionType.empty())
    {
        return;
    }

    bool conditionMet = false;
    if (m_StateCondition.conditionType == "CheckpointReached")
    {
        conditionMet = g_pApp->GetGameLogic()->GetGameSaveMgr()->HasCheckpointSave(
            m_StateCondition.level, m_StateCondition.checkpoint);
    }
    else if (m_StateCondition.conditionType == "MovieUnlocked")
    {
        const int level = m_StateCondition.level;
        conditionMet = MoviePlayer::IsAvailable() && level <= LEVELS_COUNT &&
            (level <= 0 || g_pApp->GetGameLogic()->GetGameSaveMgr()->HasCheckpointSave(level, 0));
    }
    else if (m_StateCondition.conditionType == "MoviesAvailable")
    {
        conditionMet = MoviePlayer::IsAvailable();
    }
    else if (m_StateCondition.conditionType == "SaveDataExists")
    {
        conditionMet = g_pApp->GetGameLogic()->GetGameSaveMgr()->HasProgress();
    }
    else if (m_StateCondition.conditionType == "Experimental")
    {
        conditionMet = PortSettings::GetBool("experimental", false);
    }

    m_State = StringToMenuItemStateEnum(conditionMet
        ? m_StateCondition.conditionForState
        : m_StateCondition.defaultState);
}

void ScreenElementMenuItem::ReEvaluateVisibilityCondition()
{
    if (m_VisibilityConditionType.empty())
        return;

    m_bVisible = false;

    if (m_VisibilityConditionType == "SoundOn")
        m_bVisible = g_pApp->GetAudio()->IsSoundActive();
    else if (m_VisibilityConditionType == "SoundOff")
        m_bVisible = !g_pApp->GetAudio()->IsSoundActive();
    else if (m_VisibilityConditionType == "MusicOn")
        m_bVisible = g_pApp->GetAudio()->IsMusicActive();
    else if (m_VisibilityConditionType == "MusicOff")
        m_bVisible = !g_pApp->GetAudio()->IsMusicActive();
    else if (m_VisibilityConditionType == "GraphicsOptions")
    {
#ifndef __EMSCRIPTEN__
        m_bVisible = true;
#endif
    }
    else if (m_VisibilityConditionType.size() == 11 && m_VisibilityConditionType.compare(0, 10, "Difficulty") == 0)
    {
        m_bVisible = Difficulty::Get() == m_VisibilityConditionType[10] - '0';
    }
    else if (m_VisibilityConditionType == "FontReclaw" || m_VisibilityConditionType == "FontClassic" ||
             m_VisibilityConditionType == "FontShaded")
    {
        // three: Classic (the game's letters), Shaded (with a shadow), ReClaw
        const char* now = MenuFont::IsReclaw() ? "FontReclaw" : MenuFont::IsShaded() ? "FontShaded" : "FontClassic";
        m_bVisible = m_VisibilityConditionType == now;
    }
    else if (m_VisibilityConditionType == "PcOnly")
    {
        // Main menu > Quit: PC only, as in CLAW.EXE (the browser tab is
        // just closed, consoles go back with the system's own button)
        // (Linux handhelds too: their launchers start the game as a program)
#if defined(RECLAW_DESKTOP_FULLSCREEN) || defined(RECLAW_LINUX_HANDHELD)
        m_bVisible = true;
#else
        m_bVisible = false;
#endif
    }
    else if (m_VisibilityConditionType.compare(0, 11, "Resolution:") == 0)
    {
        // Options > Graphics > Resolution (PC only): "Resolution:1280x720", "Resolution:" = default
        m_bVisible = BaseGameApp::ResolutionSupported() &&
                     m_VisibilityConditionType.substr(11) == BaseGameApp::ListedResolution();
    }
    else if (m_VisibilityConditionType == "VideoModes")
    {
        // Options > Graphics > TV picture: PS2 and Dreamcast only
        m_bVisible = VideoMode::Supported();
    }
    else if (m_VisibilityConditionType == "PcFullscreenOn" || m_VisibilityConditionType == "PcFullscreenOff")
    {
        // Options > Graphics > fullscreen: PC only (consoles are always
        // fullscreen, the browser has the Display page)
#if defined(RECLAW_DESKTOP_FULLSCREEN)
        m_bVisible = g_pApp->IsFullscreen() == (m_VisibilityConditionType == "PcFullscreenOn");
#else
        m_bVisible = false;
#endif
    }
    else if (m_VisibilityConditionType == "FrontOn" || m_VisibilityConditionType == "FrontOff")
    {
        m_bVisible = BaseGameApp::FrontPlane() == (m_VisibilityConditionType == "FrontOn");
    }
    else if (m_VisibilityConditionType == "FpsOn" || m_VisibilityConditionType == "FpsOff")
    {
        m_bVisible = CrtEffect::FpsCounterOn() == (m_VisibilityConditionType == "FpsOn");
    }
    else if (m_VisibilityConditionType == "Shaders")
    {
        // the list with the pixel filters, only while they are being tried out
#ifndef __EMSCRIPTEN__
        m_bVisible = PortSettings::GetInt("filters_test", 0) != 0;
#endif
    }
    else if (m_VisibilityConditionType == "CrtOn" || m_VisibilityConditionType == "CrtOff")
    {
#ifndef __EMSCRIPTEN__
        m_bVisible = PortSettings::GetInt("filters_test", 0) == 0 &&
                     CrtEffect::IsOn() == (m_VisibilityConditionType == "CrtOn");
#endif
    }
    else if (m_VisibilityConditionType.compare(0, 7, "Filter:") == 0)
    {
#ifndef __EMSCRIPTEN__
        m_bVisible = BaseGameApp::FilterSupported() && atoi(m_VisibilityConditionType.c_str() + 7) == BaseGameApp::Filter();
#endif
    }
    else if (m_VisibilityConditionType == "AspectWide" || m_VisibilityConditionType == "AspectClassic")
    {
#ifndef __EMSCRIPTEN__
        m_bVisible = BaseGameApp::AspectSupported() && BaseGameApp::AspectClassic() == (m_VisibilityConditionType == "AspectClassic");
#endif
    }
    else if (m_VisibilityConditionType == "SmoothOn")
        m_bVisible = BaseGameApp::SmoothSupported() && BaseGameApp::Smooth();
    else if (m_VisibilityConditionType == "SmoothOff")
        m_bVisible = BaseGameApp::SmoothSupported() && !BaseGameApp::Smooth();
    else if (m_VisibilityConditionType == "SubtitlesOn")
        m_bVisible = Subtitles::IsEnabled();
    else if (m_VisibilityConditionType == "SubtitlesOff")
        m_bVisible = !Subtitles::IsEnabled();
    else if (m_VisibilityConditionType == "CheatsUnlocked")
        m_bVisible = CheatCode::IsUnlocked();
    else if (m_VisibilityConditionType == "Experimental")
        m_bVisible = PortSettings::GetBool("experimental", false);
    else if (m_VisibilityConditionType == "NewModesAvailable")
        m_bVisible = ReclawFeatures::NewModes;
    else if (m_VisibilityConditionType == "SpecialModeUnlocked")
        m_bVisible = ReclawFeatures::NewModes && CheatCode::IsSpecialModeOn();
    else if (m_VisibilityConditionType.compare(0, 8, "CheatOn:") == 0)
        m_bVisible = CheatCode::IsOn(m_VisibilityConditionType.substr(8));
    else if (m_VisibilityConditionType.compare(0, 9, "CheatOff:") == 0)
        m_bVisible = !CheatCode::IsOn(m_VisibilityConditionType.substr(9));
    else if (m_VisibilityConditionType.compare(0, 15, "LanguageChoice:") == 0)
    {
        // LanguageChoice:<game|subtitles|movies>:<code>: the switch showing the current choice
        const std::string rest = m_VisibilityConditionType.substr(15);
        const size_t colon = rest.find(':');
        if (colon != std::string::npos)
            m_bVisible = GameLanguages::Choice(rest.substr(0, colon)) == rest.substr(colon + 1);
    }
    else if (m_VisibilityConditionType.compare(0, 18, "LanguageAvailable:") == 0)
    {
        // Options > Language: one item per data/<code>/ folder
        const std::string code = m_VisibilityConditionType.substr(18);
        for (const GameLanguages::Entry& e : GameLanguages::Available())
            if (e.code == code) m_bVisible = true;
    }
    else if (m_VisibilityConditionType == "RumbleOn" || m_VisibilityConditionType == "RumbleOff")
        m_bVisible = HapticFeedback::IsEnabled() == (m_VisibilityConditionType == "RumbleOn");
    else if (m_VisibilityConditionType.compare(0, 9, "ViewZoom:") == 0)
    {
        // 3DS, PS3 (GPU drawing), Switch, Vita, PC, Android: the item of the current zoom
        m_bVisible = BaseGameApp::ViewZoomSupported() && atoi(m_VisibilityConditionType.c_str() + 9) == BaseGameApp::ViewZoom();
    }
    else if (m_VisibilityConditionType == "WebOnly")
    {
#ifdef __EMSCRIPTEN__
        m_bVisible = true;
#endif
    }
    else if (m_VisibilityConditionType == "FullscreenOn")
    {
#ifdef __EMSCRIPTEN__
        // Hide fullscreen controls on iOS: the browser Fullscreen API is
        // unsupported there and toggling it crashes the game. Both the ON and
        // OFF variants stay hidden so no fullscreen button shows on iOS.
        m_bVisible = (bool)EM_ASM_INT({
            var iOS = /iPad|iPhone|iPod/.test(navigator.userAgent) ||
                (navigator.platform === "MacIntel" && navigator.maxTouchPoints > 1);
            if (iOS) return 0;
            return document.fullscreenElement ? 1 : 0;
        });
#elif defined(RECLAW_DESKTOP_FULLSCREEN)
        m_bVisible = g_pApp->IsFullscreen();
#endif
    }
    else if (m_VisibilityConditionType == "FullscreenOff")
    {
#ifdef __EMSCRIPTEN__
        m_bVisible = (bool)EM_ASM_INT({
            var iOS = /iPad|iPhone|iPod/.test(navigator.userAgent) ||
                (navigator.platform === "MacIntel" && navigator.maxTouchPoints > 1);
            if (iOS) return 0;
            return document.fullscreenElement ? 0 : 1;
        });
#elif defined(RECLAW_DESKTOP_FULLSCREEN)
        m_bVisible = !g_pApp->IsFullscreen();
#else
        m_bVisible = true;
#endif
    }
    else if (m_VisibilityConditionType == "WidescreenOn")
    {
#ifdef __EMSCRIPTEN__
        m_bVisible = (bool)EM_ASM_INT({ return window.forceOriginalAspect ? 0 : 1; });
#else
        m_bVisible = true;
#endif
    }
    else if (m_VisibilityConditionType == "WidescreenOff")
    {
#ifdef __EMSCRIPTEN__
        m_bVisible = (bool)EM_ASM_INT({ return window.forceOriginalAspect ? 1 : 0; });
#endif
    }
}

SDL_Rect ScreenElementMenuItem::GetMenuItemRect()
{
    if ((MenuFont::IsReclaw() || m_bTextFallback) && !m_ReclawText.empty())
    {
        shared_ptr<Image> pImage;
        SDL_Rect r;
        if (GetReclawRect(pImage, r)) return r;
    }
    int itemWidth = 0, itemHeight = 0;
    shared_ptr<Image> pImage = m_Images[m_State];
    if (!pImage) for (auto& kv : m_Images) if (kv.second) { pImage = kv.second; break; }
    if (pImage) SDL_QueryTexture(pImage->GetTexture(), NULL, NULL, &itemWidth, &itemHeight);

    SDL_Rect itemRect;
    itemRect.x = (int)m_Position.x;
    itemRect.y = (int)m_Position.y + m_DrawOffsetY;
    itemRect.w = itemWidth;
    itemRect.h = itemHeight;

    return itemRect;
}