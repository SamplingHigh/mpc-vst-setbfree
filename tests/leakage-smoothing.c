/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include "../src/dsp/src/tonegen.c"

static ListElement*
findContribution (struct b_tonegen* t, unsigned int mask, int requireZero)
{
	int key;
	for (key = 0; key < MAX_KEYS; ++key) {
		ListElement* lep;
		for (lep = t->keyContrib[key]; lep != NULL; lep = lep->next) {
			if ((LE_LEAKAGE_MASK_OF (lep) & mask) == mask &&
			    (!requireZero || LE_LEVEL_OF (lep) == 0.0f))
				return lep;
		}
	}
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

	wiring = findContribution (t, LEAKAGE_WIRING | LEAKAGE_COMPARTMENT_MAIN, 0);
	assert (wiring != NULL);
	firstList = t->keyContrib[0];
	before = LE_LEVEL_OF (wiring);

	oscKeyOn (t, 0, 0);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	setToneGeneratorCrosstalk (t, 3, 0.5);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	target = LE_BASE_LEVEL_OF (wiring) * 0.5f;
	assert (LE_LEVEL_OF (wiring) > before);
	assert (LE_LEVEL_OF (wiring) < target);
	assert (t->keyContrib[0] == firstList);

	oscKeyOff (t, 0, 0);
	oscGenerateFragment (t, buffer, BUFFER_SIZE_SAMPLES);
	printf ("PASS: leakage controls follow held notes without rebuilding the play matrix\n");
	freeToneGenerator (t);
	freeMidiCfg (midi);
	return 0;
}
