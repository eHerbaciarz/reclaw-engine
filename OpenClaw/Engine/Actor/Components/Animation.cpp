#include <map>
#include "Animation.h"
#include "AnimationComponent.h"
#include "../../Util/Util.h"

#include "PositionComponent.h"
#include "../Actor.h"

#include "../../Events/EventMgr.h"
#include "../../Events/Events.h"

#if defined(RECLAW_LOWMEM)
static std::map<std::string, std::weak_ptr<const AnimationFrameList::Frames>>& SharedFrames()
{
    static auto* s = new std::map<std::string, std::weak_ptr<const AnimationFrameList::Frames>>;
    return *s;
}
#endif

bool AnimationFrameList::UseShared(const std::string& key)
{
#if defined(RECLAW_LOWMEM)
    auto it = SharedFrames().find(key);
    if (it != SharedFrames().end())
    {
        if (auto frames = it->second.lock()) { m_pFrames = frames; return true; }
        SharedFrames().erase(it);
    }
#endif
    return false;
}

void AnimationFrameList::Set(Frames&& frames, const std::string& key)
{
    m_pFrames = std::make_shared<const Frames>(std::move(frames));
#if defined(RECLAW_LOWMEM)
    if (!key.empty()) SharedFrames()[key] = m_pFrames;
#endif
}

Animation::Animation() :
    _name("Unknown"),
    _currentTime(0),
    _delay(0),
    _paused(false),
    _reversed(false),
    _isBeingReversed(false),
    m_pOwner(NULL)
{ }

Animation::~Animation()
{
    _animationFrames.clear();
}

std::shared_ptr<Animation> Animation::CreateAnimation(WapAni* wapAni, const char* animationName, const char* resourcePath, AnimationComponent* owner)
{
    std::shared_ptr<Animation> animation{new Animation()};
    if (!animation->Initialize(wapAni, animationName, resourcePath, owner))
    {
        return nullptr;
    }

    return animation;
}

std::shared_ptr<Animation> Animation::CreateAnimation(const std::vector<AnimationFrame> &animFrames, const char* animName, AnimationComponent* owner)
{
    std::shared_ptr<Animation> animation{new Animation()};
    if (!animation->Initialize(animFrames, animName, owner))
    {
        return nullptr;
    }

    return animation;
}

std::shared_ptr<Animation> Animation::CreateAnimation(int numAnimFrames, int animFrameTime, const char* animName, AnimationComponent* owner)
{
    std::shared_ptr<Animation> animation{new Animation()};
    if (!animation->Initialize(numAnimFrames, animFrameTime, animName, owner))
    {
        return nullptr;
    }

    return animation;
}

bool Animation::Initialize(WapAni* wapAni, const char* animationName, const char* resourcePath, AnimationComponent* owner)
{
    _name = animationName;
    m_pOwner = owner;

    // (the name counts: see "jumpdynamite" below)
    const std::string sharedKey = std::string(resourcePath) + "|" + animationName;
    if (_animationFrames.UseShared(sharedKey))
    {
        _currentAnimationFrame = &_animationFrames[0];
        return true;
    }

    // Load animation frame from WapAni
    std::vector<AnimationFrame> frames;
    uint32 numAnimFrames = wapAni->animationFramesCount;
    AniAnimationFrame* aniAnimFrames = wapAni->animationFrames;
    frames.reserve(numAnimFrames);
    for (uint32 frameIdx = 0; frameIdx < numAnimFrames; ++frameIdx)
    {
        AnimationFrame animFrame;
        animFrame.idx = frameIdx;
        animFrame.meleeContact = aniAnimFrames[frameIdx].unk3 == 1;
        animFrame.imageId = aniAnimFrames[frameIdx].imageFileId;
        animFrame.imageName = "frame" + Util::ConvertToThreeDigitsString(animFrame.imageId);
        animFrame.duration = aniAnimFrames[frameIdx].duration;
        if (aniAnimFrames[frameIdx].unk2 == 1)
        {
            animFrame.offsetX = (int16_t)aniAnimFrames[frameIdx].unk4;
            animFrame.offsetY = (int16_t)aniAnimFrames[frameIdx].unk5;
        }
         
        // if pWapAni->unk0 == 1, then skip all sounds in this animation
        if (aniAnimFrames[frameIdx].eventFilePath != NULL &&
            wapAni->unk0 != 1)
        {
            std::string resourcePathStr(resourcePath);
            std::string soundPath(aniAnimFrames[frameIdx].eventFilePath);

            std::replace(soundPath.begin(), soundPath.end(), '_', '/');

            // If the sound path from ANI has "LEVEL" in it, then take the level number
            // from the animation resource path
            if (soundPath.find("LEVEL/") != std::string::npos)
            {
                soundPath = soundPath.substr(soundPath.find("/"));

                // Remove "/" at the beginning
                resourcePathStr.erase(0, 1);
                std::string rootDir = resourcePathStr.substr(0, resourcePathStr.find("/"));

                soundPath = "/" + rootDir + "/SOUNDS" + soundPath + ".WAV";
            }
            else
            {
                // Else just replace it with /[game|state|claw]/sounds/
                soundPath.insert(soundPath.find("/"), "/sounds");
                soundPath.insert(0, "/");
                soundPath += ".wav";
            }

            std::transform(soundPath.begin(), soundPath.end(), soundPath.begin(), ::tolower);

            //LOG("Sound: " + soundPath);

            animFrame.hasEvent = true;
            animFrame.eventName = soundPath;
        }
        else
        {
            animFrame.hasEvent = false;
            animFrame.eventName = "";
        }

        // HACK: For specific reason, dynamite jump throw takes too long
        if (_name == "jumpdynamite")
        {
            animFrame.duration = 60;
        }

        frames.push_back(animFrame);
    }

    if (frames.empty())
    {
        LOG_ERROR("Animation: " + _name + " has no animation frames");
        return false;
    }
    _animationFrames.Set(std::move(frames), sharedKey);

    _currentAnimationFrame = &_animationFrames[0];

    return true;
}

bool Animation::Initialize(const std::vector<AnimationFrame> &animFrames, const char* animationName, AnimationComponent* owner)
{
    if (animFrames.empty())
    {
        LOG_ERROR("Animation: " + std::string(animationName) + " has no animation frames");
        return false;
    }

    _name = animationName;
    m_pOwner = owner;
    _animationFrames.Set(std::vector<AnimationFrame>(animFrames), "");

    _currentAnimationFrame = &_animationFrames[0];

    return true;
}

bool Animation::Initialize(int numAnimFrames, int animFrameTime, const char* animName, AnimationComponent* owner)
{
    const std::string sharedKey = "cycle|" + std::to_string(numAnimFrames) + "|" + std::to_string(animFrameTime);
    const bool shared = _animationFrames.UseShared(sharedKey);
    std::vector<AnimationFrame> frames;
    if (!shared) frames.reserve(numAnimFrames);
    for (int frameIdx = 0; !shared && frameIdx < numAnimFrames; ++frameIdx)
    {
        AnimationFrame animFrame;
        animFrame.idx = frameIdx;
        animFrame.imageId = frameIdx + 1;
        animFrame.imageName = "frame" + Util::ConvertToThreeDigitsString(animFrame.imageId);
        animFrame.duration = animFrameTime;
        animFrame.hasEvent = false;
        animFrame.eventName = "";

        frames.push_back(animFrame);
    }
    if (!shared) _animationFrames.Set(std::move(frames), sharedKey);
    _name = animName;
    m_pOwner = owner;

    if (_animationFrames.empty())
    {
        LOG_ERROR("Animation: " + _name + " has no animation frames");
        return false;
    }

    _currentAnimationFrame = &_animationFrames[0];

    return true;
}

void Animation::Update(uint32 msDiff)
{
    if (_paused)
    {
        return;
    }
    
    if (_delay > 0)
    {
        _delay -= msDiff;
        if (_delay > 0)
        {
            return;
        }
        else
        {
            m_pOwner->NotifyAnimationEndedDelay(this);
            msDiff = abs(_delay);
            _delay = 0;
        }
    }

    // Hack for now
    if (_currentAnimationFrame->hasEvent)
    {
        if (_currentAnimationFrame->idx == 0 && _currentTime == 0)
        {
            PlayFrameSound(_currentAnimationFrame->eventName);
        }
    }

    _currentTime += msDiff;

    int32 currentFrameDuration = _currentAnimationFrame->duration;
    if (m_pOwner && m_pOwner->GetFrameTimeScale() != 1.0f)
    {
        currentFrameDuration = (int32)(currentFrameDuration * m_pOwner->GetFrameTimeScale());
    }
    if (_currentTime >= currentFrameDuration)
    {
        _currentTime = _currentTime - currentFrameDuration;

        if (m_pOwner)
        {
            m_pOwner->OnAnimationFrameFinished(GetCurrentAnimationFrame());
        }

        SetNextFrame();
    }
}

void Animation::Reset()
{
    _currentAnimationFrame = &_animationFrames[0];
    _delay = 0;
    _currentTime = 0;
    _paused = false;
}

void Animation::SetAnimationFrame(int idx)
{
    assert(idx >= 0 && idx < (int)_animationFrames.size());
    _currentAnimationFrame = &_animationFrames[idx];
    if (m_pOwner)
    {
        m_pOwner->OnAnimationFrameStarted(GetCurrentAnimationFrame());
    }
}

void Animation::SetNextFrame()
{
    uint32 countAnimationFrames = _animationFrames.size();

    bool looped = false;
    // Certain animations play in loop while being reversed - e.g.: 0,1,2,3,4,3,2,1,0,1,....
    if (_reversed)
    {
        if (_currentAnimationFrame->idx == (_animationFrames.size() - 1))
        {
            _isBeingReversed = true;
            looped = true;
        }
        else if (_isBeingReversed && _currentAnimationFrame->idx == 0)
        {
            _isBeingReversed = false;
            looped = true;
        }
    }
    else
    {
        if (IsAtLastAnimFrame())
        {
            looped = true;
        }
        // If next frame will be last
        else if (_currentAnimationFrame->idx + 2 == _animationFrames.size())
        {
            m_pOwner->OnAnimationAtLastFrame();
        }
    }

    int32 delta = 0;
    _isBeingReversed ? delta-- : delta++;

    // (observers only read it)
    AnimationFrame* lastAnimFrame = const_cast<AnimationFrame*>(&_animationFrames[_currentAnimationFrame->idx]);
    _currentAnimationFrame = &_animationFrames[(_currentAnimationFrame->idx + delta) % countAnimationFrames];    

    m_pOwner->OnAnimationFrameStarted(GetCurrentAnimationFrame());

    m_pOwner->OnAnimationFrameChanged(lastAnimFrame, GetCurrentAnimationFrame());
    if (looped)
    {
        m_pOwner->OnAnimationLooped();
    }

    if (_currentAnimationFrame->idx != 0 && _currentAnimationFrame->hasEvent)
    {
        PlayFrameSound(_currentAnimationFrame->eventName);
    }
}

void Animation::PlayFrameSound(const std::string& sound)
{
    assert(m_pOwner && m_pOwner->m_pOwner && m_pOwner->m_pOwner->GetPositionComponent());

    SoundInfo soundInfo(sound);
    soundInfo.setDistanceEffect = true;
    soundInfo.soundSourcePosition = m_pOwner->m_pOwner->GetPositionComponent()->GetPosition();
    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
        new EventData_Request_Play_Sound(soundInfo)));
}
