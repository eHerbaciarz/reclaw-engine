#pragma once

// What differs between the platforms the port runs on: where the player's
// files live, where the files bundled with the port are, how the controller
// buttons are labelled and whether there is a second screen.
//
//   Platform     ReClaw folder                         Bundled files
//   Switch       sdmc:/switch/reclaw/                  romfs:/  (in the .nro)
//   PS Vita      ux0:data/reclaw/                      app0:/   (in the .vpk)
//   3DS          sdmc:/3ds/reclaw/                     romfs:/  (in the .3dsx)
//   Wii U        sd:/wiiu/apps/reclaw/                 romfs:/  (in the .wuhb)
//   PS3          /dev_hdd0/game/RCLW00001/USRDIR/      same folder
//   PS4          /data/reclaw/                         /app0/
//   Android      <external files dir of the app>       copied from the APK
//   Windows      folder of the .exe                    same folder
//   Linux        folder of the binary, ~/.config/reclaw/   folder of the binary
//
// Inside the ReClaw folder:
//   data/      CLAW.REZ, CLAW.FEC (or an unpacked Assets folder) - game files
//   movies/    remastered movies
//   custom/    custom levels
//   lang/<xx>/ subtitles/movies, subtitles/dialogue, menu (xx = pl, en, ...)
//   save/      config.xml, SAVES.XML, port_settings.txt, reclaw.log

#include <string>
#include <vector>

namespace Platform
{
    enum class ButtonLabels
    {
        Xbox,           // A bottom, B right, X left, Y top (PC pads, Android)
        Nintendo,       // A right, B bottom, X top, Y left
        PlayStation,    // cross bottom, circle right, square left, triangle top
    };

    // "switch", "vita", "3ds", "wiiu", "ps3", "android", "windows", "linux", "web"
    const char* Name();

    // Consoles: no config next to the binary, data on the SD card / HDD,
    // errors shown on screen instead of a console.
    bool IsConsole();

    // Prepares the platform (romfs, folders, log file). Before anything else.
    void Init(int argc, char** argv);

    // The player's own files (save/: config.xml, SAVES.XML, the log). Ends with '/'.
    std::string DataDir();
    // The ReClaw folder, its data/ (game files), movies/ and lang/<code>/.
    std::string RootDir();
    std::string GameDir();
    std::string MoviesDir();
    std::string LangDir(const std::string& code);

    // Folder of the files that ship with the port (ASSETS.ZIP, fonts,
    // soundfont, default config). Ends with '/' (or ':/').
    std::string BundleDir();
    std::string BundlePath(const std::string& file);

    // The menu font (Cinzel Decorative) from the bundle, or from the source
    // tree when running a desktop build in place.
    std::string SplashFont();

    // Folders where CLAW.REZ / an Assets folder is looked for, in order.
    std::vector<std::string> GameDataFolders(int argc, char** argv);

    ButtonLabels Buttons();
    // Names of the menu buttons for on-screen hints: "A"/"B", or on
    // PlayStation "×" (cross) / "O" (circle).
    const char* AcceptButtonName();
    const char* BackButtonName();

    // Name used to pick the controls screen picture: "switch", "playstation",
    // "xbox", "3ds", "wiiu", "pc".
    const char* ControlsStyle();

    // 3DS bottom screen / Wii U GamePad.
    bool HasSecondScreen();

    // Memory the system can still give the game, in KB (-1: unknown).
    long FreeMemoryKB();

    // True when the 3DS process has less memory than the normal New 3DS profile.
    bool Limited3DSMemory();

    // Remastered movies (movies/): not on PS Vita and 3DS - too weak to
    // decode them. Those platforms keep the original movies from CLAW.FEC.
    bool SupportsRemasteredMovies();

    // 3DS: level music on by default only on a New 3DS (its synthesizer runs
    // on the third core there); port_settings.txt "music=" overrides it.
    bool LevelMusicOn();
    // Writes out the log lines still in memory (3DS: written every half second).
    // PS3: this session's log copied to a USB stick (reclaw.log), if one is in.
    void CopyLogToUsb();
    void FlushLog();

    // Save states (ZL/ZR) and rewind (hold R). On for now everywhere; to be
    // checked on PS Vita and 3DS and turned off there if they are too slow.
    bool SupportsSaveStates();

    // Logical size of the game view (the engine renders at this size and
    // the result is scaled to the screen).
    void DefaultRenderSize(int& width, int& height);
}
