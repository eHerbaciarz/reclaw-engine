#include "LavaHazardComponent.h"
#include "../../Scene/SceneNodes.h"
#include "RenderComponent.h"
#include "PositionComponent.h"
#include "ControllerComponents/HealthComponent.h"
#include "../ActorTemplates.h"

#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"
#include "../../UserInterface/HumanView.h"

#include "../../Events/EventMgr.h"
#include "../../Events/Events.h"

const char* LavaHazardComponent::g_Name = "LavaHazardComponent";

static const double kPixelsPerMeter = 75.0;
static const double kGravity = 9.8; // m/s^2, same as the physics world

LavaHazardComponent::LavaHazardComponent()
    :
    m_StartDelay(0),
    m_Pause(1500),
    m_ActiveFrameFrom(0),
    m_ActiveFrameTo(1000),
    m_HitboxInset(8, 8),
    m_Damage(10),
    m_HitCooldown(1000),
    m_SoundVolume(60),
    m_ThrowFrameIdx(-1),
    m_ProjectileProto(ActorPrototype_None),
    m_ProjectileFlightTime(900),
    m_bHideWhenIdle(true),
    m_pAnimationComponent(NULL),
    m_pARC(NULL),
    m_StartDelayLeft(0),
    m_PauseLeft(0),
    m_HitCooldownLeft(0),
    m_CurrentFrameIdx(0),
    m_bPlaying(false)
{
    m_TriggerArea = { 0, 0, 0, 0 };
}

bool LavaHazardComponent::VInit(TiXmlElement* pData)
{
    assert(pData != NULL);

    ParseValueFromXmlElem(&m_StartDelay, pData->FirstChildElement("StartDelay"));
    ParseValueFromXmlElem(&m_Pause, pData->FirstChildElement("Pause"));
    ParseValueFromXmlElem(&m_ActiveFrameFrom, pData->FirstChildElement("ActiveFrameFrom"));
    ParseValueFromXmlElem(&m_ActiveFrameTo, pData->FirstChildElement("ActiveFrameTo"));
    ParseValueFromXmlElem(&m_HitboxInset, pData->FirstChildElement("HitboxInset"), "x", "y");
    ParseValueFromXmlElem(&m_Damage, pData->FirstChildElement("Damage"));
    ParseValueFromXmlElem(&m_HitCooldown, pData->FirstChildElement("HitCooldown"));
    ParseValueFromXmlElem(&m_Sound, pData->FirstChildElement("Sound"));
    ParseValueFromXmlElem(&m_SoundVolume, pData->FirstChildElement("SoundVolume"));

    Point triggerMin, triggerMax;
    ParseValueFromXmlElem(&triggerMin, pData->FirstChildElement("TriggerMin"), "x", "y");
    ParseValueFromXmlElem(&triggerMax, pData->FirstChildElement("TriggerMax"), "x", "y");
    if (triggerMax.x > triggerMin.x && triggerMax.y > triggerMin.y)
    {
        m_TriggerArea = { (int)triggerMin.x, (int)triggerMin.y,
            (int)(triggerMax.x - triggerMin.x), (int)(triggerMax.y - triggerMin.y) };
    }

    ParseValueFromXmlElem(&m_ThrowFrameIdx, pData->FirstChildElement("ThrowFrameIdx"));
    std::string protoStr;
    if (ParseValueFromXmlElem(&protoStr, pData->FirstChildElement("ProjectilePrototype")) && !protoStr.empty())
    {
        m_ProjectileProto = StringToEnum_ActorPrototype(protoStr);
    }
    ParseValueFromXmlElem(&m_ProjectileOffset, pData->FirstChildElement("ProjectileOffset"), "x", "y");
    ParseValueFromXmlElem(&m_ProjectileFlightTime, pData->FirstChildElement("ProjectileFlightTime"));
    // Between eruptions only the level's tiles show (a paused first frame of
    // the lava drop looked like a red square under the mouth)
    ParseValueFromXmlElem(&m_bHideWhenIdle, pData->FirstChildElement("HideWhenIdle"));

    for (TiXmlElement* p = pData->FirstChildElement("HitRect"); p; p = p->NextSiblingElement("HitRect"))
    {
        int l = 0, t = 0, r = 0, b = 0;
        p->Attribute("left", &l);
        p->Attribute("top", &t);
        p->Attribute("right", &r);
        p->Attribute("bottom", &b);
        m_HitRects.push_back({ l, t, r - l, b - t });
    }
    ParseValueFromXmlElem(&m_RepeatFrom, pData->FirstChildElement("RepeatFrom"));
    ParseValueFromXmlElem(&m_RepeatTo, pData->FirstChildElement("RepeatTo"));
    ParseValueFromXmlElem(&m_EndSound, pData->FirstChildElement("EndSound"));
    ParseValueFromXmlElem(&m_EndSoundFrame, pData->FirstChildElement("EndSoundFrame"));
    ParseValueFromXmlElem(&m_Throws, pData->FirstChildElement("Throws"));
    ParseValueFromXmlElem(&m_ThrowSpeed, pData->FirstChildElement("ThrowSpeed"), "x", "y");
    ParseValueFromXmlElem(&m_ThrowGravity, pData->FirstChildElement("ThrowGravity"));

    if (m_ProjectileFlightTime < 200)
    {
        m_ProjectileFlightTime = 200;
    }

    return true;
}

void LavaHazardComponent::VPostInit()
{
    m_pAnimationComponent = m_pOwner->GetRawComponent<AnimationComponent>(true);
    m_pARC = m_pOwner->GetRawComponent<ActorRenderComponent>(true);
    assert(m_pAnimationComponent != NULL);
    assert(m_pARC != NULL);

    m_pAnimationComponent->AddObserver(this);
    if (m_pAnimationComponent->GetCurrentAnimation())
    {
        m_pAnimationComponent->ResetAnimation();
        m_pAnimationComponent->PauseAnimation();
    }

    m_StartDelayLeft = m_StartDelay;
    m_bPlaying = false;
    if (m_bHideWhenIdle)
    {
        m_pARC->SetVisible(false);
    }
}

bool LavaHazardComponent::IsClawInTriggerArea()
{
    if (m_TriggerArea.w <= 0 || m_TriggerArea.h <= 0)
    {
        return true;
    }

    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw)
    {
        return false;
    }

    Point clawPos = pClaw->GetPositionComponent()->GetPosition();
    return clawPos.x >= m_TriggerArea.x && clawPos.x <= m_TriggerArea.x + m_TriggerArea.w &&
        clawPos.y >= m_TriggerArea.y && clawPos.y <= m_TriggerArea.y + m_TriggerArea.h;
}

void LavaHazardComponent::StartCycle()
{
    if (!m_pAnimationComponent->GetCurrentAnimation())
    {
        return;
    }

    m_bPlaying = true;
    m_bRepeated = false;
    m_CurrentFrameIdx = 0;
    if (m_ProjectileProto != ActorPrototype_None)
    {
        // the hand turns to Claw before every throw (0x458410)
        if (StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor())
        {
            m_pARC->SetMirrored(pClaw->GetPositionComponent()->GetX() >= m_pOwner->GetPositionComponent()->GetX());
        }
    }
    m_pAnimationComponent->ResetAnimation();
    m_pAnimationComponent->ResumeAnimation();
    m_pARC->SetVisible(true);

    PlayLavaSound(m_Sound);
}

void LavaHazardComponent::PlayLavaSound(const std::string& path)
{
    // Only make noise when the player can see it
    Point pos = m_pOwner->GetPositionComponent()->GetPosition();
    if (!path.empty() && g_pApp->GetHumanView() && g_pApp->GetHumanView()->IsPointInAnyView(pos, 1.1f))
    {
        SoundInfo sound(path);
        sound.soundVolume = m_SoundVolume;
        sound.setPositionEffect = true;
        sound.setDistanceEffect = true;
        sound.soundSourcePosition = pos;
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(sound)));
    }
}

void LavaHazardComponent::VUpdate(uint32 msDiff)
{
    if (m_HitCooldownLeft > 0)
    {
        m_HitCooldownLeft -= (int)msDiff;
    }

    if (m_bPlaying)
    {
        TryToHurtClaw();
        return;
    }

    // Keep the picture on its first frame while waiting
    shared_ptr<Animation> pAnim = m_pAnimationComponent->GetCurrentAnimation();
    if (pAnim && !pAnim->IsPaused())
    {
        m_pAnimationComponent->ResetAnimation();
        m_pAnimationComponent->PauseAnimation();
    }

    if (m_StartDelayLeft > 0)
    {
        m_StartDelayLeft -= (int)msDiff;
        return;
    }

    if (m_PauseLeft > 0)
    {
        m_PauseLeft -= (int)msDiff;
        return;
    }

    if (IsClawInTriggerArea())
    {
        StartCycle();
    }
}

void LavaHazardComponent::TryToHurtClaw()
{
    if (m_Damage <= 0 || m_HitCooldownLeft > 0 ||
        m_CurrentFrameIdx < m_ActiveFrameFrom || m_CurrentFrameIdx > m_ActiveFrameTo)
    {
        return;
    }

    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw)
    {
        return;
    }

    SDL_Rect img = m_pARC->VGetPositionRect();
    img.x += (int)m_HitboxInset.x;
    img.y += (int)m_HitboxInset.y;
    img.w -= 2 * (int)m_HitboxInset.x;
    img.h -= 2 * (int)m_HitboxInset.y;
    if (!m_HitRects.empty())
    {
        const Point me = m_pOwner->GetPositionComponent()->GetPosition();
        img = { 0, 0, 0, 0 };
        if (m_CurrentFrameIdx >= 0 && m_CurrentFrameIdx < (int)m_HitRects.size())
        {
            img = m_HitRects[m_CurrentFrameIdx];
            img.x += (int)me.x;
            img.y += (int)me.y;
        }
    }
    if (img.w <= 0 || img.h <= 0)
    {
        return;
    }

    SDL_Rect claw = g_pApp->GetGameLogic()->VGetGamePhysics()->VGetAABB(pClaw->GetGUID(), true);
    if (claw.w <= 0 || claw.h <= 0)
    {
        return;
    }

    SDL_Rect overlap;
    if (!SDL_IntersectRect(&img, &claw, &overlap))
    {
        return;
    }

    HealthComponent* pHealth = pClaw->GetRawComponent<HealthComponent>(true);
    if (!pHealth || pHealth->GetCurrentHealth() <= 0)
    {
        return;
    }

    m_HitCooldownLeft = m_HitCooldown;
    Point impact(overlap.x + overlap.w / 2, overlap.y + overlap.h / 2);
    pHealth->AddHealth(-m_Damage, DamageType_EnemyAura, impact, m_pOwner->GetGUID());
}

void LavaHazardComponent::ThrowProjectile()
{
    if (m_ProjectileProto == ActorPrototype_None)
    {
        return;
    }

    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw)
    {
        return;
    }

    Point start = m_pOwner->GetPositionComponent()->GetPosition() + m_ProjectileOffset;
    Point target = pClaw->GetPositionComponent()->GetPosition();

    StrongActorPtr pProjectile = ActorTemplates::CreateActor_Projectile(
        m_ProjectileProto, start, Direction_Right, m_pOwner->GetGUID());
    if (!pProjectile)
    {
        return;
    }

    // Lob it so that it lands where Claw stands right now
    double t = m_ProjectileFlightTime / 1000.0;
    double dx = (target.x - start.x) / kPixelsPerMeter;
    double dy = (target.y - start.y) / kPixelsPerMeter;
    Point velocity(dx / t, dy / t - 0.5 * kGravity * t);
    float gravityScale = 1.0f;
    if (!m_ThrowSpeed.IsZeroXY())
    {
        // 0x458de0: always the same arc, to the side the hand is turned to
        velocity = Point((m_pARC->IsMirrored() ? 1.0 : -1.0) * m_ThrowSpeed.x / kPixelsPerMeter, m_ThrowSpeed.y / kPixelsPerMeter);
        gravityScale = (float)(m_ThrowGravity / kPixelsPerMeter / kGravity);
    }
    g_pApp->GetGameLogic()->VGetGamePhysics()->VSetGravityScale(pProjectile->GetGUID(), gravityScale);
    g_pApp->GetGameLogic()->VGetGamePhysics()->VSetLinearSpeed(pProjectile->GetGUID(), velocity);

    if (shared_ptr<ActorRenderComponent> pRender = MakeStrongPtr(pProjectile->GetComponent<ActorRenderComponent>()))
    {
        pRender->SetMirrored(velocity.x < 0);
    }
}

void LavaHazardComponent::VOnAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame)
{
    if (!m_bPlaying || pNewFrame == NULL)
    {
        return;
    }

    if (m_RepeatTo >= 0 && !m_bRepeated && (int)pNewFrame->idx == m_RepeatTo + 1)
    {
        m_bRepeated = true;
        pAnimation->SetAnimationFrame(m_RepeatFrom);
    }
    m_CurrentFrameIdx = pNewFrame->idx;
    if (m_CurrentFrameIdx == m_EndSoundFrame) PlayLavaSound(m_EndSound);
    if (m_ThrowFrameIdx >= 0 && m_CurrentFrameIdx == m_ThrowFrameIdx)
    {
        ThrowProjectile();
    }
}

void LavaHazardComponent::VOnAnimationLooped(Animation* pAnimation)
{
    if (!m_bPlaying)
    {
        return;
    }

    if (m_ThrowsLeft <= 0) m_ThrowsLeft = m_Throws;
    if (--m_ThrowsLeft > 0 || m_Pause <= 0)
    {
        StartCycle();
        return;
    }

    m_bPlaying = false;
    m_CurrentFrameIdx = 0;
    m_pAnimationComponent->ResetAnimation();
    m_pAnimationComponent->PauseAnimation();
    m_PauseLeft = m_Pause;
    if (m_bHideWhenIdle)
    {
        m_pARC->SetVisible(false);
    }
}

//=====================================================================================================================
// ShakeAreaComponent
//=====================================================================================================================

const char* ShakeAreaComponent::g_Name = "ShakeAreaComponent";

bool ShakeAreaComponent::VInit(TiXmlElement* pData)
{
    if (TiXmlElement* pRect = pData->FirstChildElement("Area"))
    {
        pRect->Attribute("left", &m_Left);
        pRect->Attribute("top", &m_Top);
        pRect->Attribute("right", &m_Right);
        pRect->Attribute("bottom", &m_Bottom);
    }
    ParseValueFromXmlElem(&m_Duration, pData->FirstChildElement("Duration"));
    ParseValueFromXmlElem(&m_Rest, pData->FirstChildElement("Rest"));
    return true;
}

void ShakeAreaComponent::VUpdate(uint32 msDiff)
{
    if (m_RestLeft > 0)
    {
        m_RestLeft -= (int)msDiff;
        return;
    }
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw || m_Right < m_Left)
    {
        return;
    }
    const Point claw = pClaw->GetPositionComponent()->GetPosition();
    // (custom levels: often a line, left = right; CLAW.EXE tests Claw's box, 16 px to each side)
    const int side = m_Right - m_Left < 32 ? 16 : 0;
    if (claw.x < m_Left - side || claw.x > m_Right + side || claw.y < m_Top || claw.y > m_Bottom)
    {
        return;
    }
    // 0x48be30: shake 5 s, one of the five earthquakes (or none, 1 in 6), wait 7 s
    CameraNode::Shake(m_Duration);
    m_RestLeft = m_Rest;
    const int sound = rand() % 6;
    // (LEVEL_EARTHQUAKE1-5: only level 12 has them, elsewhere CLAW.EXE shakes in silence)
    const auto pLevel = g_pApp->GetGameLogic()->GetCurrentLevelData();
    if (sound < 5 && pLevel && pLevel->GetLevelNumber() == 12)
    {
        SoundInfo info("/LEVEL12/SOUNDS/EARTHQUAKE" + ToStr(sound + 1) + ".WAV");
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(info)));
    }
}
