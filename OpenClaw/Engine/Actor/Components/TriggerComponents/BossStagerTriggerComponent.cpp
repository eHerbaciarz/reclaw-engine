#include "BossStagerTriggerComponent.h"
#include <algorithm>
#include "../../../Scene/SceneNodes.h"
#include "../ControllableComponent.h"
#include "../FollowableComponent.h"
#include "../EnemyAI/EnemyAIStateComponent.h"
#include "../PositionComponent.h"

#include "../../../GameApp/BaseGameApp.h"
#include "../../../GameApp/BaseGameLogic.h"
#include "../../../UserInterface/HumanView.h"
#include "../../../Audio/Audio.h"

#include "../../../Events/EventMgr.h"
#include "../../../Events/Events.h"
#include "../RenderComponent.h"

// HumanView.cpp: "Pokonaj <boss>" in the game's letters
namespace BossTitle { void Start(int level); }

//=====================================================================================================================
//
// BossStagerTriggerComponent Implementation
//
//=====================================================================================================================

const char* BossStagerTriggerComponent::g_Name = "BossStagerTriggerComponent";
std::vector<BossStagerTriggerComponent*> BossStagerTriggerComponent::s_Stagers;

std::vector<Point> BossStagerTriggerComponent::GetPositions()
{
    std::vector<Point> positions;
    for (BossStagerTriggerComponent* pStager : s_Stagers)
    {
        if (pStager->m_pOwner && pStager->m_pOwner->GetPositionComponent())
        {
            positions.push_back(pStager->m_pOwner->GetPositionComponent()->GetPosition());
        }
    }
    return positions;
}

BossStagerTriggerComponent::BossStagerTriggerComponent() 
:
    m_BossDistance(0),
    m_CameraSpeed(0),
    m_PopupTitleSpeed(0),
    m_pPopupTitleActor(NULL),
    m_bActivated(false),
    m_Delay(0),
    m_CurrentDelay(0),
    m_State(BossStagerState_None),
    m_ActorWhoEnteredId(INVALID_ACTOR_ID),
    m_pOverlappingActor(NULL)
{ 
    s_Stagers.push_back(this);
    IEventMgr::Get()->VAddListener(MakeDelegate(this, &BossStagerTriggerComponent::BossFightEndedDelegate), EventData_Boss_Fight_Ended::sk_EventType);
    IEventMgr::Get()->VAddListener(MakeDelegate(this, &BossStagerTriggerComponent::ClawRespawnedDelegate), EventData_Claw_Respawned::sk_EventType);

    if (g_pApp->GetDebugOptions()->bSkipBossFightIntro)
    {
        m_State = BossStagerState_Done;
    }
}

BossStagerTriggerComponent::~BossStagerTriggerComponent()
{
    s_Stagers.erase(std::remove(s_Stagers.begin(), s_Stagers.end(), this), s_Stagers.end());
    IEventMgr::Get()->VRemoveListener(MakeDelegate(this, &BossStagerTriggerComponent::BossFightEndedDelegate), EventData_Boss_Fight_Ended::sk_EventType);
    IEventMgr::Get()->VRemoveListener(MakeDelegate(this, &BossStagerTriggerComponent::ClawRespawnedDelegate), EventData_Claw_Respawned::sk_EventType);
}

bool BossStagerTriggerComponent::VInit(TiXmlElement* pData)
{
    assert(pData);

    DO_AND_CHECK(ParseValueFromXmlElem(&m_BossDistance, pData->FirstChildElement("BossDistance")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_CameraSpeed, pData->FirstChildElement("CameraSpeed")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_ClawDialogSound, pData->FirstChildElement("ClawDialogSound")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_BossDialogSound, pData->FirstChildElement("BossDialogSound")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_PopupTitleImageSet, pData->FirstChildElement("PopupTitleImageSet")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_PopupTitleSound, pData->FirstChildElement("PopupTitleSound")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_PopupTitleSpeed, pData->FirstChildElement("PopupTitleSpeed")));

    m_pCamera = g_pApp->GetHumanView()->GetCamera();
    assert(m_pCamera != nullptr);

    return true;
}

void BossStagerTriggerComponent::VPostInit()
{
    shared_ptr<TriggerComponent> pTriggerComponent =
        MakeStrongPtr(m_pOwner->GetComponent<TriggerComponent>(TriggerComponent::g_Name));
    assert(pTriggerComponent);

    pTriggerComponent->AddObserver(this);
}

TiXmlElement* BossStagerTriggerComponent::VGenerateXml()
{
    // TODO: Implement
    return NULL;
}

void BossStagerTriggerComponent::VUpdate(uint32 msDiff)
{
    if (!m_bActivated || (m_State == BossStagerState_Done))
    {
        return;
    }

    // CLAW.EXE 0x4913d0 (BossStager, states 0x1f43-0x1f48): the camera is sent to
    // the boss and comes back on its own; the steps go by fixed waits - 950 ms,
    // the boss' line + 100 ms, 850 ms, Claw's line + 100 ms, 200 ms - then the title
    {
        const double target = (m_State == BossStagerState_MovingToBoss || m_State == BossStagerState_PlayingBossDialogSound) ? 1.0 : 0.0;
        Point to(0, 0);
        if (target > 0.0)
        {
            to = Point((double)m_BossDistance, 0);
            StrongActorPtr pBoss = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(BaseBossAIStateComponennt::GetBossActorId()));
            StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
            if (pBoss && pClaw && pBoss->GetPositionComponent() && pClaw->GetPositionComponent())
            {
                to = pBoss->GetPositionComponent()->GetPosition() - pClaw->GetPositionComponent()->GetPosition();
            }
        }
        const double step = (double)m_CameraSpeed * ((double)msDiff / 1000.0);
        auto approach = [step](double v, double t) { return v < t ? std::min(v + step, t) : std::max(v - step, t); };
        if (m_State != BossStagerState_None)
        {
            m_pCamera->SetCameraOffset(approach(m_pCamera->GetCameraOffsetX(), to.x), approach(m_pCamera->GetCameraOffsetY(), to.y));
        }
    }

    if (m_State == BossStagerState_None)
    {
        m_State = BossStagerState_MovingToBoss;
        m_CurrentDelay = 950;
    }
    else if (m_State == BossStagerState_MovingToBoss)
    {
        m_CurrentDelay -= msDiff;
        if (m_CurrentDelay < 0)
        {
            m_CurrentDelay = Util::GetSoundDurationMs(m_BossDialogSound) + 100;
            SoundInfo sound(m_BossDialogSound);
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(sound)));

            m_State = BossStagerState_PlayingBossDialogSound;
        }
    }
    else if (m_State == BossStagerState_PlayingBossDialogSound)
    {
        m_CurrentDelay -= msDiff;
        if (m_CurrentDelay < 0)
        {
            m_CurrentDelay = 850;
            m_State = BossStagerState_MovingToClaw;
        }
    }
    else if (m_State == BossStagerState_MovingToClaw)
    {
        m_CurrentDelay -= msDiff;
        if (m_CurrentDelay < 0)
        {
            m_CurrentDelay = Util::GetSoundDurationMs(m_ClawDialogSound) + 100 + 200;
            SoundInfo sound(m_ClawDialogSound);
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(sound)));

            // Display Claw's exclamation speech image
            int clawSpeechDuration = Util::GetSoundDurationMs(m_ClawDialogSound);
            StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
            assert(pClaw != nullptr);
            ((FollowableComponent*)pClaw->GetRawComponent<FollowableComponent>())
                    ->Activate(clawSpeechDuration);

            m_State = BossStagerState_PlayingClawDialogSound;
        }
    }
    else if (m_State == BossStagerState_PlayingClawDialogSound)
    {
        m_CurrentDelay -= msDiff;
        if (m_CurrentDelay < 0)
        {
            m_pCamera->SetCameraOffset(0, 0);
            // Spawn the popup
            Point winSize = g_pApp->GetWindowSizeScaled();
            // CLAW.EXE 0x4913d0 (state 8000): from 220 px above the screen, with SDPT1
            Point popupPosition = m_pCamera->GetPosition() + Point(winSize.x / 2, -220);
            AnimationDef dummy;

            StrongActorPtr pPopup = ActorTemplates::CreateActor_StaticImage(
                ActorPrototype_StaticImage,
                popupPosition,
                m_PopupTitleImageSet,
                dummy);
            assert(pPopup != nullptr);

            m_pPopupTitleActor = pPopup.get();

            // Use the translated title rendered in the game's own letters.
            // The level picture is baked into the game data and may only have
            // the English wording, so keep its actor for the original motion
            // and timing but hide its image.
            ActorRenderComponent* pPopupRender = pPopup->GetRawComponent<ActorRenderComponent>();
            if (pPopupRender) pPopupRender->SetVisible(false);
            int level = g_pApp->GetGameLogic()->GetCurrentLevelData() ?
                g_pApp->GetGameLogic()->GetCurrentLevelData()->GetLevelNumber() : 0;
            BossTitle::Start(level);
            
            SoundInfo sound("/GAME/SOUNDS/SDPT1.WAV");
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(sound)));

            m_State = BossStagerState_MovingPopupDown;
        }
    }
    else if (m_State == BossStagerState_MovingPopupDown)
    {
        Point winSize = g_pApp->GetWindowSizeScaled();
        // (state 8001: down at 200 px/s from 220 px above the screen to 160 px into it -
        // a third of CLAW.EXE's 480; fixed, so the fight starts as soon on any screen)
        double destinationPositionY = m_pCamera->GetPosition().y + 160;

        // (whole pixels a frame, as CLAW.EXE: 200 * 16 / 1000 -> 3 px, 180 px/s at 60 fps)
        double positionIncrement = (double)((m_PopupTitleSpeed * (int)msDiff) / 1000);
        Point newPos = m_pPopupTitleActor->GetPositionComponent()->GetPosition();
        newPos.y += positionIncrement;

        if (newPos.y > destinationPositionY)
        {
            newPos.y = destinationPositionY;

            // CLAW.EXE 0x4915ac: the title lands with 0.75 s of shake, the thud
            // (SDPT2) and the "Defeat ..." voice at once, and stays 1.5 s
            CameraNode::Shake(750);
            SoundInfo thud("/GAME/SOUNDS/SDPT2.WAV");
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(thud)));
            SoundInfo voice(m_PopupTitleSound);
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(voice)));
            m_CurrentDelay = 1500;

            m_State = BossStagerState_PlayingPopupSound2;
        }

        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Move_Actor(m_pPopupTitleActor->GetGUID(), newPos)));
    }
    else if (m_State == BossStagerState_PlayingPopupSound1)
    {
        m_CurrentDelay -= msDiff;
        if (m_CurrentDelay < 0)
        {
            m_CurrentDelay = Util::GetSoundDurationMs(m_PopupTitleSound);
            SoundInfo sound(m_PopupTitleSound);
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(sound)));

            m_State = BossStagerState_PlayingPopupSound2;
        }
    }
    else if (m_State == BossStagerState_PlayingPopupSound2)
    {
        m_CurrentDelay -= msDiff;
        if (m_CurrentDelay < 0)
        {
            m_State = BossStagerState_MovingPopupRight;
        }
    }
    else if (m_State == BossStagerState_MovingPopupRight)
    {
        Point winSize = g_pApp->GetWindowSizeScaled();
        // (CLAW.EXE: to 1.5 screen widths of its 640 - 640 px from the middle; the fight
        // starts when it is gone)
        double destPositionX = m_pCamera->GetPosition().x + winSize.x / 2 + 640;

        double positionIncrement = (double)((m_PopupTitleSpeed * 3 * (int)msDiff) / 1000);
        Point newPos = m_pPopupTitleActor->GetPositionComponent()->GetPosition();
        newPos.x += positionIncrement;

        if (newPos.x > destPositionX)
        {
            newPos.x = destPositionX;
            IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Destroy_Actor(m_pPopupTitleActor->GetGUID())));

            m_State = BossStagerState_Done;
        }

        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Move_Actor(m_pPopupTitleActor->GetGUID(), newPos)));
    }
    
    if (m_State == BossStagerState_Done)
    {
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Boss_Fight_Started(m_ActorWhoEnteredId, INVALID_ACTOR_ID)));
    }
}

void BossStagerTriggerComponent::VOnActorEnteredTrigger(Actor* pActorWhoPickedThis, FixtureType triggerType)
{
    // Boss staging already commenced
    if (m_bActivated)
    {
        return;
    }
    
    g_pApp->GetAudio()->StopAllSounds();

    shared_ptr<ClawControllableComponent> pClaw =
        MakeStrongPtr(pActorWhoPickedThis->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name));
    assert(pClaw != nullptr);

    m_ActorWhoEnteredId = pActorWhoPickedThis->GetGUID();

    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Entered_Boss_Area(m_ActorWhoEnteredId, INVALID_ACTOR_ID)));

    // We already died to the boss at least once
    if (m_State == BossStagerState_Done)
    {
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Boss_Fight_Started(m_ActorWhoEnteredId, INVALID_ACTOR_ID)));
    }

    m_bActivated = true;

    m_pOverlappingActor = pActorWhoPickedThis;
}

void BossStagerTriggerComponent::VOnActorLeftTrigger(Actor* pActorWhoLeft, FixtureType triggerType)
{
    shared_ptr<ClawControllableComponent> pClaw =
        MakeStrongPtr(pActorWhoLeft->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name));
    if (pClaw != nullptr)
    {
        m_pOverlappingActor = NULL;
    }
}

void BossStagerTriggerComponent::BossFightEndedDelegate(IEventDataPtr pEvent)
{
    shared_ptr<EventData_Boss_Fight_Ended> pCastEventData =
        static_pointer_cast<EventData_Boss_Fight_Ended>(pEvent);

    if (!pCastEventData->GetIsBossDead())
    {
        m_bActivated = false;
        m_State = BossStagerState_Done;
    }
    else
    {
        IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Destroy_Actor(m_pOwner->GetGUID())));
    }
}

// Hack - no easy way to clear contact list, I need to force boss stager to go through its logic
void BossStagerTriggerComponent::ClawRespawnedDelegate(IEventDataPtr pEvent)
{
    shared_ptr<EventData_Claw_Respawned> pCastEventData =
        static_pointer_cast<EventData_Claw_Respawned>(pEvent);

    if (m_State == BossStagerState_Done)
    {
        // Make sure it is Claw
        StrongActorPtr pClawActor = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(pCastEventData->GetActorId()));
        assert(pClawActor != nullptr);

        shared_ptr<ClawControllableComponent> pClaw =
            MakeStrongPtr(pClawActor->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name));
        assert(pClaw != nullptr && "Not Claw ?!");

        VOnActorEnteredTrigger(pClawActor.get(), FixtureType_Trigger);
    }
}
