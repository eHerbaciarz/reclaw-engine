#ifndef ANIMATIONCOMPONENT_H_
#define ANIMATIONCOMPONENT_H_

#include <map>

#include "../../SharedDefines.h"
#include "../ActorComponent.h"
#include "Animation.h"

class Animation;
class AnimationObserver;
class AnimationSubject
{
public:
    ~AnimationSubject();

    void NotifyAnimationLooped(Animation* pAnimation);
    void NotifyAnimationStarted(Animation* pAnimation);
    void NotifyAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame);
    void NotifyAnimationPaused(Animation* pAnimation);
    void NotifyAnimationResumed(Animation* pAnimation);
    void NotifyAnimationAtLastFrame(Animation* pAnimation);
    void NotifyAnimationChanged(Animation* pOldAnimation, Animation* pNewAnimation);
    void NotifyAnimationEndedDelay(Animation* pAnimation);
    void AddObserver(AnimationObserver* pObserver);
    void RemoveObserver(AnimationObserver* pObserver);

private:
    std::vector<AnimationObserver*> m_AnimationObservers;
};

class AnimationObserver
{
public:
    virtual void VOnAnimationLooped(Animation* pAnimation) { }
    virtual void VOnAnimationStarted(Animation* pAnimation) { }
    virtual void VOnAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame) { }
    virtual void VOnAnimationPaused(Animation* pAnimation) { }
    virtual void VOnAnimationResumed(Animation* pAnimation) { }
    virtual void VOnAnimationAtLastFrame(Animation* pAnimation) { }
    virtual void VOnAnimationChanged(Animation* pOldAnimation, Animation* pNewAnimation) { }
    virtual void VOnAnimationEndedDelay(Animation* pAnimation) { }
};

struct SpecialAnimation
{
    SpecialAnimation()
    {
        frameDuration = 0;
        setPositionDelay = false;
    }

    std::string type;
    int frameDuration;
    bool setPositionDelay;
};

typedef std::map<std::string, std::shared_ptr<Animation>> AnimationMap;

class Image;
class ActorRenderComponent;
class AnimationComponent : public ActorComponent, public AnimationSubject
{
    friend class Animation;

public:
    // CLAW.EXE: frame times multiplied by this (Claw's walk: 0.9 after the
    // run build-up, 0.8 with catnip - the legs move faster)
    void SetFrameTimeScale(float scale) { m_FrameTimeScale = scale; }
    float GetFrameTimeScale() const { return m_FrameTimeScale; }
private:
    float m_FrameTimeScale = 1.0f;
public:
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;

    AnimationComponent();
    virtual ~AnimationComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* data) override;
    virtual TiXmlElement* VGenerateXml() override;

    virtual void VPostInit() override;

    virtual void VUpdate(uint32 msDiff) override;

    // API
    bool SetAnimation(const std::string& animationName);
    bool HasAnimation(std::string& animName);
    void PauseAnimation();
    void ResumeAnimation();
    void ResetAnimation();
    void SetDelay(uint32 msDelay);
    void SetReverseAnimation(bool reverse);
    inline std::shared_ptr<Animation> GetCurrentAnimation() const { return _currentAnimation; }
    inline std::string GetCurrentAnimationName() const { return _currentAnimation->GetName(); }
    bool AddAnimation(const std::string &animName, std::shared_ptr<Animation> &pAnim);
    // An animation by name, or nullptr (touch controls' icons)
    std::shared_ptr<Animation> FindAnimation(const std::string& animName) const
    {
        auto it = _animationMap.find(animName);
        return it != _animationMap.end() ? it->second : nullptr;
    }

private:

    bool m_PauseOnStart;
    bool m_PauseOnEnd;
    bool m_FramePictureSet;     // the picture of an animation frame was drawn already

    // Animation events
    void OnAnimationFrameFinished(AnimationFrame* frame);
    void OnAnimationFrameStarted(AnimationFrame* frame);
    void OnAnimationFinished();
    void OnAnimationFrameChanged(AnimationFrame* pLastFrame, AnimationFrame* pNewFrame);
    void OnAnimationLooped();
    void OnAnimationAtLastFrame();


    AnimationMap _animationMap;
    std::shared_ptr<Animation> _currentAnimation;

    // TODO: Get rid of this..
    std::vector<std::string> m_SpecialAnimationRequestList;

    std::vector<SpecialAnimation> m_SpecialAnimationList;

    std::weak_ptr<ActorRenderComponent> m_pActorRenderComponent;
};

#endif
