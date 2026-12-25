// The running game as a tree of processes, for finding routes through levels
// (scripts/routes/find_route.py). Autoplay's "serve FOLDER" stops the game at
// that step; it then waits on the socket FOLDER/0. Every process is one state
// of the game. Requests, one per connection:
//
//   run ID MAXSTEPS STOP EVENTS   fork: the copy plays EVENTS ("OFFSET+Key" down,
//                                 "OFFSET-Key" up, "OFFSET!command" console command,
//                                 separated by ';') until STOP or MAXSTEPS,
//                                 answers with its state and waits on FOLDER/ID
//   state                         the state of this process
//   dump FILE                     tiles, ladders, platforms, warps, treasure
//   die                           the process ends
//
// STOP: 'g' on the ground again after leaving it, 'c' climbing or on a rope, 'a' thrown up by a spring, 'n' never; joined ("gc").
// The keys go in at the same point of a step as Autoplay's, so "@STEP down Key"
// lines made of them play the same way in the normal game.
#include "RouteSearch.h"
#ifdef RECLAW_ROUTE_SEARCH
#include "../GameApp/BaseGameApp.h"
#include "../GameApp/BaseGameLogic.h"
#include "../GameApp/CommandHandler.h"
#include "../UserInterface/HumanView.h"
#include "../UserInterface/Console.h"
#include "../Actor/Actor.h"
#include "../Actor/Components/PositionComponent.h"
#include "../Actor/Components/PhysicsComponent.h"
#include "../Actor/Components/KinematicComponent.h"
#include "../Actor/Components/SpringBoardComponent.h"
#include "../Actor/Components/LootComponent.h"
#include "../Actor/Components/BouncingGoodieComponent.h"
#include "../Actor/Components/ControllerComponents/PowerupComponent.h"
#include "../Actor/Components/ControllableComponent.h"
#include "../Actor/Components/ControllerComponents/HealthComponent.h"
#include "../Actor/Components/ControllerComponents/ScoreComponent.h"
#include "../Actor/Components/PickupComponents/PickupComponent.h"
#include "../Physics/ClawPhysics.h"
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

namespace
{
    struct Event { uint32_t at; char kind; std::string what; };
    bool s_On = false;
    std::string s_Folder, s_Name;
    uint32_t s_Step = 0;            // steps since "waitplay"
    int s_Listen = -1, s_Reply = -1;
    std::vector<Event> s_Events;
    size_t s_Next = 0;
    uint32_t s_Ran = 0, s_Max = 0;
    std::string s_Stop;
    bool s_LeftGround = false, s_OnRope = false;    // (the rope he hung on at the start)
    std::set<uint32_t> s_Picked, s_New;             // treasure
    std::set<uint32_t> s_Known;
    std::set<uint32_t> s_Placed;                    // (the ones of the level itself)
    std::vector<uint32_t> s_Pegs;
    std::string s_Path;

    void Listen()
    {
        s_Listen = socket(AF_UNIX, SOCK_STREAM, 0);
        sockaddr_un a; memset(&a, 0, sizeof(a));
        a.sun_family = AF_UNIX;
        snprintf(a.sun_path, sizeof(a.sun_path), "%s/%s", s_Folder.c_str(), s_Name.c_str());
        unlink(a.sun_path);
        if (bind(s_Listen, (sockaddr*)&a, sizeof(a)) != 0 || listen(s_Listen, 16) != 0) { perror("[search] bind"); _exit(1); }
    }

    struct ClawNow { double x = 0, y = 0, vx = 0, vy = 0; int air = 0, climb = 0, ground = 0, state = -1, hp = -1, run = 0, cat = 0; long score = 0; };
    ClawNow Now()
    {
        ClawNow n;
        StrongActorPtr c = g_pApp->GetGameLogic()->GetClawActor();
        if (!c) return n;
        const Point p = c->GetPositionComponent()->GetPosition();
        n.x = p.x; n.y = p.y;
        if (auto ph = MakeStrongPtr(c->GetComponent<PhysicsComponent>(PhysicsComponent::g_Name)))
        { const Point v = ph->GetVelocity(); n.vx = v.x; n.vy = v.y; n.air = ph->IsInAir(); n.climb = ph->IsClimbing(); n.ground = ph->IsOnGround(); n.run = ph->GetRunMs(); }
        if (auto cc = MakeStrongPtr(c->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name))) n.state = cc->GetClawStateId();
        if (auto hc = MakeStrongPtr(c->GetComponent<HealthComponent>(HealthComponent::g_Name))) n.hp = hc->GetHealth();
        if (auto pc = MakeStrongPtr(c->GetComponent<PowerupComponent>(PowerupComponent::g_Name))) n.cat = pc->HasPowerup(PowerupType_Catnip) ? pc->GetRemainingPowerupTime() : 0;
        if (auto sc = MakeStrongPtr(c->GetComponent<ScoreComponent>(ScoreComponent::g_Name))) n.score = (long)sc->GetScore();
        return n;
    }

    void Treasure()
    {
        for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
        {
            const StrongActorPtr &a = kv.second;
            if (!a || a->GetName().find("TREASURE") == std::string::npos) continue;
            const uint32_t id = a->GetGUID();
            if (s_Picked.count(id)) continue;
            auto t = MakeStrongPtr(a->GetComponent<TreasurePickupComponent>(TreasurePickupComponent::g_Name));
            if (!t) continue;
            if (s_Known.insert(id).second) s_New.insert(id);
            if (t->IsPickedUp()) s_Picked.insert(id);
        }
        // (a picked one can be off the screen and gone before the next look)
        const auto &all = g_pApp->GetGameLogic()->GetActorMap();
        for (uint32_t id : s_Known) if (!all.count(id)) s_Picked.insert(id);
    }

    bool IsTreasureType(PickupType p)
    {
        return p == PickupType_Default || (p >= PickupType_Treasure_Goldbars && p <= PickupType_Treasure_Geckos_Purple) || p == PickupType_Treasure_Coins ||
               (p >= PickupType_Treasure_Chalices_Red && p <= PickupType_Treasure_Skull_Purple);
    }
    // how much treasure a crate or an enemy still carries
    int Carries(const StrongActorPtr& a)
    {
        auto l = a ? MakeStrongPtr(a->GetComponent<LootComponent>(LootComponent::g_Name)) : nullptr;
        int n = 0;
        if (l) for (PickupType p : *l->GetLoot()) n += IsTreasureType(p);
        return n;
    }

    std::string State(const char* why)
    {
        const ClawNow n = Now();
        char b[400];
        snprintf(b, sizeof(b), "%s step=%u ran=%u x=%.2f y=%.2f vx=%.2f vy=%.2f air=%d climb=%d ground=%d st=%d hp=%d score=%ld run=%d cat=%d level=%d\n",
                 why, s_Step, s_Ran, n.x, n.y, n.vx, n.vy, n.air, n.climb, n.ground, n.state, n.hp, n.score, n.run, n.cat,
                 (int)(g_pApp->GetGameLogic()->GetGameState() == GameState_IngameRunning));
        std::string s = b;
        s += "picked";
        for (uint32_t id : s_Picked) s += " " + std::to_string(id);
        s += "\nnew";
        for (uint32_t id : s_New)
            if (StrongActorPtr a = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(id)))
            { snprintf(b, sizeof(b), " %u:%.0f:%.0f", id, a->GetPositionComponent()->GetX(), a->GetPositionComponent()->GetY()); s += b; }
        s += "\npath" + s_Path + "\ngone";
        // crumbling pegs that fell (nothing to stand on there any more), used warps
        for (const auto &p : s_Pegs)
        {
            StrongActorPtr a = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(p));
            if (a && a->GetName().find("WARP") != std::string::npos) continue;     // (a used warp is gone altogether)
            b2Body* pBody = nullptr;
            if (ClawPhysics* ph = a ? dynamic_cast<ClawPhysics*>(g_pApp->GetGameLogic()->VGetGamePhysics().get()) : nullptr) pBody = ph->BodyForRouteSearch(p);
            if (!pBody || !pBody->IsActive()) s += " " + std::to_string(p);
        }
        s += "\nloot";                                  // who still carries treasure, and what fell out of the others
        std::string drops;
        for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
        {
            const StrongActorPtr &a = kv.second;
            if (!a || !a->GetPositionComponent()) continue;
            const bool drop = s_Known.count(kv.first) && !s_Picked.count(kv.first) && !s_Placed.count(kv.first);
            if (!drop && !Carries(a)) continue;
            snprintf(b, sizeof(b), " %u:%.0f:%.0f", (unsigned)kv.first, a->GetPositionComponent()->GetX(), a->GetPositionComponent()->GetY());
            (drop ? drops : s) += b;
        }
        s += "\ndrops" + drops + "\nnips";
        for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
            if (kv.second && kv.second->GetName().find("CATNIP") != std::string::npos && kv.second->GetPositionComponent())
            { snprintf(b, sizeof(b), " %u:%.0f:%.0f", (unsigned)kv.first, kv.second->GetPositionComponent()->GetX(), kv.second->GetPositionComponent()->GetY()); s += b; }
        s += "\nlifts";                                 // where the lifts that go round are now
        for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
            if (kv.second && kv.second->GetName().find("PathElevator") != std::string::npos && kv.second->GetPositionComponent())
            { snprintf(b, sizeof(b), " %u:%.1f:%.1f", (unsigned)kv.first, kv.second->GetPositionComponent()->GetX(), kv.second->GetPositionComponent()->GetY()); s += b; }
        s += "\n";
        return s;
    }

    void Send(int fd, const std::string& s)
    {
        size_t o = 0;
        while (o < s.size()) { const ssize_t k = send(fd, s.data() + o, s.size() - o, MSG_NOSIGNAL); if (k <= 0) break; o += (size_t)k; }
        close(fd);
    }

    void Dump(const char* file)
    {
        FILE* f = fopen(file, "w");
        if (!f) return;
        if (ClawPhysics* p = dynamic_cast<ClawPhysics*>(g_pApp->GetGameLogic()->VGetGamePhysics().get())) p->DumpForRouteSearch(f);
        for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
        {
            const StrongActorPtr &a = kv.second;
            if (!a || !a->GetPositionComponent()) continue;
            const Point p = a->GetPositionComponent()->GetPosition();
            fprintf(f, "actor %u %.1f %.1f %s\n", (unsigned)a->GetGUID(), p.x, p.y, a->GetName().c_str());
            if (const int n = Carries(a)) fprintf(f, "loot %u %d %s\n", (unsigned)a->GetGUID(), n, a->GetName().c_str());
            if (auto w = MakeStrongPtr(a->GetComponent<TeleportPickupComponent>(TeleportPickupComponent::g_Name)))
                fprintf(f, "warp %u %.1f %.1f %.1f %.1f\n", (unsigned)a->GetGUID(), p.x, p.y, w->GetDestination().x, w->GetDestination().y);
            if (auto b = MakeStrongPtr(a->GetComponent<SpringBoardComponent>(SpringBoardComponent::g_Name)))
                fprintf(f, "spring %u %.1f %.1f %d\n", (unsigned)a->GetGUID(), p.x, p.y, b->GetSpringHeight());
            if (auto k = MakeStrongPtr(a->GetComponent<KinematicComponent>(KinematicComponent::g_Name)))
            {
                const ElevatorDef* d = k->GetProperties();
                fprintf(f, "lift %u %.1f %.1f %.1f %.1f %.1f %.1f %d %d %d %d\n", (unsigned)a->GetGUID(), d->minPosition.x, d->minPosition.y,
                        d->maxPosition.x, d->maxPosition.y, d->speed.x, d->speed.y, d->hasTriggerBehaviour, d->hasStartBehaviour, d->hasStopBehaviour, d->hasOneWayBehaviour);
            }
        }
        fclose(f);
    }

    void Wait()
    {
        // (returns only in a forked copy, with a run to play)
        for (;;)
        {
            const int c = accept(s_Listen, nullptr, nullptr);
            if (c < 0) { if (errno == EINTR) continue; _exit(1); }
            std::string q;
            char b[4096];
            while (q.find('\n') == std::string::npos) { const ssize_t k = read(c, b, sizeof(b)); if (k <= 0) break; q.append(b, (size_t)k); }
            if (q.compare(0, 4, "die\n") == 0) { char p[300]; snprintf(p, sizeof(p), "%s/%s", s_Folder.c_str(), s_Name.c_str()); unlink(p); close(c); _exit(0); }
            if (q.compare(0, 5, "state") == 0) { Send(c, State("state")); continue; }
            if (q.compare(0, 5, "dump ") == 0) { q.erase(q.find('\n')); Dump(q.c_str() + 5); Send(c, "ok\n"); continue; }
            char id[32] = {0}, stop[16] = {0}; unsigned n = 0; int off = 0;
            if (sscanf(q.c_str(), "run %31s %u %15s %n", id, &n, stop, &off) < 3) { Send(c, "bad request\n"); continue; }
            const pid_t pid = fork();
            if (pid != 0) { if (pid < 0) Send(c, "fork failed\n"); else close(c); continue; }
            close(s_Listen); s_Listen = -1;
            alarm(20);                                  // (a copy that hangs ends itself)
            s_Name = id; s_Reply = c; s_Max = n; s_Stop = stop; s_Ran = 0; s_Next = 0; s_LeftGround = false; s_OnRope = Now().state == ClawState_HoldingRope;
            s_Events.clear(); s_New.clear(); s_Path.clear();
            std::string e = off ? q.substr((size_t)off) : "";
            while (!e.empty() && (e.back() == '\n' || e.back() == ' ')) e.pop_back();
            size_t p = 0;
            while (p < e.size())
            {
                size_t z = e.find(';', p); if (z == std::string::npos) z = e.size();
                char* end = nullptr;
                Event v; v.at = (uint32_t)strtoul(e.c_str() + p, &end, 10);
                v.kind = *end; v.what = std::string((const char*)end + 1, e.c_str() + z);
                s_Events.push_back(v);
                p = z + 1;
            }
            return;
        }
    }

    void Key(const std::string& name, bool down)
    {
        SDL_Event e; SDL_zero(e);
        e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
        e.key.keysym.sym = SDL_GetKeyFromName(name.c_str());
        e.key.keysym.scancode = SDL_GetScancodeFromKey(e.key.keysym.sym);
        g_pApp->OnEvent(e);
    }

    void PlayEvents()
    {
        for (; s_Next < s_Events.size() && s_Events[s_Next].at <= s_Ran; ++s_Next)
        {
            const Event& v = s_Events[s_Next];
            if (v.kind == '!') CommandHandler::HandleCommand(v.what.c_str(), (void*)g_pApp->GetHumanView()->GetConsole().get());
            else Key(v.what, v.kind == '+');
        }
    }
}

void RouteSearch::Serve(const char* folder, uint32_t step)
{
    signal(SIGCHLD, SIG_IGN);
    // No sound thread: a copy made while it holds SDL's lock would wait for ever.
    // (the mixer stays "open": sounds load as usual, only nothing plays them)
    for (SDL_AudioDeviceID id = 2; id <= 16; ++id) SDL_CloseAudioDevice(id);
    s_On = true; s_Folder = folder; s_Name = "0"; s_Step = step;
    Treasure();
    for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())        // (a thing that fell out bounces)
        if (s_Known.count(kv.first) && kv.second && !kv.second->GetComponent<BouncingGoodieComponent>(BouncingGoodieComponent::g_Name).lock()) s_Placed.insert(kv.first);
    for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
        if (kv.second && (kv.second->GetName().find("CrumblingPeg") != std::string::npos || kv.second->GetName().find("WARP") != std::string::npos)) s_Pegs.push_back(kv.first);
    Listen();
    fprintf(stderr, "[search] waiting at step %u\n", step);
    Wait();
    PlayEvents();
}

bool RouteSearch::Tick()
{
    if (!s_On) return false;
    ++s_Step; ++s_Ran;
    if (s_Ran % 5 == 0 || s_Ran >= s_Max) Treasure();
    const ClawNow n = Now();
    if (s_Ran % 6 == 0) { char b[48]; snprintf(b, sizeof(b), " %.0f:%.0f", n.x, n.y); s_Path += b; }
    if (n.hp <= 0 || n.state == 14 || g_pApp->GetGameLogic()->GetGameState() != GameState_IngameRunning)
    {
        Send(s_Reply, State("dead"));
        _exit(0);
    }
    if (!n.ground || n.climb) s_LeftGround = true;
    if (n.state != ClawState_HoldingRope) s_OnRope = false;
    const bool stop = (s_Stop.find('g') != std::string::npos && s_LeftGround && n.ground && !n.climb && n.vy >= -0.01 && s_Ran > 3) ||
                      (s_Stop.find('c') != std::string::npos && ((n.climb && s_Ran > 3) || (n.state == ClawState_HoldingRope && !s_OnRope)));
    const bool thrown = s_Stop.find('a') != std::string::npos && !n.ground && n.vy < -7 && s_Ran > 3;
    if (stop || thrown || s_Ran >= s_Max)
    {
        alarm(0);
        Treasure();
        Listen();
        Send(s_Reply, State(stop ? "stop" : "done"));
        Wait();
    }
    PlayEvents();
    return true;
}
#endif
