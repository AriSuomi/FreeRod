/** ****************************************************************************
 *
 * \file	race_amiga.c
 *
 * \brief	Amiga mode: the numbers of the race result in integer
 * 			arithmetic.
 *
 * \details	The Amiga partners of the parts of race.c that use the 8087
 * 			(docs/amiga.md, A3b). Texts are read from the Amiga data hunk
 * 			57 (A4 is hunk 57 + 0x8000).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/race.h"

#include <stdio.h> /* snprintf only; no file access or printing */

#include "game/amiga.h"
#include "game/driving.h"
#include "game/exe.h"
#include "game/ui.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define RACE_AMIGA_HUNK		  57	 /**< The data hunk (A4 - 0x8000). */
#define RACE_AMIGA_FMT_WON	  0x466e /**< A4-0x3992: "Your``winning``..." */
#define RACE_AMIGA_CONGRAT	  0x46a2 /**< A4-0x395e: "Congratulations !" */
#define RACE_AMIGA_FMT_LOST	  0x46b4 /**< A4-0x394c: "In %d.%d sec ..." */
#define RACE_AMIGA_FMT_LOST_2 0x46d8 /**< A4-0x3928: "of the distance..." */
#define RACE_AMIGA_TEXT_MAX	  64	 /**< Longest text read, with its NUL. */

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

static void race__amigaText(
	uint32_t offset,
	char *	 pText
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
 * \brief	Show the times of the race.
 *
 * \details	Port of PC_1000_c497 (Amiga 53:0282), the partner of
 * 			FUN_1000_c497 (race__showTimes). The time is the word at
 * 			DS:0x8bc4 in tenths of a second (driving_amigaFinish),
 * 			printed as time / 10 "." time % 10 with the Amiga's formats
 * 			("Your``winning``time %d.%d sec.,`avg. speed %2d mph" and
 * 			"Congratulations !", or "In %d.%d sec you covered only
 * 			%2d%%" and "of the distance. Your avg. speed %2d mph.").
 * 			The lines go into the PC's line buffers and the PC screen
 * 			0x21 shows them; the Amiga opens its own screen 0x18 (A6).
 *
 ******************************************************************************/
void race_amigaShowTimes(void) {
	char	format[RACE_AMIGA_TEXT_MAX];
	int16_t time = exe_readS16(DRIVING_RACE_TIME);
	int16_t seconds = (int16_t)(time / 10);
	int16_t tenths = (int16_t)(time % 10);
	char *	pLine1 = (char *)exe_data(RACE_LINE_1);
	char *	pLine2 = (char *)exe_data(RACE_LINE_2);

	if (exe_readS16(RACE_WON) != 0) {
		race__amigaText(RACE_AMIGA_FMT_WON, format);
		snprintf(
			pLine1,
			RACE_LINE_1_SIZE,
			format,
			seconds,
			tenths,
			exe_readS16(DRIVING_AVERAGE_SPEED)
		);
		race__amigaText(RACE_AMIGA_CONGRAT, format);
		snprintf(pLine2, RACE_LINE_2_SIZE, "%s", format);
	} else {
		race__amigaText(RACE_AMIGA_FMT_LOST, format);
		snprintf(
			pLine1,
			RACE_LINE_1_SIZE,
			format,
			seconds,
			tenths,
			exe_readS16(DRIVING_COVERED)
		);
		race__amigaText(RACE_AMIGA_FMT_LOST_2, format);
		snprintf(
			pLine2,
			RACE_LINE_2_SIZE,
			format,
			exe_readS16(DRIVING_AVERAGE_SPEED)
		);
	}

	ui_open(RACE_TIMES_SCREEN);
	ui_close(1);
}

/** ****************************************************************************
 *
 * \brief	What a car fetches when it is sold to the tow truck.
 *
 * \param	price			The car's price.
 *
 * \return	price * 4 / 10.
 *
 * \details	Part of PC_1000_c613 (Amiga 53:0a64), the partner of the
 * 			8087 code in race__tow (0.4 times the price). The product is
 * 			a word (asl.w): a price above 8191 wraps, as in the original.
 *
 ******************************************************************************/
int16_t race_amigaSalePrice(
	int16_t price
) {
	return (int16_t)((int16_t)(price * 4) / 10);
}

/** ****************************************************************************
 *
 * \brief	Copy a text of the Amiga data hunk.
 *
 * \param	offset			Offset of the text in hunk 57.
 * \param	pText			Receives it, RACE_AMIGA_TEXT_MAX bytes; cut
 * 							there and always ended with a NUL.
 *
 ******************************************************************************/
static void race__amigaText(
	uint32_t offset,
	char *	 pText
) {
	int length = 0;

	while (length < RACE_AMIGA_TEXT_MAX - 1) {
		const uint8_t * pByte =
			amiga_data(RACE_AMIGA_HUNK, offset + (uint32_t)length, 1);

		if (!pByte || *pByte == 0) {
			break;
		}

		pText[length] = (char)*pByte;
		length++;
	}

	pText[length] = 0;
}
