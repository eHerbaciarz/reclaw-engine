#ifndef ANIMATION_H_
#define ANIMATION_H_

#include <memory>
#include <string>
#include <vector>

#include "../../SharedDefines.h"
#include <libwap.h>

class Image;
class StateArchive;
struct AnimationFrame
{
    AnimationFrame()
    {
        imageId = 0;
        imageName = "";
        idx = 0;
        duration = 0;
        eventName = "";
        hasEvent = false;
        offsetX = offsetY = 0;
    }

    uint32 imageId;
    std::string imageName;
    uint32 idx;
    uint32 duration;
    std::string eventName;
    bool hasEvent;
    // From the .ANI (position mode 1): this frame's picture is drawn so far from
    // the object's position (CLAW.EXE 0x4c8745, 0x4d3dfb; x the other way when mirrored)
    int32 offsetX, offsetY;
};

// The frames of an animation, never changed once made. Small consoles: shared
// by all the actors that have it (300 coins with nine frames each - ~0.7 KB an actor).
class AnimationFrameList
{
public:
    typedef std::vector<AnimationFrame> Frames;
    // key: what the frames were made from (empty: not shared)
    void Set(Frames&& frames, const std::string& key);
    bool UseShared(const std::string& key);
    const Frames& Get() const { static const Frames s_None; return m_pFrames ? *m_pFrames : s_None; }
    bool empty() const { return Get().empty(); }
    size_t size() const { return Get().size(); }
    const AnimationFrame& operator[](size_t i) const { return (*m_pFrames)[i]; }
    void clear() { m_pFrames.reset(); }

private:
    std::shared_ptr<const Frames> m_pFrames;
};

// AnimationComponent and Animation are tightly coupled together
class AnimationComponent;
class Animation
{
public:
    Animation();
    ~Animation();

    static std::shared_ptr<Animation> CreateAnimation(WapAni* wapAni, const char* animationName, const char* resourcePath, AnimationComponent* owner);
    static std::shared_ptr<Animation> CreateAnimation(const std::vector<AnimationFrame> &animFrames, const char* animName, AnimationComponent* owner);
    static std::shared_ptr<Animation> CreateAnimation(int numAnimFrames, int animFrameTime, const char* animName, AnimationComponent* owner);

    inline std::string GetName() const { return _name; }

    // (one of the shared frames: only read it)
    AnimationFrame* GetCurrentAnimationFrame() { return const_cast<AnimationFrame*>(_currentAnimationFrame); }

    void Update(uint32 msDiff);
    void Reset();
    void SetNextFrame();
    void SetAnimationFrame(int idx) { assert(idx < (int)_animationFrames.size()); _currentAnimationFrame = &_animationFrames[idx]; }

    void Pause() { _paused = true; }
    void Resume() { _paused = false; }
    void SetDelay(uint32 delay) { _delay = delay; }

    void SetReverseAnim(bool reverse) { _reversed = reverse; }

    const std::vector<AnimationFrame>& GetAnimFrames() const { return _animationFrames.Get(); }
    uint32 GetAnimFramesSize() const { return _animationFrames.size(); }
    bool IsAtLastAnimFrame() const { return _currentAnimationFrame->idx + 1 == _animationFrames.size(); }
    bool IsAtFirstAnimFrame() const { return _currentAnimationFrame->idx == 0; }
    bool IsPaused() const { return _paused; }

    const AnimationComponent* GetOwnerComponent() const { return m_pOwner; }

    // Save states (SaveState/ComponentStates.cpp)
    void SerializeState(StateArchive& ar);

private:
    void SetName(const char* name) { _name = name; }
    void SetOwner(AnimationComponent* owner) { assert(!m_pOwner && owner); m_pOwner = owner; }

    bool Initialize(WapAni* wapAni, const char* animationName, const char* resourcePath, AnimationComponent* owner);
    bool Initialize(const std::vector<AnimationFrame> &animFrames, const char* animationName, AnimationComponent* owner);
    bool Initialize(int numAnimFrames, int animFrameTime, const char* animName, AnimationComponent* owner);

    void PlayFrameSound(const std::string& sound);

    std::string _name;
    const AnimationFrame* _currentAnimationFrame = NoFrame();   // (a copy took 72 bytes in every actor)
    static const AnimationFrame* NoFrame() { static const AnimationFrame s_None; return &s_None; }
    int32 _currentTime;
    int32 _delay;
    bool _paused;
    bool _reversed;
    bool _isBeingReversed;

    AnimationComponent* m_pOwner;

    AnimationFrameList _animationFrames;
};

#endif