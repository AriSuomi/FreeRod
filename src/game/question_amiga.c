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

#define QUESTION_DATA	57
#define QUESTION_PAIRS	51
#define QUESTION_TEXT	0x45ec
#define QUESTION_KEY	0x4602
#define QUESTION_ICON	0x461a
#define QUESTION_SCREEN 0x20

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

	int16_t answer = screen_amigaSelect(QUESTION_SCREEN);

	video_amigaFadeToBlack();
	globals_place = 0;

	return answer == pPair[1];
}
