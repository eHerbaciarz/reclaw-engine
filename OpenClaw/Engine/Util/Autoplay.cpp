#include <algorithm>
#include "../GameApp/ReclawFeatureFlags.h"
// Scripted test runs for the desktop build (never on consoles).
//
//   RECLAW_AUTOPLAY=script.txt ./openclaw
//
// One command per line, '#' starts a comment. Time is game time (fixed
// logic steps), so a run gives the same result however fast the machine is.
//   wait MS               let the game run
//   level N [CHECKPOINT]  start level N (new game) from the menu
//   down KEY / up KEY     press / release a key (SDL key name: Left, Space, Left Ctrl, z ...)
//   tap KEY MS            press, wait MS, release
//   log MS                every MS ms log Claw: position, velocity, state, animation (0 = off)
//   tpto NAME ID DX DY    teleport Claw to that actor (+ DX, DY)
//   tpend                 teleport Claw to the level's end (map piece, flag)
//   list NAME             log every actor whose name has NAME (anywhere)
//   watch NAME [MS]       every MS ms (default 250, 0 = off) log actors whose name has NAME
//                         within 800 px of Claw: position, visibility, alpha, animation
//   watch NAME MS RANGE   the same within RANGE px of Claw (100000: wherever they are; NAME * = all)
//   mark TEXT             a line in the log
//   cmd TEXT              console command (teleport X Y, catnip, ...)
//   shot NAME             save the next frame as NAME.bmp
//   custom FILE           start custom/FILE (.WWD)
//   damage NAME N         damage the actor nearest to Claw whose name has NAME
//   steprand              the random numbers of a step depend on its number only, so drawing,
//                         sounds and the machine's speed do not change what the enemies do
//   quit                  end the game
//   explore               Linux: stop here as a snapshot for scripts/route_search.py
//   pad down|up BUTTON [V] gamepad button (A, B, X, Y, LeftBumper, Start, DPadLeft ...)
//   pad axis AXIS V       stick (LeftStickX / LeftStickY / RightStickX / RightStickY, -1..1)
//   waitplay              wait until the level runs (opening roll over); steps are counted from here
//   @N COMMAND            run COMMAND at logic step N after "waitplay" (InputRecorder writes these)
//   @N pos X Y            compare Claw's position with X Y (log: "check", summary at the end)
//   map FILE              the level's tiles, ladders, pegs ... as text (scripts/routes.py find)
//   fork NAME             (Linux, scripts/routes.py) wait here as a snapshot of the running game:
//                         copies of it play scripts sent to $RECLAW_FORKDIR/NAME.in
//   phase X               the logic steps' carried ms fraction (16/17 ms pattern; waitplay sets 0)
//   treasure [all]        treasure picked up / seen so far, by kind; the missed ones with positions (all: every one)
// RECLAW_AUTOPLAY_LOG=file: the log (stderr) written to a file.
// RECLAW_FAST=2: the same as 1 without drawing the level (quickest).
// RECLAW_FAST=1: three logic steps per frame without waiting (quicker tests).
//
//   push down|up KEY      a key through SDL's event queue, as if pressed (tests InputRecorder)
//
// Recordings: config.xml <RecordInput>1</RecordInput> (or RECLAW_RECORD=1)
// writes such scripts to save/rec_*.txt (InputRecorder.cpp).
//
// Windows only: RECLAW_MIRROR_KEYS=1 - while the ReClaw window is NOT focused,
// it follows the keys held on the keyboard anyway (arrows, Space, Enter, Esc, left Ctrl /
// Alt / Shift, Z, X, 1-5), so the original CLAW.EXE in the focused window and
// ReClaw beside it get the same input - for side-by-side recordings.
#include "Autoplay.h"
#if !defined(__EMSCRIPTEN__) && !defined(__SWITCH__) && !defined(__vita__) && !defined(__3DS__) && !defined(__PSL1GHT__) && !defined(_EE) && !defined(RECLAW_LOWMEM) && !defined(__WIIU__) && !defined(_arch_dreamcast) && !defined(__ORBIS__) && !defined(__ANDROID__)
#include "../GameApp/BaseGameApp.h"
#include "../GameApp/BaseGameLogic.h"
#include "../GameApp/CommandHandler.h"
#include "../UserInterface/HumanView.h"
#include "../UserInterface/Console.h"
#include "../UserInterface/CustomLevels.h"
#include "../BossModes/BossModes.h"
#include <strings.h>
#include "../Events/EventMgr.h"
#include "../Events/Events.h"
#include "../Actor/Actor.h"
#include "../Actor/Components/PositionComponent.h"
#include "../Actor/Components/PhysicsComponent.h"
#include "../Actor/Components/RenderComponent.h"
#include "../Actor/Components/EnemyAI/EnemyAIComponent.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include "../Actor/Components/AnimationComponent.h"
#include "../Actor/Components/ControllableComponent.h"
#include "../Actor/Components/ControllerComponents/HealthComponent.h"
#include "../Actor/Components/ControllerComponents/ScoreComponent.h"
#include "../Actor/Components/PickupComponents/PickupComponent.h"
#include "RouteSearch.h"
#include <map>
#include "../Platform/Events/AppEvent.h"
#include "InputRecorder.h"
#if defined(__linux__) && defined(__x86_64__)      // (AutoplayExplore.inc)
#include <csignal>
#include <cstddef>
#include <dlfcn.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif
#include <cmath>
#ifdef __linux__
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <cstdio>
#include <sstream>
#include <algorithm>

extern double g_LogicMsCarry;   // BaseGameApp.cpp
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

unsigned AutoplayStepNow();     // (below: the step of the current run, for watch lines)

namespace
{
    std::vector<std::string> s_Lines;
    size_t s_Pc = 0;
    int s_State = -1;           // -1 not loaded, 0 off, 1 running
    int64_t s_WaitMs = 0;
    int64_t s_TimeMs = 0;
    uint32_t s_LogEvery = 0, s_LogAcc = 0;
    std::string s_Shot;
    bool s_StepRand = false;         // "steprand"
    unsigned s_StepCalls = 0, s_StepSeed = 0;
    struct PendingUp { SDL_Keycode key; int64_t at; };
    std::vector<PendingUp> s_Ups;
    uint32_t s_Tick = 0;             // logic steps
    bool s_WaitPlay = false, s_HaveOrigin = false;
    uint32_t s_Origin = 0;
    int s_Checks = 0;
    double s_MaxDev = 0.0, s_SumDev = 0.0;
    int64_t s_FirstOffAt = -1;       // first step more than 1 px off (-1 = none)

    void Load()
    {
        s_State = 0;
        const char *path = getenv("RECLAW_AUTOPLAY");
        if (!path || !*path) return;
        // RECLAW_AUTOPLAY_LOG=file: everything written to stderr goes there
        // (Windows: a program with a window has no console)
        if (const char* log = getenv("RECLAW_AUTOPLAY_LOG"))
            if (*log && freopen(log, "w", stderr)) setvbuf(stderr, NULL, _IONBF, 0);
        std::ifstream f(path);
        std::string l;
        while (std::getline(f, l))
        {
            size_t h = l.find('#');
            if (l.find("custom ") != std::string::npos && h != 0) h = std::string::npos;   // (names like "Demo Level #1.wwd")
            if (h != std::string::npos) l = l.substr(0, h);
            while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
            if (!l.empty()) s_Lines.push_back(l);
        }
        s_State = s_Lines.empty() ? 0 : 1;
        fprintf(stderr, "[autoplay] %zu commands from %s\n", s_Lines.size(), path);
    }

    void Key(SDL_Keycode k, bool down)
    {
        SDL_Event e;
        SDL_zero(e);
        e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
        e.key.keysym.sym = k;
        e.key.keysym.scancode = SDL_GetScancodeFromKey(k);
        if (g_pApp) g_pApp->OnEvent(e);
    }

    SDL_Keycode KeyFrom(const std::string &name)
    {
        SDL_Keycode k = SDL_GetKeyFromName(name.c_str());
        if (k == SDLK_UNKNOWN) fprintf(stderr, "[autoplay] unknown key '%s'\n", name.c_str());
        return k;
    }

    std::vector<std::string> s_Watch;     // (several watch commands: all of them)
    int s_WatchEvery = 0, s_WatchAcc = 0;

    double s_WatchRange = 800;
    void LogWatch()
    {
        if (s_Watch.empty() || !g_pApp || !g_pApp->GetGameLogic()) return;
        StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
        if (!pClaw) return;
        const Point c = pClaw->GetPositionComponent()->GetPosition();
        for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
        {
            const StrongActorPtr &a = kv.second;
            if (!a || !a->GetPositionComponent()) continue;
            bool watched = false;
            for (const std::string &w : s_Watch) watched = watched || w == "*" || a->GetName().find(w) != std::string::npos;
            if (!watched) continue;
            const Point p = a->GetPositionComponent()->GetPosition();
            if (fabs(p.x - c.x) > s_WatchRange || fabs(p.y - c.y) > s_WatchRange) continue;
            auto r = MakeStrongPtr(a->GetComponent<ActorRenderComponent>());
            auto an = MakeStrongPtr(a->GetComponent<AnimationComponent>(AnimationComponent::g_Name));
            auto ai = MakeStrongPtr(a->GetComponent<EnemyAIComponent>(EnemyAIComponent::g_Name));
            const std::string anim = an && an->GetCurrentAnimation() ? an->GetCurrentAnimationName() : "-";
            auto hc = MakeStrongPtr(a->GetComponent<HealthComponent>(HealthComponent::g_Name));
            fprintf(stderr, "[autoplay] t=%lld step=%u watch %s#%u pos=%.1f,%.1f vis=%d alpha=%d anim=%s%s hp=%d fr=%d\n",
                    (long long)s_TimeMs, AutoplayStepNow(), a->GetName().c_str(), (unsigned)a->GetGUID(), p.x, p.y,
                    r ? (int)r->IsVisible() : -1, r ? r->GetAlpha() : -1,
                    anim.c_str(),
                    ai ? (ai->IsDead() ? " dead" : (ai->IsPhased() ? " phased" : "")) : "", hc ? hc->GetCurrentHealth() : -1,
                    an && an->GetCurrentAnimation() && an->GetCurrentAnimation()->GetCurrentAnimationFrame() ?
                        (int)an->GetCurrentAnimation()->GetCurrentAnimationFrame()->idx : -1);
        }
    }

    void LogClaw(const char *why)
    {
        if (!g_pApp || !g_pApp->GetGameLogic()) return;
        StrongActorPtr c = g_pApp->GetGameLogic()->GetClawActor();
        if (!c) { fprintf(stderr, "[autoplay] t=%lld %s no claw\n", (long long)s_TimeMs, why); return; }
        Point p, v;
        if (auto pc = MakeStrongPtr(c->GetComponent<PositionComponent>(PositionComponent::g_Name))) p = pc->GetPosition();
        int air = -1, climb = -1, ground = -1;
        if (auto ph = MakeStrongPtr(c->GetComponent<PhysicsComponent>(PhysicsComponent::g_Name)))
        { v = ph->GetVelocity(); air = ph->IsInAir(); climb = ph->IsClimbing(); ground = ph->IsOnGround(); }
        std::string anim = "?";
        if (auto ac = MakeStrongPtr(c->GetComponent<AnimationComponent>(AnimationComponent::g_Name)))
            if (ac->GetCurrentAnimation()) anim = ac->GetCurrentAnimationName();
        int st = -1, hp = -1;
        if (auto cc = MakeStrongPtr(c->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name))) st = cc->GetClawStateId();
        if (auto hc = MakeStrongPtr(c->GetComponent<HealthComponent>(HealthComponent::g_Name))) hp = hc->GetHealth();
        long score = -1;
        if (auto sc = MakeStrongPtr(c->GetComponent<ScoreComponent>(ScoreComponent::g_Name))) score = (long)sc->GetScore();
        fprintf(stderr, "[autoplay] t=%lld %s pos=%.1f,%.1f vel=%.2f,%.2f st=%d air=%d climb=%d ground=%d hp=%d anim=%s score=%ld step=%u\n",
                (long long)s_TimeMs, why, p.x, p.y, v.x, v.y, st, air, climb, ground, hp, anim.c_str(), score, AutoplayStepNow());
    }

#include "AutoplayExplore.inc"
#ifdef __linux__
    // Snapshots for scripts/routes.py: "fork NAME" stops the game at this step and waits
    // on $RECLAW_FORKDIR/NAME.in (a fifo) for
    //   T SCRIPT LOG   play SCRIPT (its "@N" lines) from here in a copy of the process, stderr to LOG
    //   Q              end
    // and answers in $RECLAW_FORKDIR/out: "ready NAME", "done LOG STATUS". A copy whose
    // script ends with another "fork" becomes a snapshot itself.
    bool s_IsFork = false;
    std::string s_ForkName;          // (set: stop after this command)
    void OnChild(int) {}
    void SnapshotServer()
    {
        const char* env = getenv("RECLAW_FORKDIR");
        const std::string dir = env ? env : ".", name = s_ForkName, in = dir + "/" + name + ".in";
        s_ForkName.clear();
        alarm(0);
        // (the copies have no audio thread: none may hold SDL's audio lock at the fork)
        if (!s_IsFork) { SDL_PauseAudioDevice(2, 1); SDL_Delay(20); }
        mkfifo(in.c_str(), 0600);
        const int fd = open(in.c_str(), O_RDWR), out = open((dir + "/out").c_str(), O_WRONLY);
        if (fd < 0 || out < 0) { fprintf(stderr, "[autoplay] fork: no fifo in %s\n", dir.c_str()); _exit(1); }
        fflush(stderr);
        auto say = [&](const std::string& t) { const std::string l = t + "\n"; if (write(out, l.c_str(), l.size()) < 0) _exit(1); };
        say("ready " + name);
        sigset_t block, old, waiting;
        sigemptyset(&block); sigaddset(&block, SIGCHLD);
        sigprocmask(SIG_BLOCK, &block, &old);
        waiting = old; sigdelset(&waiting, SIGCHLD);
        struct sigaction sa; memset(&sa, 0, sizeof(sa)); sa.sa_handler = OnChild; sigaction(SIGCHLD, &sa, NULL);
        std::vector<std::pair<pid_t, std::string>> kids;
        for (;;)
        {
            for (size_t i = 0; i < kids.size();)
            {
                int st = 0;
                if (waitpid(kids[i].first, &st, WNOHANG) != kids[i].first) { ++i; continue; }
                say("done " + kids[i].second + " " + std::to_string(st));
                kids.erase(kids.begin() + i);
            }
            struct pollfd pf = {fd, POLLIN, 0};
            if (ppoll(&pf, 1, NULL, &waiting) <= 0) continue;
            std::string buf; char ch; ssize_t n;
            while ((n = read(fd, &ch, 1)) == 1 && ch != '\n') buf += ch;
            if (n <= 0 || buf.empty() || buf[0] == 'Q') { unlink(in.c_str()); _exit(0); }
            char what, script[512], log[512];
            if (sscanf(buf.c_str(), "%c %511s %511s", &what, script, log) != 3) continue;
            const pid_t pid = fork();
            if (pid != 0) { if (pid > 0) kids.push_back({pid, log}); continue; }
            close(fd); close(out);
            sigprocmask(SIG_SETMASK, &old, NULL);
            s_IsFork = true;
            alarm(60);                       // (a copy that hangs ends)
            if (!freopen(log, "w", stderr)) _exit(1);
            s_Lines.clear(); s_Pc = 0;
            std::ifstream f(script); std::string l;
            while (std::getline(f, l)) if (!l.empty() && l[0] == '@') s_Lines.push_back(l);
            return;
        }
    }
#endif
    // Treasure: every one the level has (also from crates and enemies, once it
    // is out), looked over each step - a picked one is gone soon after.
    struct Treasure { std::string name; double x, y; bool picked, loot; uint32_t step; };
    std::map<uint32_t, Treasure> s_Treasure;
    bool s_TreasureOn = false;
    void TrackTreasure()
    {
        if (!s_TreasureOn || !g_pApp || !g_pApp->GetGameLogic()) return;
        const bool first = s_Treasure.empty();
        for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
        {
            const StrongActorPtr &a = kv.second;
            if (!a || a->GetName().find("TREASURE") == std::string::npos || !a->GetPositionComponent()) continue;
            auto it = s_Treasure.find(a->GetGUID());
            if (it != s_Treasure.end() && it->second.picked) continue;
            auto t = MakeStrongPtr(a->GetComponent<TreasurePickupComponent>(TreasurePickupComponent::g_Name));
            if (!t) continue;
            const Point p = a->GetPositionComponent()->GetPosition();
            if (it == s_Treasure.end()) it = s_Treasure.insert({ a->GetGUID(), Treasure{ a->GetName(), p.x, p.y, false, !first, 0 } }).first;
            it->second.x = p.x; it->second.y = p.y;
            if (t->IsPickedUp()) { it->second.picked = true; it->second.step = s_Tick - s_Origin; }
        }
        // (a picked one can be off the screen and gone before the next look)
        const auto &all = g_pApp->GetGameLogic()->GetActorMap();
        for (auto &kv : s_Treasure)
            if (!kv.second.picked && !all.count(kv.first)) { kv.second.picked = true; kv.second.step = s_Tick - s_Origin; }
    }
    void LogTreasure(bool all)
    {
        int n[2] = { 0, 0 }, got[2] = { 0, 0 };
        for (const auto &kv : s_Treasure) { const Treasure &t = kv.second; ++n[t.loot]; got[t.loot] += t.picked; }
        for (const auto &kv : s_Treasure)
            if (all || !kv.second.picked)
                fprintf(stderr, "[autoplay] treasure %s %s#%u pos=%.0f,%.0f%s\n", kv.second.picked ? "picked" : "missed",
                        kv.second.name.c_str(), (unsigned)kv.first, kv.second.x, kv.second.y, kv.second.loot ? " loot" : "");
        fprintf(stderr, "[autoplay] treasure summary: %d of %d placed in the level, %d of %d from crates and enemies\n", got[0], n[0], got[1], n[1]);
    }

    void Run1(const std::string &line)
    {
        char cmd[32] = {0};
        sscanf(line.c_str(), "%31s", cmd);
        std::string rest = line.size() > strlen(cmd) ? line.substr(strlen(cmd)) : "";
        while (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
        if (!strcmp(cmd, "wait")) s_WaitMs = atoi(rest.c_str());
        else if (!strcmp(cmd, "level"))
        {
            int n = 1, cp = 0;
            sscanf(rest.c_str(), "%d %d", &n, &cp);
            IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Menu_LoadGame(n, cp == 0, cp)));
        }
        else if (!strcmp(cmd, "boss"))
        {
            if (!ReclawFeatures::NewModes)
            {
                fprintf(stderr, "[autoplay] boss practice is disabled in this build\n");
                return;
            }
            // boss N: boss practice (Skrzyżuj szpady) against level N's boss
            int n = 2;
            sscanf(rest.c_str(), "%d", &n);
            BossModes::StartPractice(n);
            IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Menu_Boss_Modes(n)));
        }
        else if (!strcmp(cmd, "custom"))
        {
            // custom FILE.WWD: start a custom level from the custom/ folder
            bool found = false;
            for (const CustomLevels::Entry& e : CustomLevels::List())
            {
                if (strcasecmp(e.fileName.c_str(), rest.c_str()) != 0) continue;
                found = true;
                fprintf(stderr, "[autoplay] custom %s: '%s' base level %d start %d,%d\n", e.fileName.c_str(),
                        e.levelName.c_str(), e.baseLevel, e.startX, e.startY);
                if (e.baseLevel < 1 || e.baseLevel > 14) break;
                g_pApp->GetHumanView()->StartCustomLevel(e);
                break;
            }
            if (!found) fprintf(stderr, "[autoplay] custom level %s not found\n", rest.c_str());
        }
        else if (!strcmp(cmd, "down")) Key(KeyFrom(rest), true);
        else if (!strcmp(cmd, "up")) Key(KeyFrom(rest), false);
        else if (!strcmp(cmd, "tap"))
        {
            size_t sp = rest.rfind(' ');
            std::string k = sp == std::string::npos ? rest : rest.substr(0, sp);
            int ms = sp == std::string::npos ? 50 : atoi(rest.c_str() + sp + 1);
            SDL_Keycode kc = KeyFrom(k);
            Key(kc, true);
            s_Ups.push_back({kc, s_TimeMs + ms});
        }
        else if (!strcmp(cmd, "watch"))
        {
            std::string name;
            std::istringstream in(rest); in >> name; s_WatchEvery = 250; in >> s_WatchEvery; s_WatchAcc = 0;
            s_WatchRange = 800; in >> s_WatchRange;
            if (!s_WatchEvery) s_Watch.clear();
            else if (std::find(s_Watch.begin(), s_Watch.end(), name) == s_Watch.end()) s_Watch.push_back(name);
            LogWatch();
        }
        else if (!strcmp(cmd, "tpto"))
        {
            // tpto NAME ID DX DY: Claw teleported to that actor (+ DX, DY) ("#" starts a comment)
            char name[128] = {0}; unsigned id = 0; double dx = 0, dy = 0;
            sscanf(rest.c_str(), "%127s %u %lf %lf", name, &id, &dx, &dy);
            StrongActorPtr c = g_pApp && g_pApp->GetGameLogic() ? g_pApp->GetGameLogic()->GetClawActor() : nullptr;
            if (c)
                for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
                {
                    const StrongActorPtr &a = kv.second;
                    if (!a || !a->GetPositionComponent() || a->GetName() != name || a->GetGUID() != id) continue;
                    const Point p = a->GetPositionComponent()->GetPosition() + Point(dx, dy);
                    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Teleport_Actor(c->GetGUID(), p)));
                    fprintf(stderr, "[autoplay] tpto %s -> %.1f,%.1f\n", name, p.x, p.y);
                    break;
                }
        }
        else if (!strcmp(cmd, "tpend"))
        {
            // tpend: Claw teleported to the level's end (map piece, flag)
            StrongActorPtr c = g_pApp && g_pApp->GetGameLogic() ? g_pApp->GetGameLogic()->GetClawActor() : nullptr;
            bool found = false;
            if (c)
                for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
                {
                    const StrongActorPtr &a = kv.second;
                    if (!a || !a->GetPositionComponent() ||
                        !MakeStrongPtr(a->GetComponent<EndLevelPickupComponent>(EndLevelPickupComponent::g_Name))) continue;
                    if (a->GetName().find("BossGem") != std::string::npos) continue;   // (a beaten boss's, still flying)
                    const Point p = a->GetPositionComponent()->GetPosition();
                    found = true;
                    fprintf(stderr, "[autoplay] tpend %s -> %.1f,%.1f\n", a->GetName().c_str(), p.x, p.y);
                    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Teleport_Actor(c->GetGUID(), p)));
                    break;
                }
            if (!found) fprintf(stderr, "[autoplay] tpend: no map piece or flag in this level\n");
        }
        else if (!strcmp(cmd, "list"))
        {
            // list NAME: every actor whose name has NAME, wherever it is
            if (g_pApp && g_pApp->GetGameLogic())
                for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
                    if (kv.second && kv.second->GetName().find(rest) != std::string::npos && kv.second->GetPositionComponent())
                        fprintf(stderr, "[autoplay] list %s#%u pos=%.1f,%.1f\n", kv.second->GetName().c_str(), (unsigned)kv.second->GetGUID(),
                                kv.second->GetPositionComponent()->GetX(), kv.second->GetPositionComponent()->GetY());
        }
        else if (!strcmp(cmd, "log")) { s_LogEvery = atoi(rest.c_str()); s_LogAcc = 0; LogClaw("log"); }
        else if (!strcmp(cmd, "mark")) LogClaw(rest.c_str());
        else if (!strcmp(cmd, "cmd"))
        {
            if (g_pApp && g_pApp->GetHumanView())
                CommandHandler::HandleCommand(rest.c_str(), (void*)g_pApp->GetHumanView()->GetConsole().get());
        }
        else if (!strcmp(cmd, "shot")) s_Shot = rest;
        else if (!strcmp(cmd, "steprand")) s_StepRand = true;
        else if (!strcmp(cmd, "treasure")) LogTreasure(rest == "all");
#ifdef RECLAW_ROUTE_SEARCH
        else if (!strcmp(cmd, "serve")) RouteSearch::Serve(rest.c_str(), s_Tick - s_Origin);
#endif
        else if (!strcmp(cmd, "damage"))
        {
            // damage NAME N [TYPE]: damage the nearest actor whose name has NAME (from Claw)
            char name[128] = {0}; int n = 10, type = 0;
            sscanf(rest.c_str(), "%127s %d %d", name, &n, &type);
            StrongActorPtr c = g_pApp->GetGameLogic()->GetClawActor();
            StrongActorPtr best; double bestD = 1e18;
            for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
            {
                const StrongActorPtr &a = kv.second;
                if (!a || !c || !a->GetPositionComponent()) continue;
                // NAME exact ("Level14_Omar") or NAME#ID as "watch" prints it
                std::string full = a->GetName() + "#" + std::to_string(a->GetGUID());
                if (a->GetName() != name && full != name && a->GetName().find(name) == std::string::npos) continue;
                double d = (a->GetPositionComponent()->GetPosition() - c->GetPositionComponent()->GetPosition()).Length();
                if (a->GetName() == name || full == name) d -= 1e9;   // exact match wins
                if (d < bestD) { bestD = d; best = a; }
            }
            if (best)
                if (auto hc = MakeStrongPtr(best->GetComponent<HealthComponent>(HealthComponent::g_Name)))
                    hc->AddHealth(-n, (DamageType)type, best->GetPositionComponent()->GetPosition(), c ? c->GetGUID() : INVALID_ACTOR_ID);
        }
        else if (!strcmp(cmd, "hurt"))
        {
            // hurt N [TYPE]: damage Claw by N (TYPE: DamageType number, default 0)
            int n = 10, type = 0;
            sscanf(rest.c_str(), "%d %d", &n, &type);
            StrongActorPtr c = g_pApp->GetGameLogic()->GetClawActor();
            if (c)
                if (auto hc = MakeStrongPtr(c->GetComponent<HealthComponent>(HealthComponent::g_Name)))
                    hc->AddHealth(-n, (DamageType)type, Point(0, 0), INVALID_ACTOR_ID);
        }
        else if (!strcmp(cmd, "pad"))
        {
            char what[16] = {0}, name[32] = {0};
            float v = 1.0f;
            int n = sscanf(rest.c_str(), "%15s %31s %f", what, name, &v);
            AppEvent e;
            if (!strcmp(what, "axis"))
            {
                const int a = InputRecorder::PadAxisFromName(name);
                if (a < 0 || n < 3) { fprintf(stderr, "[autoplay] ? %s\n", line.c_str()); return; }
                e.type = AppEventType::GamepadAxis;
                e.gamepadAxis.axis = (GamepadAxis)a;
                e.gamepadAxis.value = v;
            }
            else
            {
                const int b = InputRecorder::PadButtonFromName(name);
                if (b < 0) { fprintf(stderr, "[autoplay] ? %s\n", line.c_str()); return; }
                const bool down = !strcmp(what, "down");
                e.type = down ? AppEventType::GamepadButtonDown : AppEventType::GamepadButtonUp;
                e.gamepadButton.button = (GamepadButton)b;
                e.gamepadButton.value = down ? (n >= 3 ? v : 1.0f) : 0.0f;
            }
            if (g_pApp) g_pApp->OnAppEvent(e);
        }
#ifdef RECLAW_EXPLORE
        else if (!strcmp(cmd, "explore")) Explore::Start();
#endif
        else if (!strcmp(cmd, "waitplay")) s_WaitPlay = true;
        else if (!strcmp(cmd, "phase")) { g_LogicMsCarry = atof(rest.c_str()); }
        else if (!strcmp(cmd, "push"))
        {
            char what[8] = {0}, name[32] = {0};
            sscanf(rest.c_str(), "%7s %31[^\n]", what, name);
            SDL_Event e;
            SDL_zero(e);
            const bool down = !strcmp(what, "down");
            e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
            e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
            e.key.keysym.sym = KeyFrom(name);
            e.key.keysym.scancode = SDL_GetScancodeFromKey(e.key.keysym.sym);
            SDL_PushEvent(&e);
        }
        else if (!strcmp(cmd, "pos"))
        {
            double x = 0, y = 0;
            sscanf(rest.c_str(), "%lf %lf", &x, &y);
            StrongActorPtr c = g_pApp->GetGameLogic() ? g_pApp->GetGameLogic()->GetClawActor() : nullptr;
            if (c && c->GetPositionComponent())
            {
                const Point p = c->GetPositionComponent()->GetPosition();
                const double d = sqrt((p.x - x) * (p.x - x) + (p.y - y) * (p.y - y));
                s_Checks++; s_SumDev += d;
                if (d > s_MaxDev) s_MaxDev = d;
                if (d > 1.0 && s_FirstOffAt < 0) s_FirstOffAt = s_Tick - s_Origin;
                fprintf(stderr, "[autoplay] check step=%u recorded=%.1f,%.1f now=%.1f,%.1f off=%.1f\n",
                        s_Tick - s_Origin, x, y, p.x, p.y, d);
            }
        }
        else if (!strcmp(cmd, "end"))
        {
            if (s_Checks)
                fprintf(stderr, "[autoplay] summary: %d checks, max off %.2f px, mean %.2f px, first >1 px at step %lld\n",
                        s_Checks, s_MaxDev, s_SumDev / s_Checks, (long long)s_FirstOffAt);
        }
        else if (!strcmp(cmd, "map"))
        {
            if (g_pApp && g_pApp->GetGameLogic() && g_pApp->GetGameLogic()->VGetGamePhysics())
                g_pApp->GetGameLogic()->VGetGamePhysics()->VDumpMap(rest.c_str());
        }
#ifdef __linux__
        else if (!strcmp(cmd, "fork")) s_ForkName = rest.empty() ? "root" : rest;
#endif
        else if (!strcmp(cmd, "quit"))
        {
#ifdef __linux__
            if (s_IsFork) { fflush(stderr); _exit(0); }
#endif
            SDL_Event q; SDL_zero(q); q.type = SDL_QUIT; SDL_PushEvent(&q);
            s_State = 0;
        }
        else fprintf(stderr, "[autoplay] ? %s\n", line.c_str());
    }
}

bool Autoplay::Active() { if (s_State < 0) Load(); return s_State > 0; }
void Autoplay::Srand(unsigned long seed)
{
    static unsigned long s_Calls = 0;
    if (Active())
    {
        // RECLAW_SEED=n: another, still repeatable, run (statistics over several fights)
        const char* e = getenv("RECLAW_SEED");
        seed = 12345u + (e ? (unsigned long)atol(e) * 7919u : 0u) + 2654435761u * (++s_Calls);
        if (s_StepRand) seed = 12345u + 2654435761u * (s_Tick - s_Origin) + 40503u * (++s_StepCalls);
    }
    srand((unsigned)seed);
}

bool Autoplay::Exploring()
{
#ifdef RECLAW_EXPLORE
    return Explore::s_On;
#else
    return false;
#endif
}
unsigned Autoplay::StepSeed() { return s_StepRand ? s_StepSeed : 0; }

uint32_t Autoplay::ClockMs()
{
    return Active() ? (uint32_t)s_TimeMs : SDL_GetTicks();
}

bool Autoplay::Fast()
{
    static int s_Fast = -1;
    if (s_Fast < 0) { const char* e = getenv("RECLAW_FAST"); s_Fast = (e && *e && *e != '0') ? 1 : 0; }
    return s_Fast > 0 && Active();
}

bool Autoplay::NoDraw()
{
    static int s_No = -1;
    if (s_No < 0) { const char* e = getenv("RECLAW_FAST"); s_No = (e && *e == '2') ? 1 : 0; }
    return s_No > 0 && s_HaveOrigin && s_Shot.empty() && Active();
}

#ifdef _WIN32
static void MirrorKeys()
{
    static int s_On = -1;
    if (s_On < 0)
    {
        const char *e = getenv("RECLAW_MIRROR_KEYS");
        s_On = (e && *e && *e != '0') ? 1 : 0;
        if (s_On) fprintf(stderr, "[mirror] following the keyboard while unfocused\n");
    }
    if (!s_On || !g_pApp) return;
    static const struct { int vk; SDL_Keycode key; } kMap[] = {
        { VK_LEFT, SDLK_LEFT }, { VK_RIGHT, SDLK_RIGHT }, { VK_UP, SDLK_UP }, { VK_DOWN, SDLK_DOWN },
        { VK_SPACE, SDLK_SPACE }, { VK_LCONTROL, SDLK_LCTRL }, { VK_LMENU, SDLK_LALT },
        { VK_LSHIFT, SDLK_LSHIFT }, { 'Z', SDLK_z }, { 'X', SDLK_x }, { VK_RETURN, SDLK_RETURN }, { VK_ESCAPE, SDLK_ESCAPE },
        { '1', SDLK_1 }, { '2', SDLK_2 }, { '3', SDLK_3 }, { '4', SDLK_4 }, { '5', SDLK_5 },
    };
    static bool s_Down[sizeof(kMap) / sizeof(kMap[0])] = {};
    // Focused: SDL delivers the keys itself; let go of what the mirror held.
    const bool focused = SDL_GetKeyboardFocus() != nullptr;
    for (size_t i = 0; i < sizeof(kMap) / sizeof(kMap[0]); ++i)
    {
        const bool down = !focused && (GetAsyncKeyState(kMap[i].vk) & 0x8000) != 0;
        if (down != s_Down[i])
        {
            s_Down[i] = down;
            InputRecorder::OnKeyThisStep(kMap[i].key, down);   // (MK plays in the original's window)
            Key(kMap[i].key, down);
        }
    }
}
#endif

void Autoplay::Tick(uint32_t ms)
{
#ifdef _WIN32
    MirrorKeys();
#endif
    if (!Active()) return;
    s_TimeMs += ms;
    ++s_Tick;
    if (s_StepRand && s_HaveOrigin) { s_StepCalls = 0; s_StepSeed = 12345u + 2654435761u * (s_Tick - s_Origin); srand(s_StepSeed); }
#ifdef RECLAW_ROUTE_SEARCH
    if (RouteSearch::Tick()) return;
#endif
    if (s_Tick % 5 == 0) TrackTreasure();
    if (s_WaitPlay)
    {
        // as InputRecorder starts a recording: level running, Claw in it
        if (!InputRecorder::LevelPlayable(nullptr, nullptr)) return;
        s_WaitPlay = false;
        s_HaveOrigin = true;
        s_Origin = s_Tick;
        for (const std::string &c : s_Lines) s_TreasureOn = s_TreasureOn || c.find("treasure") != std::string::npos || c.find("serve") != std::string::npos;
        TrackTreasure();
        g_LogicMsCarry = 0.0;     // same steps every run (a recording sets its own: "@0 phase")
        fprintf(stderr, "[autoplay] t=%lld playing (step 0)\n", (long long)s_TimeMs);
    }
#ifdef RECLAW_EXPLORE
    if (Explore::s_On) { Explore::Step(); return; }
#endif
    for (size_t i = 0; i < s_Ups.size();)
        if (s_Ups[i].at <= s_TimeMs) { Key(s_Ups[i].key, false); s_Ups.erase(s_Ups.begin() + i); }
        else ++i;
    if (s_LogEvery && (s_LogAcc += ms) >= s_LogEvery) { s_LogAcc = 0; LogClaw("log"); }
    if (s_WatchEvery && (s_WatchAcc += ms) >= s_WatchEvery) { s_WatchAcc = 0; LogWatch(); }
    if (s_WaitMs > 0) { s_WaitMs -= ms; return; }
    while (s_State > 0 && s_WaitMs <= 0 && !s_WaitPlay && s_Pc < s_Lines.size())
    {
        const std::string &l = s_Lines[s_Pc];
        if (l[0] == '@')
        {
            // @N COMMAND: at step N after waitplay
            const uint32_t at = (uint32_t)strtoul(l.c_str() + 1, nullptr, 10);
            if (!s_HaveOrigin || at > s_Tick - s_Origin) break;
            const size_t sp = l.find(' ');
            ++s_Pc;
            if (sp == std::string::npos) continue;
            const std::string c = l.substr(sp + 1);
            if (c.compare(0, 4, "pos ") != 0)
                fprintf(stderr, "[autoplay] t=%lld step=%u > %s\n", (long long)s_TimeMs, s_Tick - s_Origin, c.c_str());
            Run1(c);
#ifdef __linux__
            if (!s_ForkName.empty()) SnapshotServer();
#endif
            continue;
        }
        // "level" / "boss" / "custom": only once the main menu is up
        // (a recording starts with it, right after the program starts)
        if (!l.compare(0, 6, "level ") || !l.compare(0, 5, "boss ") || !l.compare(0, 7, "custom "))
        {
            BaseGameLogic* pLogic = g_pApp ? g_pApp->GetGameLogic() : nullptr;
            if (!pLogic || pLogic->GetGameState() != GameState_Menu) break;
        }
        fprintf(stderr, "[autoplay] t=%lld > %s\n", (long long)s_TimeMs, l.c_str());
        Run1(s_Lines[s_Pc++]);
    }
}

void Autoplay::AfterRender(SDL_Renderer *r)
{
    if (s_Shot.empty() || !r) return;
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(r, &w, &h);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (s && SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) == 0)
        SDL_SaveBMP(s, (s_Shot + ".bmp").c_str());
    if (s) SDL_FreeSurface(s);
    s_Shot.clear();
}
// (watch lines: the step, to line up runs in two modes)
unsigned AutoplayStepNow()
{
    return s_Tick - s_Origin;
}
#else
bool Autoplay::Active() { return false; }
bool Autoplay::Fast() { return false; }
uint32_t Autoplay::ClockMs() { return SDL_GetTicks(); }
bool Autoplay::Exploring() { return false; }
bool Autoplay::NoDraw() { return false; }
unsigned Autoplay::StepSeed() { return 0; }
void Autoplay::Srand(unsigned long seed) { srand((unsigned)seed); }
void Autoplay::Tick(uint32_t) {}
void Autoplay::AfterRender(SDL_Renderer *) {}
#endif

