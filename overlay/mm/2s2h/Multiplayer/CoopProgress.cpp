#include "2s2h/Multiplayer/CoopInternal.h"

namespace coop {

const char* ItemLabel(uint8_t item) {
    switch (item) {
        case ITEM_OCARINA_OF_TIME:
            return "the Ocarina of Time";
        case ITEM_BOW:
            return "the Hero's Bow";
        case ITEM_ARROW_FIRE:
            return "a Fire Arrow";
        case ITEM_ARROW_ICE:
            return "an Ice Arrow";
        case ITEM_ARROW_LIGHT:
            return "a Light Arrow";
        case ITEM_LENS_OF_TRUTH:
            return "the Lens of Truth";
        case ITEM_HOOKSHOT:
            return "the Hookshot";
        case ITEM_BOMB:
            return "Bombs";
        case ITEM_BOMBCHU:
            return "Bombchu";
        case ITEM_DEKU_STICK:
            return "a Deku Stick";
        case ITEM_DEKU_NUT:
            return "Deku Nuts";
        case ITEM_MAGIC_BEANS:
            return "Magic Beans";
        case ITEM_POWDER_KEG:
            return "a Powder Keg";
        case ITEM_PICTOGRAPH_BOX:
            return "the Pictobox";
        case ITEM_SWORD_KOKIRI:
            return "the Kokiri Sword";
        case ITEM_SWORD_RAZOR:
            return "the Razor Sword";
        case ITEM_SWORD_GILDED:
            return "the Gilded Sword";
        case ITEM_SWORD_GREAT_FAIRY:
            return "the Great Fairy's Sword";
        case ITEM_BOTTLE:
            return "an Empty Bottle";
        case ITEM_MASK_DEKU:
            return "the Deku Mask";
        case ITEM_MASK_GORON:
            return "the Goron Mask";
        case ITEM_MASK_ZORA:
            return "the Zora Mask";
        case ITEM_MASK_FIERCE_DEITY:
            return "the Fierce Deity's Mask";
        default:
            return "an item";
    }
}

bool IsBottleSlot(int slot) {
    for (int bottle : kBottleSlots) {
        if (slot == bottle) {
            return true;
        }
    }
    return false;
}

bool IsDisposableSlot(int slot) {
    switch (slot) {
        case SLOT_BOW:
        case SLOT_BOMB:
        case SLOT_BOMBCHU:
        case SLOT_DEKU_STICK:
        case SLOT_DEKU_NUT:
        case SLOT_MAGIC_BEANS:
        case SLOT_POWDER_KEG:
            return true;
        default:
            return false;
    }
}

bool IsBottleItem(uint8_t item) {
    return item >= ITEM_BOTTLE && item <= ITEM_OBABA_DRINK;
}

int DisposableSlotForItem(uint8_t item) {
    switch (item) {
        case ITEM_BOW:
        case ITEM_BOW_FIRE:
        case ITEM_BOW_ICE:
        case ITEM_BOW_LIGHT:
            return SLOT_BOW;
        case ITEM_BOMB:
            return SLOT_BOMB;
        case ITEM_BOMBCHU:
            return SLOT_BOMBCHU;
        case ITEM_DEKU_STICK:
            return SLOT_DEKU_STICK;
        case ITEM_DEKU_NUT:
            return SLOT_DEKU_NUT;
        case ITEM_MAGIC_BEANS:
            return SLOT_MAGIC_BEANS;
        case ITEM_POWDER_KEG:
            return SLOT_POWDER_KEG;
        default:
            return -1;
    }
}

SubscreenPacket CaptureSubscreen() {
    SubscreenPacket packet = {};
    auto& info = gSaveContext.save.saveInfo;
    std::memcpy(packet.items, info.inventory.items, sizeof(packet.items));
    std::memcpy(packet.ammo, info.inventory.ammo, sizeof(packet.ammo));
    packet.upgrades = info.inventory.upgrades;
    packet.questItems = info.inventory.questItems;
    std::memcpy(packet.buttonItems, info.equips.buttonItems, sizeof(packet.buttonItems));
    std::memcpy(packet.cButtonSlots, info.equips.cButtonSlots, sizeof(packet.cButtonSlots));
    packet.equipment = info.equips.equipment;
    std::memcpy(packet.dungeonItems, info.inventory.dungeonItems, sizeof(packet.dungeonItems));
    std::memcpy(packet.dungeonKeys, info.inventory.dungeonKeys, sizeof(packet.dungeonKeys));
    std::memcpy(packet.strayFairies, info.inventory.strayFairies, sizeof(packet.strayFairies));
    packet.skullTokenCount = info.skullTokenCount;
    packet.pictoFlags0 = gSaveContext.save.saveInfo.pictoFlags0;
    packet.bank = HS_GET_BANK_RUPEES();
    packet.healthCapacity = info.playerData.healthCapacity;
    packet.rupees = info.playerData.rupees;
    packet.magicLevel = info.playerData.magicLevel;
    packet.magicAcquired = info.playerData.isMagicAcquired;
    packet.doubleMagic = info.playerData.isDoubleMagicAcquired;
    packet.doubleDefense = info.playerData.doubleDefense;
    packet.defenseHearts = info.inventory.defenseHearts;
    packet.swordHealth = info.playerData.swordHealth;
    std::memcpy(packet.weekEventReg, gSaveContext.save.saveInfo.weekEventReg, sizeof(packet.weekEventReg));
    std::memcpy(packet.scenesVisible, info.scenesVisible, sizeof(packet.scenesVisible));
    packet.worldMapCloudVisibility = info.worldMapCloudVisibility;
    for (int scene = 0; scene < MM_COOP_SCENES; scene++) {
        auto& perm = gSaveContext.save.saveInfo.permanentSceneFlags[scene];
        packet.permChest[scene] = perm.chest;
        packet.permSwitch0[scene] = perm.switch0;
        packet.permSwitch1[scene] = perm.switch1;
        packet.permCleared[scene] = perm.clearedRoom;
        packet.permCollect[scene] = perm.collectible;
        packet.permUnk[scene] = perm.unk_14;
        packet.permRooms[scene] = perm.rooms;
    }
    packet.owlActivationFlags = info.playerData.owlActivationFlags;
    packet.eventInf5 = gSaveContext.eventInf[5];
    packet.eventInf6 = gSaveContext.eventInf[6];
    packet.cycleEpoch = gCycleEpoch;
    return packet;
}

SceneTimePacket CaptureSceneTime() {
    SceneTimePacket packet = {};
    packet.scene = gPlayState->sceneId;
    auto& flags = gPlayState->actorCtx.sceneFlags;
    packet.chest = flags.chest;
    packet.switch0 = flags.switches[0];
    packet.switch1 = flags.switches[1];
    packet.cleared = flags.clearedRoom;
    packet.collect = flags.collectible[0];
    packet.temp = flags.switches[2];
    packet.tempHigh = flags.switches[3];
    packet.clearedTemp = flags.clearedRoomTemp;
    for (int scene = 0; scene < MM_COOP_SCENES; scene++) {
        auto& cycle = gSaveContext.cycleSceneFlags[scene];
        packet.cycleChest[scene] = cycle.chest;
        packet.cycleSwitch0[scene] = cycle.switch0;
        packet.cycleSwitch1[scene] = cycle.switch1;
        packet.cycleCleared[scene] = cycle.clearedRoom;
        packet.cycleCollect[scene] = cycle.collectible;
    }
    packet.cycleEpoch = gCycleEpoch;
    return packet;
}

void ApplyLiveScene(int16_t scene, uint32_t chest, uint32_t switch0, uint32_t switch1, uint32_t cleared,
                    uint32_t collect, uint32_t temp, uint32_t tempHigh, uint32_t clearedTemp) {
    if (!SaveReady() || gPlayState->sceneId != scene) {
        return;
    }
    if (gLiveSwitches.scene != scene) {
        gLiveSwitches = {};
        gLiveSwitches.scene = scene;
    }
    gLiveSwitches.switches[0] = switch0;
    gLiveSwitches.switches[1] = switch1;
    gLiveSwitches.switches[2] = temp;
    gLiveSwitches.switches[3] = tempHigh;
    gLiveSwitches.chest = chest;
    gLiveSwitches.cleared = cleared;
    gLiveSwitches.clearedTemp = clearedTemp;
    gLiveSwitches.collect = collect;
    gLiveSwitches.waiting = true;
}

void StoreCycle(int scene, uint32_t chest, uint32_t switch0, uint32_t switch1, uint32_t cleared, uint32_t collect) {
    if (scene < 0 || scene >= MM_COOP_SCENES) {
        return;
    }
    /* Same split as Play_SaveCycleSceneFlags: most scenes share the original id, and
     * Inverted Stone Tower keeps collectible and cleared-room flags on its own id. */
    int original = Play_GetOriginalSceneId(static_cast<s16>(scene));
    int flagScene = scene == SCENE_INISIE_R ? scene : original;
    if (original < 0 || original >= MM_COOP_SCENES || flagScene < 0 || flagScene >= MM_COOP_SCENES) {
        return;
    }
    auto& cycle = gSaveContext.cycleSceneFlags[original];
    cycle.chest |= chest;
    cycle.switch0 |= switch0;
    cycle.switch1 |= switch1;
    gSaveContext.cycleSceneFlags[flagScene].clearedRoom |= cleared;
    gSaveContext.cycleSceneFlags[flagScene].collectible |= collect;
    /* Permanent flags are the layer Song of Time keeps. Copying the live cycle
     * into them made a new three days reopen the last cycle's dungeon. */
}

/* Magic unlocks Deku bubbles by putting nuts on B. That happens on the one frame
 * magicLevel is still 0. A synced magic level skips that frame, and the other
 * player's locked B (ITEM_FD) was copied back over the nuts. */
void RepairDekuBubble() {
    auto& info = gSaveContext.save.saveInfo;
    if (!info.playerData.isMagicAcquired) {
        return;
    }
    uint8_t& dekuB = info.equips.buttonItems[PLAYER_FORM_DEKU][EQUIP_SLOT_B];
    if (dekuB != ITEM_FD && dekuB != ITEM_NONE) {
        return;
    }
    dekuB = ITEM_DEKU_NUT;
    if (gPlayState != nullptr && gSaveContext.save.playerForm == PLAYER_FORM_DEKU) {
        gSaveContext.buttonStatus[EQUIP_SLOT_B] = BTN_ENABLED;
        Interface_LoadItemIconImpl(gPlayState, EQUIP_SLOT_B);
    }
}

/* A remote magic pickup arrives with magicLevel already set, so the one frame
 * that grows magicCapacity never runs. The meter width stays 0 and an empty
 * pool draws as "0". Establish the bar once, then leave spent magic alone. */
/* The caught-kid flags are shared, but the "N left" line reads bombersCaughtNum,
 * which only the player who talked to that kid increases. Count the flags instead. */
void SyncBomberProgress() {
    auto& info = gSaveContext.save.saveInfo;
    if (CHECK_WEEKEVENTREG(WEEKEVENTREG_75_40) || CHECK_WEEKEVENTREG(WEEKEVENTREG_84_80) ||
        CHECK_WEEKEVENTREG(WEEKEVENTREG_73_20)) {
        return;
    }
    if (!CHECK_WEEKEVENTREG(WEEKEVENTREG_73_10) && !CHECK_WEEKEVENTREG(WEEKEVENTREG_85_02)) {
        return;
    }
    const uint32_t caughtFlags[] = {
        WEEKEVENTREG_11_01, WEEKEVENTREG_11_02, WEEKEVENTREG_11_04, WEEKEVENTREG_11_08, WEEKEVENTREG_11_10,
        WEEKEVENTREG_76_01, WEEKEVENTREG_76_02, WEEKEVENTREG_76_04, WEEKEVENTREG_76_08, WEEKEVENTREG_76_10,
    };
    int byChase = 0;
    int byWaiting = 0;
    for (int i = 0; i < 5; i++) {
        byChase += CHECK_WEEKEVENTREG(caughtFlags[i]) != 0;
        byWaiting += CHECK_WEEKEVENTREG(caughtFlags[i + 5]) != 0;
    }
    int found = byChase > byWaiting ? byChase : byWaiting;
    if (found > info.bombersCaughtNum) {
        info.bombersCaughtNum = static_cast<int8_t>(found);
    }
    if (found >= 5) {
        SET_WEEKEVENTREG(WEEKEVENTREG_75_40);
        SET_WEEKEVENTREG(WEEKEVENTREG_83_04);
    }
}

/* Runs before the rooftop actors spawn. Skull Kid only plays the drop while the
 * ocarina slot is empty, and a copied item would make him skip it. */
void PrepareOcarinaDrop() {
    if (std::strncmp(gSaveContext.save.saveInfo.playerData.newf, "ZELDA3", 6) != 0) {
        return;
    }
    static int16_t lastEntrance = -2;
    int16_t entrance = gSaveContext.save.entrance;
    if (entrance == lastEntrance) {
        return;
    }
    lastEntrance = entrance;
    if (entrance != ENTRANCE(CLOCK_TOWER_ROOFTOP, 0) || CHECK_QUEST_ITEM(QUEST_SONG_TIME)) {
        return;
    }
    auto& info = gSaveContext.save.saveInfo;
    info.inventory.items[SLOT_OCARINA] = ITEM_NONE;
    for (int form = 0; form < 4; form++) {
        for (int button = 0; button < 4; button++) {
            if (info.equips.buttonItems[form][button] == ITEM_OCARINA_OF_TIME) {
                info.equips.buttonItems[form][button] = ITEM_NONE;
            }
        }
    }
}

void EnsureMagicMeter() {
    auto& player = gSaveContext.save.saveInfo.playerData;
    if (!player.isMagicAcquired || player.magicLevel == 0 || gSaveContext.magicCapacity != 0 ||
        gSaveContext.magicState != MAGIC_STATE_IDLE) {
        return;
    }
    gSaveContext.magicFillTarget = player.magicLevel * MAGIC_NORMAL_METER;
    gSaveContext.magicState = MAGIC_STATE_STEP_CAPACITY;
}

/* Week flags are ORed, which cannot express a flag the story turns back off.
 * The bomber code reveal clears its start flags and reloads North Clock Town;
 * the other player's copy turned them on again and both clients replayed it. */
void NoteWeekClears() {
    auto* week = gSaveContext.save.saveInfo.weekEventReg;
    if (!gWeekSeenInit) {
        std::memcpy(gWeekSeen, week, sizeof(gWeekSeen));
        gWeekSeenInit = true;
        return;
    }
    for (int i = 0; i < 100; i++) {
        uint8_t gone = gWeekSeen[i] & static_cast<uint8_t>(~week[i]);
        uint8_t rose = week[i] & static_cast<uint8_t>(~gWeekSeen[i]);
        gWeekKeepClear[i] = (gWeekKeepClear[i] | gone) & static_cast<uint8_t>(~rose);
        gWeekSeen[i] = week[i];
    }
}

void ResetCycleWeekFlags() {
    std::memset(gWeekKeepClear, 0, sizeof(gWeekKeepClear));
    std::memcpy(gWeekSeen, gSaveContext.save.saveInfo.weekEventReg, sizeof(gWeekSeen));
    gWeekSeenInit = true;
}

/* The player who played Song of Time already ran this. Everyone else has to as
 * well, or their clock and the flags the new cycle clears snap back. */
void ApplyRemoteCycle(int epoch) {
    if (epoch <= gCycleEpoch || gPlayState == nullptr || gApplyingCycle) {
        return;
    }
    gCycleEpoch = epoch;
    gApplyingCycle = true;
    Sram_SaveEndOfCycle(gPlayState);
    gApplyingCycle = false;
    ResetCycleWeekFlags();
    RememberClock();
    gLastTimeHash = 0;
    gLastSceneHash = 0;
    gLiveSwitches = {};
    ResetEnemyDeaths();
    ResetCycleWorld();
    gForceSubscreen = true;
    QueueNote("Dawn of a new day.");
}

void ApplySubscreen(const SubscreenPacket& packet) {
    if (!ProgressSyncRules::NewOrCurrentCycle(packet.cycleEpoch, gCycleEpoch)) {
        return;
    }
    ApplyRemoteCycle(packet.cycleEpoch);
    bool freshCycle = packet.cycleEpoch >= gCycleEpoch;
    auto& info = gSaveContext.save.saveInfo;
    uint8_t before[48];
    std::memcpy(before, info.inventory.items, sizeof(before));

    for (int slot = 0; slot < 48; slot++) {
        uint8_t src = packet.items[slot];
        uint8_t& dst = info.inventory.items[slot];
        if (IsBottleSlot(slot) && gSyncMode == 1) {
            /* The first bottle in this slot is shared. What is inside it stays with whoever filled it. */
            if (dst == ITEM_NONE && IsBottleItem(src)) {
                dst = ITEM_BOTTLE;
            }
        } else if (IsDisposableSlot(slot)) {
            /* Sticks, nuts, bombs, arrows, beans, and kegs are handed out once, then spent per player. */
            if (dst != ITEM_NONE) {
                gDisposableKnown[slot] = true;
            } else if (src != ITEM_NONE && !gDisposableKnown[slot]) {
                dst = src;
                info.inventory.ammo[slot] = packet.ammo[slot];
                gDisposableKnown[slot] = true;
            }
        } else if (slot == SLOT_TRADE_DEED && gSyncMode == 1) {
            // The deed quest advances through one shared inventory slot. An
            // older packet must not replace a deed with the Moon's Tear (or
            // restore a deed that was already handed to the next scrub).
            uint8_t week17 = info.weekEventReg[17] | packet.weekEventReg[17];
            uint8_t week61 = info.weekEventReg[61] | packet.weekEventReg[61];
            uint8_t week62 = info.weekEventReg[62] | packet.weekEventReg[62];
            int earliest = ITEM_MOONS_TEAR;
            if (week17 & 0x80) earliest = ITEM_DEED_LAND;
            if (week61 & 0x10) earliest = ITEM_DEED_SWAMP;
            if (week61 & 0x80) earliest = ITEM_DEED_MOUNTAIN;
            if (week62 & 0x04) earliest = ITEM_DEED_OCEAN;
            if (week62 & 0x20) earliest = ITEM_DEED_OCEAN + 1;
            if (dst >= ITEM_MOONS_TEAR && dst <= ITEM_DEED_OCEAN && dst < earliest) {
                dst = ITEM_NONE;
            }
            if (freshCycle && src >= earliest && src <= ITEM_DEED_OCEAN &&
                (dst == ITEM_NONE || (dst >= ITEM_MOONS_TEAR && dst < src))) {
                dst = src;
            }
        } else if (slot == SLOT_TRADE_KEY_MAMA && gSyncMode == 1) {
            uint8_t week57 = info.weekEventReg[57] | packet.weekEventReg[57];
            uint8_t week86 = info.weekEventReg[86] | packet.weekEventReg[86];
            if ((week57 & 0x08) || (week86 & 0x01)) {
                if (dst == ITEM_LETTER_MAMA) dst = ITEM_NONE;
            } else if (freshCycle && src != ITEM_NONE &&
                       (dst == ITEM_NONE || (dst == ITEM_ROOM_KEY && src == ITEM_LETTER_MAMA))) {
                dst = src;
            }
        } else if (slot == SLOT_TRADE_COUPLE && gSyncMode == 1) {
            uint8_t week27 = info.weekEventReg[27] | packet.weekEventReg[27];
            uint8_t week51 = info.weekEventReg[51] | packet.weekEventReg[51];
            if (week51 & 0x01) {
                dst = ITEM_NONE;
            } else if ((week27 & 0x3E) && dst == ITEM_LETTER_TO_KAFEI) {
                dst = ITEM_NONE;
            } else if (freshCycle && src != ITEM_NONE &&
                       (src == ITEM_PENDANT_OF_MEMORIES || !(week27 & 0x3E)) &&
                       (dst == ITEM_NONE || (dst == ITEM_LETTER_TO_KAFEI && src == ITEM_PENDANT_OF_MEMORIES))) {
                dst = src;
            }
        } else if (slot == SLOT_OCARINA && dst == ITEM_NONE) {
            /* Skull Kid drops the ocarina only while this slot is empty. Filling it
             * from the other player makes him skip that scene. */
        } else if (src != ITEM_NONE) {
            dst = src;
        }
    }
    for (int slot = 0; slot < 24; slot++) {
        if (IsDisposableSlot(slot) || !freshCycle) {
            continue;
        }
        if (packet.ammo[slot] > info.inventory.ammo[slot]) {
            info.inventory.ammo[slot] = packet.ammo[slot];
        }
    }
    for (int upgrade = 0; upgrade < 8; upgrade++) {
        uint32_t mask = gUpgradeMasks[upgrade];
        info.inventory.upgrades = ProgressSyncRules::MergeLevel(info.inventory.upgrades, packet.upgrades, mask,
                                                                 gUpgradeShifts[upgrade]);
    }
    /* The high nibble is a quarter-heart count, not four independent quest flags. */
    uint32_t localQuest = info.inventory.questItems;
    info.inventory.questItems = (localQuest | packet.questItems) & ~kHeartPiecesMask;
    info.inventory.questItems |= ProgressSyncRules::MergeLevel(localQuest, packet.questItems,
                                                               kHeartPiecesMask, QUEST_HEART_PIECE_COUNT) &
                                 kHeartPiecesMask;
    unsigned swordBefore = (info.equips.equipment & gEquipMasks[EQUIP_TYPE_SWORD]) >>
                           gEquipShifts[EQUIP_TYPE_SWORD];
    if (freshCycle) {
        for (int equip = 0; equip < EQUIP_TYPE_MAX; equip++) {
            if (equip == EQUIP_TYPE_SWORD && gSyncMode == 1 &&
                ProgressSyncRules::SmithyHoldsLocalSword(
                    info.permanentSceneFlags[SCENE_KAJIYA].unk_14,
                    (info.equips.equipment & gEquipMasks[EQUIP_TYPE_SWORD]) >> gEquipShifts[EQUIP_TYPE_SWORD])) {
                /* The player who handed over a sword must wait for the smithy reward. */
                continue;
            }
            uint16_t mask = gEquipMasks[equip];
            info.equips.equipment = ProgressSyncRules::MergeLevel(info.equips.equipment, packet.equipment, mask,
                                                                   gEquipShifts[equip]);
        }
    }
    for (int form = 0; form < 4; form++) {
        for (int button = 0; button < 4; button++) {
            /* ITEM_FD is the locked Deku B placeholder, not a collected item. */
            uint8_t src = packet.buttonItems[form][button];
            if (src == ITEM_OCARINA_OF_TIME && info.inventory.items[SLOT_OCARINA] == ITEM_NONE) {
                src = ITEM_NONE;
            }
            bool tradeButton = src >= ITEM_MOONS_TEAR && src <= ITEM_PENDANT_OF_MEMORIES;
            if (tradeButton && info.inventory.items[SLOT(src)] != src) {
                continue;
            }
            int disposable = DisposableSlotForItem(src);
            bool usedUp = disposable >= 0 && gDisposableKnown[disposable] &&
                          info.inventory.items[disposable] == ITEM_NONE;
            if (IsBottleItem(src)) {
                if (info.equips.buttonItems[form][button] == ITEM_NONE) {
                    info.equips.buttonItems[form][button] = ITEM_BOTTLE;
                }
            } else if (!usedUp && src != ITEM_NONE && src != ITEM_FD) {
                if (freshCycle || !tradeButton) {
                    info.equips.buttonItems[form][button] = src;
                }
            }
            if (packet.cButtonSlots[form][button] != ITEM_NONE) {
                info.equips.cButtonSlots[form][button] = packet.cButtonSlots[form][button];
            }
        }
    }
    for (int form = 0; form < 4; form++) {
        for (int button = 0; button < 4; button++) {
            uint8_t& equipped = info.equips.buttonItems[form][button];
            if (equipped >= ITEM_MOONS_TEAR && equipped <= ITEM_PENDANT_OF_MEMORIES &&
                info.inventory.items[SLOT(equipped)] != equipped) {
                equipped = ITEM_NONE;
            }
        }
    }
    if (gSyncMode == 1) {
        for (int dungeon = 0; dungeon < 10; dungeon++) {
            uint8_t src = packet.dungeonItems[dungeon];
            /* Bit 0 is the boss key. Song of Time takes it back. */
            if (!freshCycle) {
                src = static_cast<uint8_t>(src & ~1u);
            }
            info.inventory.dungeonItems[dungeon] |= src;
        }
        if (freshCycle) {
            for (int dungeon = 0; dungeon < 9; dungeon++) {
                int8_t src = packet.dungeonKeys[dungeon];
                int8_t& dst = info.inventory.dungeonKeys[dungeon];
                if (dst < 0) {
                    dst = src;
                } else if (src >= 0 && src > dst) {
                    dst = src;
                }
            }
        }
    }
    if (freshCycle) {
        for (int dungeon = 0; dungeon < 10; dungeon++) {
            if (packet.strayFairies[dungeon] > info.inventory.strayFairies[dungeon]) {
                info.inventory.strayFairies[dungeon] = packet.strayFairies[dungeon];
            }
        }
        uint16_t swamp = std::max<uint16_t>(packet.skullTokenCount >> 16, info.skullTokenCount >> 16);
        uint16_t ocean = std::max<uint16_t>(packet.skullTokenCount & 0xFFFF, info.skullTokenCount & 0xFFFF);
        info.skullTokenCount = (static_cast<uint32_t>(swamp) << 16) | ocean;
    }
    gSaveContext.save.saveInfo.pictoFlags0 |= packet.pictoFlags0;
    if (packet.healthCapacity > info.playerData.healthCapacity) {
        info.playerData.healthCapacity = packet.healthCapacity;
    }
    if (packet.magicLevel > info.playerData.magicLevel) {
        info.playerData.magicLevel = packet.magicLevel;
    }
    info.playerData.isMagicAcquired |= packet.magicAcquired;
    info.playerData.isDoubleMagicAcquired |= packet.doubleMagic;
    info.playerData.doubleDefense |= packet.doubleDefense;
    if (packet.defenseHearts > info.inventory.defenseHearts) {
        info.inventory.defenseHearts = packet.defenseHearts;
    }
    unsigned swordAfter = (info.equips.equipment & gEquipMasks[EQUIP_TYPE_SWORD]) >>
                          gEquipShifts[EQUIP_TYPE_SWORD];
    if (swordBefore < EQUIP_VALUE_SWORD_RAZOR && swordAfter == EQUIP_VALUE_SWORD_RAZOR) {
        info.playerData.swordHealth = packet.swordHealth;
    }
    for (int i = 0; i < 100; i++) {
        auto& week = gSaveContext.save.saveInfo.weekEventReg[i];
        week = (week | packet.weekEventReg[i]) & static_cast<uint8_t>(~gWeekKeepClear[i]);
        gWeekSeen[i] = week;
    }
    gWeekSeenInit = true;
    ApplyRanchProgress();
    if (freshCycle) {
        gSaveContext.eventInf[5] |= static_cast<uint8_t>(packet.eventInf5 & kBossIntro5);
        gSaveContext.eventInf[6] |= static_cast<uint8_t>(packet.eventInf6 & kBossIntro6);
    }
    for (int i = 0; i < 7; i++) {
        info.scenesVisible[i] |= packet.scenesVisible[i];
    }
    info.worldMapCloudVisibility |= packet.worldMapCloudVisibility;
    RepairDekuBubble();
    EnsureMagicMeter();
    SyncBomberProgress();
    for (int scene = 0; scene < MM_COOP_SCENES; scene++) {
        auto& perm = gSaveContext.save.saveInfo.permanentSceneFlags[scene];
        perm.chest |= packet.permChest[scene];
        perm.switch0 |= packet.permSwitch0[scene];
        perm.switch1 |= packet.permSwitch1[scene];
        perm.clearedRoom |= packet.permCleared[scene];
        perm.collectible |= packet.permCollect[scene];
        if (scene == SCENE_YOUSEI_IZUMI && gSyncMode == 1) {
            /* Four five-bit fairy counts share this word; OR can invent a larger count. */
            perm.unk_14 = ProgressSyncRules::MergeFairyFountain(perm.unk_14, packet.permUnk[scene]);
        } else if (scene == SCENE_KAJIYA && gSyncMode == 1) {
            uint16_t swordMask = gEquipMasks[EQUIP_TYPE_SWORD];
            unsigned shift = gEquipShifts[EQUIP_TYPE_SWORD];
            unsigned localSword = (info.equips.equipment & swordMask) >> shift;
            unsigned remoteSword = (packet.equipment & swordMask) >> shift;
            /* A claimed sword finishes the shared job, including for players elsewhere. */
            perm.unk_14 = ProgressSyncRules::MergeSmithyState(perm.unk_14, packet.permUnk[scene], localSword,
                                                               remoteSword);
        } else if (scene == SCENE_LABO && gSyncMode == 1) {
            // The low three bits are an egg count, not independent flags.
            uint32_t remoteUnk = freshCycle ? packet.permUnk[scene] : 0;
            uint32_t localCount = perm.unk_14 & 7;
            uint32_t remoteCount = remoteUnk & 7;
            perm.unk_14 = ((perm.unk_14 | remoteUnk) & ~7u) |
                          std::max(localCount, remoteCount);
        } else {
            perm.unk_14 |= packet.permUnk[scene];
        }
        perm.rooms |= packet.permRooms[scene];
    }
    /* Song of Soaring destinations. ORing keeps every statue any player has woken. */
    uint16_t owls = info.playerData.owlActivationFlags | packet.owlActivationFlags;
    if (info.playerData.owlWarpId == OWL_WARP_NONE && owls != 0) {
        for (int owl = 0; owl <= OWL_WARP_STONE_TOWER; owl++) {
            if ((owls & (1u << owl)) != 0) {
                info.playerData.owlWarpId = static_cast<uint8_t>(owl);
                break;
            }
        }
    }
    info.playerData.owlActivationFlags = owls;

    if (gSyncMode == 1 && ProgressSyncRules::SmithyHoldsLocalSword(
                              info.permanentSceneFlags[SCENE_KAJIYA].unk_14,
                              (info.equips.equipment & gEquipMasks[EQUIP_TYPE_SWORD]) >>
                                  gEquipShifts[EQUIP_TYPE_SWORD])) {
        info.equips.buttonItems[0][EQUIP_SLOT_B] = ITEM_NONE;
    }

    int gained = 0;
    const char* last = "an item";
    for (int slot = 0; slot < 48; slot++) {
        if (before[slot] == ITEM_NONE && info.inventory.items[slot] != ITEM_NONE) {
            gained++;
            last = ItemLabel(info.inventory.items[slot]);
        }
    }
    if (gained == 1) {
        QueueNote(std::string("You obtained ") + last + ".");
    } else if (gained > 1) {
        QueueNote("You obtained " + std::to_string(gained) + " items.");
    }
}

void ApplySceneTime(const SceneTimePacket& packet) {
    if (gSyncMode != 1) {
        return;
    }
    ApplyRemoteCycle(packet.cycleEpoch);
    if (packet.cycleEpoch < gCycleEpoch) {
        return;
    }
    for (int scene = 0; scene < MM_COOP_SCENES; scene++) {
        auto& cycle = gSaveContext.cycleSceneFlags[scene];
        cycle.chest |= packet.cycleChest[scene];
        cycle.switch0 |= packet.cycleSwitch0[scene];
        cycle.switch1 |= packet.cycleSwitch1[scene];
        cycle.clearedRoom |= packet.cycleCleared[scene];
        cycle.collectible |= packet.cycleCollect[scene];
    }
    StoreCycle(packet.scene, packet.chest, packet.switch0, packet.switch1, packet.cleared, packet.collect);
    ApplyLiveScene(packet.scene, packet.chest, packet.switch0, packet.switch1, packet.cleared, packet.collect,
                   packet.temp, packet.tempHigh, packet.clearedTemp);
}

void ApplySceneCollect(const SceneCollectPacket& packet) {
    if (gSyncMode == 1 || !ProgressSyncRules::SameCycle(packet.cycleEpoch, gCycleEpoch)) {
        return;
    }
    for (int scene = 0; scene < MM_COOP_SCENES; scene++) {
        gSaveContext.cycleSceneFlags[scene].collectible |= packet.cycleCollect[scene];
        gSaveContext.save.saveInfo.permanentSceneFlags[scene].collectible |= packet.cycleCollect[scene];
    }
    if (packet.scene >= 0 && packet.scene < MM_COOP_SCENES) {
        gSaveContext.cycleSceneFlags[packet.scene].collectible |= packet.collect;
        gSaveContext.save.saveInfo.permanentSceneFlags[packet.scene].collectible |= packet.collect;
    }
    if (SaveReady() && gPlayState->sceneId == packet.scene) {
        gPlayState->actorCtx.sceneFlags.collectible[0] |= packet.collect;
    }
}

bool RememberStrayFairy(const StrayFairyPacket& packet) {
    for (int i = 0; i < gStrayFairiesSeenCount; i++) {
        const StrayFairyPacket& seen = gStrayFairiesSeen[i];
        if (seen.scene == packet.scene && seen.dungeon == packet.dungeon && seen.type == packet.type &&
            seen.flag == packet.flag) {
            return false;
        }
    }
    if (gStrayFairiesSeenCount >= static_cast<int>(std::size(gStrayFairiesSeen))) {
        return false;
    }
    gStrayFairiesSeen[gStrayFairiesSeenCount++] = packet;
    return true;
}

bool StrayFairyFlagSet(const StrayFairyPacket& packet) {
    if (gPlayState != nullptr && gPlayState->sceneId == packet.scene) {
        if (packet.type == STRAY_FAIRY_TYPE_CHEST && Flags_GetTreasure(gPlayState, packet.flag)) return true;
        if (packet.type == STRAY_FAIRY_TYPE_COLLECTIBLE && Flags_GetCollectible(gPlayState, packet.flag)) return true;
        if (packet.type != STRAY_FAIRY_TYPE_CHEST && packet.type != STRAY_FAIRY_TYPE_COLLECTIBLE &&
            Flags_GetSwitch(gPlayState, packet.flag)) return true;
    }
    int original = Play_GetOriginalSceneId(packet.scene);
    if (original < 0 || original >= MM_COOP_SCENES) {
        return false;
    }
    int flagScene = packet.scene == SCENE_INISIE_R ? packet.scene : original;
    const auto& flags = gSaveContext.cycleSceneFlags[packet.type == STRAY_FAIRY_TYPE_COLLECTIBLE ? flagScene : original];
    if (packet.flag < 32) {
        uint32_t mask = 1u << packet.flag;
        if (packet.type == STRAY_FAIRY_TYPE_CHEST) return (flags.chest & mask) != 0;
        if (packet.type == STRAY_FAIRY_TYPE_COLLECTIBLE) return (flags.collectible & mask) != 0;
        return (flags.switch0 & mask) != 0;
    }
    if (packet.flag < 64 && packet.type != STRAY_FAIRY_TYPE_CHEST &&
        packet.type != STRAY_FAIRY_TYPE_COLLECTIBLE) {
        return (flags.switch1 & (1u << (packet.flag - 32))) != 0;
    }
    return false;
}

void SetStrayFairyFlag(const StrayFairyPacket& packet) {
    int original = Play_GetOriginalSceneId(packet.scene);
    if (original >= 0 && original < MM_COOP_SCENES && packet.flag < 64) {
        int flagScene = packet.scene == SCENE_INISIE_R ? packet.scene : original;
        auto& flags = gSaveContext.cycleSceneFlags[packet.type == STRAY_FAIRY_TYPE_COLLECTIBLE ? flagScene : original];
        if (packet.flag < 32) {
            uint32_t mask = 1u << packet.flag;
            if (packet.type == STRAY_FAIRY_TYPE_CHEST) flags.chest |= mask;
            else if (packet.type == STRAY_FAIRY_TYPE_COLLECTIBLE) flags.collectible |= mask;
            else flags.switch0 |= mask;
        } else if (packet.type != STRAY_FAIRY_TYPE_CHEST && packet.type != STRAY_FAIRY_TYPE_COLLECTIBLE) {
            flags.switch1 |= 1u << (packet.flag - 32);
        }
    }
    if (gPlayState != nullptr && gPlayState->sceneId == packet.scene) {
        if (packet.type == STRAY_FAIRY_TYPE_CHEST) Flags_SetTreasure(gPlayState, packet.flag);
        else if (packet.type == STRAY_FAIRY_TYPE_COLLECTIBLE) Flags_SetCollectible(gPlayState, packet.flag);
        else Flags_SetSwitch(gPlayState, packet.flag);
    }
}

void ApplyStrayFairy(const StrayFairyPacket& packet) {
    if (gSyncMode != 1) {
        return;
    }
    if (!SaveReady()) {
        if (gPendingFairies.size() < 256) {
            gPendingFairies.push_back(packet);
        }
        return;
    }
    ApplyRemoteCycle(packet.cycleEpoch);
    if (!ProgressSyncRules::SameCycle(packet.cycleEpoch, gCycleEpoch) ||
        packet.scene < 0 || packet.scene >= MM_COOP_SCENES || packet.dungeon >= 10 || packet.type > STRAY_FAIRY_TYPE_COLLECTIBLE ||
        packet.flag >= 0x80 || !RememberStrayFairy(packet)) {
        return;
    }
    bool alreadyCollected = StrayFairyFlagSet(packet);
    SetStrayFairyFlag(packet);
    if (gPlayState != nullptr && gPlayState->sceneId == packet.scene) {
        for (Actor* fairy = gPlayState->actorCtx.actorLists[ACTORCAT_ITEMACTION].first; fairy != nullptr;) {
            Actor* next = fairy->next;
            if (fairy->id == ACTOR_EN_ELFORG && fairy->update != nullptr &&
                STRAY_FAIRY_TYPE(fairy) == packet.type && STRAY_FAIRY_GET_FLAG(fairy) == packet.flag) {
                Actor_Kill(fairy);
            }
            fairy = next;
        }
    }
    if (!alreadyCollected) {
        auto& count = gSaveContext.save.saveInfo.inventory.strayFairies[packet.dungeon];
        if (count < 15) {
            count++;
            gForceSubscreen = true;
        }
    }
}

void ResendStrayFairies() {
    if (!SaveReady() || (!gIsHost && !gWelcome)) {
        return;
    }
    gStrayFairyResend++;
    bool newPeer = gFairyResendNow.exchange(false);
    if (!newPeer && gStrayFairyResend < 120) {
        return;
    }
    int peersAtStart[MM_COOP_SLOTS];
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        peersAtStart[slot] = gPeerFd[slot];
    }
    gStrayFairyResend = 0;
    for (int i = 0; i < gStrayFairiesSeenCount; i++) {
        SendPacket(PKT_STRAY_FAIRY, gStrayFairiesSeen[i]);
    }
    if (newPeer) {
        for (int i = 0; i < gHeartPiecesSeenCount; i++) {
            HeartPiecePacket replay = gHeartPiecesSeen[i];
            replay.replay = 1;
            SendPacket(PKT_HEART_PIECE, replay);
        }
    }
    if (gIsHost && newPeer) {
        for (int slot = 1; slot < MM_COOP_SLOTS; slot++) {
            if (peersAtStart[slot] >= 0 && gPeerFd[slot] == peersAtStart[slot]) {
                gPeerReady[slot] = true;
            }
        }
    }
}

bool RememberHeartPiece(const HeartPiecePacket& packet, bool local = false) {
    for (int i = 0; i < gHeartPiecesSeenCount; i++) {
        const HeartPiecePacket& seen = gHeartPiecesSeen[i];
        if (packet.sourceId < 0 || seen.sourceId < 0) {
            if (seen.slot == packet.slot && seen.sequence == packet.sequence &&
                seen.instanceNonce == packet.instanceNonce) return false;
        } else if (seen.scene == packet.scene && seen.sourceId == packet.sourceId &&
                   seen.sourceParams == packet.sourceParams && seen.sourceRoom == packet.sourceRoom &&
                   seen.homeX == packet.homeX && seen.homeY == packet.homeY &&
                   seen.homeZ == packet.homeZ) {
            return false;
        }
    }
    if (gHeartPiecesSeenCount >= static_cast<int>(std::size(gHeartPiecesSeen))) {
        return false;
    }
    gHeartPiecesSeen[gHeartPiecesSeenCount] = packet;
    gHeartPiecesLocal[gHeartPiecesSeenCount++] = local;
    return true;
}

void AddSharedHeartPiece() {
    auto& info = gSaveContext.save.saveInfo;
    uint32_t count = (info.inventory.questItems & kHeartPiecesMask) >> QUEST_HEART_PIECE_COUNT;
    info.inventory.questItems &= ~kHeartPiecesMask;
    if (count >= 3) {
        info.playerData.healthCapacity += 0x10;
        info.playerData.health += 0x10;
    } else {
        info.inventory.questItems |= (count + 1) << QUEST_HEART_PIECE_COUNT;
    }
    gForceSubscreen = true;
}

void UndoDuplicateHeartPiece() {
    auto& info = gSaveContext.save.saveInfo;
    uint32_t count = (info.inventory.questItems & kHeartPiecesMask) >> QUEST_HEART_PIECE_COUNT;
    info.inventory.questItems &= ~kHeartPiecesMask;
    if (count == 0 && info.playerData.healthCapacity > 0x30) {
        info.playerData.healthCapacity -= 0x10;
        info.playerData.health = std::min(info.playerData.health, info.playerData.healthCapacity);
        info.inventory.questItems |= 3u << QUEST_HEART_PIECE_COUNT;
    } else if (count > 0) {
        info.inventory.questItems |= (count - 1) << QUEST_HEART_PIECE_COUNT;
    }
    gForceSubscreen = true;
}

void ApplyHeartPiece(const HeartPiecePacket& packet) {
    if (gSyncMode != 1 || packet.slot >= MM_COOP_SLOTS || (!packet.replay && packet.slot == gLocalSlot) ||
        (packet.item != ITEM_HEART_PIECE && packet.item != ITEM_HEART_PIECE_2)) {
        return;
    }
    if (!SaveReady()) {
        if (gPendingHeartPieces.size() < 128) gPendingHeartPieces.push_back(packet);
        return;
    }
    if (RememberHeartPiece(packet) && !packet.replay) {
        AddSharedHeartPiece();
    }
}

void NoteLocalHeartPiece(uint8_t item) {
    if (gSyncMode != 1 || !SaveReady() || (item != ITEM_HEART_PIECE && item != ITEM_HEART_PIECE_2)) {
        return;
    }
    HeartPiecePacket packet = {};
    packet.scene = gPlayState->sceneId;
    packet.slot = gLocalSlot;
    packet.item = item;
    packet.sequence = ++gHeartPieceSequence;
    packet.instanceNonce = gHeartInstanceNonce;
    Player* player = GET_PLAYER(gPlayState);
    Actor* source = player != nullptr ? player->interactRangeActor : nullptr;
    if (source != nullptr) {
        packet.sourceId = source->id;
        packet.sourceParams = source->params;
        packet.sourceRoom = source->room;
        packet.homeX = source->home.pos.x;
        packet.homeY = source->home.pos.y;
        packet.homeZ = source->home.pos.z;
    } else {
        packet.sourceId = -1;
    }
    if (RememberHeartPiece(packet, true)) {
        SendPacket(PKT_HEART_PIECE, packet);
    } else {
        UndoDuplicateHeartPiece();
    }
}

std::string SceneName(int16_t scene) {
    switch (scene) {
#define DEFINE_SCENE(_name, _enumValue, _textId, _drawId, _restriction, _persistent, _entrance, _spawn, _humanName) \
    case _enumValue:                                                                                               \
        return _humanName;
#define DEFINE_SCENE_UNSET(_enumValue)
#include "tables/scene_table.h"
#undef DEFINE_SCENE
#undef DEFINE_SCENE_UNSET
        default:
            return "a new scene";
    }
}

void ApplyScene(const ScenePacket& packet) {
    if (packet.slot >= MM_COOP_SLOTS || packet.slot == gLocalSlot) {
        return;
    }
    if (gRemoteScene[packet.slot] != packet.scene) {
        gRemoteScene[packet.slot] = packet.scene;
        std::string name = packet.name[0] != 0 ? packet.name : std::string("P") + std::to_string(packet.slot + 1);
        ShowNote(name + " entered " + SceneName(packet.scene));
        if (SaveReady() && packet.scene == gPlayState->sceneId) {
            gLastSceneHash = 0;
        }
    }
}

void NoteLocalDisposables() {
    auto& items = gSaveContext.save.saveInfo.inventory.items;
    for (int slot = 0; slot < 48; slot++) {
        if (IsDisposableSlot(slot) && items[slot] != ITEM_NONE) {
            gDisposableKnown[slot] = true;
        }
    }
}

std::filesystem::path SharedBankPath() {
#ifdef __linux__
    const char* root = std::getenv("MM_PROFILE_ROOT");
    if (root != nullptr && *root) {
        return std::filesystem::path(root) / ("shared-bank-" +
            std::to_string(HashBytes(gLobby.data(), gLobby.size())) + ".state");
    }
#endif
    return {};
}

void PublishPersistentBank(const std::filesystem::path& path) {
    int now = HS_GET_BANK_RUPEES();
    int delta = gBankReady ? now - gBankSent : 0;
    bool first = !gBankReady;
    if (first || delta != 0 || (++gBankTick % 10) == 0) {
        auto result = SharedBankStore::Update(path, now, delta);
        static bool reportedError = false;
        if (!result.ok) {
            if (!reportedError) {
                SDL_Log("Could not read/write shared bank account: %s", path.c_str());
                QueueNote("Shared bank could not be saved. Synchronization will retry.");
                reportedError = true;
            }
            return;
        }
        reportedError = false;
        // Applying an account update also resets the local baseline. It is not
        // another deposit/withdrawal to send back on the next frame.
        gBankBackupPending |= delta != 0 || now != result.balance;
        HS_SET_BANK_RUPEES(result.balance);
        gBankSent = static_cast<int16_t>(result.balance);
        gBankReady = true;
    }
    if (gBankBackupPending && StateBackup_SaveBankChange()) {
        gBankBackupPending = false;
    }
}

void PublishHostBank() {
    gHostBankSeq++;
    gBankSent = static_cast<int16_t>(HS_GET_BANK_RUPEES());
    BankPacket absolute = {};
    absolute.absolute = gBankSent;
    absolute.seq = gHostBankSeq;
    absolute.fromHost = 1;
    SendPacket(PKT_BANK, absolute);
}

void PublishBank() {
    if (!SaveReady()) {
        return;
    }
    auto path = SharedBankPath();
    if (!path.empty()) {
        PublishPersistentBank(path);
        return;
    }
    if (!gIsHost && !gWelcome) return;
    int16_t now = static_cast<int16_t>(HS_GET_BANK_RUPEES());
    gBankTick++;
    if (!gBankReady) {
        gBankSent = now;
        gBankReady = true;
        if (gIsHost) {
            PublishHostBank();
        } else {
            BankPacket packet = {};
            packet.absolute = now;
            packet.initial = 1;
            SendPacket(PKT_BANK, packet);
        }
        return;
    }
    if (gIsHost && now != gBankSent) {
        PublishHostBank();
        return;
    }
    if (!gIsHost && now != gBankSent) {
        BankPacket packet = {};
        packet.delta = static_cast<int16_t>(now - gBankSent);
        gBankSent = now;
        SendPacket(PKT_BANK, packet);
        return;
    }
    if (gIsHost && (gBankTick % 60) == 0) {
        BankPacket packet = {};
        packet.absolute = gBankSent;
        packet.seq = gHostBankSeq;
        packet.fromHost = 1;
        SendPacket(PKT_BANK, packet);
    }
}

void ApplyBank(const BankPacket& packet) {
    // Local profile sessions use the locked durable account. A delayed network
    // snapshot must never roll that account back or discard a local delta.
    if (!SharedBankPath().empty() || !SaveReady()) {
        return;
    }
    if (gIsHost) {
        if (packet.initial && packet.absolute > static_cast<int16_t>(HS_GET_BANK_RUPEES())) {
            HS_SET_BANK_RUPEES(packet.absolute);
            PublishHostBank();
            return;
        }
        if (packet.delta == 0) {
            return;
        }
        int32_t next = static_cast<int32_t>(HS_GET_BANK_RUPEES()) + packet.delta;
        if (next < 0) {
            next = 0;
        }
        HS_SET_BANK_RUPEES(next);
        PublishHostBank();
        return;
    }
    if (!packet.fromHost || packet.seq == 0 || packet.seq == gBankSeqSeen) {
        return;
    }
    gBankSeqSeen = packet.seq;
    HS_SET_BANK_RUPEES(packet.absolute);
    gBankSent = packet.absolute;
    gBankReady = true;
}

void ResetCycleWorld() {
    gRanch = {};
    gRanchKnown = gRanchDefenderSeen = gRanchRequested = false;
    std::memset(gActorSyncValid, 0, sizeof(gActorSyncValid));
    std::memset(gEggSwitchMasks, 0, sizeof(gEggSwitchMasks));
    std::memset(gBoxes, 0, sizeof(gBoxes));
    std::memset(gStrayFairiesSeen, 0, sizeof(gStrayFairiesSeen));
    gStrayFairiesSeenCount = 0;
    gStrayFairyResend = 0;
    gFairyResendNow = false;
    gBoxTick = 0;
}

PushedBox* FindBox(int16_t scene, int8_t room, int16_t params, float x, float y, float z) {
    for (PushedBox& box : gBoxes) {
        if (!box.used || box.scene != scene || box.params != params) {
            continue;
        }
        if (box.room >= 0 && room >= 0 && box.room != room) {
            continue;
        }
        if (DistSq(box.spawnX, box.spawnY, box.spawnZ, x, y, z) < 4.0f) {
            return &box;
        }
    }
    return nullptr;
}

PushedBox* AddBox(int16_t scene, int8_t room, int16_t params, float x, float y, float z) {
    PushedBox* slot = nullptr;
    for (PushedBox& box : gBoxes) {
        if (!box.used) {
            slot = &box;
            break;
        }
    }
    if (slot == nullptr) {
        slot = &gBoxes[0];
    }
    *slot = {};
    slot->used = true;
    slot->scene = scene;
    slot->room = room;
    slot->params = params;
    slot->spawnX = x;
    slot->spawnY = y;
    slot->spawnZ = z;
    slot->x = x;
    slot->y = y;
    slot->z = z;
    return slot;
}

void OnAfterCycle() {
    if (gApplyingCycle || gPlayState == nullptr) {
        return;
    }
    gCycleEpoch++;
    gLastTimeHash = 0;
    gLastSceneHash = 0;
    gLiveSwitches = {};
    ResetCycleWeekFlags();
    ResetEnemyDeaths();
    ResetCycleWorld();
    gForceSubscreen = true;
    CyclePacket packet = {};
    packet.epoch = gCycleEpoch;
    SendPacket(PKT_CYCLE, packet);
}

void PublishSave() {
    if (!SaveReady()) {
        return;
    }
    NoteLocalDisposables();
    RepairDekuBubble();
    EnsureMagicMeter();
    SyncBomberProgress();
    gSubTick++;
    if (LinkBusy() || (gSubTick % 400) == 0) {
        gForceSubscreen = true;
    }
    SubscreenPacket subscreen = CaptureSubscreen();
    uint32_t subHash = HashBytes(&subscreen, sizeof(subscreen));
    if (gForceSubscreen || subHash != gLastSubHash) {
        gLastSubHash = subHash;
        gForceSubscreen = false;
        SendPacket(PKT_SUBSCREEN, subscreen);
    }

    if (gSyncMode == 1) {
        SceneTimePacket scene = CaptureSceneTime();
        uint32_t sceneHash = HashBytes(&scene, sizeof(scene));
        if (sceneHash != gLastSceneHash) {
            gLastSceneHash = sceneHash;
            SendPacket(PKT_SCENE_TIME, scene);
        }
        PublishClock(false);
    } else {
        SceneCollectPacket collect = {};
        collect.scene = gPlayState->sceneId;
        collect.collect = gPlayState->actorCtx.sceneFlags.collectible[0];
        collect.cycleEpoch = gCycleEpoch;
        for (int scene = 0; scene < MM_COOP_SCENES; scene++) {
            collect.cycleCollect[scene] = gSaveContext.cycleSceneFlags[scene].collectible;
        }
        uint32_t sceneHash = HashBytes(&collect, sizeof(collect));
        if (sceneHash != gLastSceneHash) {
            gLastSceneHash = sceneHash;
            SendPacket(PKT_SCENE_COLLECT, collect);
        }
    }

    if (gPlayState->sceneId != gRemoteScene[gLocalSlot]) {
        gRemoteScene[gLocalSlot] = gPlayState->sceneId;
        ScenePacket scene = {};
        scene.slot = gLocalSlot;
        scene.scene = gPlayState->sceneId;
        scene.form = gSaveContext.save.playerForm;
        std::strncpy(scene.name, gNick.c_str(), sizeof(scene.name) - 1);
        SendPacket(PKT_SCENE, scene);
    }
}

void AcceptSubscreen(const SubscreenPacket& packet) {
    if (!SaveReady()) {
        gPendingSub = packet;
        gHaveSub = true;
        return;
    }
    ApplySubscreen(packet);
    if (gIsHost) {
        gLastSubHash = 0;
    } else {
        SubscreenPacket local = CaptureSubscreen();
        gLastSubHash = HashBytes(&local, sizeof(local));
    }
}

void AcceptSceneTime(const SceneTimePacket& packet) {
    if (!SaveReady()) {
        gPendingScene = packet;
        gHaveScene = true;
        return;
    }
    ApplySceneTime(packet);
    if (gIsHost) {
        gLastSceneHash = 0;
    } else if (gSyncMode == 1) {
        SceneTimePacket local = CaptureSceneTime();
        gLastSceneHash = HashBytes(&local, sizeof(local));
    }
}

void AcceptSceneCollect(const SceneCollectPacket& packet) {
    if (!SaveReady()) {
        gPendingCollect = packet;
        gHaveCollect = true;
        return;
    }
    ApplySceneCollect(packet);
    if (gIsHost) {
        gLastSceneHash = 0;
    } else if (gSyncMode != 1) {
        SceneCollectPacket local = {};
        local.scene = gPlayState->sceneId;
        local.collect = gPlayState->actorCtx.sceneFlags.collectible[0];
        local.cycleEpoch = gCycleEpoch;
        for (int scene = 0; scene < MM_COOP_SCENES; scene++) {
            local.cycleCollect[scene] = gSaveContext.cycleSceneFlags[scene].collectible;
        }
        gLastSceneHash = HashBytes(&local, sizeof(local));
    }
}

void AcceptTime(const TimePacket& packet) {
    if (!SaveReady()) {
        gPendingTime = packet;
        gHaveTime = true;
        return;
    }
    ApplyTime(packet);
}

int AmmoCap(uint8_t item) {
    switch (item) {
        case ITEM_BOW:
            return CUR_CAPACITY(UPG_QUIVER);
        case ITEM_BOMB:
        case ITEM_BOMBCHU:
            return CUR_CAPACITY(UPG_BOMB_BAG);
        case ITEM_DEKU_STICK:
            return CUR_CAPACITY(UPG_DEKU_STICKS);
        case ITEM_DEKU_NUT:
            return CUR_CAPACITY(UPG_DEKU_NUTS);
        case ITEM_MAGIC_BEANS:
            return 20;
        case ITEM_POWDER_KEG:
            return 1;
        default:
            return 0;
    }
}

const char* GiftName(uint8_t item) {
    switch (item) {
        case ITEM_BOW:
            return "arrows";
        case ITEM_BOMB:
            return "bombs";
        case ITEM_BOMBCHU:
            return "bombchus";
        case ITEM_DEKU_STICK:
            return "sticks";
        case ITEM_DEKU_NUT:
            return "nuts";
        case ITEM_MAGIC_BEANS:
            return "beans";
        case ITEM_POWDER_KEG:
            return "powder kegs";
        default:
            return "items";
    }
}

void CopyPeerName(char* dst, int slot) {
    const char* src = gLivePose[slot].name;
    int n = 0;
    for (int i = 0; src[i] != 0 && n < 10; i++) {
        unsigned char c = static_cast<unsigned char>(src[i]);
        if (c >= 32 && c < 127) {
            dst[n++] = static_cast<char>(c);
        }
    }
    if (n == 0) {
        dst[0] = 'P';
        dst[1] = static_cast<char>('1' + slot);
        n = 2;
    }
    dst[n] = 0;
}

int CollectGiftPeers(GiftPeer* peers) {
    int count = 0;
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        if (slot == gLocalSlot) {
            continue;
        }
        bool connected = gLivePose[slot].active != 0 || (gIsHost && gPeerFd[slot] >= 0);
        if (!connected) {
            continue;
        }
        peers[count].slot = slot;
        CopyPeerName(peers[count].name, slot);
        count++;
    }
    return count;
}

int AmountChoices(int have, int* out) {
    int steps[] = {1, 5, 10, 20, 30, 40, 50, have};
    int count = 0;
    for (int step : steps) {
        if (step <= 0 || step > have) {
            continue;
        }
        bool seen = false;
        for (int i = 0; i < count; i++) {
            seen = seen || out[i] == step;
        }
        if (!seen) {
            out[count++] = step;
        }
    }
    return count;
}

void AddAmmo(uint8_t item, int amount) {
    int slot = DisposableSlotForItem(item);
    if (slot < 0 || amount <= 0) {
        return;
    }
    auto& info = gSaveContext.save.saveInfo.inventory;
    int cap = AmmoCap(item);
    if (cap <= 0) {
        return;
    }
    if (info.items[slot] == ITEM_NONE) {
        info.items[slot] = item;
        gDisposableKnown[slot] = true;
    }
    int next = info.ammo[slot] + amount;
    if (next > cap) {
        next = cap;
    }
    if (next < 0) {
        next = 0;
    }
    info.ammo[slot] = static_cast<int8_t>(next);
}

void ApplyGift(const GiftPacket& packet) {
    if (!ProgressSyncRules::SameCycle(packet.cycleEpoch, gCycleEpoch) || packet.toSlot != gLocalSlot ||
        packet.fromSlot >= MM_COOP_SLOTS || packet.amount <= 0) {
        return;
    }
    int slot = DisposableSlotForItem(packet.item);
    if (slot < 0) {
        return;
    }
    int cap = AmmoCap(packet.item);
    auto& info = gSaveContext.save.saveInfo.inventory;
    int room = 0;
    if (cap > 0) {
        int cur = info.items[slot] == ITEM_NONE ? 0 : info.ammo[slot];
        room = cap - cur;
        if (room < 0) {
            room = 0;
        }
    }
    int take = packet.amount < room ? packet.amount : room;
    if (take > 0) {
        AddAmmo(packet.item, take);
    }
    int left = packet.amount - take;
    char fromName[12];
    CopyPeerName(fromName, packet.fromSlot);
    if (packet.giveBack) {
        if (take > 0) {
            QueueNote(std::string(fromName) + " could not carry " + std::to_string(take) + ".");
        }
        return;
    }
    if (left > 0) {
        GiftPacket back = {};
        back.fromSlot = gLocalSlot;
        back.toSlot = packet.fromSlot;
        back.item = packet.item;
        back.giveBack = 1;
        back.amount = static_cast<int16_t>(left);
        back.cycleEpoch = gCycleEpoch;
        SendPacket(PKT_GIFT, back);
    }
    if (take > 0) {
        QueueNote(std::string(fromName) + " sent you " + std::to_string(take) + " " + GiftName(packet.item) + ".");
    }
}

int PauseTextWidth(const char* text, int height) {
    int width = 0;
    for (const char* c = text; *c != 0; c++) {
        int advance = static_cast<int>(Ship_GetCharFontWidthNES(static_cast<uint8_t>(*c)) * height / FONT_CHAR_TEX_WIDTH);
        if (advance < 1) {
            advance = height / 2;
        }
        width += advance + 1;
    }
    return width;
}

void DrawPauseText(PlayState* play, const char* text, int x, int y, int height) {
    CoopDrawPauseText(play, text, x, y, height);
}

void DrawPausePlate(PlayState* play, int x, int y, int width, int height) {
    CoopDrawPausePlate(play, x, y, width, height);
}

void DrawItemSend(PauseContext* pauseCtx, uint16_t) {
    if (gPlayState == nullptr || pauseCtx->pageIndex != PAUSE_ITEM || pauseCtx->state != PAUSE_STATE_MAIN ||
        pauseCtx->mainState != PAUSE_MAIN_STATE_IDLE || pauseCtx->cursorSpecialPos != 0) {
        return;
    }
    int slot = pauseCtx->cursorPoint[PAUSE_ITEM];
    if (slot < 0 || slot >= 24) {
        return;
    }
    Vtx* icon = &pauseCtx->itemVtx[slot * 4];
    int left = icon[0].v.ob[0];
    int right = icon[1].v.ob[0];
    int bottom = icon[2].v.ob[1];
    int center = (left + right) / 2;
    if (!gSendOpen) {
        GiftPeer peers[MM_COOP_SLOTS];
        auto& info = gSaveContext.save.saveInfo.inventory;
        if (CollectGiftPeers(peers) == 0 || !IsDisposableSlot(slot) || info.items[slot] == ITEM_NONE ||
            info.ammo[slot] <= 0) {
            return;
        }
        const char* hint = "A Send";
        int width = PauseTextWidth(hint, 10);
        DrawPauseText(gPlayState, hint, center - width / 2, bottom - 1, 10);
        return;
    }
    GiftPeer peers[MM_COOP_SLOTS];
    int peerCount = CollectGiftPeers(peers);
    int have = gSaveContext.save.saveInfo.inventory.ammo[gSendSlot];
    int amounts[8];
    int amountCount = AmountChoices(have, amounts);
    if (peerCount == 0 || amountCount == 0 || gSendSlot < 0) {
        return;
    }
    if (gSendPlayer >= peerCount) {
        gSendPlayer = 0;
    }
    if (gSendAmount >= amountCount) {
        gSendAmount = amountCount - 1;
    }
    char line1[32];
    char line2[32];
    std::snprintf(line1, sizeof(line1), peerCount > 1 ? "< %s >" : "%s", peers[gSendPlayer].name);
    if (amounts[gSendAmount] == have) {
        std::snprintf(line2, sizeof(line2), "All %d", have);
    } else {
        std::snprintf(line2, sizeof(line2), "x%d", amounts[gSendAmount]);
    }
    const char* line3 = "A Send   B Back";
    int w1 = PauseTextWidth(line1, 12);
    int w2 = PauseTextWidth(line2, 12);
    int w3 = PauseTextWidth(line3, 10);
    int widest = w1 > w2 ? w1 : w2;
    if (w3 > widest) {
        widest = w3;
    }
    int plateW = widest + 16;
    int plateX = -plateW / 2;
    DrawPausePlate(gPlayState, plateX, 36, plateW, 52);
    DrawPauseText(gPlayState, line1, -w1 / 2, 32, 12);
    DrawPauseText(gPlayState, line2, -w2 / 2, 16, 12);
    DrawPauseText(gPlayState, line3, -w3 / 2, 2, 10);
}

extern "C" int MmCoop_ItemSend(PlayState* play) {
    if (play == nullptr) {
        gSendOpen = false;
        return 0;
    }
    PauseContext* pauseCtx = &play->pauseCtx;
    if (pauseCtx->state != PAUSE_STATE_MAIN || pauseCtx->mainState != PAUSE_MAIN_STATE_IDLE ||
        pauseCtx->pageIndex != PAUSE_ITEM || pauseCtx->itemDescriptionOn || pauseCtx->cursorSpecialPos != 0) {
        gSendOpen = false;
        return 0;
    }
    int slot = pauseCtx->cursorPoint[PAUSE_ITEM];
    auto& info = gSaveContext.save.saveInfo.inventory;
    GiftPeer peers[MM_COOP_SLOTS];
    int peerCount = CollectGiftPeers(peers);
    bool canSend = slot >= 0 && slot < 24 && IsDisposableSlot(slot) && info.items[slot] != ITEM_NONE &&
                   info.ammo[slot] > 0 && peerCount > 0;
    Input* input = CONTROLLER1(&play->state);
    if (!gSendOpen) {
        if (!canSend || !CHECK_BTN_ALL(input->press.button, BTN_A)) {
            return 0;
        }
        int amounts[8];
        int amountCount = AmountChoices(info.ammo[slot], amounts);
        gSendOpen = true;
        gSendSlot = slot;
        gSendPlayer = 0;
        gSendAmount = 0;
        for (int i = 0; i < amountCount; i++) {
            if (amounts[i] == 5 || (amounts[i] > 5 && gSendAmount == 0)) {
                gSendAmount = i;
            }
            if (amounts[i] == 5) {
                break;
            }
        }
        input->press.button &= ~BTN_A;
        Audio_PlaySfx(NA_SE_SY_DECIDE);
        return 1;
    }
    input->press.button &= ~(BTN_R | BTN_Z | BTN_DRIGHT | BTN_DLEFT);
    if (gSendSlot != slot || !canSend) {
        gSendOpen = false;
        return 0;
    }
    if (CHECK_BTN_ALL(input->press.button, BTN_B)) {
        gSendOpen = false;
        input->press.button &= ~BTN_B;
        Audio_PlaySfx(NA_SE_SY_CANCEL);
        return 1;
    }
    int amounts[8];
    int amountCount = AmountChoices(info.ammo[gSendSlot], amounts);
    if (gSendPlayer >= peerCount) {
        gSendPlayer = 0;
    }
    if (gSendAmount >= amountCount) {
        gSendAmount = amountCount - 1;
    }
    if (pauseCtx->stickAdjX < -30) {
        gSendPlayer = (gSendPlayer + peerCount - 1) % peerCount;
        Audio_PlaySfx(NA_SE_SY_CURSOR);
    } else if (pauseCtx->stickAdjX > 30) {
        gSendPlayer = (gSendPlayer + 1) % peerCount;
        Audio_PlaySfx(NA_SE_SY_CURSOR);
    }
    if (pauseCtx->stickAdjY > 30 && gSendAmount + 1 < amountCount) {
        gSendAmount++;
        Audio_PlaySfx(NA_SE_SY_CURSOR);
    } else if (pauseCtx->stickAdjY < -30 && gSendAmount > 0) {
        gSendAmount--;
        Audio_PlaySfx(NA_SE_SY_CURSOR);
    }
    if (CHECK_BTN_ALL(input->press.button, BTN_A)) {
        input->press.button &= ~BTN_A;
        int amount = amounts[gSendAmount];
        if (amount > info.ammo[gSendSlot]) {
            amount = info.ammo[gSendSlot];
        }
        if (amount > 0) {
            info.ammo[gSendSlot] = static_cast<int8_t>(info.ammo[gSendSlot] - amount);
            uint8_t item = info.items[gSendSlot];
            if (gSendSlot == SLOT_BOW) {
                item = ITEM_BOW;
            }
            GiftPacket packet = {};
            packet.fromSlot = gLocalSlot;
            packet.toSlot = static_cast<uint8_t>(peers[gSendPlayer].slot);
            packet.item = item;
            packet.giveBack = 0;
            packet.amount = static_cast<int16_t>(amount);
            packet.cycleEpoch = gCycleEpoch;
            SendPacket(PKT_GIFT, packet);
            QueueNote(std::string("Sent ") + std::to_string(amount) + " " + GiftName(item) + " to " +
                      peers[gSendPlayer].name + ".");
            Audio_PlaySfx(NA_SE_SY_GET_ITEM);
        }
        gSendOpen = false;
        return 1;
    }
    return 1;
}

} // namespace coop
