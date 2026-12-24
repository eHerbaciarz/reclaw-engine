#ifndef __USERINTERFACE_H__
#define __USERINTERFACE_H__

#include "../Scene/Scene.h"
#include "../SharedDefines.h"
#include "../Events/Events.h"
#include "../Events/EventMgr.h"
#include <SDL2/SDL.h>

// Doesnt really do anything, just implementation of empty methods to conform to
// IScreenElement interface
class ScreenElementScene : public IScreenElement, public Scene
{
public:
    ScreenElementScene(SDL_Renderer* pRenderer) : Scene(pRenderer) { }
    virtual ~ScreenElementScene() { }

    // IScreenElement implementation
    virtual void VOnLostDevice() { }
    virtual void VOnUpdate(uint32 msDiff) { OnUpdate(msDiff); }
    virtual void VOnRender(uint32 msDiff) { OnRender(); }

    virtual int32 VGetZOrder() const { return 0; }
    virtual void VSetZOrder(int32 const zOrder) { }
    virtual bool VIsVisible() { return true; }
    virtual void VSetVisible(bool visible) { }

    virtual bool VOnEvent(SDL_Event& evt) { return false; }
};

// These are PAGES - they define what buttons are present in given page
enum MenuPage
{
    MenuPage_None,

    // First page you see when you launch the game
    MenuPage_Main,

    // Pages accessible from MenuPage_Main
    MenuPage_SinglePlayer,
    MenuPage_Multiplayer,                  // Unused
    MenuPage_ReplayMovies,                 // Unused
    MenuPage_Options, 
    MenuPage_Credits,                      
    MenuPage_Help,                         
    MenuPage_QuitGame,

    // Pages accessible from MenuPage_Help
    MenuPage_Help_TouchScreen,
    
    // Pages accessible from MenuPage_SinglePlayer
    MenuPage_SinglePlayer_NewGame,
    MenuPage_SinglePlayer_NewGame_ResetConfirm,
    MenuPage_SinglePlayer_LoadGame,
    MenuPage_SinglePlayer_LoadCustomLevel, // Unused
    MenuPage_SinglePlayer_SaveGame,        // Unused
    MenuPage_SinglePlayer_UploadScores,    // Unused
    MenuPage_SinglePlayer_SaveData,
    MenuPage_SinglePlayer_SaveData_ResetConfirm,

    MenuPage_SinglePlayer_LoadGame_Level1,
    MenuPage_SinglePlayer_LoadGame_Level2,
    MenuPage_SinglePlayer_LoadGame_Level3,
    MenuPage_SinglePlayer_LoadGame_Level4,
    MenuPage_SinglePlayer_LoadGame_Level5,
    MenuPage_SinglePlayer_LoadGame_Level6,
    MenuPage_SinglePlayer_LoadGame_Level7,
    MenuPage_SinglePlayer_LoadGame_Level8,
    MenuPage_SinglePlayer_LoadGame_Level9,
    MenuPage_SinglePlayer_LoadGame_Level10,
    MenuPage_SinglePlayer_LoadGame_Level11,
    MenuPage_SinglePlayer_LoadGame_Level12,
    MenuPage_SinglePlayer_LoadGame_Level13,
    MenuPage_SinglePlayer_LoadGame_Level14,

    MenuPage_Options_EditPlayers,
    MenuPage_Options_Difficulty,
    MenuPage_Options_Controls,
    MenuPage_Options_Display,
    MenuPage_Options_Language,
    MenuPage_Cheats,
    MenuPage_Options_Audio,
    MenuPage_Options_Graphics,   // ReClaw: Options > Graphics

    MenuPage_Multiplayer_LevelRacing,
    MenuPage_Multiplayer_EditMacros,

    // Ingame menu
    MenuPage_EndLife,
    MenuPage_EndGame
};

// These are MENU ITEMS - Buttons, sliders and such
enum MenuItem
{
    // Items in main menu (MenuPage_Main)
    MenuItem_MainMenu_Text,
    MenuItem_MainMenu_SinglePlayer_Button,
    MenuItem_MainMenu_Multiplayer_Button,
    MenuItem_MainMenu_ReplayMovies_Button,
    MenuItem_MainMenu_Options_Button,
    MenuItem_MainMenu_Credicts_Button,
    MenuItem_MainMenu_Help_Button,
    MenuItem_MainMenu_Quit_Button,

    // Items in single player menu (MenuPage_SinglePlayer)
    MenuItem_SinglePlayer_Text,
    MenuItem_SinglePlayer_NewGame_Button,
    MenuItem_SinglePlayer_LoadGame_Button,
    MenuItem_SinglePlayer_LoadCustomLevel_Button,
    MenuItem_SinglePlayer_SaveGame_Button,
    MenuItem_SinglePlayer_UploadScores_Button,
    MenuItem_SinglePlayer_Back_Button

    //....
};

enum MenuType
{
    MenuType_None,
    MenuType_MainMenu,
    MenuType_IngameMenu
};

class Image;
class ScreenElementMenuPage;

typedef std::map<MenuPage, shared_ptr<ScreenElementMenuPage>> MenuPageMap;

// This encapsulates menu background and its children (buttons)
class ScreenElementMenu : public IScreenElement
{
public:
    ScreenElementMenu(SDL_Renderer* pRenderer);
    virtual ~ScreenElementMenu();

    // IScreenElement implementation
    virtual void VOnLostDevice() { }
    virtual void VOnUpdate(uint32 msDiff);
    virtual void VOnRender(uint32 msDiff);

    virtual int32 VGetZOrder() const { return 20000; }
    virtual void VSetZOrder(int32 const zOrder) { }
    virtual bool VIsVisible() override { return m_bIsVisible; }
    virtual void VSetVisible(bool visible) override;

    virtual bool VOnEvent(SDL_Event& evt);

    bool Initialize(TiXmlElement* pElem);

    // (Re)starts the menu background music. Called on first init and whenever we
    // re-enter the menu (the menu object is created once and reused, so the music
    // must be restarted explicitly rather than relying on Initialize re-running).
    void PlayBackgroundMusic();

private:
    void SwitchPageDelegate(IEventDataPtr pEventData);

public:
    void RefreshActivePageVisibility();
    // Focus the shown item whose name starts with namePrefix (a switch of
    // several items, one per value, after its value changed).
    void FocusVisibleItem(const std::string& namePrefix);
    // The window has another size now (Resolution): the focused item stays focused.
    void HoldFocusAfterResize();
    void SetMenuItemVisibleOnAllPages(const std::string& menuItemName, bool visible);
private:
    void ModifyMenuItemVisibilityDelegate(IEventDataPtr pEventData);
    void ModifyMenuItemStateDelegate(IEventDataPtr pEventData);
    void IngameMenuResumeGameDelegate(IEventDataPtr pEventData);
    void IngameMenuEndLifeDelegate(IEventDataPtr pEventData);
    void IngameMenuEndGameDelegate(IEventDataPtr pEventData);

    bool m_bIsVisible;

    MenuType m_MenuType;
    MenuPage m_DefaultMenuPage;

    std::string m_MenuEnterSound;
    std::string m_BackgroundMusicPath;

    shared_ptr<Image> m_pBackground;
    SDL_Renderer* m_pRenderer;

    MenuPageMap m_MenuPageMap;
    shared_ptr<ScreenElementMenuPage> m_pActiveMenuPage;

    // Small consoles (PS2, Dreamcast): only the first page is built with the
    // menu; the others are built when entered and dropped when left (all of
    // them did not fit in the PS2's memory). Their XML is kept here.
    std::map<MenuPage, shared_ptr<TiXmlNode>> m_LazyPages;
    std::vector<shared_ptr<ScreenElementMenuPage>> m_RetiredPages;   // (freed on the next update)
    bool ActivatePage(MenuPage pageType);

    // Claw character animation (main menu only, persists across page switches)
    // Phases: walk in from left → idle → walk out to right after ~10s
    enum ClawPhase { ClawPhase_WalkIn, ClawPhase_Idle, ClawPhase_WalkOut, ClawPhase_Done };
    std::vector<shared_ptr<Image>> m_ClawFrames;  // frames 0-9 walk, 10-17 idle
    int m_ClawFrameIdx;
    uint32 m_ClawAccumMs;
    uint32 m_ClawIdleMs;   // time spent in idle phase
    float m_ClawX;
    ClawPhase m_ClawPhase;
};

class ScreenElementMenuItem;

typedef std::vector<shared_ptr<ScreenElementMenuItem>> MenuItemList;
typedef std::map<SDL_Keycode, IEventDataPtr> KeyToEventMap;

// This is menupage like MenuPage_Main, MenuPage_SinglePlayer, etc.
class ScreenElementMenuPage : public IScreenElement
{
public:
    ScreenElementMenuPage(SDL_Renderer* pRenderer);
    virtual ~ScreenElementMenuPage();

    // IScreenElement implementation
    virtual void VOnLostDevice() { }
    virtual void VOnUpdate(uint32 msDiff);
    virtual void VOnRender(uint32 msDiff);

    virtual int32 VGetZOrder() const { return 0; }
    virtual void VSetZOrder(int32 const zOrder) { }
    virtual bool VIsVisible() { return true; }
    virtual void VSetVisible(bool visible) { }

    virtual bool VOnEvent(SDL_Event& evt);

    bool Initialize(TiXmlElement* pElem);

    void OnPageLoaded();
    // <AutoLayout>: rows for the items shown now
    void ApplyAutoLayout();

    shared_ptr<ScreenElementMenuItem> FindMenuItemByName(std::string name);
    const MenuItemList& GetMenuItems() const { return m_MenuItems; }
    // Focus one item (by its index in GetMenuItems()).
    bool FocusItem(int idx) { return FocusMenuItemAtIdx(idx, false); }
    // For a moment the pointer does not choose items (the window moved under it);
    // used with the mouse it is put back on the focused item.
    void HoldFocus();

private:
    void DeactivateAllMenuItems();
    int GetActiveMenuItemIdx();
    bool MoveToMenuItemIdx(int oldIdx, int idxIncrement, bool playSound = true);
    bool MoveToMenuItemInColumn(int oldIdx, int columnOffset, bool playSound = true);
    bool FocusMenuItemAtIdx(int idx, bool playSound = true);
    shared_ptr<ScreenElementMenuItem> GetActiveMenuItem();

    KeyToEventMap m_KeyToEventMap;

    MenuPage m_PageType;
    MenuItemList m_MenuItems;
    bool m_bHasAutoLayout = false;
    int m_LayoutTop = 210, m_LayoutStep = 35, m_LayoutBottom = 400;

    shared_ptr<Image> m_pBackground;
    SDL_Renderer* m_pRenderer;

    // Column navigation support
    int m_NumColumns;
    int m_ItemsInColumn;

    // Coin animation
    std::vector<shared_ptr<Image>> m_CoinFrames;   // 9 frames
    int m_CoinFrameIdx;
    uint32 m_AnimAccumMs;

    // Input-mode tracking: true = mouse is driving the highlight, false = keyboard/gamepad
    bool m_bMouseMode;
    // Last mouse position used to detect real movement vs SDL noise
    int m_LastMouseX;
    int m_LastMouseY;
    uint32 m_HoldFocusUntil = 0;   // SDL_GetTicks(), see HoldFocus()

    // Volume-slider mouse/pen dragging. When a slider is grabbed, the pointer's X
    // sets the volume directly (and keeps updating while dragged), instead of the
    // click falling through to the on/off button underneath.
    weak_ptr<ScreenElementMenuItem> m_pDraggedSlider;
};

enum MenuItemType
{
    MenuItemType_None,
    MenuItemType_Text,
    MenuItemType_Button,
    MenuItemType_Slider,
    MenuItemType_Image
};

enum MenuItemState
{
    MenuItemState_None,
    MenuItemState_Disabled,
    MenuItemState_Inactive,
    MenuItemState_Active
};

/*
// This is a single image with given state
struct MenuItemImage
{
    MenuItemImage()
    {
        pImage = nullptr;
        imageState = MenuItemState_None;
    }

    shared_ptr<Image> pImage;
    MenuItemState imageState;
};

// This is a defined menu item with its images, e.g. menu item with active image and inactive image
struct MenuItemImageContainer
{
    std::string name;
    std::vector<shared_ptr<MenuItemImage>> imageList;
};
*/

struct MenuItemStateCondition
{
    std::string conditionType;
    std::string conditionForState;
    std::string defaultState;
    int level = -1;
    int checkpoint = -1;
};

// This is menu item like button, slider, text, etc.
class ScreenElementMenuItem : public IScreenElement
{
    typedef std::map<MenuItemState, shared_ptr<Image>> MenuItemImageMap;
    typedef std::vector<IEventDataPtr> EventList;
    typedef std::map<MenuItemState, EventList> StateChangeEventMap;
    typedef std::map<SDL_Keycode, EventList> KeyToEventMap;
    //typedef std::vector<shared_ptr<MenuItemImageContainer>> MenuItemImageContainerList;

public:
    ScreenElementMenuItem(SDL_Renderer* pRenderer);
    virtual ~ScreenElementMenuItem();

    // IScreenElement implementation
    virtual void VOnLostDevice() { }
    virtual void VOnUpdate(uint32 msDiff);
    virtual void VOnRender(uint32 msDiff);

    virtual int32 VGetZOrder() const { return 0; }
    virtual void VSetZOrder(int32 const zOrder) { }
    virtual bool VIsVisible() { return m_bVisible; }
    virtual void VSetVisible(bool visible) { m_bVisible = visible; }

    virtual bool VOnEvent(SDL_Event& evt);

    bool Initialize(TiXmlElement* pElem);

    std::string GetName() const { return m_Name; }

    MenuItemState GetState() { return m_State; }
    bool SetState(MenuItemState state);
    bool Focus();
    bool CanBeFocused();
    bool Press();
    bool TryHandleKey(SDL_Keycode key);
    SDL_Rect GetMenuItemRect();

    // Volume-slider support (SOUND_KNOB / MUSIC_KNOB).
    bool IsSlider() const { return m_Type == MenuItemType_Slider || IsTouchOpacity(); }
    // Options > Graphics: visibility of the on-screen controls (Android) - a
    // button like the others (a row of the page) with a slider beside its text.
    bool IsTouchOpacity() const { return m_Name == "TOUCH_OPACITY_BUTTON"; }
    // Clickable/draggable track area (wider than the knob sprite itself).
    SDL_Rect GetSliderTrackRect();
    // Map a pointer X (in menu-space) to a 0-100 volume and fire an absolute
    // Set_Volume event for this slider. No-op if the item isn't a volume slider.
    void SetVolumeFromPointerX(int menuX);

    void OnStateChanged(MenuItemState newState, MenuItemState oldState);
    void ReEvaluateStateCondition();
    void ReEvaluateVisibilityCondition();

    // <AutoLayout> of the page: buttons are put in rows one under another.
    bool IsButton() const { return m_Type == MenuItemType_Button; }
    bool TakesPartInLayout() const { return m_bAutoLayout; }
    // (the row given in the XML: the layout is worked out again from it when
    // items appear or disappear)
    double GetLayoutY() { if (!m_bXmlYKept) { m_XmlLayoutY = m_DefaultPosition.y; m_bXmlYKept = true; } return m_XmlLayoutY; }
    void SetLayoutY(double y) { GetLayoutY(); m_DefaultPosition.y = y; m_Position.y = y; }

private:
    void RenderItem(uint32 msDiff);
    void RenderTouchOpacity();
    bool m_bAutoLayout = true;
    bool m_bXmlYKept = false;
    double m_XmlLayoutY = 0;
    int m_DrawOffsetY = 0;          // GameFont pictures reach higher than the originals
    std::string m_Name;
    MenuItemState m_State;
    Point m_DefaultPosition;
    Point m_Position;
    bool m_bVisible;
    MenuItemType m_Type;

    EventList m_GeneratedEventList;
    StateChangeEventMap m_StateEnterEventMap;
    StateChangeEventMap m_StateLeaveEventMap;
    KeyToEventMap m_KeyToEventMap;
    SDL_Scancode m_Hotkey;

    MenuItemImageMap m_Images;
    MenuItemImageMap m_ShadedImages;   // Options > Graphics > Font: Shaded

    // Options > Graphics > Font: ReClaw - the item's text in the port's font
    // (pictures made when the item is first drawn, dropped on a page change)
    std::string m_ReclawText;
    // the game's letters could not be made: drawn in the ReClaw font in both modes
    bool m_bTextFallback = false;
    int m_ReclawSize = 30;
    int m_ReclawFitSize = 0;   // (0: not worked out yet)
    bool m_bCentered = false;
    MenuItemImageMap m_ReclawImages;
    shared_ptr<Image> GetReclawImage(MenuItemState state);
    bool GetReclawRect(shared_ptr<Image>& pImage, SDL_Rect& rect);
    int ReclawTrackX();
    // Credits (1) and controls (2): the whole screen in the chosen font
    int m_FontScreen = 0, m_FontScreenMade = -1;   // (made: MenuFont::Current())
    shared_ptr<Image> m_FontScreenImage;
public:
    void DropReclawImages() { m_ReclawImages.clear(); m_FontScreenImage.reset(); m_FontScreenMade = -1; }
private:
    //MenuItemImageContainerList m_MenuItemImageContainerList;
    SDL_Renderer* m_pRenderer;

    MenuItemStateCondition m_StateCondition;
    std::string m_VisibilityConditionType;
};

#endif
