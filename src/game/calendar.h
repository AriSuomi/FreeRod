/** ****************************************************************************
 *
 * \file	calendar.h
 *
 * \brief	The game's calendar: the summer of 1963, from June 16 on.
 *
 ******************************************************************************/

#ifndef GAME_CALENDAR_H_INCLUDED
#define GAME_CALENDAR_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdint.h>

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define CALENDAR_LAST_DAY 0x5b /**< Highest day number. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * What moves the game's clock on besides waiting (calendar_spend).
 */
typedef enum calendar_cost_tag {
	CALENDAR_TRIP,			  /**< Newspaper read, street or station reached. */
	CALENDAR_BUY_CAR,		  /**< A car bought from the newspaper. */
	CALENDAR_BUY_PART,		  /**< A part bought from the newspaper. */
	CALENDAR_SELL_CAR,		  /**< A car sold. */
	CALENDAR_SELL_PART,		  /**< A part sold. */
	CALENDAR_PAINT,			  /**< The car painted. */
	CALENDAR_STICKER,		  /**< A sticker put on. */
	CALENDAR_ROOF,			  /**< The roof chopped or restored. */
	CALENDAR_BUMPER,		  /**< A bumper taken off or put on. */
	CALENDAR_TIRES,			  /**< New tires. */
	CALENDAR_GEARBOX,		  /**< Transmission in or out. */
	CALENDAR_GEARBOX_MISFIT,  /**< Transmission that does not fit. */
	CALENDAR_ENGINE,		  /**< Engine in or out. */
	CALENDAR_ENGINE_MISFIT,	  /**< Engine that does not fit. */
	CALENDAR_MANIFOLD,		  /**< Manifold in or out. */
	CALENDAR_MANIFOLD_MISFIT, /**< Manifold that does not fit. */
	CALENDAR_CARB,			  /**< Carburetor in or out. */
	CALENDAR_CARB_MISFIT,	  /**< Carburetor that does not fit. */
	CALENDAR_BOLT,			  /**< A click on a bolt of the engine. */
	CALENDAR_WIRES,			  /**< Ignition wires on or off. */
	CALENDAR_TUNING,		  /**< The most calendar_spendTuning takes. */
	CALENDAR_LOOK,			  /**< A look under an opponent's hood. */
	CALENDAR_DRAG_RACE,		  /**< A drag race. */
	CALENDAR_ROAD_RACE,		  /**< A road race. */
	CALENDAR_COSTS			  /**< Number of costs. */
} calendar_Cost;

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

int16_t calendar_day(void);

int16_t calendar_date(
	int16_t	  day,
	int16_t * pDayOfMonth
);

void calendar_drawDate(
	int16_t top
);

void calendar_timeOfDay(
	uint16_t * pHour,
	uint16_t * pMinute
);

void calendar_show(
	int16_t keepOpen
);

void calendar_checkEnd(void);

int32_t calendar_elapsed(void);

void calendar_setElapsed(
	uint32_t elapsed
);

int16_t calendar_cost(
	calendar_Cost cost
);

void calendar_spend(
	calendar_Cost cost
);

void calendar_spendTuning(
	uint16_t startedAt
);

#endif // GAME_CALENDAR_H_INCLUDED
