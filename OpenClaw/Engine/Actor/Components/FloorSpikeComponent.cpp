#include "FloorSpikeComponent.h"
#include "AuraComponents/AuraComponent.h"
#include "PositionComponent.h"

#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"

#include "../../Events/EventMgr.h"
#include "../../Events/Events.h"

const char* FloorSpikeComponent::g_Name = "FloorSpikeComponent";

FloorSpikeComponent::FloorSpikeComponent()
    :
    m_ActiveFrameIdx(0),
    m_StartDelay(0),
    m_TimeOn(0),
    m_TimeOff(0)
{

}

bool FloorSpikeComponent::VInit(TiXmlElement* pData)
{
    assert(pData != NULL);

    DO_AND_CHECK(ParseValueFromXmlElem(&m_ActiveFrameIdx, pData->FirstChildElement("ActiveFrameIdx")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_StartDelay, pData->FirstChildElement("StartDelay")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_TimeOn, pData->FirstChildElement("TimeOn")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_TimeOff, pData->FirstChildElement("TimeOff")));
    ParseValueFromXmlElem(&m_ActivateSound, pData->FirstChildElement("ActivateSound"));
    ParseValueFromXmlElem(&m_DeactivateSound, pData->FirstChildElement("DeactivateSound"));

    return true;
}

void FloorSpikeComponent::VPostInit()
{
    m_pDamageAuraComponent = MakeStrongPtr(m_pOwner->GetComponent<DamageAuraComponent>()).get();
    shared_ptr<AnimationComponent> pAnimComponent = MakeStrongPtr(m_pOwner->GetComponent<AnimationComponent>());

    assert(m_pDamageAuraComponent != NULL);
    assert(pAnimComponent != nullptr);

    pAnimComponent->AddObserver(this);
    // A custom level can put spikes into a level whose pictures have none:
    // no animation then, the spikes simply stay as they are.
    if (!pAnimComponent->GetCurrentAnimation())
    {
        LOG_WARNING("Floor spike without an animation: " + m_pOwner->GetName());
        return;
    }
    if (m_TimeOn + m_TimeOff > 0)
    {
        m_bClocked = true;
        m_Clock.Init(m_StartDelay, m_TimeOn, m_TimeOff);
        m_pAnimationComponent = pAnimComponent.get();
        m_pAnimationComponent->ResetAnimation();
        m_pAnimationComponent->PauseAnimation();
        m_pDamageAuraComponent->SetEnabled(false);
        return;
    }
    pAnimComponent->GetCurrentAnimation()->SetDelay(m_StartDelay);
    pAnimComponent->GetCurrentAnimation()->SetReverseAnim(true);

    // Correct m_TimeOn and m_TimeOff time to sync spike delays
    // m_TimeOn + m_TimeOff is a full animation cycle
    for (const auto &frame : pAnimComponent->GetCurrentAnimation()->GetAnimFrames())
    {
        m_TimeOn -= frame.duration;
        m_TimeOff -= frame.duration;
    }
    m_TimeOn = m_TimeOn >= 0 ? m_TimeOn : 0;
    m_TimeOff = m_TimeOff >= 0 ? m_TimeOff : 0;
}

void FloorSpikeComponent::PlaySpikeSound(const std::string& path)
{
    if (path.empty())
    {
        return;
    }
    SoundInfo sound;
    sound.soundVolume = 40;
    sound.setPositionEffect = true;
    sound.setDistanceEffect = true;
    sound.soundSourcePosition = m_pOwner->GetPositionComponent()->GetPosition();
    sound.soundToPlay = path;
    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(sound)));
}

void FloorSpikeComponent::VUpdate(uint32 msDiff)
{
    if (!m_bClocked)
    {
        return;
    }
    shared_ptr<Animation> pAnim = m_pAnimationComponent->GetCurrentAnimation();
    const int frames = (int)pAnim->GetAnimFramesSize();
    m_Clock.Update((int)msDiff);
    m_PhaseMs += (int)msDiff;

    int frame = 0;
    switch (m_Phase)
    {
        case Phase_Off:
            if (m_Clock.IsOn())
            {
                m_Phase = Phase_Up;
                m_PhaseMs = 0;
                PlaySpikeSound(m_ActivateSound);
            }
            break;
        case Phase_Up:
            frame = std::min(m_PhaseMs / m_StepMs, frames - 1);
            // they hurt when all the way up only
            if (m_PhaseMs >= frames * m_StepMs)
            {
                m_Phase = Phase_On;
                m_pDamageAuraComponent->SetEnabled(true);
            }
            break;
        case Phase_On:
            frame = frames - 1;
            if (!m_Clock.IsOn())
            {
                m_Phase = Phase_Down;
                m_PhaseMs = 0;
                m_pDamageAuraComponent->SetEnabled(false);
                PlaySpikeSound(m_DeactivateSound);
            }
            break;
        case Phase_Down:
            frame = std::max(frames - 1 - m_PhaseMs / m_StepMs, 0);
            if (m_PhaseMs >= frames * m_StepMs)
            {
                m_Phase = Phase_Off;
            }
            break;
    }
    if ((int)pAnim->GetCurrentAnimationFrame()->idx != frame)
    {
        pAnim->SetAnimationFrame(frame);
    }
    pAnim->Pause();
}

void FloorSpikeComponent::VOnAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame)
{
    if (m_bClocked)
    {
        return;
    }

    const bool isUpAnimation = pNewFrame->idx > pLastFrame->idx;
    if (isUpAnimation)
    {
        if (pNewFrame->idx == m_ActiveFrameIdx)
        {
            m_pDamageAuraComponent->SetEnabled(true);
        }
    }
    else
    {
        if (pNewFrame->idx == m_ActiveFrameIdx - 1)
        {
            m_pDamageAuraComponent->SetEnabled(false);
        }
    }

    const bool isDownAction = !isUpAnimation && pAnimation->IsAtFirstAnimFrame();
    const bool isUpAction = isUpAnimation && pAnimation->IsAtLastAnimFrame();

    if (isDownAction || isUpAction)
    {
        pAnimation->SetDelay(isUpAction ? m_TimeOn : m_TimeOff);

        SoundInfo sound;
        sound.soundVolume = 40;
        sound.setPositionEffect = true;
        sound.setDistanceEffect = true;
        sound.soundSourcePosition = m_pOwner->GetPositionComponent()->GetPosition();
        if (isUpAction && !m_ActivateSound.empty())
        {
            sound.soundToPlay = m_ActivateSound;

            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(sound)));
        }
        else if (isDownAction && !m_DeactivateSound.empty())
        {
            sound.soundToPlay = m_DeactivateSound;

            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(sound)));
        }
    }
}