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
#include "game/effects.h"
#include "game/exe.h"
#include "game/globals.h"
#include "game/hotdata.h"
#include "game/input.h"
#include "game/lib.h"
#include "game/music.h"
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

#define GARAGE_AMIGA_WORN_OUT  10000 /**< Wear that leaves nothing. */
#define GARAGE_AMIGA_ENGINE	   0	 /**< Kinds of parts. */
#define GARAGE_AMIGA_GEARBOX   1
#define GARAGE_AMIGA_CARB	   2
#define GARAGE_AMIGA_INTAKE	   3
#define GARAGE_AMIGA_TIRES	   4

#define GARAGE_AMIGA_BAY_RIGHT 214 /**< Right edge of the 00200a8c surface. */
#define GARAGE_AMIGA_WIRES	   6   /**< Wires, after the six bolts. */

#define GARAGE_AMIGA_CHOP	   0x438a /**< Screen 16 titles in hunk 57. */
#define GARAGE_AMIGA_REBUILD   0x43a2
#define GARAGE_AMIGA_STRIP	   0x43ba
#define GARAGE_AMIGA_RESTORE   0x43d4

/* A step of SlideSprite (Amiga 00200000) in hundredths of a frame. */
#define GARAGE_AMIGA_STEP_NARROW 150 /**< Sprite within one word. */
#define GARAGE_AMIGA_STEP_LEAST	 211
#define GARAGE_AMIGA_STEP_BASE	 170
#define GARAGE_AMIGA_STEP_WORD	 14
#define GARAGE_AMIGA_STEP_AREA	 20 /**< Per word of the visible rows / 100. */

/* Frames the original spends loading and drawing, see docs/amiga.md. */
#define GARAGE_AMIGA_WAIT_DROP		   1  /**< Before a bolt falls. */
#define GARAGE_AMIGA_WAIT_BOLT		   5  /**< Before a bolt comes in. */
#define GARAGE_AMIGA_WAIT_NEXT		   0  /**< More after a part or bolt. */
#define GARAGE_AMIGA_WAIT_NEXT_GEARBOX 2  /**< The same in the gearbox. */
#define GARAGE_AMIGA_WAIT_WIRES		   2  /**< Before the wires of an engine. */
#define GARAGE_AMIGA_WAIT_FIT_ENGINE   28 /**< Before a part comes in. */
#define GARAGE_AMIGA_WAIT_FIT_INTAKE   10
#define GARAGE_AMIGA_WAIT_FIT_CARB	   5
#define GARAGE_AMIGA_WAIT_FIT_GEARBOX  19
#define GARAGE_AMIGA_WAIT_FREE_ENGINE  30 /**< Before a free part is gone. */
#define GARAGE_AMIGA_WAIT_FREE_INTAKE  62
#define GARAGE_AMIGA_WAIT_FREE_CARB	   66
#define GARAGE_AMIGA_WAIT_FREE_GEARBOX 20
#define GARAGE_AMIGA_WAIT_TONE		   6 /**< Pause of the tone before it. */

/* PaintCar (Amiga 45:0992). */
#define GARAGE_AMIGA_PAINT_SCREEN 14  /**< Paint buttons. */
#define GARAGE_AMIGA_PAINT_LEFT	  148 /**< GetScreenBounds of screen 14. */
#define GARAGE_AMIGA_PAINT_TOP	  126
#define GARAGE_AMIGA_PAINT_WIDTH  164
#define GARAGE_AMIGA_PAINT_HEIGHT 36
#define GARAGE_AMIGA_PAINT_COLORS 0x42fc /**< Color 31 of each paint. */
#define GARAGE_AMIGA_PAINT_LAST	  12	 /**< Highest paint offered. */
#define GARAGE_AMIGA_PAINT_ENTRY  31	 /**< Register showing the choice. */
#define GARAGE_AMIGA_PAINT_COST	  20	 /**< Dollars. */

/* ApplySticker (Amiga 45:0d10). */
#define GARAGE_AMIGA_STICKER_SCREEN 12	/**< Sticker sheet hotspots. */
#define GARAGE_AMIGA_STICKER_SHEET	281 /**< Picture 0x119. */
#define GARAGE_AMIGA_STICKER_LEFT	24	/**< Saved and sheet rectangle. */
#define GARAGE_AMIGA_STICKER_TOP	11
#define GARAGE_AMIGA_STICKER_WIDTH	264
#define GARAGE_AMIGA_STICKER_HEIGHT 69
#define GARAGE_AMIGA_STICKER_EVENT	(-30)  /**< Minus the sticker number. */
#define GARAGE_AMIGA_STICKER_COST	5	   /**< Dollars. */
#define GARAGE_AMIGA_STICKER_MASK	0xe0   /**< Body bits kept with it. */
#define GARAGE_AMIGA_SIGN			0x1cd8 /**< Sign of screen 0 (hunk 57). */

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

static void garage__paintSample(
	int16_t paint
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
 * \brief	The price a buyer pays for a spare part.
 *
 * \param	part			DS offset of the part record.
 *
 * \return	The price, a multiple of 5.
 *
 * \details	Part of SellSpareParts (Amiga 48:021c..02d0), the partner of
 * 			garage_partPrice. The base is the part record's own price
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
 * \param	mode			GARAGE_AMIGA_DRIVE_IN, GARAGE_AMIGA_PARKED or
 *							GARAGE_SWITCH_CAR (no fade, car drives in).
 *
 * \details	Entry of ShowGarage (Amiga 45:060c). It draws nothing when
 *			the summer is over or the game has ended. Mode 2 without a car
 *			takes the first stored car and lets it drive in. Modes 1
 *			and 3 call DrawCar mode 1 (cars_amigaDriveIn) after the
 *			screen is shown; mode 2 draws the car at rest first. The
 *			name is the first line of the model's ad. Screen zero
 *			centers it on the sign (FUN_000502ca, Amiga 4:02ca).
 *
 ******************************************************************************/
void garage_amigaShow(
	int16_t mode
) {
	calendar_checkEnd();

	if (globals_endFlags) {
		return;
	}

	uint16_t car = exe_readU16(STATE_CAR);
	uint16_t stored = exe_readU16(STATE_STORED_CARS);
	bool	 fade =
		mode == GARAGE_AMIGA_DRIVE_IN || mode == GARAGE_AMIGA_PARKED;

	globals_place = 1;
	if (mode == GARAGE_AMIGA_PARKED && !car && stored) {
		car = stored;
		exe_writeU16(STATE_CAR, car);
		exe_writeU16(
			STATE_STORED_CARS, exe_readU16((uint16_t)(car + STATE_CAR_NEXT))
		);
		/* The Amiga keeps the link; the port's active car has none. */
		exe_writeU16((uint16_t)(car + STATE_CAR_NEXT), 0);
		mode = GARAGE_AMIGA_DRIVE_IN;
	}
	if (fade) {
		video_amigaSetPointer(0);
		video_amigaFadeToBlack();
		plat_clearPage();
		plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(366)), 0, 0);
	}
	if (car) {
		video_amigaPaint = *exe_data((uint16_t)(car + STATE_CAR_PAINT));
	}
	if (fade) {
		/* AmigaShowPalette(0) of AmigaSetScreen(8) sets them first. */
		video_amigaSetStatusColors(0);
		screen_amigaBankroll();
	}
	if (mode == GARAGE_AMIGA_DRIVE_IN || (fade && !car)) {
		video_amigaSetScreen(8);
	}
	if (car && mode != GARAGE_KEEP) {
		int			 model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));
		int			 lines;
		const char * pName = hotdata_amigaAd(model, &lines);

		video_amigaSetCarPaint(video_amigaPaint);
		if (mode == GARAGE_AMIGA_PARKED) {
			cars_amigaDraw(-1, CARS_AMIGA_FLOOR);
			video_amigaSetScreen(8);
		} else {
			garage__paintSample(video_amigaPaint);
			music_amigaAllow(true);
			cars_amigaDriveIn();
		}
		video_amigaUiColors(11);
		int width = screen_amigaText(-1, 0, pName, 0);
		screen_amigaText(73 + (193 - width) / 2, 45, pName, globals_textColor);
	}
	video_amigaSetPointer(1);
}

/** ****************************************************************************
 *
 * \brief	Strip or restore a bumper, chop or rebuild the roof.
 *
 * \param	car				Current car record.
 * \param	mod				Body bit in the port's car word.
 *
 * \details	Port of ModifyBody (Amiga 45:0b10). The garage hotspots
 * 			are active only with a car present.
 *
 ******************************************************************************/
void garage_amigaModifyBody(
	uint16_t car,
	uint16_t mod
) {
	int		 model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));
	int		 parts = STATE_MODEL_PARTS + model * STATE_MODEL_SIZE;
	uint16_t address = (uint16_t)(car + STATE_CAR_UNKNOWN_24);
	uint16_t mods = exe_readU16(address);
	bool	 roof = mod == CARS_MOD_ROOF;
	int		 field = STATE_PARTS_FRONT;
	uint32_t price = roof ? 70 : 15;
	uint32_t money = exe_readU32(STATE_MONEY);
	int		 title;

	if (roof) {
		field = STATE_PARTS_ROOF;
		title = (mods & mod) ? GARAGE_AMIGA_REBUILD : GARAGE_AMIGA_CHOP;
	} else {
		if (mod == CARS_MOD_REAR) {
			field = STATE_PARTS_REAR;
		}
		title = (mods & mod) ? GARAGE_AMIGA_RESTORE : GARAGE_AMIGA_STRIP;
	}
	if (!exe_readU16((uint16_t)(parts + field))) {
		screen_amigaMessage(roof ? 32 : 33, 0);
		return;
	}
	if (money < price) {
		screen_amigaMessage(34, 0);
		return;
	}
	if (!screen_amigaBody(amiga_readU32(57, title))) {
		return;
	}

	exe_writeU16(address, mods ^ mod);
	plat_drawImagePart(
		screen_resourceImage(lib_indexFromAmigaId(366)),
		0,
		73,
		320,
		79,
		0,
		73,
		NULL
	);
	cars_amigaDraw(-1, CARS_AMIGA_FLOOR);
	effects_amigaRemovePart();
	calendar_spend(roof ? CALENDAR_ROOF : CALENDAR_BUMPER);
	exe_writeU32(STATE_MONEY, money - price);
	screen_amigaBankroll();
}

/** ****************************************************************************
 *
 * \brief	Choose a sticker and wipe it onto the car door.
 *
 * \param	car				Active car record, zero if absent.
 *
 * \details	Port of ApplySticker (Amiga 45:0d10). Sheet 281 covers the
 *			saved rectangle while screen 12 waits in 3000-unit polls.
 *			Events -31..-38 (jump table 45:0ddc) select stickers 1..8
 *			and replace the old one in the low five bits of the PC
 *			field +0x25 (the Amiga upper nibble of +0x2e). Skip it
 *			(-22) and other events change nothing. The wipe adds 300
 *			clock units (the PC 0x222) and costs $5. The pointer stays
 *			during the wipe. Clicks are lost, as the original closes the
 *			window messages before it.
 *
 ******************************************************************************/
void garage_amigaSticker(
	uint16_t car
) {
	int16_t event;

	if (!car) {
		screen_amigaMessage(9, 0);
		return;
	}
	if (exe_readU32(STATE_MONEY) < GARAGE_AMIGA_STICKER_COST) {
		screen_amigaMessage(22, 0);
		return;
	}

	plat_copyRect(
		0,
		2,
		GARAGE_AMIGA_STICKER_LEFT,
		GARAGE_AMIGA_STICKER_TOP,
		GARAGE_AMIGA_STICKER_WIDTH,
		GARAGE_AMIGA_STICKER_HEIGHT
	);
	plat_drawImage(
		screen_resourceImage(lib_indexFromAmigaId(GARAGE_AMIGA_STICKER_SHEET)),
		GARAGE_AMIGA_STICKER_LEFT,
		GARAGE_AMIGA_STICKER_TOP
	);
	do {
		event = screen_amigaPoll(GARAGE_AMIGA_STICKER_SCREEN, 3000, 0);
	} while (!event);
	plat_copyRect(
		2,
		0,
		GARAGE_AMIGA_STICKER_LEFT,
		GARAGE_AMIGA_STICKER_TOP,
		GARAGE_AMIGA_STICKER_WIDTH,
		GARAGE_AMIGA_STICKER_HEIGHT
	);

	int16_t sticker = (int16_t)(GARAGE_AMIGA_STICKER_EVENT - event);
	if (sticker < 1 || sticker > HOTDATA_AMIGA_STICKER_COUNT) {
		screen_amigaPollEnd();
		return;
	}

	uint8_t * pFlags = exe_data((uint16_t)(car + STATE_CAR_FLAGS));

	*pFlags = (uint8_t)((*pFlags & GARAGE_AMIGA_STICKER_MASK) | sticker);
	cars_amigaWipeSticker(sticker);
	screen_amigaPollEnd();
	calendar_spend(CALENDAR_STICKER);
	exe_writeU32(
		STATE_MONEY, exe_readU32(STATE_MONEY) - GARAGE_AMIGA_STICKER_COST
	);
	screen_amigaBankroll();
}

/** ****************************************************************************
 *
 * \brief	Display the wall calendar with the current day marked.
 *
 * \param	keepOpen		False: wait for a key or click and restore the
 *							garage. True: leave the calendar on the screen.
 *
 * \details	Port of ShowCalendar (Amiga 45:0172). From the garage it
 *			does not open once the game has ended.
 *
 ******************************************************************************/
void garage_amigaCalendar(
	bool keepOpen
) {
	calendar_checkEnd();

	if (!keepOpen && globals_endFlags) {
		return;
	}

	int		day = calendar_day();
	int16_t date;
	int		month = calendar_date((int16_t)day, &date);
	int		week = (day + 21) / 7 - amiga_readU16(57, 0x432a + month * 2);
	int		left = amiga_readU16(57, 0x4320) + (day + 21) % 7 * 18;
	int		top = amiga_readU16(57, 0x4322 + month * 2) + week * 7;
	int		sheet = lib_indexFromAmigaId(month < 2 ? 321 : 320);

	plat_ImageHandle mark = screen_amigaMasked(lib_indexFromAmigaId(280));

	if (!keepOpen) {
		plat_copyRect(0, 1, 0, 0, 320, 200);
	}

	plat_drawImage(screen_resourceImage(sheet), 80, 4);
	plat_drawImage(mark, 80 + left, 4 + top);
	plat_imageDestroy(mark);

	if (!keepOpen) {
		screen_amigaShowStatus(NULL);
		screen_amigaWaitKey(250);
		plat_copyRect(1, 0, 0, 0, 320, 200);
	}
}

/** ****************************************************************************
 *
 * \brief	Collect spares in inventory order.
 *
 * \param	kind			Part kind.
 * \param	pItems			Space for STATE_PART_MAX offsets.
 *
 * \return	Number of matching parts.
 *
 * \details	Port of ListSpareParts (Amiga 45:0fc0), kind filter.
 *
 ******************************************************************************/
static int garage__spares(
	int		   kind,
	uint16_t * pItems
) {
	int count = 0;

	for (uint16_t part = exe_readU16(STATE_SPARE_PARTS);
		 part && count < STATE_PART_MAX;
		 part = exe_readU16((uint16_t)(part + STATE_PART_NEXT))) {
		int index = exe_readS16((uint16_t)(part + STATE_PART_VALUE));
		if ((amiga_readU16(57, 0x371a + index * 14) & 7) == kind) {
			pItems[count++] = part;
		}
	}
	return count;
}

/** ****************************************************************************
 *
 * \brief	Time of one step of SlideSprite.
 *
 * \param	words			Words a row of the sprite touches.
 * \param	rows			Visible rows of the sprite.
 *
 * \return	Hundredths of a frame.
 *
 * \details	The original composes each step off screen and swaps the
 *			pages (Amiga 4:07f0), so a step takes as long as its blits.
 *			Fitted to Copperline captures, see docs/amiga.md.
 *
 ******************************************************************************/
static int garage__slideCost(
	int words,
	int rows
) {
	if (words < 2) {
		return GARAGE_AMIGA_STEP_NARROW;
	}

	int cost = GARAGE_AMIGA_STEP_BASE + words * GARAGE_AMIGA_STEP_WORD +
		words * rows * GARAGE_AMIGA_STEP_AREA / 100;

	return cost > GARAGE_AMIGA_STEP_LEAST ? cost : GARAGE_AMIGA_STEP_LEAST;
}

/** ****************************************************************************
 *
 * \brief	Move a masked sprite within the panel.
 *
 * \param	image			Masked picture.
 * \param	width			Sprite width.
 * \param	height			Sprite height.
 * \param	left			Screen column.
 * \param	top				Initial row.
 * \param	end				Final row.
 * \param	first			Top clipping row.
 * \param	limit			Bottom clipping boundary.
 *
 * \details	Port of SlideSprite (Amiga 00200000). The last step stays as
 *			long as the others.
 *
 ******************************************************************************/
static void garage__slide(
	plat_ImageHandle image,
	int				 width,
	int				 height,
	int				 left,
	int				 top,
	int				 end,
	int				 first,
	int				 limit
) {
	int words = ((left & 15) + width + 15) >> 4;
	int due = 0;

	plat_copyRect(0, 1, left, first, width, limit - first);
	for (;;) {
		int skip = top < first ? first - top : 0;
		int rows = top + height > limit ? limit - top : height;

		plat_copyRect(1, 0, left, first, width, limit - first);
		if (rows > skip) {
			plat_drawImagePart(
				image, 0, skip, width, rows - skip, left, top + skip, NULL
			);
		}
		due += garage__slideCost(words, rows > skip ? rows - skip : 0);
		screen_amigaWaitRetraces((int16_t)(due / 100));
		due %= 100;
		if (top == end) {
			break;
		}
		if (end - top == 1 || top - end == 1) {
			top = end;
		} else {
			top += end > top ? 2 : -2;
		}
	}
	plat_copyRect(1, 0, left, first, width, limit - first);
}

/** ****************************************************************************
 *
 * \brief	Draw the transmission or a failed fitting attempt.
 *
 * \param	picture			Amiga picture number.
 * \param	slide			Animate installation.
 * \param	wrong			Incompatible part.
 *
 * \details	Port of DrawTransmission (Amiga 00200356).
 *
 ******************************************************************************/
static void garage__gearbox(
	int	 picture,
	bool slide,
	bool wrong
) {
	int					 index = lib_indexFromAmigaId(picture);
	const lib_Resource * pGear = lib_get(index);
	plat_ImageHandle	 image = screen_amigaMasked(index);
	int					 left = (wrong ? 183 : 207) - pGear->width;
	int					 top = 130 - pGear->height;

	if (slide) {
		screen_amigaWaitRetraces(GARAGE_AMIGA_WAIT_FIT_GEARBOX);
		garage__slide(
			image, pGear->width, pGear->height, left - 8, 148, top, 14, 148
		);
	}
	plat_drawImage(image, left, top);
	plat_imageDestroy(image);
}

/** ****************************************************************************
 *
 * \brief	Draw or drop one bolt over the bare transmission.
 *
 * \param	bolt			Upper or lower bolt.
 * \param	level			Exposed length index.
 * \param	move			Animate insertion or removal.
 *
 * \details	Port of DrawBolt and DropBolt (Amiga 00200192, 0020029e).
 *
 ******************************************************************************/
static void garage__bolt(
	int	 bolt,
	int	 level,
	bool move
) {
	int				 top = amiga_readU16(57, 0x3bbe + bolt * 2) + 10;
	int				 width = amiga_readU16(57, 0x3bc6 + level * 2);
	plat_ImageHandle image = screen_amigaMasked(lib_indexFromAmigaId(287));

	if (move) {
		if (!level) {
			effects_amigaBolt();
		}

		screen_amigaWaitRetraces(
			level ? GARAGE_AMIGA_WAIT_BOLT : GARAGE_AMIGA_WAIT_DROP
		);
		garage__slide(
			image, 16, 7, 191, level ? 7 : top, level ? top : 148, 14, 148
		);
	}
	if (level) {
		int left = 191 + amiga_readU16(57, 0x3bc6) - width;
		plat_drawImagePart(image, 0, 0, width, 7, left, top, NULL);
	}
	plat_imageDestroy(image);
}

/** ****************************************************************************
 *
 * \brief	Select a replacement and try it against the engine.
 *
 * \param	slot			Transmission slot.
 * \param	model			Car model.
 *
 * \return	Installed picture number or zero on cancellation.
 *
 * \details	Part of ChangeTransmission (Amiga 00300024).
 *
 ******************************************************************************/
static int garage__fitGearbox(
	uint16_t slot,
	int		 model
) {
	uint16_t items[STATE_PART_MAX];
	int		 count = garage__spares(GARAGE_AMIGA_GEARBOX, items);
	char	 title[96];

	if (!count) {
		screen_amigaMessage(24, 0);
		return 0;
	}
	for (;;) {
		int selected = 0;
		int action = screen_amigaList(
			SCREEN_AMIGA_FIT, items, count, &selected, title
		);
		if (action != -3) {
			return 0;
		}
		if (exe_readU16(slot)) {
			screen_amigaMessage(23, 0);
			return 0;
		}

		uint16_t part = items[selected];
		int		 index = exe_readS16((uint16_t)(part + STATE_PART_VALUE));
		int		 picture = amiga_readU16(57, 0x3718 + index * 14);
		int		 flags = amiga_readU16(57, 0x371a + index * 14);

		if (flags & hotdata_amigaMakeMask(model)) {
			cars_fitPart(cars_takeSparePart(part), slot);
			effects_amigaSlide(true);
			garage__gearbox(picture, true, false);
			effects_amigaSlide(false);
			effects_amigaPartDone();
			calendar_spend(CALENDAR_GEARBOX);
			return picture;
		}
		garage__gearbox(picture, true, true);
		screen_amigaMessage(25, 0);
		plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(282)), 32, 10);
		calendar_spend(CALENDAR_GEARBOX_MISFIT);
	}
}

/** ****************************************************************************
 *
 * \brief	Run the transmission panel and its two bolt controls.
 *
 * \param	car				Active car offset.
 *
 * \details	Port of ChangeTransmission (Amiga 00300024), ShowTransmission
 *			(002004ac) and ClearTransmissionPanel (0020047c).
 *
 ******************************************************************************/
void garage_amigaTransmission(
	uint16_t car
) {
	uint16_t		 slot = (uint16_t)(car + STATE_CAR_GEARBOX);
	uint16_t		 part = exe_readU16(slot);
	int				 model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));
	uint8_t *		 pLevel = exe_data((uint16_t)(car + STATE_CAR_WEAR));
	bool			 loosen[2] = { pLevel[0] > 1, pLevel[1] > 1 };
	plat_ImageHandle panel = screen_resourceImage(lib_indexFromAmigaId(282));
	int				 picture = 0;

	plat_copyRect(0, 3, 0, 0, 320, 190);
	plat_drawImage(panel, 32, 10);
	if (part) {
		int index = exe_readS16((uint16_t)(part + STATE_PART_VALUE));
		picture = amiga_readU16(57, 0x3718 + index * 14);
		garage__gearbox(picture, false, false);
		for (int bolt = 0; bolt < 2; bolt++) {
			garage__bolt(bolt, pLevel[bolt], false);
		}
	}

	for (;;) {
		int action = screen_amigaSelect(13);
		if (action == -1) {
			break;
		}
		if (action == -2) {
			int fit = garage__fitGearbox(slot, model);
			if (fit) {
				picture = fit;
				for (int bolt = 1; bolt >= 0; bolt--) {
					loosen[bolt] = false;
					pLevel[bolt] = 1;
					effects_amigaBoltTurn(true);
					screen_amigaWaitRetraces(GARAGE_AMIGA_WAIT_NEXT_GEARBOX);
					garage__bolt(bolt, 1, true);
					effects_amigaBoltTurn(false);
					effects_amigaBoltDone();
				}
			}
			continue;
		}
		if (!picture || action < 1 || action > 2) {
			continue;
		}

		int bolt = action - 1;
		if (loosen[bolt]) {
			if (--pLevel[bolt] < 2) {
				pLevel[bolt] = 0;
				loosen[bolt] = false;
			}
		} else if (pLevel[bolt] == 3) {
			loosen[bolt] = true;
			continue;
		} else {
			pLevel[bolt]++;
		}

		bool ends = pLevel[bolt] < 2;

		if (ends) {
			effects_amigaBoltTurn(true);
		}
		plat_drawImage(panel, 32, 10);
		garage__gearbox(picture, false, false);
		garage__bolt(1 - bolt, pLevel[1 - bolt], false);
		garage__bolt(bolt, pLevel[bolt], ends);

		if (ends) {
			effects_amigaBoltTurn(false);
			effects_amigaBoltDone();
		} else {
			effects_amigaBolt();
		}

		if (!pLevel[0] && !pLevel[1]) {
			screen_amigaWaitRetraces(GARAGE_AMIGA_WAIT_FREE_GEARBOX);
			plat_drawImage(panel, 32, 10);
			calendar_spend(CALENDAR_GEARBOX);
			picture = 0;
			cars_removePart(slot);
			effects_amigaRemovePart();
		}
	}
	plat_copyRect(3, 0, 0, 0, 320, 190);
}

/** ****************************************************************************
 *
 * \brief	Draw a masked engine part at its bottom anchor.
 *
 * \param	picture			Amiga resource number.
 * \param	left			Screen column.
 * \param	bottom			First row below the part.
 *
 * \details	Static placement from PC_1f38_3a58 (Amiga 00200870).
 *
 ******************************************************************************/
static void garage__hoodPart(
	int picture,
	int left,
	int bottom
) {
	int					 index = lib_indexFromAmigaId(picture);
	const lib_Resource * pPart = lib_get(index);

	if (pPart) {
		plat_ImageHandle image = screen_amigaMasked(index);

		plat_drawImage(image, left, bottom - pPart->height);
		plat_imageDestroy(image);
	}
}

/** ****************************************************************************
 *
 * \brief	Map one Amiga bolt to the shared car record.
 *
 * \param	car				Active car record.
 * \param	bolt			Zero-based bolt number.
 *
 * \return	Level byte, first of a pair for carburetors.
 *
 ******************************************************************************/
static uint8_t * garage__hoodLevel(
	uint16_t car,
	int		 bolt
) {
	int offset = bolt < 3 ? STATE_CAR_WEAR + 2 + bolt
						  : STATE_CAR_CARB_WEAR + (bolt - 3) * 2;

	return exe_data((uint16_t)(car + offset));
}

/** ****************************************************************************
 *
 * \brief	Draw the six possible bolts and the ignition wires.
 *
 * \param	car				Active car record.
 * \param	pPictures		Engine, intake and three carburetors.
 * \param	layout			Intake subtype.
 * \param	moving			Changed bolt, GARAGE_AMIGA_WIRES or -1 for all.
 *
 * \details	Port of PC_1f38_35e4 (Amiga 0020061c), PC_1f38_3697 (002006ba)
 *			PC_1f38_37fc (002007a6), PC_1f38_40ca (00200c6c) and
 *			PC_1f38_3d1c (002009c8). A change restores and draws only
 *			its own rectangle, so a carburetor fitted later keeps
 *			covering the edge of its neighbor's bolt.
 *
 ******************************************************************************/
static void garage__hoodBolts(
	uint16_t	car,
	const int * pPictures,
	int			layout,
	int			moving
) {
	int engine = (pPictures[0] - 290) * 4;

	int wires = (int8_t)*exe_data((uint16_t)(car + STATE_CAR_UNKNOWN_1F));

	plat_ImageHandle image = screen_amigaMasked(lib_indexFromAmigaId(295));

	for (int bolt = 0; bolt < 6; bolt++) {
		int level = *garage__hoodLevel(car, bolt);
		int left = 0;
		int bottom = 0;

		screen_amigaHoodBox(bolt, 0, 0, 0, 0);
		if (!pPictures[0]) {
			continue;
		}
		if (!bolt) {
			left = amiga_readU16(57, 0x3bda + engine);
			bottom = amiga_readU16(57, 0x3bdc + engine);
		} else if (bolt < 3) {
			if (!pPictures[1]) {
				continue;
			}
			bool narrow = pPictures[1] == 333 || pPictures[1] == 334;

			int right = narrow ? 131 : 153;

			left = bolt == 1 ? 74 : right;
			bottom = 75;
		} else {
			int carb = pPictures[bolt - 1] - 326;
			int spot = amiga_readU16(57, 0x4486 + layout * 6 + (bolt - 3) * 2);

			if (!spot || carb < 0 || carb > 2) {
				continue;
			}
			if (!layout && !engine) {
				spot = 4;
			}
			left = amiga_readU16(57, 0x3bfe + (spot - 4) * 4) +
				amiga_readU16(57, 0x3c26 + carb * 4);
			bottom = amiga_readU16(57, 0x3c00 + (spot - 4) * 4) +
				(int16_t)amiga_readU16(57, 0x3c28 + carb * 4);
		}
		left += 24;
		screen_amigaHoodBox(bolt, left - 2, bottom - 13, 5, 15);
		if (moving >= 0 && bolt != moving) {
			continue;
		}
		if (bolt == moving) {
			plat_copyRect(2, 0, left, bottom - 13, 8, 13);
		}
		if (bolt == moving && level < 2) {
			/* A falling bolt is picture 295 itself, 12 rows (002007a6). */
			int rows = level ? 13 : 12;
			int top = bottom - rows;
			int start = level ? -9 : top + 3;

			if (!level) {
				effects_amigaBolt();
			}

			screen_amigaWaitRetraces(
				level ? GARAGE_AMIGA_WAIT_BOLT : GARAGE_AMIGA_WAIT_DROP
			);
			garage__slide(
				image, 8, rows, left, start, level ? top : 185, 4, 185
			);
		}
		if (!level || level > 3) {
			continue;
		}
		int height = amiga_readU16(57, 0x3c38 + level * 12);

		plat_drawImagePart(
			image, 0, 0, 8, height, left, bottom - height, NULL
		);
	}
	plat_imageDestroy(image);
	screen_amigaHoodBox(6, 0, 0, 0, 0);
	if (pPictures[0] && wires) {
		int				 left = amiga_readU16(57, 0x3be6 + engine);
		int				 top = amiga_readU16(57, 0x3be8 + engine);
		int				 picture = wires < 0 ? 293 : 294;
		plat_ImageHandle wire =
			screen_amigaMasked(lib_indexFromAmigaId(picture));

		if (moving == GARAGE_AMIGA_WIRES) {
			plat_copyRect(2, 0, left - 12, top - 22, 37, 23);
		}
		left -= wires < 0 ? 9 : 12;
		top -= wires < 0 ? 22 : 20;
		screen_amigaHoodBox(6, left - 5, top - 7, 10, 15);
		if (moving < 0 || moving == GARAGE_AMIGA_WIRES) {
			plat_drawImage(wire, left, top);
		}
		plat_imageDestroy(wire);
	}
}

/** ****************************************************************************
 *
 * \brief	Draw the engine bay with its parts.
 *
 * \param	pPictures		Engine, intake and three carburetors.
 * \param	layout			Intake subtype.
 *
 * \details	Port of PC_1f38_3e35 (Amiga 00200a8c).
 *
 ******************************************************************************/
static void garage__hoodEngine(
	const int * pPictures,
	int			layout
) {
	plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(289)), 24, 0);
	if (pPictures[0]) {
		int engine = (pPictures[0] - 290) * 4;

		garage__hoodPart(
			pPictures[0],
			24 + amiga_readU16(57, 0x3bce + engine),
			amiga_readU16(57, 0x3bd0 + engine)
		);
		if (pPictures[1]) {
			int first = *amiga_data(57, 0x3c3c + layout, 1);

			garage__hoodPart(pPictures[1], 80, 76);
			if (!layout && !engine) {
				first = 4;
			}
			for (int slot = 2; slot < 5; slot++) {

				if (pPictures[slot]) {
					int at = 0x3bfe + (first + slot - 6) * 4;

					garage__hoodPart(
						pPictures[slot],
						24 + amiga_readU16(57, at),
						amiga_readU16(57, at + 2)
					);
				}
			}
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Rebuild the clean bay and the panel of the current car.
 *
 * \param	pPictures		Engine, intake and three carburetors.
 * \param	layout			Intake subtype.
 *
 * \details	PC_1f38_3e35 (Amiga 00200a8c) and the panel of
 *			PC_1f38_3f2d (00200b70). Page two keeps the clean bay.
 *
 ******************************************************************************/
static void garage__hoodBay(
	const int * pPictures,
	int			layout
) {
	garage__hoodEngine(pPictures, layout);
	plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(296)), 224, 0);
	plat_copyRect(0, 2, 24, 4, 200, 181);
}

/** ****************************************************************************
 *
 * \brief	Rebuild the clean bay on page two and leave the display alone.
 *
 * \param	pPictures		Engine, intake and three carburetors.
 * \param	layout			Intake subtype.
 *
 * \details	A list saves the screen over the clean bay. The original keeps
 *			the bay in a surface of its own.
 *
 ******************************************************************************/
static void garage__hoodClean(
	const int * pPictures,
	int			layout
) {
	plat_selectPage(2);
	garage__hoodEngine(pPictures, layout);
	plat_selectPage(0);
}

/** ****************************************************************************
 *
 * \brief	Remove a released part and check the part below it.
 *
 * \param	car				Active car record.
 * \param	pPictures		Engine, intake and three carburetors.
 * \param	layout			Intake subtype.
 * \param	slot			Part released by the bolt or wires.
 * \param	paused			True after the tone of a bolt, whose pause is
 *							part of the measured wait. The sound of each
 *							removed part has one as long.
 *
 * \details	Removal loop of PC_1000_81ab (Amiga 0030081a). RemovePart
 *			(00300000) uses the fitted price and prepends to spares.
 *
 ******************************************************************************/
static void garage__hoodRemove(
	uint16_t car,
	int *	 pPictures,
	int		 layout,
	int		 slot,
	bool	 paused
) {
	uint8_t * pCar = exe_data(car);

	while (pPictures[slot]) {
		int16_t wait = GARAGE_AMIGA_WAIT_FREE_CARB;

		if (slot == 0) {
			if (pPictures[1] || *garage__hoodLevel(car, 0) ||
				(int8_t)pCar[STATE_CAR_UNKNOWN_1F] != -1) {
				return;
			}
			pCar[STATE_CAR_UNKNOWN_1F] = 0;
			calendar_spend(CALENDAR_ENGINE);
			wait = GARAGE_AMIGA_WAIT_FREE_ENGINE;
		} else if (slot == 1) {
			if (pPictures[2] || pPictures[3] || pPictures[4] ||
				*garage__hoodLevel(car, 1) || *garage__hoodLevel(car, 2)) {
				return;
			}
			calendar_spend(CALENDAR_MANIFOLD);
			wait = GARAGE_AMIGA_WAIT_FREE_INTAKE;
		} else {
			calendar_spend(CALENDAR_CARB);
		}

		cars_removePart((uint16_t)(car + STATE_CAR_ENGINE + slot * 2));
		pPictures[slot] = 0;
		screen_amigaWaitRetraces(
			(int16_t)(paused ? wait - GARAGE_AMIGA_WAIT_TONE : wait)
		);
		paused = true;
		garage__hoodBay(pPictures, layout);
		garage__hoodBolts(car, pPictures, layout, -1);
		pCar[STATE_CAR_UNKNOWN_20] = (uint8_t)(random_next(13) - 8);
		effects_amigaRemovePart();
		if (!slot) {
			return;
		}
		slot = slot == 1 ? 0 : 1;
	}
}

/** ****************************************************************************
 *
 * \brief	Find the bottom anchor of a part's spot in the bay.
 *
 * \param	spot			0 engine, 1 intake, 4..13 carburetors.
 * \param	engine			Engine picture.
 * \param	pLeft			Bay column of the part.
 * \param	pBottom			Screen row below the part.
 *
 * \details	Port of PC_1f38_3589 (Amiga 002005c4) and the position
 *			part of PC_1f38_351c (00200556).
 *
 ******************************************************************************/
static void garage__hoodSpot(
	int	  spot,
	int	  engine,
	int * pLeft,
	int * pBottom
) {
	int at = 0x3bfe + (spot - 4) * 4;

	if (spot == 0) {
		at = 0x3bce + (engine - 290) * 4;
	} else if (spot == 1) {
		*pLeft = 56;
		*pBottom = 76;
		return;
	}
	*pLeft = amiga_readU16(57, at);
	*pBottom = amiga_readU16(57, at + 2);
}

/** ****************************************************************************
 *
 * \brief	Slide a part into the bay or show it raised.
 *
 * \param	picture			Amiga resource number.
 * \param	left			Bay column from garage__hoodSpot.
 * \param	bottom			Screen row below the fitted part.
 * \param	raised			Part that does not fit, 20 rows higher.
 *
 * \details	Port of PC_1f38_3a58 (Amiga 00200870). A fitted part also
 *			goes into the clean bay on page 2. 57:3bbc stays set, so
 *			the part always slides in from above row 4.
 *			SlideSprite leaves its last frame on the screen, so a raised
 *			part stays behind message 25.
 *
 ******************************************************************************/
static void garage__hoodSlide(
	int	 picture,
	int	 left,
	int	 bottom,
	bool raised
) {
	int					 index = lib_indexFromAmigaId(picture);
	const lib_Resource * pPart = lib_get(index);

	if (!pPart) {
		return;
	}

	plat_ImageHandle image = screen_amigaMasked(index);
	int				 top = bottom - pPart->height;

	if (raised) {
		top -= 20;
	} else {
		plat_selectPage(2);
		plat_drawImage(image, left + 24, top);
		plat_selectPage(0);
	}
	garage__slide(
		image,
		pPart->width,
		pPart->height,
		left + 24,
		4 - pPart->height,
		top,
		4,
		185
	);

	int skip = top < 4 ? 4 - top : 0;

	plat_drawImagePart(
		image,
		0,
		skip,
		pPart->width,
		pPart->height - skip,
		left + 24,
		top + skip,
		NULL
	);
	plat_imageDestroy(image);
}

/** ****************************************************************************
 *
 * \brief	Fit the next engine part from the spares.
 *
 * \param	car				Active car record.
 * \param	pPictures		Engine, intake and three carburetors.
 * \param	pLayout			Intake subtype.
 * \param	pSmall			Engine 290 shows intake 332 as 333.
 * \param	pLoosen			Bolt directions.
 *
 * \details	Action -2 of PC_1000_81ab (Amiga 0030081a). The fitted
 *			count picks the kind (57:447a) and the bolts (57:446e).
 *			The intake sets the capacity (57:4464 + 2). Rejected
 *			parts still cost time and return to the list.
 *			Carburetors fit every make, so the stale subtype that a
 *			rejected make would leave in the original is unreachable.
 *
 ******************************************************************************/
static void garage__hoodFit(
	uint16_t car,
	int *	 pPictures,
	int *	 pLayout,
	bool *	 pSmall,
	bool *	 pLoosen
) {
	static const int16_t waits[3] = { GARAGE_AMIGA_WAIT_FIT_ENGINE,
									  GARAGE_AMIGA_WAIT_FIT_INTAKE,
									  GARAGE_AMIGA_WAIT_FIT_CARB };

	uint8_t * pCar = exe_data(car);
	uint16_t  items[STATE_PART_MAX];
	char	  title[96];
	int		  count = 0;
	int		  capacity = 5;

	for (int slot = 0; slot < 5; slot++) {
		count += pPictures[slot] != 0;
	}

	int kind = amiga_readU16(57, 0x447a + count * 2);
	int total = garage__spares(kind, items);

	if (!total) {
		if (kind == GARAGE_AMIGA_ENGINE) {
			screen_amigaMessage(28, 0);
		} else if (kind == GARAGE_AMIGA_INTAKE) {
			screen_amigaMessage(29, 0);
		} else if (kind == GARAGE_AMIGA_CARB) {
			screen_amigaMessage(30, 0);
		}
		return;
	}
	if (pPictures[1]) {
		capacity = amiga_readU16(57, 0x4464 + *pLayout * 2) + 2;
	}

	for (;;) {
		int selected = 0;
		int action = screen_amigaList(
			SCREEN_AMIGA_FIT, items, total, &selected, title
		);

		/* The list saved the screen on page 2: rebuild the bay. */
		garage__hoodClean(pPictures, *pLayout);
		if (action != -3) {
			return;
		}
		if (capacity <= count) {
			screen_amigaMessage(23, 0);
			return;
		}

		uint16_t part = items[selected];
		int		 index = exe_readS16((uint16_t)(part + STATE_PART_VALUE));
		int		 flags = amiga_readU16(57, 0x3716 + index * 14);
		int		 picture = amiga_readU16(57, 0x3718 + index * 14);
		int		 model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));

		bool fits = (amiga_readU16(57, 0x371a + index * 14) &
					 hotdata_amigaMakeMask(model)) != 0;

		int slot = count;
		int bolt = 0;
		int spot = 0;
		int layout = (flags >> 3) & 7;

		if (count == 0) {
			pCar[STATE_CAR_UNKNOWN_1F] = 0xff;
			calendar_spend(fits ? CALENDAR_ENGINE : CALENDAR_ENGINE_MISFIT);
		} else if (count == 1) {
			uint16_t engine = exe_readU16((uint16_t)(car + STATE_CAR_ENGINE));
			int		 type = amiga_readU16(
				 57,
				 0x3716 +
					 exe_readS16((uint16_t)(engine + STATE_PART_VALUE)) * 14
			 );

			if (fits) {
				fits = *amiga_data(57, 0x398e + layout + type * 5, 1) != 0;
			}
			spot = 1;
			bolt = 1;
			capacity = amiga_readU16(57, 0x4464 + layout * 2) + 2;
			calendar_spend(fits ? CALENDAR_MANIFOLD : CALENDAR_MANIFOLD_MISFIT);
		} else {
			int carb = (flags & 0xc0) >> 6;

			if (fits) {
				fits = *amiga_data(57, 0x399d + carb + *pLayout * 3, 1) != 0;
			}
			calendar_spend(fits ? CALENDAR_CARB : CALENDAR_CARB_MISFIT);
			bolt = 3;
			slot = 2;
			spot = amiga_readU16(57, 0x4486 + *pLayout * 6);
			if (!*pLayout) {
				spot = pPictures[0] == 290 ? 4 : 5;
			}

			bool first = exe_readU16((uint16_t)(car + STATE_CAR_CARBS)) != 0;
			bool second =
				exe_readU16((uint16_t)(car + STATE_CAR_CARBS + 2)) != 0;

			if (spot == 7 && first) {
				spot = second ? 9 : 8;
				bolt = second ? 5 : 4;
				slot = second ? 4 : 3;
			} else if ((spot == 10 || spot == 12) && first) {
				spot++;
				bolt = 4;
				slot = 3;
			}
		}
		if (*pSmall && picture == 332) {
			picture = 333;
		}

		int engine = slot ? pPictures[0] : picture;
		int left = 0;
		int bottom = 0;

		garage__hoodSpot(spot, engine, &left, &bottom);
		screen_amigaWaitRetraces(waits[slot < 2 ? slot : 2]);
		if (!fits) {
			effects_amigaSlide(true);
			garage__hoodSlide(picture, left, bottom, true);
			effects_amigaSlide(false);
			effects_amigaPartDone();
			screen_amigaMessage(25, 0);
			effects_amigaSlide(true);

			/* PC_1f38_3c19 (Amiga 00200934) restores rows 4..bottom-20. */
			plat_copyRect(
				2,
				0,
				left + 24,
				4,
				GARAGE_AMIGA_BAY_RIGHT - (left + 24),
				bottom - 23
			);
			effects_amigaSlide(false);
			if (!slot) {
				pCar[STATE_CAR_UNKNOWN_1F] = 0;
			}
			continue;
		}

		cars_fitPart(
			cars_takeSparePart(part),
			(uint16_t)(car + STATE_CAR_ENGINE + slot * 2)
		);
		pPictures[slot] = picture;
		effects_amigaSlide(true);
		garage__hoodSlide(picture, left, bottom, false);
		effects_amigaSlide(false);
		effects_amigaPartDone();
		if (slot == 0) {
			*pSmall = picture == 290;
			screen_amigaWaitRetraces(GARAGE_AMIGA_WAIT_WIRES);
			garage__hoodBolts(car, pPictures, *pLayout, GARAGE_AMIGA_WIRES);
		} else if (slot == 1) {
			*pLayout = layout;
		}

		int bolts = amiga_readU16(57, 0x446e + count * 2);

		for (int number = bolts - 1; number >= 0; number--) {
			uint8_t * pLevel = garage__hoodLevel(car, bolt + number);

			effects_amigaBoltTurn(true);
			if (slot) {
				screen_amigaWaitRetraces(GARAGE_AMIGA_WAIT_NEXT);
			}
			*pLevel = 1;
			if (bolt + number >= 3) {
				pLevel[1] = 1;
			}
			garage__hoodBolts(car, pPictures, *pLayout, bolt + number);
			effects_amigaBoltTurn(false);
			effects_amigaBoltDone();
			pLoosen[bolt + number] = false;
		}
		pCar[STATE_CAR_UNKNOWN_20] = (uint8_t)(random_next(13) - 8);
		return;
	}
}

/** ****************************************************************************
 *
 * \brief	Draw one frame of the running engine on the gauge screen.
 *
 * \param	pFrames			Six frame sheets from 57:4508.
 * \param	frame			Frame number 0..7.
 *
 * \details	Port of FUN_003003dc (Amiga 003003dc). Each record at
 *			57:44c0 and 57:44e4 holds width, height, source column and
 *			row, and target column and row. The first three sheets
 *			hold 2 by 2 frames, the last three 4 by 2.
 *
 ******************************************************************************/
static void garage__gaugeFrame(
	const plat_ImageHandle * pFrames,
	int						 frame
) {
	for (int sheet = 0; sheet < 6; sheet++) {
		int at = sheet < 3 ? 0x44c0 + sheet * 12 : 0x44e4 + (sheet - 3) * 12;
		int width = amiga_readU16(57, at);
		int height = amiga_readU16(57, at + 2);
		int column = (frame & 1) ? width : 0;
		int row = (frame & 2) ? height : 0;

		if (sheet >= 3) {
			column = (frame & 3) * width;
			row = (frame & 4) ? height : 0;
		}
		plat_drawImagePart(
			pFrames[sheet],
			column,
			row,
			width,
			height,
			amiga_readU16(57, at + 8),
			amiga_readU16(57, at + 10),
			NULL
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Set both voices of the engine for the timing.
 *
 * \param	tuned			Timing, -8..4.
 * \param	advanced		Whether it was just advanced, not retarded.
 * \param	volume			Volume for both.
 *
 * \details	Part of PC_1000_7fb1 (Amiga 00300550).
 *
 ******************************************************************************/
static void garage__tuneSound(
	int	 tuned,
	bool advanced,
	int	 volume
) {
	effects_amigaEngineSet(270 - tuned * (advanced ? 13 : 10), volume);
	effects_amigaSecondEngineSet(270 - tuned * (advanced ? 12 : 11), volume);
}

/** ****************************************************************************
 *
 * \brief	Tune the engine with the timing gauge.
 *
 * \param	car				Active car record.
 *
 * \details	Port of PC_1000_7fb1 (Amiga 00300550) and FUN_003004c2,
 *			FUN_00300508. Screen 31 advances (-10, up to 4) or retards
 *			(-7, down to -8) the signed byte at PC car +20. The needle
 *			(371) moves two columns per step. The engine runs faster
 *			with the setting: 4 - setting vertical blanks per frame.
 *			Leaving costs 600 units on top of WaitEvent's clock, in
 *			mixed mode what the PC takes (calendar_spendTuning).
 *			Two voices of the engine sound with the setting. Drawing
 *			goes straight to the display, not through the two
 *			swapped pages of FUN_00040776 and FUN_000407f0.
 *
 ******************************************************************************/
static void garage__tune(
	uint16_t car
) {
	int8_t * pTuned = (int8_t *)exe_data(
		(uint16_t)(car + STATE_CAR_UNKNOWN_20)
	);
	plat_ImageHandle frames[6];
	plat_ImageHandle needle = screen_resourceImage(lib_indexFromAmigaId(371));
	int16_t			 event = 0;
	int				 frame = 0;
	uint16_t		 startedAt = (uint16_t)globals_biosTicks;

	plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(325)), 224, 0);
	plat_fillRect(28, 4, 192, 181, 0);
	plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(318)), 34, 31);
	for (int sheet = 0; sheet < 6; sheet++) {
		int picture = amiga_readU16(57, 0x4508 + sheet * 2);

		frames[sheet] = screen_resourceImage(lib_indexFromAmigaId(picture));
	}
	music_amigaAllow(false);
	music_amigaStop();
	plat_drawImage(screen_resourceImage(lib_indexFromAmigaId(370)), 98, 9);
	effects_amigaEngine(true);
	effects_amigaSecondEngine(true);
	garage__tuneSound(*pTuned, false, 23);

	do {
		garage__gaugeFrame(frames, frame);
		frame = (frame + 1) & 7;
		plat_fillRect(108, 22, 40, 10, 0);
		plat_drawImage(needle, *pTuned * 2 + 124, 22);
		input_amigaWaitFrame();
		screen_amigaWaitRetraces((int16_t)(4 - *pTuned));
		event = screen_amigaPoll(31, 1, 0);
		if (event == -10) {
			if (++*pTuned > 4) {
				*pTuned = 4;
			}

			garage__tuneSound(*pTuned, true, *pTuned == 0 ? 16 : 25);
		} else if (event == -7) {
			if (--*pTuned < -8) {
				*pTuned = -8;
			}

			garage__tuneSound(*pTuned, false, *pTuned == 0 ? 19 : 23);
		}
	} while (event != -1);
	effects_amigaEngine(false);
	effects_amigaSecondEngine(false);
	music_amigaAllow(true);
	music_amigaResume();
	screen_amigaPollEnd();
	calendar_spendTuning(startedAt);
}

/** ****************************************************************************
 *
 * \brief	Find the pictures of the engine parts of a car.
 *
 * \param	car				Car record.
 * \param	pPictures		Receives engine, intake and three carburetors.
 * \param	pLayout			Receives the intake subtype.
 *
 * \return	True for the small engine, whose intake 332 shows as 333.
 *
 * \details	Opening of PC_1000_81ab (Amiga 0030081a).
 *
 ******************************************************************************/
static bool garage__hoodPictures(
	uint16_t car,
	int *	 pPictures,
	int *	 pLayout
) {
	bool small = false;

	for (int slot = 0; slot < 5; slot++) {
		uint16_t part =
			exe_readU16((uint16_t)(car + STATE_CAR_ENGINE + slot * 2));
		if (part) {
			int index = exe_readS16((uint16_t)(part + STATE_PART_VALUE));
			int flags = amiga_readU16(57, 0x3716 + index * 14);
			int picture = amiga_readU16(57, 0x3718 + index * 14);

			if (!slot) {
				small = flags == 0;
			} else if (slot == 1) {
				*pLayout = (flags >> 3) & 7;
			}
			pPictures[slot] = small && picture == 332 ? 333 : picture;
		}
	}

	return small;
}

/** ****************************************************************************
 *
 * \brief	Draw the engine bay of a car that is not the player's.
 *
 * \param	car				Car record.
 *
 * \details	PC_1000_81ab (Amiga 0030081a) with a car other than the
 *			one in use: the bay without the panel, then it returns.
 *
 ******************************************************************************/
void garage_amigaPeek(
	uint16_t car
) {
	int pictures[5] = { 0 };
	int layout = 0;

	(void)garage__hoodPictures(car, pictures, &layout);
	garage__hoodEngine(pictures, layout);
	garage__hoodBolts(car, pictures, layout, -1);
}

/** ****************************************************************************
 *
 * \brief	Inspect the installed engine and return to the garage.
 *
 * \param	car				Active car record.
 *
 * \details	Opening and controls of PC_1000_81ab (Amiga 0030081a).
 *
 ******************************************************************************/
void garage_amigaHood(
	uint16_t car
) {
	int	 pictures[5] = { 0 };
	int	 layout = 0;
	bool small = garage__hoodPictures(car, pictures, &layout);
	bool loosen[6];

	for (int bolt = 0; bolt < 6; bolt++) {
		loosen[bolt] = *garage__hoodLevel(car, bolt) > 1;
	}
	plat_copyRect(0, 3, 0, 0, 320, 190);
	garage__hoodBay(pictures, layout);
	garage__hoodBolts(car, pictures, layout, -1);
	for (;;) {
		int action = screen_amigaSelect(15);
		int moving = -1;
		int released = -1;

		bool ends = false;
		bool turned = false;

		if (action == -1) {
			break;
		}
		if (action == -3) {
			if (!cars_isComplete(car, 0)) {
				screen_amigaMessage(27, 0);
			} else {
				garage__tune(car);
				garage__hoodBay(pictures, layout);
				garage__hoodBolts(car, pictures, layout, -1);
			}
			continue;
		}
		if (action == -2) {
			garage__hoodFit(car, pictures, &layout, &small, loosen);
			continue;
		}
		if (action == -13) {
			uint8_t * pWires = exe_data((uint16_t)(car + STATE_CAR_UNKNOWN_1F));

			*pWires = (uint8_t)(-*pWires);
			calendar_spend(CALENDAR_WIRES);
			moving = GARAGE_AMIGA_WIRES;
			if ((int8_t)*pWires == -1) {
				released = 0;
			}
		} else if (action >= 1 && action <= 6) {
			int		  bolt = action - 1;
			uint8_t * pLevel = garage__hoodLevel(car, bolt);

			calendar_spend(CALENDAR_BOLT);
			if (bolt >= 3 && !amiga_rules()) {
				/* The picture has one bolt for the PC's two of a carb. */
				calendar_spend(CALENDAR_BOLT);
			}
			if (loosen[bolt]) {
				if (--*pLevel < 2) {
					*pLevel = 0;
					loosen[bolt] = false;
				}
			} else if (*pLevel == 3) {
				loosen[bolt] = true;
				continue;
			} else {
				(*pLevel)++;
			}
			if (bolt >= 3) {
				pLevel[1] = *pLevel;
			}
			ends = *pLevel < 2;
			turned = !ends;

			if (ends) {
				effects_amigaBoltTurn(true);
			}

			moving = bolt;
			if (!*pLevel) {
				released = bolt < 3 ? (bolt != 0) : bolt - 1;
			}
		} else {
			continue;
		}

		garage__hoodBolts(car, pictures, layout, moving);

		if (ends) {
			effects_amigaBoltTurn(false);
			effects_amigaBoltDone();
		} else if (turned) {
			effects_amigaBolt();
		}

		if (released >= 0) {
			garage__hoodRemove(car, pictures, layout, released, ends);
		}
	}
	plat_copyRect(3, 0, 0, 0, 320, 190);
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

	count = garage__spares(GARAGE_AMIGA_TIRES, items);
	if (!count) {
		screen_amigaMessage(31, 0);
		return;
	}

	int action = screen_amigaList(
		SCREEN_AMIGA_FIT, items, count, &selected, title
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
	calendar_spend(CALENDAR_TIRES);
}

/** ****************************************************************************
 *
 * \brief	Show a paint in register 31.
 *
 * \param	paint			Paint 0..12.
 *
 ******************************************************************************/
static void garage__paintSample(
	int16_t paint
) {
	video_amigaSetColor(
		GARAGE_AMIGA_PAINT_ENTRY,
		amiga_readU16(57, (uint32_t)(GARAGE_AMIGA_PAINT_COLORS + paint * 2))
	);
}

/** ****************************************************************************
 *
 * \brief	Choose and buy a new paint job.
 *
 * \param	car				Active car record, zero if absent.
 *
 * \details	Port of PaintCar (Amiga 45:0992). Register 31 previews
 *			one of 13 paints. Any event other than the color and
 *			Go ahead buttons cancels, as does Go ahead with less than
 *			$20 after message 26. The sound of 45:1542 (00110ddc) has
 *			fixed periods and no draws. Restoring the clean
 *			door (57:3d10) takes the sticker off the screen.
 *
 ******************************************************************************/
void garage_amigaPaint(
	uint16_t car
) {
	if (!car) {
		screen_amigaMessage(9, 0);
		return;
	}

	uint8_t * pPaint = exe_data((uint16_t)(car + STATE_CAR_PAINT));
	int16_t	  paint = (int8_t)*pPaint;
	int16_t	  event;

	plat_copyRect(
		0,
		2,
		GARAGE_AMIGA_PAINT_LEFT,
		GARAGE_AMIGA_PAINT_TOP,
		GARAGE_AMIGA_PAINT_WIDTH,
		GARAGE_AMIGA_PAINT_HEIGHT
	);
	screen_amigaButtons(GARAGE_AMIGA_PAINT_SCREEN);

	for (;;) {
		garage__paintSample(paint);
		do {
			event = screen_amigaSelect(GARAGE_AMIGA_PAINT_SCREEN);
		} while (event == 0);

		if (event == 1) {
			paint = paint < 1 ? GARAGE_AMIGA_PAINT_LAST : paint - 1;
		} else if (event == 2) {
			paint = paint < GARAGE_AMIGA_PAINT_LAST ? paint + 1 : 0;
		} else {
			break;
		}
	}

	if (event == 3) {
		if (exe_readU32(STATE_MONEY) >= GARAGE_AMIGA_PAINT_COST) {
			effects_amigaPaint();
			video_amigaDelay(18);
			plat_copyRect(
				2,
				0,
				GARAGE_AMIGA_PAINT_LEFT,
				GARAGE_AMIGA_PAINT_TOP,
				GARAGE_AMIGA_PAINT_WIDTH,
				GARAGE_AMIGA_PAINT_HEIGHT
			);
			cars_amigaCleanDoor();
			*exe_data((uint16_t)(car + STATE_CAR_FLAGS)) &= 0xe0;
			*pPaint = (uint8_t)paint;
			video_amigaSetCarPaint(paint);
			effects_amigaGiveBack();
			calendar_spend(CALENDAR_PAINT);
			exe_writeU32(
				STATE_MONEY,
				exe_readU32(STATE_MONEY) - GARAGE_AMIGA_PAINT_COST
			);
			screen_amigaBankroll();
			return;
		}
		screen_amigaMessage(26, 0);
	}

	garage__paintSample((int8_t)*pPaint);
	plat_copyRect(
		2,
		0,
		GARAGE_AMIGA_PAINT_LEFT,
		GARAGE_AMIGA_PAINT_TOP,
		GARAGE_AMIGA_PAINT_WIDTH,
		GARAGE_AMIGA_PAINT_HEIGHT
	);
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
	int			 speed = cars_isComplete(car, 1) ? cars_maxSpeed(-1) : 0;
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
 * \brief	Negotiate a car sale in two rounds.
 *
 * \param	car				Car record.
 * \param	pName			Car title.
 *
 * \return	Agreed price or zero.
 *
 * \details	OwnedCars and AskCounterOffer (Amiga 48:0480, 036a). The sums
 *			are the PC's in mixed mode (garage_saleLimit and the others).
 *
 ******************************************************************************/
static int garage__amigaHaggle(
	uint16_t	 car,
	const char * pName
) {
	char	 digits[6] = { 0 };
	uint16_t price = exe_readU16((uint16_t)(car + STATE_CAR_PRICE));
	uint16_t limit = garage_saleLimit(price);
	uint16_t offer = limit;
	int		 asked = screen_amigaPrice(pName, digits);

	if (asked < 0) {
		return 0;
	}
	if (garage_saleTooHigh(price, (uint16_t)asked)) {
		screen_amigaMessage(10, 0);
		return 0;
	}
	if (asked > price) {
		screen_amigaMessage(11, 0);
		asked = screen_amigaPrice(pName, digits);
		if (asked < 0) {
			return 0;
		}
		if (asked > price) {
			screen_amigaMessage(12, 0);
			return 0;
		}
	}
	for (int round = 0; round < 2 && asked > offer; round++) {
		offer = garage_saleOffer(limit, round);
		if (offer < asked) {
			if (offer % 5) {
				offer = (uint16_t)(offer - offer % 5);
				if (!offer) {
					offer = 5;
				}
			}
			if (screen_amigaOffer(pName, 14, offer)) {
				asked = offer;
			}
		}
		if (asked > offer) {
			asked = screen_amigaPrice(pName, digits);
			if (asked < 0) {
				return 0;
			}
		}
	}
	if (garage_saleRefused((uint16_t)asked, offer)) {
		screen_amigaMessage(13, 0);
		return 0;
	}
	screen_amigaMessage((uint16_t)(asked * 2) < price ? 15 : 16, 0);
	return asked;
}

/** ****************************************************************************
 *
 * \brief	Blank the car name on the garage sign.
 *
 * \details	Port of ClearCarName (Amiga 45:04fe). The first element of
 *			screen zero with bit 0 in its first byte is the sign
 *			(57:1cd8). Fill its rectangle in its UI colors, then put
 *			the previous colors back.
 *
 ******************************************************************************/
static void garage__amigaClearName(void) {
	uint8_t text = globals_textColor;
	uint8_t fill = globals_fillColor;
	uint8_t third = video_amigaUiColor3;
	int		left = amiga_readU16(57, GARAGE_AMIGA_SIGN + 10);
	int		top = amiga_readU16(57, GARAGE_AMIGA_SIGN + 12);
	int		right = amiga_readU16(57, GARAGE_AMIGA_SIGN + 14);
	int		bottom = amiga_readU16(57, GARAGE_AMIGA_SIGN + 16);

	video_amigaUiColors((int16_t)amiga_readU16(57, GARAGE_AMIGA_SIGN + 6));
	plat_fillRect(
		left, top, right - left + 1, bottom - top + 1, globals_fillColor
	);
	globals_textColor = text;
	globals_fillColor = fill;
	video_amigaUiColor3 = third;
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
			if (active) {
				music_amigaAllow(false);
				cars_amigaDriveOut();
				garage__amigaClearName();
			}
			exe_writeU16(previous, next);
			if (active) {
				exe_writeU16((uint16_t)(active + link), exe_readU16(head));
				exe_writeU16(head, active);
			}
			exe_writeU16((uint16_t)(item + link), 0);
			exe_writeU16(STATE_CAR, item);
			garage_amigaShow(GARAGE_SWITCH_CAR);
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
			price = garage_partPrice(item);
			if (!screen_amigaOffer(title, price ? 6 : 7, price)) {
				continue;
			}
		}
		calendar_spend(cars ? CALENDAR_SELL_CAR : CALENDAR_SELL_PART);
		exe_writeU32(STATE_MONEY, exe_readU32(STATE_MONEY) + (uint32_t)price);
		if (item == active) {
			cars_amigaDriveOut();
			garage__amigaClearName();
			exe_writeU16(STATE_CAR, 0);
			cars_destroyCar(item, 0);
			screen_amigaBankroll();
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
