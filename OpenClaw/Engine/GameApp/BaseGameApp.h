#ifndef __BASEGAMEAPP_H__
#define __BASEGAMEAPP_H__

#include "../SharedDefines.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <tinyxml.h>


#include "../Graphics/GraphicsAdapter.h"
#include "../UserInterface/Console.h"
#include "../UserInterface/Touch/TouchManager.h"
#include "../Video/Generic/GenericVideoModule.h"
#include "CommandHandler.h"


#include "../Platform/Events/AppEventQueue.h"
#include "../Platform/Video/VideoPlatform.h"

const int DEFAULT_SCREEN_WIDTH = 1280;
const int DEFAULT_SCREEN_HEIGHT = 768;

#ifndef FAIL
#define FAIL(reason)                                                           \
  do {                                                                         \
    LOG_ERROR(reason);                                                         \
    IEventDataPtr pQuitEvent(new EventData_Quit_Game());                       \
    IEventMgr::Get()->VTriggerEvent(pQuitEvent);                               \
  } while (0);
#endif

struct GameOptions {
  void SetDefaults() {
    windowWidth = 1280;
    windowHeight = 780;
#if defined(__vita__)
    // The game's own picture; at the normal view it shows 480 rows of the
    // level (InitializeDisplay). More rows than those 480 so that the zoomed
    // out view (70 %: 686 rows of the level) keeps its details.
    renderWidth = 960;
    renderHeight = 544;
#elif defined(__SWITCH__) || defined(__WIIU__) || defined(__PS4__)
    renderWidth = 1280;
    renderHeight = 720;
#else
    renderWidth = 0;
    renderHeight = 0;
#endif
    scale = 1.0f;
    useVerticalSync = true;
    isFullscreen = false;
    isFullscreenDesktop = false;

    frequency = 44100;
    soundChannels = 2;
    mixingChannels = 24;
    chunkSize = 2048;
    soundVolume = 50; // In percents
    musicVolume = 50; // In percents
    soundOn = true;
    musicOn = true;
    midiRpcServerPath = "MidiProc.exe";

    fontNames.push_back("clacon.ttf");
    consoleFontName = "clacon.ttf";
    consoleFontSize = 20;

    rezArchive = "CLAW.REZ";
    customArchive = "ASSETS.ZIP";
    resourceCacheSize = 50;
    palettedTextures = true;
    tempDir = ".";
    savesFile = "SAVES.XML";
    userDirectory = "";

    startupCommandsFile = "startup_commands.txt";
  }

  GameOptions() { SetDefaults(); }

  void SetSavesFilePath(std::string savesPath) { savesFile = savesPath; }

  // Display options
  int windowWidth;
  int windowHeight;
  // Optional fixed internal resolution (Display/RenderSize). When set, the
  // game is drawn at scale 1 into a texture of this size - like the browser
  // build's canvas - and the finished frame is scaled to the window once.
  // Avoids seams between tiles at fractional render scales (e.g. 1.5x).
  int renderWidth;
  int renderHeight;
  double scale;
  bool useVerticalSync;
  // frames per second cap when vsync is off (0 = no cap)
  int maxFps = 60;
  bool isFullscreen;
  bool isFullscreenDesktop;

  // Audio
  unsigned frequency;
  unsigned soundChannels;
  unsigned mixingChannels;
  unsigned chunkSize;
  int soundVolume;
  int musicVolume;
  bool soundOn;
  bool musicOn;
  std::string midiRpcServerPath;

  // Font
  std::vector<const char *> fontNames;
  std::string consoleFontName;
  unsigned consoleFontSize;

  // Assets
  std::string assetsFolder;
  std::string rezArchive;
  std::string customArchive;
  unsigned resourceCacheSize;
  bool palettedTextures;   // <PalettedTextures>: 8-bit pictures with palettes (PS2)
  std::string audioDriver;  // <Audio><AudioDriver>: SDL audio driver (e.g. "dummy" = silent, no sound hardware)
  std::string tempDir;
  std::string savesFile;
  std::string language;   // <Language>: auto / pl / en (port texts)
  // For LINUX ONLY - this is generally ~/.config/openclaw/
  std::string userDirectory;

  // Console config
  ConsoleConfig consoleConfig;

  // File with prewritten commands which are executed upon startup of the game
  std::string startupCommandsFile;
};

// Cheats and stuff
struct GameCheats {
  GameCheats() {
    showPhysicsDebug = false;

    clawInfiniteAmmo = false;
    clawInvincible = false;
    clawInfiniteJump = false;
    clawGodHits = false;
  }

  // CrazyHook's -GOD for comparisons: Claw takes hits as usual, his health comes back
  // a moment later (console "godhits")
  bool clawGodHits;

  // Environment
  bool showPhysicsDebug;

  // Claw
  bool clawInfiniteAmmo;
  bool clawInvincible;
  bool clawInfiniteJump;
};

// Put everything you want to be configurable here without
// worrying about parsing from XML first. Used mainly by console for fast
// iteration
struct GlobalOptions {
  GlobalOptions() {
    maxJumpSpeed = 8.8;
    maxFallSpeed = 14.0;
    idleSoundQuoteIntervalMs = 15000;
    platformSpeedModifier = 0.015;
    runSpeed = 4.5f;
    powerupRunSpeed = 5.5f;
    maxJumpHeight = 150;
    powerupMaxJumpHeight = 200;
    startLookUpOrDownTime = 1000;   // CLAW.EXE (recording 07.12)
    freezeTime = 2000;
    maxLookUpOrDownDistance = 200;
    lookUpOrDownSpeed = 250;
    clawRunningSpeed = 5.0;
    // springBoardSpringHeight = 450;
    springBoardSpringSpeed = 11;
    clawMinFallHeight = 500.0f;
    loadAllLevelSaves = false;
    showPosition = true;
    gameLogicFps = 60;  // Game logic update rate (independent of display FPS)
    originalMovement = true;
    physicsEngine = "tiles5";
    recordInput = false;
  }

  double maxJumpSpeed;
  double maxFallSpeed;
  // Claw moves like in CLAW.EXE: walk 225 px/s, 285 after 1.5 s of running,
  // a jump that rises on a curve and grows while the button is held
  // (PhysicsComponent). false = the old OpenClaw movement.
  bool originalMovement;
  // <PhysicsEngine>: "tiles5" (default) - the tile physics, no Box2D solver:
  // bodies moved against the level's tiles by ClawPhysics (TileWorld.h);
  // "box2d-old" - the physics before it, for comparing
  std::string physicsEngine;
  // <RecordInput>: write the keys / pad buttons pressed in levels to
  // save/rec_*.txt (and "[rec]" lines in the log) - a replay for the tester
  bool recordInput;
  int idleSoundQuoteIntervalMs;
  double platformSpeedModifier;
  float runSpeed;
  float powerupRunSpeed;
  float maxJumpHeight;
  float powerupMaxJumpHeight;
  int startLookUpOrDownTime;
  int freezeTime;
  int maxLookUpOrDownDistance;
  int lookUpOrDownSpeed;
  std::string scoreScreenPalPath;
  double clawRunningSpeed;
  // int springBoardSpringHeight;
  double springBoardSpringSpeed;
  float clawMinFallHeight;
  bool loadAllLevelSaves;
  bool showPosition;
  int gameLogicFps;  // Target game logic update rate (default: 60)
};

struct ControlOptions {
  ControlOptions() {
    useAlternateControls = false;
    touchScreen.enable = false;
    touchScreen.distanceThreshold = 0.1;
    touchScreen.timeThreshold = 100;
  }
  bool useAlternateControls;
  struct {
    bool enable;
    float distanceThreshold;
    unsigned int timeThreshold;
  } touchScreen;
};

struct DebugOptions {
  DebugOptions() {
    cpuDelayMs = 0;
    bSkipBossFightIntro = false;
    bSkipMenu = false;
    lastImplementedLevel = 7;
    skipMenuToLevel = 9;
  }

  int cpuDelayMs;
  bool bSkipMenu;
  int lastImplementedLevel;
  int skipMenuToLevel;
  bool bSkipBossFightIntro;
};

struct LevelMetadata {
  int levelNumber;
  std::string levelName;
  std::map<std::string, ActorPrototype> logicToActorPrototypeMap;
  std::map<int, Point> checkpointNumberToSpawnPositionMap;
  std::map<int, Point> tileIdToTopLadderEndMap;
  std::string tileDeathEffectType;
  Point tileDeathEffectOffset;
};

class EventMgr;
class BaseGameLogic;
class HumanView;
class ResourceCache;
class IResourceMgr;
class Audio;

typedef std::map<std::string, std::string> LocalizedStringsMap;
typedef std::map<std::string, TTF_Font *> FontMap;
typedef std::map<ActorPrototype, const TiXmlElement *> ActorXmlPrototypeMap;
typedef std::map<int, shared_ptr<LevelMetadata>> LevelMetadataMap;

class BaseGameApp {
  // Command handler should have unlimited access
  friend class CommandHandler;
  friend void Loop(void *instance);

public:
  BaseGameApp();

  // Must be defined in inherited class
  virtual const char *VGetGameTitle() = 0;
  virtual const char *VGetGameAppDirectory() = 0;
  virtual BaseGameLogic *VCreateGameAndView() = 0;

  // Icon ?

  virtual bool Initialize(int argc, char **argv);
  virtual void VPostInitialize() {}
  virtual void Terminate();

  // HW Events
  void OnEvent(SDL_Event &event);
  void OnAppEvent(const AppEvent &event);
  void OnDisplayChange(int newWidth, int newHeight);
  void VOnRestore();
  void VOnMinimized();

  // Main loop
  int32 Run();
  void StepLoop();

  // This is provided to be used the engine
  bool LoadStrings(std::string language);
  std::string GetString(std::string stringId);
  Point GetScale();
  void SetScale(Point scale);
  uint32 GetWindowFlags();

  // Interpolation factor (0..1) for how far the current render frame is between
  // the previous and next fixed logic tick. Used to smoothly render motion at
  // refresh rates higher than the fixed logic rate.
  double GetInterpolationAlpha() const { return m_alpha; }

  // Monotonic logic-tick counter. Scene nodes stamp this when their position
  // changes so rendering can tell whether an actor moved on the current tick
  // (and should interpolate) or is stationary (and should render flat).
  uint32 GetLogicTick() const { return m_logicTick; }

  inline SDL_Renderer *GetRenderer() const { return m_pRenderer; }
  // TODO: Memory leak most likely
  inline WapPal *GetCurrentPalette() const { return m_pPalette; }
  // A copy is kept: the palette given lives in the resource cache and goes
  // when the cache drops it (PS2: 2 MB cache, flushed before menus) - the
  // pointer then read freed memory, and pictures loaded later were decoded
  // with garbage colours (green boxes around sprites, broken HUD digits).
  // (PS2/Dreamcast only: elsewhere the cache is big enough, and the pixel
  // filter's Refilter tells levels apart by this pointer)
  void SetCurrentPalette(WapPal *palette)
  {
#if !defined(RECLAW_LOWMEM)
    m_pPalette = palette;
    return;
#endif
    if (palette) {
      memmove(&m_PaletteCopy, palette, sizeof(m_PaletteCopy));
      m_pPalette = &m_PaletteCopy;
    } else {
      m_pPalette = NULL;
    }
  }
  // Deprecated. Use GetResourceMgr()
  std::shared_ptr<ResourceCache> GetResourceCache() const;
  inline IResourceMgr *GetResourceMgr() const { return m_pResourceMgr; }

  BaseGameLogic *GetGameLogic() const { return m_pGame; }

  // Options > Language: the game data of another language at once (from the
  // main menu only): the resources of rezPath (CLAW.REZ or an Assets folder)
  // replace the current ones, the port's texts and the menu letters follow.
  // The caller rebuilds the menu. False (and nothing changed) when the new
  // data cannot be opened.
  bool SwitchGameData(const std::string& rezPath);
  HumanView *GetHumanView() const;

  // Single source of truth for "is a menu currently active" — the main menu,
  // the loading menu, or the in-game quick menu (which keeps the game state at
  // IngameRunning while showing m_pIngameMenu). Used by the cursor gate, the
  // JS overlay (via IsMenuVisibleJS), and anywhere else that must agree.
  bool IsMenuActive() const;

  SDL_Window *GetWindow() const { return m_pWindow; }
  Point GetWindowSize() { return m_WindowSize; }
  // Presents the frame; with a RenderSize target it is first scaled to the window.
  // The pointer in the game's coordinates (the render target's when the game
  // renders at its own size, e.g. 3DS 480x288 shown on 400x240).
  void GetMouseState(int *x, int *y);
  void WarpMouse(int x, int y);   // PC, in the window (not fullscreen): the pointer to a point of the picture
  void PresentFrame(bool present = true);  // false: only puts the frame on the window (3DS right eye)
  void SetWindowSize(int width, int height, double scale);

  // Engine-owned cursor position, in window (device-pixel canvas) space.
  // Fed by the Pointer Events bridge so mouse/touch/pen share one source,
  // replacing SDL_GetMouseState which only tracks real DOM mouse events.
  void SetPointerPosition(int x, int y) { m_PointerX = x; m_PointerY = y; }
  int GetPointerX() const { return m_PointerX; }
  int GetPointerY() const { return m_PointerY; }

  // True when the device is touch-capable (navigator.maxTouchPoints > 0),
  // detected once at startup by the platform layer. Use for "does this device
  // get touch UI at all" decisions (e.g. rendering a touch-only pause button).
  void SetTouchDevice(bool isTouch) { m_IsTouchDevice = isTouch; }
  bool IsTouchDevice() const { return m_IsTouchDevice; }

  // Tracks the most recent input source, so "what is the user doing right now"
  // decisions (e.g. the sword cursor) self-correct as input switches. The mouse
  // cursor is shown only when the last input was the mouse; touch and gamepad
  // hide it. 0=mouse, 1=touch/pen, 2=gamepad.
  enum LastInputSource { LastInput_Mouse = 0, LastInput_Touch = 1, LastInput_Gamepad = 2 };
  void SetLastInputSource(int src) { m_LastInputSource = src; }
  void SetLastInputWasTouch(bool wasTouch) {
    m_LastInputSource = wasTouch ? LastInput_Touch : LastInput_Mouse;
  }
  bool WasLastInputTouch() const { return m_LastInputSource == LastInput_Touch; }
  bool WasLastInputMouse() const { return m_LastInputSource == LastInput_Mouse; }
  Point GetWindowSizeScaled() {
    return Point(m_WindowSize.x / GetScale().x, m_WindowSize.y / GetScale().y);
  }
  void RequestWindowSizeChange(Point newSize, bool fullscreen);

  inline EventMgr *GetEventMgr() const { return m_pEventMgr; }

  TTF_Font *GetConsoleFont() const { return m_pConsoleFont; }

  Audio *GetAudio() const { return m_pAudio; }

  // Graphics system access
  GraphicsAdapter *GetGraphicsAdapter() { return m_graphicsAdapter.get(); }
  GenericVideoModule *GetVideoModule() { return m_videoModule.get(); }
  bool InitializeGraphicsSystem();
  void ShutdownGraphicsSystem();

  bool LoadGameOptions(const char *inConfigFile = "config.xml");
  void SaveGameOptions(const char *outConfigFile = "config.xml");

  bool LoadLevel(const char *levelResource);

  const GameCheats *GetGameCheats() const { return &m_GameCheats; }
  GameCheats *GetGameCheatsMutable() { return &m_GameCheats; }
  const ConsoleConfig *GetConsoleConfig() const {
    return &m_GameOptions.consoleConfig;
  }
  GameOptions *GetGameConfig() { return &m_GameOptions; }
  // 3DS (GPU drawing): how much of the level is seen, in percent of the
  // normal zoom (100, 90, 80, 70; port_settings.txt view_zoom=). Saved.
  static int ViewZoom();
  static std::vector<int> ViewZooms();   // the steps, from the closest view
  // The zoom one step closer / farther (the same one at the end of the range).
  // Android: also 120 and 140 %, closer than the original's view.
  static int NextViewZoom(bool closer);
  void SetViewZoom(int percent);
  // Options: how much of the level is seen (3DS / PS3 GPU drawing, Switch, Vita)
  static bool ViewZoomSupported();
  // Options: pictures smoothed or sharp pixels (same platforms)
  static bool SmoothSupported();
  static bool Smooth();
  // Options > Graphics: the level in classic 4:3 (false: widescreen)
  // Options > Graphics: the front plane drawn (CLAW.EXE "No front plane")
  static bool FrontPlane();
  // Options > Graphics > Resolution (PC): the size the game draws at (the window;
  // fullscreen fits it into the screen). port_settings.txt resolution=WxH, empty =
  // the size from config.xml. NextResolution: the next one - applied at once (the view
  // of the level stays: the scale grows with the height) and saved for the next start.
  static std::string Resolution();
  void RunShaderMenu();
  static bool ResolutionSupported();       // PC only
  static std::string ListedResolution();   // the saved one if the aspect's list has it, else ""
  void NextResolution();
  // The game draws at w x h from now on (window or fullscreen picture), the view of the
  // level kept; false when it could not (e.g. no render target). Console: resolution WxH
  bool ApplyResolutionNow(int w, int h);
  static void SetFrontPlane(bool on);
  static bool AspectSupported();   // (not on the 4:3 consoles)
  static bool AspectClassic();
  static void SetAspectClassic(bool classic);
  // Options > Graphics: pixel filter of the level's pictures (experimental;
  // from the next level loaded)
  static bool FilterSupported();
  static int Filter();
  static void SetFilter(int kind);
  void SetSmooth(bool on);
  // PC: Options > Graphics > fullscreen (the desktop's size, the game's
  // picture fitted into it); remembered in port_settings.txt
  bool IsFullscreen();
  void SetFullscreen(bool on);
  const GlobalOptions *GetGlobalOptions() const { return &m_GlobalOptions; }
  const ControlOptions *GetControlOptions() const { return &m_ControlOptions; }
  const DebugOptions *GetDebugOptions() const { return &m_DebugOptions; }


  TiXmlElement *GetActorPrototypeElem(ActorPrototype proto);

  const shared_ptr<LevelMetadata> GetLevelMetadata(int levelNumber) const;

  void RegisterTouchRecognizers(ITouchHandler &touchHandler);

protected:
  virtual void VRegisterGameEvents() {}
  virtual bool VPerformStartupTests();

  BaseGameLogic *m_pGame;
  IResourceMgr *m_pResourceMgr = nullptr;
  // Resource managers of game data switched away from (SwitchGameData):
  // emptied, but kept, as resources still held somewhere point into them.
  std::vector<IResourceMgr *> m_RetiredResourceMgrs;
  EventMgr *m_pEventMgr;
  TTF_Font *m_pConsoleFont;
  Audio *m_pAudio;
  TouchManager *m_pTouchManager;

  // Graphics system
  std::unique_ptr<GraphicsAdapter> m_graphicsAdapter;
  std::unique_ptr<GenericVideoModule> m_videoModule;

  // Stage 2a: platform event pipeline (WASM first).
  AppEventQueue m_appEventQueue;
  std::unique_ptr<VideoPlatform> m_videoPlatform;

  LocalizedStringsMap m_LocalizedStringsMap;
  FontMap m_FontMap;

  GameOptions m_GameOptions;

private:
  bool InitializeDisplay(GameOptions &gameOptions);
  bool InitializeAudio(GameOptions &gameOptions);
  bool InitializeResources(GameOptions &gameOptions);
  bool InitializeFont(GameOptions &gameOptions);
  bool InitializeLocalization(GameOptions &gameOptions);
  bool InitializeTouchManager(GameOptions &gameOptions);
  bool InitializeEventMgr();
  bool ReadConsoleConfig();
  bool ReadActorXmlPrototypes(GameOptions &gameOptions);
  bool ReadLevelMetadata(GameOptions &gameOptions);
  bool LoadSingleLevelMetadata(int levelNumber);

  void RegisterEngineEvents();

  // Event delegates
  void RegisterAllDelegates();
  void RemoveAllDelegates();

  void QuitGameDelegate(IEventDataPtr pEventData);

  TiXmlDocument CreateAndReturnDefaultConfig(const char *inConfigFile);

  SDL_Window *m_pWindow;
  SDL_Renderer *m_pRenderer;
  SDL_Texture *m_pRenderTarget = nullptr;
  WapPal *m_pPalette;
  WapPal m_PaletteCopy;

  bool m_IsRunning;
  bool m_QuitRequested;
  bool m_IsQuitting;

  Point m_WindowSize;
  int m_ConfigWindowWidth = 0, m_ConfigWindowHeight = 0;   // config.xml's size (Resolution: Default)

  int m_PointerX = 0;
  int m_PointerY = 0;
  bool m_IsTouchDevice = false;
  int m_LastInputSource = LastInput_Mouse;

  GameCheats m_GameCheats;
  GlobalOptions m_GlobalOptions;
  ControlOptions m_ControlOptions;
  DebugOptions m_DebugOptions;

  ActorXmlPrototypeMap m_ActorXmlPrototypeMap;
  // Low-memory consoles (PS2, Dreamcast): only where each prototype is; its
  // XML is read the first time an actor of that kind is made.
  std::map<ActorPrototype, std::string> m_ActorXmlPrototypeFiles;
  LevelMetadataMap m_LevelMetadataMap;

  // Fixed timestep variables for frame-rate independent game logic
  double m_accumulator;         // Accumulated time for fixed updates
  double m_fixedTimestep;       // Target physics/logic timestep in seconds (e.g., 1/60 for 60Hz)
  double m_alpha;               // Interpolation factor (0..1) for rendering between logic ticks
  uint32 m_logicTick;           // Monotonic count of fixed logic ticks executed
};

extern BaseGameApp *g_pApp;

#endif
