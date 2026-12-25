/** ****************************************************************************
 *
 * \file	rules.c
 *
 * \brief	Prints the rules of the running mode for comparisons.
 *
 * \details	Not in the original. --rules-test prints as text what the game
 * 			calculates with: the time actions take, parts, opponents, bets,
 * 			models, and the top speed and driving record of every model with
 * 			every size of engine, transmission and manifold. Mixed mode must
 * 			print the same as PC mode (docs/amiga.md, "A10"). Nothing here
 * 			may depend on a random number: the modes draw paints differently.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/rules.h"

#include <stdint.h>
#include <stdio.h> /* snprintf only */
#include <string.h>

#include "game/calendar.h"
#include "game/cars.h"
#include "game/driving.h"
#include "game/exe.h"
#include "game/game.h"
#include "game/globals.h"
#include "game/hotdata.h"
#include "game/state.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define RULES_LINE	   640 /**< Longest line, with a driving record. */
#define RULES_MODELS   26  /**< Models, with the King's car. */
#define RULES_ADS	   22  /**< Opponents, with the car without a driver. */
#define RULES_SIZES	   8   /**< Most subtypes of a kind of part. */
#define RULES_VARIANTS 3   /**< Entries of rules__variants. */

#define RULES_ENGINE   0 /**< Kind of part: engine. */
#define RULES_GEARBOX  1 /**< Kind of part: transmission. */
#define RULES_INTAKE   3 /**< Kind of part: manifold. */

#define RULES_SEED	   1 /**< Seed for a new game: 0 would never pick a car. */

#define RULES_TUNINGS  8  /**< Times to tune the engine for. */
#define RULES_TUNED	   60 /**< BIOS ticks from one of them to the next. */

/** Bytes of a driving record. */
#define RULES_RECORD \
	(DRIVING_GEAR_RECORDS + DRIVING_GEAR_COUNT * DRIVING_GEAR_SIZE)

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/** A state of the car besides its parts. */
typedef struct rules__variant_tag {
	int8_t	 tuning; /**< -8..4 in the car record. */
	uint16_t mods;	 /**< Body changes, word +0x24 of the car record. */
	int16_t	 wear;	 /**< Wear of the engine, 0..10000. */
} rules__Variant;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static void rules__clock(void);

static void rules__parts(void);

static void rules__opponents(void);

static void rules__models(void);

static void rules__cars(void);

static void rules__car(
	uint16_t car,
	int		 model,
	int		 engine,
	int		 gearbox,
	int		 intake
);

static int rules__sizes(
	int		  kind,
	int16_t * pParts
);

static void rules__print(
	int		 length,
	uint16_t recordAt
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

static char rules__line[RULES_LINE]; /**< The line being made. */

/** Untouched, badly tuned with a chopped roof, worn without bumpers. */
static const rules__Variant rules__variants[RULES_VARIANTS] = {
	{ 0,	 0,							  0	  },
	{ -8, CARS_MOD_ROOF,					 0	   },
	{ 3,	 CARS_MOD_FRONT | CARS_MOD_REAR, 5000 },
};

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Print the rules of the mode, a line for each item.
 *
 * \details	exe_load and the models must be loaded. Starts a new game and uses
 * 			its state for the cars. The top speed is in mph; a driving record
 * 			is printed as its 16-bit words in hex.
 *
 ******************************************************************************/
void rules_test(void) {
	globals_randomSeed1 = RULES_SEED;
	globals_randomSeed2 = RULES_SEED;
	globals_randomSeed3 = RULES_SEED;
	game_initNewGame();
	rules__clock();
	rules__parts();
	rules__opponents();
	rules__models();
	rules__cars();
}

/** ****************************************************************************
 *
 * \brief	Print what each action costs and the clock after it.
 *
 * \details	Time does not pass by itself here. The engine is tuned for 0 to
 * 			23 seconds. The last line is the end of the summer: the first
 * 			time with globals_endFlags set.
 *
 ******************************************************************************/
static void rules__clock(void) {
	uint32_t started = globals_biosTicks;

	calendar_setElapsed(0);

	for (int cost = 0; cost < CALENDAR_COSTS; cost++) {
		uint16_t hour;
		uint16_t minute;

		calendar_spend((calendar_Cost)cost);
		calendar_timeOfDay(&hour, &minute);

		int length = snprintf(
			rules__line,
			sizeof rules__line,
			"cost %d time %d clock %ld day %d hour %u minute %u",
			cost,
			calendar_cost((calendar_Cost)cost),
			(long)calendar_elapsed(),
			calendar_day(),
			(unsigned)hour,
			(unsigned)minute
		);

		rules__print(length, 0);
	}

	for (int tuning = 0; tuning < RULES_TUNINGS; tuning++) {
		uint32_t before = globals_gameTime;
		uint32_t ticks = (uint32_t)(tuning * RULES_TUNED);

		globals_biosTicks = started + ticks;
		calendar_spendTuning((uint16_t)started);

		int length = snprintf(
			rules__line,
			sizeof rules__line,
			"tuning ticks %lu time %lu",
			(unsigned long)ticks,
			(unsigned long)(globals_gameTime - before)
		);

		rules__print(length, 0);
	}

	globals_biosTicks = started;
	calendar_setElapsed(0);
	globals_endFlags = 0;

	while (globals_endFlags == 0) {
		globals_gameTime++;
		calendar_checkEnd();
	}

	int length = snprintf(
		rules__line,
		sizeof rules__line,
		"summer ends at %ld",
		(long)calendar_elapsed()
	);

	rules__print(length, 0);
	globals_endFlags = 0;
	calendar_setElapsed(0);
}

/** ****************************************************************************
 *
 * \brief	Print the parts table and what each part counts for.
 *
 ******************************************************************************/
static void rules__parts(void) {
	uint16_t record = cars_allocPart();

	for (int16_t part = 0; part < STATE_PARTS_COUNT; part++) {
		uint16_t		at = (uint16_t)(STATE_PARTS + part * 8);
		const uint8_t * pPart = exe_data(at);

		cars_setPart(record, part, 0);

		int length = snprintf(
			rules__line,
			sizeof rules__line,
			"part %d price %d size %d kind %d counts %d",
			part,
			exe_readS16(at),
			pPart[STATE_PARTS_SUBTYPE],
			pPart[STATE_PARTS_KIND],
			cars_partBasePrice(record)
		);

		rules__print(length, 0);
	}

	cars_freePart(record);
}

/** ****************************************************************************
 *
 * \brief	Print the levels of the opponents and the bet tables.
 *
 * \details	The first three bytes of an opponent: row of the bet margins,
 * 			hundreds of revs shifted too early, speed lost in a curve.
 *
 ******************************************************************************/
static void rules__opponents(void) {
	for (int index = 0; index < RULES_ADS; index++) {
		const uint8_t * pAd =
			exe_data((uint16_t)(STATE_ADS + index * STATE_AD_SIZE));
		int length = snprintf(
			rules__line,
			sizeof rules__line,
			"opponent %d level %d skill %d curve %d",
			index,
			pAd[0],
			pAd[1],
			pAd[2]
		);

		rules__print(length, 0);
	}

	for (int word = 0; word < HOTDATA_BET_WORDS; word++) {
		int length = snprintf(
			rules__line,
			sizeof rules__line,
			"bet %d value %d",
			word,
			hotdata_betWord(word)
		);

		rules__print(length, 0);
	}
}

/** ****************************************************************************
 *
 * \brief	Print each model as it comes, as an opponent drives it.
 *
 * \details	Roof, front and rear say whether the model has the part to take
 * 			off; the random draws for an opponent's car depend on it.
 *
 ******************************************************************************/
static void rules__models(void) {
	for (int16_t model = 0; model < RULES_MODELS; model++) {
		uint16_t at = (uint16_t)(STATE_MODELS + model * STATE_MODEL_SIZE);
		uint16_t parts =
			(uint16_t)(STATE_MODEL_PARTS + model * STATE_MODEL_SIZE);
		const uint8_t * pModel = exe_data(at);

		memset(exe_data(DRIVING_OPPONENT), 0, RULES_RECORD);
		driving_prepare(model, DRIVING_OPPONENT);

		int length = snprintf(
			rules__line,
			sizeof rules__line,
			"model %d price %d class %d fitted %04x roof %d front %d rear %d "
			"speed %d record",
			model,
			exe_readS16(at),
			pModel[STATE_MODEL_CLASS],
			(unsigned)exe_readU16((uint16_t)(at + STATE_MODEL_FITTED)),
			exe_readS16((uint16_t)(parts + STATE_PARTS_ROOF)) > 0,
			exe_readS16((uint16_t)(parts + STATE_PARTS_FRONT)) > 0,
			exe_readS16((uint16_t)(parts + STATE_PARTS_REAR)) > 0,
			cars_maxSpeed(model)
		);

		rules__print(length, DRIVING_OPPONENT);
	}
}

/** ****************************************************************************
 *
 * \brief	Print the player's car as every model with every size of part.
 *
 ******************************************************************************/
static void rules__cars(void) {
	int16_t	 engines[RULES_SIZES];
	int16_t	 gearboxes[RULES_SIZES];
	int16_t	 intakes[RULES_SIZES];
	int		 engineCount = rules__sizes(RULES_ENGINE, engines);
	int		 gearboxCount = rules__sizes(RULES_GEARBOX, gearboxes);
	int		 intakeCount = rules__sizes(RULES_INTAKE, intakes);
	uint16_t car = cars_create(0, 0, 0);

	for (int16_t model = 0; model < RULES_MODELS; model++) {
		cars_create(model, 0, car);

		int combinations = engineCount * gearboxCount * intakeCount;

		for (int index = 0; index < combinations; index++) {
			int engine = index / (gearboxCount * intakeCount);
			int gearbox = index / intakeCount % gearboxCount;
			int intake = index % intakeCount;

			rules__car(
				car,
				model,
				engines[engine],
				gearboxes[gearbox],
				intakes[intake]
			);
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Print the player's car with these parts in each variant.
 *
 * \param	car				DS offset of the car record, the car in use.
 * \param	model			Its model.
 * \param	engine			Index of its engine in the parts table.
 * \param	gearbox			Index of its transmission.
 * \param	intake			Index of its manifold.
 *
 ******************************************************************************/
static void rules__car(
	uint16_t car,
	int		 model,
	int		 engine,
	int		 gearbox,
	int		 intake
) {
	uint16_t engineAt = exe_readU16((uint16_t)(car + STATE_CAR_ENGINE));

	cars_setPart(engineAt, (int16_t)engine, RULES_ENGINE);
	cars_setPart(
		exe_readU16((uint16_t)(car + STATE_CAR_GEARBOX)),
		(int16_t)gearbox,
		RULES_GEARBOX
	);
	cars_setPart(
		exe_readU16((uint16_t)(car + STATE_CAR_INTAKE)),
		(int16_t)intake,
		RULES_INTAKE
	);

	for (int variant = 0; variant < RULES_VARIANTS; variant++) {
		const rules__Variant * pVariant = &rules__variants[variant];

		*exe_data((uint16_t)(car + STATE_CAR_UNKNOWN_20)) =
			(uint8_t)pVariant->tuning;
		exe_writeU16((uint16_t)(car + STATE_CAR_UNKNOWN_24), pVariant->mods);
		exe_writeU16(
			(uint16_t)(engineAt + STATE_PART_KIND),
			(uint16_t)pVariant->wear
		);
		memset(exe_data(DRIVING_PLAYER), 0, RULES_RECORD);
		driving_prepare(-1, DRIVING_PLAYER);

		int length = snprintf(
			rules__line,
			sizeof rules__line,
			"car %d parts %d %d %d variant %d speed %d record",
			model,
			engine,
			gearbox,
			intake,
			variant,
			cars_maxSpeed(-1)
		);

		rules__print(length, DRIVING_PLAYER);
	}
}

/** ****************************************************************************
 *
 * \brief	Find a part of each size of a kind.
 *
 * \param	kind			Kind of part, 0..4.
 * \param	pParts			Output: indexes in the parts table, room for
 * 							RULES_SIZES.
 *
 * \return	Number of sizes.
 *
 * \details	The parts of the same size for other makes count the same.
 *
 ******************************************************************************/
static int rules__sizes(
	int		  kind,
	int16_t * pParts
) {
	int		 count = 0;
	unsigned found = 0;

	for (int16_t part = 0; part < STATE_PARTS_COUNT; part++) {
		const uint8_t * pPart = exe_data((uint16_t)(STATE_PARTS + part * 8));
		unsigned		size = pPart[STATE_PARTS_SUBTYPE];

		if (pPart[STATE_PARTS_KIND] == kind && size < RULES_SIZES &&
			(found & (1U << size)) == 0) {
			found |= 1U << size;
			pParts[count] = part;
			count++;
		}
	}

	return count;
}

/** ****************************************************************************
 *
 * \brief	Print rules__line, with a driving record at its end.
 *
 * \param	length			Characters in the line so far.
 * \param	recordAt		DS offset of the driving record, or 0.
 *
 ******************************************************************************/
static void rules__print(
	int		 length,
	uint16_t recordAt
) {
	size_t position = length > 0 ? (size_t)length : 0;

	for (int offset = 0; recordAt != 0 && offset < RULES_RECORD &&
		 position + 6 < sizeof rules__line;
		 offset += 2) {
		int added = snprintf(
			rules__line + position,
			sizeof rules__line - position,
			" %04x",
			(unsigned)exe_readU16((uint16_t)(recordAt + offset))
		);

		position += added > 0 ? (size_t)added : 0;
	}

	plat_print(rules__line);
}
