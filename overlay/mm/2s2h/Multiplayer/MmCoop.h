#pragma once

#include <stdint.h>

struct Actor;

#define MM_COOP_LIMBS 22
#define MM_COOP_SLOTS 4
#define MM_COOP_SCENES 120
#define MM_COOP_SCHEDULE 128

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MmCoopJoint {
    int16_t x;
    int16_t y;
    int16_t z;
} MmCoopJoint;

/* Fields copied from MajorasMaskOnline PuppetData, stored as native values. */
typedef struct MmCoopPose {
    uint8_t active;
    int16_t sceneId;
    int8_t room;
    uint8_t form;
    uint8_t model;
    uint8_t swordSkin;
    uint8_t shieldSkin;
    uint8_t shieldRaised;
    int16_t yaw;
    int16_t pitch;
    int16_t roll;
    float x;
    float y;
    float z;
    float speed;
    uint8_t horseMounted;
    uint8_t horseId;
    uint8_t horseAnim;
    int16_t horseYaw;
    int16_t horsePitch;
    int16_t horseRoll;
    float horseFrame;
    float horseX;
    float horseY;
    float horseZ;
    float horseScaleX;
    float horseScaleY;
    float horseScaleZ;
    float horseYOffset;
    float scaleX;
    float scaleY;
    float scaleZ;
    float yOffset;
    float modelYOffset;
    uint8_t movementFlags;
    int8_t shield;
    int8_t heldAction;
    int16_t swordHealth;
    float stickLength;
    int16_t soundId;
    uint8_t jointsValid;
    MmCoopJoint joints[MM_COOP_LIMBS];
    char name[16];
    int8_t melee;
    uint8_t attacking;
    int16_t attackRadius;
} MmCoopPose;

extern MmCoopPose gMmCoopPoses[MM_COOP_SLOTS];
uint8_t MmCoop_ProfileModel(void);
int MmCoop_ModelCount(void);
const char* MmCoop_ModelName(int index);
const char* MmCoop_ModelId(int index);
int MmCoop_ModelIndex(const char* id);

/* Profile costumes replace the human form. */
int MmCoop_LocalSlot(void);
int MmCoop_HumanCostumeLimb(int slot, int limbIndex, void** dList);
/* Rest pose for this costume. The root stays on the animation. */
int MmCoop_HumanCostumeJoint(int slot, int limbIndex, float* x, float* y, float* z);
void* MmCoop_HumanCostumeEyes(int slot, int index);
void* MmCoop_HumanCostumeMouth(int slot, int index);
void* MmCoop_HumanCostumeShield(int slot, int shield);
void* MmCoop_HumanCostumeSegment(int slot);

enum { MM_EQUIPMENT_SWORD, MM_EQUIPMENT_SHIELD, MM_EQUIPMENT_TYPES };
int MmCoop_EquipmentCount(int kind);
const char* MmCoop_EquipmentName(int kind, int index);
const char* MmCoop_EquipmentId(int kind, int index);
int MmCoop_EquipmentIndex(int kind, const char* id);
uint8_t MmCoop_ProfileEquipment(int kind);
void* MmCoop_EquipmentHand(int slot, int kind);
void* MmCoop_EquipmentShieldBack(int slot);
int MmCoop_RequestHorseMount(struct Actor* horse, int mountSide);
int MmCoop_HasSharedHorse(int id);
void MmCoop_StrayFairyCollected(struct Actor* fairy, int dungeonIndex);
/* -1 means the native single-player invasion should handle the mission. */
int MmCoop_RanchInvasionState(int alienCount, int defending);
int MmCoop_RanchAlienSync(int index, uint32_t* generation);
int MmCoop_RanchAlienHit(int index, uint32_t generation);


#ifdef __cplusplus
}
#endif
