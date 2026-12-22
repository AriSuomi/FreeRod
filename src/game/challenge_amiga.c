/** ****************************************************************************
 *
 * \file	challenge_amiga.c
 *
 * \brief	Amiga mode: the kind of race and the bet on the street.
 *
 * \details	Port of PC_1000_9d6d (Amiga 43:0b94), the partner of
 *			challenge_meet. The bets and the opponent's decision are the
 *			PC's (challenge.c). Not ported yet: PC_1000_d031 (Amiga
 *			52:0334), which prepares and drives the race and wears the
 *			car.
 *
 ******************************************************************************/

/******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/challenge.h"

#include <stdint.h>

#include "game/amiga.h"
#include "game/drive.h"
#include "game/driving.h"
#include "game/exe.h"
#include "game/globals.h"
#include "game/random.h"
#include "game/screen.h"
#include "game/state.h"
#include "game/street.h"
#include "platform/platform.h"

/******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define CHALLENGE_AMIGA_HUNK	  57  /**< The data hunk. */
#define CHALLENGE_AMIGA_DRAG	  18  /**< Screen 0x12: bets, drag race. */
#define CHALLENGE_AMIGA_ROAD	  19  /**< Screen 0x13: bets, road race. */
#define CHALLENGE_AMIGA_KIND	  20  /**< Screen 0x14: drag or road race. */
#define CHALLENGE_AMIGA_WAIT	  110 /**< WaitEvent units (0x6e). */
#define CHALLENGE_AMIGA_PAGE	  2	  /**< Under the buttons. */

#define CHALLENGE_AMIGA_DRAG_TIME 600	/**< Game clock: a drag race. */
#define CHALLENGE_AMIGA_ROAD_TIME 0x41a /**< Game clock: a road race. */

/*
 * The rectangle SaveScreenRect(0x12) keeps, with the button frames.
 */
#define CHALLENGE_AMIGA_LEFT   36
#define CHALLENGE_AMIGA_TOP	   36
#define CHALLENGE_AMIGA_WIDTH  88
#define CHALLENGE_AMIGA_HEIGHT 68

/*
 * Messages (records at 57:0bec) and tables of their numbers.
 */
#define CHALLENGE_AMIGA_NO		0x4150 /**< u16[2][5]: refusals. */
#define CHALLENGE_AMIGA_YES		0x4164 /**< u16[2][3]: acceptances. */
#define CHALLENGE_AMIGA_AMATEUR 0x3a   /**< Rank 2; 3 to 5 follow. */
#define CHALLENGE_AMIGA_LAST	0x3e   /**< The King's drag race. */
#define CHALLENGE_AMIGA_PINK	0x3f   /**< The King's road race. */
#define CHALLENGE_AMIGA_GAS		0x40   /**< Not enough gas. */
#define CHALLENGE_AMIGA_BROKE	0x41   /**< Not enough money. */
#define CHALLENGE_AMIGA_CHICKEN 0x42   /**< No answer or Forget it. */

/******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static int16_t challenge__amigaKing(
	int16_t gas
);

static int16_t challenge__amigaAsk(
	int16_t gas
);

static int16_t challenge__amigaBegin(void);

static int challenge__amigaAnswer(
	uint32_t table,
	int16_t	 count,
	int16_t	 pick
);

static void challenge__amigaRestore(void);

/******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Meet the opponent on the street: offer a race and a bet.
 *
 * \param	noDriver		The King stands there (57:99da).
 *
 * \return	2 when a race follows (its kind in CHALLENGE_KIND, the bet in
 *			CHALLENGE_BET and CHALLENGE_STAKE), else 0.
 *
 * \details	Port of PC_1000_9d6d (Amiga 43:0b94). Same steps as on the
 *			PC; each question waits 110 units on its own. The resets of
 *			the temporary memory (PC_1f38_a07e) are left out.
 *
 ******************************************************************************/
int16_t challenge_amigaMeet(
	int16_t noDriver
) {
	uint16_t car = exe_readU16(STATE_CAR);
	int16_t	 gas = exe_readS16((uint16_t)(car + STATE_CAR_FUEL));

	if (noDriver != 0) {
		return challenge__amigaKing(gas);
	}
	if (gas < CHALLENGE_GAS_ANY) {
		screen_amigaMessage(CHALLENGE_AMIGA_GAS, 0);

		return 0;
	}

	plat_copyRect(
		0,
		CHALLENGE_AMIGA_PAGE,
		CHALLENGE_AMIGA_LEFT,
		CHALLENGE_AMIGA_TOP,
		CHALLENGE_AMIGA_WIDTH,
		CHALLENGE_AMIGA_HEIGHT
	);

	int16_t result = challenge__amigaAsk(gas);

	if (result == 0) {
		challenge__amigaRestore();
	}

	return result;
}

/** ****************************************************************************
 *
 * \brief	Hear what the King says.
 *
 * \param	gas				Gas of the car in use.
 *
 * \return	2 when he races, else 0.
 *
 * \details	Part of PC_1000_9d6d (Amiga 43:0b94). With street_rank 0 he
 *			offers the drag race, or the road race for pink slips after
 *			it was won (57:398c); else he names what is missing.
 *
 ******************************************************************************/
static int16_t challenge__amigaKing(
	int16_t gas
) {
	int16_t rank = street_rank();

	if (rank != 0) {
		if (rank >= 2 && rank <= 5) {
			screen_amigaMessage(CHALLENGE_AMIGA_AMATEUR + rank - 2, 0);
		}

		return 0;
	}

	if (exe_readS16(CHALLENGE_ROAD_NEXT) == 0) {
		if (gas < CHALLENGE_GAS_LAST) {
			screen_amigaMessage(CHALLENGE_AMIGA_GAS, 0);

			return 0;
		}
		exe_writeU16(CHALLENGE_KIND, CHALLENGE_DRAG);
		screen_amigaMessage(CHALLENGE_AMIGA_LAST, 0);
		exe_writeU16(CHALLENGE_BET, CHALLENGE_BET_NONE);
	} else {
		exe_writeU16(CHALLENGE_KIND, CHALLENGE_ROAD);
		screen_amigaMessage(CHALLENGE_AMIGA_PINK, 0);
		exe_writeU16(CHALLENGE_BET, CHALLENGE_BET_PINK);
	}
	exe_writeU16(CHALLENGE_STAKE, 0);

	return challenge__amigaBegin();
}

/** ****************************************************************************
 *
 * \brief	Ask for the kind of race and for a bet.
 *
 * \param	gas				Gas of the car in use.
 *
 * \return	2 when the opponent takes a bet, else 0.
 *
 * \details	Part of PC_1000_9d6d (Amiga 43:0b94). Screen 20 gives the
 *			kind, screen 18 or 19 the bet, drawn over it. The player has
 *			two tries; the same refusal never comes twice in a row. The
 *			caller restores the screen unless a bet was taken.
 *
 ******************************************************************************/
static int16_t challenge__amigaAsk(
	int16_t gas
) {
	screen_amigaButtons(CHALLENGE_AMIGA_KIND);

	int16_t event =
		screen_amigaWaitOnce(CHALLENGE_AMIGA_KIND, CHALLENGE_AMIGA_WAIT);

	if (event == CHALLENGE_ESCAPE || event == 0) {
		screen_amigaMessage(CHALLENGE_AMIGA_CHICKEN, 0);

		return 0;
	}

	/* The screen has no other events than 1 and 2. */
	int16_t kind = event == 2 ? CHALLENGE_ROAD : CHALLENGE_DRAG;
	int		screen =
		kind == CHALLENGE_ROAD ? CHALLENGE_AMIGA_ROAD : CHALLENGE_AMIGA_DRAG;

	exe_writeU16(CHALLENGE_KIND, (uint16_t)kind);
	if (kind == CHALLENGE_ROAD && gas < CHALLENGE_GAS_ROAD) {
		screen_amigaMessage(CHALLENGE_AMIGA_GAS, 0);

		return 0;
	}

	int16_t	 lastReply = -1;
	int16_t	 bet = CHALLENGE_BET_NONE;
	uint16_t stake = 0;

	screen_amigaButtons(screen);
	for (int tries = 0; tries < CHALLENGE_TRIES; tries++) {
		event = screen_amigaWaitOnce(screen, CHALLENGE_AMIGA_WAIT);
		exe_writeU16(CHALLENGE_EVENT, (uint16_t)event);
		if (event == CHALLENGE_ESCAPE || event == 0) {
			screen_amigaMessage(CHALLENGE_AMIGA_CHICKEN, 0);
			break;
		}
		challenge_betOf(event, &bet, &stake);

		if ((int32_t)exe_readU32(STATE_MONEY) < (int32_t)stake) {
			screen_amigaMessage(CHALLENGE_AMIGA_BROKE, 0);
			continue;
		}
		if (challenge_accepts(bet)) {
			exe_writeU16(CHALLENGE_BET, (uint16_t)bet);
			exe_writeU16(CHALLENGE_STAKE, stake);
			challenge__amigaRestore();
			screen_amigaMessage(
				challenge__amigaAnswer(
					CHALLENGE_AMIGA_YES,
					CHALLENGE_ACCEPTS,
					random_next(CHALLENGE_ACCEPTS)
				),
				0
			);

			return challenge__amigaBegin();
		}

		int16_t reply;

		do {
			reply = random_next(CHALLENGE_REPLIES);
		} while (reply == lastReply);

		screen_amigaMessage(
			challenge__amigaAnswer(
				CHALLENGE_AMIGA_NO, CHALLENGE_REPLIES, reply
			),
			0
		);
		lastReply = reply;
	}

	return 0;
}

/** ****************************************************************************
 *
 * \brief	Start the race the opponent took.
 *
 * \return	2.
 *
 * \details	The end of PC_1000_9d6d (Amiga 43:0b94, two copies) with
 *			PC_1000_d031 (52:0334): both cars are set to the start, the
 *			race is driven and the car wears. The game clock moves on by
 *			600 for a drag race or 0x41a for a road race. The police car
 *			replaces the driver's record 57:99ce during the race, but
 *			not the ad 57:99d2; the port has one record for both
 *			(DS:0x7d84) and puts it back.
 *
 ******************************************************************************/
static int16_t challenge__amigaBegin(void) {
	uint16_t adAt = exe_readU16(DRIVING_RIVAL_AD);

	driving_reset(DRIVING_PLAYER);
	driving_setupOpponent();
	challenge_callPolice();
	exe_writeU16(DRIVE_STATE, 0);
	*exe_data(DRIVE_RACING) = 1;
	(void)drive_amigaRun();
	exe_writeU16(DRIVING_RIVAL_AD, adAt);
	challenge_wearCar();
	globals_gameTime += exe_readS16(CHALLENGE_KIND) == CHALLENGE_DRAG
		? CHALLENGE_AMIGA_DRAG_TIME
		: CHALLENGE_AMIGA_ROAD_TIME;

	return 2;
}

/** ****************************************************************************
 *
 * \brief	The message the opponent answers a bet with.
 *
 * \param	table			CHALLENGE_AMIGA_NO or CHALLENGE_AMIGA_YES.
 * \param	count			Answers to each kind of race.
 * \param	pick			Which of them.
 *
 * \return	Message number.
 *
 * \details	Part of PC_1000_9d6d (Amiga 43:0b94).
 *
 ******************************************************************************/
static int challenge__amigaAnswer(
	uint32_t table,
	int16_t	 count,
	int16_t	 pick
) {
	int entry = exe_readS16(CHALLENGE_KIND) * count + pick;

	return amiga_readU16(CHALLENGE_AMIGA_HUNK, table + 2 * (uint32_t)entry);
}

/** ****************************************************************************
 *
 * \brief	Put back what the buttons cover.
 *
 * \details	RestoreRectToDisplay in PC_1000_9d6d (Amiga 43:0b94).
 *
 ******************************************************************************/
static void challenge__amigaRestore(void) {
	plat_copyRect(
		CHALLENGE_AMIGA_PAGE,
		0,
		CHALLENGE_AMIGA_LEFT,
		CHALLENGE_AMIGA_TOP,
		CHALLENGE_AMIGA_WIDTH,
		CHALLENGE_AMIGA_HEIGHT
	);
}
