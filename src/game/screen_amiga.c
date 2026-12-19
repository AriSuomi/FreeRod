/** ****************************************************************************
 *
 * \file	screen_amiga.c
 *
 * \brief	Amiga mode: drawing helpers whose Amiga logic differs from
 * 			the PC's (docs/amiga.md, decision 2b).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/screen.h"

#include "game/amiga.h"
#include "game/input.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define SCREEN_FONT_DATA	 57
#define SCREEN_FONT_BITMAP	 0x1138
#define SCREEN_FONT_LOCATION 0x12d8
#define SCREEN_FONT_SPACING	 0x1448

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
 * \brief	Wait for vertical blanks.
 *
 * \param	count			Vertical blanks to wait for.
 *
 * \details	Port of WaitRetraces (Amiga 3:06bc): graphics.library WaitTOF
 * 			count times, so a step is a frame of the Amiga display (1/60
 * 			or 1/50 s), where the PC port waits a 72.8 Hz tick.
 *
 ******************************************************************************/
void screen_amigaWaitRetraces(
	int16_t count
) {
	for (int16_t index = 0; index < count; index++) {
		input_amigaWaitFrame();
	}
}

/** ****************************************************************************
 *
 * \brief	Measure or draw a string from the Amiga font.
 *
 * \param	left			First column, negative to measure only.
 * \param	top				First row.
 * \param	pText			Text in the Amiga character set.
 * \param	color			Foreground pen.
 *
 * \return	Width in pixels.
 *
 * \details	Text subset of EgaDrawText (Amiga 7:02fc) and
 * 			PC_1f38_17c8 (Amiga 7:0376). Move adds five to the row,
 * 			the font baseline. Glyphs share eight 52-byte rows.
 *
 ******************************************************************************/
int screen_amigaText(
	int			 left,
	int			 top,
	const char * pText,
	uint8_t		 color
) {
	int				width = 0;
	const uint8_t * pRows =
		amiga_data(SCREEN_FONT_DATA, SCREEN_FONT_BITMAP, 8 * 52);

	while (*pText) {
		unsigned ch = (unsigned char)*pText++;
		unsigned index = ch >= 32 && ch <= 122 ? ch - 32 : 91;
		unsigned offset = SCREEN_FONT_LOCATION + index * 4;
		int		 start = amiga_readU16(SCREEN_FONT_DATA, offset);
		int		 bits = amiga_readU16(SCREEN_FONT_DATA, offset + 2);

		if (left >= 0 && pRows && start + bits <= 52 * 8) {
			for (int row = 0; row < 8; row++) {
				for (int col = 0; col < bits; col++) {
					int bit = start + col;

					if (pRows[row * 52 + bit / 8] & (0x80 >> (bit % 8))) {
						int pixel = left + width + col;

						plat_fillRect(pixel, top + row, 1, 1, color);
					}
				}
			}
		}

		unsigned spacing = SCREEN_FONT_SPACING + index * 2;

		width += amiga_readU16(SCREEN_FONT_DATA, spacing);
	}

	return width;
}
