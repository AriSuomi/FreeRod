/** ****************************************************************************
 *
 * \file	road_amiga.h
 *
 * \brief	Amiga mode: pictures of the road view.
 *
 ******************************************************************************/

#ifndef GAME_ROAD_AMIGA_H_INCLUDED
#define GAME_ROAD_AMIGA_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

#include "game/roaddraw.h"
#include "game/roadpic.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define ROAD_AMIGA_ROWS 100 /**< Rows of the view; the dashboard is below. */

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

extern bool road_amigaMirror;

/*******************************************************************************
;
;	F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

plat_ImageHandle road_amigaImage(
	int	 picture,
	bool masked
);

void road_amigaLoad(void);

void road_amigaUnload(void);

void road_amigaFill(
	int16_t fromColumn,
	int16_t toColumn,
	int16_t top,
	int16_t bottom,
	uint8_t color
);

void road_amigaBlit(
	const roadpic_Picture * pPicture,
	const roaddraw_Rect *	pRect
);

void road_amigaObject(
	int16_t column,
	int16_t row,
	int16_t distance,
	int16_t object
);

void road_amigaStrip(
	int16_t column,
	int16_t row,
	int16_t distance,
	int16_t anchor,
	bool	clipLeft,
	int16_t strip
);

int16_t road_amigaNearHeight(void);

void road_amigaFar(
	const roaddraw_Rect * pRect
);

void road_amigaNear(
	const roaddraw_Rect * pRect
);

void road_amigaMirrorBack(void);

void road_amigaMirrorFrame(void);

void road_amigaOverlays(void);

void road_amigaStartLights(void);

void road_amigaNewView(void);

void road_amigaShow(void);

#endif // GAME_ROAD_AMIGA_H_INCLUDED
