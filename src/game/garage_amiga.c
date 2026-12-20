/** ****************************************************************************
 *
 * \file	garage_amiga.c
 *
 * \brief	Amiga mode: garage display, inventory and sales.
 *
 * \details	The Amiga partner of the 8087 code in garage.c
 * 			(docs/amiga.md, A3b).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/garage.h"

#include "game/amiga.h"
#include "game/amigads.h"
#include "game/calendar.h"
#include <stdio.h>
#include <string.h>
#include "game/cars.h"
#include "game/exe.h"
#include "game/globals.h"
#include "game/hotdata.h"
#include "game/lib.h"
#include "game/screen.h"
#include "game/video.h"
#include "platform/platform.h"
#include "game/random.h"
#include "game/state.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define GARAGE_AMIGA_WORN_OUT 10000 /**< Wear that leaves nothing. */
#define GARAGE_AMIGA_ENGINE	  0		/**< Kinds of parts. */
#define GARAGE_AMIGA_GEARBOX  1
#define GARAGE_AMIGA_CARB	  2
#define GARAGE_AMIGA_INTAKE	  3
#define GARAGE_AMIGA_TIRES	  4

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
 * \brief	The price a buyer pays for a spare part.
 *
 * \param	part			DS offset of the part record.
 *
 * \return	The price, a multiple of 5.
 *
 * \details	Part of SellSpareParts (Amiga 48:021c..02d0), the partner of
 * 			garage__partPrice. The base is the part record's own price
 * 			(the PC takes 100 for the stock engine; the Amiga's parts
 * 			table has 100 there). With c = (10000 - wear) / 100, engines
 * 			and transmissions fetch base * 9c / 1000 (the PC adds part
 * 			of the rest), carburetors and manifolds base * (70 + a
 * 			random 0..19) / 100, tires nothing, other kinds the base.
 *
 ******************************************************************************/
uint16_t garage_amigaPartPrice(
	uint16_t part
) {
	int32_t	 price = exe_readS16((uint16_t)(part + STATE_PART_PRICE));
	int16_t	 wear = exe_readS16((uint16_t)(part + STATE_PART_KIND));
	int16_t	 index = exe_readS16((uint16_t)(part + STATE_PART_VALUE));
	uint16_t entry = (uint16_t)(STATE_PARTS + index * 8);
	int8_t	 kind = (int8_t)*exe_data((uint16_t)(entry + STATE_PARTS_KIND));
	int32_t	 left = amiga_div32(
		 (int16_t)(GARAGE_AMIGA_WORN_OUT - wear),
		 100
	 );

	switch (kind & 7) {
		case GARAGE_AMIGA_ENGINE:
		case GARAGE_AMIGA_GEARBOX:
			price = amiga_div32(amiga_mul32(left * 9, price), 1000);
			break;

		case GARAGE_AMIGA_CARB:
		case GARAGE_AMIGA_INTAKE: {
			int16_t percent = (int16_t)(random_next(20) + 70);

			price = amiga_div32(amiga_mul32(percent, price), 100);
			break;
		}

		case GARAGE_AMIGA_TIRES:
			price = 0;
			break;

		default:
			break;
	}

	return (uint16_t)(amiga_div32(price, 5) * 5);
}

/** ****************************************************************************
 *
 * \brief	Draw the garage before selecting an action.
 *
 * \details	Entry and stationary car display of ShowGarage (Amiga 45:060c).
 *			The name is the first line of the model's ad. Screen zero
 *			centers it on the sign (FUN_000502ca, Amiga 4:02ca).
 *
 ******************************************************************************/
void garage_amigaShow(void) {
	uint16_t car = exe_readU16(STATE_CAR);

	globals_place = 1;
	video_amigaFadeToBlack();
	plat_clearPage();
	plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(366)), 0, 0);
	if (car) {
		video_amigaPaint = *exe_data((uint16_t)(car + STATE_CAR_PAINT));
	}
	screen_amigaBankroll();
	video_amigaSetScreen(8);
	if (car) {
		int			 model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));
		int			 lines;
		const char * pName = hotdata_amigaAd(model, &lines);

		video_amigaSetCarPaint(video_amigaPaint);
		cars_amigaDraw(-1, 152);
		video_amigaUiColors(11);
		int width = screen_amigaText(-1, 0, pName, 0);
		screen_amigaText(73 + (193 - width) / 2, 45, pName, globals_textColor);
	}
	video_amigaSetPointer(1);
}

/** ****************************************************************************
 *
 * \brief	Display the wall calendar with the current day marked.
 *
 * \details	Port of ShowCalendar (Amiga 45:0172), garage case.
 *
 ******************************************************************************/
void garage_amigaCalendar(void) {
	int day = (int)(globals_gameTime / 3600);

	if (day > 91) {
		day = 91;
	}

	int16_t date;
	int		month = calendar_date((int16_t)day, &date);
	int		week = (day + 21) / 7 - amiga_readU16(57, 0x432a + month * 2);
	int		left = amiga_readU16(57, 0x4320) + (day + 21) % 7 * 18;
	int		top = amiga_readU16(57, 0x4322 + month * 2) + week * 7;
	int		sheet = lib_indexFromAmigaId(month < 2 ? 321 : 320);

	plat_ImageHandle mark = screen_amigaMasked(lib_indexFromAmigaId(280));

	plat_copyRect(0, 1, 0, 0, 320, 200);
	plat_drawImage(screen_resourceImage(sheet), 80, 4);
	plat_drawImage(mark, 80 + left, 4 + top);
	plat_imageDestroy(mark);
	screen_amigaWaitKey(250);
	plat_copyRect(1, 0, 0, 0, 320, 200);
}

/** ****************************************************************************
 *
 * \brief	Select and fit a spare set of tires.
 *
 * \param	car				Active car record, zero if absent.
 *
 * \details	Port of ChangeTires (Amiga 45:10dc) and the tire filter
 *			of ListSpareParts (Amiga 45:0fc0).
 *
 ******************************************************************************/
void garage_amigaTires(
	uint16_t car
) {
	uint16_t items[STATE_PART_MAX];
	int		 count = 0;
	int		 selected = 0;
	char	 title[96];

	if (!car) {
		screen_amigaMessage(9, 0);
		return;
	}

	for (uint16_t part = exe_readU16(STATE_SPARE_PARTS);
		 part && count < STATE_PART_MAX;
		 part = exe_readU16((uint16_t)(part + STATE_PART_NEXT))) {
		int index = exe_readS16((uint16_t)(part + STATE_PART_VALUE));
		int kind = amiga_readU16(57, 0x371a + index * 14) & 7;
		if (kind == GARAGE_AMIGA_TIRES) {
			items[count++] = part;
		}
	}
	if (!count) {
		screen_amigaMessage(31, 0);
		return;
	}

	int action = screen_amigaList(
		SCREEN_AMIGA_TIRES, items, count, &selected, title
	);
	if (action != -3) {
		return;
	}

	cars_Parts before;
	cars_amigaReadParts(-1, &before);
	cars_fitPart(
		cars_takeSparePart(items[selected]),
		(uint16_t)(car + STATE_CAR_TIRES)
	);
	cars_amigaChangeTires(before.tires);
	globals_gameTime += 600;
}

/** ****************************************************************************
 *
 * \brief	Draw a fitted part and its condition.
 *
 * \param	part			Part record.
 * \param	slot			Row index before skipping empty slots.
 * \param	top				Text baseline origin.
 *
 * \details	Port of FUN_00050852 (Amiga 4:0852) and
 *			FormatWearPercent (Amiga 4:080a).
 *
 ******************************************************************************/
static void garage__amigaPart(
	uint16_t part,
	int		 slot,
	int		 top
) {
	int			 index = exe_readS16((uint16_t)(part + STATE_PART_VALUE));
	int			 wear = exe_readS16((uint16_t)(part + STATE_PART_KIND));
	const char * pName = amigads_text(amiga_readU32(57, 0x371c + index * 14));
	int			 left = 40 + amiga_readU16(57, 0x43d8 + slot * 2);

	if (pName) {
		screen_amigaText(left, top, pName, globals_textColor);
	}
	char		 line[32];
	const char * pCondition = screen_amigaWear(wear, line);
	if (pCondition) {
		screen_amigaText(220, top, pCondition, globals_textColor);
	}
}

/** ****************************************************************************
 *
 * \brief	Show the fitted parts, fuel and top speed on the clipboard.
 *
 * \param	car				Current car record.
 *
 * \details	Port of ShowCarInfo (Amiga 45:1260).
 *
 ******************************************************************************/
void garage_amigaInfo(
	uint16_t car
) {
	static const int offsets[] = {
		STATE_CAR_ENGINE,
		STATE_CAR_INTAKE,
		STATE_CAR_CARBS,
		STATE_CAR_CARBS + 2,
		STATE_CAR_CARBS + 4,
		STATE_CAR_GEARBOX,
		STATE_CAR_TIRES,
	};
	int			 top = 41;
	int			 speed = cars_isComplete(car, 1) ? cars_amigaMaxSpeed(-1) : 0;
	int			 gas = exe_readS16((uint16_t)(car + STATE_CAR_FUEL)) / 10;
	const char * pFuel = amigads_text(amiga_readU32(57, 0x440c));
	const char * pSpeed = amigads_text(amiga_readU32(57, 0x4424));
	const char * pMph = amigads_text(0x3a4428);
	const char * pGallons = amigads_text(0x3a4432);
	char		 line[48];

	plat_copyRect(0, 1, 37, 27, 246, 116);
	screen_amigaPanel(1, 40, 30, 240, 110, amiga_readU32(57, 0x43f0));
	for (int slot = 0; slot < 7; slot++) {
		uint16_t part = exe_readU16((uint16_t)(car + offsets[slot]));
		if (part) {
			garage__amigaPart(part, slot, top);
			top += 10;
		}
	}
	if (pFuel && pGallons && strlen(pGallons) >= 4) {
		snprintf(line, sizeof line, "%.5s %2d%s", pFuel, gas, pGallons + 4);
		screen_amigaText(40, top + 10, line, globals_textColor);
	}
	if (pSpeed && pMph && strlen(pMph) >= 4) {
		snprintf(line, sizeof line, "%.9s %3d%s", pSpeed, speed, pMph + 4);
		screen_amigaText(40, top + 30, line, globals_textColor);
	}
	screen_amigaSelect(6);
	plat_copyRect(1, 0, 37, 27, 246, 116);
}

/** ****************************************************************************
 *
 * \brief	Reject zero asking prices.
 *
 * \param	pName			Car title.
 * \param	pDigits			Retained asking price.
 *
 * \return	Price or -1 on cancel.
 *
 * \details	Input loops of OwnedCars (Amiga 48:0480).
 *
 ******************************************************************************/
static int garage__ask(
	const char * pName,
	char *		 pDigits
) {
	int price;
	do {
		price = screen_amigaPrice(pName, pDigits);
	} while (!price);
	return price;
}

/** ****************************************************************************
 *
 * \brief	Negotiate a car sale in two rounds.
 *
 * \param	car				Car record.
 * \param	pName			Car title.
 *
 * \return	Agreed price or zero.
 *
 * \details	OwnedCars and AskCounterOffer (Amiga 48:0480, 036a).
 *
 ******************************************************************************/
static int garage__amigaHaggle(
	uint16_t	 car,
	const char * pName
) {
	char	 digits[6] = { 0 };
	uint16_t price = exe_readU16((uint16_t)(car + STATE_CAR_PRICE));
	int		 limit = (int16_t)price * (75 + random_next(20)) / 100;
	int		 offer = limit;
	int		 asked = garage__ask(pName, digits);

	if (asked < 0) {
		return 0;
	}
	if (asked > (int16_t)price * 115 / 100) {
		screen_amigaMessage(10, 0);
		return 0;
	}
	if (asked > price) {
		screen_amigaMessage(11, 0);
		asked = garage__ask(pName, digits);
		if (asked < 0) {
			return 0;
		}
		if (asked > price) {
			screen_amigaMessage(12, 0);
			return 0;
		}
	}
	for (int round = 0; round < 2 && asked > offer; round++) {
		offer = limit * ((round ? 91 : 85) + random_next(5)) / 100;
		if (offer < asked) {
			if (offer % 5) {
				offer -= offer % 5;
				if (!offer) {
					offer = 5;
				}
			}
			if (screen_amigaOffer(pName, 14, offer)) {
				asked = offer;
			}
		}
		if (asked > offer) {
			asked = garage__ask(pName, digits);
			if (asked < 0) {
				return 0;
			}
		}
	}
	if (offer < (uint16_t)(asked * 9) / 10) {
		screen_amigaMessage(13, 0);
		return 0;
	}
	screen_amigaMessage((uint16_t)(asked * 2) < price ? 15 : 16, 0);
	return asked;
}

/** ****************************************************************************
 *
 * \brief	Manage spare parts or owned cars, active car first.
 *
 * \param	cars			True for screen 9, false for screen 7.
 *
 * \details	SellSpareParts and OwnedCars (Amiga 48:0126, 0480).
 *
 ******************************************************************************/
void garage_amigaList(
	bool cars
) {
	uint16_t items[STATE_PART_MAX];
	int		 selected = 0;
	uint16_t head = cars ? STATE_STORED_CARS : STATE_SPARE_PARTS;
	int		 link = cars ? STATE_CAR_NEXT : STATE_PART_NEXT;

	for (;;) {
		uint16_t active = cars ? exe_readU16(STATE_CAR) : 0;
		int		 count = 0;
		char	 title[96];

		if (active) {
			items[count++] = active;
		}
		for (uint16_t item = exe_readU16(head); item && count < STATE_PART_MAX;
			 item = exe_readU16((uint16_t)(item + link))) {
			items[count++] = item;
		}
		if (!count) {
			screen_amigaMessage(cars ? 8 : 4, 0);
			return;
		}
		if (selected >= count) {
			selected = count - 1;
		}
		screen_AmigaList mode =
			cars ? SCREEN_AMIGA_CARS : SCREEN_AMIGA_SPARES;
		int action = screen_amigaList(mode, items, count, &selected, title);
		if (action == (cars ? -3 : -4)) {
			return;
		}

		uint16_t item = items[selected];
		uint16_t previous = head;
		if (selected > (active ? 1 : 0)) {
			previous = (uint16_t)(items[selected - 1] + link);
		}
		uint16_t next = exe_readU16((uint16_t)(item + link));
		if (cars && action == -1) {
			if (item == active) {
				screen_amigaMessage(17, 0);
				return;
			}
			exe_writeU16(previous, next);
			if (active) {
				exe_writeU16((uint16_t)(active + link), exe_readU16(head));
				exe_writeU16(head, active);
			}
			exe_writeU16((uint16_t)(item + link), 0);
			exe_writeU16(STATE_CAR, item);
			garage_amigaShow();
			return;
		}

		int price;
		if (cars) {
			plat_copyRect(0, 2, 36, 132, 248, 48);
			price = garage__amigaHaggle(item, title);
			plat_copyRect(2, 0, 36, 132, 248, 48);
			if (!price) {
				continue;
			}
		} else {
			price = garage_amigaPartPrice(item);
			if (!screen_amigaOffer(title, price ? 6 : 7, price)) {
				continue;
			}
		}
		globals_gameTime += cars ? 1200 : 600;
		exe_writeU32(STATE_MONEY, exe_readU32(STATE_MONEY) + (uint32_t)price);
		if (item == active) {
			exe_writeU16(STATE_CAR, 0);
			cars_destroyCar(item, 0);
			garage_amigaShow();
		} else {
			exe_writeU16(previous, next);
			if (cars) {
				cars_destroyCar(item, 0);
			} else {
				cars_freePart(item);
			}
			screen_amigaBankroll();
		}
	}
}
