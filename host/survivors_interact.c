#include "survivors.h"

int hos_input_last(void);   // nn_hid.c: 1 keys or mouse, 2 a controller

static const char *interact_label(void) {
    if (survivors_held || survivors_shop_open()) return NULL;
    if (survivors_chest_near) return "Open";
    if (survivors_tutorial_portal_near()) return "Enter";
    if (!survivors_hub_live) return NULL;
    const char *hub = survivors_hub_interact();
    if (hub) return hub;
    if (survivors_pedestal_near()) return survivors_character_adult(survivors_character()) ? "Become child" : "Become adult";
    if (survivors_shop_near()) return "Shop";
    if (survivors_level_portal_near()) return "Enter";
    return NULL;
}

void survivors_interact_hud(MkwVkSurvivors *f) {
    if (!hos_survivors_arena() || f->pause_open || f->end_open || f->lv_open || (f->tut_open && f->tut_wait)) return;
    const char *label = interact_label();
    if (!label) return;
    f->act_on = 1, f->act_pad = hos_input_last() == 2;
    snprintf(f->act_label, sizeof f->act_label, "%s", label);
}
