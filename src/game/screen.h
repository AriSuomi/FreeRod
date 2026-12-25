/** ****************************************************************************
 *
 * \file	screen.h
 *
 * \brief	Drawing on the game's two surfaces: resources, filled
 * 			rectangles and the wipe between them.
 *
 * \details	The game draws on a work surface (globals_workSurface) and
 * 			shows the display surface (globals_displaySurface). While
 * 			globals_drawThrough is set, every drawing is also copied to the
 * 			display surface. In the port the surfaces are platform pages:
 * 			the display is page 0, which is shown.
 *
 ******************************************************************************/

#ifndef GAME_SCREEN_H_INCLUDED
#define GAME_SCREEN_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define SCREEN_SCENE_PAGE 7 /**< Scene behind moving sprites. */
#define SCREEN_BAY_PAGE	  8 /**< Engine bay built off-screen (DS:0x8232). */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

typedef enum {
	SCREEN_AMIGA_SPARES,
	SCREEN_AMIGA_FIT,
	SCREEN_AMIGA_CARS
} screen_AmigaList;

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

void screen_initSurfaces(void);

plat_ImageHandle screen_resourceImage(
	int index
);

void screen_drawResource(
	int16_t gameId,
	int16_t clearColor
);

int16_t screen_byteColumn(
	int16_t column
);

void screen_drawResourceAt(
	int16_t gameId,
	int16_t left,
	int16_t top,
	int16_t clearColor
);

void screen_fillRect(
	int16_t left,
	int16_t top,
	int16_t width,
	int16_t height,
	uint8_t color
);

void screen_freeResource(
	int16_t gameId
);

void screen_wipe(
	int destination,
	int source
);

void screen_copyToDisplay(
	int16_t left,
	int16_t top,
	int16_t right,
	int16_t bottom
);

void screen_fill(
	int		surface,
	int16_t left,
	int16_t top,
	int16_t width,
	int16_t height
);

void screen_line(
	int		surface,
	int16_t fromLeft,
	int16_t fromTop,
	int16_t toLeft,
	int16_t toTop,
	uint8_t color
);

void screen_verticalLine(
	int		surface,
	int16_t left,
	int16_t top,
	int16_t height
);

void screen_horizontalLine(
	int		surface,
	int16_t left,
	int16_t top,
	int16_t width
);

void screen_frame(
	int		surface,
	int16_t left,
	int16_t top,
	int16_t width,
	int16_t height
);

void screen_box(
	int		surface,
	int16_t left,
	int16_t top,
	int16_t width,
	int16_t height
);

void screen_drawText(
	int16_t		 left,
	int16_t		 top,
	const char * pText
);

void screen_recolor(
	int		surface,
	uint8_t fromColor,
	uint8_t toColor,
	int16_t left,
	int16_t top,
	int16_t right,
	int16_t bottom
);

void screen_drawSprite(
	int		surface,
	int16_t gameId,
	int16_t left,
	int16_t top
);

int screen_saveRect(
	int16_t left,
	int16_t top,
	int16_t width,
	int16_t height
);

void screen_restoreRect(
	int	 handle,
	bool toDisplay
);

void screen_dropRect(
	int handle
);

int16_t screen_surfaceHeight(
	int surface
);

void screen_resetSaved(void);

void screen_putBackRect(
	int handle
);

int screen_savedPage(
	int handle
);

void screen_drawSpritePart(
	int		surface,
	int16_t gameId,
	int16_t sourceLeft,
	int16_t sourceTop,
	int16_t width,
	int16_t height,
	int16_t left,
	int16_t top,
	bool	opaque
);

void screen_drawSpritePartExact(
	int		surface,
	int16_t gameId,
	int16_t sourceLeft,
	int16_t sourceTop,
	int16_t width,
	int16_t height,
	int16_t left,
	int16_t top,
	bool	opaque
);

void screen_waitRetraces(
	int16_t count
);

void screen_slide(
	int16_t gameId,
	int16_t sourceLeft,
	int16_t width,
	int16_t height,
	int16_t left,
	int16_t fromRow,
	int16_t toRow,
	int16_t stripTop,
	int16_t stripBottom
);

void screen_setSlideOverlay(
	int16_t gameId,
	int16_t left,
	int16_t top
);

void screen_slideAt(
	int16_t gameId,
	int16_t sourceLeft,
	int16_t width,
	int16_t height,
	int16_t left,
	int16_t fromRow,
	int16_t toRow,
	int16_t stripTop,
	int16_t stripBottom
);

/* Amiga mode (screen_amiga.c) */

plat_ImageHandle screen_amigaMasked(
	int index
);

void screen_amigaWaitKey(
	int units
);

void screen_amigaMessage(
	int number,
	int amount
);

void screen_amigaMessageAt(
	int number,
	int top
);

void screen_amigaOpen(
	int					 screen,
	const char * const * pTexts,
	int					 count,
	int					 skipped
);

int16_t screen_amigaTow(
	int					 screen,
	const char * const * pTexts,
	int					 count,
	bool				 canPay
);

void screen_amigaWaitStatus(
	int units
);

void screen_amigaPanel(
	int16_t	 colors,
	int		 left,
	int		 top,
	int		 width,
	int		 height,
	uint32_t label
);

int16_t screen_amigaQuit(void);

bool screen_amigaBody(
	uint32_t label
);

void screen_amigaButtons(
	int screen
);

void screen_amigaBankroll(void);

void screen_amigaHoodBox(
	int slot,
	int left,
	int top,
	int width,
	int height
);

void screen_amigaAdRow(
	int row,
	int first,
	int end,
	int event
);

void screen_amigaBuy(
	const char * pTitle,
	const char * pPrice,
	bool		 car
);

bool screen_amigaKeyed(void);

int16_t screen_amigaSelect(
	int screen
);

int16_t screen_amigaPoll(
	int screen,
	int units,
	int ticks
);

void screen_amigaPollEnd(void);

int16_t screen_amigaWaitOnce(
	int screen,
	int units,
	int ticks
);

void screen_amigaShowStatus(
	const char * pText
);

void screen_amigaInitStatus(void);

int screen_amigaStatusWidth(void);

void screen_amigaSpotEdges(
	int action,
	int left,
	int top,
	int right,
	int bottom
);

int screen_amigaNames(
	const char * const * pNames,
	int					 count,
	int *				 pSelected
);

void screen_amigaPollPointer(void);

void screen_amigaSpotsOff(void);

void screen_amigaSpot(
	int action,
	int left,
	int top,
	int width,
	int height
);

int16_t screen_amigaInput(
	int	   screen,
	char * pText,
	int	   limit
);

void screen_amigaEdit(
	int	   left,
	int	   top,
	char * pText,
	int	   limit
);

int screen_amigaText(
	int			 left,
	int			 top,
	const char * pText,
	uint8_t		 color
);

void screen_amigaWaitRetraces(
	int16_t count
);

void screen_amigaDelay(
	int16_t ticks
);

const char * screen_amigaWear(
	int	   wear,
	char * pLine
);

bool screen_amigaOffer(
	const char * pTitle,
	int			 number,
	int			 amount
);

int screen_amigaPrice(
	const char * pTitle,
	char *		 pDigits
);

int16_t screen_amigaDialog(
	int			 screen,
	const char * pText
);

int screen_amigaSlots(
	int					 screen,
	const char * const * pNames,
	int					 count,
	int *				 pSelected,
	char *				 pText
);

void screen_amigaSlotBox(
	int	 screen,
	int	 row,
	bool marked
);

int screen_amigaList(
	screen_AmigaList mode,
	const uint16_t * pItems,
	int				 count,
	int *			 pSelected,
	char *			 pTitle
);

#endif // GAME_SCREEN_H_INCLUDED
