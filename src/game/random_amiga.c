/** ****************************************************************************
 *
 * \file	random_amiga.c
 *
 * \brief	Amiga mode: the C runtime's rand and the draws for sounds.
 *
 * \details	The Amiga game draws most numbers with Random (random_next),
 * 			whose 68000 code does the same as the PC's statement for
 * 			statement. A few Amiga-only draws (sound pitches, a step of
 * 			DrawCar) use the C runtime's rand instead (the new seed is
 * 			seed * 3677 + 3, 15 bits). The seed is the word at 57:0x47a4
 * 			(A4-0x385c), 1 in the program file; the game never calls
 * 			srand.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/random.h"

#include "game/amiga.h"
#include "game/globals.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define RANDOM_AMIGA_DATA_HUNK 57	  /**< Hunk of the seed. */
#define RANDOM_AMIGA_SEED	   0x47a4 /**< Hunk 57 offset of the seed. */
#define RANDOM_AMIGA_FACTOR	   0xe5d  /**< 3677. */
#define RANDOM_AMIGA_ADDEND	   3	  /**< Added after the product. */
#define RANDOM_AMIGA_MASK	   0x7fff /**< 15 bits are kept. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/**
 * The seed: the word at 57:0x47a4.
 */
static uint16_t random__amigaSeed = 1;

/**
 * Mixed mode: the three seeds of random_amigaSound, 0 before the first
 * draw.
 */
static int16_t random__soundSeeds[3];

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Give the runtime's seed its start value.
 *
 * \details	Not in the original, where the seed is loaded with the
 * 			program: reads the word at 57:0x47a4. Call after amiga_load.
 *
 ******************************************************************************/
void random_amigaReset(void) {
	random__amigaSeed =
		amiga_readU16(RANDOM_AMIGA_DATA_HUNK, RANDOM_AMIGA_SEED);
}

/** ****************************************************************************
 *
 * \brief	Next number of the C runtime's generator.
 *
 * \return	0..32767.
 *
 * \details	Port of rand (FUN_00011af0, Amiga 0:1af0): mulu.w of the
 * 			seed by 3677, add 3, keep 15 bits; the result is the new seed.
 *
 ******************************************************************************/
int16_t random_amigaRuntime(void) {
	uint16_t product = (uint16_t)(random__amigaSeed * RANDOM_AMIGA_FACTOR);

	random__amigaSeed =
		(uint16_t)((product + RANDOM_AMIGA_ADDEND) & RANDOM_AMIGA_MASK);

	return (int16_t)random__amigaSeed;
}

/** ****************************************************************************
 *
 * \brief	Set the C runtime's seed.
 *
 * \param	seed			New seed.
 *
 * \details	Port of srand (FUN_00011b04, Amiga 0:1b04). The game never
 * 			calls it.
 *
 ******************************************************************************/
void random_amigaRuntimeSeed(
	int16_t seed
) {
	random__amigaSeed = (uint16_t)seed;
}

/** ****************************************************************************
 *
 * \brief	Get a random number for a sound: a pitch or the tune.
 *
 * \param	range			The result is 0 .. range - 1.
 *
 * \return	The random number.
 *
 * \details	The Amiga game draws these with Random, so they move the
 * 			numbers of the rules on. The PC game does not make these draws:
 * 			in mixed mode they have seeds of their own, set from the time
 * 			of day at the first draw.
 *
 ******************************************************************************/
int16_t random_amigaSound(
	int16_t range
) {
	if (amiga_rules()) {
		return random_next(range);
	}

	int16_t first = globals_randomSeed1;
	int16_t second = globals_randomSeed2;
	int16_t third = globals_randomSeed3;

	if (random__soundSeeds[0] == 0) {
		random_next(-1);
	} else {
		globals_randomSeed1 = random__soundSeeds[0];
		globals_randomSeed2 = random__soundSeeds[1];
		globals_randomSeed3 = random__soundSeeds[2];
	}

	int16_t result = random_next(range);

	random__soundSeeds[0] = globals_randomSeed1;
	random__soundSeeds[1] = globals_randomSeed2;
	random__soundSeeds[2] = globals_randomSeed3;
	globals_randomSeed1 = first;
	globals_randomSeed2 = second;
	globals_randomSeed3 = third;

	return result;
}
