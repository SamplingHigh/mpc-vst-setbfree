/* SPDX-License-Identifier: GPL-2.0-or-later
 * Link with the host engine objects from test.sh and the SDK wrapper headers. */
#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const mpc_engine_t *api;
static const char *bars[] = {
    "upper_16", "upper_5_13", "upper_8", "upper_4", "upper_2_23",
    "upper_2", "upper_1_35", "upper_1_13", "upper_1"
};

static void expect(void *o, const char *key, const char *expected) {
    char buf[64];
    assert(api->get_param(o, key, buf, sizeof(buf)) > 0);
    if (strcmp(buf, expected)) fprintf(stderr, "%s: %s vs %s\n", key, buf, expected);
    assert(!strcmp(buf, expected));
}

static void check_bars(void *o, const char *digits) {
    char key[64], value[2] = {0};
    for (int j = 0; j < 9; j++) {
        snprintf(key, sizeof(key), "%s_display", bars[j]);
        value[0] = digits[j];
        expect(o, key, value);
    }
}

static void render(void *o, int frames) {
    short output[256];
    while (frames > 0) {
        int count = frames > 128 ? 128 : frames;
        api->render(o, output, count);
        frames -= count;
    }
}

int main(void) {
    api = mpc_engine();
    void *o = api->create(NULL), *b = api->create(NULL);
    assert(o && b);
    const char *leakage[] = {"compartment_crosstalk", "transformer_crosstalk",
                             "terminal_crosstalk", "wiring_crosstalk"};
    for (int i = 0; i < 4; ++i) {
        api->set_param(b, leakage[i], "1");
        expect(b, leakage[i], "0.5");
        api->set_param(b, leakage[i], i == 3 ? "0.01" : "0");
    }
    const char *factory[] = {"800000000", "840000000", "888000000", "808808008",
                             "628548124", "888888888", "876543210", "012345678"};
    char slot[32], key[64], chunk[8192];
    expect(o, "rotary", "1");
    while (mpc_engine_changed(o, key, sizeof(key))) {}
    const uint8_t rotary_pedal[] = {0xb0, 64, 127};
    api->midi(o, rotary_pedal, sizeof(rotary_pedal));
    expect(o, "rotary", "2");
    int rotary_changed = 0;
    while (mpc_engine_changed(o, key, sizeof(key)))
        if (!strcmp(key, "rotary")) rotary_changed = 1;
    assert(rotary_changed);
    api->midi(o, rotary_pedal, sizeof(rotary_pedal));
    expect(o, "rotary", "1");
    check_bars(o, factory[2]);
    expect(o, "upper_anim", "1");
    expect(o, "upper_anim_ms", "250");
    expect(o, "upper_slot_3", "1");
    check_bars(o, factory[2]);
    expect(o, "lower_16_display", "8");
    expect(o, "lower_8_display", "8");
    expect(o, "lower_4_display", "0");
    expect(o, "lower_slot_3", "1");
    expect(o, "lower_anim", "1");
    expect(o, "lower_anim_ms", "250");
    api->set_param(o, "lower_anim_ms", "0");
    api->set_param(o, "lower_slot_1", "1");
    expect(o, "lower_slot_1", "1");
    expect(o, "lower_slot_3", "0");
    int lower_slot_changes = 0;
    while (mpc_engine_changed(o, key, sizeof(key)))
        if (!strcmp(key, "lower_slot_1") || !strcmp(key, "lower_slot_3")) ++lower_slot_changes;
    assert(lower_slot_changes == 2);
    expect(o, "lower_16_display", "8");
    expect(o, "lower_5_13_display", "0");
    assert(api->get_param(o, "state", chunk, sizeof(chunk)) > 0);
    api->set_param(b, "state", chunk);
    expect(b, "lower_slot_1", "1");
    expect(b, "lower_5_13_display", "0");
    api->set_param(b, "lower_anim_ms", "250");
    api->set_param(b, "lower_slot_6", "1");
    render(b, 1024);
    api->set_param(b, "lower_8", "5");
    render(b, 22050);
    expect(b, "lower_8_display", "3");
    expect(b, "lower_slot_6", "0");
    assert(api->get_param(b, "state", chunk, sizeof(chunk)) > 0);
    api->set_param(o, "state", chunk);
    render(o, 22050);
    expect(o, "lower_slot_3", "0");
    expect(o, "lower_8_display", "3");
    api->set_param(o, "lower_anim", "0");
    api->set_param(o, "lower_slot_4", "1");
    api->set_param(o, "lower_8", "0");
    api->set_param(o, "lower_slot_4", "1");
    api->set_param(o, "lower_anim", "1");
    api->set_param(o, "lower_8", "8");
    api->set_param(o, "lower_slot_4", "1");
    render(o, 22050);
    expect(o, "lower_8_display", "8");
    api->set_param(o, "state", "");
    api->set_param(b, "state", "");
    api->set_param(o, "upper_anim_ms", "0");
    expect(o, "upper_anim_ms", "0");
    const uint8_t held[] = {0x90, 60, 100};
    api->midi(o, held, sizeof(held));
    render(o, 4096);
    for (int i = 0; i < 8; ++i) {
        snprintf(slot, sizeof(slot), "upper_slot_%d", i+1);
        api->set_param(o, slot, "1");
        check_bars(o, factory[i]);
        expect(o, slot, "1");
        expect(o, "lower_16", "0");
        render(o, 256);
    }
    api->set_param(o, "upper_anim_ms", "250");
    api->set_param(o, "upper_slot_6", "1");
    render(o, 11025);
    check_bars(o, factory[5]);
    api->set_param(o, "upper_anim_ms", "0");
    api->set_param(o, "upper_slot_8", "1");
    api->set_param(o, "upper_anim", "0");
    api->set_param(o, "upper_slot_2", "1");
    api->set_param(o, "upper_16", "2");
    api->set_param(o, "upper_slot_2", "1");
    check_bars(o, "612345678");
    assert(api->get_param(o, "state", chunk, sizeof(chunk)) > 0);
    api->set_param(b, "state", chunk);
    check_bars(b, "612345678");
    expect(b, "upper_anim_ms", "0");
    expect(b, "upper_slot_2", "0");
    expect(b, "upper_anim", "0");
    api->set_param(b, "upper_anim", "1");
    api->set_param(b, "upper_slot_6", "1");
    api->set_param(b, "upper_slot_2", "1");
    check_bars(b, "612345678");
    /* Old projects contain all nine drawbars but no registration parameters. */
    api->set_param(b, "state", "upper_16=0;upper_5_13=0;upper_8=0;upper_4=8;"
                   "upper_2_23=8;upper_2=8;upper_1_35=8;upper_1_13=8;upper_1=8");
    check_bars(b, "888000000");
    expect(b, "upper_anim", "1");
    api->set_param(b, "upper_anim_ms", "1000");
    api->set_param(b, "upper_slot_6", "1");
    render(b, 22050);
    check_bars(b, "888444444");
    render(b, 22050);
    check_bars(b, factory[5]);
    int changes = 0;
    while (mpc_engine_changed(b, key, sizeof(key))) {
        if (!strcmp(key, "upper_4")) ++changes;
    }
    assert(changes == 1);
    api->set_param(b, "upper_slot_8", "1");
    render(b, 11025);
    api->set_param(b, "upper_slot_7", "1");
    render(b, 44100);
    check_bars(b, factory[6]);
    api->set_param(b, "upper_slot_1", "1");
    render(b, 11025);
    api->set_param(b, "upper_16", "8");
    render(b, 44100);
    expect(b, "upper_16_display", "0");
    expect(b, "upper_slot_1", "0");
    /* The isolated MPC build has fixed H1 and a dry default. */
    expect(o, "tw_mix", "0");
    render(o, 2048);
    expect(o, "scope_00", "40");
    expect(o, "scope_23", "80");
    expect(o, "scope_69", "0");
    api->set_param(o, "scope_23", "5");
    expect(o, "scope_23", "80");
    char display[64];
    api->set_param(o, "tw_h2", "0.124");
    assert(api->get_param(o, "tw_h2_display", display, sizeof(display)) > 0);
    assert(!strcmp(display, "0.12"));
    api->set_param(o, "tw_h2", "0");
    api->set_param(o, "tw_mix", "-100");
    expect(o, "tw_mix", "0");
    api->set_param(o, "tw_mix", "150");
    expect(o, "tw_mix", "100");
    api->set_param(o, "tw_h3", "-0.29");
    api->set_param(o, "tw_h4", "1");
    expect(o, "tw_h4", "0.3");
    api->set_param(o, "tw_mix", "100");
    api->set_param(o, "tw_table", "999");
    expect(o, "tw_table", "9");
    api->set_param(o, "tw_table", "-1");
    expect(o, "tw_table", "0");
    for (int i = 0; i < 10; i++) {
        char index[16];
        snprintf(index, sizeof index, "%d", i);
        api->set_param(o, "tw_table", index);
        expect(o, "tw_table", index);
        api->set_param(o, "tw_scan", "0");
        render(o, 128);
        api->set_param(o, "tw_scan", "53.25");
        render(o, 128);
        api->set_param(o, "tw_scan", "100");
        render(o, 128);
    }
    api->set_param(o, "tw_mix", "50");
    assert(api->get_param(o, "state", chunk, sizeof(chunk)) > 0);
    api->set_param(b, "state", chunk);
    expect(b, "tw_mix", "50");
    expect(b, "tw_table", "9");
    expect(b, "tw_h3", "-0.29");
    expect(b, "tw_scan", "100");
    render(b, 4096);
    char point[16];
    assert(api->get_param(b, "scope_23", point, sizeof point) > 0);
    api->set_param(b, "tw_mix", "0");
    render(b, 4096);
    char dry[16];
    assert(api->get_param(b, "scope_23", dry, sizeof dry) > 0);
    assert(strcmp(point, dry));
    render(b, 4096);
    api->set_param(b, "state", "upper_16=0");
    expect(b, "tw_mix", "0");
    expect(b, "tw_h3", "0");
    expect(b, "tw_table", "7");
    render(b, 4096);
    puts("PASS: TONEWHEEL ranges, all tables, scan endpoints, project and legacy state");
    api->destroy(o);
    api->destroy(b);
    puts("PASS: UPPER and LOWER factory slots, LEARN/update, state, old chunks, glide, retarget, cancel, GUI feedback");
    return 0;
}
