/** ****************************************************************************
 *
 * \file	street.h
 *
 * \brief	The street: cars that drive by and opponents that stop.
 *
 ******************************************************************************/

#ifndef GAME_STREET_H_INCLUDED
#define GAME_STREET_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdint.h>

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define STREET_PLACE	  2		 /**< globals_place on the street. */
#define STREET_CAR_BOTTOM 0xa3	 /**< Row of the bottom of a car. */
#define STREET_HOME		  1		 /**< globals_place in the garage. */
#define STREET_ARRIVAL	  25	 /**< Percent: the event on arriving. */
#define STREET_END_WINNER 2		 /**< globals_endFlags: won the game. */
#define STREET_END_JAILED 4		 /**< globals_endFlags: sentenced. */
#define STREET_ROAD_NEXT  0x4976 /**< s16: the last race is a road race. */
#define STREET_NOBODY	  21	 /**< Index of the car without a driver. */
#define STREET_LISTED	  22	 /**< Records the list of opponents shows. */
#define STREET_AD_STATE	  11	 /**< s8: -1 gone, 1 met, else not met yet. */
#define STREET_AD_RACES	  12	 /**< s8: races against the player. */
#define STREET_AD_WINS	  13	 /**< s8: races the opponent won against us. */
#define STREET_MET		  1		 /**< STREET_AD_STATE: met. */

/*
 * Ticks until the next car: after arriving, after a car, and after the
 * list of opponents was closed without a choice.
 */
#define STREET_FIRST_WAIT 0x8c
#define STREET_NEXT_WAIT  0x118
#define STREET_SHORT_WAIT 5

/*
 * Events of the street screen (PC 0x25, Amiga 21).
 */
#define STREET_EVENT_HOME  1 /**< The road at the bottom: drive home. */
#define STREET_EVENT_CAR   2 /**< The opponent's car, or wait for one. */
#define STREET_EVENT_HOOD  3 /**< On the car: look under the hood. */
#define STREET_EVENT_LIST  4 /**< The man standing: list of opponents. */
#define STREET_EVENT_ORDER 5 /**< The ORDER sign: sets DS:0x6c88. */

/*
 * DS variables of the street.
 */
#define STREET_HERE		 0x7f86 /**< s16: an opponent's car stands. */
#define STREET_WAITRESS	 0x6c84 /**< s16: -1 off, 0 away, 1 here. */
#define STREET_CALLED	 0x6c88 /**< s16: 1 after the ORDER sign. */
#define STREET_SEEN		 0x51f0 /**< s16: cars that drove off. */
#define STREET_INDEX	 0x7f82 /**< s16: index of the opponent. */
#define STREET_RECORD	 0x7d84 /**< u16: DS offset of its record. */
#define STREET_MODEL	 0x7648 /**< s16: its car model. */
#define STREET_NO_DRIVER 0x7d40 /**< s16: the car has no driver. */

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

/*******************************************************************************
;
;	F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

int16_t street_rank(void);

int16_t street_strangerChance(void);

int16_t street_pickOpponent(
	int16_t strangerChance,
	int16_t all
);

void street_select(
	int16_t index
);

uint16_t street_hoodCar(void);

void street_trimWord(
	char * pText
);

void street_visit(void);

int16_t street_countRace(
	int16_t result
);

/* Amiga mode (street_amiga.c) */

void street_amigaVisit(void);

#endif // GAME_STREET_H_INCLUDED
