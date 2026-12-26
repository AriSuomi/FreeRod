/** ****************************************************************************
 *
 * \file	game.h
 *
 * \brief	The game's top level: start-up sequence and main loop.
 *
 ******************************************************************************/

#ifndef GAME_GAME_H_INCLUDED
#define GAME_GAME_H_INCLUDED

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

#define GAME_NEW			  (-1)	 /**< Next step: the new game screen. */
#define GAME_CANCELLED		  (-666) /**< Loading failed: start a new game. */

#define GAME_AMIGA_LAST_PAINT 13 /**< Amiga paint of ad record 21, the King. */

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

extern bool		game_skipOpening;
extern uint32_t game_testTime;

/*******************************************************************************
;
;	F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

int16_t game_start(void);

void game_run(void);

int16_t game_amigaRun(void);

void game_message(
	int16_t message
);

void game_drive(void);

void game_amigaDrive(void);

void game_makeAd(
	int16_t	  advert,
	int16_t * pModels
);

void game_initNewGame(void);

void game_initRecords(
	int16_t clearPlayer
);

#endif // GAME_GAME_H_INCLUDED
