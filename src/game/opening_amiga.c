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

static void opening__drawPart(
	const opening__Sheets * pSheets,
	uint32_t				offset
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
 * \details	Port of HUNK_26 (Amiga 26:0000). The source rectangle
 * 			excludes its border and the vertical coordinates count up.
 * 			Only picture 1004 has masked parts in these sequences.
 *
 ******************************************************************************/
static void opening__drawPart(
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
 * 			26:0098). Page 0 mirrors the visible buffer. Approximate
 * 			the beam waits with frame waits. The music starts at frame 50
 * 			or when a key ends the title before. The frames before it
 * 			have the sounds of opening__cue.
 *
 ******************************************************************************/
static void opening__play(
	const opening__Sheets * pSheets,
	uint32_t				table
) {
	bool logo = table == OPENING_LOGO;
	int	 back = 1;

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

		for (uint32_t entry = list - OPENING_BASE;; entry += 4) {
			uint32_t part = amiga_readU32(OPENING_HUNK, entry);

			if (part == 0) {
				break;
			}

			opening__drawPart(pSheets, part - OPENING_BASE);
		}

		input_amigaWaitFrame();
		plat_copyRect(back, 0, 0, 0, PLAT_WIDTH, PLAT_HEIGHT);
		back = 3 - back;

		if (logo) {
			video_amigaDelay(2);
		} else if (input_amigaAnyInput()) {
			if (frame < OPENING_MUSIC_FRAME) {
				music_amigaStartRandom();
			}
			break;
		}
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
