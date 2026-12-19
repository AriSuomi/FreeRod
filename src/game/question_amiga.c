/** ****************************************************************************
 *
 * \file	question_amiga.c
 *
 * \brief	Amiga manual question and jukebox controls.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/question.h"

#include "game/amiga.h"
#include "game/globals.h"
#include "game/input.h"
#include "game/lib.h"
#include "game/random.h"
#include "game/screen.h"
#include "game/video.h"
#include "platform/platform.h"

#include <stdio.h>
#include <string.h>

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define QUESTION_DATA	 57
#define QUESTION_PAIRS	 51
#define QUESTION_TEXT	 0x45ec
#define QUESTION_KEY	 0x4602
#define QUESTION_ICON	 0x461a
#define QUESTION_SCREENS 0x30cc
#define QUESTION_SCREEN	 0x20
#define QUESTION_RECORD	 20
#define QUESTION_POINTER 0x19f4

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

static plat_ImageHandle question__pointer(void);

static void question__status(
	uint32_t label
);

static int16_t question__event(
	const input_AmigaMessage * pMessage,
	uint32_t *				   pHover
);

static int16_t question__wait(
	plat_ImageHandle pointer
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
 * \brief	Decode pointer two from its two interleaved sprite planes.
 *
 * \return	Pointer image, or zero on failure.
 *
 * \details	Shape part of AmigaSetPointer (Amiga 8:0b82).
 *
 ******************************************************************************/
static plat_ImageHandle question__pointer(void) {
	uint8_t	 pixels[12 * 16];
	uint32_t address = amiga_readU32(QUESTION_DATA, QUESTION_POINTER);

	for (unsigned row = 0; row < 12; row++) {
		unsigned offset = (address & 0xffff) + 4 + row * 4;
		int		 hunk = (int)(address >> 16) - 1;
		unsigned low = amiga_readU16(hunk, offset);
		unsigned high = amiga_readU16(hunk, offset + 2);

		for (unsigned col = 0; col < 16; col++) {
			unsigned shift = 15 - col;
			unsigned pen = ((low >> shift) & 1) + 2 * ((high >> shift) & 1);

			pixels[row * 16 + col] = (uint8_t)(pen ? 16 + pen : 0);
		}
	}

	return plat_imageCreate(NULL, 16, 12, pixels, true);
}

/** ****************************************************************************
 *
 * \brief	Center the current color name under the jukebox.
 *
 * \param	label			Relocated text address, or zero to clear.
 *
 * \details	Port of the centered case of ShowStatus (Amiga 2:0088).
 *
 ******************************************************************************/
static void question__status(
	uint32_t label
) {
	plat_fillRect(88, 191, 232, 8, video_amigaStatusColors[1]);

	if (label) {
		const char * pName = (const char *)amiga_data(
			(int)(label >> 16) - 1, label & 0xffff, 14
		);

		if (pName && memchr(pName, 0, 14)) {
			int width = screen_amigaText(-1, 0, pName, 0);

			int left = 88 + (160 - width) / 2;

			screen_amigaText(left, 191, pName, video_amigaStatusColors[0]);
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Match a raw key or the pointer against screen 32.
 *
 * \param	pMessage		Window message.
 * \param	pHover			Current status label.
 *
 * \return	Selected event, or zero to keep waiting.
 *
 * \details	Hotspot parts of OpenScreen (Amiga 4:05bc), FindHotspot
 * 			(Amiga 4:018c) and FUN_0005026e (Amiga 4:026e). The last
 * 			record has bit one set. Right and bottom are exclusive.
 *
 ******************************************************************************/
static int16_t question__event(
	const input_AmigaMessage * pMessage,
	uint32_t *				   pHover
) {
	uint32_t entry = QUESTION_SCREENS + QUESTION_SCREEN * 4;
	uint32_t list = amiga_readU32(QUESTION_DATA, entry);
	int		 hunk = (int)(list >> 16) - 1;
	bool	 key = pMessage->messageClass == INPUT_AMIGA_IDCMP_RAWKEY;
	uint32_t label = 0;
	int16_t	 event = 0;

	for (unsigned offset = list & 0xffff;; offset += QUESTION_RECORD) {
		const uint8_t * pItem = amiga_data(hunk, offset, QUESTION_RECORD);

		if (!pItem) {
			break;
		}

		if (pItem[1] & 1) {
			if (key && !(pMessage->code & INPUT_AMIGA_KEY_UP) &&
				(pMessage->code == pItem[18] || pMessage->code == pItem[19])) {
				return (int16_t)amiga_readU16(hunk, offset + 8);
			}

			int left = pMessage->mouseLeft;
			int top = pMessage->mouseTop;

			if (left >= (int16_t)amiga_readU16(hunk, offset + 10) &&
				top >= (int16_t)amiga_readU16(hunk, offset + 12) &&
				left < (int16_t)amiga_readU16(hunk, offset + 14) &&
				top < (int16_t)amiga_readU16(hunk, offset + 16)) {
				label = amiga_readU32(hunk, offset + 2);
				event = (int16_t)amiga_readU16(hunk, offset + 8);
				if (!key) {
					break;
				}
			}
		}

		if (pItem[1] & 2) {
			break;
		}
	}

	if (pMessage->messageClass == INPUT_AMIGA_IDCMP_MOUSEBUTTONS &&
		pMessage->code == INPUT_AMIGA_SELECTDOWN && event) {
		return event;
	}

	if (label != *pHover) {
		question__status(label);
		*pHover = label;
	}

	return 0;
}

/** ****************************************************************************
 *
 * \brief	Wait for a color selection.
 *
 * \param	pointer			Jukebox cursor.
 *
 * \return	The selected event number.
 *
 * \details	Port of WaitEvent(1) (Amiga 19:01c6) for the manual
 * 			question. Each timeout takes six vertical blank signals.
 *
 ******************************************************************************/
static int16_t question__wait(
	plat_ImageHandle pointer
) {
	uint32_t hover = 0;
	int		 signals = 0;

	uint32_t mouse =
		INPUT_AMIGA_IDCMP_MOUSEMOVE | INPUT_AMIGA_IDCMP_MOUSEBUTTONS;

	input_amigaModifyIdcmp(INPUT_AMIGA_IDCMP_RAWKEY | mouse);

	for (;;) {
		input_AmigaMessage message;
		int16_t			   left;
		int16_t			   top;

		while (input_amigaGetMessage(&message)) {
			int16_t event = question__event(&message, &hover);

			if (event) {
				input_amigaModifyIdcmp(0);
				return event;
			}
		}

		input_amigaPointer(&left, &top);
		plat_setCursor(pointer, 0, 12, left - 2, top - 2);
		input_amigaWaitSignal();
		input_amigaNullEvent();

		if (++signals == 6) {
			signals = 0;

			if (!input_amigaEffectsOff() && input_amigaMusicOn()) {
				video_amigaCycleColors();
			}
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Ask the Amiga manual question and check the selection.
 *
 * \return	One for a match, zero otherwise.
 *
 * \details	Port of AskManualQuestion (Amiga 50:0000). The first 18
 * 			records use the icon prompt and the rest use the key.
 *
 ******************************************************************************/
int16_t question_amigaAsk(void) {
	globals_place = 7;

	int				index = random_next(51);
	bool			icon = index < 18;
	const uint8_t * pPair = amiga_data(QUESTION_PAIRS, (uint32_t)index * 2, 2);
	const char *	pText =
		(const char *)amiga_data(QUESTION_DATA, QUESTION_TEXT, 22);
	const char * pFormat = (const char *)amiga_data(
		QUESTION_DATA, icon ? QUESTION_ICON : QUESTION_KEY, icon ? 25 : 24
	);
	char line[58];

	if (!pPair || !pText || !pFormat || !memchr(pText, 0, 22) ||
		!memchr(pFormat, 0, icon ? 25 : 24)) {
		plat_log("Missing Amiga manual question data");
		globals_place = 0;
		return 0;
	}

	const char * pNumber = strstr(pFormat, "%d");

	if (!pNumber) {
		globals_place = 0;
		return 0;
	}

	snprintf(
		line,
		sizeof line,
		"%.*s%d%s",
		(int)(pNumber - pFormat),
		pFormat,
		(int)pPair[0],
		pNumber + 2
	);

	plat_selectPage(0);
	plat_clearPage();
	plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(1000)), 8, 0);
	video_amigaUiColors(5);
	screen_amigaText(105, 63, pText, globals_textColor);
	screen_amigaText(icon ? 93 : 96, 72, line, globals_textColor);
	video_amigaSetScreen(QUESTION_SCREEN);
	video_amigaSetPointer(2);

	plat_ImageHandle pointer = question__pointer();
	int16_t			 answer = question__wait(pointer);

	plat_setCursor(0, 0, 0, 0, 0);
	plat_imageDestroy(pointer);
	video_amigaFadeToBlack();
	globals_place = 0;

	return answer == pPair[1];
}
