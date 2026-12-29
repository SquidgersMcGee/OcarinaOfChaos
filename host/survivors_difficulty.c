#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

static const struct {
    double health, count;
    int step;
} scale[SURVIVORS_DIFFICULTIES] = {{1.0, 1.0, 0}, {1.75, 1.25, 1}, {3.0, 1.5, 2}};
static volatile int chosen, latched;

SurvivorsDifficulty survivors_difficulty(void) {
    const int i = __atomic_load_n(&latched, __ATOMIC_ACQUIRE);
    const SurvivorsDifficultyInfo *shown = &survivors_difficulties[i];
    return (SurvivorsDifficulty){i, shown->name, shown->medallions, shown->boss_minutes / 10.0, scale[i].health, scale[i].count, scale[i].step};
}

void survivors_difficulty_set(int index) {
    __atomic_store_n(&chosen, index >= 0 && index < SURVIVORS_DIFFICULTIES ? index : 0, __ATOMIC_RELEASE);
}

void survivors_difficulty_latch(void) { __atomic_store_n(&latched, __atomic_load_n(&chosen, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE); }

int survivors_difficulty_count(int n) { return (int)ceil(n * survivors_difficulty().count); }

void survivors_difficulty_log(void) {
    const SurvivorsDifficulty d = survivors_difficulty();
    hos_log("survivors: difficulty: %s, clock x%.2f, health x%.2f, count x%.2f, swarm step %d", d.name, d.clock_stretch, d.health, d.count, d.swarm_step);
}
