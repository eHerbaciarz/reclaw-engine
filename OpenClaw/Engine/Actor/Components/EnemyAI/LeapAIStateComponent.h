#ifndef __LEAP_AI_STATE_COMPONENT_H__
#define __LEAP_AI_STATE_COMPONENT_H__

#include "EnemyAIStateComponent.h"

// A boss's leap as CLAW.EXE does it: a ballistic jump (lowest launch speed
// for the distance, gravity 2000 px/s^2) to a spot found relative to Claw
// on the same floor height.
//   Mode "Over" (Raux, 0x481ba0): when Claw is behind him, over Claw to
//                land just past him.
//   Mode "Away" (Katherine, 0x456550): a flip that puts 200-400 px between
//                her and Claw, on her side.
// <Chance> percent per <CheckEveryMs> while the trigger holds, then at
// least <CooldownMs> before the next one.
class LeapAIStateComponent : public BaseEnemyAIStateComponent
{
public:
    LeapAIStateComponent();
    virtual ~LeapAIStateComponent() { }

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VDelegateInit(TiXmlElement* pData) override;
    virtual void VUpdate(uint32 msDiff) override;
    virtual void VOnStateEnter(BaseEnemyAIStateComponent* pPreviousState) override;
    virtual void VOnStateLeave(BaseEnemyAIStateComponent* pNextState) override;
    virtual EnemyAIState VGetStateType() const override { return EnemyAIState_Leap; }
    virtual bool VCanEnter() override;

    // Another state asks for the leap now (Raux's LS_HOME rolls it): true if it starts;
    // anyRange: also with Claw nearer than <ClawMinRange> (his reaction to a blow)
    bool Request(bool anyRange = false);

private:
    bool FindTarget(double& outX);
    bool m_AnyRange = false;

    std::string m_Mode;
    std::string m_Animation;
    std::string m_Sound;
    int m_MinDistance;
    int m_MaxDistance;
    int m_Chance;
    int m_CheckEveryMs;
    int m_CooldownMs;
    bool m_NeedClawOnGround = true;
    bool m_TargetOnFloor = false;     // land anywhere with floor under it (not just the patrol path)   // "Over": only over a Claw on the ground (LaRaux)
    int m_ContactDamage = 0;  // CLAW.EXE LaRaux: coming down on Claw during LS_JUMPOVER hurts him
    bool m_ContactHit = false;
    int m_ClawMinRange = 0;   // Claw at least this far (Raux: 150 - his "zone 2")
    int m_ClawMaxRange = 300;
    // Katherine (0x456060): rolled when Claw starts a blow facing her
    bool m_OnClawAttack = false;
    bool m_ClawWasAttacking = false;
    // Mode "Back" (LS_JUMPBACK 0x44fe20 of Mercat 0x462a40 and the level 12 siren 0x48d380):
    // <MinDistance> px back from where it stands at Claw's blow; the chance falls after each try
    void UpdateJumpBack(int msDiff);
    int m_ChanceStep = 0;
    // LS_HOME after a jump or a hit: this long before the next attack (0x462b40)
    int m_RestMinMs = 0, m_RestMaxMs = 0;
    bool m_bWasHurt = false;
    void Rest();
    SoundList m_SpeechSounds;

    int m_CheckMs;
    int m_CooldownLeftMs;
    bool m_bWantLeap;
    double m_PlannedX;

    // flight
    Point m_Start;
    double m_Vx, m_Vy, m_Duration, m_Time, m_TargetX;
};

// CLAW.EXE's generic enemy steps that Raux uses (0x481a60 decides):
//   Claw within <NearRange> px: <BackChance>% "MOVEBACK" (0x4407a0) - walks
//     75-125 px away from Claw, still facing him;
//   Claw within <MidRange> px: <AheadChance>% "MOVEAHEAD" (0x440a70) -
//     40-80 px toward him; both at 150 px/s, only onto floor.
class StepAIStateComponent : public BaseEnemyAIStateComponent
{
public:
    StepAIStateComponent();
    virtual ~StepAIStateComponent() { }

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VDelegateInit(TiXmlElement* pData) override;
    virtual void VUpdate(uint32 msDiff) override;
    virtual void VOnStateEnter(BaseEnemyAIStateComponent* pPreviousState) override;
    virtual void VOnStateLeave(BaseEnemyAIStateComponent* pNextState) override;
    virtual EnemyAIState VGetStateType() const override { return EnemyAIState_Step; }
    virtual bool VCanEnter() override { return m_IsActive || m_bWant; }

private:
    bool Plan();

    std::string m_Animation;
    int m_NearRange = 100, m_BackChance = 50, m_BackMin = 75, m_BackMax = 125;
    int m_MidRange = 150, m_AheadChance = 17, m_AheadMin = 40, m_AheadMax = 80;
    double m_Speed = 150.0;
    int m_CheckEveryMs = 500;

    int m_CheckMs = 0;
    bool m_bWant = false;
    double m_TargetX = 0.0, m_Dir = 0.0;
    bool m_FaceRight = false;
    int m_TimeLeft = 0;
};

// LaRaux's fight as CLAW.EXE decides it (docs/ORYGINAL_BOSSOWIE.md): after every
// action one frame of LS_HOME rolls the next one from where Claw is -
//   zone 4 (< 100 px): half the time LS_MOVEBACK, else LS_STRIKE
//   zone 3 (100-150):  r = rand % 121: < 100 LS_STRIKE, < 120 LS_MOVEAHEAD, else base
//   zone 2 (150-300):  r < 20 LS_JUMPOVER (the Leap state), else base
//   base LS_HOME (0x44f210, r = rand % 421): zone 0/1 LS_FASTADVANCE, 2 LS_ADVANCE,
//     3/4 LS_STRIKE if r < 100, else LS_PAUSE 300-600 ms
// Walks: LS_ADVANCE 58 px/s and LS_FASTADVANCE 112 px/s until Claw's zone changes,
// steps 145 px/s, a blow lasts its animation (400 ms).
class RauxMovesAIStateComponent : public BaseEnemyAIStateComponent
{
public:
    RauxMovesAIStateComponent();
    virtual ~RauxMovesAIStateComponent() { }

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VDelegateInit(TiXmlElement* pData) override;
    virtual void VUpdate(uint32 msDiff) override;
    virtual void VOnStateEnter(BaseEnemyAIStateComponent* pPreviousState) override;
    virtual void VOnStateLeave(BaseEnemyAIStateComponent* pNextState) override;
    virtual EnemyAIState VGetStateType() const override { return EnemyAIState_RauxMoves; }
    virtual bool VCanEnter() override;

    // the boss fight (or the intro part he fights in) on / off
    void SetEnabled(bool enabled) { m_Enabled = enabled; }

    // Gabriel's pirate (0x4866e0 / 0x486720): runs left at 480 px/s until jumpX, then jumps
    // down to the deck; his own LS_HOME starts when he lands
    void StartArrival(double jumpX) { m_Arrival = Arrival_Run; m_ArrivalJumpX = jumpX; }
    bool IsArriving() const { return m_Arrival != Arrival_None; }

private:
    enum Act { Act_Home, Act_Advance, Act_FastAdvance, Act_MoveAhead, Act_MoveBack, Act_Strike, Act_Pause,
               Act_Idle, Act_Jump, Act_JumpBack, Act_Pacing, Act_Fire,
               Act_Run, Act_Magic, Act_StartHug, Act_Hug, Act_Sing };

    int Zone(double& dx);
    int RawZone(double& dx);   // -2: Claw in none of the rectangles
    bool ClawBlowStarts();
    bool IsRaux() const { return !m_Officer && !m_Katherine && !m_Wolvington && !m_Marrow; }
    // answers Claw's swing on the game's 100 ms clock, which no state change starts anew
    bool AnswersOnTick() const { return IsRaux() || m_Katherine || m_Marrow; }
    void StartFlight(Act act, double dx);
    void Home();
    void BaseHome(int zone);
    bool Start(Act act, double dx);   // false: a step that does not fit his range (CLAW.EXE: stays in LS_HOME)
    void Face(double dx);
    void OfficerHome(int zone, double dx);
    enum Arrival { Arrival_None, Arrival_Run, Arrival_Jump };
    Arrival m_Arrival = Arrival_None;
    double m_ArrivalJumpX = 0.0;
    void UpdateArrival(int msDiff);
    // <HomeMode>Marrow</HomeMode> (0x45b6b0), r = rand % 121 / 100: Claw 100-300 px away -
    // the knife under 100, under 120 a step ahead; within 100 px - 40 % a step back, else the
    // knife. In sight (0x4ce620, 50 px up / down, on the screen) he fires instead when the
    // pistol is ready again, 1-4 s after the last shot (0x45bf90). Out of sight LS_IDLE, from
    // 1 s on 5 % a tick to pacing (0x45bb90); both end only when he can see Claw.
    bool m_Marrow = false;
    void MarrowHome(int zone, double dx);
    void MarrowLedge();                   // the ledge he stands on, now
    int m_LedgeLeft = 0, m_LedgeRight = 0;
    ActorPrototype m_FireProto = ActorPrototype_None;
    void StartPacing();
    void StartOfficerIdle(bool speech = true);
    bool ClawDucking();
    // his range: the patrol component's, or (officers) the level's MinX / MaxX as CLAW.EXE
    int GetLeftPatrolBorder();
    int GetRightPatrolBorder();
    bool Awake();      // CLAW.EXE moves him
    bool OnScreen();   // near enough to be shot at

    // <HomeMode>Officer</HomeMode>: the common enemy of CLAW.EXE as the officers use it -
    // LS_HOME (0x465510) strikes whenever Claw is in a zone, else LS_PACING (0x4505a0 /
    // 0x450730) to and fro along his range at 120 px/s; at an end of it half the times
    // LS_IDLE (0x465600 / 0x4656c0: a new stand animation every second, after 4 s 20 % a
    // frame back to pacing); a low blow when Claw ducks (0x4653e0)
    bool m_Officer = false;               // the common enemy (officers and soldiers)
    // <HomeMode>Soldier</HomeMode> (0x48e740): Claw within 80 px - a blow; else, Claw in
    // sight and within 50 px up / down on the screen - a shot (LS_FIRING 0x48ec70, no sooner
    // than 500 ms after the last one), not in sight - LS_IDLE (0x48e920 / 0x48e9a0: two
    // stand animations by the second, after 4 s 5 % a tick back to pacing)
    bool m_Soldier = false;
    // <HomeMode>Katherine</HomeMode> (0x4562b0): Claw within 50 px - half the times a step
    // back, else the stab (STRIKE2); within 200 px - on CLAW.EXE's 100 ms tick 40 % the whip
    // (STRIKE1), 20 % a flip over Claw (LS_JUMP 0x456550, LeapAIStateComponent), else wait;
    // farther - the base LS_HOME
    bool m_Katherine = false;
    void KatherineHome(int zone, double dx);
    // The other enemies on the common class, each with its own LS_HOME:
    // <HomeMode>Guard</HomeMode> (0x49b060), Pirate (0x485fd0), Hook (0x4368d0), Bear (0x40abe0).
    // Pacing and LS_IDLE as the officers'.
    // <HomeMode>CutThroat</HomeMode> (0x439e60), Thief (0x488ef0), Siren (0x48d460 / 0x48d500),
    // Mercat (0x462b40 / 0x462ba0)
    enum CommonMode { Common_None, Common_Guard, Common_Pirate, Common_Hook, Common_Bear,
                      Common_CutThroat, Common_Thief, Common_Siren, Common_Mercat };
    CommonMode m_Common = Common_None;
    void CommonHome(int zone, double dx);
    void Wait();                          // stays in LS_HOME, decided again the next frame
    void CommonStrike(double dx, int cooldownMs, bool closeOne = false);
    bool StrikeReady() const { return m_SinceStrikeMs >= m_StrikeCooldownMs; }
    void UpdateGuardIdle();
    bool SeesFirst() const { return m_Common == Common_CutThroat || m_Common == Common_Thief; }
    void CutThroatHome(int zone, double dx);
    void ThiefHome(int zone, double dx);
    void SirenHome(int zone, double dx);
    void MercatHome(int zone, double dx);
    // LS_SINGING (0x48d640 / 0x48d7b0): 4 notes, one every 300 ms, for as long as her call
    // sounds; again no sooner than 4 s after the last one began
    void UpdateSinging(int msDiff);
    std::string m_SingSound;
    int m_SingLeftMs = 0, m_SingShots = 0, m_SingShotMs = 0;
    bool m_bSingOn = false, m_bWaited = false;
    int m_DodgeChanceFull = 0;
    // LS_JUMPBACK at Claw's blow (0x485d90, 0x49ae30, 0x48d380): chance in %, 30 less after each
    int m_DodgeChance = 0, m_DodgeCooldownMs = 0;
    SoundList m_DodgeSpeech;
    int m_Idle2DelayMs = -1;
    int m_SinceStrikeMs = 1000000, m_StrikeCooldownMs = 0;
    int m_NearLevel = -1;                 // half height of zone 4 (-1: as the others)
    double m_StrikeTimeScale = 1.0;
    // the bear's hug: LS_STARTHUG, then LS_HUG up to 3 s, 1 health every 100 ms, until 10 button presses
    bool StartHug();
    void UpdateHug(int msDiff);
    void EndHug();
    std::string m_HugStartAnim = "strike2", m_HugAnim = "strike3", m_HugStartSound, m_HugSound;
    int m_HugMs = 0, m_HugDamageMs = 0, m_SinceHugMs = 1000000;
    bool m_bHugging = false;
    bool m_TickNow = false;
    // <HomeMode>Wolvington</HomeMode> (docs/ORYGINAL_BOSSOWIE.md; class 0x4a3830, LS_HOME
    // 0x4a44d0). On CLAW.EXE's 100 ms tick, r = rand % 1000:
    //   Claw 56-500 px away: < 100 magic, < 300 run and uppercut, else LS_ADVANCE;
    //   within 56 px: < 500 a blow (the uppercut, the low sword when Claw ducks), else -
    //     and on every frame between ticks - LS_MOVEBACK;
    // advancing (0x4a4e20): on the tick 1 % magic, 1 % run;
    // magic (0x4a4600): one shot at a time, k = rand % 4: low if k is odd, the last if k is 3;
    // run (0x4a4cc0): 480 px/s until Claw is within 56 px, then the uppercut;
    // Claw swings at him from the front within 56 px: 99 % LS_JUMPBACK, 100 px (0x4a42e0);
    // after a hit the run at once (0x4a4380). He never blocks the sword.
    bool m_Wolvington = false;
    void WolvingtonHome(int zone, double dx);
    void WolvingtonUpdate(uint32 msDiff, int zone, double dx);
    void StartMagic(double dx);
    void StartRun(double dx);
    bool FloorOrWallAhead(double dir);
    bool JumpBackFits(double dx);
    bool ClawSwingsAtMe();
    int m_Zone1Range = -1;                // half width of zone 1 (-1: as zone 2)
    int m_MagicChance = 100, m_RunChance = 200, m_BlowChance = 500, m_JumpBackChance = 99; // 1000 / 100
    double m_RunSpeed = 480.0;
    ActorPrototype m_MagicProto = ActorPrototype_None;
    std::string m_MagicHighAnim = "strike3", m_MagicLowAnim = "strike4";
    std::vector<std::string> m_MagicHighSound, m_MagicLowSound, m_StrikeSound, m_JumpBackSound;
    int m_MagicFrame = 4, m_MagicK = 0;
    bool m_MagicRight = false, m_WasOut = false;
    std::string m_CloseStrikeAnim;
    int m_CloseStrikeFrame = 3;
    Point m_CloseAttackOffset = Point(-23, -26), m_CloseAttackSize = Point(49, 38);
    bool m_CloseStrike = false;
    bool CanShoot();
    void SoldierHome(int zone, double dx);
    std::string m_FireAnim = "strike", m_FireImageSet;
    int m_FireFrame = 2, m_FireDamage = 10, m_FireCooldownMs = 500, m_ShootLevel = 50;
    double m_FireSpeed = 500.0;
    Point m_FireOffset = Point(-65, -38);
    int m_SinceFireMs = 1000000;
    // level 2 (CLAW.EXE 0x48eae0: [0x5360ac] == 2): a low shot when Claw ducks
    std::string m_DuckFireAnim;
    int m_DuckFireFrame = 3;
    double m_DuckFireOffsetY = 10.0;
    bool m_FireLow = false;
    bool m_Spoke = false;
    bool m_bStarted = false;
    double m_PacingSpeed = 120.0;
    // pacing held up (a wall or a crate just short of the range end, the officers of
    // level 1 stood walking on the spot): ms without moving, x a frame ago
    int m_PaceStuckMs = 0;
    double m_PaceLastX = 0.0;
    bool PacingFloorAhead();
    std::string m_PacingAnim = "fastadvance", m_DuckStrikeAnim;
    std::vector<std::string> m_IdleAnims, m_StrikeSpeech, m_EdgeSpeech;
    int m_StrikeSpeechChance = 33, m_EdgeSpeechChance = 33;
    int m_DuckStrikeFrame = 2;
    Point m_DuckAttackOffset = Point(-68, 30), m_DuckAttackSize = Point(137, 20);
    int m_IdleAnimMs = 0, m_IdleMs = 0;
    std::string m_CurStrikeAnim;
    int m_CurStrikeFrame = 0;
    Point m_CurAttackOffset, m_CurAttackSize;

    // ranges (px) and speeds (px/s)
    int m_Near = 100, m_Mid = 150, m_Far = 300, m_Level = 100;
    // CLAW.EXE 0x43f480: the zones are rectangles around him - half widths 100 / 150 / 300 /
    // 300 / 500 for zones 4 / 3 / 2 / 1 / 0, half heights 20 (zone 1: 40), cut to his range
    // +- 150 px; Claw in none of them for 500 ms: zone 5
    int m_Zone1Level = 40, m_ZoneFar = 500, m_ZonePad = 150, m_OutMs = 0, m_LastZone = 5;
    double m_AdvanceSpeed = 58.0, m_FastAdvanceSpeed = 112.0, m_StepSpeed = 145.0;
    int m_StrikeChance = 100;            // [0x30c]: of 121 in his LS_HOME, of 421 in the base one
    int m_AheadMin = 40, m_AheadMax = 80, m_BackMin = 75, m_BackMax = 125;
    std::string m_StrikeAnim = "strike", m_AdvanceAnim = "advance", m_FastAdvanceAnim = "fastadvance", m_PauseAnim = "home";
    std::string m_IdleAnim = "idle", m_JumpAnim = "jump", m_JumpBackAnim = "jumpback";
    int m_IdleMinMs = 4000;               // LS_IDLE at the end of his range (0x481920): 4 s, then
    int m_IdleLeaveChance = 5;            // 5 % every 100 ms (0x4819c0)
    double m_JumpSpeed = 600.0;           // LS_JUMP straight up (0x4406c0)
    double m_JumpBackDistance = 100.0;    // LS_JUMPBACK away from Claw (0x44fe20)
    int m_StrikeFrame = 4, m_Damage = 5;
    int m_LastFrameMs = 0;
    Point m_AttackOffset = Point(-73, 8), m_AttackSize = Point(87, 25);

    bool m_Enabled = false;
    Act m_Act = Act_Home;
    int m_Zone = 0;
    int m_TimeLeft = 0;
    double m_Dir = 0.0, m_TargetX = 0.0;
    bool m_HitDone = false;
    int m_LastFrame = 0;
    int m_TickMs = 0;                     // CLAW.EXE's 100 ms tick (0x53fa20)
    bool m_ClawWasAttacking = false;
    bool m_AfterHit = false;
    // flight (LS_JUMP / LS_JUMPBACK)
    Point m_FlightStart;
    double m_Vx = 0.0, m_Vy = 0.0, m_FlightTime = 0.0, m_FlightDuration = 0.0;
};

#endif
