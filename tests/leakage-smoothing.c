/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <time.h>
#include "../src/dsp/src/tonegen.c"

static ListElement*
findContribution (struct b_tonegen* t, unsigned int mask)
{
	for (ListElement* lep = t->keyContrib[0]; lep; lep = lep->next)
		if (LE_LEAKAGE_MASK_OF (lep) == mask)
			return lep;
	return NULL;
}

int
main (void)
{
	struct b_tonegen* t = allocTonegen ();
	void* midi = allocMidiCfg (NULL);
	float buffer[BUFFER_SIZE_SAMPLES] = { 0 };
	ListElement* wiring;
	ListElement* firstList;
	float before;
	float target;

	assert (t != NULL);
	assert (midi != NULL);
	SampleRateD = 44100.0;
	t->defaultCompartmentCrosstalk = 0.0;
	t->defaultTransformerCrosstalk = 0.0;
	t->defaultTerminalStripCrosstalk = 0.0;
	t->defaultWiringCrosstalk = 0.01;
	initControllerTable (midi);
	midiPrimeControllerMapping (midi);
	initToneGenerator (t, midi);
	assert (prepareToneGeneratorModels (t));
	t->fundamentalMix = t->fundamentalMixTarget = 0;

	wiring = findContribution (t, LEAKAGE_WIRING | LEAKAGE_COMPARTMENT_MAIN);
	assert (wiring != NULL);
	firstList = t->keyContrib[0];
	before = LE_LEVEL_OF (wiring);

	unsigned int bars[9] = {8, 8, 8};
	for (int b = 0; b < 9; ++b)
		setDrawBar (t, b, bars[b]);
	oscKeyOn (t, 0, 0);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	setToneGeneratorCrosstalk (t, 3, 0.5);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	target = LE_BASE_LEVEL_OF (wiring) * 0.5f;
	assert (LE_LEVEL_OF (wiring) > before);
	assert (LE_LEVEL_OF (wiring) < target);
	assert (t->keyContrib[0] == firstList);

	/* A held chord must never replay the noisy key attack while sweeping.
	 * Check the actual mixer instructions, including split wheel buffers. */
	for (int k = 1; k < 8; ++k)
		oscKeyOn (t, 5*k, 255);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	int ramps = 0;
	clock_t start = clock ();
	for (int block = 0; block < 512; ++block) {
		int control = (block / 32) % 4;
		setToneGeneratorCrosstalk (t, control, (block % 32) / 31.0);
		oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
		for (CoreIns* ins = t->corePgm; ins < t->coreWriter; ++ins) {
			if (!(ins->opr & 2)) continue;
			++ramps;
			for (int j = 0; j < ins->cnt; ++j)
				assert (ins->env[j] == (float)(ins->off + j) / BUFFER_SIZE_SAMPLES);
		}
		for (int j = 0; j < BUFFER_SIZE_SAMPLES; ++j)
			assert (isfinite (buffer[j]));
	}
	assert (ramps > 0);
	printf ("Eight held keys, four leakage sweeps: %.1f us/block, %d ramps\n",
	        1e6 * (clock () - start) / CLOCKS_PER_SEC / 512, ramps);
	for (int k = 1; k < 8; ++k)
		oscKeyOff (t, 5*k, 255);
	oscKeyOff (t, 0, 0);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	assert (t->activeOscLEnd == 0);
	for (int i = 0; i < 4; ++i)
		setToneGeneratorCrosstalk (t, i, 0);
	for (int block = 0; block < 180; ++block)
		oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	oscKeyOn (t, 0, 255);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	assert (LE_LEVEL_OF (wiring) == 0);
	setToneGeneratorCrosstalk (t, 1, 0.4);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	int active = t->activeOscLEnd;
	setToneGeneratorCrosstalk (t, 1, 0);
	for (int block = 0; block < 180; ++block)
		oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	assert (t->activeOscLEnd < active);
	for (int model = 0; model < 3; ++model) {
		selectToneGeneratorModel (t, model);
		oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
		assert (t->tgVariant == model && t->activeKeys[0]);
		assert (t->activeOscLEnd > 0);
		for (int k = 0; k < MAX_KEYS; ++k)
			for (ListElement* p = t->keyContrib[k]; p; p = p->next) {
				int w = LE_WHEEL_NUMBER_OF (p);
				assert (w >= (model == TG_82FB09 ? 10 : 1) && w <= NOF_WHEELS);
			}
	}
	oscKeyOff (t, 0, 255);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	assert (t->activeOscLEnd == 0);
	printf ("PASS: leakage controls follow held notes without rebuilding the play matrix\n");
	freeToneGenerator (t);
	freeMidiCfg (midi);
	return 0;
}
