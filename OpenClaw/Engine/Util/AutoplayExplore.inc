// Route search for tests/routes (Linux only, included by Autoplay.cpp).
//
// The script command "explore" stops the running game and turns it into a
// snapshot: a controller (scripts/route_search.py) tells it over a unix socket
// to fork; the copy plays the keys it was given, reports where Claw got to and
// waits as a snapshot itself. Nothing is drawn meanwhile.
#if defined(__linux__) && defined(__x86_64__) && !defined(__ANDROID__)
#define RECLAW_EXPLORE 1
namespace Explore
{
    bool s_On = false;
    int s_Sock = -1;
    unsigned s_Id = 0;
    struct Move { unsigned keys; int steps; };
    std::vector<Move> s_Plan;
    size_t s_At = 0;
    int s_Left = 0;
    unsigned s_Held = 0;
    bool s_Lost = false;            // Claw died / was put back on the way
    double s_LastX = 0, s_LastY = 0;

    const struct { unsigned bit; const char *name; } kKeys[] = {
        { 1, "Left" }, { 2, "Right" }, { 4, "Up" }, { 8, "Down" }, { 16, "Space" }, { 32, "Left Ctrl" }, { 64, "Left Alt" }, { 128, "Left Shift" } };

    sockaddr_un Addr(const std::string &name, socklen_t &len)
    {
        sockaddr_un a;
        memset(&a, 0, sizeof(a));
        a.sun_family = AF_UNIX;
        const std::string dir = getenv("RECLAW_EXPLORE") ? getenv("RECLAW_EXPLORE") : "/tmp/explore";
        const std::string full = dir + "." + name;           // (abstract: no file)
        memcpy(a.sun_path + 1, full.c_str(), std::min(full.size(), sizeof(a.sun_path) - 2));
        len = (socklen_t)(offsetof(sockaddr_un, sun_path) + 1 + full.size());
        return a;
    }

    void Open()
    {
        if (s_Sock >= 0) close(s_Sock);
        s_Sock = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        socklen_t len;
        sockaddr_un a = Addr(std::to_string(s_Id), len);
        if (bind(s_Sock, (sockaddr *)&a, len) != 0) { perror("[explore] bind"); _exit(3); }
    }

    void Report()
    {
        char line[400];
        StrongActorPtr c = g_pApp->GetGameLogic() ? g_pApp->GetGameLogic()->GetClawActor() : nullptr;
        Point p, v;
        int st = -1, air = 0, climb = 0, ground = 0, hp = 0;
        long score = 0;
        if (c)
        {
            p = c->GetPositionComponent()->GetPosition();
            if (auto ph = MakeStrongPtr(c->GetComponent<PhysicsComponent>(PhysicsComponent::g_Name)))
            { v = ph->GetVelocity(); air = ph->IsInAir(); climb = ph->IsClimbing(); ground = ph->IsOnGround(); }
            if (auto cc = MakeStrongPtr(c->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name))) st = cc->GetClawStateId();
            if (auto hc = MakeStrongPtr(c->GetComponent<HealthComponent>(HealthComponent::g_Name))) hp = hc->GetHealth();
            if (auto sc = MakeStrongPtr(c->GetComponent<ScoreComponent>(ScoreComponent::g_Name))) score = (long)sc->GetScore();
        }
        // RECLAW_EXPLORE_WATCH=NAME (a boss): its health and position too
        int bossHp = -1;
        Point b;
        static const char *s_WatchName = getenv("RECLAW_EXPLORE_WATCH");
        if (s_WatchName && c)
            for (const auto &kv : g_pApp->GetGameLogic()->GetActorMap())
                if (kv.second && kv.second->GetName() == s_WatchName && kv.second->GetPositionComponent())
                {
                    b = kv.second->GetPositionComponent()->GetPosition();
                    if (auto hc = MakeStrongPtr(kv.second->GetComponent<HealthComponent>(HealthComponent::g_Name))) bossHp = hc->GetHealth();
                }
        snprintf(line, sizeof(line), "%u %u %.1f %.1f %.2f %.2f %d %d %d %d %d %ld %d %d %d %.1f %.1f", s_Id, s_Tick - s_Origin, p.x, p.y,
                 v.x, v.y, st, air, climb, ground, hp, score, s_Lost ? 1 : 0,
                 InputRecorder::LevelPlayable(nullptr, nullptr) ? 1 : 0, bossHp, b.x, b.y);
        socklen_t len;
        sockaddr_un a = Addr("ctl", len);
        if (sendto(s_Sock, line, strlen(line), 0, (sockaddr *)&a, len) < 0) _exit(0);    // controller gone
    }

    // Waits as a snapshot; returns in the forked copy, with a plan to play.
    void Wait()
    {
        alarm(0);
        Report();
        for (;;)
        {
            char buf[2000];
            const ssize_t n = recv(s_Sock, buf, sizeof(buf) - 1, 0);
            if (n <= 0) _exit(0);
            buf[n] = 0;
            if (buf[0] == 'q') _exit(0);
            // "f NEWID keys:steps keys:steps ..."
            if (buf[0] != 'f') continue;
            if (fork() != 0) continue;
            alarm(3);      // (a copy that hangs ends itself)
            static int *s_NoLocks = (int *)dlsym(RTLD_DEFAULT, "reclaw_no_locks");   // (the shim: no other threads here)
            if (s_NoLocks) *s_NoLocks = 1;
            std::istringstream in(buf + 1);
            in >> s_Id;
            s_Plan.clear();
            std::string m;
            while (in >> m) { Move mv = { 0, 0 }; if (sscanf(m.c_str(), "%u:%d", &mv.keys, &mv.steps) == 2) s_Plan.push_back(mv); }
            s_At = 0; s_Left = 0; s_Lost = false;
            Open();
            return;
        }
    }

    void Start()
    {
        signal(SIGCHLD, SIG_IGN);
        s_On = true;
        s_Id = 0;
        Open();
        StrongActorPtr c = g_pApp->GetGameLogic()->GetClawActor();
        if (c) { s_LastX = c->GetPositionComponent()->GetX(); s_LastY = c->GetPositionComponent()->GetY(); }
    }

    void Step()
    {
        StrongActorPtr c = g_pApp->GetGameLogic() ? g_pApp->GetGameLogic()->GetClawActor() : nullptr;
        if (!c) s_Lost = true;
        else
        {
            auto hc = MakeStrongPtr(c->GetComponent<HealthComponent>(HealthComponent::g_Name));
            if (hc && hc->GetHealth() <= 0) s_Lost = true;
        }
        if (s_Lost && s_Id) { Report(); _exit(0); }     // dead: not worth playing on
        if (s_Left == 0 && s_At >= s_Plan.size()) Wait();
        if (s_Left == 0)
        {
            const Move m = s_Plan[s_At++];
            for (const auto &k : kKeys)         // releases first, as in the written script
                if ((s_Held & k.bit) && !(m.keys & k.bit)) Key(KeyFrom(k.name), false);
            for (const auto &k : kKeys)
                if (!(s_Held & k.bit) && (m.keys & k.bit)) Key(KeyFrom(k.name), true);
            // (not keys: Omar's rings need the swords of fire and ice)
            if ((m.keys & 256) && !(s_Held & 256)) CommandHandler::HandleCommand("firesword", (void*)g_pApp->GetHumanView()->GetConsole().get());
            if ((m.keys & 512) && !(s_Held & 512)) CommandHandler::HandleCommand("frostsword", (void*)g_pApp->GetHumanView()->GetConsole().get());
            s_Held = m.keys;
            s_Left = m.steps;
        }
        --s_Left;
        if ((s_Tick - s_Origin) % 1500 == 0)
            CommandHandler::HandleCommand("invulnerable", (void*)g_pApp->GetHumanView()->GetConsole().get());
    }
}
#endif
