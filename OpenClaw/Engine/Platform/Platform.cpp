#if defined(RECLAW_PS2)
#include <sio.h>
#endif
#if defined(__PSL1GHT__)
#include <ppu-lv2.h>
#include <malloc.h>
#elif defined(__3DS__)
#include <malloc.h>
#endif
#include "Platform.h"
#include "../GameApp/ReclawVersion.h"
#include "../Util/PortSettings.h"
#if defined(RECLAW_DREAMCAST) || (defined(RECLAW_PSP) && defined(RECLAW_LOWMEM))
#include "../Resource/ResourceCache.h"
#endif

#include <SDL2/SDL.h>

#include <algorithm>
#include <exception>
#include <new>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sys/stat.h>

#if defined(__SWITCH__)
#include <switch.h>
#elif defined(__vita__)
#include <psp2/kernel/clib.h>
#include <psp2/io/stat.h>
#elif defined(__3DS__)
#include <3ds.h>
// The startup allocator in platform/3ds/heap.c selects the heap split before
// main(), using the memory actually available to the process.
extern "C" { extern u32 __ctru_heap, __ctru_heap_size, __ctru_linear_heap_size; }
#elif defined(__WIIU__)
#include <coreinit/debug.h>
#elif defined(RECLAW_PSP)
#include <psppower.h>
extern "C" void ReclawBootMark(const char* step);
#define BOOT_MARK(s) ReclawBootMark(s)
#elif defined(RECLAW_DREAMCAST)
extern "C" int g_ReclawOutOfMemory;   // platform/dreamcast/dc_abort.c
#elif defined(__PS3__) || defined(__PSL1GHT__)
#include <sys/file.h>
// No SYS_PROCESS_PARAM: with it the program froze before main() on real
// hardware (tested on Evilnat 4.92); the game runs in its own thread with a
// 1 MB stack instead (main.cpp).

// Start-up breadcrumbs in /dev_hdd0/tmp/reclaw_boot.txt (written before the
// game's own folders and log exist; a hang shows the last step reached).
extern "C" void ReclawBootMark(const char* step)
{
    static bool first = true;
    if (FILE* f = fopen("/dev_hdd0/tmp/reclaw_boot.txt", first ? "w" : "a"))
    {
        fprintf(f, "%s\n", step);
        fclose(f);
    }
    first = false;
}
#define BOOT_MARK(s) ReclawBootMark(s)

// PS3: the log copied to a USB stick (no FTP needed for testing): the
// previous session's log (a crash included) when the game starts, as
// reclaw_previous.log, and this session's when it quits, as reclaw.log.
// (Every console also keeps the last log as save/reclaw_previous.log.)
static std::string Ps3UsbDir()
{
    for (int i = 0; i < 8; ++i)
    {
        char path[32];
        snprintf(path, sizeof(path), "/dev_usb00%d", i);
        sysFSStat st;
        if (sysLv2FsStat(path, &st) == 0) return std::string(path) + "/";
    }
    return std::string();
}

static bool Ps3CopyFile(const std::string& from, const std::string& to)
{
    FILE* in = fopen(from.c_str(), "rb");
    if (!in) return false;
    FILE* out = fopen(to.c_str(), "wb");
    if (!out) { fclose(in); return false; }
    char buf[16384];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}
#endif
#ifndef BOOT_MARK
#define BOOT_MARK(s) ((void)0)
#endif

#if !defined(_WIN32)
#include <unistd.h>
#if !defined(__vita__) && !defined(__3DS__) && !defined(__WIIU__) && !defined(__SWITCH__) && !defined(__PSL1GHT__) && !defined(__PS4__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && !defined(RECLAW_LOWMEM)
#include <pwd.h>
#endif
#endif

#if defined(__vita__)
#include <psp2/power.h>
// The default newlib heap of a Vita application is small; the resource cache,
// the level and the textures need much more.
extern "C" {
    int _newlib_heap_size_user = 256 * 1024 * 1024;
    unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;
}
#endif

#if defined(_WIN32)
#include <direct.h>
#define PLATFORM_MKDIR(p) _mkdir(p)
#else
#define PLATFORM_MKDIR(p) mkdir(p, 0777)
#endif

namespace
{
#if defined(__APPLE__)
    std::string g_MacAdjacent;
#endif
    std::string g_RootDir;     // reclaw/
    std::string g_DataDir;     // reclaw/save/ (the player's own files)
    std::string g_BundleDir;
    std::string g_BinaryDir;
    FILE* g_pLogFile = nullptr;
#if defined(RECLAW_PS2)
    // save/log_serial.txt present: no reclaw.log and no stderr - every line
    // straight to the EE serial port (PCSX2's emulog.txt), so the game makes
    // no host: writes at all (is PCSX2's host: file emulation what dies?)
    bool g_LogSerialOnly = false;
#endif

    std::string WithSlash(std::string dir)
    {
        if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
        return dir;
    }

    void MakeDirs(const std::string& path)
    {
        // Creates every level of the path ("ux0:data/reclaw/" -> "ux0:data", ...).
        for (size_t i = 1; i < path.size(); ++i)
        {
            if (path[i] == '/' && path[i - 1] != ':')
            {
                PLATFORM_MKDIR(path.substr(0, i).c_str());
            }
        }
        PLATFORM_MKDIR(path.c_str());
    }

    bool CopyFile(const std::string& from, const std::string& to)
    {
        std::ifstream in(from, std::ios::binary);
        if (!in.good()) return false;
        std::ofstream out(to, std::ios::binary);
        out << in.rdbuf();
        return out.good();
    }

#if defined(__ANDROID__)
    // Files packed into the APK can only be read through SDL_RWops, while the
    // engine opens its files by path. The bundled files are copied out of the
    // APK into the app's internal folder (again after an update of the app).
    void ExtractAndroidBundle(const std::string& to)
    {
        static const char* kFiles[] = { "config.xml", "ASSETS.ZIP", "clacon.ttf", "console02.tga",
                                        "splash.ttf", "subtitles.ttf", "menufont.ttf", "music/soundfont.sf3",
                                        // translations (scripts/stage_bundle.sh)
                                        "lang/de/menu/strings.txt", "lang/fr/menu/strings.txt",
                                        "lang/es/menu/strings.txt", "lang/it/menu/strings.txt",
                                        "lang/pt/menu/strings.txt", "lang/ru/menu/strings.txt",
                                        "lang/ru-bootleg/menu/strings.txt" };
        const std::string stamp = std::string(__DATE__ " " __TIME__);
        {
            std::ifstream in(to + "bundle.stamp");
            std::string have;
            std::getline(in, have);
            if (have == stamp) return;
        }
        MakeDirs(to + "music/");
        for (const char* name : kFiles)
        {
            SDL_RWops* src = SDL_RWFromFile(name, "rb");
            if (!src)
            {
                SDL_Log("Android bundle: %s not in the APK", name);
                continue;
            }
            const std::string target = to + name;
            MakeDirs(target.substr(0, target.find_last_of('/') + 1));
            std::ofstream out(target, std::ios::binary);
            char buf[64 * 1024];
            size_t n;
            while ((n = SDL_RWread(src, buf, 1, sizeof(buf))) > 0) out.write(buf, n);
            SDL_RWclose(src);
        }
        std::ofstream(to + "bundle.stamp") << stamp << "\n";
    }
#endif

#if defined(__3DS__)
    // 3DS: writing a line to the SD card and flushing it took ~15 ms, a
    // visible hitch for every log line during play. Lines go to memory; a
    // thread of its own writes them out every half second (and at exit or a
    // fatal error, FlushLog). A crash loses at most the last half second.
    SDL_mutex* g_pLogMutex = nullptr;
    std::string g_LogPending;
    bool g_LogThreadStarted = false;

    void WriteLogPending()
    {
        std::string out;
        SDL_LockMutex(g_pLogMutex);
        out.swap(g_LogPending);
        SDL_UnlockMutex(g_pLogMutex);
        if (!out.empty() && g_pLogFile)
        {
            fwrite(out.data(), 1, out.size(), g_pLogFile);
            fflush(g_pLogFile);
        }
    }

    int LogWriterThread(void*)
    {
        SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
        for (;;)
        {
            SDL_Delay(500);
            WriteLogPending();
        }
        return 0;
    }
#endif

    // One sink for every SDL_Log message on consoles: a log file in the
    // player's folder plus the system debug output (emulator logs).
    void ConsoleLogOutput(void*, int, SDL_LogPriority priority, const char* message)
    {
        static const char* kPrefix[] = { "", "VERBOSE: ", "DEBUG: ", "INFO: ", "WARN: ", "ERROR: ", "CRITICAL: " };
        const char* prefix = (priority > 0 && priority < SDL_NUM_LOG_PRIORITIES) ? kPrefix[priority] : "";
#if defined(__3DS__)
        if (g_pLogFile)
        {
            if (!g_pLogMutex) g_pLogMutex = SDL_CreateMutex();
            if (g_pLogMutex)
            {
                SDL_LockMutex(g_pLogMutex);
                g_LogPending += prefix;
                g_LogPending += message;
                g_LogPending += '\n';
                SDL_UnlockMutex(g_pLogMutex);
                if (!g_LogThreadStarted)
                {
                    g_LogThreadStarted = true;
                    if (SDL_Thread* t = SDL_CreateThread(LogWriterThread, "log", nullptr)) SDL_DetachThread(t);
                    else g_LogThreadStarted = false;
                }
                if (!g_LogThreadStarted) WriteLogPending();
            }
            else
            {
                fprintf(g_pLogFile, "%s%s\n", prefix, message);
                fflush(g_pLogFile);
            }
        }
#else
        if (g_pLogFile)
        {
            fprintf(g_pLogFile, "%s%s\n", prefix, message);
            fflush(g_pLogFile);
        }
#endif
        std::string line = std::string(prefix) + message;
#if defined(RECLAW_PS2)
        if (g_LogSerialOnly)
        {
            sio_puts(line.c_str());
            return;
        }
#endif
#if defined(__SWITCH__)
        svcOutputDebugString(line.c_str(), line.size());
#elif defined(__vita__)
        sceClibPrintf("%s\n", line.c_str());
#elif defined(__WIIU__)
        OSReport("%s\n", line.c_str());
#else
        fprintf(stderr, "%s\n", line.c_str());
#endif
    }
}

namespace Platform
{
    const char* Name()
    {
#if defined(__SWITCH__)
        return "switch";
#elif defined(__vita__)
        return "vita";
#elif defined(__3DS__)
        return "3ds";
#elif defined(__WIIU__)
        return "wiiu";
#elif defined(__PSL1GHT__) || defined(__PS3__)
        return "ps3";
#elif defined(__PS4__)
        return "ps4";
#elif defined(__ANDROID__)
        return "android";
#elif defined(__EMSCRIPTEN__)
        return "web";
#elif defined(_WIN32)
        return "windows";
#elif defined(__APPLE__)
        return "macos";
#elif defined(RECLAW_PSP)
        return "psp";
#elif defined(RECLAW_WII)
        return "wii";
#elif defined(OPENCLAW_PSCLASSIC)
        return "psclassic";
#elif defined(RECLAW_PS2)
        return "ps2";
#elif defined(RECLAW_DREAMCAST)
        return "dreamcast";
#else
        return "linux";
#endif
    }

    bool IsConsole()
    {
#if defined(__SWITCH__) || defined(__vita__) || defined(__3DS__) || defined(__WIIU__) || defined(__PSL1GHT__) || defined(__PS3__) || defined(__PS4__) || defined(RECLAW_LOWMEM)
        return true;
#elif defined(OPENCLAW_PORTMASTER) || defined(OPENCLAW_STEAMDECK)
        // Linux handhelds and the Steam Deck: full screen, a gamepad, no
        // desktop to show message boxes on (the console behaviour: the log in
        // save/, errors on the game screen, config.xml seeded into save/).
        return true;
#else
        return false;
#endif
    }

    void Init(int argc, char** argv)
    {
        BOOT_MARK("4 Platform::Init");
#if defined(__vita__)
        // Applications start at 333 MHz; the game needs the full speed of the
        // CPU (444 MHz) and the faster bus and GPU clocks, like other ports.
        scePowerSetArmClockFrequency(444);
        scePowerSetBusClockFrequency(222);
        scePowerSetGpuClockFrequency(222);
        scePowerSetGpuXbarClockFrequency(166);
        // The rear touch pad is touched by accident while holding the Vita:
        // SDL ignores it (read before SDL_Init).
        SDL_setenv("VITA_DISABLE_TOUCH_BACK", "1", 1);
#elif defined(RECLAW_PSP)
        // Programs start at 222 MHz; the game needs the full 333 MHz.
        scePowerSetClockFrequency(333, 333, 166);
        // SDL_GetTicks counts from SDL's start; asked before it, it gave the time
        // since the year 1 and then jumped back.
        SDL_InitSubSystem(SDL_INIT_TIMER);
#elif defined(__SWITCH__)
        // The touch screen works the menus as a mouse; BaseGameApp turns the
        // touches into mouse events itself (SDL's own ones were unreliable).
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#elif defined(__3DS__)
        // New 3DS / 2DS XL: 804 MHz and the L2 cache (no effect on old models).
        osSetSpeedupEnable(true);
        {
            // Is it really faster? A timed loop of known length (2 cycles a
            // turn on the ARM11) gives the clock: ~268 MHz or ~804 MHz.
            bool isNew = false;
            APT_CheckNew3DS(&isNew);
            const u32 turns = 20000000;
            const u64 t0 = svcGetSystemTick();
            u32 n = turns;
            __asm__ volatile("1: subs %0, %0, #1\n bne 1b" : "+r"(n) : : "cc");
            const u64 ticks = svcGetSystemTick() - t0;   // SYSCLOCK_ARM11 ticks (268 MHz)
            const double mhz = ticks ? 2.0 * turns / ((double)ticks / SYSCLOCK_ARM11) / 1e6 : 0;
            SDL_Log("3DS: %s, CPU about %.0f MHz (%s)", isNew ? "New 3DS / 2DS XL" : "old 3DS / 2DS", mhz,
                    mhz > 500 ? "804 MHz mode on" : (isNew ? "804 MHz mode OFF" : "268 MHz, the most an old model has"));
        }
        // The touch screen is the bottom screen: SecondScreen turns touches
        // into mouse clicks on the menu itself (SDL would map them onto the
        // top screen's coordinates).
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#elif defined(__WIIU__)
        // The same for the GamePad: SDL's mouse would be in its pixels
        // (854x480), the menus are in the TV's.
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#endif
#if defined(__3DS__) || defined(__vita__) || defined(__PSL1GHT__) || defined(__SWITCH__) || defined(RECLAW_LOWMEM)
        // An uncaught exception (e.g. out of memory) ends the program without
        // a word, and on the 3DS the sound thread then crashes on the freed
        // memory. Write what happened to the log and stop the sound first.
#if defined(RECLAW_PSP) && defined(RECLAW_LOWMEM)
        // Retry ordinary C++ allocations too. GiveBackMemory refuses unsafe
        // or reentrant eviction and returns false once the WAV cache is empty.
        std::set_new_handler([]()
        {
            if (!ResourceCache::GiveBackMemory()) throw std::bad_alloc();
        });
#elif defined(RECLAW_DREAMCAST)
        // Out of memory is written down at once (the exception that follows
        // has not always reached a handler on the PS2)
        std::set_new_handler([]()
        {
            if (ResourceCache::GiveBackMemory()) return;   // (new tries again)
            // (written once; then the usual std::bad_alloc - returning from here
            // made new try again forever, and the log grew to 30000 lines)
            static int s_Count = 0;
            g_ReclawOutOfMemory = 1;
            if (s_Count++ < 3) SDL_Log("ERROR: out of memory (new failed)");
            throw std::bad_alloc();
        });
#endif
        std::set_terminate([]()
        {
            static bool s_once = false;   // the handler itself may run out of memory
            if (s_once) std::abort();
            s_once = true;
            const char* what = "unknown";
            std::string text;
            try
            {
                std::exception_ptr e = std::current_exception();
                if (e) std::rethrow_exception(e);
                what = "no exception (std::terminate called)";
            }
            catch (const std::bad_alloc&) { what = "out of memory (std::bad_alloc)"; }
            catch (const std::exception& ex) { text = ex.what(); what = text.c_str(); }
            catch (...) { }
            SDL_Log("FATAL: uncaught exception: %s", what);
            FlushLog();
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
            std::abort();
        });
#endif
        BOOT_MARK("5 SDL_GetBasePath");
        // Folder of the binary (desktop builds look for their files there).
        if (char* base = SDL_GetBasePath())
        {
            g_BinaryDir = WithSlash(base);
            SDL_free(base);
        }
        else if (argc > 0 && argv && argv[0])
        {
            std::string p = argv[0];
            size_t slash = p.find_last_of("/\\");
            if (slash != std::string::npos) g_BinaryDir = p.substr(0, slash + 1);
        }
#if defined(RECLAW_PS2)
        // PCSX2 / ps2sdk: "host:", "host:/" or "host://" -> "host:" (the ELF's
        // folder); "host://data" made mkdir go outside the folder.
        {
            size_t colon = g_BinaryDir.find(':');
            if (colon != std::string::npos)
            {
                std::string rest = g_BinaryDir.substr(colon + 1);
                while (!rest.empty() && rest[0] == '/') rest.erase(0, 1);
                g_BinaryDir = g_BinaryDir.substr(0, colon + 1) + (rest.empty() ? "" : WithSlash(rest));
            }
        }
#endif

#if defined(__SWITCH__)
        romfsInit();
        g_RootDir = "/switch/reclaw/";
        g_BundleDir = "romfs:/";
#elif defined(__vita__)
        g_RootDir = "ux0:data/reclaw/";
        g_BundleDir = "app0:/";
#elif defined(__3DS__)
        romfsInit();
        g_RootDir = "sdmc:/3ds/reclaw/";
        g_BundleDir = "romfs:/";
#elif defined(__WIIU__)
        g_RootDir = "fs:/vol/external01/wiiu/apps/reclaw/";
        g_BundleDir = "fs:/vol/content/";   // the .wuhb's content folder
#elif defined(RECLAW_WII)
        // Homebrew Channel: everything in the folder of boot.dol (argv[0], e.g.
        // sd:/apps/reclaw/boot.dol or usb:/apps/reclaw/boot.dol)
        g_RootDir = "sd:/apps/reclaw/";
        if (argc > 0 && argv && argv[0])
        {
            const std::string p = argv[0];
            const size_t slash = p.rfind('/');
            if (p.find(':') != std::string::npos && slash != std::string::npos) g_RootDir = p.substr(0, slash + 1);
        }
        g_BinaryDir = g_RootDir;
        g_BundleDir = g_RootDir;
#elif defined(RECLAW_DREAMCAST)
        // Dreamcast: everything on the disc (/cd/: data/pl/CLAW.REZ etc.);
        // saves and the log in the RAM disk (lost when switched off).
        g_RootDir = "/cd/";
        g_BundleDir = "/cd/";
#elif defined(__PSL1GHT__) || defined(__PS3__)
        g_RootDir = "/dev_hdd0/game/RCLW00001/USRDIR/";
        g_BundleDir = g_RootDir;
#elif defined(__PS4__)
        // Homebrew convention: the app's files in /data/<name>/; the .pkg's
        // own files are mounted at /app0/.
        g_RootDir = "/data/reclaw/";
        g_BundleDir = "/app0/";
#elif defined(__ANDROID__)
        {
            // The player's folder: Android/data/<app>/files/ (reachable over
            // USB and from file managers).
            const char* external = SDL_AndroidGetExternalStoragePath();
            const char* internal = SDL_AndroidGetInternalStoragePath();
            const char* selected = getenv("RECLAW_ANDROID_FOLDER");
            g_RootDir = WithSlash(selected && *selected ? selected :
                (external ? external : (internal ? internal : "/sdcard/reclaw")));
            g_BundleDir = WithSlash(internal ? internal : g_RootDir.c_str()) + "bundle/";
            MakeDirs(g_BundleDir);
            ExtractAndroidBundle(g_BundleDir);
        }
#elif defined(_WIN32) || defined(__EMSCRIPTEN__) || defined(RECLAW_PS2) || defined(RECLAW_PSP)
        // (PS2: everything in the folder of reclaw.elf, e.g. mass:/reclaw/;
        // PSP: next to EBOOT.PBP, e.g. ms0:/PSP/GAME/RECLAW/)
        g_RootDir = g_BinaryDir;
        g_BundleDir = g_BinaryDir;
#elif defined(__APPLE__)
        // macOS: the app's files are in ReClaw.app/Contents/Resources (SDL's
        // base path); the player's folder is ~/Documents/ReClaw (easy to find
        // in Finder for CLAW.REZ), or data/ next to a bare binary.
        g_BundleDir = g_BinaryDir;
        {
            struct stat st;
            if (stat((g_BinaryDir + "data").c_str(), &st) == 0 && S_ISDIR(st.st_mode))
            {
                g_RootDir = g_BinaryDir;
            }
            else
            {
                const char* home = getenv("HOME");
                if (!home)
                {
                    struct passwd* pw = getpwuid(getuid());
                    home = pw ? pw->pw_dir : ".";
                }
                g_RootDir = std::string(home) + "/Documents/ReClaw/";
            }
        }
#else
        // Linux: a portable folder (data/ or save/ next to the binary) or the
        // per-user folder.
        g_BundleDir = g_BinaryDir;
        struct stat st;
        if ((stat((g_BinaryDir + "data").c_str(), &st) == 0 && S_ISDIR(st.st_mode)) ||
            (stat((g_BinaryDir + "save").c_str(), &st) == 0 && S_ISDIR(st.st_mode)))
        {
            g_RootDir = g_BinaryDir;
        }
        else
        {
            const char* home = getenv("HOME");
            if (!home)
            {
                struct passwd* pw = getpwuid(getuid());
                home = pw ? pw->pw_dir : ".";
            }
            g_RootDir = std::string(home) + "/.config/reclaw/";
        }
#endif
        g_DataDir = g_RootDir + "save/";
#if defined(RECLAW_PSP)
        BOOT_MARK(g_DataDir.c_str());
#endif
#if defined(__APPLE__)
        // SDL points at .app/Contents/Resources. Never write into the signed app.
        g_MacAdjacent.clear();
        const std::string suffix = ".app/Contents/Resources/";
        const size_t app = g_BinaryDir.rfind(suffix);
        if (app != std::string::npos && app + suffix.size() == g_BinaryDir.size())
        {
            const size_t slash = g_BinaryDir.rfind('/', app);
            if (slash != std::string::npos)
            {
                g_MacAdjacent = g_BinaryDir.substr(0, slash + 1);
                const std::string saves = g_MacAdjacent + "save/";
                if (access(saves.c_str(), W_OK | X_OK) == 0) g_DataDir = saves;
            }
        }
#endif
#if defined(RECLAW_DREAMCAST)
        // Straight in the RAM disk: it has no folders (KallistiOS: no mkdir), so
        // nothing was ever written to the /ram/save/ used before - without
        // config.xml there the game stopped at the start.
        g_DataDir = "/ram/";
#endif

#if defined(__ANDROID__)
        // The tilt sensor is not a controller (it would hide the touch controls).
        SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");
#endif

        // Nintendo consoles: SDL reports the buttons by their printed labels
        // (A = right); the menus swap A/B for that (see SdlGamepadInput).
#ifdef SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS
        if (Buttons() == ButtonLabels::Nintendo)
        {
            SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "1");
        }
#endif

        // The folder layout (empty folders show the player where things go):
        //   data/      CLAW.REZ, CLAW.FEC (or the unpacked Assets and Sounds folders);
        //              data/<xx>/ made by the player: several languages of the game
        //   movies/    remastered movies
        //   custom/    custom levels (.WWD)
        //   lang/<xx>/subtitles/movies, lang/<xx>/subtitles/dialogue, lang/<xx>/menu
        //   save/      config.xml, SAVES.XML, port_settings.txt, reclaw.log
#if !defined(__EMSCRIPTEN__)
        {
            static const char* kDirs[] = {
                "data/", "movies/", "custom/", "save/",
                "lang/pl/subtitles/movies/", "lang/pl/subtitles/dialogue/", "lang/pl/menu/",
                "lang/en/subtitles/movies/", "lang/en/subtitles/dialogue/", "lang/en/menu/",
            };
            BOOT_MARK("6 creating the folders");
            for (const char* d : kDirs) MakeDirs(g_RootDir + d);
#if defined(__ANDROID__) || defined(__vita__) || defined(__PS3__) || defined(__PSL1GHT__) || defined(__PS4__)
            // Installer-only users may not have copied the optional folder template.
            const auto note = [](const char* relative, const char* text) {
                const std::string path = g_RootDir + relative;
                struct stat st;
                if (stat(path.c_str(), &st) != 0)
                    std::ofstream(path.c_str(), std::ios::app) << text << "\n";
            };
            note("data/README - COPY REZ HERE.txt", "Copy CLAW.REZ (or the Assets and Sounds folders) here. / Skopiuj tu CLAW.REZ (albo foldery Assets i Sounds).");
            note("movies/README.txt", "Movies / Filmy: movie_01.mp4, movie_02.mp4, ...");
            note("save/README.txt", "Automatic game saves and settings. / Tu gra zapisuje postepy i ustawienia.");
#endif
            BOOT_MARK("7 folders created");
        }
#endif

        // Windows too: a GUI program has no console, so save/reclaw.log is
        // the only place its log can be read.
        // (macOS: the same for an app started from Finder.)
        bool keepLogFile = IsConsole();
#if defined(_WIN32) || defined(__APPLE__)
        keepLogFile = true;
#endif
        if (keepLogFile)
        {
            MakeDirs(g_DataDir);
#if defined(__PSL1GHT__)
            {
                const std::string usb = Ps3UsbDir();
                if (!usb.empty()) Ps3CopyFile(g_DataDir + "reclaw.log", usb + "reclaw_previous.log");
            }
#endif
            // The last session's log kept next to the new one (after a crash
            // it is the one that tells where the game stopped)
            {
                const std::string current = g_DataDir + "reclaw.log", previous = g_DataDir + "reclaw_previous.log";
                if (FILE* f = fopen(current.c_str(), "rb"))
                {
                    fclose(f);
                    remove(previous.c_str());
                    rename(current.c_str(), previous.c_str());
                }
            }
#if defined(RECLAW_PS2)
            if (FILE* f = fopen((g_DataDir + "log_serial.txt").c_str(), "rb"))
            {
                fclose(f);
                g_LogSerialOnly = true;
            }
            if (!g_LogSerialOnly)
#endif
#if !defined(RECLAW_DREAMCAST)   // (the RAM disk is the game's 16 MB: the log goes to the serial port only)
            g_pLogFile = fopen((g_DataDir + "reclaw.log").c_str(), "w");
#endif
            BOOT_MARK(g_pLogFile ? "8 log open (the rest is in save/reclaw.log)" : "8 log could NOT be opened");
            SDL_LogSetOutputFunction(&ConsoleLogOutput, NULL);
            SDL_LogSetAllPriority(SDL_LOG_PRIORITY_INFO);
            SDL_Log("ReClaw " RECLAW_VERSION " " RECLAW_STAGE_EN " for %s - log started", Name());
#if defined(__3DS__)
            SDL_Log("3DS: heap %lu KB, linear heap %lu KB%s",
                    (unsigned long)(__ctru_heap_size / 1024),
                    (unsigned long)(__ctru_linear_heap_size / 1024),
                    Limited3DSMemory() ? " (low memory profile)" : "");
            // Diagnostics for the sound start (crash in ndspInit): the DSP
            // firmware file, then ndsp alone, before SDL touches anything.
            // Skipped after a crash (audio_start.flag, see SDL2MixerSystem).
            {
                FILE* fw = fopen("sdmc:/3ds/dspfirm.cdc", "rb");
                if (fw)
                {
                    unsigned char hdr[0x110] = {};
                    size_t got = fread(hdr, 1, sizeof(hdr), fw);
                    fseek(fw, 0, SEEK_END);
                    long size = ftell(fw);
                    fclose(fw);
                    SDL_Log("dspfirm.cdc: %ld bytes, magic '%.4s' (should be DSP1), header size %u",
                            size, got >= 0x104 ? (const char*)hdr + 0x100 : "?",
                            got >= 0x108 ? (unsigned)(hdr[0x104] | hdr[0x105] << 8 | hdr[0x106] << 16 | hdr[0x107] << 24) : 0u);
                }
                else
                {
                    SDL_Log("dspfirm.cdc: not found");
                }
                FILE* flag = fopen((g_DataDir + "audio_start.flag").c_str(), "rb");
                if (flag)
                {
                    fclose(flag);
                    SDL_Log("ndsp probe skipped (the sound start crashed last time)");
                    // Silent start: SDL picks its audio driver in SDL_Init, so here.
                    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
                }
                else
                {
                    if (FILE* f = fopen((g_DataDir + "audio_start.flag").c_str(), "wb")) { fputs("ndsp probe\n", f); fclose(f); }
                    SDL_Log("ndsp probe: ndspInit");
                    Result rc = ndspInit();
                    SDL_Log("ndsp probe: ndspInit -> 0x%08lX", (unsigned long)rc);
                    if (R_SUCCEEDED(rc))
                    {
                        svcSleepThread(200 * 1000 * 1000LL);   // let the DSP thread run a moment
                        SDL_Log("ndsp probe: ndspExit");
                        ndspExit();
                    }
                    SDL_Log("ndsp probe: done");
                    remove((g_DataDir + "audio_start.flag").c_str());
                }
            }
#endif
        }
        else
        {
            MakeDirs(g_DataDir);
        }

        // First launch: seed the editable config from the bundled default.
        if (g_DataDir != g_BundleDir && !std::ifstream(g_DataDir + "config.xml").good())
        {
            CopyFile(g_BundleDir + "config.xml", g_DataDir + "config.xml");
        }
    }

    std::string DataDir() { return g_DataDir; }
    std::string RootDir() { return g_RootDir; }
    std::string GameDir()
    {
#if defined(__APPLE__)
        if (!g_MacAdjacent.empty())
        {
            const std::string data = g_MacAdjacent + "data/";
            for (const char* sub : { "", "pl/", "en/" })
                for (const char* name : { "CLAW.REZ", "claw.rez", "Assets", "ASSETS" })
                {
                    struct stat st;
                    if (stat((data + sub + name).c_str(), &st) == 0) return data;
                }
        }
#endif
        return g_RootDir + "data/";
    }
    std::string MoviesDir()
    {
#if defined(__APPLE__)
        if (!g_MacAdjacent.empty() && access((g_MacAdjacent + "movies/").c_str(), R_OK | X_OK) == 0)
            return g_MacAdjacent + "movies/";
#endif
        return g_RootDir + "movies/";
    }
    std::string LangDir(const std::string& code) { return g_RootDir + "lang/" + code + "/"; }
    std::string BundleDir() { return g_BundleDir; }
    std::string BundlePath(const std::string& file) { return g_BundleDir + file; }

    std::string SplashFont()
    {
        const std::string candidates[] = {
            BundlePath("splash.ttf"),
            "splash.ttf",
            g_BinaryDir + "splash.ttf",
            "ThirdParty/Fonts/CinzelDecorative/CinzelDecorative-Bold.ttf",
            "../../ThirdParty/Fonts/CinzelDecorative/CinzelDecorative-Bold.ttf",
        };
        for (const std::string& c : candidates)
        {
            if (std::ifstream(c).good()) return c;
        }
        return candidates[0];
    }

    std::vector<std::string> GameDataFolders(int argc, char** argv)
    {
        std::vector<std::string> folders;
        if (!g_BinaryDir.empty()) folders.push_back(g_BinaryDir);
#if !defined(__vita__) && !defined(__3DS__) && !defined(__WIIU__)
        char cwd[1024];
        if (getcwd(cwd, sizeof(cwd)))
        {
            std::string dir = WithSlash(cwd);
            if (dir != g_BinaryDir) folders.push_back(dir);
        }
#endif
        // data/ first, then the root folder itself.
        std::vector<std::string> bases = folders;
        folders.clear();
        folders.push_back(GameDir());
        folders.push_back(g_RootDir);
        for (const std::string& b : bases)
        {
            folders.push_back(b + "data/");
            folders.push_back(b);
        }
        (void)argc;
        (void)argv;
        // Without duplicates (the binary's folder is often the data folder).
        std::vector<std::string> unique;
        for (const std::string& f : folders)
        {
            if (std::find(unique.begin(), unique.end(), f) == unique.end()) unique.push_back(f);
        }
        return unique;
    }

    ButtonLabels Buttons()
    {
#if defined(__SWITCH__) || defined(__3DS__) || defined(__WIIU__) || defined(RECLAW_WII)
        return ButtonLabels::Nintendo;
#elif defined(__vita__) || defined(__PSL1GHT__) || defined(__PS3__) || defined(__PS4__) || defined(RECLAW_PSP) || defined(RECLAW_PS2) || defined(OPENCLAW_PSCLASSIC)
        return ButtonLabels::PlayStation;
#else
        return ButtonLabels::Xbox;
#endif
    }

    const char* AcceptButtonName()
    {
        return Buttons() == ButtonLabels::PlayStation ? "\xC3\x97" : "A";   // U+00D7
    }

    const char* BackButtonName()
    {
        return Buttons() == ButtonLabels::PlayStation ? "O" : "B";
    }

    const char* ControlsStyle()
    {
#if defined(__SWITCH__)
        return "switch";
#elif defined(__3DS__)
        return "3ds";
#elif defined(__WIIU__)
        return "wiiu";
#elif defined(RECLAW_WII)
        return "wii";
#elif defined(__vita__) || defined(__PSL1GHT__) || defined(__PS3__) || defined(__PS4__) || defined(RECLAW_PSP) || defined(RECLAW_PS2) || defined(OPENCLAW_PSCLASSIC)
        return "playstation";
#elif defined(RECLAW_DREAMCAST)
        return "dreamcast";
#elif defined(OPENCLAW_STEAMDECK)
        return "steamdeck";
#elif defined(OPENCLAW_PORTMASTER)
        return "handheld";
#elif defined(__ANDROID__)
        return "xbox";
#else
        return "pc";
#endif
    }

    long FreeMemoryKB()
    {
#if defined(__PSL1GHT__)
        struct { u32 total, available; } info = { 0, 0 };
        lv2syscall1(352, (u64)&info);   // sys_memory_get_user_memory_size
        // plus what the heap already holds but is not using
        return (long)(info.available / 1024) + (long)((mallinfo().fordblks) / 1024);
#elif defined(__3DS__)
        // the heap's size minus what is allocated in it (the earlier sum of
        // the untouched end and malloc's free blocks counted memory twice:
        // the preload ran the 3DS out of memory)
        const u32 used = (u32)mallinfo().uordblks;
        return (long)((__ctru_heap_size > used ? __ctru_heap_size - used : 0) / 1024);
#else
        return -1;
#endif
    }

    bool Limited3DSMemory()
    {
#if defined(__3DS__)
        // Old 3DS can get the full linear pool but only ~31 MiB of
        // ordinary heap. Leave the linear pool intact for GPU textures.
        return __ctru_linear_heap_size < 56u * 1024 * 1024 ||
               __ctru_heap_size < 40u * 1024 * 1024;
#else
        return false;
#endif
    }

    bool HasSecondScreen()
    {
#if defined(__3DS__) || defined(__WIIU__)
        return true;
#else
        return false;
#endif
    }

    void FlushLog()
    {
#if defined(__3DS__)
        if (g_pLogMutex) WriteLogPending();
#endif
        if (g_pLogFile) fflush(g_pLogFile);
    }

    void CopyLogToUsb()
    {
#if defined(__PSL1GHT__)
        if (!g_pLogFile) return;
        fflush(g_pLogFile);
        const std::string usb = Ps3UsbDir();
        if (!usb.empty() && Ps3CopyFile(g_DataDir + "reclaw.log", usb + "reclaw.log"))
            SDL_Log("log copied to %sreclaw.log", usb.c_str());
#endif
    }

    bool LevelMusicOn()
    {
#if defined(__3DS__)
        bool isNew = false;
        const int def = (R_SUCCEEDED(APT_CheckNew3DS(&isNew)) && isNew) ? 1 : 0;
        return PortSettings::GetInt("music", def) != 0;
#else
        return true;
#endif
    }

    bool SupportsRemasteredMovies()
    {
        // (every console for now: MK tests which formats each one manages,
        // the too heavy ones get blocked afterwards)
        return true;
    }

    bool SupportsSaveStates()
    {
        // Alpha: save states and rewind are experimental (not tested enough);
        // on with experimental=1 in port_settings.txt / the cheats screen.
        // TODO(MK tests): always false on __vita__ / __3DS__ if too slow.
#if defined(RECLAW_LOWMEM)
        // PS2 (MK's test, level 1): with experimental=1 every actor keeps its
        // XML and rewind keeps snapshots - 2-3 MB more, the heap (26 MB)
        // ran out right after loading and the game ended on a black screen.
        return false;
#endif
        return PortSettings::GetBool("experimental", false);
    }

    void DefaultRenderSize(int& width, int& height)
    {
#if defined(__3DS__)
        width = 400; height = 240;     // top screen, 1:1
#elif defined(__vita__)
        width = 854; height = 480;     // scaled to 960x544
#elif defined(__SWITCH__) || defined(__WIIU__) || defined(__PSL1GHT__) || defined(__PS3__) || defined(__PS4__)
        width = 854; height = 480;
#else
        width = 0; height = 0;         // desktop / Android: the window size
#endif
    }
}

// A failed assert() on the consoles only quits the game. Write it to the log
// first (with the actor being created, if any) so a report says where.
#if defined(__SWITCH__) || defined(__vita__) || defined(__3DS__)
const char* g_ReclawCreatingActor = nullptr;
extern "C" void __assert_func(const char* file, int line, const char* func, const char* expr)
{
    SDL_Log("FATAL: assert failed: %s (%s:%d, %s)%s%s", expr ? expr : "?", file ? file : "?", line,
            func ? func : "?", g_ReclawCreatingActor ? ", creating actor " : "",
            g_ReclawCreatingActor ? g_ReclawCreatingActor : "");
    Platform::FlushLog();
    std::abort();
}
#else
const char* g_ReclawCreatingActor = nullptr;
#endif
