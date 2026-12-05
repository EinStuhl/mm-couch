#pragma once

/* Include after the game headers that define actor ids, scene ids, and week-event flags.
 * Each row is the shared-world reaction for one actor. The actor file applies its own action. */

#include <stdint.h>

#define QUEST_KIND_WEEK_ACTION 1
#define QUEST_KIND_MISSING_CS 2
#define QUEST_KIND_SPAWN_PARTNER 3

typedef struct QuestReaction {
    int16_t actorId;
    int16_t scene;
    uint32_t weekEvent;
    uint32_t weekEventAlt;
    uint8_t kind;
    int actionSlot;
    uint32_t extraFlags[8];
} QuestReaction;

static const QuestReaction kQuestReactions[] = {
    { ACTOR_EN_DAI, -1, WEEKEVENTREG_30_01, 0, QUEST_KIND_WEEK_ACTION, 0, { 0 } },
    { ACTOR_DM_CHAR08, -1, WEEKEVENTREG_53_20, WEEKEVENTREG_93_08, QUEST_KIND_WEEK_ACTION, 0, { 0 } },
    { ACTOR_DM_CHAR01, -1, WEEKEVENTREG_20_01, 0, QUEST_KIND_WEEK_ACTION, 0, { 0 } },
    { ACTOR_EN_OT, -1, 0, 0, QUEST_KIND_MISSING_CS, 0, { 0 } },
    { ACTOR_EN_OT, SCENE_SINKAI, WEEKEVENTREG_13_01, WEEKEVENTREG_84_10, QUEST_KIND_SPAWN_PARTNER, 0,
      { WEEKEVENTREG_83_10, WEEKEVENTREG_83_20, WEEKEVENTREG_83_40, WEEKEVENTREG_83_80, WEEKEVENTREG_84_01,
        WEEKEVENTREG_84_02, WEEKEVENTREG_84_04, WEEKEVENTREG_84_08 } },
};

static inline const QuestReaction* QuestReaction_Find(int16_t actorId, uint8_t kind) {
    for (unsigned i = 0; i < sizeof(kQuestReactions) / sizeof(kQuestReactions[0]); i++) {
        if (kQuestReactions[i].actorId == actorId && kQuestReactions[i].kind == kind) {
            return &kQuestReactions[i];
        }
    }
    return 0;
}

static inline int QuestReaction_WeekSet(const QuestReaction* row) {
    if (row->weekEvent != 0 && CHECK_WEEKEVENTREG(row->weekEvent)) {
        return 1;
    }
    if (row->weekEventAlt != 0 && CHECK_WEEKEVENTREG(row->weekEventAlt)) {
        return 1;
    }
    return 0;
}
