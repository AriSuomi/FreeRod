/** ****************************************************************************
 *
 * \file	fame.h
 *
 * \brief	The end of a game: the summer is over, the hall of fame and the
 * 			dialog that follows.
 *
 ******************************************************************************/

#ifndef GAME_FAME_H_INCLUDED
#define GAME_FAME_H_INCLUDED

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

#define FAME_END_SUMMER	 0x01 /**< globals_endFlags: the summer is over. */
#define FAME_END_WON	 0x02 /**< globals_endFlags: enters the hall. */
#define FAME_END_QUIT	 4	  /**< fame_endDialog: end the program. */

#define FAME_SCORE		 0x10 /**< Offset of the score text in an entry. */
#define FAME_NAME_LENGTH 15	  /**< Characters of a name at most. */
#define FAME_NAME_LEFT	 0x2e /**< Column of the names. */
#define FAME_HOURS_LEFT	 0xbf /**< Column of "hr". */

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

void fame_summerOver(void);

void fame_show(
	int16_t won
);

int16_t fame_endDialog(void);

int16_t fame_enter(void);

int16_t fame_count(void);

uint8_t * fame_entry(
	int16_t index
);

int16_t fame_scoreLeft(
	const char * pScore
);

void fame_save(void);

/* Amiga mode (fame_amiga.c) */

void fame_amigaSummerOver(void);

void fame_amigaShow(
	bool won
);

int16_t fame_amigaDialog(void);

#endif // GAME_FAME_H_INCLUDED
