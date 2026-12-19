/** ****************************************************************************
 *
 * \file	paper_amiga.c
 *
 * \brief	Amiga newspaper and classified listings.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/paper.h"

#include <stdio.h>
#include <string.h>

#include "game/amiga.h"
#include "game/amigads.h"
#include "game/calendar.h"
#include "game/cars.h"
#include "game/exe.h"
#include "game/globals.h"
#include "game/hotdata.h"
#include "game/lib.h"
#include "game/random.h"
#include "game/screen.h"
#include "game/state.h"
#include "game/video.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define PAPER_DATA		57
#define PAPER_HEADLINES 0x451e
#define PAPER_LAST		0x4f58
#define PAPER_DAY		0x4f5a
#define PAPER_MONTHS	0x4350
#define PAPER_DATE		0x4360
#define PAPER_CARS		0x40a2
#define PAPER_PARTS		0x40d2
#define PAPER_RECORDS	0x3714
#define PAPER_WHEELS	0x4318
#define PAPER_QUESTION	0x20a2
#define PAPER_SHORT		0x0bf8
#define PAPER_BOUGHT	0x0c02
#define PAPER_BUBBLES	0x002a
#define PAPER_LIMIT		(STATE_MODEL_COUNT + STATE_PARTS_COUNT + 3)

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

typedef struct paper__ad_tag {
	const char * pText;	  /**< First string of a car ad. */
	uint32_t	 address; /**< Relocated header or part text. */
	int			 lines;	  /**< Printed lines. */
	int16_t		 index;	  /**< Model or part number, -1 for headers. */
	int16_t		 price;	  /**< Asking price. */
	bool		 car;	  /**< Enables See it. */
} paper__Ad;

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

static paper__Ad paper__ads[PAPER_LIMIT]; /**< 57:15f0 and 57:4c90. */

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Look up a picture in the Amiga library.
 *
 * \param	number			Amiga picture number.
 *
 * \return	Cached image handle.
 *
 ******************************************************************************/
static plat_ImageHandle paper__image(
	int number
) {
	return screen_resourceImage(lib_indexFromAmigaId(number));
}

/** ****************************************************************************
 *
 * \brief	Build the list and find the initial page.
 *
 * \param	section			Newspaper selection.
 * \param	pFirst			First item of the page.
 *
 * \return	Last one-based item number.
 *
 * \details	Port of list construction in ShowAds (Amiga 41:07aa) and
 *			OpenAdsScreen (Amiga 41:0000). Keep the empty last row.
 *
 ******************************************************************************/
static int paper__open(
	int	  section,
	int * pFirst
) {
	int count = 1;
	paper__ads[1] = (paper__Ad) {
		.address = amiga_readU32(PAPER_DATA, PAPER_CARS),
		.lines = 3,
		.index = -1,
	};
	for (int16_t model = 0; model < STATE_MODEL_COUNT; model++) {
		int			 lines;
		const char * pText = hotdata_amigaAd(model, &lines);
		uint16_t	 at = (uint16_t)(STATE_MODELS + model * STATE_MODEL_SIZE);

		paper__ads[++count] =
			(paper__Ad) { pText, 0, lines, model, exe_readS16(at), true };
	}
	paper__ads[++count] = (paper__Ad) {
		.address = amiga_readU32(PAPER_DATA, PAPER_PARTS),
		.lines = 3,
		.index = -1,
	};
	for (int16_t part = 0; part < STATE_PARTS_COUNT; part++) {
		unsigned at = PAPER_RECORDS + part * 14;
		uint32_t address = amiga_readU32(PAPER_DATA, at + 8);
		int		 lines = amiga_readU16(PAPER_DATA, at + 12) >> 8;

		if (!address && !lines) {
			/* Record 43 contributes only its three-pixel separator. */
			paper__ads[++count] = (paper__Ad) { .index = -1 };
		} else if (amiga_readU16(PAPER_DATA, at + 4) != 0x122 && address &&
				   lines > 0 && lines <= 10) {
			paper__ads[++count] =
				(paper__Ad) { NULL,
							  address,
							  lines,
							  part,
							  (int16_t)amiga_readU16(PAPER_DATA, at),
							  false };
		}
	}
	int height = 190;
	int target = section == PAPER_USED_CARS ? 2 : 28;
	for (int item = 1; item <= target && item <= count; item++) {
		height += paper__ads[item].lines * 9 + 3;
		if (height >= 190) {
			*pFirst = item;
			height = paper__ads[item].lines * 9 + 3;
		}
	}
	return count;
}

/** ****************************************************************************
 *
 * \brief	Draw a page, including any partial last listing.
 *
 * \param	first			First item.
 * \param	count			Number of items.
 *
 * \return	First item for Next page.
 *
 * \details	Port of the drawing loop of RunAdsScreen (Amiga 41:00ba).
 *			A plus after a terminator continues at the last pen position.
 *
 ******************************************************************************/
static int paper__draw(
	int first,
	int count
) {
	plat_ImageHandle strips = paper__image(178);
	plat_drawImagePart(strips, 0, 0, 64, 190, 0, 0, NULL);
	plat_drawImagePart(strips, 64, 0, 64, 190, 256, 0, NULL);
	video_amigaUiColors(11);
	plat_fillRect(64, 0, 192, 190, globals_fillColor);
	int top = 0;
	int item = first;
	int row = 0;
	while (top <= 188) {
		const paper__Ad * pAd = &paper__ads[item];
		int				  start = top + 1;
		uint32_t		  address = pAd->address;
		const char *	  pText = pAd->pText;

		plat_fillRect(68, start, 184, 1, globals_textColor);
		top += 3;
		if (top >= 190) {
			break;
		}
		for (int line = 0; line < pAd->lines && top < 190; line++) {
			int left = 68;
			if (address) {
				pText = amigads_text(address);
			}
			while (pText) {
				left += screen_amigaText(left, top, pText, globals_textColor);
				size_t step = strlen(pText) + 1;
				if (address) {
					address += (uint32_t)step;
					pText = amigads_text(address);
				} else {
					pText += step;
				}
				if (!pText || *pText != '+') {
					break;
				}
				pText++;
				if (address) {
					address++;
				}
			}
			top += 9;
		}
		screen_amigaAdRow(
			row++, start, top >= 188 ? 189 : top + 1, pAd->index < 0 ? 0 : item
		);
		if (top > 188) {
			if (top < 194) {
				item = item == count ? 1 : item + 1;
			}
			break;
		}
		item = item == count ? 1 : item + 1;
	}
	while (row < 24) {
		screen_amigaAdRow(row++, 0, 0, 0);
	}
	screen_amigaBankroll();
	return item;
}

/** ****************************************************************************
 *
 * \brief	Show a stock car with its shadow, wheels and optional blower.
 *
 * \param	pAd				Car listing.
 *
 * \details	Port of preview paths of FUN_00221f10 (Amiga 33:1f10),
 *			FUN_00221cd6 (Amiga 33:1cd6) and FUN_00222012 (Amiga 33:2012).
 *
 ******************************************************************************/
static void paper__preview(
	const paper__Ad * pAd
) {
	int				model = pAd->index;
	int				at = STATE_MODELS + model * STATE_MODEL_SIZE;
	const uint8_t * pPos =
		exe_data((uint16_t)(STATE_MODEL_OFFSETS + 12 * model));
	int fitted = exe_readU16((uint16_t)(at + STATE_MODEL_FITTED));
	int wheel =
		amiga_readU16(PAPER_DATA, PAPER_WHEELS + 2 * ((fitted >> 4) & 3));
	int body =
		lib_indexFromAmigaId(exe_readU16((uint16_t)(at + STATE_MODEL_BODY)));
	const lib_Resource * pBody = lib_get(body);
	const lib_Resource * pTire = lib_get(lib_indexFromAmigaId(wheel));

	if (!pBody || !pTire) {
		return;
	}
	int width = pBody->width;
	int left = ((20 - (width + 12) / 16) / 2) * 16 + 2;
	int top = 134 - pBody->height;

	plat_fillRect(0, 63, 320, 82, (uint8_t)video_amigaNearestColor(0x333));
	plat_fillRect(left + 16, 130, width - 32, 4, 53);
	plat_ImageHandle shadow = screen_amigaMasked(lib_indexFromAmigaId(179));
	plat_ImageHandle tires = screen_amigaMasked(lib_indexFromAmigaId(wheel));
	for (int side = 0; side < 2; side++) {
		plat_drawImagePart(
			shadow,
			side * 16,
			0,
			16,
			4,
			left + side * (width - 16),
			130,
			NULL
		);
		plat_drawImagePart(
			tires,
			0,
			0,
			32,
			pTire->height,
			left + pPos[side],
			134 - pTire->height,
			NULL
		);
	}
	plat_imageDestroy(shadow);
	plat_imageDestroy(tires);
	plat_ImageHandle sprite = screen_amigaMasked(body);
	plat_drawImage(sprite, left, top);
	plat_imageDestroy(sprite);
	if (((fitted >> 8) & 7) == 2) {
		int parts = STATE_MODEL_PARTS + model * STATE_MODEL_SIZE;
		int blower = exe_readS16((uint16_t)(parts + STATE_PARTS_BLOWER));
		sprite = screen_amigaMasked(lib_indexFromAmigaId(blower));
		plat_drawImage(sprite, left + pPos[5], top + pPos[6]);
		plat_imageDestroy(sprite);
	}
	video_amigaUiColors(9);
	int title = (320 - screen_amigaText(-1, 0, pAd->pText, 0)) / 2;
	screen_amigaText(title, 136, pAd->pText, globals_textColor);
	screen_amigaSelect(6);
}

/** ****************************************************************************
 *
 * \brief	Show an insufficient funds or purchase message.
 *
 * \param	shortfall		Shortage in dollars, zero for success.
 *
 * \details	Port of single-line ShowBubble (Amiga 2:057c) and
 *			ShowMessage (Amiga 19:03ee).
 *
 ******************************************************************************/
static void paper__message(
	int shortfall
) {
	int			 entry = shortfall ? PAPER_SHORT : PAPER_BOUGHT;
	const char * pText = amigads_text(amiga_readU32(PAPER_DATA, entry));
	int			 bubble = amiga_readU16(PAPER_DATA, entry - 2);
	int			 base = PAPER_BUBBLES + 18 * bubble;
	int			 left = amiga_readU16(PAPER_DATA, base + 4);
	int			 top = amiga_readU16(PAPER_DATA, base + 6);
	int			 width = amiga_readU16(PAPER_DATA, base + 8);
	char		 line[80];

	if (!pText) {
		return;
	}
	const char * pDollar = strchr(pText, '$');
	if (shortfall && pDollar && strlen(pDollar) >= 6) {
		snprintf(
			line,
			sizeof line,
			"%.*s%d%s",
			(int)(pDollar - pText + 1),
			pText,
			shortfall,
			pDollar + 6
		);
		pText = line;
	}
	int				 picture = amiga_readU16(PAPER_DATA, base);
	plat_ImageHandle sprite = screen_amigaMasked(lib_indexFromAmigaId(picture));
	plat_drawImage(sprite, left, top);
	plat_imageDestroy(sprite);
	video_amigaUiColors(12);
	left += (width - screen_amigaText(-1, 0, pText, 0)) / 2;
	screen_amigaText(
		left,
		top + amiga_readU16(PAPER_DATA, base + 14),
		pText,
		globals_textColor
	);
	screen_amigaMessageWait();
}

/** ****************************************************************************
 *
 * \brief	Offer the selected item and retain its preview paint.
 *
 * \param	pAd				Selected listing.
 *
 * \return	True to leave the classifieds.
 *
 * \details	Port of the purchase loop of ShowAds (Amiga 41:07aa).
 *
 ******************************************************************************/
static bool paper__buy(
	const paper__Ad * pAd
) {
	const char * pTitle = pAd->car ? pAd->pText : amigads_text(pAd->address);
	const char * pPrompt =
		amigads_text(amiga_readU32(PAPER_DATA, PAPER_QUESTION));
	const char * pDollar = pPrompt ? strchr(pPrompt, '$') : NULL;
	char		 question[80];
	int16_t		 paint = -1;

	if (!pTitle || !pDollar) {
		return false;
	}
	snprintf(
		question,
		sizeof question,
		"%.*s%-3d ?",
		(int)(pDollar - pPrompt + 1),
		pPrompt,
		pAd->price
	);
	plat_copyRect(0, 1, 0, 0, 320, 190);
	for (;;) {
		screen_amigaBuy(pTitle, question, pAd->car);
		int event = screen_amigaSelect(5);
		plat_copyRect(1, 0, 0, 0, 320, 190);
		if (event == -20) {
			break;
		}
		if (event != -25 || !pAd->car) {
			return false;
		}
		if (paint < 0) {
			paint = random_next(13);
			video_amigaSetCarPaint(paint);
		}
		paper__preview(pAd);
		plat_copyRect(1, 0, 0, 0, 320, 190);
	}
	int money = (int)exe_readU32(STATE_MONEY);
	if (money < pAd->price) {
		paper__message(pAd->price - money);
		return false;
	}
	exe_writeU32(STATE_MONEY, (uint32_t)(money - pAd->price));
	screen_amigaBankroll();
	if (pAd->car) {
		uint16_t car = cars_create(pAd->index, pAd->price, 0);
		if (paint < 0) {
			paint = random_next(13);
		}
		*exe_data((uint16_t)(car + STATE_CAR_PAINT)) = (uint8_t)paint;
		paper__message(0);
		globals_gameTime += 600;
		return true;
	}
	cars_addSparePart(pAd->index, pAd->price);
	globals_gameTime += 300;
	return exe_readS16(STATE_PART_COUNT) > 130;
}

/** ****************************************************************************
 *
 * \brief	Navigate the circular list of classifieds.
 *
 * \param	section			Newspaper selection.
 *
 * \details	Port of ShowAds (Amiga 41:07aa) and the event loop of
 *			RunAdsScreen (Amiga 41:00ba).
 *
 ******************************************************************************/
static void paper__showAds(
	int section
) {
	int first = 1;
	int count = paper__open(section, &first);
	for (;;) {
		int next = paper__draw(first, count);
		int event = screen_amigaSelect(4);
		if (event == -3) {
			break;
		}
		if (event == -2) {
			first = next;
		} else if (event == -1) {
			int space = 189;
			do {
				first = first == 1 ? count : first - 1;
				space -= paper__ads[first].lines * 9 + 3;
			} while (space > 0);
		} else if (event > 0 && event <= count &&
				   paper__buy(&paper__ads[event])) {
			break;
		}
	}
	uint16_t car = exe_readU16(STATE_CAR);
	if (car) {
		video_amigaSetCarPaint(*exe_data((uint16_t)(car + STATE_CAR_PAINT)));
	}
}

/** ****************************************************************************
 *
 * \brief	Show the newspaper and dispatch its two classified sections.
 *
 * \details	Port of ShowNewspaper (Amiga 48:0038), GetDay (Amiga
 *			45:0000) and DrawDate (Amiga 45:00f8).
 *
 ******************************************************************************/
void paper_amigaShow(void) {
	int16_t day =
		globals_gameTime / 3600 > 91 ? 91 : (int16_t)(globals_gameTime / 3600);
	int16_t		 date;
	int			 month = calendar_date(day, &date);
	const char * pMonth =
		amigads_text(amiga_readU32(PAPER_DATA, PAPER_MONTHS + 4 * month));
	const char * pFormat = (const char *)amiga_data(PAPER_DATA, PAPER_DATE, 12);

	video_amigaFadeToBlack();
	globals_place = 5;
	plat_clearPage();
	plat_drawImage(paper__image(6), 0, 0);
	if (day != exe_readS16(PAPER_DAY)) {
		int16_t headline = random_next(5);
		if (headline == exe_readS16(PAPER_LAST)) {
			headline = random_next(5);
		}
		exe_writeU16(PAPER_LAST, (uint16_t)headline);
		exe_writeU16(PAPER_DAY, (uint16_t)day);
	}
	int entry = PAPER_HEADLINES + 2 * exe_readU16(PAPER_LAST);
	plat_drawImage(paper__image(amiga_readU16(PAPER_DATA, entry)), 0, 136);
	video_amigaUiColors(11);
	if (pMonth && pFormat && !memcmp(pFormat, "%s %d", 5) && !pFormat[11]) {
		char line[32];

		snprintf(line, sizeof line, "%s %d%s", pMonth, date, pFormat + 5);
		screen_amigaText(97, 121, line, globals_textColor);
	}
	screen_amigaBankroll();
	video_amigaSetScreen(0x400);
	video_amigaSetPointer(2);
	int section = screen_amigaSelect(3);
	if (section == PAPER_USED_CARS || section == PAPER_AUTO_PARTS) {
		paper__showAds(section);
	}
	globals_place = 0;
}
