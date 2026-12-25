/** ****************************************************************************
 *
 * \file	rules.c
 *
 * \brief	Prints the rules of the running mode for comparisons.
 *
 * \details	Not in the original. --rules-test prints as text what the game
 * 			calculates with: the time actions take, parts, opponents, bets,
 * 			models, ads, what buyers pay, and the top speed and driving
 * 			record of every model with every size of engine, transmission
 * 			and manifold. Mixed mode must print the same as PC mode
 * 			(docs/amiga.md, "A10"). The modes draw paints differently, so
 * 			what depends on random numbers sets the generator first.
 *
 * 			--drive-log prints both cars after each step of a race, to
 * 			compare the driving of the two modes in the same way.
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

#include "game/amiga.h"
#include "game/calendar.h"
#include "game/cars.h"
#include "game/driving.h"
#include "game/exe.h"
#include "game/game.h"
#include "game/garage.h"
#include "game/globals.h"
#include "game/hotdata.h"
#include "game/race.h"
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

#define RULES_SALES	   30	/**< Buyers of each car. */
#define RULES_WEARS	   5	/**< States of wear of each part for sale. */
#define RULES_WORN	   2333 /**< Wear from one of them to the next. */
#define RULES_AD_SPACE 200	/**< Characters of an ad to look for a price. */

#define RULES_MESSAGES 0x2c02 /**< DS: the PC's ad texts count from. */
#define RULES_FITS	   3	  /**< Makes in an entry of the PC's parts. */
#define RULES_HUNK	   57	  /**< Data hunk of the Amiga's parts. */
#define RULES_MAKES	   0x371a /**< In it: makes of the first part. */

/*
 * --drive-log. The other variables of a race have names in driving.h.
 */
#define RULES_HASH_START	 0x811c9dc5U /**< FNV-1a: its start value. */
#define RULES_HASH_PRIME	 0x01000193U /**< FNV-1a: its factor. */
#define RULES_RIVAL_VARS	 0x54d0		 /**< DS: opponent and bumps. */
#define RULES_LEFT_AHEAD	 0x70c0		 /**< DS: s16, edge 4 ahead. */
#define RULES_CRASHED		 0x72f2		 /**< DS: s16, 1 ran into it. */
#define RULES_POLICE_AT		 0x755a		 /**< DS: s16, where they wait. */
#define RULES_ROAD_VARS		 0x7d2e		 /**< DS: player on the road. */
#define RULES_PLAYER_X		 0x7d36		 /**< DS: s16, across the road. */
#define RULES_PLAYER_HEADING 0x7d3c		 /**< DS: s16, of the view. */
#define RULES_RIVAL_SPOT	 0x7d7c		 /**< DS: s16, where it shows. */
#define RULES_RIVAL_X		 0x7e90		 /**< DS: s16, across the road. */
#define RULES_POLICE		 0x7f88		 /**< DS: s16, 1..3 in a chase. */
#define RULES_WEAVE			 0x8648		 /**< DS: s16, may change side. */
#define RULES_CARS_NEAR		 0x8bc2		 /**< DS: s16, 1 beside. */
#define RULES_RIGHT_EDGE	 0x8bd0		 /**< DS: s16, at the player. */

/** Bytes of a driving record. */
#define RULES_RECORD \
	(DRIVING_GEAR_RECORDS + DRIVING_GEAR_COUNT * DRIVING_GEAR_SIZE)

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/** Bytes of the data segment. */
typedef struct rules__area_tag {
	uint16_t from; /**< First DS offset. */
	uint16_t size; /**< Number of bytes. */
} rules__Area;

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

static void rules__ads(void);

static void rules__partSales(void);

static void rules__carSales(
	uint16_t price
);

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

static void rules__seed(void);

static int rules__words(
	int				 length,
	const char *	 pName,
	const uint16_t * pOffsets,
	int				 count
);

static uint32_t rules__hash(void);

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

/** The first line of the times that rules_logTimes printed last. */
static char rules__times[RACE_LINE_1_SIZE];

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
	rules__seed();
	game_initNewGame();
	rules__clock();
	rules__parts();
	rules__opponents();
	rules__models();
	rules__ads();
	rules__partSales();

	for (int model = 0; model < STATE_MODEL_COUNT; model++) {
		rules__carSales(exe_readU16(
			(uint16_t)(STATE_MODELS + model * STATE_MODEL_SIZE)
		));
	}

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
 * \brief	Print the price in the ad of each model and the parts that fit.
 *
 * \details	The ad's text holds the price once more. Which parts fit comes
 * 			from the tables that the screens of the mode use: a bit per
 * 			entry of the parts table.
 *
 ******************************************************************************/
static void rules__ads(void) {
	for (int model = 0; model < STATE_MODEL_COUNT; model++) {
		uint16_t	 at = (uint16_t)(STATE_MODELS + model * STATE_MODEL_SIZE);
		uint8_t		 makes = *exe_data((uint16_t)(at + STATE_MODEL_FITTED));
		uint16_t	 name = exe_readU16((uint16_t)(at + STATE_MODEL_TEXT));
		uint32_t	 fits[2] = { 0, 0 };
		int			 lines = 0;
		const char * pText = amiga_looks()
			? hotdata_amigaAd(model, &lines)
			: exe_text((uint16_t)(RULES_MESSAGES + name));

		/* The strings of an ad follow each other. */
		const char * pDollar = memchr(pText, '$', RULES_AD_SPACE);
		int			 price = 0;

		while (pDollar && pDollar[1] >= '0' && pDollar[1] <= '9') {
			pDollar++;
			price = price * 10 + *pDollar - '0';
		}

		for (int part = 0; part < STATE_PARTS_COUNT; part++) {
			uint16_t entry = (uint16_t)(STATE_PARTS + part * 8);
			unsigned same;

			if (amiga_looks()) {
				same = hotdata_amigaMakeMask(model) &
					amiga_readU16(RULES_HUNK, RULES_MAKES + part * 14);
			} else {
				same = makes & *exe_data((uint16_t)(entry + RULES_FITS)) & 0xfU;
			}

			if (same) {
				fits[part / 32] |= (uint32_t)1 << (part % 32);
			}
		}

		int length = snprintf(
			rules__line,
			sizeof rules__line,
			"ad %d price %d fits %03lx%08lx",
			model,
			price,
			(unsigned long)fits[1],
			(unsigned long)fits[0]
		);

		rules__print(length, 0);
	}
}

/** ****************************************************************************
 *
 * \brief	Print what a buyer pays for each part, new and worn.
 *
 ******************************************************************************/
static void rules__partSales(void) {
	uint16_t record = cars_allocPart();

	for (int16_t part = 0; part < STATE_PARTS_COUNT; part++) {
		uint16_t entry = (uint16_t)(STATE_PARTS + part * 8);
		uint8_t	 kind = *exe_data((uint16_t)(entry + STATE_PARTS_KIND));

		for (int wear = 0; wear < RULES_WEARS; wear++) {
			cars_setPart(record, part, (int16_t)(kind & 7));
			exe_writeU16(
				(uint16_t)(record + STATE_PART_KIND),
				(uint16_t)(wear * RULES_WORN)
			);
			rules__seed();

			int length = snprintf(
				rules__line,
				sizeof rules__line,
				"part %d wear %d sells for %u",
				part,
				wear * RULES_WORN,
				(unsigned)garage_partPrice(record)
			);

			rules__print(length, 0);
		}
	}

	cars_freePart(record);
}

/** ****************************************************************************
 *
 * \brief	Print how buyers haggle over a car.
 *
 * \param	price			Price paid for the car.
 *
 * \details	For each of some buyers the most they pay, their two offers and
 * 			the highest price that the last offer still buys the car for.
 * 			The first line is the highest price they talk about at all,
 * 			and what the car fetches when it is sold to the tow truck.
 *
 ******************************************************************************/
static void rules__carSales(
	uint16_t price
) {
	uint16_t asked = price;

	while (!garage_saleTooHigh(price, (uint16_t)(asked + 1))) {
		asked++;
	}

	int length = snprintf(
		rules__line,
		sizeof rules__line,
		"car for %u highest price %u towed for %d",
		(unsigned)price,
		(unsigned)asked,
		race_salePrice((int16_t)price)
	);

	rules__print(length, 0);
	rules__seed();

	for (int sale = 0; sale < RULES_SALES; sale++) {
		uint16_t limit = garage_saleLimit(price);
		uint16_t first = garage_saleOffer(limit, 0);
		uint16_t second = garage_saleOffer(limit, 1);

		asked = second;

		while (!garage_saleRefused((uint16_t)(asked + 1), second)) {
			asked++;
		}

		length = snprintf(
			rules__line,
			sizeof rules__line,
			"car for %u limit %u offers %u %u sold up to %u",
			(unsigned)price,
			(unsigned)limit,
			(unsigned)first,
			(unsigned)second,
			(unsigned)asked
		);

		rules__print(length, 0);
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
 * \brief	Set the random generator to the same numbers in every mode.
 *
 ******************************************************************************/
static void rules__seed(void) {
	globals_randomSeed1 = RULES_SEED;
	globals_randomSeed2 = RULES_SEED;
	globals_randomSeed3 = RULES_SEED;
}

/** ****************************************************************************
 *
 * \brief	Print both cars after a step of a race (--drive-log).
 *
 * \details	The number of steps. The player's place, eighths, X, heading,
 * 			speed, revs, gear, range, wheel and flags, then the wear of the
 * 			engine, transmission and tires. The opponent's place, eighths, X,
 * 			speed, revs, gear and flags, where it shows, whether it is
 * 			beside or hit, and the police. The random generator, and a
 * 			checksum of all variables of a race.
 *
 ******************************************************************************/
void rules_logStep(void) {
	static const uint16_t player[] = {
		DRIVING_PLACE,
		DRIVING_PLAYER_SUB,
		RULES_PLAYER_X,
		RULES_PLAYER_HEADING,
		DRIVING_PLAYER + DRIVING_SPEED,
		DRIVING_PLAYER + DRIVING_REVS,
		DRIVING_PLAYER + DRIVING_GEAR,
		DRIVING_PLAYER + DRIVING_RANGE_INDEX,
		DRIVING_PLAYER + DRIVING_WHEEL,
		DRIVING_PLAYER + DRIVING_FLAGS,
	};
	static const uint16_t rival[] = {
		DRIVING_UNKNOWN_7E8A,
		DRIVING_UNKNOWN_7E8C,
		RULES_RIVAL_X,
		DRIVING_OPPONENT + DRIVING_SPEED,
		DRIVING_OPPONENT + DRIVING_REVS,
		DRIVING_OPPONENT + DRIVING_GEAR,
		DRIVING_OPPONENT + DRIVING_FLAGS,
		RULES_RIVAL_SPOT,
		RULES_CARS_NEAR,
		RULES_CRASHED,
		RULES_POLICE,
	};

	uint16_t car = exe_readU16(STATE_CAR);
	uint16_t engine = exe_readU16((uint16_t)(car + STATE_CAR_ENGINE));
	uint16_t gearbox = exe_readU16((uint16_t)(car + STATE_CAR_GEARBOX));
	uint16_t tires = exe_readU16((uint16_t)(car + STATE_CAR_TIRES));

	const uint16_t wear[] = {
		(uint16_t)(engine + STATE_PART_KIND),
		(uint16_t)(gearbox + STATE_PART_KIND),
		(uint16_t)(tires + STATE_PART_KIND),
	};

	int length = snprintf(
		rules__line,
		sizeof rules__line,
		"step %d",
		exe_readS16(DRIVING_PLAYER + DRIVING_TIME)
	);

	length = rules__words(
		length,
		" player",
		player,
		(int)(sizeof player / sizeof player[0])
	);
	length = rules__words(
		length,
		" wear",
		wear,
		(int)(sizeof wear / sizeof wear[0])
	);
	length = rules__words(
		length,
		" rival",
		rival,
		(int)(sizeof rival / sizeof rival[0])
	);

	(void)snprintf(
		rules__line + length,
		sizeof rules__line - (size_t)length,
		" random %d %d %d all %08lx",
		globals_randomSeed1,
		globals_randomSeed2,
		globals_randomSeed3,
		(unsigned long)rules__hash()
	);
	plat_print(rules__line);
}

/** ****************************************************************************
 *
 * \brief	Print the times of a race when they show (--drive-log).
 *
 * \details	Both lines, and the sum of the speeds (DS:0x82bc) that the
 * 			result has cleared for the next race. A race without times
 * 			prints nothing.
 *
 ******************************************************************************/
void rules_logTimes(void) {
	const char * pLine = exe_text(RACE_LINE_1);

	if (strncmp(rules__times, pLine, sizeof rules__times - 1) == 0) {
		return;
	}

	(void)snprintf(rules__times, sizeof rules__times, "%s", pLine);
	(void)snprintf(
		rules__line,
		sizeof rules__line,
		"times %s %s distance %lu",
		pLine,
		exe_text(RACE_LINE_2),
		(unsigned long)exe_readU32(DRIVING_DISTANCE)
	);
	plat_print(rules__line);
}

/** ****************************************************************************
 *
 * \brief	Add words of the data segment to rules__line.
 *
 * \param	length			Characters in the line so far.
 * \param	pName			Text before them.
 * \param	pOffsets		Their DS offsets.
 * \param	count			Number of words.
 *
 * \return	Characters in the line now.
 *
 ******************************************************************************/
static int rules__words(
	int				 length,
	const char *	 pName,
	const uint16_t * pOffsets,
	int				 count
) {
	const int size = (int)sizeof rules__line;

	length += snprintf(
		rules__line + length,
		(size_t)(size - length),
		"%s",
		pName
	);

	for (int index = 0; index < count && length + 8 < size; index++) {
		length += snprintf(
			rules__line + length,
			(size_t)(size - length),
			" %d",
			exe_readS16(pOffsets[index])
		);
	}

	return length;
}

/** ****************************************************************************
 *
 * \brief	Checksum of the variables of a race.
 *
 * \return	The FNV-1a hash of their bytes.
 *
 * \details	Both driving records and what driving.c and roadstate.c keep in
 * 			the data segment. Left out is what only the sounds use.
 *
 ******************************************************************************/
static uint32_t rules__hash(void) {
	static const rules__Area areas[] = {
		{ DRIVING_PLAYER,		  DRIVING_TIME + 2 },
		{ DRIVING_OPPONENT,		DRIVING_TIME + 2 },
		{ DRIVING_UNKNOWN_53E6, 2				  }, /* Recorded. */
		{ RULES_RIVAL_VARS,		12			   },
		{ DRIVING_LENGTH,		  0x12			   }, /* Rival's speeds. */
		{ RULES_LEFT_AHEAD,		2				  },
		{ RULES_CRASHED,		 2				   },
		{ RULES_POLICE_AT,	   2				 },
		{ RULES_ROAD_VARS,	   0x14				},
		{ RULES_RIVAL_SPOT,		10			   },
		{ DRIVING_UNKNOWN_7E8A, 8				  }, /* Rival's place. */
		{ RULES_POLICE,			2				  },
		{ DRIVING_DISTANCE,		4				  },
		{ RULES_WEAVE,		   2				 },
		{ RULES_CARS_NEAR,	   2				 },
		{ RULES_RIGHT_EDGE,		2				  },
	};
	uint32_t hash = RULES_HASH_START;

	for (size_t area = 0; area < sizeof areas / sizeof areas[0]; area++) {
		for (uint16_t at = 0; at < areas[area].size; at++) {
			hash ^= *exe_data((uint16_t)(areas[area].from + at));
			hash *= RULES_HASH_PRIME;
		}
	}

	return hash;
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
