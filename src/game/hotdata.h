/** ****************************************************************************
 *
 * \file	hotdata.h
 *
 * \brief	Loading of hot_data (game tables and texts) and hall_dat (the
 * 			hall of fame).
 *
 ******************************************************************************/

#ifndef GAME_HOTDATA_H_INCLUDED
#define GAME_HOTDATA_H_INCLUDED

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

#define HOTDATA_AMIGA_STICKER_COUNT 8  /**< Door stickers, numbered 1..8. */
#define HOTDATA_AMIGA_DRIVER_COUNT	22 /**< Opponents and the last car. */
#define HOTDATA_BET_WORDS			30 /**< Words of the three bet tables. */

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

bool hotdata_load(void);

bool hotdata_amigaLoadModels(void);

int16_t hotdata_betWord(
	int word
);

uint16_t hotdata_amigaMakeMask(
	int model
);

const char * hotdata_amigaAd(
	int	  model,
	int * pLines
);

const int16_t * hotdata_amigaSticker(
	int sticker
);

const char * hotdata_amigaStickerName(
	int sticker
);

const char * hotdata_amigaDriver(
	int	  index,
	int * pPicture
);

void hotdata_loadHallOfFame(void);

#endif // GAME_HOTDATA_H_INCLUDED
