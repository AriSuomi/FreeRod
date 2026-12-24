/** ****************************************************************************
 *
 * \file	opening_amiga.c
 *
 * \brief	Amiga opening animations and title screen.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/opening.h"

#include "game/amiga.h"
#include "game/effects.h"
#include "game/lib.h"
#include "game/input.h"
#include "game/music.h"
#include "game/screen.h"
#include "game/video.h"
#include "platform/platform.h"

#include <stdlib.h>

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define OPENING_HUNK		27
#define OPENING_BASE		0x1c0000U
#define OPENING_LOGO		0x0354U
#define OPENING_TITLE		0x2210U
#define OPENING_ALTERNATE	1
#define OPENING_OPAQUE		2

#define OPENING_MUSIC_FRAME 50 /**< Title frame that starts the music. */

#define OPENING_LOGO_DELAY	2 /**< Delay after a frame of the logo. */

/*
 * What drawing takes on an A500, in color clocks: fitted to the page flips
 * of the original in Copperline, see docs/amiga.md.
 */
#define OPENING_COST_DELAY	143182U /**< The Delay of the logo: 1/25 s. */
#define OPENING_COST_COPY	7500U	/**< An opaque rectangle. */
#define OPENING_COST_MASKED 41000U	/**< A masked one: three blits. */
#define OPENING_AREA_COPY	49U		/**< A word of a row, opaque. */
#define OPENING_AREA_MASKED 118U	/**< The same, masked. */
#define OPENING_COST_MUSIC	28000U	/**< The player's share of a frame. */

/** Color clocks of a vertical blank: 263 lines of 227.5, PAL 313 of 227. */
#define OPENING_BLANK	  59832U
#define OPENING_BLANK_PAL 71051U

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

typedef struct opening__sheets_tag {
	plat_ImageHandle primary;	/**< Picture 1001 or 1003. */
	plat_ImageHandle alternate; /**< Picture 1004. */
	plat_ImageHandle masked;	/**< Picture 1004 with transparent zero. */
} opening__Sheets;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static uint32_t opening__drawPart(
	const opening__Sheets * pSheets,
	uint32_t				offset
);

static int opening__words(
	int column,
	int width
);

static void opening__wait(
	uint32_t cost
);

static void opening__cue(
	bool	 logo,
	uint32_t frame
);

static void opening__play(
	const opening__Sheets * pSheets,
	uint32_t				table
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Draw one rectangle from a libstart picture.
 *
 * \param	pSheets			Pictures for this sequence.
 * \param	offset			Descriptor in hunk 27.
 *
 * \return	Color clocks the original takes for it.
 *
 * \details	Port of HUNK_26 (Amiga 26:0000). The source rectangle
 * 			excludes its border and the vertical coordinates count up.
 * 			Only picture 1004 has masked parts in these sequences.
 *
 ******************************************************************************/
static uint32_t opening__drawPart(
	const opening__Sheets * pSheets,
	uint32_t				offset
) {
	int left = (int16_t)amiga_readU16(OPENING_HUNK, offset) + 1;
	int top = 200 - (int16_t)amiga_readU16(OPENING_HUNK, offset + 2);
	int width = (int16_t)amiga_readU16(OPENING_HUNK, offset + 4) - left;
	int bottom = (int16_t)amiga_readU16(OPENING_HUNK, offset + 6);
	int height = 199 - bottom - top;
	int column = (int16_t)amiga_readU16(OPENING_HUNK, offset + 8) + 1;
	int row = 200 - (int16_t)amiga_readU16(OPENING_HUNK, offset + 10);

	uint16_t		 flags = amiga_readU16(OPENING_HUNK, offset + 12);
	plat_ImageHandle image = pSheets->primary;

	if ((flags & OPENING_ALTERNATE) != 0) {
		image = (flags & OPENING_OPAQUE) != 0 ? pSheets->alternate
											  : pSheets->masked;
	}

	plat_drawImagePart(image, left, top, width, height, column, row, NULL);

	int		 from = opening__words(left, width);
	int		 to = opening__words(column, width);
	uint32_t area = (uint32_t)((from > to ? from : to) * height);

	if ((flags & OPENING_OPAQUE) != 0) {
		return OPENING_COST_COPY + area * OPENING_AREA_COPY;
	}

	return OPENING_COST_MASKED + area * OPENING_AREA_MASKED;
}

/** ****************************************************************************
 *
 * \brief	Count the words of a bitplane row that a rectangle touches.
 *
 * \param	column			First column.
 * \param	width			Its width.
 *
 * \return	Words of 16 pixels.
 *
 ******************************************************************************/
static int opening__words(
	int column,
	int width
) {
	return (column + width - 1) / 16 - column / 16 + 1;
}

/** ****************************************************************************
 *
 * \brief	Wait until the original would show the page it has drawn.
 *
 * \param	cost			Color clocks since the last page was shown.
 *
 * \details	FUN_000407f0 (Amiga 3:07f0) waits for the beam at line 245
 *			before it swaps the pages, so a frame stays for whole
 *			vertical blanks, as many as the next one takes to draw.
 *
 ******************************************************************************/
static void opening__wait(
	uint32_t cost
) {
	uint32_t blank = input_amigaFrameRate() == INPUT_AMIGA_PAL_HZ
		? OPENING_BLANK_PAL
		: OPENING_BLANK;

	for (uint32_t waited = 0; waited < cost; waited += blank) {
		input_amigaWaitFrame();
	}
}

/** ****************************************************************************
 *
 * \brief	Start the sound of a frame.
 *
 * \param	logo			True in the logo, false in the title.
 * \param	frame			Frame, from 0.
 *
 * \details	The cues of FUN_001b0262 and FUN_001b0098 (Amiga 26:0262,
 * 			26:0098). The starter draws from the game's generator.
 *
 ******************************************************************************/
static void opening__cue(
	bool	 logo,
	uint32_t frame
) {
	if (frame == (logo ? 4U : 19U)) {
		music_amigaCue(0, 3, 150);
	} else if (frame == (logo ? 9U : 4U)) {
		music_amigaCue(0, 1, 130);
	} else if (frame == (logo ? 15U : 12U)) {
		music_amigaCue(1, 2, 165);
	} else if (logo) {
		return;
	} else if (frame == 31 || frame == 38) {
		effects_amigaStarter();
	} else if (frame == 43) {
		effects_amigaHit(100);
	} else if (frame == 44) {
		effects_amigaHit(200);
	} else if (frame == 45) {
		effects_amigaHit(150);
	} else if (frame == 48) {
		effects_amigaSqueal();
	} else if (frame == OPENING_MUSIC_FRAME) {
		music_amigaStartRandom();
	}
}

/** ****************************************************************************
 *
 * \brief	Play the lists of rectangles on alternating pages.
 *
 * \param	pSheets			Pictures for this sequence.
 * \param	table			Frame pointer table in hunk 27.
 *
 * \details	Port of FUN_001b0262 and FUN_001b0098 (Amiga 26:0262,
 * 			26:0098). Page 0 mirrors the visible buffer. A frame is shown
 * 			when the original has drawn it (opening__wait), in the logo
 * 			after a Delay of 2 ticks as well. The music starts at frame
 * 			50 or when a key ends the title before. The frames before it
 * 			have the sounds of opening__cue.
 *
 ******************************************************************************/
static void opening__play(
	const opening__Sheets * pSheets,
	uint32_t				table
) {
	bool logo = table == OPENING_LOGO;
	int	 back = 1;

	/* The Delay of the logo ends within the next frame's drawing. */
	uint32_t delay = logo ? OPENING_COST_DELAY : 0;

	plat_selectPage(1);
	plat_clearPage();

	if (!logo) {
		plat_copyRect(0, 1, 59, 2, 242, 195);
		plat_copyRect(0, 1, 18, 45, 41, 152);
		plat_copyRect(1, 0, 0, 0, PLAT_WIDTH, PLAT_HEIGHT);
		input_amigaClearAnyInput();
	}

	plat_copyRect(1, 2, 0, 0, PLAT_WIDTH, PLAT_HEIGHT);

	for (uint32_t frame = 0;; frame++) {
		uint32_t list = amiga_readU32(OPENING_HUNK, table + frame * 4);

		if (list == 0) {
			break;
		}

		if (logo && frame == 0) {
			video_amigaFadePalette(-1, 6, 5);
		} else if (logo && frame == 1) {
			/* D1 = 75 + 75 before dos.library Delay. */
			video_amigaDelay(150);
		}

		opening__cue(logo, frame);

		plat_selectPage(back);

		uint32_t cost = frame > 0 ? delay : 0;

		if (music_amigaPlaying()) {
			cost += OPENING_COST_MUSIC;
		}

		for (uint32_t entry = list - OPENING_BASE;; entry += 4) {
			uint32_t part = amiga_readU32(OPENING_HUNK, entry);

			if (part == 0) {
				break;
			}

			cost += opening__drawPart(pSheets, part - OPENING_BASE);
		}

		opening__wait(cost);
		plat_copyRect(back, 0, 0, 0, PLAT_WIDTH, PLAT_HEIGHT);
		back = 3 - back;

		if (!logo && input_amigaAnyInput()) {
			if (frame < OPENING_MUSIC_FRAME) {
				music_amigaStartRandom();
			}
			break;
		}
	}

	if (logo) {
		video_amigaDelay(OPENING_LOGO_DELAY);
	}

	/* FUN_00040862 (Amiga 3:0862) restores the original front page. */
	if (back == 2) {
		input_amigaWaitFrame();
		plat_copyRect(2, 0, 0, 0, PLAT_WIDTH, PLAT_HEIGHT);
	}

	plat_selectPage(0);
}

/** ****************************************************************************
 *
 * \brief	Show both animations and leave the final picture on screen.
 *
 * \details	Port of ShowOpening (Amiga 1:0072). Hold the last picture
 * 			until input in place of loading disk two.
 *
 ******************************************************************************/
void opening_amigaShow(void) {
	plat_selectPage(0);
	plat_clearPage();
	video_amigaSetScreen(1);

	opening__Sheets sheets = {
		.primary = screen_resourceImage(lib_indexFromAmigaId(1001)),
	};

	opening__play(&sheets, OPENING_LOGO);
	video_amigaSetScreen(1);
	plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(1005)), 0, 0);
	video_amigaFadePalette(-1, 4, 5);

	sheets.alternate = screen_resourceImage(lib_indexFromAmigaId(1004));
	sheets.primary = screen_resourceImage(lib_indexFromAmigaId(1003));
	sheets.masked = screen_amigaMasked(lib_indexFromAmigaId(1004));
	video_amigaFadePalette(4, 5, 5);
	opening__play(&sheets, OPENING_TITLE);
	video_amigaSetScreen(1);

	for (int page = 2; page >= 0; page--) {
		plat_selectPage(page);
		plat_clearPage();
	}

	plat_imageDestroy(sheets.masked);
	plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(1002)), 0, 0);
	video_amigaSetScreen(0x800);
	input_amigaClearAnyInput();

	while (!input_amigaAnyInput()) {
		input_amigaWaitFrame();
	}
}
