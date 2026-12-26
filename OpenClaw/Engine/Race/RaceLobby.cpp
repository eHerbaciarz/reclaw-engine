#include "RaceLobby.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <cstdio>

#include "RaceNet.h"
#include "RaceUi.h"

#include "../GameApp/BaseGameApp.h"
#include "../UserInterface/Lang.h"
#include "../Platform/Platform.h"

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace
{
    const char* kLevelNames[15] = { "",
        "La Roca", "Battlements", "Thief's Forest", "Dark Woods", "Town",
        "Puerto De Lobo", "Docks", "Shipyards", "Pirate's Cove", "Cliffs",
        "Caverns", "Undersea Caves", "Tiger Island", "Temple" };

    std::string LevelLabel(int level)
    {
        return std::string(Lang::Tr("Poziom ", "Level ")) + std::to_string(level) + " - " + kLevelNames[level];
    }

    // 1..14, or 0 when the player went back.
    int PickLevel(SDL_Renderer* r, int initial)
    {
        RaceUi::ListScreen s;
        s.title = Lang::Tr("Wybierz poziom", "Choose a level");
        for (int i = 1; i <= 14; ++i) s.items.push_back(LevelLabel(i));
        s.selected = std::max(0, initial - 1);
        s.footer = { std::string(Platform::AcceptButtonName()) + Lang::Tr(" - zatwierdź, ", " - confirm, ") +
                     Platform::BackButtonName() + Lang::Tr(" - wróć", " - back") };
        int result = RaceUi::Run(r, s);
        return result < 0 ? 0 : result + 1;
    }

#ifdef __SWITCH__
    // System screen to connect a controller for each player.
    bool ConnectTwoControllers()
    {
        HidLaControllerSupportArg args;
        hidLaCreateControllerSupportArg(&args);
        args.hdr.player_count_min = 2;
        args.hdr.player_count_max = 2;
        args.hdr.enable_single_mode = 0;
        args.hdr.enable_take_over_connection = 1;
        args.hdr.enable_permit_joy_dual = 1;
        hidSetNpadJoyHoldType(HidNpadJoyHoldType_Horizontal);
        HidLaControllerSupportResultInfo info;
        memset(&info, 0, sizeof(info));
        Result rc = hidLaShowControllerSupport(&info, &args);
        LOG("Race: controller applet result " + std::to_string((int)rc) + ", players " + std::to_string((int)info.player_count));
        return R_SUCCEEDED(rc) && info.player_count >= 2;
    }
#endif

    bool SplitScreenSetup(SDL_Renderer* r, Race::Setup& out)
    {
#ifdef __SWITCH__
        // System screen to connect player 2's controller. Not fatal when it
        // fails (emulators may not show it): the second pad works if connected.
        if (!ConnectTwoControllers())
        {
            LOG_WARNING("Race: controller screen did not confirm two players");
        }
#endif
        int level = PickLevel(r, 1);
        if (level == 0) return false;
        out.mode = Race::Mode::SplitScreen;
        out.level = level;
        out.host = true;
        return true;
    }

    bool SplitScreenDuelSetup(SDL_Renderer* r, Race::Setup& out)
    {
#ifdef __SWITCH__
        if (!ConnectTwoControllers())
        {
            LOG_WARNING("Duel: controller screen did not confirm two players");
        }
#endif
        int level = PickLevel(r, 1);
        if (level == 0) return false;
        out.mode = Race::Mode::Duel;
        out.level = level;
        out.host = true;
        return true;
    }

    bool HostNetworkRace(SDL_Renderer* r, Race::Setup& out)
    {
        int level = PickLevel(r, 1);
        if (level == 0) return false;
        if (!RaceNet::Open(true))
        {
            RaceUi::ShowMessage(r, Lang::Tr("Wyścig przez sieć", "Network race"),
                { Lang::Tr("Nie udało się uruchomić sieci.", "Could not start networking."),
                  Lang::Tr("Sprawdź połączenie z Wi-Fi.", "Check the Wi-Fi connection.") });
            return false;
        }

        std::string local = RaceNet::LocalAddress();
        RaceUi::ListScreen s;
        s.title = Lang::Tr("Czekam na rywala", "Waiting for an opponent");
        s.items = { Lang::Tr("Anuluj", "Cancel") };
        s.footer = {
            LevelLabel(level),
            std::string(Lang::Tr("Adres tej konsoli: ", "This console: ")) + (local.empty() ? "?" : local),
            Lang::Tr("Na drugiej konsoli wybierz: Dołącz do wyścigu", "On the other console choose: Join a race"),
        };
        std::string joined;
        // Identifies this race when the joiner hears it on several addresses.
        const uint32_t session = (uint32_t)SDL_GetTicks() * 2654435761u ^ (uint32_t)(uintptr_t)&s;
        s.tick = [&](RaceUi::ListScreen&) -> int
        {
            RaceNet::Message m;
            while (RaceNet::Receive(m))
            {
                if (m.type == RaceNet::Msg_Discover)
                {
                    std::vector<uint8_t> p;
                    RaceNet::PutU32(p, (uint32_t)level);
                    RaceNet::PutStr(p, local);
                    RaceNet::PutU32(p, session);
                    RaceNet::SendTo(m.from, RaceNet::Msg_Offer, p);
                }
                else if (m.type == RaceNet::Msg_Join)
                {
                    joined = m.from;
                    std::vector<uint8_t> p;
                    RaceNet::PutU32(p, (uint32_t)level);
                    for (int i = 0; i < 3; ++i) RaceNet::SendTo(m.from, RaceNet::Msg_Accept, p);
                    return 1;
                }
            }
            return -2;
        };
        int result = RaceUi::Run(r, s);
        if (result != 1 || joined.empty())
        {
            RaceNet::Close();
            return false;
        }
        RaceNet::SetPeer(joined);
        LOG("Race: " + joined + " joined");
        out.mode = Race::Mode::Network;
        out.level = level;
        out.host = true;
        return true;
    }

    struct FoundHost
    {
        std::string address;
        int level = 0;
        uint32_t session = 0;
    };

    bool JoinNetworkRace(SDL_Renderer* r, Race::Setup& out)
    {
        if (!RaceNet::Open(false))
        {
            RaceUi::ShowMessage(r, Lang::Tr("Wyścig przez sieć", "Network race"),
                { Lang::Tr("Nie udało się uruchomić sieci.", "Could not start networking."),
                  Lang::Tr("Sprawdź połączenie z Wi-Fi.", "Check the Wi-Fi connection.") });
            return false;
        }

        std::vector<FoundHost> hosts;
        RaceUi::ListScreen s;
        s.title = Lang::Tr("Szukam wyścigów", "Looking for races");
        Uint32 lastDiscover = 0;
        auto rebuild = [&](RaceUi::ListScreen& screen)
        {
            screen.items.clear();
            for (const FoundHost& h : hosts)
            {
                std::string ip = h.address.substr(0, h.address.find(':'));
                screen.items.push_back(LevelLabel(h.level) + "  (" + ip + ")");
            }
            screen.items.push_back(Lang::Tr("Anuluj", "Cancel"));
            screen.footer = { hosts.empty()
                ? std::string(Lang::Tr("Na drugiej konsoli wybierz: Utwórz wyścig", "On the other console choose: Create a race"))
                : std::string(Lang::Tr("Wybierz wyścig i naciśnij ", "Choose a race and press ")) + Platform::AcceptButtonName(),
                Lang::Tr("Obie konsole muszą być w tej samej sieci Wi-Fi.", "Both consoles must be on the same Wi-Fi.") };
        };
        rebuild(s);
        s.tick = [&](RaceUi::ListScreen& screen) -> int
        {
            if (SDL_GetTicks() - lastDiscover > 500)
            {
                lastDiscover = SDL_GetTicks();
                RaceNet::Broadcast(RaceNet::Msg_Discover);
            }
            RaceNet::Message m;
            bool changed = false;
            while (RaceNet::Receive(m))
            {
                if (m.type != RaceNet::Msg_Offer) continue;
                size_t pos = 0;
                uint32_t level = 0, session = 0;
                std::string hostLocal;
                if (!RaceNet::GetU32(m.payload, pos, level) || level < 1 || level > 14) continue;
                RaceNet::GetStr(m.payload, pos, hostLocal);
                RaceNet::GetU32(m.payload, pos, session);
                bool known = false;
                for (FoundHost& h : hosts)
                {
                    // The same race heard on another address (loopback / broadcast)
                    if (h.address == m.from || (session != 0 && h.session == session)) { known = true; h.level = (int)level; }
                }
                if (!known)
                {
                    hosts.push_back(FoundHost{ m.from, (int)level, session });
                    changed = true;
                }
            }
            if (changed) rebuild(screen);
            return -2;
        };

        for (;;)
        {
            int choice = RaceUi::Run(r, s);
            if (choice < 0 || choice >= (int)hosts.size())
            {
                RaceNet::Close();
                return false;
            }

            // Ask to join until the host accepts (or 5 s pass).
            const FoundHost host = hosts[choice];
            int acceptedLevel = 0;
            Uint32 start = SDL_GetTicks(), lastJoin = 0;
            while (SDL_GetTicks() - start < 5000 && acceptedLevel == 0)
            {
                if (SDL_GetTicks() - lastJoin > 250)
                {
                    lastJoin = SDL_GetTicks();
                    RaceNet::SendTo(host.address, RaceNet::Msg_Join);
                }
                RaceNet::Message m;
                while (RaceNet::Receive(m))
                {
                    size_t pos = 0;
                    uint32_t level = 0;
                    if (m.type == RaceNet::Msg_Accept && RaceNet::GetU32(m.payload, pos, level) && level >= 1 && level <= 14)
                    {
                        acceptedLevel = (int)level;
                    }
                }
                SDL_Delay(10);
            }
            if (acceptedLevel == 0)
            {
                RaceUi::ShowMessage(r, Lang::Tr("Wyścig przez sieć", "Network race"),
                    { Lang::Tr("Druga konsola nie odpowiada.", "The other console does not answer.") });
                hosts.clear();
                rebuild(s);
                continue;
            }
            RaceNet::SetPeer(host.address);
            out.mode = Race::Mode::Network;
            out.level = acceptedLevel;
            out.host = false;
            return true;
        }
    }

    bool SplitScreenBattleSetup(SDL_Renderer* r, Race::Setup& out)
    {
#ifdef __SWITCH__
        if (!ConnectTwoControllers())
        {
            LOG_WARNING("Battle: controller screen did not confirm two players");
        }
#endif
        int level = PickLevel(r, 1);
        if (level == 0) return false;
        out.mode = Race::Mode::Battle;
        out.level = level;
        out.host = true;
        return true;
    }

    bool TreasureHuntSetup(Race::Setup& out)
    {
#ifdef __SWITCH__
        if (!ConnectTwoControllers())
        {
            LOG_WARNING("Treasure hunt: controller screen did not confirm two players");
        }
#endif
        out.mode = Race::Mode::TreasureHunt;
        out.level = 1; // La Roca is the fixed test board for the first prototype.
        out.host = true;
        return true;
    }

    bool KingOfHillSetup(Race::Setup& out)
    {
#ifdef __SWITCH__
        if (!ConnectTwoControllers())
        {
            LOG_WARNING("King of the hill: controller screen did not confirm two players");
        }
#endif
        out.mode = Race::Mode::KingOfHill;
        out.level = 1; // La Roca test board.
        out.host = true;
        return true;
    }

    bool SurvivalSetup(SDL_Renderer* r, Race::Setup& out)
    {
#ifdef __SWITCH__
        if (!ConnectTwoControllers())
        {
            LOG_WARNING("Survival: controller screen did not confirm two players");
        }
#endif
        int level = PickLevel(r, 1);
        if (level == 0) return false;
        out.mode = Race::Mode::Survival;
        out.level = level;
        out.host = true;
        return true;
    }

    // Numeric IPv4 avoids blocking the menu on a DNS lookup.
    std::string RelayAddress()
    {
        const char* env = SDL_getenv("RECLAW_RELAY");
        std::string address;
        if (env && *env) address = env;
        else std::ifstream("race-relay.txt") >> address;
        if (address.find(':') == std::string::npos) address += ":47812";
        if (address.size() > 21 || address.find_first_not_of("0123456789.:") != std::string::npos) return "";
        unsigned a, b, c, d, port;
        char tail;
        if (std::sscanf(address.c_str(), "%3u.%3u.%3u.%3u:%5u%c", &a, &b, &c, &d, &port, &tail) != 5 ||
            !a || a >= 224 || b > 255 || c > 255 || d > 255 || !port || port > 65535) return "";
        return std::to_string(a) + "." + std::to_string(b) + "." + std::to_string(c) + "." +
            std::to_string(d) + ":" + std::to_string(port);
    }

    bool PickCode(SDL_Renderer* r, std::string& code, bool ip = false)
    {
        RaceUi::ListScreen digits;
        for (int i = 0; i < 10; ++i) digits.items.push_back(std::to_string(i));
        if (ip) digits.items.push_back(".");
        digits.footer = { Lang::Tr("Wybierz cyfrę. Wstecz usuwa ostatnią.", "Select a digit. Back removes the last one.") };
        // Poll transitions so holding a key cannot fill multiple digits.
        bool held[10] = {};
        bool dotHeld = false;
        digits.tick = [&held, &dotHeld, ip](RaceUi::ListScreen&) -> int
        {
            const Uint8* keys = SDL_GetKeyboardState(nullptr);
            int digit = -2;
            for (int n = 0; n < 10; ++n)
            {
                const bool down = keys[n ? SDL_SCANCODE_1 + n - 1 : SDL_SCANCODE_0] ||
                                  keys[n ? SDL_SCANCODE_KP_1 + n - 1 : SDL_SCANCODE_KP_0];
                if (down && !held[n]) digit = n;
                held[n] = down;
            }
            const bool dot = keys[SDL_SCANCODE_PERIOD] || keys[SDL_SCANCODE_KP_PERIOD];
            if (ip && dot && !dotHeld) digit = 10;
            dotHeld = dot;
            return digit;
        };
        while (ip || code.size() < 6)
        {
            const bool last = ip && std::count(code.begin(), code.end(), '.') == 3;
            if (ip)
            {
                digits.title = "IPv4  " + code;
                digits.items[10] = last ? Lang::Tr("Połącz", "Connect") : ".";
            }
            else digits.title = std::string(Lang::Tr("Kod pokoju", "Room code")) + "  " + code + std::string(6 - code.size(), '-');
            int n = RaceUi::Run(r, digits);
            if (ip && n >= 0)
            {
                const std::string part = code.substr(code.rfind('.') + 1);
                if (n == 10)
                {
                    if (part.empty()) continue;
                    if (last) return true;
                    code += '.';
                }
                else if (part.size() < 3 && part != "0")
                {
                    const int value = std::atoi(part.c_str()) * 10 + n;
                    const bool first = code.find('.') == std::string::npos;
                    if (first ? (value > 0 && value < 224) : value <= 255)
                        code.push_back((char)('0' + n));
                }
            }
            else if (n >= 0) code.push_back((char)('0' + n));
            else if (code.empty()) return false;
            else code.pop_back();
        }
        return true;
    }

    struct RoomMode
    {
        Race::Mode mode;
        std::string name;
        bool fixedMap;
    };

    enum class Connection { Relay, Direct, Discover };

    bool DirectRoom(SDL_Renderer* r, Race::Setup& out, bool host, Connection connection,
                    const RoomMode* modes, size_t count, int mode, int level)
    {
        std::string address, code;
        if (!host)
        {
            if (connection == Connection::Direct)
            {
                if (!PickCode(r, address, true)) return false;
                address += ":" + std::to_string(RaceNet::kPort);
            }
            if (!PickCode(r, code)) return false;
        }
        else
        {
            // A short pairing code; the host also accepts the joining address manually.
            uint64_t value = SDL_GetPerformanceCounter() ^ ((uint64_t)SDL_GetTicks() << 16);
            code = std::to_string(100000 + (value % 900000));
        }
        const std::string title = std::string(Lang::Tr("Kod pokoju", "Room code")) + "  " + code;
        if (!RaceNet::Open(host))
        {
            RaceUi::ShowMessage(r, title, { Lang::Tr("Nie udało się uruchomić sieci.", "Could not start networking.") });
            return false;
        }
        const std::vector<uint8_t> pin(code.begin(), code.end());
        RaceUi::ListScreen room;
        const std::string cancel = Lang::Tr("Anuluj", "Cancel");
        room.title = title;
        room.items = { cancel };
        if (host)
            room.footer = { modes[mode].name, LevelLabel(level), "LAN: " + RaceNet::LocalAddress(),
                            "UDP " + std::to_string(RaceNet::kPort), Lang::Tr("Czekam na rywala...", "Waiting for the opponent...") };
        else room.footer = { Lang::Tr("Szukam gospodarza...", "Looking for host...") };

        enum { Play = 10, Timeout, Left };
        bool launching = false;
        uint32_t heard = SDL_GetTicks(), sent = heard - 700;
        room.tick = [&](RaceUi::ListScreen& screen) -> int
        {
            const uint32_t now = SDL_GetTicks();
            if (now - sent >= 700)
            {
                sent = now;
                if (!host)
                {
                    if (address.empty()) RaceNet::Broadcast(RaceNet::Msg_DirectJoin, pin);
                    else RaceNet::SendTo(address, RaceNet::Msg_DirectJoin, pin);
                }
                else if (launching) RaceNet::SendToPeer(RaceNet::Msg_DirectStart);
            }
            RaceNet::Message m;
            for (int i = 0; i < 32 && RaceNet::Receive(m); ++i)
            {
                if (!address.empty() && m.from != address) continue;
                if (!RaceNet::GetPeer().empty() && m.type == RaceNet::Msg_Leave) return Left;
                if (host)
                {
                    if (launching && (m.type == RaceNet::Msg_DirectAck || m.type == RaceNet::Msg_Ready)) return Play;
                    if (m.type != RaceNet::Msg_DirectJoin || m.payload != pin) continue;
                    if (address.empty())
                    {
                        address = m.from;
                        RaceNet::SetPeer(address);
                        screen.items = { Lang::Tr("Rozpocznij grę", "Start game"), cancel };
                        screen.footer = { modes[mode].name, LevelLabel(level), address };
                    }
                    heard = now;
                    std::vector<uint8_t> offer(pin);
                    offer.push_back((uint8_t)mode);
                    offer.push_back((uint8_t)level);
                    RaceNet::SendToPeer(RaceNet::Msg_DirectOffer, offer);
                }
                else
                {
                    if (!RaceNet::GetPeer().empty() && m.type == RaceNet::Msg_DirectStart)
                    {
                        for (int j = 0; j < 3; ++j) RaceNet::SendToPeer(RaceNet::Msg_DirectAck);
                        return Play;
                    }
                    if (m.type != RaceNet::Msg_DirectOffer || m.payload.size() != 8 ||
                        !std::equal(pin.begin(), pin.end(), m.payload.begin()) ||
                        m.payload[6] >= count || !m.payload[7] || m.payload[7] > 14) continue;
                    address = m.from;
                    RaceNet::SetPeer(address);
                    mode = m.payload[6];
                    level = m.payload[7];
                    heard = now;
                    screen.footer = { modes[mode].name, LevelLabel(level),
                        Lang::Tr("Czekam na start gospodarza.", "Waiting for the host to start.") };
                }
            }
            return (!host || !address.empty()) && now - heard > 12000 ? (int)Timeout : -2;
        };
        int result = RaceUi::Run(r, room);
        if (host && result == 0 && !address.empty())
        {
            launching = true;
            sent = SDL_GetTicks() - 700;
            room.items = { cancel };
            result = RaceUi::Run(r, room);
        }
        if (result == Play)
        {
            out.mode = modes[mode].mode;
            out.host = host;
            out.internet = out.direct = true;
            out.level = level;
            return true;
        }
        RaceNet::SendToPeer(RaceNet::Msg_Leave);
        RaceNet::Close();
        if (result == Timeout) RaceUi::ShowMessage(r, title, { Lang::Tr("Sprawdź adres, kod i port UDP 47811.", "Check address, code and UDP port 47811.") });
        if (result == Left) RaceUi::ShowMessage(r, title, { Lang::Tr("Rywal opuścił pokój.", "Opponent left the room.") });
        return false;
    }

    bool InternetRace(SDL_Renderer* r, Race::Setup& out, bool host, Connection connection = Connection::Relay)
    {
        const std::string relay = connection == Connection::Relay ? RelayAddress() : "";
        const std::string title = Lang::Tr("Gra internetowa", "Internet game");
        if (connection == Connection::Relay && relay.empty())
        {
            RaceUi::ShowMessage(r, title, { Lang::Tr("Wpisz adres IPv4 serwera w race-relay.txt.", "Set the server IPv4 address in race-relay.txt.") });
            return false;
        }
        // Array indices are stable room protocol IDs, independent of the menu order.
        const RoomMode modes[] = {
            { Race::Mode::Network, Lang::Tr("Wyścig", "Race"), false },
            { Race::Mode::HotBomb, Lang::Tr("Gorąca bomba", "Hot bomb"), false },
            { Race::Mode::Tag, Lang::Tr("Berek", "Tag"), false },
            { Race::Mode::Crown, Lang::Tr("Złota korona", "Golden crown"), false },
            { Race::Mode::KingOfHill, Lang::Tr("Król wzgórza", "King of the hill"), true },
            { Race::Mode::TreasureHunt, Lang::Tr("Polowanie na skarby", "Treasure hunt"), true },
            { Race::Mode::SharedLoot, Lang::Tr("Wspólny łup", "Shared loot"), true },
            { Race::Mode::Survival, Lang::Tr("Przetrwanie", "Survival"), false },
            { Race::Mode::Coop, Lang::Tr("Kampania we dwoje", "Co-op campaign"), false },
            { Race::Mode::BossRush, Lang::Tr("Boss Rush we dwoje", "Co-op Boss Rush"), true },
            { Race::Mode::Duel, Lang::Tr("Pojedynek do 3 trafień", "Duel to 3 hits"), false },
            { Race::Mode::Battle, Lang::Tr("Bitwa na pistolety", "Pistol battle"), false }
        };
        int mode = 0, level = 0;
        if (host)
        {
            RaceUi::ListScreen picker;
            picker.title = Lang::Tr("Wybierz tryb", "Choose mode");
            for (const auto& entry : modes) picker.items.push_back(entry.name);
            mode = RaceUi::Run(r, picker);
            if (mode < 0) return false;
            level = modes[mode].mode == Race::Mode::BossRush ? Race::NextBossLevel(0) :
                modes[mode].fixedMap ? 1 : PickLevel(r, 1);
        }
        if (host && !level) return false;
        if (connection != Connection::Relay)
            return DirectRoom(r, out, host, connection, modes, sizeof(modes) / sizeof(modes[0]), mode, level);
        std::string code;
        if (!host && !PickCode(r, code)) return false;
        if (!RaceNet::Open(false))
        {
            RaceUi::ShowMessage(r, title, { Lang::Tr("Nie udało się uruchomić sieci.", "Could not start networking.") });
            return false;
        }
        RaceNet::SetPeer(relay);
        RaceUi::ListScreen room;
        const std::string cancel = Lang::Tr("Anuluj", "Cancel");
        room.title = title;
        room.items = { cancel };
        room.footer = { Lang::Tr("Łączenie z serwerem...", "Connecting to server...") };
        bool paired = false, starting = false;
        uint32_t heard = SDL_GetTicks(), sent = heard - 800;
        enum { Launched = 10, Timeout, Unavailable, Left };
        room.tick = [&](RaceUi::ListScreen& screen) -> int
        {
            const uint32_t now = SDL_GetTicks();
            if (now - sent >= 800)
            {
                sent = now;
                if (starting) RaceNet::SendToPeer(RaceNet::Msg_StartRoom);
                else if (host) RaceNet::SendToPeer(RaceNet::Msg_CreateRoom, { (uint8_t)level, (uint8_t)mode });
                else
                {
                    std::vector<uint8_t> request(code.begin(), code.end());
                    request.push_back(2); // supports multi-mode rooms
                    RaceNet::SendToPeer(RaceNet::Msg_JoinRoom, request);
                }
            }
            RaceNet::Message m;
            for (int i = 0; i < 32 && RaceNet::Receive(m); ++i)
            {
                if (m.from != relay) continue;
                if (m.type == RaceNet::Msg_RoomError) return Unavailable;
                if (m.type == RaceNet::Msg_Leave) return Left;
                if (m.type == RaceNet::Msg_RoomCode && host && !paired && m.payload.size() == 6)
                {
                    code.assign(m.payload.begin(), m.payload.end());
                    if (code.find_first_not_of("0123456789") != std::string::npos) return Unavailable;
                    screen.title = std::string(Lang::Tr("Kod pokoju", "Room code")) + "  " + code;
                    screen.footer = { modes[mode].name, LevelLabel(level), Lang::Tr("Podaj kod drugiemu graczowi.", "Share this code with the other player.") };
                    heard = now;
                }
                if ((m.type != RaceNet::Msg_Paired && m.type != RaceNet::Msg_Launch) ||
                    m.payload.size() != 2 || m.payload[0] < 1 || m.payload[0] > 14 ||
                    m.payload[1] >= sizeof(modes) / sizeof(modes[0])) continue;
                mode = m.payload[1];
                heard = now;
                level = m.payload[0];
                if (m.type == RaceNet::Msg_Launch) return Launched;
                if (!paired)
                {
                    paired = true;
                    screen.footer = { modes[mode].name, LevelLabel(level), host ? Lang::Tr("Rywal dołączył.", "Opponent joined.") :
                        Lang::Tr("Czekam na start gospodarza.", "Waiting for the host to start.") };
                    if (host) screen.items = { Lang::Tr("Rozpocznij grę", "Start game"), cancel };
                }
            }
            return now - heard > 8000 ? (int)Timeout : -2;
        };
        int result = RaceUi::Run(r, room);
        if (host && paired && result == 0)
        {
            starting = true;
            sent = SDL_GetTicks() - 800;
            room.items = { cancel };
            result = RaceUi::Run(r, room);
        }
        if (result == Launched)
        {
            out.mode = modes[mode].mode;
            out.host = host;
            out.internet = true;
            out.level = level;
            return true;
        }
        RaceNet::SendToPeer(RaceNet::Msg_Leave);
        RaceNet::Close();
        if (result == Timeout) RaceUi::ShowMessage(r, title, { Lang::Tr("Serwer nie odpowiada.", "Server not responding.") });
        if (result == Left) RaceUi::ShowMessage(r, title, { Lang::Tr("Rywal opuścił pokój.", "Opponent left the room.") });
        if (result == Unavailable) RaceUi::ShowMessage(r, title, { Lang::Tr("Pokój niedostępny lub pełny.", "Room unavailable or full.") });
        return false;
    }

    bool NetworkSetup(SDL_Renderer* r, Race::Setup& out)
    {
        RaceUi::ListScreen s;
        s.title = Lang::Tr("Internet lub LAN", "Internet or LAN");
        s.items = { Lang::Tr("Bądź gospodarzem", "Host on this device"),
                    Lang::Tr("Dołącz przez IPv4 i kod", "Join by IPv4 and code"),
                    Lang::Tr("LAN - dołącz kodem", "LAN - join by code"),
                    Lang::Tr("Serwer - utwórz pokój", "Relay - create room"),
                    Lang::Tr("Serwer - dołącz kodem", "Relay - join by code"),
                    Lang::Tr("LAN - utwórz wyścig", "LAN - create race"),
                    Lang::Tr("LAN - dołącz do wyścigu", "LAN - join race"),
                    Lang::Tr("Powrót", "Back") };
        for (;;)
        {
            int choice = RaceUi::Run(r, s);
            if (choice < 0 || choice == 7) return false;
            if (choice == 0 && InternetRace(r, out, true, Connection::Direct)) return true;
            if (choice == 1 && InternetRace(r, out, false, Connection::Direct)) return true;
            if (choice == 2 && InternetRace(r, out, false, Connection::Discover)) return true;
            if ((choice == 3 || choice == 4) && InternetRace(r, out, choice == 3)) return true;
            if (choice == 5 && HostNetworkRace(r, out)) return true;
            if (choice == 6 && JoinNetworkRace(r, out)) return true;
        }
    }
}

namespace RaceLobby
{
    bool Run(SDL_Renderer* pRenderer, Race::Setup& out)
    {
        RaceUi::ListScreen s;
        s.title = Lang::Tr("Tryb wieloosobowy", "Multiplayer");
        s.items = { Lang::Tr("Pojedynek VS (podzielony ekran)", "VS duel (split screen)"),
                    Lang::Tr("Bitwa lokalna (podzielony ekran)", "Local battle (split screen)"),
                    Lang::Tr("Polowanie na skarby (plansza testowa)", "Treasure hunt (test board)"),
                    Lang::Tr("Król wzgórza (plansza testowa)", "King of the hill (test board)"),
                    Lang::Tr("Przetrwanie (podzielony ekran)", "Survival (split screen)"),
                    Lang::Tr("Kampania we dwoje", "Co-op campaign"),
                    Lang::Tr("Boss Rush we dwoje", "Co-op Boss Rush"),
                    Lang::Tr("Gorąca bomba", "Hot bomb"),
                    Lang::Tr("Wspólny łup", "Shared loot"),
                    Lang::Tr("Berek", "Tag"),
                    Lang::Tr("Złota korona", "Golden crown"),
                    Lang::Tr("Wyścig (podzielony ekran)", "Split-screen race") };
#if !defined(__EMSCRIPTEN__) && !defined(RECLAW_LOWMEM)
        s.items.push_back(Lang::Tr("Internet lub LAN", "Internet or LAN"));
#endif
        s.items.push_back(Lang::Tr("Powrót", "Back"));
        const std::string controls = Platform::IsConsole()
            ? Lang::Tr("Gracz 1: strzał na padzie 1. Gracz 2: strzał na padzie 2.",
                       "Player 1: fire on controller 1. Player 2: fire on controller 2.")
            : Lang::Tr("Gracz 1: lewy Alt, mysz lub pad 1. Gracz 2: pad 2.",
                       "Player 1: Left Alt, mouse or controller 1. Player 2: controller 2.");
        const std::vector<std::string> help = {
            Lang::Tr("Pojedynek: kto pierwszy zdobędzie 3 rundy. Strzelaj przez ruchomą szczelinę.",
                     "Duel: first to 3 rounds wins. Time shots through the moving gap."),
            Lang::Tr("Bitwa: walcz na planszy, a odrodzisz się, póki masz życia.",
                     "Battle: fight on the level and respawn while you have lives."),
            Lang::Tr("Zbierz jak najwięcej skarbów w 90 sekund. Plansza testowa: La Roca.",
                     "Collect as much treasure as you can in 90 seconds. Test board: La Roca."),
            Lang::Tr("Utrzymaj kontrolę nad wzgórzem 30 sekund. Runda trwa maksymalnie 90 sekund.",
                     "Hold the hill for 30 seconds. The round lasts up to 90 seconds."),
            Lang::Tr("Wspólnie przechodzicie wybrany poziom. Każdy ma 2 dodatkowe życia; pierwszy bez żyć przegrywa.",
                     "Play the chosen level together. Each player has 2 extra lives; the first to run out loses."),
            Lang::Tr("Wybierzcie poziom startowy. Macie 3 wspólne odrodzenia na etap.", "Choose a starting level. Share 3 respawns per stage."),
            Lang::Tr("Pokonajcie kolejno bossów. Macie 3 wspólne odrodzenia na walkę.", "Beat the bosses in order. Share 3 respawns per fight."),
            Lang::Tr("Dotknij rywala, by oddać bombę. Po 30 s jej posiadacz przegrywa.", "Touch your rival to pass the bomb. The holder loses after 30 s."),
            Lang::Tr("Zbierzcie razem 20 skarbów w 90 sekund na La Roca.", "Collect 20 treasures together in 90 seconds on La Roca."),
            Lang::Tr("Dotknij rywala, aby został berkiem. Wygrywa dłuższa ucieczka w ciągu 60 s.", "Tag your rival. Most time spent escaping in 60 s wins."),
            Lang::Tr("Odbierz koronę dotykiem. Utrzymaj ją łącznie przez 20 s.", "Steal the crown by touch. Hold it for 20 s in total."),
            Lang::Tr("Kto pierwszy dotrze do końca poziomu, wygrywa.", "First to reach the end of the level wins.") };
        s.tick = [&help, &controls](RaceUi::ListScreen& screen)
        {
            screen.footer.clear();
            if (screen.selected >= 0 && screen.selected < (int)help.size())
                screen.footer.push_back(help[screen.selected]);
            if (screen.selected == 0) screen.footer.push_back(controls);
            return -2;
        };

        for (;;)
        {
            int choice = RaceUi::Run(pRenderer, s);
            int backIndex = (int)s.items.size() - 1;
            if (choice < 0 || choice == backIndex) return false;
            bool ok = false;
            if (choice == 0) ok = SplitScreenDuelSetup(pRenderer, out);
            else if (choice == 1) ok = SplitScreenBattleSetup(pRenderer, out);
            else if (choice == 2) ok = TreasureHuntSetup(out);
            else if (choice == 3) ok = KingOfHillSetup(out);
            else if (choice == 4) ok = SurvivalSetup(pRenderer, out);
            else if (choice == 5)
            {
                ok = SplitScreenSetup(pRenderer, out);
                if (ok) out.mode = Race::Mode::Coop;
            }
            else if (choice == 6)
            {
#ifdef __SWITCH__
                ConnectTwoControllers();
#endif
                out.mode = Race::Mode::BossRush;
                out.level = Race::NextBossLevel(0);
                out.host = true;
                ok = out.level > 0;
            }
            else if (choice == 7)
            {
                ok = SplitScreenSetup(pRenderer, out);
                if (ok) out.mode = Race::Mode::HotBomb;
            }
            else if (choice == 8)
            {
                ok = TreasureHuntSetup(out);
                if (ok) out.mode = Race::Mode::SharedLoot;
            }
            else if (choice >= 9 && choice <= 11)
            {
                ok = SplitScreenSetup(pRenderer, out);
                if (ok && choice != 11) out.mode = choice == 9 ? Race::Mode::Tag : Race::Mode::Crown;
            }
#if !defined(__EMSCRIPTEN__) && !defined(RECLAW_LOWMEM)
            else if (choice == 12) ok = NetworkSetup(pRenderer, out);
#endif
            if (ok) return true;
        }
    }
}
