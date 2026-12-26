#pragma once

// Custom levels made for the CrazyHook mod: Lua scripts in the level's folder
// (Custom/NAME.WWD + Custom/NAME/LOGICS/*.lua), one per object logic
// ("CustomLogic" objects of the .WWD, named after the script).
//
// ReClaw runs them with its own small Lua layer: an object of a script is a
// ReClaw actor with LuaLogicComponent, whose main(self) is called every logic
// step. Built only with RECLAW_LUA (platform/cmake/OpenClawGame.cmake); without
// it such objects are left out, as before.

#include <string>
#include <libwap.h>
#include "../Actor/ActorComponent.h"
#include "../Actor/Components/RenderComponent.h"
#include "../Actor/Components/TriggerComponents/TriggerComponent.h"

class TiXmlElement;

namespace LuaLevel
{
    // Reads the scripts of a custom level; does nothing when it has none.
    void Load(const std::string& wwdPath, const WapWwd* pWwd);
    // The level is gone: scripts and their objects forgotten.
    void Unload();
    bool IsLoaded();

    // A "CustomLogic" object of the level as actor XML,
    // NULL when the level has no script of that name.
    TiXmlElement* ObjectToXml(const WwdObject* pObject);
    // OnMapLoad() of main.lua and init(self) of the objects: once all are there
    void OnLevelLoaded();
}

class PositionComponent;
class KinematicComponent;
// One object of a script: calls it every step, then draws and moves what it asks for
class LuaLogicComponent : public ActorComponent, public TriggerObserver
{
public:
    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }
    virtual ~LuaLogicComponent();

    virtual bool VInit(TiXmlElement* pData) override;
    virtual void VPostInit() override;
    virtual void VUpdate(uint32 msDiff) override;
    virtual void VOnActorEnteredTrigger(Actor* pActor, FixtureType triggerType) override;

    void SetImages(const ImageMap& images);
    bool IsClawOn() const;
    StrongActorPtr GetOwnerActor() const { return m_pOwner; }

private:
    void MakeBody(bool ground, bool hittable, const SDL_Rect& rect);

    int m_Id = 0;
    bool m_Gone = false;
    bool m_Struck = false;
    bool m_HasGround = false;
    bool m_HasHit = false;
    PositionComponent* m_pPosition = nullptr;
    ActorRenderComponent* m_pRender = nullptr;
    KinematicComponent* m_pKinematic = nullptr;
    TriggerComponent* m_pTrigger = nullptr;
};
