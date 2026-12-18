/** ****************************************************************************
 *
 * \file	driving_amiga.c
 *
 * \brief	Amiga mode: the driving record and the numbers of a race in
 * 			integer arithmetic.
 *
 * \details	The Amiga partners of the PC functions in driving.c that
 * 			compute with the 8087 (docs/amiga.md, A3b). The driving
 * 			records have the PC layout up to +0xc2 on both (the Amiga's
 * 			are 0xc8 bytes, the PC's 0x102), so they are written by the
 * 			PC names. Tables are read from the Amiga data hunk 57 (A4 is
 * 			hunk 57 + 0x8000); the Amiga variables are named by their PC
 * 			partners.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/driving.h"

#include "game/amiga.h"
#include "game/cars.h"
#include "game/exe.h"
#include "game/random.h"
#include "game/state.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define DRIVING_AMIGA_HUNK		  57	 /**< The data hunk (A4 - 0x8000). */
#define DRIVING_AMIGA_GEAR_SHARES 0x4548 /**< A4-0x3ab8: % of top speed. */
#define DRIVING_AMIGA_PULLS		  0x4570 /**< A4-0x3a90: engine, gear. */
#define DRIVING_AMIGA_ENGINE_REVS 0x458e /**< A4-0x3a72: 2 by engine. */
#define DRIVING_AMIGA_TOP_REVS	  0x45c6 /**< A4-0x3a3a: by engine. */
#define DRIVING_AMIGA_GEARS		  0x45cc /**< A4-0x3a34: by transmission. */
#define DRIVING_AMIGA_GRIP		  0x45d4 /**< A4-0x3a2c: by tires. */
#define DRIVING_AMIGA_TIRE_TABLE  0x4638 /**< A4-0x39c8: tires, wear. */
#define DRIVING_AMIGA_ROW		  10	 /**< Bytes of a row of the tables. */
#define DRIVING_AMIGA_REVS_SCALE  570000 /**< 5700 revs * 100 percent. */
#define DRIVING_AMIGA_NO_GEAR	  20	 /**< Share * speed taken for 0. */
#define DRIVING_AMIGA_LAST_GEAR	  4		 /**< Gear record read at the end. */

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

static int16_t driving__amigaWord(
	uint32_t offset
);

static void driving__amigaSetGear(
	uint16_t		   drivingAt,
	const cars_Parts * pParts,
	int32_t			   factor,
	int32_t			   speed,
	int16_t			   gear
);

static void driving__amigaWrite(
	uint16_t offset,
	int16_t	 value
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Make the driving record of a car from its parts.
 *
 * \param	model			-1 for the car in use; otherwise a model, as it
 * 							comes.
 * \param	drivingAt		DS offset of the driving record.
 *
 * \details	Port of MakeDrivingRecord (Amiga 49:0200) and of
 * 			MakeModelDrivingRecord (49:0492), which makes up a car record
 * 			for a model and calls it; partners of FUN_1000_dcbe and
 * 			FUN_1000_e0e2 (driving_prepare). The factor comes from
 * 			HUNK_49 (cars_amigaFactor), the speed is factor * 13 / 10
 * 			(at most 130). Then the 5 gear records, the automatic with
 * 			the first transmission (shifting at the upper revs of the
 * 			engine, read from gear record 4 as the original does), the
 * 			top revs by engine (57:0x45c6), the grip (130 - weight class)
 * 			* 5 / 50 in whole numbers plus the tires' (57:0x45d4; the PC
 * 			rounds the sum), the number of gears (57:0x45cc) and gear 1.
 *
 ******************************************************************************/
void driving_amigaPrepare(
	int16_t	 model,
	uint16_t drivingAt
) {
	cars_Parts parts;

	cars_amigaReadParts(model, &parts);

	int32_t factor = cars_amigaFactor(&parts);
	int32_t speed = cars_amigaSpeed(factor);

	for (int16_t gear = 0; gear < DRIVING_GEAR_COUNT; gear++) {
		driving__amigaSetGear(drivingAt, &parts, factor, speed, gear);
	}

	int16_t automatic = parts.gearbox == 0 ? 1 : 0;

	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_SHIFTING), automatic);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_AUTOMATIC), automatic);

	if (automatic != 0) {
		int		 lastGear = DRIVING_AMIGA_LAST_GEAR * DRIVING_GEAR_SIZE;
		int		 secondTo = DRIVING_RANGE_SIZE + DRIVING_RANGE_TO;
		uint16_t shiftAt =
			(uint16_t)(drivingAt + DRIVING_GEAR_RECORDS + lastGear + secondTo);

		driving__amigaWrite((uint16_t)(drivingAt + DRIVING_UNKNOWN_28), -1);
		driving__amigaWrite((uint16_t)(drivingAt + DRIVING_UNKNOWN_26), -1);
		driving__amigaWrite(
			(uint16_t)(drivingAt + DRIVING_SHIFT_REVS),
			exe_readS16(shiftAt)
		);
	}

	driving__amigaWrite(
		(uint16_t)(drivingAt + DRIVING_TOP_REVS),
		driving__amigaWord(DRIVING_AMIGA_TOP_REVS + parts.engine * 2)
	);

	int16_t heavier = (int16_t)(DRIVING_HEAVIEST - parts.weightClass);
	int16_t grip = (int16_t)((int16_t)(heavier * 5) / 50);

	grip = (int16_t)(grip +
					 driving__amigaWord(DRIVING_AMIGA_GRIP + parts.tires * 2));
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_GRIP), grip);
	driving__amigaWrite(
		(uint16_t)(drivingAt + DRIVING_GEARS),
		driving__amigaWord(DRIVING_AMIGA_GEARS + parts.gearbox * 2)
	);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_GEAR_CHANGED), 1);
}

/** ****************************************************************************
 *
 * \brief	Set a car and the variables of driving to the start of a drive.
 *
 * \param	drivingAt		DS offset of the driving record.
 *
 * \details	Port of ResetDriving (Amiga 52:00b4), the partner of
 * 			FUN_1000_cdaf (driving_reset). The same steps as the PC's,
 * 			except: the Amiga has no cursor to put aside; at the start it
 * 			clears the byte A4+0x4c9c (input, PC partner unknown: left
 * 			out); it leaves DS:0x54d0 alone; the opponent's 0.7 and 0.8
 * 			of its top speed are whole numbers (speed * 7000 / 10000,
 * 			speed * 8000 / 10000, rounded down; the PC rounds); DS:0x6cae
 * 			is always 16. The Amiga clears a word (A4+0x199a) and a long
 * 			(A4-0x39cc) and sets A4+0x4c9e to -1 where the PC clears
 * 			DS:0x5d6, 0x5d8, 0x5da and sets DS:0x8630 to -1: taken as the
 * 			same variables (not confirmed).
 *
 ******************************************************************************/
void driving_amigaReset(
	uint16_t drivingAt
) {
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_WHEEL), 0);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_STEERING), 0);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_RANGE_INDEX), 0);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_GEAR), 0);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_SPEED), 0);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_TIME), 0);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_END_TIME), 0);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_FLAGS), 0);

	uint16_t firstAt = (uint16_t)(drivingAt + DRIVING_GEAR_RECORDS);

	if (exe_readS16((uint16_t)(drivingAt + DRIVING_AUTOMATIC)) != 0) {
		/*
		 * The third gear record: its second range ends and its third
		 * starts at the top revs.
		 */
		uint16_t thirdAt = (uint16_t)(firstAt + 2 * DRIVING_GEAR_SIZE);
		uint16_t secondRange = (uint16_t)(thirdAt + DRIVING_RANGE_SIZE);
		uint16_t thirdRange = (uint16_t)(secondRange + DRIVING_RANGE_SIZE);
		uint16_t topRevsAt = (uint16_t)(drivingAt + DRIVING_TOP_REVS);
		int16_t	 topRevs = exe_readS16(topRevsAt);

		driving__amigaWrite(
			(uint16_t)(thirdRange + DRIVING_RANGE_FROM),
			topRevs
		);
		driving__amigaWrite(
			(uint16_t)(secondRange + DRIVING_RANGE_TO),
			topRevs
		);
		driving__amigaWrite((uint16_t)(drivingAt + DRIVING_SHIFTING), 1);
	}

	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_UNKNOWN_26), -1);
	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_UNKNOWN_28), -1);
	driving__amigaWrite(
		(uint16_t)(drivingAt + DRIVING_REVS),
		DRIVING_IDLE_REVS
	);
	driving__amigaWrite(
		(uint16_t)(drivingAt + DRIVING_REVS_PER_MPH),
		exe_readS16((uint16_t)(drivingAt + DRIVING_UNKNOWN_2A))
	);

	for (int16_t word = 0; word < DRIVING_RANGE_SIZE; word += 2) {
		driving__amigaWrite(
			(uint16_t)(drivingAt + DRIVING_RANGE + word),
			exe_readS16((uint16_t)(firstAt + word))
		);
	}

	driving__amigaWrite(DRIVING_UNKNOWN_5D6, 0);
	driving__amigaWrite(DRIVING_UNKNOWN_5D8, 0);
	driving__amigaWrite(DRIVING_UNKNOWN_5DA, 0);
	driving__amigaWrite(DRIVING_UNKNOWN_8630, -1);

	int16_t length =
		exe_readS16(DRIVING_KIND) == 0 ? DRIVING_DRAG_END : DRIVING_ROAD_END;

	driving__amigaWrite(DRIVING_LENGTH, length);

	uint16_t car = exe_readU16(STATE_CAR);
	uint16_t tires = exe_readU16((uint16_t)(car + STATE_CAR_TIRES));
	int16_t	 wear = exe_readS16((uint16_t)(tires + STATE_PART_KIND));
	int16_t	 part = exe_readS16((uint16_t)(tires + STATE_PART_VALUE));
	uint16_t partAt = (uint16_t)(STATE_PARTS + part * 8);
	int8_t	 kind = (int8_t)*exe_data((uint16_t)(partAt + STATE_PARTS_SUBTYPE));
	int16_t	 column = (int16_t)(wear / DRIVING_WEAR_STEP);
	int16_t	 blowoutAt = 0;

	driving__amigaWrite(
		(uint16_t)(drivingAt + DRIVING_TIRE_WEAR),
		driving__amigaWord(
			DRIVING_AMIGA_TIRE_TABLE + kind * DRIVING_AMIGA_ROW + column * 2
		)
	);

	if (wear >= DRIVING_WEAR_RISKY &&
		wear + random_next(DRIVING_WEAR_RANGE) > DRIVING_WEAR_BLOWN) {
		int16_t half = (int16_t)((length - DRIVING_START) >> 1);
		int16_t extra = random_next((int16_t)(half >> 1));

		blowoutAt = (int16_t)(half + extra + DRIVING_START);
	}

	driving__amigaWrite((uint16_t)(drivingAt + DRIVING_BLOWOUT_AT), blowoutAt);
	*exe_data(DRIVING_TIRES_BLOWN) = 0;

	int16_t topSpeed = cars_amigaMaxSpeed(exe_readS16(DRIVING_RIVAL_MODEL));

	driving__amigaWrite(DRIVING_RIVAL_SPEED, topSpeed);
	driving__amigaWrite(
		DRIVING_RIVAL_CRUISE,
		(int16_t)amiga_div32(amiga_mul32(topSpeed, 7000), 10000)
	);
	driving__amigaWrite(
		DRIVING_RIVAL_FAST,
		(int16_t)amiga_div32(amiga_mul32(topSpeed, 8000), 10000)
	);
	driving__amigaWrite(DRIVING_UNKNOWN_6CAE, 16);
	driving__amigaWrite(DRIVING_UNKNOWN_53E6, 0);
	driving__amigaWrite(DRIVING_UNKNOWN_54D2, 0);
}

/** ****************************************************************************
 *
 * \brief	Record the numbers of a race once a car reaches the finish.
 *
 * \details	Port of PC_1000_c407 (Amiga 52:0000), the partner of
 * 			FUN_1000_c407 (driving.c). Once per race (DS:0x53e6): whether
 * 			the player is ahead, the average speed (distance / time, as
 * 			on the PC) and the part of the distance covered, (place -
 * 			200) * 100 / (opponent's place - 200), at most 99 (rounded
 * 			down; the PC rounds). The time is a word in tenths of a
 * 			second, time * 10 / 6 (the race clock counts 6 a second:
 * 			every 6th vertical blank, see WaitEvent), stored at
 * 			DS:0x8bc4 where the PC keeps a float of seconds; only the
 * 			Amiga race times (race_amigaShowTimes) read it in this mode.
 * 			Both divisions trap on the Amiga for 0: the port gives an
 * 			average speed of 0 and 99 % covered, as the PC port does.
 *
 ******************************************************************************/
void driving_amigaFinish(void) {
	if (exe_readS16(DRIVING_UNKNOWN_53E6) != 0) {
		return;
	}

	int16_t playerPlace = exe_readS16(DRIVING_PLACE);
	int16_t oppPlace = exe_readS16(DRIVING_UNKNOWN_7E8A);
	int16_t lead = (int16_t)(exe_readS16(DRIVING_UNKNOWN_7E8C) -
							 exe_readS16(DRIVING_PLAYER_SUB));

	lead = (int16_t)(lead + (int16_t)((oppPlace - playerPlace) * 8));
	driving__amigaWrite(DRIVING_PLAYER_AHEAD, lead <= 0 ? 1 : 0);

	int16_t playerTime = exe_readS16(DRIVING_PLAYER + DRIVING_TIME);
	int16_t average = 0;

	if (playerTime != 0) {
		average = (int16_t)amiga_div32(
			(int32_t)exe_readU32(DRIVING_DISTANCE),
			playerTime
		);
	}

	driving__amigaWrite(DRIVING_AVERAGE_SPEED, average);
	driving__amigaWrite(
		DRIVING_RACE_TIME,
		(int16_t)((int16_t)(playerTime * 10) / 6)
	);

	int16_t playerDistance = (int16_t)(playerPlace - DRIVING_START);
	int16_t oppDistance = (int16_t)(oppPlace - DRIVING_START);
	int16_t covered = 99;

	if (oppDistance != 0) {
		int16_t share = (int16_t)amiga_div32(
			amiga_mul32(playerDistance, 100),
			oppDistance
		);

		if (share < 99) {
			covered = share;
		}
	}

	driving__amigaWrite(DRIVING_COVERED, covered);
	driving__amigaWrite(DRIVING_UNKNOWN_53E6, 1);
}

/** ****************************************************************************
 *
 * \brief	The speeds of the police car that takes over a race.
 *
 * \details	Part of PC_1000_d992 (Amiga 52:0d86, from 52:0df2), the
 * 			partner of FUN_1000_d992 (driving__spawnPolice): its top
 * 			speed (model 0x19), then 0.6 and 0.8 of it as speed * 6000 /
 * 			10000 and speed * 8000 / 10000. Unlike ResetDriving, the
 * 			Amiga multiplies in a word here (muls.w, then ext.l): the
 * 			products above 32767 wrap, so a fast police car gets small
 * 			or negative speeds. Kept as the original does it (not
 * 			checked in an emulator).
 *
 ******************************************************************************/
void driving_amigaPoliceSpeeds(void) {
	int16_t topSpeed = cars_amigaMaxSpeed(DRIVING_POLICE_MODEL);

	driving__amigaWrite(DRIVING_RIVAL_SPEED, topSpeed);
	driving__amigaWrite(
		DRIVING_RIVAL_CRUISE,
		(int16_t)amiga_div32((int16_t)(topSpeed * 6000), 10000)
	);
	driving__amigaWrite(
		DRIVING_RIVAL_FAST,
		(int16_t)amiga_div32((int16_t)(topSpeed * 8000), 10000)
	);
}

/** ****************************************************************************
 *
 * \brief	A signed word of the Amiga data hunk.
 *
 * \param	offset			Offset in hunk 57.
 *
 * \return	The word.
 *
 ******************************************************************************/
static int16_t driving__amigaWord(
	uint32_t offset
) {
	return (int16_t)amiga_readU16(DRIVING_AMIGA_HUNK, offset);
}

/** ****************************************************************************
 *
 * \brief	Fill a gear record of a driving record.
 *
 * \param	drivingAt		DS offset of the driving record.
 * \param	pParts			The car.
 * \param	factor			How good its parts are, in percent.
 * \param	speed			Its top speed.
 * \param	gear			Gear record, 0..4.
 *
 * \details	The loop of MakeDrivingRecord (Amiga 49:029a). The gear's
 * 			share of the top speed (57:0x4548, percent) times the speed,
 * 			20 when 0, gives the revs per mph 570000 / product (+0x34;
 * 			the PC divides 5700 by the speed in the gear). The ranges as
 * 			on the PC (engine revs 57:0x458e). The pull is factor * the
 * 			engine's pull for the gear (57:0x4570) / 100; the ranges get
 * 			pull / 5 (whole in record 0; in record 1 doubled, with tires
 * 			2 tripled), pull and pull / 10 (whole in record 0), and as
 * 			second value pull / (5 - gear) (whole in record 0).
 *
 ******************************************************************************/
static void driving__amigaSetGear(
	uint16_t		   drivingAt,
	const cars_Parts * pParts,
	int32_t			   factor,
	int32_t			   speed,
	int16_t			   gear
) {
	uint32_t shareAt = DRIVING_AMIGA_GEAR_SHARES +
		(uint32_t)(pParts->gearbox * DRIVING_AMIGA_ROW + gear * 2);
	uint32_t pullAt = DRIVING_AMIGA_PULLS +
		(uint32_t)(pParts->engine * DRIVING_AMIGA_ROW + gear * 2);
	uint32_t revsAt =
		DRIVING_AMIGA_ENGINE_REVS + (uint32_t)(pParts->engine * 4);
	uint16_t gearAt = (uint16_t)(drivingAt + DRIVING_GEAR_RECORDS +
								 gear * DRIVING_GEAR_SIZE);
	int16_t	 lowRevs = driving__amigaWord(revsAt);
	int16_t	 highRevs = driving__amigaWord(revsAt + 2);
	int32_t	 product = amiga_mul32(driving__amigaWord(shareAt), speed);

	if (product == 0) {
		product = DRIVING_AMIGA_NO_GEAR;
	}

	driving__amigaWrite(
		(uint16_t)(drivingAt + DRIVING_GEAR_REVS + gear * 2),
		(int16_t)amiga_div32(DRIVING_AMIGA_REVS_SCALE, product)
	);

	uint16_t firstAt = gearAt;
	uint16_t secondAt = (uint16_t)(gearAt + DRIVING_RANGE_SIZE);
	uint16_t thirdAt = (uint16_t)(secondAt + DRIVING_RANGE_SIZE);

	driving__amigaWrite((uint16_t)(firstAt + DRIVING_RANGE_FROM), 0);
	driving__amigaWrite((uint16_t)(firstAt + DRIVING_RANGE_TO), lowRevs);
	driving__amigaWrite((uint16_t)(secondAt + DRIVING_RANGE_FROM), lowRevs);
	driving__amigaWrite((uint16_t)(secondAt + DRIVING_RANGE_TO), highRevs);
	driving__amigaWrite((uint16_t)(thirdAt + DRIVING_RANGE_FROM), highRevs);
	driving__amigaWrite(
		(uint16_t)(thirdAt + DRIVING_RANGE_TO),
		DRIVING_LAST_REVS
	);

	int32_t pullTimes = amiga_mul32(factor, driving__amigaWord(pullAt));
	int16_t pull = (int16_t)amiga_div32(pullTimes, 100);
	int16_t lowPull = (int16_t)(pull / (gear != 0 ? 5 : 1));
	int16_t tripled = 1;
	int16_t doubled = 1;

	if (gear == DRIVING_SECOND_GEAR) {
		if (pParts->tires == DRIVING_WIDE_TIRES) {
			tripled = 3;
		} else {
			doubled = 2;
		}
	}

	lowPull = (int16_t)(lowPull * tripled);
	lowPull = (int16_t)(lowPull * doubled);
	driving__amigaWrite((uint16_t)(firstAt + DRIVING_RANGE_PULL), lowPull);
	driving__amigaWrite((uint16_t)(secondAt + DRIVING_RANGE_PULL), pull);
	driving__amigaWrite(
		(uint16_t)(thirdAt + DRIVING_RANGE_PULL),
		(int16_t)(pull / (gear != 0 ? 10 : 1))
	);

	int16_t second = gear != 0 ? (int16_t)(pull / (5 - gear)) : pull;

	for (int16_t range = 0; range < DRIVING_RANGE_COUNT; range++) {
		uint16_t rangeAt = (uint16_t)(gearAt + range * DRIVING_RANGE_SIZE);

		driving__amigaWrite((uint16_t)(rangeAt + DRIVING_RANGE_PULL2), second);
	}
}

/** ****************************************************************************
 *
 * \brief	Store a word in the data segment image.
 *
 * \param	offset			DS offset.
 * \param	value			The word.
 *
 ******************************************************************************/
static void driving__amigaWrite(
	uint16_t offset,
	int16_t	 value
) {
	exe_writeU16(offset, (uint16_t)value);
}
