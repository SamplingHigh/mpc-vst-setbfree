/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * setBfree -> mpc_engine_t adapter.
 *
 * The DSP is the upstream setBfree engine with its JACK/LV2 host layers removed.
 * MPC OS supplies 44.1 kHz audio in 128-frame blocks. Incoming channel messages
 * are normalized to setBfree's upper-manual channel; optional manual splits use
 * setBfree's own channel-A key map, so one keyboard can drive all three manuals.
 */
#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#include "engine.h"
#include "global_inst.h"
#include "state.h"
#if defined(_WIN32)
#include "dsp/src/custom_wavetables.h"
#else
#define SETBFREE_CUSTOM_WAVE_BANK_COUNT 0
#endif

#define BLOCK 128
#if !defined(_WIN32)
#include "../build/tonewheel_data.h"
#endif
#define PARAM_COUNT 100
#define TABLE_COUNT 10
#define SCOPE_WIDTH 92
#define UPPER_BARS 9
#define UPPER_SLOTS 8
#define LOWER_SLOTS 8
#define EXTERNAL_WAVE_SIZE 2048

#if defined(_WIN32)
#define SETBFREE_EXPORT __declspec(dllexport)
#else
#define SETBFREE_EXPORT __attribute__((visibility("default")))
#endif

double SampleRateD = 44100.0;

/* cfgParser.c expects these from a host front-end. This port has no host-level
 * configuration keys; all exposed controls are handled below. */
const ConfigDoc *mainDoc(void) { return NULL; }
int mainConfig(ConfigContext *cfg) { (void)cfg; return 0; }

typedef enum { SCALE_RAW, SCALE_DRAWBAR, SCALE_PERCENT, SCALE_TOGGLE,
               SCALE_VIBRATO, SCALE_ROTARY, SCALE_SECONDS, SCALE_UNIT,
               SCALE_SOFT_LEVEL, SCALE_PERC_GAIN, SCALE_MANUAL_VIBRATO,
               SCALE_CROSSTALK, SCALE_HORN_SLOW_RPM, SCALE_HORN_FAST_RPM,
               SCALE_DRUM_SLOW_RPM, SCALE_DRUM_FAST_RPM, SCALE_HORN_TIME,
               SCALE_DRUM_TIME, SCALE_SCANNER_RATE, SCALE_SCANNER_DEPTH,
               SCALE_TONE_MODEL } scale_t;

typedef struct {
    const char *key;
    const char *control;
    double def;
    scale_t scale;
} param_def_t;

/* Developer-only tonewheel harmonic controls. These deliberately live outside
 * defs[] so the published MPC parameter count and ordering remain unchanged. */
static const char *developer_harmonic_keys[5] = {
    "developer_h1", "developer_h2", "developer_h3", "developer_h4",
    "developer_h5"
};
static const char *developer_wave_shape_key = "developer_wave_shape";
static const char *developer_fundamental_wave_key = "developer_fundamental_wave";
static const char *developer_fundamental_octave_key = "developer_fundamental_octave";

static const param_def_t defs[PARAM_COUNT] = {
    {"split_mode", NULL, 0, SCALE_RAW},
    {"pedal_split", NULL, 36, SCALE_RAW},
    {"upper_split", NULL, 60, SCALE_RAW},

    {"upper_16", "upper.drawbar16", 0, SCALE_DRAWBAR},
    {"upper_5_13", "upper.drawbar513", 0, SCALE_DRAWBAR},
    {"upper_8", "upper.drawbar8", 0, SCALE_DRAWBAR},
    {"upper_4", "upper.drawbar4", 8, SCALE_DRAWBAR},
    {"upper_2_23", "upper.drawbar223", 8, SCALE_DRAWBAR},
    {"upper_2", "upper.drawbar2", 8, SCALE_DRAWBAR},
    {"upper_1_35", "upper.drawbar135", 8, SCALE_DRAWBAR},
    {"upper_1_13", "upper.drawbar113", 8, SCALE_DRAWBAR},
    {"upper_1", "upper.drawbar1", 8, SCALE_DRAWBAR},

    {"lower_16", "lower.drawbar16", 0, SCALE_DRAWBAR},
    {"lower_5_13", "lower.drawbar513", 0, SCALE_DRAWBAR},
    {"lower_8", "lower.drawbar8", 0, SCALE_DRAWBAR},
    {"lower_4", "lower.drawbar4", 8, SCALE_DRAWBAR},
    {"lower_2_23", "lower.drawbar223", 8, SCALE_DRAWBAR},
    {"lower_2", "lower.drawbar2", 8, SCALE_DRAWBAR},
    {"lower_1_35", "lower.drawbar135", 8, SCALE_DRAWBAR},
    {"lower_1_13", "lower.drawbar113", 8, SCALE_DRAWBAR},
    {"lower_1", "lower.drawbar1", 8, SCALE_DRAWBAR},

    {"pedal_16", "pedal.drawbar16", 0, SCALE_DRAWBAR},
    {"pedal_5_13", "pedal.drawbar513", 0, SCALE_DRAWBAR},
    {"pedal_8", "pedal.drawbar8", 0, SCALE_DRAWBAR},
    {"pedal_4", "pedal.drawbar4", 8, SCALE_DRAWBAR},
    {"pedal_2_23", "pedal.drawbar223", 8, SCALE_DRAWBAR},
    {"pedal_2", "pedal.drawbar2", 8, SCALE_DRAWBAR},
    {"pedal_1_35", "pedal.drawbar135", 8, SCALE_DRAWBAR},
    {"pedal_1_13", "pedal.drawbar113", 8, SCALE_DRAWBAR},
    {"pedal_1", "pedal.drawbar1", 8, SCALE_DRAWBAR},

    {"percussion", "percussion.enable", 0, SCALE_TOGGLE},
    {"perc_volume", "percussion.volume", 0, SCALE_TOGGLE},
    {"perc_decay", "percussion.decay", 0, SCALE_TOGGLE},
    {"perc_harmonic", "percussion.harmonic", 1, SCALE_TOGGLE},
    {"vibrato", "vibrato.knob", 0, SCALE_VIBRATO},
    {"vibrato_upper", "vibrato.upper", 0, SCALE_TOGGLE},
    {"vibrato_lower", "vibrato.lower", 0, SCALE_TOGGLE},
    {"swell", "swellpedal1", 100, SCALE_PERCENT},
    {"rotary", "rotary.speed-preset", 1, SCALE_ROTARY},
    {"overdrive", "overdrive.enable", 0, SCALE_TOGGLE},
    {"drive_character", "overdrive.character", 44, SCALE_PERCENT},
    {"drive_input", "overdrive.inputgain", 14, SCALE_PERCENT},
    {"drive_output", "overdrive.outputgain", 30, SCALE_PERCENT},
    {"reverb", "reverb.mix", 10, SCALE_PERCENT},

    {"perc_fast_time", NULL, 1.0, SCALE_SECONDS},
    {"perc_slow_time", NULL, 4.0, SCALE_SECONDS},
    {"perc_normal_level", NULL, 1.0, SCALE_UNIT},
    {"perc_soft_level", NULL, 0.5012, SCALE_SOFT_LEVEL},
    {"perc_gain", NULL, 11.0, SCALE_PERC_GAIN},
    {"vibrato_upper_mode", NULL, 3, SCALE_MANUAL_VIBRATO},
    {"vibrato_lower_mode", NULL, 3, SCALE_MANUAL_VIBRATO},
    {"compartment_crosstalk", NULL, 0.0, SCALE_CROSSTALK},
    {"transformer_crosstalk", NULL, 0.0, SCALE_CROSSTALK},
    {"terminal_crosstalk", NULL, 0.0, SCALE_CROSSTALK},
    {"wiring_crosstalk", NULL, 0.01, SCALE_CROSSTALK},

    {"horn_slow_speed", NULL, 40.32, SCALE_HORN_SLOW_RPM},
    {"horn_fast_speed", NULL, 423.36, SCALE_HORN_FAST_RPM},
    {"drum_slow_speed", NULL, 36.0, SCALE_DRUM_SLOW_RPM},
    {"drum_fast_speed", NULL, 357.3, SCALE_DRUM_FAST_RPM},
    {"horn_acceleration", NULL, 0.161, SCALE_HORN_TIME},
    {"horn_deceleration", NULL, 0.321, SCALE_HORN_TIME},
    {"drum_acceleration", NULL, 4.127, SCALE_DRUM_TIME},
    {"drum_deceleration", NULL, 1.371, SCALE_DRUM_TIME},
    {"attack_click_level", NULL, 0.5, SCALE_UNIT},
    {"release_click_level", NULL, 0.25, SCALE_UNIT},
    {"click_min_length", NULL, 0.125, SCALE_UNIT},
    {"click_max_length", NULL, 0.625, SCALE_UNIT},
    {"scanner_rate", NULL, 7.25, SCALE_SCANNER_RATE},
    {"scanner_v1_depth", NULL, 3.0, SCALE_SCANNER_DEPTH},
    {"scanner_v2_depth", NULL, 6.0, SCALE_SCANNER_DEPTH},
    {"scanner_v3_depth", NULL, 9.0, SCALE_SCANNER_DEPTH},

    {"upper_level", NULL, 60, SCALE_PERCENT},
    {"lower_level", NULL, 60, SCALE_PERCENT},
    {"pedal_level", NULL, 60, SCALE_PERCENT},
    {"reverb_input", NULL, 10, SCALE_PERCENT},
    {"reverb_output", NULL, 100, SCALE_RAW},
    {"drive_bias", "xov.ctl_biased", 100, SCALE_PERCENT},
    {"drive_feedback", "xov.ctl_biased_gfb", 26, SCALE_PERCENT},
    {"drive_sag", "xov.ctl_sagtobias", 17, SCALE_PERCENT},
    {"sustain_enable", NULL, 0, SCALE_TOGGLE},
    {"tone_generator_model", NULL, 2, SCALE_TONE_MODEL},
    {"upper_slot_1", NULL, 0, SCALE_TOGGLE},
    {"upper_slot_2", NULL, 0, SCALE_TOGGLE},
    {"upper_slot_3", NULL, 1, SCALE_TOGGLE},
    {"upper_slot_4", NULL, 0, SCALE_TOGGLE},
    {"upper_slot_5", NULL, 0, SCALE_TOGGLE},
    {"upper_slot_6", NULL, 0, SCALE_TOGGLE},
    {"upper_slot_7", NULL, 0, SCALE_TOGGLE},
    {"upper_slot_8", NULL, 0, SCALE_TOGGLE},
    {"upper_anim_ms", NULL, 250, SCALE_RAW},
    {"upper_anim", NULL, 1, SCALE_TOGGLE},
    {"tw_h2", NULL, 0, SCALE_RAW},
    {"tw_h3", NULL, 0, SCALE_RAW},
    {"tw_h4", NULL, 0, SCALE_RAW},
    {"tw_h5", NULL, 0, SCALE_RAW},
    {"tw_mix", NULL, 0, SCALE_RAW},
    {"tw_prev", NULL, 0, SCALE_RAW},
    {"tw_scan", NULL, 0, SCALE_RAW},
    {"tw_next", NULL, 0, SCALE_RAW},
    {"tw_table", NULL, 7, SCALE_RAW},
};

enum {
    P_SPLIT_MODE = 0, P_PEDAL_SPLIT = 1, P_UPPER_SPLIT = 2,
    P_PERC_VOLUME = 31, P_PERC_DECAY = 32, P_PERC_HARMONIC = 33,
    P_VIBRATO = 34, P_VIBRATO_UPPER = 35, P_VIBRATO_LOWER = 36,
    P_SWELL = 37, P_ROTARY = 38, P_REVERB = 43,
    P_PERC_FAST_TIME = 44, P_PERC_SLOW_TIME, P_PERC_NORMAL_LEVEL,
    P_PERC_SOFT_LEVEL, P_PERC_GAIN, P_VIBRATO_UPPER_MODE,
    P_VIBRATO_LOWER_MODE, P_COMPARTMENT_CROSSTALK,
    P_TRANSFORMER_CROSSTALK, P_TERMINAL_CROSSTALK, P_WIRING_CROSSTALK,
    P_HORN_SLOW_SPEED, P_HORN_FAST_SPEED, P_DRUM_SLOW_SPEED,
    P_DRUM_FAST_SPEED, P_HORN_ACCELERATION, P_HORN_DECELERATION,
    P_DRUM_ACCELERATION, P_DRUM_DECELERATION, P_ATTACK_CLICK_LEVEL,
    P_RELEASE_CLICK_LEVEL, P_CLICK_MIN_LENGTH, P_CLICK_MAX_LENGTH,
    P_SCANNER_RATE, P_SCANNER_V1_DEPTH, P_SCANNER_V2_DEPTH,
    P_SCANNER_V3_DEPTH, P_UPPER_LEVEL, P_LOWER_LEVEL, P_PEDAL_LEVEL,
    P_REVERB_INPUT, P_REVERB_OUTPUT, P_DRIVE_BIAS, P_DRIVE_FEEDBACK,
    P_DRIVE_SAG, P_SUSTAIN_ENABLE, P_TONE_GENERATOR_MODEL,
    P_SLOT_FIRST, P_SLOT_LAST = P_SLOT_FIRST + UPPER_SLOTS - 1,
    P_ANIM_MS, P_ANIM,
    P_H2, P_H3, P_H4, P_H5, P_MIX, P_PREV, P_SCAN, P_NEXT, P_TABLE
};

enum { P_UPPER_FIRST = 3, P_UPPER_END = P_UPPER_FIRST + UPPER_BARS };
enum { P_LOWER_FIRST = 12, P_LOWER_END = P_LOWER_FIRST + UPPER_BARS };
_Static_assert(P_TABLE + 1 == PARAM_COUNT && PARAM_COUNT <= 128, "parameter table/notification mask mismatch");

typedef struct {
    /* Store physical registrations (8 = pulled), not inverted DSP values. */
    char slots[UPPER_SLOTS][UPPER_BARS];
    int from[UPPER_BARS], target[UPPER_BARS];
    int elapsed, duration;
} registration_memory_t;

typedef struct {
    b_instance core;
    float a[BLOCK], b[BLOCK], c[BLOCK], left[BLOCK], right[BLOCK];
    float horn[BLOCK], drum[BLOCK];
    double value[PARAM_COUNT];
    registration_memory_t upper, lower;
    int lower_slot_active[LOWER_SLOTS];
    int lower_anim_ms, lower_anim;
    unsigned char lower_changed[LOWER_SLOTS];
    int tw_dirty;
    int scope_dirty, scope_cursor, scope_delay;
    uint8_t scope[SCOPE_WIDTH], scope_changed[SCOPE_WIDTH];
    double scope_sine[SCOPE_WIDTH];
    double developer_harmonics[5];
    double developer_wave_shape;
    int developer_fundamental_wave;
    volatile int developer_fundamental_wave_pending;
    int developer_fundamental_octave;
    volatile int developer_fundamental_octave_pending;
    float external_fundamental_wave[EXTERNAL_WAVE_SIZE];
    int external_fundamental_wave_length;
    int external_fundamental_wave_active;
    float pending_external_fundamental_wave[EXTERNAL_WAVE_SIZE];
    int pending_external_fundamental_wave_length;
    int pending_external_fundamental_wave_ready;
    pthread_mutex_t external_wave_mutex;
    int developer_wavetable;
    int rebuild_delay;
    uint64_t changed[2];
    int sustain_down;
    uint8_t sustained_notes[128];
} organ_t;

static int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static int find_param(const char *key) {
    int i;
    for (i = 0; i < PARAM_COUNT; ++i)
        if (!strcmp(key, defs[i].key)) return i;
    return -1;
}

static int find_developer_harmonic(const char *key) {
    for (int i = 0; i < 5; ++i)
        if (!strcmp(key, developer_harmonic_keys[i])) return i;
    return -1;
}

static double clampd(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static unsigned char engine_value(const param_def_t *p, double value) {
    int v = (int)lround(value);
    switch (p->scale) {
    case SCALE_DRAWBAR: return (unsigned char)((clampi(v, 0, 8) * 127 + 4) / 8);
    case SCALE_PERCENT: return (unsigned char)((clampi(v, 0, 100) * 127 + 50) / 100);
    case SCALE_TOGGLE: return v ? 127 : 0;
    case SCALE_VIBRATO: return (unsigned char)((clampi(v, 0, 6) * 127 + 3) / 6);
    case SCALE_ROTARY: return (unsigned char)(clampi(v, 0, 2) * 63 + (v >= 2));
    default: return (unsigned char)clampi(v, 0, 127);
    }
}

static void apply_split(organ_t *o) {
    int mode = clampi((int)lround(o->value[P_SPLIT_MODE]), 0, 2);
    int pedal = clampi((int)lround(o->value[P_PEDAL_SPLIT]), 24, 95);
    int upper = clampi((int)lround(o->value[P_UPPER_SPLIT]), 25, 96);
    if (pedal >= upper) pedal = upper - 1;
    midi_panic(&o->core);
    if (mode == 0) setKeyboardSplitMulti(o->core.midicfg, 3, 0, 0, 0, 0, 0);
    else if (mode == 1) setKeyboardSplitMulti(o->core.midicfg, 3, 0, upper, 0, 0, 0);
    else setKeyboardSplitMulti(o->core.midicfg, 3, pedal, upper, 0, 0, 0);
}

static int old_vibrato_from_manual(int v) {
    static const int map[] = {5, 3, 1, 0, 2, 4, 6};
    return map[clampi(v, 0, 6)];
}

static int manual_vibrato_from_old(int v) {
    static const int map[] = {2, 2, 4, 1, 5, 0, 6};
    return map[clampi(v, 0, 6)];
}

static void mark_changed(organ_t *o, int i) {
    if (i >= 0 && i < PARAM_COUNT)
        o->changed[i / 64] |= UINT64_C(1) << (i % 64);
}

/* CC64 is the native rotary speed toggle when the pedal is assigned to
 * Leslie speed. Mirror that toggle into the exposed rotary parameter so the
 * MPC selector follows a pedal press as well as a direct GUI change. */
static void toggle_rotary_from_pedal(organ_t *o) {
    int current = clampi((int)lround(o->value[P_ROTARY]), 0, 2);
    int next = current == 1 ? 2 : 1;
    o->value[P_ROTARY] = next;
    callMIDIControlFunction(o->core.midicfg, defs[P_ROTARY].control,
                            engine_value(&defs[P_ROTARY], next));
    mark_changed(o, P_ROTARY);
}

static void apply_manual_vibrato(organ_t *o, int i) {
    int other = i == P_VIBRATO_UPPER_MODE ? P_VIBRATO_LOWER_MODE : P_VIBRATO_UPPER_MODE;
    int enable = i == P_VIBRATO_UPPER_MODE ? P_VIBRATO_UPPER : P_VIBRATO_LOWER;
    int mode = clampi((int)lround(o->value[i]), 0, 6);
    o->value[enable] = mode == 3 ? 0 : 1;
    callMIDIControlFunction(o->core.midicfg, defs[enable].control,
                            engine_value(&defs[enable], o->value[enable]));
    if (mode == 3) return;
    o->value[P_VIBRATO] = old_vibrato_from_manual(mode);
    callMIDIControlFunction(o->core.midicfg, defs[P_VIBRATO].control,
                            engine_value(&defs[P_VIBRATO], o->value[P_VIBRATO]));
    if ((int)lround(o->value[other]) != 3 && (int)lround(o->value[other]) != mode) {
        o->value[other] = mode;
        mark_changed(o, other);
    }
}

static void release_sustained_notes(organ_t *o) {
    uint8_t off[3] = {0x80, 0, 0};
    for (int note = 0; note < 128; ++note) {
        if (!o->sustained_notes[note]) continue;
        off[1] = (uint8_t)note;
        parse_raw_midi_data(&o->core, off, sizeof(off));
        o->sustained_notes[note] = 0;
    }
}

static void apply_param(organ_t *o, int i) {
#ifdef TW_LENGTH
    if (i >= P_H2) {
        o->scope_dirty = 1;
        if (i <= P_H5)
            setWaveHarmonics(o->core.synth, o->developer_harmonics);
        else if (i == P_MIX)
            o->core.synth->fundamentalMixTarget = (float)(o->value[i] * 0.01);
        else if (i == P_TABLE || i == P_SCAN)
            o->tw_dirty = 1;
        return;
    }
#endif
    if (i >= P_SLOT_FIRST) return;
    if (i < 3) { apply_split(o); return; }
    switch (i) {
    case P_PERC_VOLUME:
        setPercussionVolume(o->core.synth, (int)lround(o->value[i]) == 0);
        return;
    case P_PERC_DECAY:
        setPercussionFast(o->core.synth, (int)lround(o->value[i]) == 0);
        return;
    case P_PERC_HARMONIC:
        setPercussionFirst(o->core.synth, (int)lround(o->value[i]) == 0);
        return;
    case P_PERC_FAST_TIME:
        setFastPercussionDecay(o->core.synth, o->value[i]);
        return;
    case P_PERC_SLOW_TIME:
        setSlowPercussionDecay(o->core.synth, o->value[i]);
        return;
    case P_PERC_NORMAL_LEVEL:
        setNormalPercussionGain(o->core.synth, o->value[i]);
        setPercussionVolume(o->core.synth, (int)lround(o->value[P_PERC_VOLUME]) == 0);
        return;
    case P_PERC_SOFT_LEVEL:
        setSoftPercussionGain(o->core.synth, o->value[i]);
        setPercussionVolume(o->core.synth, (int)lround(o->value[P_PERC_VOLUME]) == 0);
        return;
    case P_PERC_GAIN:
        setPercussionGainScaling(o->core.synth, o->value[i]);
        setPercussionVolume(o->core.synth, (int)lround(o->value[P_PERC_VOLUME]) == 0);
        return;
    case P_VIBRATO_UPPER_MODE:
    case P_VIBRATO_LOWER_MODE:
        apply_manual_vibrato(o, i);
        return;
    case P_COMPARTMENT_CROSSTALK:
    case P_TRANSFORMER_CROSSTALK:
    case P_TERMINAL_CROSSTALK:
    case P_WIRING_CROSSTALK:
        /* The play matrix carries leakage metadata and follows these targets
         * on the audio clock. No engine rebuild is needed, so held notes also
         * morph smoothly while the control is moved. */
        setToneGeneratorCrosstalk(o->core.synth,
            i - P_COMPARTMENT_CROSSTALK, o->value[i]);
        return;
    case P_TONE_GENERATOR_MODEL:
        selectToneGeneratorModel(o->core.synth, clampi((int)lround(o->value[i]), 0, 2));
        return;
    case P_HORN_SLOW_SPEED:
        o->core.whirl->hornRPMslow = (float)o->value[i];
        computeRotationSpeeds(o->core.whirl);
        return;
    case P_HORN_FAST_SPEED:
        o->core.whirl->hornRPMfast = (float)o->value[i];
        computeRotationSpeeds(o->core.whirl);
        return;
    case P_DRUM_SLOW_SPEED:
        o->core.whirl->drumRPMslow = (float)o->value[i];
        computeRotationSpeeds(o->core.whirl);
        return;
    case P_DRUM_FAST_SPEED:
        o->core.whirl->drumRPMfast = (float)o->value[i];
        computeRotationSpeeds(o->core.whirl);
        return;
    case P_HORN_ACCELERATION:
        o->core.whirl->hornAcc = (float)o->value[i];
        return;
    case P_HORN_DECELERATION:
        o->core.whirl->hornDec = (float)o->value[i];
        return;
    case P_DRUM_ACCELERATION:
        o->core.whirl->drumAcc = (float)o->value[i];
        return;
    case P_DRUM_DECELERATION:
        o->core.whirl->drumDec = (float)o->value[i];
        return;
    case P_ATTACK_CLICK_LEVEL:
        setEnvAttackClickLevel(o->core.synth, o->value[i]);
        return;
    case P_RELEASE_CLICK_LEVEL:
        setEnvReleaseClickLevel(o->core.synth, o->value[i]);
        return;
    case P_CLICK_MIN_LENGTH:
        setEnvAtkClkMinLength(o->core.synth,
            fmin(o->value[P_CLICK_MIN_LENGTH],
                 fmax(0.0, o->value[P_CLICK_MAX_LENGTH] - 0.025)));
        setEnvAtkClkMaxLength(o->core.synth,
            fmax(o->value[P_CLICK_MAX_LENGTH],
                 fmin(1.0, o->value[P_CLICK_MIN_LENGTH] + 0.025)));
        return;
    case P_CLICK_MAX_LENGTH:
        setEnvAtkClkMinLength(o->core.synth,
            fmin(o->value[P_CLICK_MIN_LENGTH],
                 fmax(0.0, o->value[P_CLICK_MAX_LENGTH] - 0.025)));
        setEnvAtkClkMaxLength(o->core.synth,
            fmax(o->value[P_CLICK_MAX_LENGTH],
                 fmin(1.0, o->value[P_CLICK_MIN_LENGTH] + 0.025)));
        return;
    case P_SCANNER_RATE:
        setScannerFrequency(&o->core.synth->inst_vibrato, o->value[i]);
        return;
    case P_SCANNER_V1_DEPTH:
        setScannerV1Depth(&o->core.synth->inst_vibrato, o->value[i]);
        return;
    case P_SCANNER_V2_DEPTH:
        setScannerV2Depth(&o->core.synth->inst_vibrato, o->value[i]);
        return;
    case P_SCANNER_V3_DEPTH:
        setScannerV3Depth(&o->core.synth->inst_vibrato, o->value[i]);
        return;
    case P_UPPER_LEVEL:
        setUpperManualGain(o->core.synth, o->value[i] / 100.0);
        return;
    case P_LOWER_LEVEL:
        setLowerManualGain(o->core.synth, o->value[i] / 100.0);
        return;
    case P_PEDAL_LEVEL:
        setPedalManualGain(o->core.synth, o->value[i] / 100.0);
        return;
    case P_REVERB_INPUT:
        setReverbInputGain(o->core.reverb, (float)(o->value[i] / 100.0));
        return;
    case P_REVERB_OUTPUT: {
        float output = (float)(o->value[i] / 100.0);
        float mix = (float)clampd(o->value[P_REVERB] / 100.0, 0.0, 1.0);
        o->core.reverb->wet = output * mix;
        o->core.reverb->dry = output * (1.0f - mix);
        return;
    }
    case P_SUSTAIN_ENABLE:
        if (!lround(o->value[i])) {
            release_sustained_notes(o);
            o->sustain_down = 0;
        }
        return;
    default:
        break;
    }
    if (defs[i].control)
        callMIDIControlFunction(o->core.midicfg, defs[i].control,
                                engine_value(&defs[i], o->value[i]));
}

static void free_core(b_instance *core) {
    if (!core) return;
    if (core->reverb) freeReverb(core->reverb);
    if (core->whirl) freeWhirl(core->whirl);
    if (core->synth) freeToneGenerator(core->synth);
    if (core->midicfg) freeMidiCfg(core->midicfg);
    if (core->preamp) freePreamp(core->preamp);
    if (core->progs) freeProgs(core->progs);
    if (core->state) freeRunningConfig(core->state);
    memset(core, 0, sizeof(*core));
}

static int init_core(organ_t *o, b_instance *core) {
    memset(core, 0, sizeof(*core));
    core->state = allocRunningConfig();
    core->progs = allocProgs();
    core->reverb = allocReverb();
    core->whirl = allocWhirl();
    core->midicfg = allocMidiCfg(core->state);
    core->synth = allocTonegen();
    core->preamp = allocPreamp();
    if (!core->state || !core->progs || !core->reverb || !core->whirl ||
        !core->midicfg || !core->synth || !core->preamp) {
        free_core(core);
        return 0;
    }
    core->synth->defaultCompartmentCrosstalk = o->value[P_COMPARTMENT_CROSSTALK];
    core->synth->defaultTransformerCrosstalk = o->value[P_TRANSFORMER_CROSSTALK];
    core->synth->defaultTerminalStripCrosstalk = o->value[P_TERMINAL_CROSSTALK];
    core->synth->defaultWiringCrosstalk = o->value[P_WIRING_CROSSTALK];
    for (int h = 0; h < 12; ++h)
        core->synth->wheel_Harmonics[h] = h < 5 ? o->developer_harmonics[h] : 0.0;
    setToneGeneratorModel(core->synth, TG_91FB12);
    initControllerTable(core->midicfg);
    midiPrimeControllerMapping(core->midicfg);
    initToneGenerator(core->synth, core->midicfg);
    if (!prepareToneGeneratorModels(core->synth)) {
        free_core(core);
        return 0;
    }
    selectToneGeneratorModel(core->synth,
        clampi((int)lround(o->value[P_TONE_GENERATOR_MODEL]), 0, 2));
    setWaveHarmonicsImmediate(core->synth, o->developer_harmonics);
#ifdef TW_LENGTH
    core->synth->fundamentalMix = core->synth->fundamentalMixTarget =
        (float)(o->value[P_MIX] * 0.01);
    o->tw_dirty = 1;
#endif
    setWaveShapeImmediate(core->synth, o->developer_wave_shape);
    if (o->external_fundamental_wave_active)
        setFundamentalWaveExternal(core->synth, o->external_fundamental_wave,
                                   o->external_fundamental_wave_length);
    else
        setFundamentalWaveBank(core->synth, o->developer_fundamental_wave);
    initVibrato(core->synth, core->midicfg);
    initPreamp(core->preamp, core->midicfg);
    initReverb(core->reverb, core->midicfg, SampleRateD);
    initWhirl(core->whirl, core->midicfg, SampleRateD);
    initRunningConfig(core->state, core->midicfg);
    initMidiTables(core->midicfg);
    return 1;
}

static int rebuild_core(organ_t *o) {
    b_instance fresh, old;
    if (!init_core(o, &fresh)) return 0;
    old = o->core;
    o->core = fresh;
    o->rebuild_delay = 0;
    o->sustain_down = 0;
    memset(o->sustained_notes, 0, sizeof(o->sustained_notes));
    for (int i = 0; i < PARAM_COUNT; ++i)
        if ((i < P_COMPARTMENT_CROSSTALK || i > P_WIRING_CROSSTALK) &&
            i != P_TONE_GENERATOR_MODEL) apply_param(o, i);
    midi_panic(&old);
    free_core(&old);
    return 1;
}

static void reset_upper_memory(organ_t *o) {
    static const char factory[] =
        "800000000" "840000000" "888000000" "808808008"
        "628548124" "888888888" "876543210" "012345678";
    _Static_assert(sizeof(factory) == sizeof(o->upper.slots) + 1, "bad UPPER registrations");
    memcpy(o->upper.slots, factory, sizeof(o->upper.slots));
    o->upper.duration = 0;
    for (int i = P_SLOT_FIRST; i <= P_ANIM; ++i) o->value[i] = defs[i].def;
    for (int j = 0; j < UPPER_BARS; ++j)
        o->value[P_UPPER_FIRST + j] = '8' - o->upper.slots[2][j];
}

static void reset_lower_memory(organ_t *o) {
    static const char factory[] =
        "800000000" "840000000" "888000000" "808808008"
        "628548124" "888888888" "876543210" "012345678";
    _Static_assert(sizeof(factory) == sizeof(o->lower.slots) + 1, "bad LOWER registrations");
    memcpy(o->lower.slots, factory, sizeof(o->lower.slots));
    o->lower.duration = 0;
    o->lower_anim_ms = 250;
    o->lower_anim = 1;
    memset(o->lower_slot_active, 0, sizeof(o->lower_slot_active));
    o->lower_slot_active[2] = 1;
    memset(o->lower_changed, 0, sizeof(o->lower_changed));
    for (int j = 0; j < UPPER_BARS; ++j)
        o->value[P_LOWER_FIRST + j] = '8' - o->lower.slots[2][j];
}

static void select_registration(organ_t *o, int active) {
    for (int i = P_SLOT_FIRST; i <= P_SLOT_LAST; ++i) {
        if (o->value[i] == (i == active)) continue;
        o->value[i] = i == active;
        mark_changed(o, i);
    }
}

/* Advance on the render clock, with at most eight actual level changes per bar. */
static void advance_registration(organ_t *o, int frames) {
    registration_memory_t *mem = &o->upper;
    if (!mem->duration) return;
    mem->elapsed = clampi(mem->elapsed + frames, 0, mem->duration);
    for (int j = 0; j < UPPER_BARS; ++j) {
        int i = P_UPPER_FIRST + j;
        int value = (mem->from[j] * (mem->duration - mem->elapsed) +
                     mem->target[j] * mem->elapsed + mem->duration / 2) / mem->duration;
        if (value == o->value[i]) continue;
        o->value[i] = value;
        apply_param(o, i);
        mark_changed(o, i);
    }
    if (mem->elapsed == mem->duration) mem->duration = 0;
}

static void select_lower_registration(organ_t *o, int active) {
    for (int i = 0; i < LOWER_SLOTS; ++i) {
        int next = i == active;
        if (o->lower_slot_active[i] == next) continue;
        o->lower_slot_active[i] = next;
        o->lower_changed[i] = 1;
    }
}

static void advance_lower_registration(organ_t *o, int frames) {
    registration_memory_t *mem = &o->lower;
    if (!mem->duration) return;
    mem->elapsed = clampi(mem->elapsed + frames, 0, mem->duration);
    for (int j = 0; j < UPPER_BARS; ++j) {
        int i = P_LOWER_FIRST + j;
        int value = (mem->from[j] * (mem->duration - mem->elapsed) +
                     mem->target[j] * mem->elapsed + mem->duration / 2) / mem->duration;
        if (value == o->value[i]) continue;
        o->value[i] = value;
        apply_param(o, i);
        mark_changed(o, i);
    }
    if (mem->elapsed == mem->duration) mem->duration = 0;
}

static void press_registration(organ_t *o, int i) {
    registration_memory_t *mem = &o->upper;
    char *slot = mem->slots[i - P_SLOT_FIRST];
    mem->duration = 0;
    if (!o->value[P_ANIM]) {
        for (int j = 0; j < UPPER_BARS; ++j)
            slot[j] = '8' - (int)o->value[P_UPPER_FIRST + j];
        mark_changed(o, i); /* release the LEARN button so it can be written again */
        return;
    }
    select_registration(o, i);
    for (int j = 0; j < UPPER_BARS; ++j) {
        mem->from[j] = (int)o->value[P_UPPER_FIRST + j];
        mem->target[j] = '8' - slot[j];
    }
    mem->elapsed = 0;
    mem->duration = (int)lround(o->value[P_ANIM_MS] * SampleRateD / 1000.0);
    if (!mem->duration) {
        mem->duration = 1;
        advance_registration(o, 1);
    }
}

static int lower_slot_key(const char *key) {
    if (strncmp(key, "lower_slot_", 11) || key[11] < '1' || key[11] > '8' || key[12]) return -1;
    return key[11] - '1';
}

static void press_lower_registration(organ_t *o, int slot) {
    registration_memory_t *mem = &o->lower;
    char *saved = mem->slots[slot];
    mem->duration = 0;
    if (!o->lower_anim) {
        for (int j = 0; j < UPPER_BARS; ++j)
            saved[j] = '8' - (int)o->value[P_LOWER_FIRST + j];
        o->lower_changed[slot] = 1;
        return;
    }
    select_lower_registration(o, slot);
    for (int j = 0; j < UPPER_BARS; ++j) {
        mem->from[j] = (int)o->value[P_LOWER_FIRST + j];
        mem->target[j] = '8' - saved[j];
    }
    mem->elapsed = 0;
    mem->duration = (int)lround(o->lower_anim_ms * SampleRateD / 1000.0);
    if (!mem->duration) {
        mem->duration = 1;
        advance_lower_registration(o, 1);
    }
}

static void *organ_create(const char *data_dir) {
    (void)data_dir;
    organ_t *o = (organ_t *)calloc(1, sizeof(*o));
    if (!o) return NULL;
    for (int j = 0; j < SCOPE_WIDTH; ++j)
        o->scope_sine[j] = sin(2.0 * M_PI * j / SCOPE_WIDTH);
    for (int i = 0; i < PARAM_COUNT; ++i) o->value[i] = defs[i].def;
    reset_upper_memory(o);
    reset_lower_memory(o);
    o->developer_harmonics[0] = 1.0;
    o->developer_wave_shape = 0.0;
    o->developer_fundamental_wave = -1;
    o->developer_fundamental_wave_pending = 0;
    o->developer_fundamental_octave = 0;
    o->developer_fundamental_octave_pending = 0;
    pthread_mutex_init(&o->external_wave_mutex, NULL);
    o->external_fundamental_wave_length = 0;
    o->external_fundamental_wave_active = 0;
    o->pending_external_fundamental_wave_length = 0;
    o->pending_external_fundamental_wave_ready = 0;
#if !defined(_WIN32)
    o->developer_wavetable = 1;
#endif
    if (!init_core(o, &o->core)) goto fail;
    for (int i = 0; i < PARAM_COUNT; ++i) apply_param(o, i);
    o->rebuild_delay = 0;
    return o;

fail:
    free_core(&o->core);
    pthread_mutex_destroy(&o->external_wave_mutex);
    free(o);
    return NULL;
}

static void organ_destroy(void *instance) {
    organ_t *o = (organ_t *)instance;
    if (!o) return;
    midi_panic(&o->core);
    free_core(&o->core);
    pthread_mutex_destroy(&o->external_wave_mutex);
    free(o);
}

static void organ_midi(void *instance, const uint8_t *msg, int len) {
    organ_t *o = (organ_t *)instance;
    uint8_t m[3];
    if (!o || !msg || len < 2 || len > 3) return;
    memcpy(m, msg, (size_t)len);
    /* One-keyboard mode: setBfree channel A is MIDI channel 1 / nibble 0. */
    if ((m[0] & 0xf0) >= 0x80 && (m[0] & 0xf0) <= 0xe0) m[0] &= 0xf0;
    if (lround(o->value[P_SUSTAIN_ENABLE])) {
        int type = m[0] & 0xf0;
        if (type == 0xb0 && len >= 3 && m[1] == 64) {
            int was_down = o->sustain_down;
            o->sustain_down = m[2] >= 64;
            if (was_down && !o->sustain_down) release_sustained_notes(o);
            return;
        }
        if ((type == 0x80 || (type == 0x90 && len >= 3 && m[2] == 0)) && len >= 2) {
            if (o->sustain_down) {
                o->sustained_notes[m[1] & 0x7f] = 1;
                return;
            }
        } else if (type == 0x90 && len >= 3 && m[2] != 0) {
            o->sustained_notes[m[1] & 0x7f] = 0;
        }
    }
    if (!lround(o->value[P_SUSTAIN_ENABLE]) &&
        (m[0] & 0xf0) == 0xb0 && len >= 3 && m[1] == 64) {
        if (m[2] >= 64) toggle_rotary_from_pedal(o);
        return;
    }
    parse_raw_midi_data(&o->core, m, (size_t)len);
}

static void set_one(organ_t *o, const char *key, const char *text) {
    int lower_slot = lower_slot_key(key);
    if (lower_slot >= 0) {
        int pressed = lround(strtod(text, NULL)) != 0;
        if (pressed && !o->lower_slot_active[lower_slot])
            press_lower_registration(o, lower_slot);
        else if (!pressed && o->lower_slot_active[lower_slot])
            o->lower_changed[lower_slot] = 1;
        return;
    }
    if (!strcmp(key, "lower_anim_ms")) {
        o->lower_anim_ms = clampi((int)lround(strtod(text, NULL)), 0, 1000);
        return;
    }
    if (!strcmp(key, "lower_anim")) {
        o->lower_anim = lround(strtod(text, NULL)) != 0;
        o->lower.duration = 0;
        if (!o->lower_anim) select_lower_registration(o, -1);
        return;
    }
    int i = find_param(key);
    double v = strtod(text, NULL);
    if (i < 0) {
        int h = find_developer_harmonic(key);
        if (h >= 0) {
            o->developer_harmonics[h] = clampd(v, h == 0 ? -1.0 : -0.3,
                                               h == 0 ? 1.0 : 0.3);
            if (o->developer_wavetable)
                setWaveHarmonics(o->core.synth, o->developer_harmonics);
            else
                o->rebuild_delay = 8;
            return;
        }
        if (!strcmp(key, developer_wave_shape_key)) {
            o->developer_wave_shape = clampd(v, -1.0, 1.0);
            if (o->developer_wavetable)
                setWaveShape(o->core.synth, o->developer_wave_shape);
            else
                o->rebuild_delay = 8;
            return;
        }
        if (!strcmp(key, developer_fundamental_wave_key)) {
            o->developer_fundamental_wave = clampi((int)lround(v), -1,
                                                   SETBFREE_CUSTOM_WAVE_BANK_COUNT - 1);
            pthread_mutex_lock(&o->external_wave_mutex);
            o->external_fundamental_wave_active = 0;
            pthread_mutex_unlock(&o->external_wave_mutex);
            /* The oscillator wave buffers are consumed by organ_render().
             * Defer the table rebuild to that same audio thread so the GUI
             * cannot rewrite them concurrently and produce clicks. */
            o->developer_fundamental_wave_pending = 1;
            return;
        }
        if (!strcmp(key, developer_fundamental_octave_key)) {
            o->developer_fundamental_octave = clampi((int)lround(v), -1, 1);
            o->developer_fundamental_octave_pending = 1;
            return;
        }
        if (!strcmp(key, "developer_wavetable")) {
            o->developer_wavetable = v != 0.0;
            if (o->developer_wavetable) {
                setWaveHarmonics(o->core.synth, o->developer_harmonics);
                setWaveShape(o->core.synth, o->developer_wave_shape);
            }
        }
        return;
    }
    if (i == 0) v = clampi((int)lround(v), 0, 2);
    else if (i == 1 || i == 2) v = clampi((int)lround(v), 0, 127);
    else if (defs[i].scale == SCALE_DRAWBAR) v = clampi((int)lround(v), 0, 8);
    else if (defs[i].scale == SCALE_PERCENT) v = clampi((int)lround(v), 0, 100);
    else if (defs[i].scale == SCALE_TOGGLE) v = lround(v) != 0;
    else if (defs[i].scale == SCALE_VIBRATO) v = clampi((int)lround(v), 0, 6);
    else if (defs[i].scale == SCALE_ROTARY) v = clampi((int)lround(v), 0, 2);
    else if (defs[i].scale == SCALE_SECONDS) v = clampd(v, 0.1, 10.0);
    else if (defs[i].scale == SCALE_UNIT) v = clampd(v, 0.0, 1.0);
    else if (defs[i].scale == SCALE_CROSSTALK) v = clampd(v, 0.0, 0.5);
    else if (defs[i].scale == SCALE_SOFT_LEVEL) v = clampd(v, 0.0, 0.89125);
    else if (defs[i].scale == SCALE_PERC_GAIN) v = clampd(v, 0.0, 22.0);
    else if (defs[i].scale == SCALE_MANUAL_VIBRATO) v = clampi((int)lround(v), 0, 6);
    else if (defs[i].scale == SCALE_HORN_SLOW_RPM) v = clampd(v, 5.0, 200.0);
    else if (defs[i].scale == SCALE_HORN_FAST_RPM) v = clampd(v, 100.0, 900.0);
    else if (defs[i].scale == SCALE_DRUM_SLOW_RPM) v = clampd(v, 5.0, 100.0);
    else if (defs[i].scale == SCALE_DRUM_FAST_RPM) v = clampd(v, 60.0, 600.0);
    else if (defs[i].scale == SCALE_HORN_TIME) v = clampd(v, 0.05, 2.0);
    else if (defs[i].scale == SCALE_DRUM_TIME) v = clampd(v, 0.5, 10.0);
    else if (defs[i].scale == SCALE_SCANNER_RATE) v = clampd(v, 4.0, 22.0);
    else if (defs[i].scale == SCALE_SCANNER_DEPTH) v = clampd(v, 0.0, 12.0);
    else if (defs[i].scale == SCALE_TONE_MODEL) v = clampi((int)lround(v), 0, 2);
    if (i == P_REVERB_OUTPUT) v = clampd(v, 0.0, 200.0);
    if (i >= P_SLOT_FIRST && i <= P_SLOT_LAST) {
        if (v && !o->value[i]) press_registration(o, i);
        else if (!v && o->value[i]) mark_changed(o, i);
        return;
    }
    if (i >= P_H2) {
        if (!isfinite(v)) return;
        if (i == P_PREV || i == P_NEXT) return; /* Wrapper step_of controls P_TABLE. */
        if (i <= P_H5) {
            v = clampd(v, -0.3, 0.3);
            o->developer_harmonics[1 + i - P_H2] = v;
        } else if (i == P_TABLE) {
            v = lround(clampd(v, 0, TABLE_COUNT - 1));
        } else {
            v = clampd(v, 0.0, 100.0);
        }
        if (v == o->value[i]) return;
    }
    if (i == P_ANIM_MS) v = lround(clampd(v, 0, 1000));
    if (i >= P_LOWER_FIRST && i < P_LOWER_END && v != o->value[i]) {
        o->lower.duration = 0;
        select_lower_registration(o, -1);
    }
    if ((i >= P_UPPER_FIRST && i < P_UPPER_END && v != o->value[i]) ||
        (i == P_ANIM && !v)) {
        o->upper.duration = 0;
        select_registration(o, -1);
    }
    int same_tone_model = i == P_TONE_GENERATOR_MODEL &&
        (int)lround(o->value[i]) == (int)lround(v);
    o->value[i] = v;
    if (!same_tone_model) apply_param(o, i);
    /* The published 0.1.12 project state contains the three original
     * vibrato parameters. Mirror them to the new manual selectors while
     * loading old projects; new state later overrides these compatibility
     * values with its explicit upper/lower mode keys. */
    if (i == P_VIBRATO) {
        int mode = manual_vibrato_from_old((int)lround(v));
        if ((int)lround(o->value[P_VIBRATO_UPPER])) {
            o->value[P_VIBRATO_UPPER_MODE] = mode;
            mark_changed(o, P_VIBRATO_UPPER_MODE);
        }
        if ((int)lround(o->value[P_VIBRATO_LOWER])) {
            o->value[P_VIBRATO_LOWER_MODE] = mode;
            mark_changed(o, P_VIBRATO_LOWER_MODE);
        }
    } else if (i == P_VIBRATO_UPPER || i == P_VIBRATO_LOWER) {
        int mode_i = i == P_VIBRATO_UPPER ? P_VIBRATO_UPPER_MODE : P_VIBRATO_LOWER_MODE;
        o->value[mode_i] = lround(v) ? manual_vibrato_from_old((int)lround(o->value[P_VIBRATO])) : 3;
        mark_changed(o, mode_i);
    }
}

static void organ_set_param(void *instance, const char *key, const char *value) {
    organ_t *o = (organ_t *)instance;
    if (!o || !key || !value) return;
    if (!strcmp(key, "state")) {
        char *copy = strdup(value), *save = NULL, *tok;
        if (!copy) return;
        midi_panic(&o->core);
        reset_upper_memory(o);
        reset_lower_memory(o);
        /* A legacy chunk may have no drawbars, or values equal to the
         * reset defaults. Always restore the DSP as well as the UI. */
        for (int i = P_UPPER_FIRST; i < P_LOWER_END; ++i)
            apply_param(o, i);
        /* Older projects contain no tonewheel state. */
        for (int i = P_H2; i < PARAM_COUNT; ++i) o->value[i] = defs[i].def;
        for (int h = 1; h < 5; ++h) o->developer_harmonics[h] = 0;
        apply_param(o, P_H2);
        apply_param(o, P_MIX);
        o->tw_dirty = 1;
        o->scope_dirty = 1;
        int selected = -1, lower_selected = -1;
        for (tok = strtok_r(copy, ";\n", &save); tok; tok = strtok_r(NULL, ";\n", &save)) {
            char *eq = strchr(tok, '=');
            if (!eq) continue;
            *eq++ = 0;
            if (!strcmp(tok, "registrations")) {
                size_t size = sizeof(o->upper.slots);
                if (strlen(eq) == size && strspn(eq, "012345678") == size)
                    memcpy(o->upper.slots, eq, size);
                continue;
            }
            if (!strcmp(tok, "lower_registrations")) {
                size_t size = sizeof(o->lower.slots);
                if (strlen(eq) == size && strspn(eq, "012345678") == size)
                    memcpy(o->lower.slots, eq, size);
                continue;
            }
            int i = find_param(tok);
            if (i >= P_SLOT_FIRST && i <= P_SLOT_LAST) {
                if (atoi(eq)) selected = i; /* restore the indicator without triggering a recall */
            } else {
                int lower_slot = lower_slot_key(tok);
                if (lower_slot >= 0) {
                    if (atoi(eq)) lower_selected = lower_slot;
                } else {
                    set_one(o, tok, eq);
                }
            }
        }
        select_registration(o, o->value[P_ANIM] ? selected : -1);
        select_lower_registration(o, o->lower_anim ? lower_selected : -1);
        free(copy);
        return;
    }
    set_one(o, key, value);
}

static int organ_get_param(void *instance, const char *key, char *buf, int n) {
    organ_t *o = (organ_t *)instance;
    if (!o || !key || !buf || n <= 0) return 0;
    int lower_slot = lower_slot_key(key);
    if (lower_slot >= 0)
        return snprintf(buf, (size_t)n, "%d", o->lower_slot_active[lower_slot]);
    if (!strcmp(key, "lower_anim_ms"))
        return snprintf(buf, (size_t)n, "%d", o->lower_anim_ms);
    if (!strcmp(key, "lower_anim"))
        return snprintf(buf, (size_t)n, "%d", o->lower_anim);
    if (!strncmp(key, "scope_", 6) && strlen(key) == 8) {
        unsigned col = (key[6] - '0') * 10 + (key[7] - '0');
        if (col >= SCOPE_WIDTH) return 0;
        return snprintf(buf, (size_t)n, "%u", (unsigned)o->scope[col]);
    }
    int developer_h = find_developer_harmonic(key);
    if (developer_h >= 0)
        return snprintf(buf, (size_t)n, "%.9g", o->developer_harmonics[developer_h]);
    if (!strcmp(key, developer_wave_shape_key))
        return snprintf(buf, (size_t)n, "%.9g", o->developer_wave_shape);
    if (!strcmp(key, developer_fundamental_wave_key))
        return snprintf(buf, (size_t)n, "%d", o->developer_fundamental_wave);
    if (!strcmp(key, developer_fundamental_octave_key))
        return snprintf(buf, (size_t)n, "%d", o->developer_fundamental_octave);
    if (!strcmp(key, "developer_wavetable"))
        return snprintf(buf, (size_t)n, "%d", o->developer_wavetable);
    if (!strcmp(key, "state")) {
        int used = 0;
        for (int i = 0; i < PARAM_COUNT && used < n; ++i) {
            int w = snprintf(buf + used, (size_t)(n - used), "%s%s=%.9g",
                             i ? ";" : "", defs[i].key, o->value[i]);
            if (w < 0 || w >= n - used) { buf[n - 1] = 0; return 0; }
            used += w;
        }
        int bytes = snprintf(buf + used, (size_t)(n - used), ";registrations=%.*s",
                             (int)sizeof(o->upper.slots), (const char *)&o->upper.slots);
        if (bytes < 0 || bytes >= n - used) return 0;
        used += bytes;
        bytes = snprintf(buf + used, (size_t)(n - used), ";lower_anim_ms=%d;lower_anim=%d;lower_registrations=%.*s",
                         o->lower_anim_ms, o->lower_anim,
                         (int)sizeof(o->lower.slots), (const char *)&o->lower.slots);
        if (bytes < 0 || bytes >= n - used) return 0;
        used += bytes;
        for (int i = 0; i < LOWER_SLOTS; ++i) {
            bytes = snprintf(buf + used, (size_t)(n - used), ";lower_slot_%d=%d", i + 1, o->lower_slot_active[i]);
            if (bytes < 0 || bytes >= n - used) return 0;
            used += bytes;
        }
        return used;
    }
    if (!strncmp(key, "tw_h", 4) && key[4] >= '2' && key[4] <= '5' &&
        !strcmp(key + 5, "_display"))
        return snprintf(buf, (size_t)n, "%.2f", o->value[P_H2 + key[4] - '2']);
    if (!strcmp(key, "upper_anim_ms_display"))
        return snprintf(buf, (size_t)n, "%d ms", (int)o->value[P_ANIM_MS]);
    static const char display_suffix[] = "_display";
    size_t key_len = strlen(key);
    size_t suffix_len = sizeof(display_suffix) - 1;
    if (key_len > suffix_len &&
        !strcmp(key + key_len - suffix_len, display_suffix)) {
        char raw_key[64];
        size_t raw_len = key_len - suffix_len;
        if (raw_len >= sizeof(raw_key)) return 0;
        memcpy(raw_key, key, raw_len);
        raw_key[raw_len] = 0;
        int display_param = find_param(raw_key);
        if (display_param < 0) return 0;
        if (defs[display_param].scale == SCALE_DRAWBAR)
            return snprintf(buf, (size_t)n, "%d", 8 - (int)lround(o->value[display_param]));
        if (defs[display_param].scale == SCALE_CROSSTALK)
            return snprintf(buf, (size_t)n, "%.3f", o->value[display_param]);
        if (defs[display_param].scale == SCALE_SECONDS ||
            defs[display_param].scale == SCALE_UNIT ||
            defs[display_param].scale == SCALE_SOFT_LEVEL ||
            defs[display_param].scale == SCALE_PERC_GAIN ||
            defs[display_param].scale == SCALE_HORN_SLOW_RPM ||
            defs[display_param].scale == SCALE_HORN_FAST_RPM ||
            defs[display_param].scale == SCALE_DRUM_SLOW_RPM ||
            defs[display_param].scale == SCALE_DRUM_FAST_RPM ||
            defs[display_param].scale == SCALE_HORN_TIME ||
            defs[display_param].scale == SCALE_DRUM_TIME ||
            defs[display_param].scale == SCALE_SCANNER_RATE ||
            defs[display_param].scale == SCALE_SCANNER_DEPTH)
            return snprintf(buf, (size_t)n, "%.5g", o->value[display_param]);
        return 0;
    }
    int i = find_param(key);
    if (i < 0) return 0;
    if ((i >= P_H2 && i <= P_MIX) || i == P_SCAN ||
        defs[i].scale == SCALE_SECONDS || defs[i].scale == SCALE_UNIT ||
        defs[i].scale == SCALE_SOFT_LEVEL || defs[i].scale == SCALE_PERC_GAIN ||
        defs[i].scale == SCALE_CROSSTALK ||
        defs[i].scale == SCALE_HORN_SLOW_RPM ||
        defs[i].scale == SCALE_HORN_FAST_RPM ||
        defs[i].scale == SCALE_DRUM_SLOW_RPM ||
        defs[i].scale == SCALE_DRUM_FAST_RPM ||
        defs[i].scale == SCALE_HORN_TIME || defs[i].scale == SCALE_DRUM_TIME ||
        defs[i].scale == SCALE_SCANNER_RATE ||
        defs[i].scale == SCALE_SCANNER_DEPTH)
        return snprintf(buf, (size_t)n, "%.5g", o->value[i]);
    return snprintf(buf, (size_t)n, "%d", (int)lround(o->value[i]));
}

int mpc_engine_changed(void *instance, char *key, int len) {
    organ_t *o = (organ_t *)instance;
    if (!o || !key || len <= 0) return 0;
    if (!o->changed[0] && !o->changed[1]) {
        while (o->scope_cursor < SCOPE_WIDTH) {
            int col = o->scope_cursor++;
            if (!o->scope_changed[col]) continue;
            o->scope_changed[col] = 0;
            return snprintf(key, (size_t)len, "scope_%02d", col);
        }
        for (int slot = 0; slot < LOWER_SLOTS; ++slot) {
            if (!o->lower_changed[slot]) continue;
            o->lower_changed[slot] = 0;
            return snprintf(key, (size_t)len, "lower_slot_%d", slot + 1);
        }
        return 0;
    }
    int i = 0;
    while (i < PARAM_COUNT &&
           !(o->changed[i / 64] & (UINT64_C(1) << (i % 64)))) ++i;
    if (i >= PARAM_COUNT) {
        o->changed[0] = o->changed[1] = 0;
        for (int slot = 0; slot < LOWER_SLOTS; ++slot) {
            if (!o->lower_changed[slot]) continue;
            o->lower_changed[slot] = 0;
            return snprintf(key, (size_t)len, "lower_slot_%d", slot + 1);
        }
        return 0;
    }
    o->changed[i / 64] &= ~(UINT64_C(1) << (i % 64));
    return snprintf(key, (size_t)len, "%s", defs[i].key);
}

static int16_t to_i16(float x) {
    if (x > 0.999969f) x = 0.999969f;
    if (x < -1.0f) x = -1.0f;
    return (int16_t)lrintf(x * 32768.0f);
}

#ifdef TW_LENGTH
_Static_assert(TW_TABLES == TABLE_COUNT && TW_LENGTH <= EXTERNAL_WAVE_SIZE, "wave manifest mismatch");
/* Scan adjacent frames once per block, shared by every wheel. No disk I/O
 * or allocation when dragging the slider or changing the table. */
static void update_tonewheel(organ_t *o) {
    unsigned table = (unsigned)o->value[P_TABLE];
    unsigned first = tw_first[table], last = tw_first[table + 1] - 1;
    double pos = o->value[P_SCAN] * (last - first) / 100.0;
    unsigned a = first + (unsigned)pos, b = a < last ? a + 1 : a;
    float frac = pos - (a - first);
    struct b_tonegen *synth = o->core.synth;
    for (int j = 0; j < TW_LENGTH; ++j) {
        float x = tw_pcm[a][j];
        synth->externalTarget[j] = (x + frac * (tw_pcm[b][j] - x)) / 32768.0f;
    }
    double profile[10];
    for (int j = 0; j < 10; ++j)
        profile[j] = tw_profile[a][j] + frac * (tw_profile[b][j] - tw_profile[a][j]);
    double fundamental = hypot(profile[0], profile[1]);
    for (int h = 1; h < 5; ++h) {
        double c = profile[2*h], s = profile[2*h+1];
        double scale = fundamental < 1e-6 ? 0 : 1.0 / fmax(fundamental, hypot(c, s) * 0.25);
        synth->waveHarmonicCosTarget[h] = (float)(c * scale);
        synth->waveHarmonicSinTarget[h] = (float)(s * scale);
    }
    synth->fundamentalWaveBank = -2;
    o->tw_dirty = 0;
}
#endif

/* Display one period of the selected tonewheel, before the drawbars.
 * The skin's read-only strips are derived outputs and never enter a project
 * chunk. Coalesce successive touch/Q-Link events to at most 25 redraws/s. */
static void refresh_scope(organ_t *o) {
    double mix = o->value[P_MIX] * 0.01;
    double sum = 1.0;
    for (int h = 2; h <= 5; ++h) {
        double sin_component = (1.0 - mix) + mix *
            o->core.synth->waveHarmonicSinTarget[h - 1];
        double cos_component = mix *
            o->core.synth->waveHarmonicCosTarget[h - 1];
        sum += fabs(o->value[P_H2 + h - 2]) *
            hypot(sin_component, cos_component);
    }
    for (int j = 0; j < SCOPE_WIDTH; ++j) {
        double y = o->scope_sine[j];
#ifdef TW_LENGTH
        if (mix > 0) {
            unsigned k = j * TW_LENGTH / SCOPE_WIDTH;
            y += mix * (o->core.synth->externalTarget[k] - y);
        }
#endif
        for (int h = 2; h <= 5; ++h) {
            double sin_component = (1.0 - mix) + mix *
                o->core.synth->waveHarmonicSinTarget[h - 1];
            double cos_component = mix *
                o->core.synth->waveHarmonicCosTarget[h - 1];
            y += o->value[P_H2 + h - 2] *
                (sin_component * o->scope_sine[(h*j) % SCOPE_WIDTH] +
                 cos_component * o->scope_sine[(h*j + SCOPE_WIDTH/4) % SCOPE_WIDTH]);
        }
        int row = clampi((int)lround(40.0 + 40.0 * y / sum), 0, 80);
        if (row != o->scope[j]) {
            o->scope[j] = row;
            o->scope_changed[j] = 1;
        }
    }
    o->scope_cursor = 0;
    o->scope_dirty = 0;
    o->scope_delay = (int)(SampleRateD / 25);
}

static void organ_render(void *instance, int16_t *out, int frames) {
    organ_t *o = (organ_t *)instance;
    if (!o || !out || frames <= 0) return;
    float pending_wave[EXTERNAL_WAVE_SIZE];
    int pending_length = 0;
    int pending_ready = 0;
    pthread_mutex_lock(&o->external_wave_mutex);
    if (o->pending_external_fundamental_wave_ready) {
        pending_length = o->pending_external_fundamental_wave_length;
        memcpy(pending_wave, o->pending_external_fundamental_wave,
               (size_t)pending_length * sizeof (float));
        memcpy(o->external_fundamental_wave, pending_wave,
               (size_t)pending_length * sizeof (float));
        o->external_fundamental_wave_length = pending_length;
        o->external_fundamental_wave_active = 1;
        o->pending_external_fundamental_wave_ready = 0;
        pending_ready = 1;
    }
    pthread_mutex_unlock(&o->external_wave_mutex);
    if (pending_ready)
        setFundamentalWaveExternal(o->core.synth, pending_wave, pending_length);
    if (o->developer_fundamental_wave_pending) {
        o->developer_fundamental_wave_pending = 0;
        setFundamentalWaveBank(o->core.synth, o->developer_fundamental_wave);
    }
    if (o->developer_fundamental_octave_pending) {
        o->developer_fundamental_octave_pending = 0;
        setFundamentalWaveOctave(o->core.synth, o->developer_fundamental_octave);
    }
    if (o->rebuild_delay > 0 && --o->rebuild_delay == 0 && !rebuild_core(o))
        o->rebuild_delay = 8;
#ifdef TW_LENGTH
    if (o->tw_dirty && o->value[P_MIX] > 0) update_tonewheel(o);
    if (o->scope_delay > 0) o->scope_delay -= frames;
    if (o->scope_dirty && o->scope_delay <= 0) refresh_scope(o);
#endif
    while (frames > 0) {
        int count = frames > BLOCK ? BLOCK : frames;
        advance_registration(o, count);
        advance_lower_registration(o, count);
        /* Tonegen is defined for full 128-sample fragments. The generic wrapper
         * always requests 128; the partial branch keeps the adapter defensive. */
        oscGenerateFragment(o->core.synth, o->a, BLOCK);
        preamp(o->core.preamp, o->a, o->b, BLOCK);
        reverb(o->core.reverb, o->b, o->c, BLOCK);
        whirlProc3(o->core.whirl, o->c, o->left, o->right,
                   o->horn, o->drum, BLOCK);
        for (int i = 0; i < count; ++i) {
            out[2 * i] = to_i16(o->left[i]);
            out[2 * i + 1] = to_i16(o->right[i]);
        }
        out += count * 2;
        frames -= count;
    }
}

static const mpc_engine_t engine = {
    organ_create, organ_destroy, organ_midi,
    organ_set_param, organ_get_param, organ_render,
    NULL, NULL
};

SETBFREE_EXPORT const mpc_engine_t *mpc_engine(void) { return &engine; }

/* Windows developer-only bridge for runtime AKWF frame auditioning. This is
 * deliberately an extra export and does not change the published MPC ABI. */
SETBFREE_EXPORT void
mpc_engine_set_external_fundamental_wave(void *instance, const float *samples, int length)
{
    organ_t *o = (organ_t *)instance;
    if (!o || !samples || length < 2) return;
    if (length > EXTERNAL_WAVE_SIZE) length = EXTERNAL_WAVE_SIZE;
    pthread_mutex_lock(&o->external_wave_mutex);
    memcpy(o->pending_external_fundamental_wave, samples,
           (size_t)length * sizeof (float));
    o->pending_external_fundamental_wave_length = length;
    o->pending_external_fundamental_wave_ready = 1;
    o->developer_fundamental_wave_pending = 0;
    pthread_mutex_unlock(&o->external_wave_mutex);
}
