/** ****************************************************************************
 *
 * \file	fame_amiga.c
 *
 * \brief	Amiga mode: the hall of fame and the dialog that follows.
 *
 * \details	Port of PC_1f38_0d62 (Amiga 48:096e, the summer is over),
 * 			PC_1000_339f (47:0214) and PC_1000_315b (47:03da). The table
 * 			and its file are shared with fame.c.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/fame.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "game/amiga.h"
#include "game/garage.h"
#include "game/globals.h"
#include "game/lib.h"
#include "game/screen.h"
#include "game/video.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define FAME_AMIGA_DATA	   57	  /**< Data hunk. */
#define FAME_AMIGA_ROWS	   0x444a /**< 57: u16[10], row of each entry. */
#define FAME_AMIGA_HOURS   0x445e /**< 57: "hr" after each score. */
#define FAME_AMIGA_PICTURE 297	  /**< Picture of the hall of fame. */
#define FAME_AMIGA_WAIT	   100	  /**< Units shown without a new entry. */
#define FAME_AMIGA_SUMMER  95	  /**< Message at the summer's end. */
#define FAME_AMIGA_DATE	   50	  /**< Units the calendar shows. */
#define FAME_AMIGA_DIALOG  33	  /**< Screen of the dialog. */
#define FAME_AMIGA_HEIGHT  190	  /**< Rows above the status line. */
#define FAME_AMIGA_LEFT	   100	  /**< Outer box of the dialog. */
#define FAME_AMIGA_TOP	   50	  /**< Outer box of the dialog. */
#define FAME_AMIGA_BOX_W   120	  /**< Outer box of the dialog. */
#define FAME_AMIGA_BOX_H   90	  /**< Outer box of the dialog. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static int fame__amigaRow(
	int16_t index
);

static void fame__amigaBox(void);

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
 * \brief	Tell the player that the summer is over and show the calendar.
 *
 * \details	Port of PC_1f38_0d62 (Amiga 48:096e): message 95 over the
 * 			last scene, then the calendar on black in that scene's
 * 			colors until a key, a click or 50 units (PC: 300 ticks).
 * 			Hook: **looks**.
 *
 ******************************************************************************/
void fame_amigaSummerOver(void) {
	screen_amigaMessage(FAME_AMIGA_SUMMER, 0);
	plat_fillRect(0, 0, PLAT_WIDTH, PLAT_HEIGHT, 0);
	garage_amigaCalendar(true);
	screen_amigaWaitStatus(FAME_AMIGA_DATE);
}

/** ****************************************************************************
 *
 * \brief	Show the hall of fame; a winner types a name for the entry.
 *
 * \param	won				The game was won (bit 1 of globals_endFlags).
 *
 * \details	Port of PC_1000_339f (Amiga 47:0214). Unlike the PC it keeps
 * 			the palette and the text color of the scene before, hides the
 * 			pointer (record 0) and leaves the name of the new entry to
 * 			the text input. Only Return ends the input. Hook: **looks**.
 *
 ******************************************************************************/
void fame_amigaShow(
	bool won
) {
	const char * pHours =
		(const char *)amiga_data(FAME_AMIGA_DATA, FAME_AMIGA_HOURS, 3);

	video_amigaSetPointer(0);
	screen_amigaPointer(0);
	plat_selectPage(0);
	plat_drawImage(
		screen_resourceImage(lib_indexFromAmigaId(FAME_AMIGA_PICTURE)), 0, 0
	);

	int16_t slot = won ? fame_enter() : -1;

	for (int16_t index = 0; index < fame_count(); index++) {
		const char * pEntry = (const char *)fame_entry(index);
		const char * pScore = pEntry + FAME_SCORE;
		int			 top = fame__amigaRow(index);

		if (index != slot) {
			screen_amigaText(FAME_NAME_LEFT, top, pEntry, globals_textColor);
		}

		screen_amigaText(
			fame_scoreLeft(pScore), top, pScore, globals_textColor
		);

		if (pHours) {
			screen_amigaText(FAME_HOURS_LEFT, top, pHours, globals_textColor);
		}
	}

	if (slot < 0) {
		screen_amigaWaitStatus(FAME_AMIGA_WAIT);
	} else {
		char	  name[FAME_NAME_LENGTH + 1];
		uint8_t * pEntry = fame_entry(slot);

		memcpy(name, pEntry, sizeof name);
		name[FAME_NAME_LENGTH] = '\0';
		screen_amigaEdit(
			FAME_NAME_LEFT, fame__amigaRow(slot), name, FAME_NAME_LENGTH
		);
		memcpy(pEntry, name, strlen(name) + 1);
		fame_save();
	}

	screen_amigaPointer(2);
}

/** ****************************************************************************
 *
 * \brief	Show the dialog after the end of a game.
 *
 * \return	FAME_END_QUIT, GAME_NEW or -2 to load a game.
 *
 * \details	Port of PC_1000_315b (Amiga 47:03da). The box takes the line
 * 			color left behind (57:1547): after a name was typed the text
 * 			color. Hook: **looks**.
 *
 ******************************************************************************/
int16_t fame_amigaDialog(void) {
	int16_t result;

	video_amigaSetPointer(2);
	screen_amigaInitStatus();
	plat_fillRect(0, 0, PLAT_WIDTH, FAME_AMIGA_HEIGHT, 0);
	fame__amigaBox();
	screen_amigaOpen(FAME_AMIGA_DIALOG, NULL, 0);

	do {
		result = screen_amigaSelect(FAME_AMIGA_DIALOG);
	} while (result == 0);

	return result;
}

/** ****************************************************************************
 *
 * \brief	The row of an entry.
 *
 * \param	index			Number of the entry, 0..9.
 *
 * \return	Its first row on the picture.
 *
 ******************************************************************************/
static int fame__amigaRow(
	int16_t index
) {
	return amiga_readU16(
		FAME_AMIGA_DATA, FAME_AMIGA_ROWS + 2 * (uint32_t)index
	);
}

/** ****************************************************************************
 *
 * \brief	Draw the box of the dialog.
 *
 * \details	DrawBox (Amiga 7:0276): lines just outside the rectangle. The
 *			original draws a second box 2 pixels further out, but copies
 *			only the rectangle inside its lines to the display.
 *
 ******************************************************************************/
static void fame__amigaBox(void) {
	int left = FAME_AMIGA_LEFT + 2;
	int top = FAME_AMIGA_TOP + 2;
	int width = FAME_AMIGA_BOX_W - 4;
	int height = FAME_AMIGA_BOX_H - 4;

	plat_fillRect(left - 1, top - 1, 1, height + 2, video_amigaUiColor3);
	plat_fillRect(left + width, top - 1, 1, height + 2, video_amigaUiColor3);
	plat_fillRect(left, top - 1, width, 1, video_amigaUiColor3);
	plat_fillRect(left, top + height, width, 1, video_amigaUiColor3);
}
