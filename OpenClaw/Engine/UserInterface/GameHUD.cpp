#include "SecondScreen.h"
#include "GameHUD.h"
#include "../GameApp/BaseGameApp.h"
#include "../Resource/ResourceCache.h"
#include "../Scene/SceneNodes.h"
#include "../Resource/Loaders/PidLoader.h"
#include "../Graphics2D/Image.h"
#include "../UserInterface/HumanView.h"

#include <SDL2/SDL_ttf.h>

//=============================================================================
// List of exposed HUD elements from scene:
//
// INGAME: 
//
// "score"     - treasure chest in upper left corner
// "stopwatch" - stopwatch under treasure chest in upper left corner - not visible by default
// "health"    - pumping heart in upper right corner
// "pistol"    - ammo  
// "magic"     - ammo
// "dynamite"  - ammo
// "lives"     - claw's head under ammo in upper right corner
//
// IN MAIN MENU:
// ??
//=============================================================================

// The widest group of columns with anything in it: a stray pixel beside the
// digit, behind an empty column, is left out.
static DigitColumns MeasureDigit(const WapPid* pid)
{
    DigitColumns best;
    int start = -1;
    for (int x = 0; x <= (int)pid->width; ++x)
    {
        bool filled = false;
        for (int y = 0; x < (int)pid->width && y < (int)pid->height && !filled; ++y)
        {
            filled = pid->colors[y * pid->width + x].a > 128;
        }

        if (filled && start < 0) { start = x; }
        else if (!filled && start >= 0)
        {
            if (x - start > best.x1 - best.x0) { best.x0 = start; best.x1 = x; }
            start = -1;
        }
    }
    return best;
}

// Draws a digit in the middle of its cell. Cells have a fixed width, so the
// place of a digit does not depend on how wide its own picture is.
static void DrawDigit(SDL_Renderer* pRenderer, SDL_Texture* pTexture, int width, int height,
    const DigitColumns& columns, int cellX, int cellWidth, int y)
{
    int x0 = columns.x0, x1 = columns.x1;
    if (x1 <= x0 || x1 > width) { x0 = 0; x1 = width; }

    // (the texture is bigger than the picture with a pixel filter on)
    int texW = width, texH = height;
    SDL_QueryTexture(pTexture, NULL, NULL, &texW, &texH);

    SDL_Rect src = { x0 * texW / width, 0, (x1 - x0) * texW / width, texH };
    SDL_Rect dst = { cellX + (cellWidth - (x1 - x0)) / 2, y, x1 - x0, height };
    SDL_RenderCopy(pRenderer, pTexture, &src, &dst);
}

// Measured once for each picture (the image itself does not keep its pixels).
static DigitColumns GetDigitColumns(const std::string& path)
{
    static std::map<std::string, DigitColumns> s_Columns;
    auto it = s_Columns.find(path);
    if (it != s_Columns.end()) { return it->second; }

    DigitColumns columns;
    std::vector<char> raw;
    if (g_pApp->GetResourceCache()->ReadRaw(path, raw) && !raw.empty())
    {
        if (WapPid* pid = WAP_PidLoadFromData(raw.data(), raw.size(), g_pApp->GetCurrentPalette()))
        {
            columns = MeasureDigit(pid);
            WAP_PidDestroy(pid);
        }
    }
    s_Columns[path] = columns;
    return columns;
}

static const int HEALTH_CELL_WIDTH = 12;
static const int AMMO_CELL_WIDTH = 8;
static const int LIVES_CELL_WIDTH = 7;

ScreenElementHUD::ScreenElementHUD()
    :
    m_IsVisible(true),
    m_pPositionTexture(NULL),
    m_pBossBarTexture(NULL)
{
    IEventMgr::Get()->VAddListener(MakeDelegate(this, &ScreenElementHUD::BossHealthChangedDelegate), EventData_Boss_Health_Changed::sk_EventType);
    IEventMgr::Get()->VAddListener(MakeDelegate(this, &ScreenElementHUD::BossFightEndedDelegate), EventData_Boss_Fight_Ended::sk_EventType);
}

ScreenElementHUD::~ScreenElementHUD()
{
    IEventMgr::Get()->VRemoveListener(MakeDelegate(this, &ScreenElementHUD::BossHealthChangedDelegate), EventData_Boss_Health_Changed::sk_EventType);
    IEventMgr::Get()->VRemoveListener(MakeDelegate(this, &ScreenElementHUD::BossFightEndedDelegate), EventData_Boss_Fight_Ended::sk_EventType);

    m_HUDElementsMap.clear();

    SDL_DestroyTexture(m_pPositionTexture);
    SDL_DestroyTexture(m_pBossBarTexture);
}

bool ScreenElementHUD::Initialize(SDL_Renderer* pRenderer, shared_ptr<CameraNode> pCamera)
{
    m_pRenderer = pRenderer;
    m_pCamera = pCamera;

    for (uint32 i = 0; i < SCORE_NUMBERS_COUNT; i++)
    {
        m_ScoreNumbers[i] = PidResourceLoader::LoadAndReturnImage("/game/images/interface/scorenumbers/000.pid", g_pApp->GetCurrentPalette());
    }

    for (uint32 i = 0; i < STOPWATCH_NUMBERS_COUNT; i++)
    {
        m_StopwatchNumbers[i] = PidResourceLoader::LoadAndReturnImage("/game/images/interface/scorenumbers/000.pid", g_pApp->GetCurrentPalette());
    }

    for (uint32 i = 0; i < HEALTH_NUMBERS_COUNT; i++)
    {
        m_HealthNumbers[i] = PidResourceLoader::LoadAndReturnImage("/game/images/interface/healthnumbers/000.pid", g_pApp->GetCurrentPalette());
        m_HealthColumns[i] = GetDigitColumns("/game/images/interface/healthnumbers/000.pid");
    }

    for (uint32 i = 0; i < AMMO_NUMBERS_COUNT; i++)
    {
        m_AmmoNumbers[i] = PidResourceLoader::LoadAndReturnImage("/game/images/interface/smallnumbers/000.pid", g_pApp->GetCurrentPalette());
        m_AmmoColumns[i] = GetDigitColumns("/game/images/interface/smallnumbers/000.pid");
    }

    for (uint32 i = 0; i < LIVES_NUMBERS_COUNT; i++)
    {
        m_LivesNumbers[i] = PidResourceLoader::LoadAndReturnImage("/game/images/interface/smallnumbers/000.pid", g_pApp->GetCurrentPalette());
        m_LivesColumns[i] = GetDigitColumns("/game/images/interface/smallnumbers/000.pid");
    }

    return true;
}

void ScreenElementHUD::VOnLostDevice()
{

}

void ScreenElementHUD::VOnRender(uint32 msDiff)
{
    Point scale = g_pApp->GetScale();
    int cameraWidth = m_pCamera->GetWidth();

    // 3DS: treasure, health, ammo, lives and the stopwatch are on the bottom
    // screen (SecondScreen); the boss bar stays here.
    const bool hudBelow = SecondScreen::ShowsHud();

    if (!hudBelow && IsElementVisible("score"))
    {
        // Render score numbers
        for (int i = 0; i < SCORE_NUMBERS_COUNT; i++)
        {
            SDL_Rect renderRect = { 40 + i * 13, 5, m_ScoreNumbers[i]->GetWidth(), m_ScoreNumbers[i]->GetHeight() };
            SDL_RenderCopy(m_pRenderer, m_ScoreNumbers[i]->GetTexture(), NULL, &renderRect);
        }
    }

    if (!hudBelow && IsElementVisible("health"))
    {
        // Render health numbers
        for (int i = 0; i < HEALTH_NUMBERS_COUNT; i++)
        {
            DrawDigit(m_pRenderer, m_HealthNumbers[i]->GetTexture(),
                m_HealthNumbers[i]->GetWidth(), m_HealthNumbers[i]->GetHeight(), m_HealthColumns[i],
                (int)(cameraWidth / scale.x) - 60 + i * HEALTH_CELL_WIDTH, HEALTH_CELL_WIDTH,
                2 + m_HealthNumbers[i]->GetOffsetY());
        }
    }

    if (!hudBelow && (IsElementVisible("pistol") || IsElementVisible("dynamite") || IsElementVisible("magic")))
    {
        // Render ammo numbers
        for (int i = 0; i < AMMO_NUMBERS_COUNT; i++)
        {
            DrawDigit(m_pRenderer, m_AmmoNumbers[i]->GetTexture(),
                m_AmmoNumbers[i]->GetWidth(), m_AmmoNumbers[i]->GetHeight(), m_AmmoColumns[i],
                (int)(cameraWidth / scale.x) - 46 + i * AMMO_CELL_WIDTH, AMMO_CELL_WIDTH,
                43 + m_AmmoNumbers[i]->GetOffsetY());
        }
    }

    if (!hudBelow && IsElementVisible("lives"))
    {
        // Render lives numbers
        for (int i = 0; i < LIVES_NUMBERS_COUNT; i++)
        {
            DrawDigit(m_pRenderer, m_LivesNumbers[i]->GetTexture(),
                m_LivesNumbers[i]->GetWidth(), m_LivesNumbers[i]->GetHeight(), m_LivesColumns[i],
                (int)(cameraWidth / scale.x) - 36 + i * LIVES_CELL_WIDTH, LIVES_CELL_WIDTH,
                71 + m_LivesNumbers[i]->GetOffsetY());
        }
    }

    if (!hudBelow && IsElementVisible("stopwatch"))
    {
        // Render stopwatch numbers
        for (int i = 0; i < STOPWATCH_NUMBERS_COUNT; i++)
        {
            SDL_Rect renderRect = { 40 + i * 13, 45, m_StopwatchNumbers[i]->GetWidth(), m_StopwatchNumbers[i]->GetHeight() };
            SDL_RenderCopy(m_pRenderer, m_StopwatchNumbers[i]->GetTexture(), NULL, &renderRect);
        }
    }

    if (m_pPositionTexture)
    {
        SDL_Rect renderRect;
        SDL_QueryTexture(m_pPositionTexture, NULL, NULL, &renderRect.w, &renderRect.h);
        renderRect.x = (int)(m_pCamera->GetWidth() / scale.x - renderRect.w - 1);
        renderRect.y = (int)(m_pCamera->GetHeight() / scale.y - renderRect.h - 1);
        SDL_RenderCopy(m_pRenderer, m_pPositionTexture, NULL, &renderRect);
    }

    if (m_pBossBarTexture)
    {
        Point pos;
        // (the camera's size: in classic 4:3 it is narrower than the window)
        Point windowSize = Point(m_pCamera->GetWidth(), m_pCamera->GetHeight());
        Point windowScale = g_pApp->GetScale();

        pos.Set(
            (((windowSize.x * 0.5) / windowScale.x) - 114),
            ((windowSize.y * 0.8) / windowScale.y) - 3);

        SDL_Rect renderRect;
        SDL_QueryTexture(m_pBossBarTexture, NULL, NULL, &renderRect.w, &renderRect.h);
        renderRect.x = pos.x;
        renderRect.y = pos.y;
        SDL_RenderCopy(m_pRenderer, m_pBossBarTexture, NULL, &renderRect);
    }
}

void ScreenElementHUD::VOnUpdate(uint32 msDiff)
{
    UpdateCameraPosition();
}

bool ScreenElementHUD::VOnEvent(SDL_Event& evt)
{
    return false;
}

static void SetImageText(uint32 newValue, uint32 divider, shared_ptr<Image>* pField, uint32 fieldSize, std::string textResourcePrefixPath, DigitColumns* pColumns = NULL)
{
    for (uint32 i = 0; i < fieldSize; i++)
    {
        uint32 num = (newValue / divider) % 10;
        std::string numStr = ToStr(num);
        std::string resourcePath = textResourcePrefixPath + numStr + ".pid";
        pField[i] = PidResourceLoader::LoadAndReturnImage(resourcePath.c_str(), g_pApp->GetCurrentPalette());
        if (pColumns) { pColumns[i] = GetDigitColumns(resourcePath); }
        divider /= 10;

        if (num == 1)
        {
            pField[i]->SetOffset(4, 0);
        }
    }
}

void ScreenElementHUD::UpdateScore(uint32 newScore)
{
    SetImageText(newScore, 10000000, m_ScoreNumbers, SCORE_NUMBERS_COUNT, "/game/images/interface/scorenumbers/00");
}

void ScreenElementHUD::UpdateHealth(uint32 newHealth)
{
    if (newHealth > 999)
    {
        LOG_WARNING("Health was to be updated to: " + ToStr(newHealth) + ". Clamping to 999. This should be handled by logic before it got here !");
        newHealth = 999;
    }

    SetImageText(newHealth, 100, m_HealthNumbers, HEALTH_NUMBERS_COUNT, "/game/images/interface/healthnumbers/00", m_HealthColumns);
}

void ScreenElementHUD::ChangeAmmoType(AmmoType newAmmoType)
{
    
}

void ScreenElementHUD::UpdateAmmo(uint32 newAmmo)
{
    if (newAmmo > 99)
    {
        LOG_WARNING("Ammo was to be updated to: " + ToStr(newAmmo) + ". Clamping to 99. This should be handled by logic before it got here !");
        newAmmo = 99;
    }

    SetImageText(newAmmo, 10, m_AmmoNumbers, AMMO_NUMBERS_COUNT, "/game/images/interface/smallnumbers/00", m_AmmoColumns);
}

void ScreenElementHUD::UpdateLives(uint32 newLives)
{
    if (newLives > 9)
    {
        LOG_WARNING("Lives were to be updated to: " + ToStr(newLives) + ". Clamping to 9. This should be handled by logic before it got here !");
        newLives = 9;
    }

    SetImageText(newLives, 1, m_LivesNumbers, LIVES_NUMBERS_COUNT, "/game/images/interface/smallnumbers/00", m_LivesColumns);
}

void ScreenElementHUD::UpdateStopwatchTime(uint32 newTime)
{
    SetImageText(newTime, 100, m_StopwatchNumbers, STOPWATCH_NUMBERS_COUNT, "/game/images/interface/scorenumbers/00");
}

void ScreenElementHUD::UpdateCameraPosition()
{
    if (m_pPositionTexture)
    {
        SDL_DestroyTexture(m_pPositionTexture);
        m_pPositionTexture = NULL;
    }

    if (!g_pApp->GetGlobalOptions()->showPosition)
    {
        return;
    }

    Point scale = g_pApp->GetScale();

    Point cameraCenter = Point(m_pCamera->GetPosition().x + (int)((m_pCamera->GetWidth() / 2) / scale.x),
        m_pCamera->GetPosition().y + (int)((m_pCamera->GetHeight() / 2) / scale.y));

    std::string positionString = "Position: [X = " + ToStr((int)cameraCenter.x) +
        ", Y = " + ToStr((int)cameraCenter.y) + "]";

    SDL_Surface* pPositionSurface = TTF_RenderText_Blended(g_pApp->GetConsoleFont(), positionString.c_str(), { 255, 255, 255, 255 });
    m_pPositionTexture = SDL_CreateTextureFromSurface(m_pRenderer, pPositionSurface);
    SDL_FreeSurface(pPositionSurface);
}

bool ScreenElementHUD::SetElementVisible(const std::string& element, bool visible)
{
    auto iter = m_HUDElementsMap.find(element);
    if (iter != m_HUDElementsMap.end())
    {
        iter->second->SetVisible(visible);
        return true;
    }

    return false;
}

bool ScreenElementHUD::IsElementVisible(const std::string& element)
{
    auto iter = m_HUDElementsMap.find(element);
    if (iter != m_HUDElementsMap.end())
    {
        return iter->second->IsVisible(NULL);
    }

    return false;
}

void ScreenElementHUD::BossHealthChangedDelegate(IEventDataPtr pEvent)
{
    shared_ptr<EventData_Boss_Health_Changed> pCastEventData =
        static_pointer_cast<EventData_Boss_Health_Changed>(pEvent);

    if (pCastEventData->GetNewHealthLeft() <= 0)
    {
        SDL_DestroyTexture(m_pBossBarTexture);
        m_pBossBarTexture = NULL;
        return;
    }

    const int FULL_LENGTH = 228;

    int length = (int)(((float)pCastEventData->GetNewHealthPercentage() / 100.0f) * FULL_LENGTH);

    if (m_pBossBarTexture)
    {
        SDL_DestroyTexture(m_pBossBarTexture);
    }

    m_pBossBarTexture = Util::CreateSDLTextureRect(length, 7, COLOR_RED, m_pRenderer);
}

void ScreenElementHUD::BossFightEndedDelegate(IEventDataPtr pEvent)
{
    LOG("GOTIT!");
    if (m_pBossBarTexture)
    {
        SDL_DestroyTexture(m_pBossBarTexture);
        m_pBossBarTexture = NULL;
    }
}
