#include "Engine/UserInterface/GameFont.h"
#include "ClawHumanView.h"
#include "ClawGameLogic.h"
#include "ActorController.h"
#include "Engine/Race/Race.h"
#include "Engine/UserInterface/GameHUD.h"
#include "Engine/Resource/Loaders/XmlLoader.h"

//---------------------------------------------------------------------------------------------------------------------
// ClawHumanView
//---------------------------------------------------------------------------------------------------------------------

ClawHumanView::ClawHumanView(SDL_Renderer* renderer)
    : HumanView(renderer)
{
    RegisterAllDelegates();

    m_pCamera->SetSize((uint32)g_pApp->GetWindowSize().x, (uint32)g_pApp->GetWindowSize().y);

    Point startingPos = Point(400, 4500);
    m_pCamera->VSetPosition(startingPos);

    m_pFreeCameraController.reset(new MovementController(m_pCamera));

    m_pKeyboardHandler = m_pFreeCameraController;
    m_pPointerHandler = m_pFreeCameraController;
    m_pTouchHandler = m_pFreeCameraController;
    g_pApp->RegisterTouchRecognizers(*m_pFreeCameraController);
}

ClawHumanView::~ClawHumanView()
{
    RemoveAllDelegates();
}

bool ClawHumanView::VOnEvent(SDL_Event& event)
{
    if (HumanView::VOnEvent(event))
    {
        return true;
    }
    
    // Handle game specific events
    return false;
}

void ClawHumanView::VOnUpdate(uint32 msDiff)
{
    // Update engine, then game specific stuff
    HumanView::VOnUpdate(msDiff);

    // Actor controller has higher priority
    if (m_pActorController)
    {
        m_pActorController->OnUpdate(msDiff);
        if (m_pActorController2)
        {
            m_pActorController2->OnUpdate(msDiff);
        }
    }
    else if (m_pFreeCameraController)
    {
        m_pFreeCameraController->OnUpdate(msDiff);
    }
}

void ClawHumanView::VOnAttach(uint32 gameViewId, uint32 actorId)
{
    HumanView::VOnAttach(gameViewId, actorId);
}

void ClawHumanView::VSetControlledActor(uint32 actorId)
{
    m_pControlledActor = static_pointer_cast<SceneNode>(m_pScene->FindActor(actorId));

    if (!m_pControlledActor)
    {
        LOG_ERROR("Trying to assign control to invalid actor. Id: " + ToStr(actorId));
        return;
    }

    HumanView::VSetControlledActor(actorId);

    /*m_pFreeCameraController.reset(new MovementController(m_pCamera));
    m_pKeyboardHandler = m_pFreeCameraController;
    m_pPointerHandler = m_pFreeCameraController;*/

    m_pActorController.reset(new ActorController(m_pControlledActor));
    m_pKeyboardHandler = m_pActorController;
    m_pPointerHandler = m_pActorController;
    m_pTouchHandler = m_pActorController;
    m_pGamepadHandler = m_pActorController;
    g_pApp->RegisterTouchRecognizers(*m_pActorController);

    m_pCamera->SetTarget(m_pControlledActor);
}

void ClawHumanView::VCreateSecondController(uint32 actorId)
{
    shared_ptr<SceneNode> pNode = static_pointer_cast<SceneNode>(m_pScene->FindActor(actorId));
    if (!pNode)
    {
        return;
    }
    // Gamepad only: the keyboard stays with player 1.
    m_pActorController2.reset(new ActorController(pNode));
    if (m_pActorController) m_pActorController->SetDuelStationary(Race::IsDuel());
    m_pActorController2->SetDuelStationary(Race::IsDuel());
    m_pGamepadHandler2 = m_pActorController2;
}

void ClawHumanView::VDestroySecondController()
{
    if (m_pActorController) m_pActorController->SetDuelStationary(false);
    m_pActorController2.reset();
}

static shared_ptr<ScreenElementMenu> CreateIngameMenu()
{
    TiXmlElement* pXmlIngameMenuRoot = XmlResourceLoader::LoadAndReturnRootXmlElement("INGAME_MENU.XML");
    assert(pXmlIngameMenuRoot != NULL);

    shared_ptr<ScreenElementMenu> pMenu(new ScreenElementMenu(g_pApp->GetRenderer()));
    if (!pMenu->Initialize(pXmlIngameMenuRoot)) pMenu.reset();
    return pMenu;
}

void ClawHumanView::VPrepareLevelMenu()
{
    m_pIngameMenu = CreateIngameMenu();
    m_IngameMenuPrepared = m_pIngameMenu != nullptr;
    // (its pictures exist now; the letters they were made of take 1.3 MB and are
    // made again when something needs them)
    GameFont::Reset();
}

bool ClawHumanView::VLoadGameDelegate(TiXmlElement* pLevelXmlElem, LevelData* pLevelData)
{
    if (!HumanView::VLoadGameDelegate(pLevelXmlElem, pLevelData))
    {
        return false;
    }

    if (!m_pHUD->Initialize(g_pApp->GetRenderer(), m_pCamera))
    {
        LOG_ERROR("Failed to create in-game HUD");
        return false;
    }

    if (!m_IngameMenuPrepared) m_pIngameMenu = CreateIngameMenu();
    m_IngameMenuPrepared = false;
    if (!m_pIngameMenu)
    {
        LOG_ERROR("Failed to create in-game Menu");
        return false;
    }

    m_ScreenElements.push_back(m_pHUD);
    m_ScreenElements.push_back(m_pIngameMenu);
    m_pIngameMenu->VSetVisible(false);

    return true;
}

//=====================================================================================================================
// ClawHumanView: Private implementations
//=====================================================================================================================

void ClawHumanView::RegisterAllDelegates()
{

}

void ClawHumanView::RemoveAllDelegates()
{

}
