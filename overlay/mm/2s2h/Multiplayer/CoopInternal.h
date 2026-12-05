#pragma once
/* Shared co-op types and state. Domain .cpp files implement the functions. */
#include "2s2h/Multiplayer/MmCoop.h"
#include "2s2h/Multiplayer/ProgressSyncRules.h"
#include "2s2h/Multiplayer/SharedBankStore.h"
#include "2s2h/Multiplayer/RanchSync.h"
#include "2s2h/Enhancements/Saving/SavingEnhancements.h"
#include "2s2h/ShipUtils.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"

#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/NameTag/NameTag.h"
#include "2s2h/BenGui/Notification.h"
#include "2s2h/ShipInit.hpp"
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>

#undef this

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <SDL2/SDL.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

extern "C" {
#include "z64.h"
#include "functions.h"
#include "overlays/actors/ovl_En_Horse/z_en_horse.h"
#include "overlays/actors/ovl_En_Zoraegg/z_en_zoraegg.h"
#include "overlays/actors/ovl_En_Elforg/z_en_elforg.h"
#include "overlays/actors/ovl_En_Ot/z_en_ot.h"
#include "objects/object_horse_link_child/object_horse_link_child.h"

void Sram_SaveEndOfCycle(PlayState* play);
void Sram_IncrementDay(void);
}

#undef this

void CoopDrawPauseText(PlayState* play, const char* text, int x, int y, int height);
void CoopDrawPausePlate(PlayState* play, int x, int y, int width, int height);

#include <filesystem>

namespace coop {


inline constexpr int kPortDefault = 8082;
inline constexpr int kMaxPayload = 8192;
inline constexpr uint8_t kProfileProtocol = 12;
inline constexpr uint32_t kHeartPiecesMask = 0xF0000000u;

enum PacketType : uint16_t {
    PKT_HELLO = 1,
    PKT_WELCOME = 2,
    PKT_POSE = 3,          /* PuppetData */
    PKT_SUBSCREEN = 4,     /* MMO_SubscreenSyncPacket plus bank, skulls, fairies, picto, perm flags */
    PKT_SCENE_TIME = 5,    /* MMO_ClientSceneContextUpdateTime */
    PKT_SCENE_COLLECT = 6, /* MMO_ClientSceneContextUpdate */
    PKT_SCENE = 7,         /* MMO_ScenePacket */
    PKT_TIME = 8,          /* MMO_TimePacket, host only */
    PKT_NOTE = 9,
    PKT_SCHEDULE = 10,     /* syncMode 2 groundhog sample */
    PKT_ACTORS = 11,       /* positions of actors near players in the same scene */
    PKT_DAMAGE = 12,       /* enemy health drops and deaths */
    PKT_BANK = 13,         /* shared bank deposits and withdrawals */
    PKT_BOXES = 14,        /* pushable blocks left in another room */
    PKT_CYCLE = 15,        /* Song of Time: everyone starts the next three days */
    PKT_GIFT = 16,         /* disposable ammo handed to one other player */
    PKT_HORSE = 17,
    PKT_HORSE_CLAIM = 18,
    PKT_HORSE_OWNER = 19,
    PKT_STRAY_FAIRY = 20,
    PKT_HEART_PIECE = 21,
    PKT_RANCH_REQUEST = 22,
    PKT_RANCH_STATE = 23,
};

inline constexpr int kActorSamples = 64;
inline constexpr float kActorRadius = 4500.0f;

struct HelloPacket {
    char nick[16];
    char lobby[32];
    char password[32];
    uint8_t profileProtocol;
};

struct WelcomePacket {
    uint8_t slot;
    uint8_t profileProtocol;
};

struct PosePacket {
    uint8_t slot;
    MmCoopPose pose;
};

struct HorsePacket {
    uint8_t id;
    uint8_t owner;
    uint8_t mounted;
    uint8_t rideable;
    uint8_t anim;
    int16_t scene;
    int16_t yaw;
    int16_t pitch;
    int16_t roll;
    float x;
    float y;
    float z;
    float frame;
};

struct HorseClaimPacket {
    uint8_t id;
    uint8_t claimant;
    int16_t scene;
};

struct HorseOwnerPacket {
    uint8_t id;
    uint8_t owner;
    int16_t scene;
};

struct SubscreenPacket {
    uint8_t items[48];
    int8_t ammo[24];
    uint32_t upgrades;
    uint32_t questItems;
    uint8_t buttonItems[4][4];
    uint8_t cButtonSlots[4][4];
    uint16_t equipment;
    uint8_t dungeonItems[10];
    int8_t dungeonKeys[9];
    int8_t strayFairies[10];
    uint32_t skullTokenCount;
    uint32_t pictoFlags0;
    int16_t bank;
    int16_t healthCapacity;
    int16_t rupees;
    int8_t magicLevel;
    uint8_t magicAcquired;
    uint8_t doubleMagic;
    uint8_t doubleDefense;
    int8_t defenseHearts;
    uint16_t swordHealth;
    uint8_t weekEventReg[100];
    uint32_t scenesVisible[7];
    uint32_t worldMapCloudVisibility;
    uint32_t permChest[MM_COOP_SCENES];
    uint32_t permSwitch0[MM_COOP_SCENES];
    uint32_t permSwitch1[MM_COOP_SCENES];
    uint32_t permCleared[MM_COOP_SCENES];
    uint32_t permCollect[MM_COOP_SCENES];
    uint32_t permUnk[MM_COOP_SCENES];
    uint32_t permRooms[MM_COOP_SCENES];
    uint16_t owlActivationFlags;
    uint8_t eventInf5;
    uint8_t eventInf6;
    int32_t cycleEpoch;
};

struct SceneTimePacket {
    int16_t scene;
    uint32_t chest;
    uint32_t switch0;
    uint32_t switch1;
    uint32_t cleared;
    uint32_t collect;
    uint32_t temp;
    uint32_t tempHigh;
    uint32_t clearedTemp;
    uint32_t cycleChest[MM_COOP_SCENES];
    uint32_t cycleSwitch0[MM_COOP_SCENES];
    uint32_t cycleSwitch1[MM_COOP_SCENES];
    uint32_t cycleCleared[MM_COOP_SCENES];
    uint32_t cycleCollect[MM_COOP_SCENES];
    int32_t cycleEpoch;
};

struct SceneCollectPacket {
    int16_t scene;
    uint32_t collect;
    uint32_t cycleCollect[MM_COOP_SCENES];
    int32_t cycleEpoch;
};

struct StrayFairyPacket {
    int16_t scene;
    uint8_t slot;
    uint8_t dungeon;
    uint8_t type;
    uint8_t flag;
    int32_t cycleEpoch;
};

struct HeartPiecePacket {
    int16_t scene;
    int16_t sourceId;
    int16_t sourceParams;
    int8_t sourceRoom;
    uint8_t slot;
    uint8_t item;
    uint8_t replay;
    uint32_t sequence;
    uint64_t instanceNonce;
    float homeX;
    float homeY;
    float homeZ;
};

struct ScenePacket {
    uint8_t slot;
    int16_t scene;
    uint8_t form;
    char name[16];
};

struct TimePacket {
    uint16_t time;
    int32_t day;
    int32_t isNight;
    int32_t timeSpeed;
    uint8_t jump;
    int32_t cycleEpoch;
    uint32_t clockGen;
};

struct CyclePacket {
    int32_t epoch;
};

struct GiftPacket {
    uint8_t fromSlot;
    uint8_t toSlot;
    uint8_t item;
    uint8_t giveBack;
    int16_t amount;
    int32_t cycleEpoch;
};

struct NotePacket {
    char text[96];
};

struct RanchRequest {
    int32_t cycleEpoch;
    uint32_t generation;
    uint16_t spawnOffset[RanchSync::kAliens];
    uint8_t slot;
    uint8_t count;
    uint8_t kills;
    uint8_t phase;
    uint8_t defending;
    int8_t hitLane; // -1 is a join/heartbeat, otherwise an arrow hit.
};

struct RanchPacket {
    int32_t cycleEpoch;
    RanchSync::State state;
};

struct SchedulePacket {
    uint8_t slot;
    uint8_t bucket;
    MmCoopPose pose;
};

struct ActorSample {
    int16_t id;
    int16_t params;
    int16_t yaw;
    uint8_t ordinal;
    uint8_t category;
    uint8_t health;
    uint8_t pad;
    float homeX;
    float homeY;
    float homeZ;
    float x;
    float y;
    float z;
};

inline constexpr int kDamageHits = 24;

struct DamageHit {
    float homeX;
    float homeY;
    float homeZ;
    float x;
    float y;
    float z;
    int16_t id;
    int16_t params;
    uint8_t category;
    uint8_t ordinal;
    uint8_t health;
    int8_t room;
};

struct DamagePacket {
    uint8_t slot;
    uint8_t count;
    int16_t scene;
    DamageHit hits[kDamageHits];
    int32_t cycleEpoch;
    uint32_t eventGen;
};

struct ActorPacket {
    uint8_t slot;
    uint8_t count;
    int16_t scene;
    uint32_t frame;
    ActorSample samples[kActorSamples];
    int32_t cycleEpoch;
};

struct BankPacket {
    int16_t delta;
    int16_t absolute;
    uint16_t seq;
    uint8_t fromHost;
    uint8_t initial;
};

struct BoxSample {
    int16_t scene;
    int16_t params;
    int16_t yaw;
    int8_t room;
    uint8_t pad;
    float spawnX;
    float spawnY;
    float spawnZ;
    float x;
    float y;
    float z;
};

inline constexpr int kBoxSamples = 12;

struct BoxPacket {
    uint8_t count;
    uint8_t pad[3];
    BoxSample boxes[kBoxSamples];
    int32_t cycleEpoch;
};

struct Frame {
    uint16_t type;
    std::vector<uint8_t> payload;
};

inline std::string gLobby = "mm-local";
inline std::string gPassword;
inline std::string gNick = "P1";
inline int gPort = kPortDefault;
inline int gSyncMode = 1;
inline bool gIsHost = false;
inline bool gMute = false;
inline bool gWelcome = false;
inline bool gCoopConfigured = false;
inline uint8_t gLocalSlot = 0;

inline int gListenFd = -1;
inline int gPeerFd[MM_COOP_SLOTS] = {-1, -1, -1, -1};
inline std::mutex gSendMutex;
inline std::mutex gRecvMutex;
inline std::vector<Frame> gIncoming;
inline std::thread gNetThread;
inline std::atomic<bool> gNetRunning{false};
inline std::atomic<bool> gConnectionRejected{false};
inline std::atomic<bool> gFairyResendNow{false};
/* A joining peer receives distinct fairy pickups before count snapshots. */
inline std::atomic<bool> gPeerReady[MM_COOP_SLOTS];

inline MmCoopPose gLivePose[MM_COOP_SLOTS];
inline MmCoopPose gSchedule[MM_COOP_SLOTS][MM_COOP_SCHEDULE];
inline uint8_t gScheduleValid[MM_COOP_SLOTS][MM_COOP_SCHEDULE];
inline Actor* gPuppets[MM_COOP_SLOTS] = {};
inline Actor* gHorses[MM_COOP_SLOTS] = {};
inline HorsePacket gHorseStates[MM_COOP_SLOTS] = {};
inline bool gHorseValid[MM_COOP_SLOTS] = {};
inline int16_t gHorseScene = -1;
inline int gPendingHorseId = -1;
inline int gPendingMountSide = 0;
inline uint32_t gPendingHorseFrame = 0;
inline int gLastRiddenHorseId = -1;
inline int gTransitionHorseId = -1;
#define HORSE_ANIM(asset) reinterpret_cast<AnimationHeader*>(const_cast<char*>(asset))

inline AnimationHeader* gHorseAnimations[ENHORSE_ANIM_MAX] = {
    HORSE_ANIM(gEponaIdleAnim), HORSE_ANIM(gEponaWhinnyAnim),
    HORSE_ANIM(object_horse_link_child_Anim_005F64), HORSE_ANIM(object_horse_link_child_Anim_004DE8),
    HORSE_ANIM(gEponaWalkAnim), HORSE_ANIM(gEponaTrotAnim), HORSE_ANIM(gEponaGallopAnim),
    HORSE_ANIM(object_horse_link_child_Anim_0035B0), HORSE_ANIM(object_horse_link_child_Anim_003D38),
};
#undef HORSE_ANIM

inline int16_t gPuppetScene = -1;
inline int16_t gRemoteScene[MM_COOP_SLOTS] = {-1, -1, -1, -1};
inline ActorPacket gActorSync[MM_COOP_SLOTS];
inline bool gActorSyncValid[MM_COOP_SLOTS] = {};
inline uint32_t gActorSyncFrame[MM_COOP_SLOTS] = {};
inline uint32_t gActorAppliedFrame[MM_COOP_SLOTS] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
inline uint32_t gCoopFrame = 0;
inline int gLastScheduleBucket = -1;

inline uint32_t gLastSubHash = 0;
inline uint32_t gLastSceneHash = 0;
inline uint32_t gLastTimeHash = 0;
inline int gCycleEpoch = 0;
inline RanchSync::State gRanch;
inline bool gRanchKnown = false;
inline uint32_t gRanchDefenderFrame = 0;
inline bool gRanchDefenderSeen = false;
inline uint32_t gRanchRequestFrame = 0;
inline bool gRanchRequested = false;
inline bool gApplyingCycle = false;
inline bool gApplyingRemoteTime = false;
inline bool gClockInit = false;
inline uint32_t gClockGen = 0;
inline uint16_t gClockTime = 0;
inline int32_t gClockDay = 0;
inline int32_t gClockSpeed = 0;
/* Boss intro bits live in eventInf, which a cycle reset clears. OR these only. */
constexpr uint8_t kBossIntro5 = 0xF8;
inline constexpr uint8_t kBossIntro6 = 0x0F;
inline uint8_t gWeekSeen[100];
inline uint8_t gWeekKeepClear[100];
inline bool gWeekSeenInit = false;
inline int gSubTick = 0;
inline bool gForceSubscreen = false;
inline bool gStarted = false;
inline bool gHaveSub = false;
inline bool gHaveScene = false;
inline bool gHaveCollect = false;
inline bool gHaveTime = false;
inline SubscreenPacket gPendingSub;
inline SceneTimePacket gPendingScene;
inline SceneCollectPacket gPendingCollect;
inline TimePacket gPendingTime;
inline std::vector<StrayFairyPacket> gPendingFairies;
inline std::vector<HeartPiecePacket> gPendingHeartPieces;
inline std::vector<std::string> gNotes;

inline const int kBottleSlots[] = {SLOT_BOTTLE_1, SLOT_BOTTLE_2, SLOT_BOTTLE_3,
                            SLOT_BOTTLE_4, SLOT_BOTTLE_5, SLOT_BOTTLE_6};
inline uint32_t gEggSwitchMasks[MM_COOP_SCENES][4] = {};
inline StrayFairyPacket gStrayFairiesSeen[128] = {};
inline int gStrayFairiesSeenCount = 0;
inline int gStrayFairyResend = 0;
inline HeartPiecePacket gHeartPiecesSeen[128] = {};
inline bool gHeartPiecesLocal[128] = {};
inline int gHeartPiecesSeenCount = 0;
inline uint32_t gHeartPieceSequence = 0;
inline uint64_t gHeartInstanceNonce = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) ^
                               (static_cast<uint64_t>(getpid()) << 32);

inline bool gDisposableKnown[48];

struct PendingScene {
    int16_t scene = -1;
    bool waiting = false;
    uint32_t switches[4] = {};
    uint32_t seen[4] = {};
    uint32_t chest = 0;
    uint32_t cleared = 0;
    uint32_t clearedTemp = 0;
    uint32_t collect = 0;
};

inline PendingScene gLiveSwitches;

void ResetEnemyDeaths();
void ResetCycleWorld();

void ApplyRanchProgress();

template <typename T>
void SendPacket(uint16_t type, const T& packet);

struct ActorAnchor {
    float x;
    float y;
    float z;
    int slot;
};

struct TrackedEnemy {
    float homeX;
    float homeY;
    float homeZ;
    int16_t id;
    int16_t params;
    uint8_t ordinal;
    uint8_t category;
    uint8_t health;
    uint8_t pendingHealth;
    uint8_t pendingAge;
    int8_t room;
    bool used;
    bool seen;
    bool pending;
};

struct DeadEnemy {
    float homeX;
    float homeY;
    float homeZ;
    float x;
    float y;
    float z;
    int16_t scene;
    int16_t id;
    int16_t params;
    uint8_t category;
    int8_t room;
    bool used;
};

inline constexpr int kDeadEnemies = 256;
inline DeadEnemy gDead[kDeadEnemies];
inline int gDeadResend = 0;

inline TrackedEnemy gTracked[128];
inline int16_t gTrackedScene = -2;
inline std::vector<DamageHit> gDamageQueue;
inline bool gApplyingDamage = false;
inline uint32_t gDamageGen = 0;
inline uint32_t gDamageSeen[MM_COOP_SLOTS] = {};
inline bool gReleaseAfterDamage = false;

inline int16_t gBankSent = 0;
inline uint16_t gHostBankSeq = 0;
inline uint16_t gBankSeqSeen = 0;
inline bool gBankReady = false;
inline int gBankTick = 0;
inline bool gBankBackupPending = false;

struct PushedBox {
    int16_t scene;
    int16_t params;
    int16_t yaw;
    int8_t room;
    float spawnX;
    float spawnY;
    float spawnZ;
    float x;
    float y;
    float z;
    Actor* bound;
    bool used;
    bool moved;
    bool dirty;
    bool localPush;
    bool snapped;
};

inline constexpr int kPushedBoxes = 64;
inline PushedBox gBoxes[kPushedBoxes];
inline int gBoxTick = 0;

struct GiftPeer {
    int slot;
    char name[12];
};

inline bool gSendOpen = false;
inline int gSendSlot = -1;
inline int gSendPlayer = 0;
inline int gSendAmount = 0;

inline int gHitCooldown[MM_COOP_SLOTS];

std::string Env(const char* name);
uint32_t HashBytes(const void* data, size_t size);
void SetSocketOptions(int fd);
bool SendAll(int fd, const void* data, size_t size);
bool RecvAll(int fd, void* data, size_t size);
bool SendFrame(int fd, uint16_t type, const void* payload, uint16_t size);
void Broadcast(uint16_t type, const void* payload, uint16_t size, int skipSlot);
void QueueIncoming(uint16_t type, const uint8_t* payload, uint16_t size);
bool ReadFrame(int fd, int slot);
void ClosePeer(int slot);
void HostAccept();
void HostThread();
void ClientThread();
bool SaveReady();
bool LinkBusy();
void QueueNote(const std::string& text);
void ShowNote(const std::string& text);
const char* ItemLabel(uint8_t item);
bool IsBottleSlot(int slot);
bool IsDisposableSlot(int slot);
bool IsBottleItem(uint8_t item);
int DisposableSlotForItem(uint8_t item);
void CapturePose(MmCoopPose* pose);
SubscreenPacket CaptureSubscreen();
SceneTimePacket CaptureSceneTime();
bool StandingOnDekuFlower();
void ApplySwitchWord(int baseFlag, uint32_t remote, uint32_t seen);
void NoteEggSpawn(Actor* actor);
void FlushPendingScene();
void ApplyLiveScene(int16_t scene, uint32_t chest, uint32_t switch0, uint32_t switch1, uint32_t cleared,
                    uint32_t collect, uint32_t temp, uint32_t tempHigh, uint32_t clearedTemp);
void StoreCycle(int scene, uint32_t chest, uint32_t switch0, uint32_t switch1, uint32_t cleared, uint32_t collect);
/* Magic unlocks Deku bubbles by putting nuts on B. That happens on the one frame
 * magicLevel is still 0. A synced magic level skips that frame, and the other
 * player's locked B (ITEM_FD) was copied back over the nuts. */
void RepairDekuBubble();
/* A remote magic pickup arrives with magicLevel already set, so the one frame
 * that grows magicCapacity never runs. The meter width stays 0 and an empty
 * pool draws as "0". Establish the bar once, then leave spent magic alone. */
/* The caught-kid flags are shared, but the "N left" line reads bombersCaughtNum,
 * which only the player who talked to that kid increases. Count the flags instead. */
void SyncBomberProgress();
/* Runs before the rooftop actors spawn. Skull Kid only plays the drop while the
 * ocarina slot is empty, and a copied item would make him skip it. */
void PrepareOcarinaDrop();
void EnsureMagicMeter();
/* Week flags are ORed, which cannot express a flag the story turns back off.
 * The bomber code reveal clears its start flags and reloads North Clock Town;
 * the other player's copy turned them on again and both clients replayed it. */
void NoteWeekClears();
void RememberClock();
void ResetCycleWeekFlags();
/* The player who played Song of Time already ran this. Everyone else has to as
 * well, or their clock and the flags the new cycle clears snap back. */
void ApplyRemoteCycle(int epoch);
void ApplySubscreen(const SubscreenPacket& packet);
void ApplySceneTime(const SceneTimePacket& packet);
void ApplySceneCollect(const SceneCollectPacket& packet);
bool RememberStrayFairy(const StrayFairyPacket& packet);
bool StrayFairyFlagSet(const StrayFairyPacket& packet);
void SetStrayFairyFlag(const StrayFairyPacket& packet);
void ApplyStrayFairy(const StrayFairyPacket& packet);
void ResendStrayFairies();
bool RememberHeartPiece(const HeartPiecePacket& packet, bool local = false);
void AddSharedHeartPiece();
void UndoDuplicateHeartPiece();
void ApplyHeartPiece(const HeartPiecePacket& packet);
void NoteLocalHeartPiece(uint8_t item);
void ApplyTime(const TimePacket& packet);
std::string SceneName(int16_t scene);
void ApplyScene(const ScenePacket& packet);
void SendBytes(uint16_t type, const void* payload, uint16_t size);
void AcceptHorseClaim(const HorseClaimPacket& claim);
void AcceptHorseState(const HorsePacket& state);
bool RequestHorseMount(Actor* horse, int mountSide);
bool CutscenePlaying();
bool ActorMovesWithPlayers(const Actor* actor);
bool SameHome(const Actor* actor, float x, float y, float z);
int CollectAnchors(ActorAnchor* out);
bool LocalOwnsActor(const Actor* actor, const ActorAnchor* anchors, int count);
void PublishActors();
Actor* FindSharedActor(const ActorSample& sample);
bool RanchEnabled();
void ApplyRanchProgress();
RanchRequest MakeRanchRequest(int count, bool defending, int hitLane = -1, uint32_t generation = 0);
void SendRanchState();
void AcceptRanchRequest(const RanchRequest& request);
void AcceptRanchState(const RanchPacket& packet);
void PublishRanch();
int RanchInvasionState(int count, bool defending);
int RanchAlienSync(int index, uint32_t* generation);
int RanchAlienHit(int index, uint32_t generation);
void ResetEnemyDeaths();
void EnsurePinnacleSeahorse();
bool IsCombatant(const Actor* actor);
uint8_t EnemyOrdinal(const Actor* actor);
TrackedEnemy* FindTracked(const Actor* actor, uint8_t ordinal);
TrackedEnemy* FindTrackedHome(const Actor* actor);
void RememberHealth(const Actor* actor, uint8_t health);
void ForgetEnemy(const Actor* actor);
void QueueEnemyHealth(const Actor* actor, uint8_t health);
bool DeadMatches(const DeadEnemy& dead, int16_t scene, int16_t id, int8_t room, float homeX, float homeY, float homeZ);
void RememberDead(int16_t scene, int16_t id, int16_t params, uint8_t category, int8_t room, float homeX, float homeY,
                  float homeZ, float x, float y, float z);
void RememberDeadActor(const Actor* actor);
Actor* FindLivingEnemy(int16_t id, int8_t room, float homeX, float homeY, float homeZ, float x, float y, float z);
bool ApplyOwnedDamage(Actor* actor, uint8_t health);
/* True only while this actor's own cutscene is the one playing. The id stays
 * assigned after the intro, and treating that as "busy" kept bosses at full health. */
bool ActorInOwnCutscene(const Actor* actor);
void ApplyEnemyHealth(Actor* actor, uint8_t health);
void FinishDeadEnemy(Actor* actor);
void ChasePendingHits();
void NoteEnemyDeath(Actor* actor);
void NoteEnemySpawn(Actor* actor);
void ReapDeadEnemies();
void SendSceneDeaths(int16_t scene);
void ResendDead();
void KillLivingBoss(int16_t id);
void ReapClearedBosses();
void NoteEnemyHealth();
void FlushDamage();
void ApplyDamagePacket(const DamagePacket& packet);
void ApplySharedActors();
void PublishPose();
void NoteLocalDisposables();
std::filesystem::path SharedBankPath();
void PublishPersistentBank(const std::filesystem::path& path);
void PublishHostBank();
void PublishBank();
void ApplyBank(const BankPacket& packet);
void ResetCycleWorld();
float DistSq(float ax, float ay, float az, float bx, float by, float bz);
PushedBox* FindBox(int16_t scene, int8_t room, int16_t params, float x, float y, float z);
PushedBox* AddBox(int16_t scene, int8_t room, int16_t params, float x, float y, float z);
void SnapBox(Actor* actor, const PushedBox& box);
void NoteBoxSpawn(Actor* actor);
void RememberRemoteBox(const BoxSample& sample);
void ApplyBoxPacket(const BoxPacket& packet);
void PublishBoxes();
void PublishClock(bool jump);
/* Song of Double Time and Inverted Song of Time write the clock directly. A
 * client used to have that overwritten by the host's next tick. */
void NoteClockJump();
void OnAfterCycle();
void PublishSave();
void FlushNotes();
void SilenceMusic();
void UpdatePuppets();
bool HorseActorIsLive(Actor* candidate);
void UpdateSharedHorses();
void AcceptSubscreen(const SubscreenPacket& packet);
void AcceptSceneTime(const SceneTimePacket& packet);
void AcceptSceneCollect(const SceneCollectPacket& packet);
void AcceptTime(const TimePacket& packet);
void ApplyPending();
int AmmoCap(uint8_t item);
const char* GiftName(uint8_t item);
void CopyPeerName(char* dst, int slot);
int CollectGiftPeers(GiftPeer* peers);
int AmountChoices(int have, int* out);
void AddAmmo(uint8_t item, int amount);
void ApplyGift(const GiftPacket& packet);
int PauseTextWidth(const char* text, int height);
void DrawPauseText(PlayState* play, const char* text, int x, int y, int height);
void DrawPausePlate(PlayState* play, int x, int y, int width, int height);
void DrawItemSend(PauseContext* pauseCtx, uint16_t);
extern "C" int MmCoop_ItemSend(PlayState* play);
void HandleFrame(const Frame& frame);
void DrainIncoming();
void SetWindowTitle();
float BodyRadius(uint8_t form);
/* Runs after movement. Overlap with another player is already handled by their solid cylinder.
 * A swing, spin, pound, or roll adds a shove so the person who got hit slides away. */
void PushPlayers();
/* The boss cutscene can be torn down by a synced hit and never hand control back. */
void ReleaseStuckPlayer();
void OnFrame();
void InitCoop();
extern "C" int MmCoop_LocalSlot(void);
extern "C" void MmCoop_StrayFairyCollected(Actor* fairy, int dungeonIndex);
int MmCoop_RequestHorseMount(Actor* horse, int mountSide);
int MmCoop_HasSharedHorse(int id);
int MmCoop_RanchInvasionState(int alienCount, int defending);
int MmCoop_RanchAlienSync(int index, uint32_t* generation);
int MmCoop_RanchAlienHit(int index, uint32_t generation);

template <typename T>
inline void SendPacket(uint16_t type, const T& packet) {
    SendBytes(type, &packet, sizeof(packet));
}

template <typename T>
inline bool Take(const Frame& frame, T* out) {
    if (frame.payload.size() != sizeof(T)) {
        return false;
    }
    std::memcpy(out, frame.payload.data(), sizeof(T));
    return true;
}


} // namespace coop
