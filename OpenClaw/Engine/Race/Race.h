#pragma once

// Local multiplayer and network race modes.
//
//   Split screen - both players on one console, the screen split into a left
//                  (player 1, first controller) and right half (player 2,
//                  second controller). Both Captains live in the same world:
//                  treasure, crates and enemies are shared. They cannot hurt
//                  each other.
//   Battle       - both Claws fight on one level, with two extra lives each.
//   Network      - two consoles (or emulators) on the same Wi-Fi / LAN. Each
//                  runs its own copy of the level; the other player is shown
//                  as a see-through "ghost" Captain.
//   TreasureHunt - two local players collect shared treasures for 90 seconds
//                  on a small test route around the start of Level 1.
//   KingOfHill   - players contest a marked control zone on the Level 1 test board.
//   Survival     - local players face the level hazards with limited lives and no PvP.
//
// Split-screen and network races use unlimited lives and separate checkpoints.
// Battle and Survival start with two extra lives. Save states are off and the level is not saved.

#include <cstdint>
#include <string>

#include <SDL2/SDL.h>

#include "../Util/Point.h"

class BaseGameLogic;
class Actor;

namespace Race
{
    enum class Mode
    {
        None,
        SplitScreen,
        Duel,
        Battle,
        Network,
        TreasureHunt,
        KingOfHill,
        Survival,
        Coop,
        BossRush,
        HotBomb,
        SharedLoot,
        Tag,
        Crown,
    };

    struct Setup
    {
        Mode mode = Mode::None;
        int level = 1;
        uint32_t previousMs = 0;
        bool internet = false;
        bool direct = false;
        bool host = true;              // network: this console created the race
    };

    // Lobby picked a race: the next level load starts it.
    void Configure(const Setup& setup);
    // Race over or abandoned (back to the menu).
    void End();

    bool IsActive();
    bool IsSplit();
    bool IsDuel();
    bool IsBattle();
    bool IsNetwork();
    bool IsTreasureHunt();
    bool IsKingOfHill();
    bool IsSurvival();
    bool IsTeamMode();
    void OnTreasureCollected(uint32_t actorId);
    bool OnTeamDeath(uint32_t actorId);
    int NextBossLevel(int afterLevel);
    void OnMenu();
    bool TakeNextStage(Setup& setup);
    const Setup& GetSetup();

    // Level loaded: creates player 2 / the ghost, starts the countdown.
    void OnLevelLoaded(BaseGameLogic* pLogic);
    // Every game logic step (countdown, network, timers).
    void Update(BaseGameLogic* pLogic, uint32_t msDiff);

    // Called by Claw's pistol animation at the firing frame in the duel.
    // The duel simulates these shots so the moving aperture can block them.
    void OnPlayerFired(uint32_t actorId, const Point& position, bool left);

    // Called after a battle player loses their final life.
    bool OnBattlePlayerDied(uint32_t actorId, int remainingLives);
    // Called after a survival player loses their final life.
    bool OnSurvivalPlayerDied(uint32_t actorId, int remainingLives);

    // Captains taking part (actor GUIDs; 0 when absent). Index 0 = player 1.
    uint32_t GetPlayerActor(int index);
    // Network race: the opponent's ghost (0 when none).
    uint32_t GetGhostActor();
    // 0 / 1 for a racing Captain, -1 otherwise.
    int PlayerIndexOf(uint32_t actorId);

    // Respawn point of a Captain (checkpoints are per player).
    void SetSpawn(uint32_t actorId, const Point& position);
    bool GetSpawn(uint32_t actorId, Point& position);

    // A Captain touched the end of the level. Returns true when the race
    // handled it (the level must not finish the normal way).
    bool OnPlayerFinished(uint32_t actorId);

    // Draws the race overlay (timer, countdown, player name, results) for one
    // view. viewIndex: 0 = left / full screen, 1 = right half.
    void RenderOverlay(SDL_Renderer* pRenderer, int viewIndex, const SDL_Rect& viewport);

    // Text for the race results; empty while the race goes on.
    bool IsOver();
}
