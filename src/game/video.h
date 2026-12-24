/** ****************************************************************************
 *
 * \file	video.h
 *
 * \brief	Video setup shared by game code.
 *
 ******************************************************************************/

#ifndef GAME_VIDEO_H_INCLUDED
#define GAME_VIDEO_H_INCLUDED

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

extern uint8_t video_gamePalette[16];

extern const uint8_t video_blackPalette[16];

extern const uint8_t video_creditsPalette[16];

extern const uint8_t video_questionPalette[16];

/* Amiga mode (video_amiga.c) */

extern int16_t video_amigaPaint;

extern int16_t video_amigaPointer;

extern uint8_t video_amigaStatusColors[2];

extern uint8_t video_amigaUiColor3;

/*******************************************************************************
;
;	F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

void video_setEgaPalette(
	const uint8_t * pTable
);

void video_setGamePalette(void);

void video_blankPalette(void);

void video_showPalette(void);

void video_setPaletteColor(
	int index,
	int standardColor
);

void video_setNewGameColors(void);

/* Amiga mode (video_amiga.c) */

void video_amigaInit(void);

void video_amigaSetColor(
	int16_t	 index,
	uint16_t color
);

void video_amigaSetSplitColor(
	int16_t	 index,
	uint16_t color
);

uint16_t video_amigaColor(
	int16_t index
);

uint16_t video_amigaPaletteColor(
	int16_t number,
	int16_t index
);

void video_amigaCycleColors(void);

void video_amigaSetCarPaint(
	int16_t paint
);

void video_amigaSetColor31(
	uint16_t color
);

void video_amigaResetColor31(void);

void video_amigaPaintColors6And7(
	int16_t paint
);

void video_amigaPaintColors8And9(
	int16_t paint
);

void video_amigaGreyColors8And9(void);

int16_t video_amigaDelayFrames(
	int16_t ticks
);

void video_amigaDelay(
	int16_t ticks
);

void video_amigaFadeToBlack(void);

void video_amigaFadePalette(
	int16_t from,
	int16_t to,
	int16_t delay
);

void video_amigaFadeIn(
	int16_t number
);

void video_amigaSetStatusColors(
	int16_t number
);

void video_amigaShowPalette(
	int16_t number
);

void video_amigaSetScreen(
	uint16_t flags
);

void video_amigaSetPointer(
	int16_t number
);

int16_t video_amigaNearestColor(
	uint16_t color
);

void video_amigaUiColors(
	int16_t entry
);

#endif // GAME_VIDEO_H_INCLUDED
