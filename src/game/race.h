/** ****************************************************************************
 *
 * \file	race.h
 *
 * \brief	After a race on the street: the result, the money, the car.
 *
 ******************************************************************************/

#ifndef GAME_RACE_H_INCLUDED
#define GAME_RACE_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

/*
 * What race_result returns: how the player leaves the race.
 */
#define RACE_HOME	   1 /**< Drives home. */
#define RACE_TOWED	   2 /**< Goes home without driving (no car or broken). */
#define RACE_STREET	   3 /**< Back on the street. */
#define RACE_JAILED	   4 /**< Sentenced for debts. */

#define RACE_WON	   0x7676 /**< s16 DS offset: 1 when the player won. */

#define RACE_TEST_KING 0x200 /**< race_testFlags: a car without a driver. */

/*
 * The outcome of driving (DS:0x799c).
 */
#define RACE_FLAGS	 0x799c /**< u16: what went wrong; 0 if nothing. */
#define RACE_LOST	 0x01	/**< The opponent was first. */
#define RACE_ENGINE	 0x04	/**< The engine blew. */
#define RACE_TIRES	 0x08	/**< The tires blew. */
#define RACE_GEARBOX 0x10	/**< The transmission dropped. */
#define RACE_POLICE	 0x40	/**< Stopped by the police. */
#define RACE_JUMPED	 0x81	/**< The whole value: jumped the light. */

/*
 * Flag values that mean the car broke down (engine, transmission or both),
 * not a crash.
 */
#define RACE_BROKE_ENGINE  0x05
#define RACE_BROKE_GEARBOX 0x11
#define RACE_BROKE_BOTH	   0x15

/*
 * Other DS variables written by driving (or cleared here for it).
 */
#define RACE_WON_FLAGS	 0x7a9e	  /**< u16: bit 0, the player won. */
#define RACE_SPEED		 0x78e0	  /**< s16: speed (mph) at the end. */
#define RACE_TIRES_BLOWN 0x787c	  /**< u8: the tires blew (DS:0x78ea). */
#define RACE_TIME		 0x8bc4	  /**< float: seconds (Amiga: s16 tenths). */
#define RACE_AVERAGE	 0x7644	  /**< s16: average speed (mph). */
#define RACE_COVERED	 0x82c8	  /**< s16: percent of the distance. */
#define RACE_CLEARED_A	 0x53e6	  /**< s16: 1 once the times are known. */
#define RACE_CLEARED_B	 0x82be	  /**< Upper word of DRIVING_DISTANCE. */
#define RACE_CLEARED_C	 0x82bc	  /**< Lower word of DRIVING_DISTANCE. */
#define RACE_VIEW_SET	 0x7900	  /**< s16: unknown; if set ... */
#define RACE_VIEW		 0x7904	  /**< s16: ... this becomes 1. */
#define RACE_SIREN		 0x58dc	  /**< s16: set by FUN_1f38_7728. */
#define RACE_WHEEL		 0x82c2	  /**< s16: steering wheel's position. */
#define RACE_UNKNOWN_254 0x254	  /**< s16: 0: crash picture 1 row lower. */
#define RACE_SALE_FACTOR 0x6964	  /**< 8-byte real 0.4: sale factor. */
#define RACE_PART_USE	 2		  /**< Part record: word that grows with \
									 driving (STATE_PART_KIND). */
#define RACE_USE_MAX	   0x26ac /**< Most RACE_PART_USE keeps. */
#define RACE_CAR_WEAR_FROM 0x14	  /**< Car record: first wear byte. */
#define RACE_ENGINE_WEAR   0x16	  /**< Car record: engine wear bytes ... */
#define RACE_ENGINE_WEAR_N 10	  /**< ... 0x16..0x1f cleared. */

/*
 * The bet and the opponent (set by challenge.c and the street).
 */
#define RACE_KIND		0x7ec0 /**< s16: 0 drag race, 1 road race. */
#define RACE_BET		0x79a2 /**< s16: the bet taken. */
#define RACE_STAKE		0x79a4 /**< u16: dollars bet. */
#define RACE_BET_PINK	5	   /**< Bet: pink slips. */
#define RACE_NO_DRIVER	0x7d40 /**< s16: the car has no driver. */
#define RACE_AD			0x7d84 /**< u16: DS offset of the opponent's ad. */
#define RACE_AD_INDEX	0x7f82 /**< s16: index of the opponent's ad. */
#define RACE_MODEL		0x7648 /**< s16: the opponent's car model. */
#define RACE_MODEL_AT	0x7d7a /**< u16: DS offset of that model. */
#define RACE_AD_PAINT	10	   /**< Ad record: u8 paint. */
#define RACE_AD_STATE	11	   /**< Ad record: s8, -1 gone. */
#define RACE_AD_BODY	14	   /**< Ad record: u8, bits 0..2 body mods. */
#define RACE_AD_STICKER 15	   /**< Ad record: u8, bits 0..4 sticker. */
#define RACE_AD_NEW_CAR 16	   /**< Ad record: u8, got a new car. */
#define RACE_GONE		0xff   /**< RACE_AD_STATE: gone. */

/*
 * Gas a race uses.
 */
#define RACE_GAS_DRAG 5
#define RACE_GAS_ROAD 15

/*
 * Speeds (mph) at the end of a race.
 */
#define RACE_FINE_HIGH	 0x51 /**< From here the fine is RACE_FINE_3. */
#define RACE_FINE_MID	 0x33 /**< From here RACE_FINE_2, else _1. */
#define RACE_FINE_1		 20
#define RACE_FINE_2		 50
#define RACE_FINE_3		 75
#define RACE_SLOW_CRASH	 0x1f /**< Below: only a scratch. */
#define RACE_MID_CRASH	 0x3d /**< Below: RACE_FIX_SCREEN. */
#define RACE_BAD_CRASH	 0x5b /**< Below: RACE_PARTS_SCREEN; else junk. */
#define RACE_FAST_CRASH	 0x5a /**< Above: the crash is animated. */
#define RACE_FIX_RANGE	 0x14 /**< Random part of the cost to fix. */
#define RACE_PARTS_RANGE 0x28 /**< Random part of the cost of parts. */
#define RACE_TOW_BASE	 100  /**< Fixed part of both. */
#define RACE_JUNK_BASE	 0x13 /**< Junk value: body value / 10 + this. */

/*
 * The times of a race (also used by race_amiga.c).
 */
#define RACE_TIMES_SCREEN 0x21	 /**< The screen showing them. */
#define RACE_LINE_1		  0x2b3f /**< char[51]: first line of the times. */
#define RACE_LINE_1_SIZE  0x33	 /**< Its size. */
#define RACE_LINE_2		  0x2b72 /**< char[144]: second line. */
#define RACE_LINE_2_SIZE  0x90	 /**< Its size. */

/** Value of race_testFlags when no outcome was given. */
#define RACE_NO_TEST (-1)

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

extern int32_t race_testFlags;
extern int16_t race_testSpeed;

/*******************************************************************************
;
;	F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

bool race_testOutcome(void);

int16_t race_result(void);

void race_limitWear(void);

int32_t race_tenths(void);

void race_takeCar(void);

int16_t race_salePrice(
	int16_t price
);

int16_t race_newTires(void);

void race_dropEngine(void);

void race_dropGearbox(void);

/* Amiga mode (race_amiga.c) */

int16_t race_amigaResult(void);

void race_amigaAmount(
	const char * pText,
	int			 amount,
	char *		 pBuffer,
	size_t		 size
);

void race_amigaShowTimes(void);

int16_t race_amigaSalePrice(
	int16_t price
);

#endif // GAME_RACE_H_INCLUDED
