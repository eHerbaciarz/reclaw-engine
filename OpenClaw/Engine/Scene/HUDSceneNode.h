#ifndef __HUDSCENENODE_H__
#define __HUDSCENENODE_H__

#include "../SharedDefines.h"
#include "../Scene/SceneNodes.h"

class SDL2HUDSceneNode : public SceneNode
{
public:
    SDL2HUDSceneNode(const uint32 actorId,
        BaseRenderComponent* pRenderComponent,
        RenderPass renderPass,
        Point position,
        bool visible);

    virtual ~SDL2HUDSceneNode();

    // Interface overrides
    virtual void VRender(Scene* pScene);
    virtual bool IsVisible(Scene* pScene) const { return m_IsActive && !s_bHideAll; }

    // Split-screen race: the classic HUD is replaced by a per-player overlay.
    static bool s_bHideAll;
    virtual void SetVisible(bool visible) { m_IsActive = visible; }

    // Position as a part of the screen (0..1), worked out on every frame, so
    // it follows the zoom and the window size (the boss bar's frame).
    void SetScreenProportion(const Point& proportion) { m_ScreenProportion = proportion; m_IsProportional = true; }

protected:
    bool m_IsActive;
    bool m_IsProportional = false;
    Point m_ScreenProportion;
};

#endif