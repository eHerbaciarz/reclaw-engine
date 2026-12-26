#ifndef __LAVA_HAZARD_COMPONENT_H__
#define __LAVA_HAZARD_COMPONENT_H__

#include "../../SharedDefines.h"
#include "../ActorComponent.h"
#include "AnimationComponent.h"

// Level 14 (Temple) lava traps: LavaGeyser, LavaMouth and LavaHand.
//
// The animation plays once, then waits Pause ms and plays again. While the
// current frame is in [ActiveFrameFrom, ActiveFrameTo] Claw gets hurt when he
// touches the visible picture (shrunk by HitboxInset), so the hurting area
// follows the lava in the art without any hand-made boxes.
//
// With a TriggerArea (LavaHand) the animation only starts while Claw is inside
// it, and on ThrowFrameIdx a lava ball is lobbed at him.
class ActorRenderComponent;
class LavaHazardComponent : public ActorComponent, public AnimationObserver
{
public:
    LavaHazardComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* pData) override;
    virtual void VPostInit() override;
    virtual void VUpdate(uint32 msDiff) override;

    virtual TiXmlElement* VGenerateXml() override { assert(false && "Unimplemented"); return NULL; }

    virtual void VOnAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame) override;
    virtual void VOnAnimationLooped(Animation* pAnimation) override;

private:
    bool IsClawInTriggerArea();
    void StartCycle();
    void ThrowProjectile();
    void TryToHurtClaw();

    // XML data
    int m_StartDelay;
    int m_Pause;
    int m_ActiveFrameFrom;
    int m_ActiveFrameTo;
    Point m_HitboxInset;
    int m_Damage;
    int m_HitCooldown;
    std::string m_Sound;
    int m_SoundVolume;
    SDL_Rect m_TriggerArea;
    int m_ThrowFrameIdx;
    ActorPrototype m_ProjectileProto;
    Point m_ProjectileOffset;
    int m_ProjectileFlightTime;
    bool m_bHideWhenIdle;
    // CLAW.EXE: what hurts in each picture (0x50fc30 geyser, 0x50fe48 mouth), left, top, right, bottom
    // from the middle of the object; without them the picture itself does
    std::vector<SDL_Rect> m_HitRects;
    int m_RepeatFrom = -1, m_RepeatTo = -1;     // frames played twice (the geyser's 10-12)
    std::string m_EndSound;                     // at frame m_EndSoundFrame
    int m_EndSoundFrame = -1;
    int m_Throws = 1;                           // balls in a row, the pause after the last
    Point m_ThrowSpeed;                         // px/s, x to Claw's side (0, 0: aimed at him)
    double m_ThrowGravity = 0.0;                // px/s^2

    // Internal state
    AnimationComponent* m_pAnimationComponent;
    ActorRenderComponent* m_pARC;
    int m_StartDelayLeft;
    int m_PauseLeft;
    int m_HitCooldownLeft;
    int m_CurrentFrameIdx;
    bool m_bPlaying;
    bool m_bRepeated = false;
    int m_ThrowsLeft = 0;
    void PlayLavaSound(const std::string& path);
};


//=====================================================================================================================
// CLAW.EXE 0x48b970 "Shake" (level 12): Claw stepping into its rectangle (the WWD attack
// rectangle) shakes the view for 5 s with an earthquake sound; then it rests 7 s
//=====================================================================================================================
class ShakeAreaComponent : public ActorComponent
{
public:
    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* pData) override;
    virtual void VUpdate(uint32 msDiff) override;

private:
    int m_Left = 0, m_Top = 0, m_Right = 0, m_Bottom = 0;
    int m_Duration = 5000;
    int m_Rest = 7000;
    int m_RestLeft = 0;
};

#endif
