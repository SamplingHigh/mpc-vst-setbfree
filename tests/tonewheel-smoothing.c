/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include "../src/dsp/src/tonegen.c"

/* Exercise the same sample renderer used by all three organ buses, with a
 * held oscillator and deliberately discontinuous control targets. */
int main(void) {
    struct b_tonegen* t = calloc(1,sizeof(*t));
    init_cycle_basis(t);
    struct _oscillator* o = &t->oscillators[1];
    float buffers[12][256] = {{0}};
    o->wave = buffers[0];
    o->fixedWave = buffers[1];
    for (int h=0;h<5;h++) o->harmonicWave[h]=buffers[h+2];
    for (int h=0;h<5;h++) o->harmonicCosWave[h]=buffers[h+7];
    o->lengthSamples = 256;
    o->frequency = SampleRateD / 256;
    o->attenuation = 1;
    t->waveHarmonicsCurrent[0] = t->waveHarmonicsTarget[0] = 1;
    for (int k=0;k<256;k++) {
        for(int h=0;h<5;h++) {
            o->harmonicWave[h][k]=sin(2*M_PI*(h+1)*k/256);
            o->harmonicCosWave[h][k]=cos(2*M_PI*(h+1)*k/256);
        }
    }
    for (int k=0;k<2048;k++)
        t->externalFundamentalWave[k]=t->externalTarget[k]=sin(2*M_PI*k/2048);
    t->waveHarmonicsCurrent[1] = t->waveHarmonicsTarget[1] = .25;
    prepare_live_wave(t);
    render_live_wheel(t,o);
    assert(fabs(o->wave[32] - (sqrt(.5)+.25)/1.25) < 1e-5);
    t->waveHarmonicsCurrent[1] = t->waveHarmonicsTarget[1] = 0;
    float cycle[2048], c[5], s[5];
    for (int j = 0; j < 2048; ++j) {
        double phase = 2*M_PI*j/2048;
        cycle[j] = .5*sin(phase) - .125*cos(3*phase);
    }
    measureWaveHarmonicProfile(cycle, 2048, c, s);
    assert(fabs(c[2] + .25) < 1e-5 && fabs(s[2]) < 1e-5);
    assert(fabs(c[1]) + fabs(s[1]) < 1e-5);
    float previous = 0, maximum = 0;
    for (int block=0;block<500;block++) {
        t->fundamentalMixTarget = block % 2;
        for(int h=1;h<5;h++) t->waveHarmonicsTarget[h]=(block % 2 ? .3 : -.3);
        for(int k=0;k<2048;k++) t->externalTarget[k]=block % 2 ? 1 : -1;
        prepare_live_wave(t);
        size_t pos=o->pos;
        render_live_wheel(t,o);
        for(int j=0;j<128;j++) {
            float y=o->wave[(pos+j)%256];
            assert(isfinite(y));
            float jump=fabsf(y-previous);
            if(jump>maximum) maximum=jump;
            previous=y;
        }
        o->pos=(pos+128)%256;
    }
    printf("PASS: held wheel, discontinuous H2-H5/mixer/cycle targets, max sample step %.6f\n",maximum);
    assert(maximum < .12);
    free(t);
    return 0;
}
