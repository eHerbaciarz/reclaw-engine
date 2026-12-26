#include "Race.h"

#include <cmath>
#include <map>
#include <vector>

#include <tinyxml.h>

#include "RaceNet.h"
#include "RaceUi.h"

#include "../GameApp/BaseGameApp.h"
#include "../GameApp/BaseGameLogic.h"
#include "../Actor/Actor.h"
#include "../Actor/ActorTemplates.h"
#include "../Actor/Components/PositionComponent.h"
#include "../Actor/Components/RenderComponent.h"
#include "../Actor/Components/ControllableComponent.h"
#include "../Actor/Components/ControllerComponents/AmmoComponent.h"
#include "../Actor/Components/ControllerComponents/HealthComponent.h"
#include "../Actor/Components/ControllerComponents/LifeComponent.h"
#include "../Actor/Components/ControllerComponents/ScoreComponent.h"
#include "../Events/EventMgr.h"
#include "../Events/Events.h"
#include "../Scene/SceneNodes.h"
#include "../UserInterface/HumanView.h"
#include "../UserInterface/Lang.h"

namespace
{
    enum class Phase
    {
        Idle,
        WaitingPeer,    // network: level loaded, waiting for the other console
        Countdown,
        Running,
        RoundBreak,     // duel: short pause between rounds
        Finished,       // someone won (or the opponent left)
        Done,           // results shown, going back to the menu
    };

    const int kCountdownMs = 3000;
    const uint32_t kTreasureHuntDurationMs = 90000;
    const uint32_t kKingOfHillDurationMs = 90000;
    const uint32_t kKingOfHillTargetMs = 30000;
    const uint32_t kNoTime = 0xffffffff;
    const SDL_Color kWhite = { 255, 255, 255, 255 };
    const SDL_Color kGold = { 246, 205, 86, 255 };

    Race::Setup g_Setup;
    bool g_Active = false;
    Phase g_Phase = Phase::Idle;
    uint32_t g_Players[2] = { 0, 0 };
    uint32_t g_Ghost = 0;
    std::map<uint32_t, Point> g_Spawns;

    int g_CountdownMs = 0;
    uint32_t g_RaceMs = 0;
    uint32_t g_FinishMs[2] = { kNoTime, kNoTime };
    int g_Winner = -1;                 // 0 / 1 (network: 0 = this console)
    std::string g_EndReason;           // opponent left / connection lost
    int g_FinishedForMs = 0;
    int g_GoShownMs = 0;

    // network
    bool g_PeerReady = false;
    uint32_t g_LastPeerPacket = 0;
    int g_SendTimerMs = 0;
    int g_GoResendMs = 0;

    struct DuelBullet
    {
        DuelBullet(int player, double px, double py, int dir)
            : shooter(player), x(px), y(py), direction(dir), passedWall(false) { }
        int shooter;
        double x;
        double y;
        int direction;
        bool passedWall;
    };

    struct DuelSpark
    {
        DuelSpark(double px, double py, int duration)
            : x(px), y(py), leftMs(duration) { }
        double x;
        double y;
        int leftMs;
    };

    std::vector<DuelBullet> g_DuelBullets;
    std::vector<DuelSpark> g_DuelSparks;
    int g_DuelScore[2] = { 0, 0 };
    int g_DuelHealth[2] = { 3, 3 };
    int g_DuelRoundWinner = -1;
    int g_DuelRoundBreakMs = 0;
    uint32_t g_DuelTimeMs = 0;
    uint32_t g_DuelLastShotMs[2] = { 0, 0 };
    bool g_DuelHasShot[2] = { false, false };
    double g_DuelWallX = 0.0;
    double g_DuelBaseY = 0.0;
    double g_DuelGapY = 0.0;
    Point g_HillCenter;
    uint32_t g_HillControlMs[2] = { 0, 0 };

    shared_ptr<ClawControllableComponent> GetControl(uint32_t actorId)
    {
        StrongActorPtr p = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(actorId));
        return p ? MakeStrongPtr(p->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)) : nullptr;
    }

    void FreezePlayers(bool frozen)
    {
        for (uint32_t id : g_Players)
        {
            if (auto pControl = GetControl(id)) pControl->SetFrozen(frozen);
        }
    }

    bool IsLocalSplitMode()
    {
        return g_Setup.mode == Race::Mode::SplitScreen || g_Setup.mode == Race::Mode::Duel ||
               g_Setup.mode == Race::Mode::Battle || g_Setup.mode == Race::Mode::TreasureHunt ||
               g_Setup.mode == Race::Mode::KingOfHill || g_Setup.mode == Race::Mode::Survival;
    }

    void DuelHitPlayer(int player)
    {
        if (player < 0 || player > 1 || g_Phase != Phase::Running) return;
        g_DuelHealth[player] = std::max(0, g_DuelHealth[player] - 1);
        StrongActorPtr p = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(g_Players[player]));
        if (p && p->GetPositionComponent())
        {
            Point pos = p->GetPositionComponent()->GetPosition();
            g_DuelSparks.push_back(DuelSpark(pos.x, pos.y - 20, 260));
        }
        if (g_DuelHealth[player] == 0)
        {
            g_DuelRoundWinner = 1 - player;
            ++g_DuelScore[g_DuelRoundWinner];
            g_DuelRoundBreakMs = 1600;
            g_DuelBullets.clear();
            g_Phase = Phase::RoundBreak;
            FreezePlayers(true);
        }
    }

    void UpdateDuel(BaseGameLogic* pLogic, uint32_t msDiff)
    {
        if (g_Phase == Phase::Finished || g_Phase == Phase::Done || g_Phase == Phase::Idle) return;
        g_DuelTimeMs += msDiff;

        StrongActorPtr players[2] = {
            MakeStrongPtr(pLogic->VGetActor(g_Players[0])),
            MakeStrongPtr(pLogic->VGetActor(g_Players[1]))
        };
        if (!players[0] || !players[1] || !players[0]->GetPositionComponent() || !players[1]->GetPositionComponent()) return;
        const Point p0 = players[0]->GetPositionComponent()->GetPosition();
        const Point p1 = players[1]->GetPositionComponent()->GetPosition();
        for (int i = 0; i < 2; ++i)
        {
            shared_ptr<AmmoComponent> pAmmo =
                MakeStrongPtr(players[i]->GetComponent<AmmoComponent>(AmmoComponent::g_Name));
            if (pAmmo)
            {
                if (pAmmo->GetActiveAmmoType() != AmmoType_Pistol) pAmmo->SetActiveAmmo(AmmoType_Pistol);
                if (pAmmo->GetRemainingAmmo(AmmoType_Pistol) < 50) pAmmo->SetAmmo(AmmoType_Pistol, 99);
            }
        }
        g_DuelWallX = (p0.x + p1.x) * 0.5;
        g_DuelBaseY = (p0.y + p1.y) * 0.5 - 20.0;
        g_DuelGapY = g_DuelBaseY + std::sin(g_DuelTimeMs * 0.0018) * 80.0;

        for (auto it = g_DuelSparks.begin(); it != g_DuelSparks.end();)
        {
            it->leftMs -= (int)msDiff;
            if (it->leftMs <= 0) it = g_DuelSparks.erase(it);
            else ++it;
        }

        if (g_Phase != Phase::Running) return;
        for (auto it = g_DuelBullets.begin(); it != g_DuelBullets.end();)
        {
            const double oldX = it->x;
            it->x += it->direction * (0.62 * msDiff);
            if (!it->passedWall &&
                ((it->direction > 0 && oldX <= g_DuelWallX && it->x >= g_DuelWallX) ||
                 (it->direction < 0 && oldX >= g_DuelWallX && it->x <= g_DuelWallX)))
            {
                if (std::abs(it->y - g_DuelGapY) <= 22.0)
                {
                    it->passedWall = true;
                    g_DuelSparks.push_back(DuelSpark(g_DuelWallX, it->y, 180));
                }
                else
                {
                    g_DuelSparks.push_back(DuelSpark(g_DuelWallX, it->y, 280));
                    it = g_DuelBullets.erase(it);
                    continue;
                }
            }

            const int target = 1 - it->shooter;
            const double targetX = players[target]->GetPositionComponent()->GetPosition().x;
            const bool hit = it->passedWall &&
                (it->direction > 0 ? it->x >= targetX - 36.0 : it->x <= targetX + 36.0);
            if (hit)
            {
                it = g_DuelBullets.erase(it);
                DuelHitPlayer(target);
                if (g_Phase != Phase::Running) break;
                continue;
            }
            if (std::abs(it->x - g_DuelWallX) > 800.0)
            {
                it = g_DuelBullets.erase(it);
                continue;
            }
            ++it;
        }
    }

    std::string FormatTime(uint32_t ms)
    {
        if (ms == kNoTime) return "-";
        char buf[32];
        snprintf(buf, sizeof(buf), "%u:%02u.%u", ms / 60000, (ms / 1000) % 60, (ms / 100) % 10);
        return buf;
    }

    std::string PlayerName(int index)
    {
        if (g_Setup.mode == Race::Mode::Network)
        {
            return index == 0 ? Lang::Tr("Ty", "You") : Lang::Tr("Rywal", "Opponent");
        }
        return index == 0 ? Lang::Tr("Gracz 1", "Player 1") : Lang::Tr("Gracz 2", "Player 2");
    }

    uint32_t PlayerScore(int index)
    {
        if (index < 0 || index > 1 || g_Players[index] == 0) return 0;
        StrongActorPtr p = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(g_Players[index]));
        if (!p) return 0;
        shared_ptr<ScoreComponent> pScore = MakeStrongPtr(p->GetComponent<ScoreComponent>(ScoreComponent::g_Name));
        return pScore ? pScore->GetScore() : 0;
    }

    std::string TreasureScoreLine()
    {
        return PlayerName(0) + " " + std::to_string(PlayerScore(0)) + " : " +
               std::to_string(PlayerScore(1)) + " " + PlayerName(1);
    }

    int TreasureHuntWinner()
    {
        const uint32_t score0 = PlayerScore(0);
        const uint32_t score1 = PlayerScore(1);
        if (score0 == score1) return -1;
        return score0 > score1 ? 0 : 1;
    }

    bool IsInsideHill(const Point& position)
    {
        return std::abs(position.x - g_HillCenter.x) <= 70 &&
               std::abs(position.y - g_HillCenter.y) <= 80;
    }

    int KingOfHillWinner()
    {
        if (g_HillControlMs[0] == g_HillControlMs[1]) return -1;
        return g_HillControlMs[0] > g_HillControlMs[1] ? 0 : 1;
    }

    std::string KingOfHillScoreLine()
    {
        return PlayerName(0) + " " + FormatTime(g_HillControlMs[0]) + " : " +
               FormatTime(g_HillControlMs[1]) + " " + PlayerName(1);
    }

    // Test board: Level 1 (La Roca) plus a compact, three-height treasure
    // route around the starting platform. Pickups are static so the layout is
    // repeatable and both players can race for the same items.
    void AddTreasureHuntTestBoard(const Point& spawn)
    {
        struct TestTreasure
        {
            int x;
            int y;
            PickupType type;
        };

        const TestTreasure treasures[] = {
            { -160, -68, PickupType_Treasure_Coins },
            {  -80, -68, PickupType_Treasure_Coins },
            {    0, -68, PickupType_Treasure_Coins },
            {   80, -68, PickupType_Treasure_Coins },
            {  160, -68, PickupType_Treasure_Coins },
            { -120, -124, PickupType_Treasure_Goldbars },
            {  -40, -124, PickupType_Treasure_Goldbars },
            {   40, -124, PickupType_Treasure_Goldbars },
            {  120, -124, PickupType_Treasure_Goldbars },
            {  -80, -180, PickupType_Treasure_Rings_Red },
            {    0, -180, PickupType_Treasure_Rings_Green },
            {   80, -180, PickupType_Treasure_Rings_Blue },
        };

        for (const TestTreasure& treasure : treasures)
        {
            if (!ActorTemplates::CreateActorPickup(treasure.type,
                    spawn + Point(treasure.x, treasure.y), true))
            {
                LOG_ERROR("Treasure hunt test board: could not create a treasure pickup");
            }
        }
    }

    // A copy of Claw's creation XML with a different name; for the ghost only
    // the position and the picture are kept.
    StrongActorPtr CreateFromClaw(BaseGameLogic* pLogic, const std::string& name, bool ghost)
    {
        StrongActorPtr pClaw = pLogic->GetClawActor();
        if (!pClaw || !pClaw->GetCreationXml()) return nullptr;
        TiXmlDocument doc;
        doc.Parse(pClaw->GetCreationXml()->c_str());
        TiXmlElement* pRoot = doc.RootElement();
        if (!pRoot) return nullptr;
        pRoot->SetAttribute("Type", name.c_str());
        if (ghost)
        {
            TiXmlElement* pChild = pRoot->FirstChildElement();
            while (pChild)
            {
                TiXmlElement* pNext = pChild->NextSiblingElement();
                std::string value = pChild->Value();
                if (value != "PositionComponent" && value != "ActorRenderComponent")
                {
                    pRoot->RemoveChild(pChild);
                }
                pChild = pNext;
            }
        }
        StrongActorPtr pActor = pLogic->VCreateActor(pRoot, NULL);
        if (pActor)
        {
            IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_New_Actor(pActor->GetGUID())));
        }
        return pActor;
    }

    void SetStartingStats(uint32_t actorId)
    {
        IEventMgr* pEventMgr = IEventMgr::Get();
        pEventMgr->VQueueEvent(IEventDataPtr(new EventData_Modify_Player_Stat(actorId, PlayerStat_Score, 0, false)));
        pEventMgr->VQueueEvent(IEventDataPtr(new EventData_Modify_Player_Stat(actorId, PlayerStat_Health, 100, false)));
        pEventMgr->VQueueEvent(IEventDataPtr(new EventData_Modify_Player_Stat(actorId, PlayerStat_Lives,
            (g_Setup.mode == Race::Mode::Battle || g_Setup.mode == Race::Mode::Survival) ? 2 : 9, false)));
        pEventMgr->VQueueEvent(IEventDataPtr(new EventData_Modify_Player_Stat(actorId, PlayerStat_Bullets,
            g_Setup.mode == Race::Mode::Duel ? 99 : 10, false)));
        pEventMgr->VQueueEvent(IEventDataPtr(new EventData_Modify_Player_Stat(actorId, PlayerStat_Magic, 5, false)));
        pEventMgr->VQueueEvent(IEventDataPtr(new EventData_Modify_Player_Stat(actorId, PlayerStat_Dynamite, 3, false)));
    }

    void StartCountdown()
    {
        g_Phase = Phase::Countdown;
        g_CountdownMs = kCountdownMs;
        g_RaceMs = 0;
        LOG("Race: countdown");
    }

    void Finish(int winner, const std::string& reason)
    {
        if (g_Phase == Phase::Finished || g_Phase == Phase::Done) return;
        g_Phase = Phase::Finished;
        g_Winner = winner;
        g_EndReason = reason;
        g_FinishedForMs = 0;
        FreezePlayers(true);
        LOG("Race: finished, winner " + std::to_string(winner) + " " + reason);
    }

    // ---------------------------------------------------------------- network
    void SendState(BaseGameLogic* pLogic)
    {
        StrongActorPtr pClaw = MakeStrongPtr(pLogic->VGetActor(g_Players[0]));
        if (!pClaw) return;
        shared_ptr<ActorRenderComponent> pRender =
            MakeStrongPtr(pClaw->GetComponent<ActorRenderComponent>(ActorRenderComponent::g_Name));
        if (!pRender) return;
        Point pos = pClaw->GetPositionComponent()->GetPosition();
        std::vector<uint8_t> p;
        RaceNet::PutF32(p, (float)pos.x);
        RaceNet::PutF32(p, (float)pos.y);
        RaceNet::PutStr(p, pRender->GetCurrentImageName());
        p.push_back((uint8_t)((pRender->IsMirrored() ? 1 : 0) | (pRender->IsVisible() ? 2 : 0)));
        RaceNet::PutU32(p, g_RaceMs);
        RaceNet::SendToPeer(RaceNet::Msg_State, p);
    }

    void ApplyGhostState(BaseGameLogic* pLogic, const std::vector<uint8_t>& payload)
    {
        StrongActorPtr pGhost = MakeStrongPtr(pLogic->VGetActor(g_Ghost));
        if (!pGhost) return;
        size_t pos = 0;
        float x = 0, y = 0;
        std::string image;
        if (!RaceNet::GetF32(payload, pos, x) || !RaceNet::GetF32(payload, pos, y) ||
            !RaceNet::GetStr(payload, pos, image) || pos >= payload.size())
        {
            return;
        }
        uint8_t flags = payload[pos];
        shared_ptr<ActorRenderComponent> pRender =
            MakeStrongPtr(pGhost->GetComponent<ActorRenderComponent>(ActorRenderComponent::g_Name));
        if (pRender)
        {
            if (!image.empty()) pRender->SetImage(image);
            pRender->SetMirrored((flags & 1) != 0);
            pRender->SetVisible((flags & 2) != 0);
        }
        Point p(x, y);
        pGhost->GetPositionComponent()->SetPosition(p);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Move_Actor(g_Ghost, p)));
    }

    void UpdateNetwork(BaseGameLogic* pLogic, uint32_t msDiff)
    {
        RaceNet::Message m;
        while (RaceNet::Receive(m))
        {
            g_LastPeerPacket = SDL_GetTicks();
            switch (m.type)
            {
                case RaceNet::Msg_Ready:
                    g_PeerReady = true;
                    // The joiner missed GO: send it again.
                    if (g_Setup.host && g_Phase != Phase::WaitingPeer)
                    {
                        RaceNet::SendToPeer(RaceNet::Msg_Go);
                    }
                    break;
                case RaceNet::Msg_Go:
                    if (!g_Setup.host && g_Phase == Phase::WaitingPeer) StartCountdown();
                    break;
                case RaceNet::Msg_State:
                    ApplyGhostState(pLogic, m.payload);
                    break;
                case RaceNet::Msg_Finish:
                {
                    size_t pos = 0;
                    uint32_t time = 0;
                    RaceNet::GetU32(m.payload, pos, time);
                    if (g_FinishMs[1] == kNoTime) g_FinishMs[1] = time;
                    if (g_Phase == Phase::Running || g_Phase == Phase::Countdown) Finish(1, "");
                    break;
                }
                case RaceNet::Msg_Leave:
                    if (g_Phase != Phase::Finished && g_Phase != Phase::Done)
                    {
                        Finish(0, Lang::Tr("Rywal opuścił wyścig.", "The opponent left the race."));
                    }
                    break;
                default:
                    break;
            }
        }

        g_SendTimerMs += msDiff;
        if (g_Phase == Phase::WaitingPeer)
        {
            if (g_SendTimerMs >= 300)
            {
                g_SendTimerMs = 0;
                RaceNet::SendToPeer(RaceNet::Msg_Ready);
            }
            if (g_Setup.host && g_PeerReady)
            {
                RaceNet::SendToPeer(RaceNet::Msg_Go);
                g_GoResendMs = 1000;
                StartCountdown();
            }
        }
        else if (g_Phase == Phase::Countdown || g_Phase == Phase::Running)
        {
            if (g_GoResendMs > 0) g_GoResendMs -= (int)msDiff;
            if (g_SendTimerMs >= 50)
            {
                g_SendTimerMs = 0;
                SendState(pLogic);
                // GO is repeated for a while in case the first one got lost.
                if (g_Setup.host && g_GoResendMs > 0) RaceNet::SendToPeer(RaceNet::Msg_Go);
            }
        }
        else if (g_Phase == Phase::Finished)
        {
            // Repeat our finish so the other side surely hears it.
            if (g_Winner == 0 && g_SendTimerMs >= 250)
            {
                g_SendTimerMs = 0;
                std::vector<uint8_t> p;
                RaceNet::PutU32(p, g_FinishMs[0]);
                RaceNet::SendToPeer(RaceNet::Msg_Finish, p);
            }
        }

        if (g_Phase != Phase::Finished && g_Phase != Phase::Done && g_LastPeerPacket != 0 &&
            SDL_GetTicks() - g_LastPeerPacket > 8000)
        {
            Finish(-1, Lang::Tr("Utracono połączenie z rywalem.", "Lost connection to the opponent."));
        }
    }

    void ShowResultsAndLeave()
    {
        std::vector<std::string> lines;
        if (!g_EndReason.empty()) lines.push_back(g_EndReason);
        if (g_Setup.mode == Race::Mode::Duel)
        {
            lines.push_back(PlayerName(0) + " " + std::to_string(g_DuelScore[0]) + " : " +
                            std::to_string(g_DuelScore[1]) + " " + PlayerName(1));
            lines.push_back(Lang::Tr("Do trzech wygranych rund", "First to three rounds wins"));
        }
        else if (g_Setup.mode == Race::Mode::Battle)
        {
            lines.push_back(Lang::Tr("Walka do ostatniego życia", "Fight until the last life"));
        }
        else if (g_Setup.mode == Race::Mode::TreasureHunt)
        {
            lines.push_back(TreasureScoreLine());
            lines.push_back(Lang::Tr("Polowanie trwało 90 sekund", "Treasure hunt lasted 90 seconds"));
        }
        else if (g_Setup.mode == Race::Mode::KingOfHill)
        {
            lines.push_back(KingOfHillScoreLine());
            lines.push_back(Lang::Tr("Cel: 30 sekund kontroli", "Goal: 30 seconds of control"));
        }
        else if (g_Setup.mode == Race::Mode::Survival)
        {
            lines.push_back(Lang::Tr("Przetrwanie do utraty ostatniego życia", "Survive until the last life is lost"));
        }
        else
        {
            for (int i = 0; i < 2; ++i)
            {
                lines.push_back(PlayerName(i) + ": " + FormatTime(g_FinishMs[i]));
            }
        }
        std::string title;
        if (g_Winner < 0)
            title = (g_Setup.mode == Race::Mode::TreasureHunt || g_Setup.mode == Race::Mode::KingOfHill)
                ? Lang::Tr("Remis!", "Tie!")
                : Lang::Tr("Koniec wyścigu", "Race over");
        else if (g_Setup.mode == Race::Mode::Network) title = g_Winner == 0 ? Lang::Tr("Wygrałeś!", "You win!") : Lang::Tr("Przegrałeś!", "You lose!");
        else title = PlayerName(g_Winner) + Lang::Tr(" wygrywa!", " wins!");

        RaceUi::ShowMessage(g_pApp->GetRenderer(), title, lines);
        g_Phase = Phase::Done;
        IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Enter_Menu()));
    }
}

namespace Race
{
    void Configure(const Setup& setup)
    {
        End();
        g_Setup = setup;
        g_Active = setup.mode != Mode::None;
        LOG("Race configured: mode " + std::to_string((int)setup.mode) + ", level " + std::to_string(setup.level));
    }

    void End()
    {
        if (g_Active && g_Setup.mode == Mode::Network)
        {
            for (int i = 0; i < 3; ++i) RaceNet::SendToPeer(RaceNet::Msg_Leave);
            RaceNet::Close();
        }
        if (g_Active)
        {
            if (HumanView* pView = g_pApp->GetHumanView()) pView->DisableSplitScreen();
            RaceUi::FreeTextCache();
        }
        g_Active = false;
        g_Setup = Setup();
        g_Phase = Phase::Idle;
        g_Players[0] = g_Players[1] = 0;
        g_Ghost = 0;
        g_Spawns.clear();
        g_FinishMs[0] = g_FinishMs[1] = kNoTime;
        g_Winner = -1;
        g_EndReason.clear();
        g_PeerReady = false;
        g_LastPeerPacket = 0;
        g_SendTimerMs = 0;
        g_GoResendMs = 0;
        g_GoShownMs = 0;
        g_DuelBullets.clear();
        g_DuelSparks.clear();
        g_DuelScore[0] = g_DuelScore[1] = 0;
        g_DuelHealth[0] = g_DuelHealth[1] = 3;
        g_DuelRoundWinner = -1;
        g_DuelRoundBreakMs = 0;
        g_DuelTimeMs = 0;
        g_DuelLastShotMs[0] = g_DuelLastShotMs[1] = 0;
        g_DuelHasShot[0] = g_DuelHasShot[1] = false;
        g_DuelWallX = g_DuelBaseY = g_DuelGapY = 0.0;
        g_HillCenter = Point();
        g_HillControlMs[0] = g_HillControlMs[1] = 0;
    }

    bool IsActive() { return g_Active; }
    bool IsSplit() { return g_Active && IsLocalSplitMode(); }
    bool IsDuel() { return g_Active && g_Setup.mode == Mode::Duel; }
    bool IsBattle() { return g_Active && g_Setup.mode == Mode::Battle; }
    bool IsNetwork() { return g_Active && g_Setup.mode == Mode::Network; }
    bool IsTreasureHunt() { return g_Active && g_Setup.mode == Mode::TreasureHunt; }
    bool IsKingOfHill() { return g_Active && g_Setup.mode == Mode::KingOfHill; }
    bool IsSurvival() { return g_Active && g_Setup.mode == Mode::Survival; }
    const Setup& GetSetup() { return g_Setup; }

    void OnPlayerFired(uint32_t actorId, const Point& position, bool left)
    {
        if (!IsDuel() || g_Phase != Phase::Running) return;
        const int shooter = PlayerIndexOf(actorId);
        if (shooter < 0) return;
        if (g_DuelHasShot[shooter] && g_DuelTimeMs - g_DuelLastShotMs[shooter] < 480) return;
        g_DuelHasShot[shooter] = true;
        g_DuelLastShotMs[shooter] = g_DuelTimeMs;
        g_DuelBullets.push_back(DuelBullet(shooter, position.x, position.y, left ? -1 : 1));
    }

    bool OnBattlePlayerDied(uint32_t actorId, int remainingLives)
    {
        if (!IsBattle() || remainingLives >= 0) return false;
        const int player = PlayerIndexOf(actorId);
        if (player < 0) return false;
        Finish(1 - player, "");
        return true;
    }

    bool OnSurvivalPlayerDied(uint32_t actorId, int remainingLives)
    {
        if (!IsSurvival() || remainingLives >= 0) return false;
        const int player = PlayerIndexOf(actorId);
        if (player < 0) return false;
        Finish(1 - player, "");
        return true;
    }

    void ConfigureDuelPlayer(uint32_t actorId, bool facingLeft)
    {
        StrongActorPtr p = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(actorId));
        if (!p) return;
        shared_ptr<AmmoComponent> pAmmo = MakeStrongPtr(p->GetComponent<AmmoComponent>(AmmoComponent::g_Name));
        if (pAmmo)
        {
            pAmmo->SetActiveAmmo(AmmoType_Pistol);
            pAmmo->SetAmmo(AmmoType_Pistol, 99);
        }
        shared_ptr<ClawControllableComponent> pControl =
            MakeStrongPtr(p->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name));
        if (pControl) pControl->VOnDirectionChange(facingLeft ? Direction_Left : Direction_Right);
        shared_ptr<HealthComponent> pHealth = MakeStrongPtr(p->GetComponent<HealthComponent>(HealthComponent::g_Name));
        if (pHealth) pHealth->SetInvulnerable(true);
    }

    void ConfigureBattlePlayer(uint32_t actorId, bool facingLeft)
    {
        StrongActorPtr p = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(actorId));
        if (!p) return;
        shared_ptr<ClawControllableComponent> pControl =
            MakeStrongPtr(p->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name));
        if (pControl) pControl->VOnDirectionChange(facingLeft ? Direction_Left : Direction_Right);
        shared_ptr<HealthComponent> pHealth = MakeStrongPtr(p->GetComponent<HealthComponent>(HealthComponent::g_Name));
        if (pHealth) pHealth->SetInvulnerable(false);
    }

    void OnLevelLoaded(BaseGameLogic* pLogic)
    {
        if (!g_Active) return;
        StrongActorPtr pClaw = pLogic->GetClawActor();
        if (!pClaw)
        {
            LOG_ERROR("Race: no Captain in the level");
            return;
        }
        g_Players[0] = pClaw->GetGUID();
        Point spawn = pClaw->GetPositionComponent()->GetPosition();
        SetStartingStats(g_Players[0]);

        if (IsLocalSplitMode())
        {
            if (IsKingOfHill()) g_HillCenter = spawn + Point(80, 0);
            StrongActorPtr p2 = CreateFromClaw(pLogic, "Claw2", false);
            if (p2)
            {
                g_Players[1] = p2->GetGUID();
                SetStartingStats(g_Players[1]);
                Point p2Spawn = spawn + ((IsDuel() || IsBattle() || IsTreasureHunt() || IsKingOfHill() || IsSurvival())
                    ? Point(160, 0) : Point(-30, 0));
                IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Teleport_Actor(g_Players[1], p2Spawn)));
                shared_ptr<ActorRenderComponent> pRender =
                    MakeStrongPtr(p2->GetComponent<ActorRenderComponent>(ActorRenderComponent::g_Name));
                if (pRender) pRender->SetColorMod(SDL_Color{ 165, 195, 255, 255 });
                if (IsDuel())
                {
                    ConfigureDuelPlayer(g_Players[0], false);
                    ConfigureDuelPlayer(g_Players[1], true);
                }
                else if (IsBattle())
                {
                    ConfigureBattlePlayer(g_Players[0], false);
                    ConfigureBattlePlayer(g_Players[1], true);
                }
                else if (IsSurvival())
                {
                    ConfigureBattlePlayer(g_Players[0], false);
                    ConfigureBattlePlayer(g_Players[1], true);
                }
                if (HumanView* pView = g_pApp->GetHumanView()) pView->EnableSplitScreen(g_Players[1]);
                g_Spawns[g_Players[1]] = p2Spawn;
            }
            else
            {
                LOG_ERROR("Race: could not create player 2");
            }
            StartCountdown();
        }
        else
        {
            StrongActorPtr pGhost = CreateFromClaw(pLogic, "ClawGhost", true);
            if (pGhost)
            {
                g_Ghost = pGhost->GetGUID();
                shared_ptr<ActorRenderComponent> pRender =
                    MakeStrongPtr(pGhost->GetComponent<ActorRenderComponent>(ActorRenderComponent::g_Name));
                if (pRender)
                {
                    pRender->SetAlpha(150);
                    pRender->SetColorMod(SDL_Color{ 180, 220, 255, 255 });
                }
            }
            g_Phase = Phase::WaitingPeer;
            g_LastPeerPacket = SDL_GetTicks();
        }
        g_Spawns[g_Players[0]] = spawn;
        if (IsTreasureHunt()) AddTreasureHuntTestBoard(spawn);
        FreezePlayers(true);
    }

    void Update(BaseGameLogic* pLogic, uint32_t msDiff)
    {
        if (!g_Active) return;
        if (g_Setup.mode == Mode::Network) UpdateNetwork(pLogic, msDiff);
        if (IsDuel()) UpdateDuel(pLogic, msDiff);

        switch (g_Phase)
        {
            case Phase::Countdown:
                // Keep everyone still (respawns or boss scripts may unfreeze).
                FreezePlayers(true);
                g_CountdownMs -= (int)msDiff;
                if (g_CountdownMs <= 0)
                {
                    g_Phase = Phase::Running;
                    g_GoShownMs = 800;
                    FreezePlayers(false);
                    LOG("Race: start");
                }
                break;
            case Phase::Running:
                g_RaceMs += msDiff;
                if (g_GoShownMs > 0) g_GoShownMs -= (int)msDiff;
                if (IsTreasureHunt() && g_RaceMs >= kTreasureHuntDurationMs)
                {
                    const int winner = TreasureHuntWinner();
                    Finish(winner, winner < 0 ? Lang::Tr("Remis!", "Tie!") : "");
                }
                if (IsKingOfHill())
                {
                    bool inHill[2] = { false, false };
                    for (int player = 0; player < 2; ++player)
                    {
                        StrongActorPtr p = MakeStrongPtr(pLogic->VGetActor(g_Players[player]));
                        inHill[player] = p && p->GetPositionComponent() &&
                                         IsInsideHill(p->GetPositionComponent()->GetPosition());
                    }
                    if (inHill[0] != inHill[1])
                    {
                        const int controller = inHill[0] ? 0 : 1;
                        g_HillControlMs[controller] += msDiff;
                        if (g_HillControlMs[controller] >= kKingOfHillTargetMs)
                        {
                            g_HillControlMs[controller] = kKingOfHillTargetMs;
                            Finish(controller, "");
                        }
                    }
                    if (g_Phase == Phase::Running && g_RaceMs >= kKingOfHillDurationMs)
                    {
                        const int winner = KingOfHillWinner();
                        Finish(winner, winner < 0 ? Lang::Tr("Remis!", "Tie!") : "");
                    }
                }
                break;
            case Phase::RoundBreak:
                g_DuelRoundBreakMs -= (int)msDiff;
                if (g_DuelRoundBreakMs <= 0)
                {
                    if (g_DuelScore[0] >= 3 || g_DuelScore[1] >= 3)
                    {
                        Finish(g_DuelScore[0] >= 3 ? 0 : 1, "");
                    }
                    else
                    {
                        g_DuelHealth[0] = g_DuelHealth[1] = 3;
                        g_DuelRoundWinner = -1;
                        g_DuelBullets.clear();
                        StartCountdown();
                        g_CountdownMs = 1500;
                    }
                }
                break;
            case Phase::Finished:
                g_FinishedForMs += (int)msDiff;
                if (g_FinishedForMs >= 2000)
                {
                    ShowResultsAndLeave();
                }
                break;
            default:
                break;
        }
    }

    uint32_t GetPlayerActor(int index)
    {
        return (index >= 0 && index < 2) ? g_Players[index] : 0;
    }

    uint32_t GetGhostActor()
    {
        return g_Active ? g_Ghost : 0;
    }

    int PlayerIndexOf(uint32_t actorId)
    {
        if (!g_Active || actorId == 0) return -1;
        if (actorId == g_Players[0]) return 0;
        if (actorId == g_Players[1]) return 1;
        return -1;
    }

    void SetSpawn(uint32_t actorId, const Point& position)
    {
        g_Spawns[actorId] = position;
    }

    bool GetSpawn(uint32_t actorId, Point& position)
    {
        auto it = g_Spawns.find(actorId);
        if (it == g_Spawns.end()) return false;
        position = it->second;
        return true;
    }

    bool OnPlayerFinished(uint32_t actorId)
    {
        if (!g_Active) return false;
        if (IsDuel() || IsBattle() || IsTreasureHunt() || IsKingOfHill() || IsSurvival()) return true;
        int index = PlayerIndexOf(actorId);
        if (index < 0) return true;
        if (g_Phase != Phase::Running) return true;
        g_FinishMs[index] = g_RaceMs;
        Finish(index, "");
        if (g_Setup.mode == Mode::Network)
        {
            std::vector<uint8_t> p;
            RaceNet::PutU32(p, g_RaceMs);
            RaceNet::SendToPeer(RaceNet::Msg_Finish, p);
        }
        return true;
    }

    bool IsOver()
    {
        return g_Phase == Phase::Finished || g_Phase == Phase::Done;
    }

    void RenderOverlay(SDL_Renderer* r, int viewIndex, const SDL_Rect& viewport)
    {
        if (!g_Active || g_Phase == Phase::Idle) return;
        const int w = viewport.w, h = viewport.h;
        const int cx = w / 2;

        if (IsDuel())
        {
            SDL_BlendMode oldBlend = SDL_BLENDMODE_NONE;
            SDL_GetRenderDrawBlendMode(r, &oldBlend);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            auto fill = [r](const SDL_Rect& rect, SDL_Color color)
            {
                SDL_SetRenderDrawColor(r, color.r, color.g, color.b, color.a);
                SDL_RenderFillRect(r, &rect);
            };
            auto line = [r](int x1, int y1, int x2, int y2, SDL_Color color)
            {
                SDL_SetRenderDrawColor(r, color.r, color.g, color.b, color.a);
                SDL_RenderDrawLine(r, x1, y1, x2, y2);
            };

            SDL_Rect shade = { 0, 0, w, h };
            fill(shade, SDL_Color{ 4, 9, 17, 128 });

            const uint32_t actorId = g_Players[viewIndex == 1 ? 1 : 0];
            HumanView* pView = g_pApp->GetHumanView();
            shared_ptr<CameraNode> pCamera = pView ? pView->GetCameraForActor(actorId) : nullptr;
            SDL_Rect cameraRect = pCamera ? pCamera->GetCameraRect() : SDL_Rect{ 0, 0, w, h };
            StrongActorPtr p0 = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(g_Players[0]));
            StrongActorPtr p1 = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(g_Players[1]));
            const Point pos0 = p0 && p0->GetPositionComponent() ? p0->GetPositionComponent()->GetPosition() : Point();
            const Point pos1 = p1 && p1->GetPositionComponent() ? p1->GetPositionComponent()->GetPosition() : Point();
            const int wallX = std::max(16, std::min(w - 16, (int)std::lround(g_DuelWallX - cameraRect.x)));
            const int shotY = (int)std::lround(g_DuelBaseY - cameraRect.y);
            int floorY = (int)std::lround((pos0.y + pos1.y) * 0.5 + 44.0 - cameraRect.y);
            floorY = std::max(h * 3 / 5, std::min(h - 18, floorY));
            const int wallTop = std::max(18, floorY - std::min(270, h * 3 / 5));
            int apertureY = (int)std::lround(g_DuelGapY - cameraRect.y);
            apertureY = std::max(wallTop + 24, std::min(floorY - 24, apertureY));
            const int apertureHalf = std::max(17, std::min(23, h / 20));
            const bool aligned = std::abs(g_DuelGapY - g_DuelBaseY) <= 22.0;

            // Stone ledges leave a hot spike pit open in the middle.
            fill(SDL_Rect{ 0, floorY, std::max(0, wallX - 40), h - floorY }, SDL_Color{ 62, 47, 42, 255 });
            fill(SDL_Rect{ wallX + 40, floorY, std::max(0, w - wallX - 40), h - floorY }, SDL_Color{ 62, 47, 42, 255 });
            fill(SDL_Rect{ 0, floorY, std::max(0, wallX - 40), 9 }, SDL_Color{ 165, 116, 68, 255 });
            fill(SDL_Rect{ wallX + 40, floorY, std::max(0, w - wallX - 40), 9 }, SDL_Color{ 165, 116, 68, 255 });
            fill(SDL_Rect{ wallX - 40, floorY + 9, 80, std::max(0, h - floorY - 9) }, SDL_Color{ 113, 24, 11, 255 });
            fill(SDL_Rect{ wallX - 38, floorY + 14, 76, std::max(0, h - floorY - 14) }, SDL_Color{ 242, 92, 24, 255 });
            const int lavaPulse = (int)(8.0 * std::sin(g_DuelTimeMs * 0.009));
            fill(SDL_Rect{ wallX - 38, floorY + 15 + lavaPulse, 76, 5 }, SDL_Color{ 255, 188, 54, 255 });

            // Teeth at each ledge make the hazard readable in the narrow views.
            for (int i = 0; i < 4; ++i)
            {
                const int dx = i * 10;
                line(wallX - 39 + dx, floorY + 10, wallX - 34 + dx, floorY + 20, SDL_Color{ 210, 210, 194, 255 });
                line(wallX - 34 + dx, floorY + 20, wallX - 29 + dx, floorY + 10, SDL_Color{ 210, 210, 194, 255 });
                line(wallX + 1 + dx, floorY + 10, wallX + 6 + dx, floorY + 20, SDL_Color{ 210, 210, 194, 255 });
                line(wallX + 6 + dx, floorY + 20, wallX + 11 + dx, floorY + 10, SDL_Color{ 210, 210, 194, 255 });
            }

            // The moving slit is the only route for a pistol shot through the wall.
            const int wallW = 18;
            fill(SDL_Rect{ wallX - wallW / 2, wallTop, wallW, std::max(0, apertureY - apertureHalf - wallTop) }, SDL_Color{ 81, 84, 88, 255 });
            fill(SDL_Rect{ wallX - wallW / 2, apertureY + apertureHalf, wallW,
                std::max(0, floorY - apertureY - apertureHalf) }, SDL_Color{ 81, 84, 88, 255 });
            fill(SDL_Rect{ wallX - wallW / 2 - 5, wallTop, 5, std::max(0, floorY - wallTop) }, SDL_Color{ 135, 127, 105, 255 });
            for (int y = wallTop + 18; y < floorY; y += 24)
            {
                line(wallX - 9, y, wallX + 9, y, SDL_Color{ 46, 49, 53, 255 });
            }
            SDL_Rect aperture = { wallX - 22, apertureY - apertureHalf, 44, apertureHalf * 2 };
            fill(aperture, SDL_Color{ 68, 140, 157, 110 });
            SDL_SetRenderDrawColor(r, aligned ? 255 : 114, aligned ? 218 : 177, aligned ? 102 : 202, 255);
            SDL_RenderDrawRect(r, &aperture);

            // Gold sight lines show exactly when a horizontal shot will clear the slit.
            const SDL_Color sight = aligned ? SDL_Color{ 250, 209, 94, 210 } : SDL_Color{ 185, 157, 119, 105 };
            const int playerX0 = (int)std::lround(pos0.x - cameraRect.x);
            const int playerX1 = (int)std::lround(pos1.x - cameraRect.x);
            line(std::min(playerX0, wallX - wallW / 2), shotY, std::max(playerX0, wallX - wallW / 2), shotY, sight);
            line(std::min(playerX1, wallX + wallW / 2), shotY, std::max(playerX1, wallX + wallW / 2), shotY, sight);

            for (const DuelBullet& bullet : g_DuelBullets)
            {
                const int bx = (int)std::lround(bullet.x - cameraRect.x);
                const int by = (int)std::lround(bullet.y - cameraRect.y);
                fill(SDL_Rect{ bx - 5, by - 2, 10, 4 }, SDL_Color{ 255, 230, 150, 255 });
                fill(SDL_Rect{ bx - 2, by - 1, 4, 2 }, SDL_Color{ 255, 255, 232, 255 });
            }
            for (const DuelSpark& spark : g_DuelSparks)
            {
                const int sx = (int)std::lround(spark.x - cameraRect.x);
                const int sy = (int)std::lround(spark.y - cameraRect.y);
                const int radius = spark.leftMs > 150 ? 6 : 3;
                const SDL_Color flash = { 255, 205, 98, 235 };
                line(sx - radius, sy, sx + radius, sy, flash);
                line(sx, sy - radius, sx, sy + radius, flash);
            }

            RaceUi::DrawText(r, PlayerName(0), 15, 8, 8, -1, kGold);
            RaceUi::DrawText(r, PlayerName(1), 15, w - 8, 8, 1, kGold);
            RaceUi::DrawText(r, std::to_string(g_DuelScore[0]) + " : " + std::to_string(g_DuelScore[1]), 24, cx, 6, 0, kWhite);
            for (int player = 0; player < 2; ++player)
            {
                const int startX = player == 0 ? 10 : w - 10 - g_DuelHealth[player] * 11;
                for (int heart = 0; heart < 3; ++heart)
                {
                    const SDL_Color heartColor = heart < g_DuelHealth[player]
                        ? SDL_Color{ 214, 64, 56, 255 } : SDL_Color{ 79, 63, 63, 180 };
                    fill(SDL_Rect{ startX + heart * 11, 34, 8, 7 }, heartColor);
                }
            }

            std::string message;
            bool large = false;
            if (g_Phase == Phase::Countdown)
            {
                message = std::to_string(std::max(1, (g_CountdownMs + 999) / 1000));
                large = true;
            }
            else if (g_Phase == Phase::RoundBreak && g_DuelRoundWinner >= 0)
            {
                message = PlayerName(g_DuelRoundWinner) + Lang::Tr(" wygrywa rundę", " wins the round");
            }
            else if (g_Phase == Phase::Finished && g_Winner >= 0)
            {
                message = PlayerName(g_Winner) + Lang::Tr(" wygrywa!", " wins!");
            }
            if (!message.empty()) RaceUi::DrawText(r, message, large ? 56 : 21, cx, h / 2 - 34, 0, kGold);
            RaceUi::DrawText(r, Lang::Tr("Strzelaj, gdy szczelina mija złotą linię", "Shoot when the gap crosses the gold line"),
                12, cx, h - 25, 0, kWhite);

            SDL_SetRenderDrawBlendMode(r, oldBlend);
            return;
        }

        // Timer
        if (g_Phase != Phase::WaitingPeer)
        {
            const uint32_t time = IsTreasureHunt()
                ? (g_RaceMs < kTreasureHuntDurationMs ? kTreasureHuntDurationMs - g_RaceMs : 0)
                : IsKingOfHill()
                    ? (g_RaceMs < kKingOfHillDurationMs ? kKingOfHillDurationMs - g_RaceMs : 0)
                : g_RaceMs;
            RaceUi::DrawText(r, FormatTime(time), 20, cx, 4, 0, kWhite);
        }

        if (IsKingOfHill())
        {
            const uint32_t actorId = g_Players[viewIndex == 1 ? 1 : 0];
            HumanView* pView = g_pApp->GetHumanView();
            shared_ptr<CameraNode> pCamera = pView ? pView->GetCameraForActor(actorId) : nullptr;
            SDL_Rect cameraRect = pCamera ? pCamera->GetCameraRect() : SDL_Rect{ 0, 0, w, h };
            const int zoneX = (int)std::lround(g_HillCenter.x - cameraRect.x - 70);
            const int zoneY = (int)std::lround(g_HillCenter.y - cameraRect.y - 80);
            SDL_BlendMode oldBlend = SDL_BLENDMODE_NONE;
            SDL_GetRenderDrawBlendMode(r, &oldBlend);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 247, 190, 64, 42);
            SDL_Rect zone = { zoneX, zoneY, 140, 160 };
            SDL_RenderFillRect(r, &zone);
            SDL_SetRenderDrawColor(r, 255, 213, 106, 220);
            SDL_RenderDrawRect(r, &zone);
            SDL_SetRenderDrawBlendMode(r, oldBlend);
            RaceUi::DrawText(r, Lang::Tr("WZGÓRZE", "HILL"), 13, zoneX + 70, zoneY + 5, 0, kGold);
        }

        // Player name and health (split screen: each half has its own)
        if (g_Setup.mode == Mode::SplitScreen || g_Setup.mode == Mode::Battle || IsTreasureHunt() ||
            IsKingOfHill() || IsSurvival())
        {
            uint32_t id = g_Players[viewIndex];
            RaceUi::DrawText(r, PlayerName(viewIndex), 16, 8, 4, -1, kGold);
            StrongActorPtr p = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(id));
            if (p)
            {
                shared_ptr<HealthComponent> pHealth = MakeStrongPtr(p->GetComponent<HealthComponent>(HealthComponent::g_Name));
                if (pHealth)
                {
                    RaceUi::DrawText(r, std::string(Lang::Tr("Zdrowie ", "Health ")) + std::to_string(std::max(0, (int)pHealth->GetCurrentHealth())),
                        14, w - 8, 4, 1, kWhite);
                }
            }
            if (p && (IsBattle() || IsSurvival()))
            {
                shared_ptr<LifeComponent> pLives = MakeStrongPtr(p->GetComponent<LifeComponent>(LifeComponent::g_Name));
                if (pLives)
                {
                    RaceUi::DrawText(r, std::string(Lang::Tr("Życia ", "Lives ")) + std::to_string(std::max(0, pLives->GetLives())),
                        14, w - 8, 22, 1, kWhite);
                }
            }
            if (p && IsTreasureHunt())
            {
                RaceUi::DrawText(r, std::string(Lang::Tr("Skarby", "Loot")) + " " + std::to_string(PlayerScore(viewIndex)),
                    14, w - 8, 22, 1, kGold);
            }
            if (p && IsKingOfHill())
            {
                RaceUi::DrawText(r, std::string(Lang::Tr("Kontrola", "Control")) + " " + FormatTime(g_HillControlMs[viewIndex]),
                    14, w - 8, 22, 1, kGold);
            }
        }

        // Center messages
        std::string big;
        std::string small;
        switch (g_Phase)
        {
            case Phase::WaitingPeer:
                small = Lang::Tr("Czekam na rywala...", "Waiting for the opponent...");
                break;
            case Phase::Countdown:
                big = std::to_string(std::max(1, (g_CountdownMs + 999) / 1000));
                break;
            case Phase::Running:
                if (g_GoShownMs > 0) big = Lang::Tr("Start!", "Go!");
                break;
            case Phase::Finished:
            case Phase::Done:
                if (IsTreasureHunt())
                {
                    big = g_Winner < 0 ? Lang::Tr("Remis!", "Tie!")
                                       : PlayerName(g_Winner) + Lang::Tr(" wygrywa!", " wins!");
                    small = TreasureScoreLine();
                }
                else if (IsKingOfHill())
                {
                    big = g_Winner < 0 ? Lang::Tr("Remis!", "Tie!")
                                       : PlayerName(g_Winner) + Lang::Tr(" wygrywa!", " wins!");
                    small = KingOfHillScoreLine();
                }
                else if (g_Winner < 0) small = g_EndReason;
                else if (g_Setup.mode == Mode::Network) big = g_Winner == 0 ? Lang::Tr("Wygrałeś!", "You win!") : Lang::Tr("Przegrałeś!", "You lose!");
                else big = PlayerName(g_Winner) + Lang::Tr(" wygrywa!", " wins!");
                break;
            default:
                break;
        }
        if (!big.empty()) RaceUi::DrawText(r, big, big.size() <= 2 ? 64 : 32, cx, h / 2 - 50, 0, kGold);
        if (!small.empty()) RaceUi::DrawText(r, small, 18, cx, h / 2 - 12, 0, kWhite);
    }
}
