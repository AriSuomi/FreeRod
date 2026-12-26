/** ****************************************************************************
 *
 * \file	calendar.c
 *
 * \brief	The game's calendar: the summer of 1963, from June 16 on.
 *
 * \details	Time passes with the BIOS clock (18.2 ticks a second) since
 * 			the game started, plus globals_gameTime, which actions add
 * 			to (calendar_spend). A day is 0x1998 = 6552 of these ticks, 6
 * 			minutes of playing. The Amiga has only globals_gameTime, with
 * 			3600 units a day. Mixed mode has the PC's clock and costs.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/calendar.h"

#include <stdio.h> /* snprintf only; no file access or printing */

#include "game/amiga.h"
#include "game/cursor.h"
#include "game/event.h"
#include "game/exe.h"
#include "game/globals.h"
#include "game/lib.h"
#include "game/screen.h"
#include "game/text.h"
#include "game/ui.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define CALENDAR_DAY_TICKS	 0x1998 /**< Clock ticks of a day. */
#define CALENDAR_HOUR_TICKS	 0x222	/**< Clock ticks of an hour. */
#define CALENDAR_AMIGA_DAY	 3600	/**< Amiga: time units of a day. */
#define CALENDAR_AMIGA_HOUR	 300	/**< Amiga: time units of an hour. */
#define CALENDAR_MONTHS		 0x5082 /**< DS: 4 month name pointers. */
#define CALENDAR_DATE_LEFT	 0x61	/**< Column of newspaper date. */
#define CALENDAR_DATE_STYLE	 13		/**< Style of the date. */
#define CALENDAR_DATE_LENGTH 30		/**< Buffer for the date text. */
#define CALENDAR_END_FLAG	 1		/**< globals_endFlags: summer. */
#define CALENDAR_POPUP_LEFT	 0x50	/**< Left edge of wall calendar. */
#define CALENDAR_POPUP_TOP	 4		/**< Top edge of wall calendar. */
#define CALENDAR_RES_EARLY	 0x4c3	/**< Calendar sheet June/July. */
#define CALENDAR_RES_MARK	 0x4c4	/**< Circle sprite for day. */
#define CALENDAR_RES_LATE	 0x4c5	/**< Calendar sheet Aug/Sept. */
#define CALENDAR_MARK_LEFT	 0x5048 /**< DS: base column of mark. */
#define CALENDAR_MARK_TOP	 0x504a /**< DS: base row per month. */
#define CALENDAR_FIRST_WEEK	 0x5052 /**< DS: first week per month. */
#define CALENDAR_STATUS_TEXT 0x505a /**< DS: calendar status text. */
#define CALENDAR_WAIT_TICKS	 500	/**< Ticks calendar stays up. */
#define CALENDAR_TUNING_RATE 3		/**< Clock ticks per BIOS tick tuned. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * What an action costs in both versions of the game.
 */
typedef struct calendar__time_tag {
	int16_t pcTicks;	/**< Clock ticks, 6552 a day. */
	int16_t amigaUnits; /**< Time units, 3600 a day. */
} calendar__Time;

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

/**
 * The costs by calendar_Cost. Constants in the code of both originals.
 * 182 ticks are 100 units; only a bolt and the wires are a little off.
 */
static const calendar__Time calendar__costs[CALENDAR_COSTS] = {
	{ 0x222,	 300	 }, /**< CALENDAR_TRIP */
	{ 0x444,	 600	 }, /**< CALENDAR_BUY_CAR */
	{ 0x222,	 300	 }, /**< CALENDAR_BUY_PART */
	{ 0x888,	 1200  }, /**< CALENDAR_SELL_CAR */
	{ 0x444,	 600	 }, /**< CALENDAR_SELL_PART */
	{ 0x888,	 1200  }, /**< CALENDAR_PAINT */
	{ 0x222,	 300	 }, /**< CALENDAR_STICKER */
	{ 0x2220, 4800  }, /**< CALENDAR_ROOF */
	{ 0x888,	 1200  }, /**< CALENDAR_BUMPER */
	{ 0x444,	 600	 }, /**< CALENDAR_TIRES */
	{ 0x666,	 900	 }, /**< CALENDAR_GEARBOX */
	{ 0x888,	 1200  }, /**< CALENDAR_GEARBOX_MISFIT */
	{ 0x666,	 900	 }, /**< CALENDAR_ENGINE */
	{ 0x888,	 1200  }, /**< CALENDAR_ENGINE_MISFIT */
	{ 0x333,	 450	 }, /**< CALENDAR_MANIFOLD */
	{ 0x444,	 600	 }, /**< CALENDAR_MANIFOLD_MISFIT */
	{ 0x199,	 225	 }, /**< CALENDAR_CARB */
	{ 0x222,	 300	 }, /**< CALENDAR_CARB_MISFIT */
	{ 0x36,	29	   }, /**< CALENDAR_BOLT */
	{ 0x6d,	59	   }, /**< CALENDAR_WIRES */
	{ 0x444,	 600	 }, /**< CALENDAR_TUNING */
	{ 0x111,	 150	 }, /**< CALENDAR_LOOK */
	{ 0x444,	 600	 }, /**< CALENDAR_DRAG_RACE */
	{ 0x777,	 0x41a }, /**< CALENDAR_ROAD_RACE */
};

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	The number of the current day.
 *
 * \return	0 (June 16) .. 91.
 *
 * \details	Port of FUN_1000_6476 and GetDay (Amiga 45:0000).
 *
 ******************************************************************************/
int16_t calendar_day(void) {
	int32_t dayTicks =
		amiga_rules() ? CALENDAR_AMIGA_DAY : CALENDAR_DAY_TICKS;
	int32_t day = calendar_elapsed() / dayTicks;

	if (day > CALENDAR_LAST_DAY) {
		day = CALENDAR_LAST_DAY;
	}

	return (int16_t)day;
}

/** ****************************************************************************
 *
 * \brief	Turn a day number into a month and a day of the month.
 *
 * \param	day				Day number from calendar_day.
 * \param	pDayOfMonth		Output: the day of the month.
 *
 * \return	The month: 0 June, 1 July, 2 August, 3 September.
 *
 * \details	Port of FUN_1000_653c. Days after 90 are September 15.
 *
 ******************************************************************************/
int16_t calendar_date(
	int16_t	  day,
	int16_t * pDayOfMonth
) {
	if (day < 15) {
		*pDayOfMonth = (int16_t)(day + 16);
		return 0;
	}

	if (day < 46) {
		*pDayOfMonth = (int16_t)(day - 14);
		return 1;
	}

	if (day < 77) {
		*pDayOfMonth = (int16_t)(day - 45);
		return 2;
	}

	*pDayOfMonth = day > 90 ? 15 : (int16_t)(day - 76);

	return 3;
}

/** ****************************************************************************
 *
 * \brief	Draw the date on the work surface, as "June 16, 1963".
 *
 * \param	top				Row of the text.
 *
 * \details	Port of FUN_1000_6750: at column 97, in style 13; the drawing
 * 			style is kept.
 *
 ******************************************************************************/
void calendar_drawDate(
	int16_t top
) {
	char	 text[CALENDAR_DATE_LENGTH];
	int16_t	 dayOfMonth;
	int16_t	 month = calendar_date(calendar_day(), &dayOfMonth);
	uint16_t nameAt = exe_readU16((uint16_t)(CALENDAR_MONTHS + month * 2));

	snprintf(text, sizeof text, "%s %d, 1963", exe_text(nameAt), dayOfMonth);

	uint8_t savedText = globals_textColor;
	uint8_t savedBackground = globals_textBackground;
	uint8_t savedFill = globals_fillColor;
	uint8_t savedLine = globals_lineColor;
	uint8_t savedBorder = globals_borderStyle;

	ui_setStyle(CALENDAR_DATE_STYLE);
	text_draw(globals_workSurface, CALENDAR_DATE_LEFT, top, text);
	globals_textColor = savedText;
	globals_textBackground = savedBackground;
	globals_fillColor = savedFill;
	globals_lineColor = savedLine;
	globals_borderStyle = savedBorder;
}

/** ****************************************************************************
 *
 * \brief	Compute the hour and minute within the current day.
 *
 * \param	pHour			Out: hour index (0..11, 546 ticks each or 300
 * 							units on the Amiga).
 * \param	pMinute			Out: minute within the hour (0..59).
 *
 * \details	Port of FUN_1000_64a3 and TimeOfDay (Amiga 45:0028).
 *
 ******************************************************************************/
void calendar_timeOfDay(
	uint16_t * pHour,
	uint16_t * pMinute
) {
	bool	amiga = amiga_rules();
	int32_t dayTicks = amiga ? CALENDAR_AMIGA_DAY : CALENDAR_DAY_TICKS;
	int		hourTicks = amiga ? CALENDAR_AMIGA_HOUR : CALENDAR_HOUR_TICKS;
	int32_t elapsed = calendar_elapsed();

	if (elapsed > dayTicks * CALENDAR_LAST_DAY) {
		elapsed = dayTicks * CALENDAR_LAST_DAY;
	}

	uint16_t rem = (uint16_t)(elapsed % dayTicks);

	*pHour = (uint16_t)(rem / hourTicks);

	uint32_t intoHour = (uint32_t)(rem - *pHour * hourTicks);

	*pMinute = (uint16_t)(intoHour * 60 / (uint32_t)hourTicks);
}

/** ****************************************************************************
 *
 * \brief	Show the wall calendar popup with the current day circled.
 *
 * \param	keepOpen		0: wait for a key or click, restore background;
 * 							non-zero: leave calendar on screen.
 *
 * \details	Port of FUN_1000_65af.
 *
 ******************************************************************************/
void calendar_show(
	int16_t keepOpen
) {
	calendar_checkEnd();

	if (keepOpen == 0 && globals_endFlags != 0) {
		return;
	}

	int16_t	 day = calendar_day();
	uint16_t hour;
	uint16_t minute;
	int16_t	 dayOfMonth;

	calendar_timeOfDay(&hour, &minute);

	int16_t month = calendar_date(day, &dayOfMonth);
	int16_t firstWeek =
		exe_readS16((uint16_t)(CALENDAR_FIRST_WEEK + month * 2));
	int16_t monthTop = exe_readS16((uint16_t)(CALENDAR_MARK_TOP + month * 2));
	int16_t week = (int16_t)((day + 21) / 7 - firstWeek);
	int16_t markLeft =
		(int16_t)(((day + 21) % 7) * 18 + exe_readS16(CALENDAR_MARK_LEFT));
	int16_t markTop = (int16_t)(week * 7 + monthTop);

	globals_drawThrough = 1;

	int16_t sheetId = month < 2 ? CALENDAR_RES_EARLY : CALENDAR_RES_LATE;

	const lib_Resource * pSheet = lib_get(lib_indexFromGameId(sheetId));
	int16_t				 width = (int16_t)pSheet->width;
	int16_t				 height = (int16_t)pSheet->height;

	cursor_set(CURSOR_HIDE);

	int saved = screen_saveRect(
		CALENDAR_POPUP_LEFT,
		CALENDAR_POPUP_TOP,
		width,
		height
	);

	screen_drawSprite(
		globals_workSurface,
		sheetId,
		CALENDAR_POPUP_LEFT,
		CALENDAR_POPUP_TOP
	);
	screen_drawSprite(
		globals_workSurface,
		CALENDAR_RES_MARK,
		(int16_t)(CALENDAR_POPUP_LEFT + (markLeft & 0xff)),
		(int16_t)(CALENDAR_POPUP_TOP + (markTop & 0xff))
	);
	cursor_set(CURSOR_SHOW);
	screen_copyToDisplay(
		CALENDAR_POPUP_LEFT,
		CALENDAR_POPUP_TOP,
		(int16_t)(CALENDAR_POPUP_LEFT + width - 1),
		(int16_t)(CALENDAR_POPUP_TOP + height - 1)
	);

	if (keepOpen == 0) {
		ui_status(-1, exe_text(CALENDAR_STATUS_TEXT), 0);
		event_waitAnyKey(CALENDAR_WAIT_TICKS);
		screen_restoreRect(saved, true);
	} else {
		screen_dropRect(saved);
	}
}

/** ****************************************************************************
 *
 * \brief	Note the end of the summer when the last day has come.
 *
 * \details	Port of FUN_1000_6529 (Amiga 45:0086): after day 90, bit 0
 * 			of globals_endFlags is set, which ends the game.
 *
 ******************************************************************************/
void calendar_checkEnd(void) {
	if (calendar_day() > CALENDAR_LAST_DAY - 1) {
		globals_endFlags |= CALENDAR_END_FLAG;
	}
}

/** ****************************************************************************
 *
 * \brief	The time since the start of the game.
 *
 * \return	Clock ticks, or time units on the Amiga.
 *
 * \details	The Amiga long 57:3a92 (A4-0x456e) counts alone, without a
 * 			clock of the machine.
 *
 ******************************************************************************/
int32_t calendar_elapsed(void) {
	if (amiga_rules()) {
		return (int32_t)globals_gameTime;
	}

	uint32_t now = globals_gameTime + globals_biosTicks;

	return (int32_t)(now - globals_biosTicksAtStart);
}

/** ****************************************************************************
 *
 * \brief	Set the time since the start of the game.
 *
 * \param	elapsed			Clock ticks, or time units on the Amiga.
 *
 * \details	Not in the original; for a game loaded from an Amiga file,
 * 			which holds the sum calendar_elapsed returns.
 *
 ******************************************************************************/
void calendar_setElapsed(
	uint32_t elapsed
) {
	globals_gameTime = elapsed;

	if (!amiga_rules()) {
		globals_biosTicksAtStart = globals_biosTicks;
	}
}

/** ****************************************************************************
 *
 * \brief	Get what an action costs.
 *
 * \param	cost			The action.
 *
 * \return	Clock ticks, or time units on the Amiga.
 *
 ******************************************************************************/
int16_t calendar_cost(
	calendar_Cost cost
) {
	const calendar__Time * pTime = &calendar__costs[cost];

	return amiga_rules() ? pTime->amigaUnits : pTime->pcTicks;
}

/** ****************************************************************************
 *
 * \brief	Move the game's clock on by the time an action takes.
 *
 * \param	cost			The action.
 *
 * \details	Stands for the additions to DS:0x5fc (57:3a92 on the Amiga) in
 * 			the code of both originals.
 *
 ******************************************************************************/
void calendar_spend(
	calendar_Cost cost
) {
	globals_gameTime += (uint32_t)calendar_cost(cost);
}

/** ****************************************************************************
 *
 * \brief	Move the game's clock on after tuning the engine.
 *
 * \param	startedAt		Low word of globals_biosTicks when it began.
 *
 * \details	The end of FUN_1000_7fb1: 3 ticks for each BIOS tick, in 16
 * 			bits, at most 0x444. The Amiga (PC_1000_7fb1, 00300550) always
 * 			adds the most.
 *
 ******************************************************************************/
void calendar_spendTuning(
	uint16_t startedAt
) {
	uint16_t most = (uint16_t)calendar_cost(CALENDAR_TUNING);
	uint16_t spent = (uint16_t)(((uint16_t)globals_biosTicks - startedAt) *
								CALENDAR_TUNING_RATE);

	if (amiga_rules() || spent > most) {
		spent = most;
	}

	globals_gameTime += spent;
}
