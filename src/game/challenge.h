/** ****************************************************************************
 *
 * \file	challenge.h
 *
 * \brief	Meeting an opponent on the street: the kind of race and the bet.
 *
 ******************************************************************************/

#ifndef GAME_CHALLENGE_H_INCLUDED
#define GAME_CHALLENGE_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define CHALLENGE_ESCAPE  (-23) /**< event_wait: Esc. */
#define CHALLENGE_TRIES	  2		/**< Bets the player may offer. */
#define CHALLENGE_ANSWER  800	/**< Ticks the player has to answer. */
#define CHALLENGE_REPLIES 5		/**< Refusals of each kind of race. */
#define CHALLENGE_ACCEPTS 3		/**< Acceptances of each kind of race. */

/*
 * Gas the car in use needs (STATE_CAR_FUEL): for any race, for a road
 * race, and for the drag race the car without a driver offers.
 */
#define CHALLENGE_GAS_ANY  7
#define CHALLENGE_GAS_ROAD 0x11
#define CHALLENGE_GAS_LAST 0x16

/*
 * Kinds of race (DS:0x7ec0).
 */
#define CHALLENGE_DRAG 0 /**< Drag race. */
#define CHALLENGE_ROAD 1 /**< Road race. */

/*
 * Bets (DS:0x79a2): what the events of screens 0x12 and 0x13 offer.
 */
#define CHALLENGE_BET_NONE 0 /**< No money (event 1). */
#define CHALLENGE_BET_10   1 /**< $10 (event 2). */
#define CHALLENGE_BET_50   2 /**< $50 (event 3). */
#define CHALLENGE_BET_25   3 /**< $25 (event 7). */
#define CHALLENGE_BET_100  4 /**< $100 (event 8). */
#define CHALLENGE_BET_PINK 5 /**< Pink slips (event 9). */

/*
 * DS variables (kept in the data segment image, as the race and what
 * follows it read them).
 */
#define CHALLENGE_KIND		0x7ec0 /**< s16: kind of race. */
#define CHALLENGE_BET		0x79a2 /**< s16: the bet taken. */
#define CHALLENGE_STAKE		0x79a4 /**< u16: dollars bet. */
#define CHALLENGE_EVENT		0x8278 /**< s16: the last bet event. */
#define CHALLENGE_ROAD_NEXT 0x4976 /**< s16: the last race is a road race. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

extern bool challenge_testAccept;

/*******************************************************************************
;
;	F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

int16_t challenge_meet(
	int16_t noDriver
);

void challenge_betOf(
	int16_t	   event,
	int16_t *  pBet,
	uint16_t * pStake
);

bool challenge_accepts(
	int16_t bet
);

void challenge_callPolice(void);

void challenge_wearCar(void);

/* Amiga mode (challenge_amiga.c). */
int16_t challenge_amigaMeet(
	int16_t noDriver
);

#endif // GAME_CHALLENGE_H_INCLUDED
