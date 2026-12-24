#include "SawBladeComponent.h"
#include "../Actor.h"

#include "AuraComponents/AuraComponent.h"
#include "PositionComponent.h"

#include "../../GameApp/BaseGameApp.h"
#include "../../Events/EventMgr.h"
#include "../../Events/Events.h"

const char* SawBladeComponent::g_Name = "SawBladeComponent";

SawBladeComponent::SawBladeComponent() 
    :
    m_ActiveFrameIdx(0),
    m_DeactivateFrameIdx(0),
    m_TimeOff(0),
    m_StartDelay(0),
    m_pAnimationComponent(NULL),
    m_pDamageAuraComponent(NULL)
{

}

bool SawBladeComponent::VInit(TiXmlElement* pData)
{
    DO_AND_CHECK(ParseValueFromXmlElem(&m_UpAnimName, pData->FirstChildElement("UpAnimName")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_DownAnimName, pData->FirstChildElement("DownAnimName")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_SpinAnimName, pData->FirstChildElement("SpinAnimName")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_ActiveFrameIdx, pData->FirstChildElement("ActiveFrameIdx")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_DeactivateFrameIdx, pData->FirstChildElement("DeactivateFrameIdx")));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_TimeOff, pData->FirstChildElement("TimeOff")));
    ParseValueFromXmlElem(&m_TimeOn, pData->FirstChildElement("TimeOn"));
    ParseValueFromXmlElem(&m_UpSound, pData->FirstChildElement("ActivateSound"));
    ParseValueFromXmlElem(&m_DownSound, pData->FirstChildElement("DeactivateSound"));
    DO_AND_CHECK(ParseValueFromXmlElem(&m_StartDelay, pData->FirstChildElement("StartDelay")));

    return true;
}

void SawBladeComponent::VPostInit()
{
    m_pAnimationComponent = m_pOwner->GetRawComponent<AnimationComponent>(true);
    m_pDamageAuraComponent = m_pOwner->GetRawComponent<DamageAuraComponent>(true);
}

void SawBladeComponent::VPostPostInit()
{
    m_Clock.Init(m_StartDelay, m_TimeOn, m_TimeOff);
    m_pDamageAuraComponent->SetEnabled(false);
    m_pAnimationComponent->SetAnimation(m_UpAnimName);
    m_pAnimationComponent->PauseAnimation();
    m_pAnimationComponent->AddObserver(this);
}

void SawBladeComponent::PlaySawSound(const std::string& path)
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

void SawBladeComponent::VUpdate(uint32 msDiff)
{
    m_Clock.Update((int)msDiff);
    if (m_Phase == Phase_Off && m_Clock.IsOn())
    {
        m_Phase = Phase_Up;
        m_pAnimationComponent->SetAnimation(m_UpAnimName);
        m_pAnimationComponent->ResetAnimation();
        PlaySawSound(m_UpSound);
    }
    else if (m_Phase == Phase_On && !m_Clock.IsOn())
    {
        m_Phase = Phase_Down;
        m_pDamageAuraComponent->SetEnabled(false);
        m_pAnimationComponent->SetAnimation(m_DownAnimName);
        m_pAnimationComponent->ResetAnimation();
        PlaySawSound(m_DownSound);
    }
}

void SawBladeComponent::VOnAnimationLooped(Animation* pAnimation)
{
    const std::string& animName = pAnimation->GetName();

    if (m_Phase == Phase_Up && animName == m_UpAnimName)
    {
        // it hurts only while spinning
        m_Phase = Phase_On;
        m_pDamageAuraComponent->SetEnabled(true);
        m_pAnimationComponent->SetAnimation(m_SpinAnimName);
    }
    else if (m_Phase == Phase_Down && animName == m_DownAnimName)
    {
        // hidden: the last picture of the way down
        m_Phase = Phase_Off;
        pAnimation->SetAnimationFrame((int)pAnimation->GetAnimFramesSize() - 1);
        pAnimation->Pause();
    }
}

void SawBladeComponent::VOnAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame)
{
    /*const std::string& animName = pAnimation->GetName();

    if (animName == m_UpAnimName && pNewFrame->idx == m_ActiveFrameIdx)
    {
        m_pDamageAuraComponent->SetEnabled(true);
    }
    else if (animName == m_DownAnimName && pNewFrame->idx == m_DeactivateFrameIdx)
    {
        m_pDamageAuraComponent->SetEnabled(false);
    }*/
}