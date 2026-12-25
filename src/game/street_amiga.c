/** ****************************************************************************
 *
 * \file	street_amiga.c
 *
 * \brief	Amiga mode: the street.
 *
 * \details	Port of PC_1000_ab8b (Amiga 43:18d8) and its helpers in
 *			hunk 43. Opponents are chosen as on the PC (street.c); the
 *			picture, the man at the wall, the waitress and the places of
 *			the hotspots are the Amiga's own. challenge_amiga.c holds the
 *			challenge (PC_1000_9d6d). Not ported yet: the races, so an
 *			opponent who takes a bet is gone after a fade and nothing is
 *			won or lost, and the jail (57:451c = 6).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/street.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game/amiga.h"
#include "game/amigads.h"
#include "game/calendar.h"
#include "game/cars.h"
#include "game/challenge.h"
#include "game/exe.h"
#include "game/game.h"
#include "game/garage.h"
#include "game/globals.h"
#include "game/hotdata.h"
#include "game/input.h"
#include "game/lib.h"
#include "game/race.h"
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

#define STREET_AMIGA_HUNK	57	/**< The data hunk. */
#define STREET_AMIGA_SCREEN 21	/**< Screen 0x15. */
#define STREET_AMIGA_ANY	6	/**< Screen that any input leaves. */
#define STREET_AMIGA_FIRST	20	/**< WaitEvent units before the first car. */
#define STREET_AMIGA_NEXT	40	/**< WaitEvent units otherwise. */
#define STREET_AMIGA_SOON	5	/**< Units after the list was left. */
#define STREET_AMIGA_BAY	110 /**< Units the engine bay shows (0x6e). */

/*
 * Pictures (resource numbers).
 */
#define STREET_AMIGA_SCENE	306	  /**< 0x132: the street. */
#define STREET_AMIGA_MAN	316	  /**< 0x13c: the man, frames 0 to 9. */
#define STREET_AMIGA_MAN_ON 375	  /**< 0x177: the man, frames 10 on. */
#define STREET_AMIGA_COVER	335	  /**< 0x14f: what hides the waitress. */
#define STREET_AMIGA_BANNER 300	  /**< 0x12c: the player won. */
#define STREET_AMIGA_GARAGE 366	  /**< 0x16e: the garage. */
#define STREET_AMIGA_EMPTY	0x16c /**< The driver who comes. */
#define STREET_AMIGA_WALKER 0x12a /**< The King's girlfriend. */
#define STREET_AMIGA_FENDER 0x111 /**< The car's part before her. */
#define STREET_AMIGA_KISS	299	  /**< 0x12b: the kiss. */
#define STREET_AMIGA_DARK	0x170 /**< Jail: the bars before a car. */
#define STREET_AMIGA_BARS	0x171 /**< Jail: the bars. */

/*
 * Places on the screen.
 */
#define STREET_AMIGA_MAN_X		0xbb /**< The man. */
#define STREET_AMIGA_MAN_Y		0x3d
#define STREET_AMIGA_MAN_W		40
#define STREET_AMIGA_MAN_H		64
#define STREET_AMIGA_MAN_ROW	60 /**< Rows of the upper frames. */
#define STREET_AMIGA_FLOOR		84 /**< Floor: first row. */
#define STREET_AMIGA_FLOOR_ROWS 81 /**< Floor: rows (45:05c0). */
#define STREET_AMIGA_LANE_Y		68 /**< The waitress' strip (36:01a0). */
#define STREET_AMIGA_LANE_W		256
#define STREET_AMIGA_LANE_H		41
#define STREET_AMIGA_STAND_X	200 /**< Where she stands. */
#define STREET_AMIGA_STAND_W	48
#define STREET_AMIGA_LANE_FLOOR 16	/**< Strip rows above the floor. */
#define STREET_AMIGA_CAR_FIRST	24	/**< Strip row of the car buffer. */
#define STREET_AMIGA_CAR_ROWS	17	/**< Car rows that hide her. */
#define STREET_AMIGA_CAR_EDGE	157 /**< Lowest row of the car's spot. */
#define STREET_AMIGA_ASK_LEFT	194 /**< Spot of the man (event 4). */
#define STREET_AMIGA_ASK_TOP	73
#define STREET_AMIGA_ASK_RIGHT	216
#define STREET_AMIGA_ASK_BOTTOM 0x77

/*
 * The jail (43:1bd0).
 */
#define STREET_AMIGA_JAIL	   6  /**< 57:451c: the street from the jail. */
#define STREET_AMIGA_JAIL_ROAD 22 /**< Screen: "Wanna quit ?". */
#define STREET_AMIGA_GAP	   7  /**< 57:6970: car rows not drawn. */
#define STREET_AMIGA_JAIL_GAP  8  /**< The same behind the bars. */
#define STREET_AMIGA_JAIL_WALL 16 /**< Columns of the wall at the right. */
#define STREET_AMIGA_JAIL_MAN  6  /**< Percent: the man moves. */

/*
 * The winner's scene (43:132e).
 */
#define STREET_AMIGA_BANNER_X	  8
#define STREET_AMIGA_BANNER_Y	  0x14
#define STREET_AMIGA_BANNER_FILL  0x2c /**< Color around it. */
#define STREET_AMIGA_WIN_BOTTOM	  0x98 /**< First row below the car. */
#define STREET_AMIGA_WIN_FLOOR	  73   /**< Floor: first row. */
#define STREET_AMIGA_WIN_X		  0x67 /**< Where she stands up. */
#define STREET_AMIGA_WIN_Y		  0x43
#define STREET_AMIGA_WIN_W		  0x50
#define STREET_AMIGA_WIN_H		  0x2c
#define STREET_AMIGA_FENDER_FROM  0x45	 /**< Its column in the picture. */
#define STREET_AMIGA_FENDER_ROW	  0x19	 /**< Its row in the rectangle. */
#define STREET_AMIGA_WIN_FRAMES	  0x41f2 /**< 57: 20 frames of 6 bytes. */
#define STREET_AMIGA_WIN_LAST	  19
#define STREET_AMIGA_WIN_HOLD	  12	 /**< Retraces per pose. */
#define STREET_AMIGA_WIN_LOAD	  36	 /**< Last pose, kiss loads. */
#define STREET_AMIGA_KISS_HOLD	  6		 /**< Retraces per step of the kiss. */
#define STREET_AMIGA_WIN_STOP	  13	 /**< Frame after a pause. */
#define STREET_AMIGA_WIN_STEPS	  0x426a /**< 57: 9 steps of 6 bytes. */
#define STREET_AMIGA_WIN_STEP_MAX 9
#define STREET_AMIGA_WIN_START	  40   /**< First "last" step: empty. */
#define STREET_AMIGA_WON		  0x43 /**< Message: the end. */

/*
 * Pages that stand for the saved rectangles. The list and the messages
 * use pages 1 to 3.
 */
#define STREET_AMIGA_BAY_PAGE	3 /**< Under the engine bay. */
#define STREET_AMIGA_FLOOR_PAGE 4 /**< 57:3d20, the floor. */
#define STREET_AMIGA_WALL_PAGE	5 /**< 57:99e6, behind the man. */
#define STREET_AMIGA_LANE_PAGE	6 /**< 57:6af8, the waitress' strip. */
#define STREET_AMIGA_STAND_PAGE 7 /**< 57:6af4, where she stands. */
#define STREET_AMIGA_MASK_PAGE	8 /**< Scratch: finding the car. */

/* The winner's scene. */
#define STREET_AMIGA_PLAIN_PAGE 5 /**< The garage without the car. */
#define STREET_AMIGA_SHOW_PAGE	7 /**< The frame. */
#define STREET_AMIGA_BACK_PAGE	8 /**< 57:1538. */
#define STREET_AMIGA_STEP_PAGE	9 /**< A step of the kiss. */

/*
 * Tables and texts of hunk 57.
 */
#define STREET_AMIGA_FIGURE		  0x4172 /**< Frames of the man. */
#define STREET_AMIGA_FIGURE_STEPS 44
#define STREET_AMIGA_TICKS		  0x41ca /**< Time of each frame. */
#define STREET_AMIGA_SHEETS		  0x3d6c /**< Waitress: sheet, columns. */
#define STREET_AMIGA_FRAMES		  0x3d78 /**< Waitress: frame order. */
#define STREET_AMIGA_FRAME_COUNT  0x54
#define STREET_AMIGA_COMES		  0x3dcc   /**< Waitress: steps, coming. */
#define STREET_AMIGA_GOES		  0x3ddc   /**< Waitress: steps, going. */
#define STREET_AMIGA_GAP_TEXT	  0x3a4144 /**< Between name and car. */
#define STREET_AMIGA_FREE		  15	   /**< Status columns kept free. */

#define STREET_AMIGA_LOOKED		  0x42 /**< Message: looked, or no driver. */
#define STREET_AMIGA_NOBODY		  0x2a /**< Message: nobody to call. */

/*
 * What to do with a car (43:0104).
 */
#define STREET_AMIGA_IN	  1 /**< It comes and stops. */
#define STREET_AMIGA_OUT  2 /**< It drives off. */
#define STREET_AMIGA_PASS 3 /**< It drives by. */

/*
 * What a challenge ended with.
 */
#define STREET_AMIGA_RACE_BACK 1 /**< The player stays on the street. */
#define STREET_AMIGA_RACE_LEFT 2 /**< The visit is over. */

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

static void street__amigaDraw(void);

static void street__amigaEmpty(void);

static void street__amigaFigure(void);

static void street__amigaFigureFrame(
	int number
);

static void street__amigaSpots(
	bool here,
	bool away
);

static void street__amigaScene(
	cars_AmigaOpponent * pOpponent,
	cars_AmigaScene *	 pScene
);

static void street__amigaCar(
	int mode
);

static void street__amigaShowCar(
	int16_t index,
	int		how
);

static bool street__amigaWaitress(
	bool	leaving,
	bool	here,
	int16_t chance,
	int16_t goChance
);

static void street__amigaWalk(
	bool leaving,
	bool here
);

static plat_ImageHandle street__amigaCover(
	bool			   here,
	plat_ImageHandle * pOnFloor
);

static void street__amigaUnderHood(void);

static bool street__amigaChoose(void);

static int street__amigaChallenge(void);

static void street__amigaJail(void);

static void street__amigaJailFront(
	cars_AmigaScene * pScene
);

static void street__amigaWin(void);

static void street__amigaWinFrame(
	int number
);

static void street__amigaWinEnd(void);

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
 * \brief	Meet the driver and race until no race is agreed.
 *
 * \return	0 without a race, STREET_AMIGA_RACE_BACK on the empty street
 *			after one or STREET_AMIGA_RACE_LEFT when the visit is over.
 *
 * \details	Part of PC_1000_ab8b (Amiga 43:18d8). The results change the
 *			counts as on the PC (street_countRace). The King's road race
 *			follows the drag race the player won. With --race-result the
 *			outcome is replaced after the drive.
 *
 ******************************************************************************/
static int street__amigaChallenge(void) {
	bool raced = false;

	for (;;) {
		screen_amigaShowStatus(NULL);

		if (challenge_amigaMeet(exe_readS16(STREET_NO_DRIVER)) == 0) {
			if (raced) {
				street__amigaCar(STREET_AMIGA_OUT);
			}

			return raced ? STREET_AMIGA_RACE_BACK : 0;
		}

		(void)race_testOutcome();

		int16_t result = race_amigaResult();
		int16_t end = street_countRace(result);

		video_amigaFadeToBlack();

		if (end != 0) {
			if (end == STREET_END_WINNER) {
				street__amigaWin();
			} else {
				street__amigaJail();
			}

			globals_endFlags |= end;

			return STREET_AMIGA_RACE_LEFT;
		}

		if (result == RACE_HOME || result == RACE_TOWED) {
			globals_place = result == RACE_HOME ? STREET_HOME : 0;
			game_amigaDrive();

			return STREET_AMIGA_RACE_LEFT;
		}

		raced = true;
		street__amigaDraw();
		street__amigaEmpty();

		if (exe_readS16(STREET_ROAD_NEXT) == 0) {
			return STREET_AMIGA_RACE_BACK;
		}

		street__amigaShowCar(STREET_NOBODY, 0);
	}
}

/** ****************************************************************************
 *
 * \brief	Watch the street from the jail until the player gives up.
 *
 * \details	Port of PC_1000_b08c (Amiga 43:1bd0), the partner of
 *			street__sentence. Every 20, then 40 units a car drives by;
 *			before it the man moves with a chance of 6 percent. The road
 *			is the way out ("Wanna quit ?").
 *
 ******************************************************************************/
static void street__amigaJail(void) {
	int16_t chance = 0;
	int		wait = STREET_AMIGA_FIRST;
	int		ticks = STREET_FIRST_WAIT;

	globals_place = STREET_AMIGA_JAIL;
	street__amigaDraw();
	street__amigaEmpty();

	for (;;) {
		int16_t event =
			screen_amigaWaitOnce(STREET_AMIGA_JAIL_ROAD, wait, ticks);

		wait = STREET_AMIGA_NEXT;
		ticks = STREET_NEXT_WAIT;

		if (event == STREET_EVENT_HOME) {
			break;
		}

		if (event == 0) {
			if (random_next(100) < STREET_AMIGA_JAIL_MAN) {
				screen_amigaShowStatus(NULL);
				street__amigaFigure();
			}

			street__amigaShowCar(street_pickOpponent(chance, 1), 1);
			screen_amigaShowStatus(NULL);
		}

		chance = street_strangerChance();
	}

	globals_place = STREET_HOME;
}

/** ****************************************************************************
 *
 * \brief	Put the bars before a passing car.
 *
 * \param	pScene			The car's scene; receives the image.
 *
 * \details	DrawCar parameter 6 (0x170): FUN_000405f4 (Amiga 3:05f4)
 *			clears the car where the picture is set. The image holds the
 *			floor there, as station__amigaFront's. The 8 rows below it
 *			belong to the wall and the mover leaves them alone. DrawCar
 *			lets the car leave 16 columns early when 57:451c is 6.
 *
 ******************************************************************************/
static void street__amigaJailFront(
	cars_AmigaScene * pScene
) {
	int					 index = lib_indexFromAmigaId(STREET_AMIGA_DARK);
	const lib_Resource * pMask = lib_get(index);

	pScene->gap = STREET_AMIGA_JAIL_GAP;
	pScene->margin = STREET_AMIGA_JAIL_WALL;

	if (!pMask) {
		return;
	}

	int		  width = pMask->width;
	int		  rows = pMask->height;
	size_t	  size = (size_t)width * (size_t)rows;
	uint8_t * pBits = malloc(size);

	if (pBits && lib_decodePixels(index, pBits)) {
		int top = STREET_CAR_BOTTOM - STREET_AMIGA_JAIL_GAP - rows;

		pScene->front = plat_imageCreateCutout(
			STREET_AMIGA_FLOOR_PAGE, 0, top, width, rows, pBits
		);
		pScene->frontRows = rows;
	}

	free(pBits);
}

/** ****************************************************************************
 *
 * \brief	The player beat the King on the road.
 *
 * \details	Port of PC_1000_a544 (Amiga 43:132e), the partner of
 *			street__win: a banner, then the King's girlfriend brings his
 *			car into the garage, stands up in it, kisses the player and
 *			says message 0x43. The code waits 10 retraces a pose and 4 a
 *			step of the kiss; the times here include the drawing and
 *			loading (Copperline). The music is the tune of the race. Hook:
 *			**looks**.
 *
 ******************************************************************************/
static void street__amigaWin(void) {
	cars_AmigaOpponent opponent;
	cars_AmigaScene	   scene;

	plat_selectPage(0);
	plat_fillRect(0, 0, PLAT_WIDTH, 190, STREET_AMIGA_BANNER_FILL);
	plat_drawImage(
		screen_resourceImage(lib_indexFromAmigaId(STREET_AMIGA_BANNER)),
		STREET_AMIGA_BANNER_X,
		STREET_AMIGA_BANNER_Y
	);
	video_amigaSetStatusColors(0);
	screen_amigaBankroll();
	video_amigaSetScreen(8);
	screen_amigaWaitKey(STREET_AMIGA_BAY);
	plat_drawImage(
		screen_resourceImage(lib_indexFromAmigaId(STREET_AMIGA_GARAGE)), 0, 0
	);
	plat_copyRect(0, STREET_AMIGA_PLAIN_PAGE, 0, 0, PLAT_WIDTH, PLAT_HEIGHT);
	plat_copyRect(
		0,
		STREET_AMIGA_FLOOR_PAGE,
		0,
		STREET_AMIGA_WIN_FLOOR,
		PLAT_WIDTH,
		STREET_AMIGA_FLOOR_ROWS
	);
	globals_place = 0;
	street_select(STREET_NOBODY);
	street__amigaScene(&opponent, &scene);
	opponent.driver = STREET_AMIGA_EMPTY;
	scene.bottom = STREET_AMIGA_WIN_BOTTOM;
	scene.gap = 0;
	cars_amigaSceneIn(&scene);
	video_amigaSetPointer(2);
	plat_copyRect(0, STREET_AMIGA_BACK_PAGE, 0, 0, PLAT_WIDTH, PLAT_HEIGHT);
	screen_amigaWaitKey(10);

	for (int frame = 1; frame <= STREET_AMIGA_WIN_LAST; frame++) {
		if (frame == STREET_AMIGA_WIN_STOP) {
			screen_amigaWaitRetraces(20);
		}

		street__amigaWinFrame(frame);

		if (frame < STREET_AMIGA_WIN_LAST) {
			screen_amigaWaitRetraces(STREET_AMIGA_WIN_HOLD);
			plat_copyRect(
				STREET_AMIGA_SHOW_PAGE,
				0,
				STREET_AMIGA_WIN_X,
				STREET_AMIGA_WIN_Y,
				STREET_AMIGA_WIN_W,
				STREET_AMIGA_WIN_H
			);
		}

		if (frame == STREET_AMIGA_WIN_LAST - 1) {
			plat_copyRect(
				STREET_AMIGA_SHOW_PAGE,
				STREET_AMIGA_BACK_PAGE,
				STREET_AMIGA_WIN_X,
				STREET_AMIGA_WIN_Y,
				STREET_AMIGA_WIN_W,
				STREET_AMIGA_WIN_H
			);
		}
	}

	screen_amigaWaitRetraces(STREET_AMIGA_WIN_LOAD);
	street__amigaWinEnd();
	screen_amigaWaitKey(50);
	screen_amigaMessage(STREET_AMIGA_WON, 0);
}

/** ****************************************************************************
 *
 * \brief	Build a frame of the King's girlfriend.
 *
 * \param	number			Frame, 1..19.
 *
 * \details	Part of PC_1000_a544 (Amiga 43:132e): the garage, the frame
 *			of picture 298 and the car's part of picture 273 before it.
 *
 ******************************************************************************/
static void street__amigaWinFrame(
	int number
) {
	const uint8_t * pFrame = amiga_data(
		STREET_AMIGA_HUNK, STREET_AMIGA_WIN_FRAMES + 6 * (uint32_t)number, 6
	);
	const int clip[4] = {
		STREET_AMIGA_WIN_X,
		STREET_AMIGA_WIN_Y,
		STREET_AMIGA_WIN_W,
		STREET_AMIGA_WIN_H,
	};
	plat_ImageHandle girl =
		screen_amigaMasked(lib_indexFromAmigaId(STREET_AMIGA_WALKER));
	plat_ImageHandle fender =
		screen_amigaMasked(lib_indexFromAmigaId(STREET_AMIGA_FENDER));

	plat_copyRect(
		STREET_AMIGA_PLAIN_PAGE,
		STREET_AMIGA_SHOW_PAGE,
		clip[0],
		clip[1],
		clip[2],
		clip[3]
	);
	plat_selectPage(STREET_AMIGA_SHOW_PAGE);

	if (pFrame) {
		plat_drawImagePart(
			girl,
			pFrame[0],
			pFrame[1],
			pFrame[2],
			pFrame[3],
			clip[0] + pFrame[4],
			clip[1] + clip[3] - pFrame[3],
			clip
		);
	}

	plat_drawImagePart(
		fender,
		STREET_AMIGA_FENDER_FROM,
		0,
		clip[2],
		clip[3],
		clip[0],
		clip[1] + STREET_AMIGA_FENDER_ROW,
		clip
	);
	plat_selectPage(0);
	plat_imageDestroy(girl);
	plat_imageDestroy(fender);
}

/** ****************************************************************************
 *
 * \brief	Move the kiss (picture 299) closer and take it away.
 *
 * \details	Part of PC_1000_a544 (Amiga 43:132e). Each step redraws the
 *			rectangle around the last step and its own. As on the PC the
 *			lower edge uses the last width, not the last height.
 *
 ******************************************************************************/
static void street__amigaWinEnd(void) {
	int				 lastLeft = STREET_AMIGA_WIN_START;
	int				 lastTop = STREET_AMIGA_WIN_START;
	int				 lastWidth = -STREET_AMIGA_WIN_START;
	int				 left = 0;
	int				 top = 0;
	int				 right = 0;
	int				 bottom = 0;
	plat_ImageHandle kiss =
		screen_amigaMasked(lib_indexFromAmigaId(STREET_AMIGA_KISS));
	const uint8_t * pStep = amiga_data(
		STREET_AMIGA_HUNK,
		STREET_AMIGA_WIN_STEPS,
		6 * STREET_AMIGA_WIN_STEP_MAX
	);

	for (int step = 0; pStep && step < STREET_AMIGA_WIN_STEP_MAX; step++) {
		left = pStep[4] < lastLeft ? pStep[4] : lastLeft;
		top = pStep[5] < lastTop ? pStep[5] : lastTop;
		right = pStep[4] + pStep[2];
		bottom = pStep[5] + pStep[3];

		if (right < lastLeft + lastWidth) {
			right = lastLeft + lastWidth;
		}

		if (bottom < lastTop + lastWidth) {
			bottom = lastTop + lastWidth;
		}

		plat_copyRect(
			STREET_AMIGA_BACK_PAGE,
			STREET_AMIGA_STEP_PAGE,
			left,
			top,
			right - left,
			bottom - top
		);
		plat_selectPage(STREET_AMIGA_STEP_PAGE);
		plat_drawImagePart(
			kiss,
			pStep[0],
			pStep[1],
			pStep[2],
			pStep[3],
			pStep[4],
			pStep[5],
			NULL
		);
		plat_selectPage(0);
		screen_amigaWaitRetraces(STREET_AMIGA_KISS_HOLD);
		plat_copyRect(
			STREET_AMIGA_STEP_PAGE, 0, left, top, right - left, bottom - top
		);
		lastLeft = pStep[4];
		lastTop = pStep[5];
		lastWidth = pStep[2];
		pStep += 6;
	}

	plat_imageDestroy(kiss);
	screen_amigaWaitKey(80);
	screen_amigaWaitRetraces(1);
	plat_copyRect(
		STREET_AMIGA_BACK_PAGE, 0, left, top, right - left, bottom - top
	);
	screen_amigaWaitRetraces(1);
	plat_copyRect(
		STREET_AMIGA_SHOW_PAGE,
		0,
		STREET_AMIGA_WIN_X,
		STREET_AMIGA_WIN_Y,
		STREET_AMIGA_WIN_W,
		STREET_AMIGA_WIN_H
	);
}

/** ****************************************************************************
 *
 * \brief	Spend time on the street until the player drives home.
 *
 * \details	Port of PC_1000_ab8b (Amiga 43:18d8). WaitEvent on screen
 *			21 takes 20 units before the first car and 40 afterwards (5
 *			when the list was left without a choice). The timeout sends
 *			the opponent away or the next car in; the road (1) leads
 *			home; a click on the car (2) challenges its driver, who
 *			drives off when there is no race; the hood (3) shows once
 *			per car and driver; the man (4) knows the
 *			opponents met before; the sign (5) calls the waitress. The
 *			chance of a car without a driver (43:03a8) is worked out on
 *			every pass. 57:99c8 (set to 1 here) is never read.
 *			A race can end the visit (street__amigaChallenge).
 *			Mixed mode has the PC's waits and its first car, which never
 *			is the one without a driver (FUN_1000_ab8b).
 *
 ******************************************************************************/
void street_amigaVisit(void) {
	int	 looks = 0;
	bool first = true;
	bool soon = false;

	input_amigaAllowCenter();
	street__amigaDraw();

	if (random_next(100) < STREET_ARRIVAL) {
		street__amigaFigure();
	}

	globals_place = STREET_PLACE;
	street__amigaEmpty();

	for (;;) {
		bool here = exe_readS16(STREET_HERE) != 0;
		bool away = exe_readS16(STREET_WAITRESS) == 0 &&
			exe_readS16(STREET_CALLED) == 0;

		street__amigaSpots(here, away);

		int16_t chance = street_strangerChance();
		int		wait = first ? STREET_AMIGA_FIRST : STREET_AMIGA_NEXT;
		int		ticks = first ? STREET_FIRST_WAIT : STREET_NEXT_WAIT;

		if (first && !amiga_rules()) {
			/* The first car on the PC always has a driver. */
			chance = 0;
		}

		calendar_checkEnd();
		if (globals_endFlags != 0) {
			return;
		}

		int16_t event = screen_amigaWaitOnce(
			STREET_AMIGA_SCREEN,
			soon ? STREET_AMIGA_SOON : wait,
			soon ? STREET_SHORT_WAIT : ticks
		);

		soon = false;

		switch (event) {
			case 0:
			case STREET_EVENT_CAR:
				if (event == 0) {
					calendar_checkEnd();
					if (globals_endFlags != 0) {
						return;
					}
				}
				if (here) {
					looks = 0;

					switch (event == 0 ? 0 : street__amigaChallenge()) {
						case STREET_AMIGA_RACE_LEFT:
							return;

						case STREET_AMIGA_RACE_BACK:
							first = true;
							break;

						default:
							screen_amigaShowStatus(NULL);
							street__amigaCar(STREET_AMIGA_OUT);
							break;
					}

					break;
				}
				street__amigaShowCar(street_pickOpponent(chance, 0), 2);
				first = false;
				break;

			case STREET_EVENT_HOME:
				screen_amigaShowStatus(NULL);
				globals_place = STREET_HOME;
				game_amigaDrive();
				return;

			case STREET_EVENT_HOOD:
				if (!here) {
					break;
				}
				if (looks < 1 && exe_readS16(STREET_NO_DRIVER) == 0) {
					street__amigaUnderHood();
					looks++;
					calendar_spend(CALENDAR_LOOK);
				} else {
					screen_amigaMessage(STREET_AMIGA_LOOKED, 0);
					street__amigaCar(STREET_AMIGA_OUT);
					looks = 0;
				}
				break;

			case STREET_EVENT_LIST:
				if (street__amigaChoose()) {
					looks = 0;
				} else {
					soon = true;
				}
				break;

			case STREET_EVENT_ORDER:
				if (exe_readS16(STREET_WAITRESS) == 0) {
					exe_writeU16(STREET_CALLED, 1);
				}
				break;

			default:
				break;
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Leave the street without a car, an order and the waitress.
 *
 * \details	The three words both programs clear after street__amigaDraw. The
 *			PC writes -1 to STREET_WAITRESS: she is off until a car has
 *			stopped.
 *
 ******************************************************************************/
static void street__amigaEmpty(void) {
	exe_writeU16(STREET_HERE, 0);
	exe_writeU16(STREET_CALLED, 0);
	exe_writeU16(STREET_WAITRESS, amiga_rules() ? 0 : 0xffff);
}

/** ****************************************************************************
 *
 * \brief	Draw the empty street and keep what moving things cover.
 *
 * \details	Port of FUN_002c17d4 (Amiga 43:17d4):
 *			picture 306, the man's first frame over the wall kept in
 *			57:99e6, the waitress' place 57:6af4 (36:04e6) and the floor
 *			57:3d20 (45:05c0). AmigaSetScreen(0x40) fades in palette 0
 *			with the status line. In jail (57:451c = 6) the bars stand
 *			before all of it.
 *
 ******************************************************************************/
static void street__amigaDraw(void) {
	plat_drawImage(
		screen_resourceImage(lib_indexFromAmigaId(STREET_AMIGA_SCENE)), 0, 0
	);
	plat_copyRect(
		0,
		STREET_AMIGA_WALL_PAGE,
		STREET_AMIGA_MAN_X,
		STREET_AMIGA_MAN_Y,
		STREET_AMIGA_MAN_W,
		STREET_AMIGA_MAN_H
	);
	street__amigaFigureFrame(0);

	if (globals_place == STREET_AMIGA_JAIL) {
		plat_ImageHandle bars =
			screen_amigaMasked(lib_indexFromAmigaId(STREET_AMIGA_BARS));

		plat_drawImage(bars, 0, 0);
		plat_imageDestroy(bars);
	}

	plat_copyRect(
		0,
		STREET_AMIGA_STAND_PAGE,
		STREET_AMIGA_STAND_X,
		STREET_AMIGA_LANE_Y,
		STREET_AMIGA_STAND_W,
		STREET_AMIGA_LANE_H
	);
	plat_copyRect(
		0,
		STREET_AMIGA_FLOOR_PAGE,
		0,
		STREET_AMIGA_FLOOR,
		PLAT_WIDTH,
		STREET_AMIGA_FLOOR_ROWS
	);
	video_amigaSetStatusColors(0);
	screen_amigaBankroll();
	video_amigaSetScreen(0x40);
	video_amigaSetPointer(2);
}

/** ****************************************************************************
 *
 * \brief	Draw a frame of the man at the wall.
 *
 * \param	number			Frame, 0..19.
 *
 * \details	Port of PC_1000_a35c (Amiga 43:110c). Pictures 316 and 375
 *			hold ten frames each: five of 60 rows, then five of 64.
 *			All stand on row 125. In jail the bars come back over them.
 *
 ******************************************************************************/
static void street__amigaFigureFrame(
	int number
) {
	int				 cell = number % 10;
	bool			 lower = cell >= 5;
	int				 height = lower ? STREET_AMIGA_MAN_H : STREET_AMIGA_MAN_ROW;
	int				 picture = number < 10 ? STREET_AMIGA_MAN
										   : STREET_AMIGA_MAN_ON;
	plat_ImageHandle man = screen_amigaMasked(lib_indexFromAmigaId(picture));

	plat_copyRect(
		STREET_AMIGA_WALL_PAGE,
		0,
		STREET_AMIGA_MAN_X,
		STREET_AMIGA_MAN_Y,
		STREET_AMIGA_MAN_W,
		STREET_AMIGA_MAN_H
	);
	plat_drawImagePart(
		man,
		(cell % 5) * STREET_AMIGA_MAN_W,
		lower ? STREET_AMIGA_MAN_ROW : 0,
		STREET_AMIGA_MAN_W,
		height,
		STREET_AMIGA_MAN_X,
		STREET_AMIGA_MAN_Y + STREET_AMIGA_MAN_H - height,
		NULL
	);
	plat_imageDestroy(man);

	if (globals_place == STREET_AMIGA_JAIL) {
		plat_ImageHandle bars =
			screen_amigaMasked(lib_indexFromAmigaId(STREET_AMIGA_BARS));

		plat_drawImagePart(
			bars,
			STREET_AMIGA_MAN_X,
			STREET_AMIGA_MAN_Y,
			STREET_AMIGA_MAN_W,
			STREET_AMIGA_MAN_H,
			STREET_AMIGA_MAN_X,
			STREET_AMIGA_MAN_Y,
			NULL
		);
		plat_imageDestroy(bars);
	}
}

/** ****************************************************************************
 *
 * \brief	Let the man move until he is done or the player clicks.
 *
 * \details	Port of PC_1000_a416 (Amiga 43:11fe). Any input ends it.
 *			Each frame shows for its units of 57:41ca, the first comes
 *			after WaitEvent(0), which takes one unit. At the end the last
 *			time goes to dos.library Delay as ticks.
 *
 ******************************************************************************/
static void street__amigaFigure(void) {
	int wait = 0;

	for (int step = 0; step < STREET_AMIGA_FIGURE_STEPS; step++) {
		int16_t event =
			screen_amigaWaitOnce(STREET_AMIGA_ANY, wait > 0 ? wait : 1, 0);

		if (event == -26) {
			break;
		}
		if (event == 0) {
			int number = amiga_readU16(
				STREET_AMIGA_HUNK, STREET_AMIGA_FIGURE + 2 * step
			);

			screen_amigaWaitRetraces(1);
			street__amigaFigureFrame(number);
			wait = amiga_readU16(
				STREET_AMIGA_HUNK, STREET_AMIGA_TICKS + 2 * number
			);
		}
	}
	video_amigaDelay((int16_t)wait);
	screen_amigaWaitRetraces(1);
	street__amigaFigureFrame(0);
}

/** ****************************************************************************
 *
 * \brief	Place the hotspots of screen 21.
 *
 * \param	here			An opponent's car stands on the street.
 * \param	away			The waitress is away and not called.
 *
 * \details	Port of PC_1000_a0f8 (Amiga 43:0ebe). The road and the man
 *			always work. A car gets boxes 1 and 3 of its model
 *			(57:5a6c + 20 * model), counted from 57:1560 and 57:1562;
 *			the hood starts right of the car's spot and the man's spot
 *			ends above it.
 *
 ******************************************************************************/
static void street__amigaSpots(
	bool here,
	bool away
) {
	int bottom = STREET_AMIGA_ASK_BOTTOM;

	screen_amigaSpotsOff();
	screen_amigaSpotEdges(STREET_EVENT_HOME, 0, 157, 319, 190);
	if (away) {
		screen_amigaSpotEdges(STREET_EVENT_ORDER, 133, 56, 160, 63);
	}
	if (here) {
		int				model = exe_readS16(STREET_MODEL);
		const uint8_t * pBoxes =
			exe_data((uint16_t)(STATE_MODEL_HOTSPOTS + model * 20));
		int carLeft = exe_readS16(STATE_CAR_LEFT);
		int carTop = exe_readS16(STATE_CAR_TOP);
		int left = pBoxes[4] + carLeft;
		int right = left + pBoxes[6] - 1;
		int top = pBoxes[5] + carTop;
		int hoodLeft = pBoxes[12] + carLeft;
		int hoodRight = hoodLeft + pBoxes[14] - 1;
		int hoodTop = pBoxes[13] + carTop;

		if (hoodLeft <= right) {
			hoodLeft = right + 1;
		}
		if (top <= bottom) {
			bottom = top - 1;
		}
		screen_amigaSpotEdges(
			STREET_EVENT_CAR, left, top, right, STREET_AMIGA_CAR_EDGE - 1
		);
		screen_amigaSpotEdges(
			STREET_EVENT_HOOD,
			hoodLeft,
			hoodTop,
			hoodRight,
			hoodTop + pBoxes[15] - 1
		);
	}
	screen_amigaSpotEdges(
		STREET_EVENT_LIST,
		STREET_AMIGA_ASK_LEFT,
		STREET_AMIGA_ASK_TOP,
		STREET_AMIGA_ASK_RIGHT,
		bottom
	);
}

/** ****************************************************************************
 *
 * \brief	Describe the opponent's car for DrawCar.
 *
 * \param	pOpponent		Receives the car.
 * \param	pScene			Receives where it moves; points at pOpponent.
 *
 * \details	The DrawCar arguments of PC_1000_92a4 (Amiga 43:0104). The
 *			high half of the Amiga's flag byte is the PC's sticker byte.
 *
 ******************************************************************************/
static void street__amigaScene(
	cars_AmigaOpponent * pOpponent,
	cars_AmigaScene *	 pScene
) {
	const uint8_t * pRecord = exe_data(exe_readU16(STREET_RECORD));

	memset(pScene, 0, sizeof *pScene);
	pOpponent->model = exe_readS16(STREET_MODEL);
	pOpponent->flags = pRecord[STATE_AD_FLAGS];
	pOpponent->sticker = pRecord[STATE_AD_WEAR];
	(void)hotdata_amigaDriver(
		exe_readS16(STREET_INDEX), &pOpponent->driver
	);
	pScene->bottom = STREET_CAR_BOTTOM;
	pScene->gap = STREET_AMIGA_GAP;
	pScene->floorPage = STREET_AMIGA_FLOOR_PAGE;
	pScene->pauses = true;
	pScene->pOpponent = pOpponent;
}

/** ****************************************************************************
 *
 * \brief	Name the driver on the status line and move their car.
 *
 * \param	mode			STREET_AMIGA_IN, _OUT or _PASS.
 *
 * \details	Port of PC_1000_92a4 (Amiga 43:0104). The text is the
 *			driver, 57:4144 and the car without its final dot; it loses
 *			words until it fits. The waitress may come or go before the
 *			car stops and after every move. A car that drives by counts
 *			as gone. In jail she is 10 percent more likely to come, and
 *			the car passes behind the bars. In mixed mode she comes as
 *			often as on the PC: after a car by 5 percent, not 13, also
 *			before one that drives by, and not until the first car has
 *			stopped (FUN_1000_92a4), so never to the jail.
 *
 ******************************************************************************/
static void street__amigaCar(
	int mode
) {
	cars_AmigaOpponent opponent;
	cars_AmigaScene	   scene;
	int				   lines;
	int				   picture;
	int				   length = 0;
	int				   room = screen_amigaStatusWidth() - STREET_AMIGA_FREE;
	int16_t			   model = exe_readS16(STREET_MODEL);
	int16_t			   called = (int16_t)(exe_readS16(STREET_CALLED) * 0x4b);
	char			   text[80];

	const char * pParts[3] = {
		hotdata_amigaDriver(exe_readS16(STREET_INDEX), &picture),
		amigads_text(STREET_AMIGA_GAP_TEXT),
		hotdata_amigaAd(model, &lines),
	};

	for (int part = 0; part < 3; part++) {
		for (const char * pChar = pParts[part];
			 pChar && *pChar && length < (int)sizeof text - 1;
			 pChar++) {
			text[length++] = *pChar;
		}
	}
	text[length] = 0;

	bool here = mode == STREET_AMIGA_OUT;
	bool jail = globals_place == STREET_AMIGA_JAIL;
	int	 more = jail ? 10 : 0;
	int	 after = 0xd;
	bool before = mode == STREET_AMIGA_IN;

	if (!amiga_rules()) {
		after = 5;
		before = mode != STREET_AMIGA_OUT;
	}

	exe_writeU16(STREET_HERE, here ? 1 : 0);
	if (before &&
		!street__amigaWaitress(false, here, (int16_t)(called + more + 5), 10)) {
		(void)street__amigaWaitress(true, here, 0x14, 0);
	}

	if (length > 0 && text[length - 1] == '.') {
		text[length - 1] = 0;
	}
	while (text[0] && screen_amigaText(-1, 0, text, 0) > room) {
		street_trimWord(text);
	}
	screen_amigaShowStatus(text);

	street__amigaScene(&opponent, &scene);

	if (jail) {
		street__amigaJailFront(&scene);
	}

	if (mode == STREET_AMIGA_IN) {
		cars_amigaSceneIn(&scene);
	} else if (mode == STREET_AMIGA_OUT) {
		cars_amigaSceneOut(&scene);
	} else {
		cars_amigaScenePass(&scene);
	}

	plat_imageDestroy(scene.front);
	video_amigaSetPointer(2);

	here = mode == STREET_AMIGA_IN;
	if (!here) {
		exe_writeU16(STREET_SEEN, (uint16_t)(exe_readS16(STREET_SEEN) + 1));
		screen_amigaShowStatus(NULL);
	}
	exe_writeU16(STREET_HERE, here ? 1 : 0);
	if (here && exe_readS16(STREET_WAITRESS) < 0) {
		exe_writeU16(STREET_WAITRESS, 0);
	}

	called = (int16_t)(exe_readS16(STREET_CALLED) * 0x4b);
	if (!street__amigaWaitress(
			false, here, (int16_t)(called + more + after), here ? 0 : 8
		)) {
		(void)street__amigaWaitress(true, here, 0x28, 0);
	}
}

/** ****************************************************************************
 *
 * \brief	Bring an opponent's car.
 *
 * \param	index			Index of the ad record.
 * \param	how				0 it stops, 1 it drives by, 2 the last car
 *							drives by while few races were driven.
 *
 * \details	Port of PC_1000_9a27 (Amiga 43:0896).
 *
 ******************************************************************************/
static void street__amigaShowCar(
	int16_t index,
	int		how
) {
	int mode = STREET_AMIGA_IN;

	street_select(index);
	if (how == 1 ||
		(how == 2 && index == STREET_NOBODY && street_rank() == 1)) {
		mode = STREET_AMIGA_PASS;
	}
	street__amigaCar(mode);
}

/** ****************************************************************************
 *
 * \brief	Let the waitress come or go by chance.
 *
 * \param	leaving			False: she may come; true: she may leave.
 * \param	here			An opponent's car stands on the street.
 * \param	chance			Percent chance that she comes or leaves.
 * \param	goChance		Percent chance that she leaves right after
 *							coming.
 *
 * \retval	true	The waitress came or left.
 * \retval	false	Nothing happened.
 *
 * \details	Port of PC_1000_914c (Amiga 43:0000), the partner of
 *			street__waitress.
 *
 ******************************************************************************/
static bool street__amigaWaitress(
	bool	leaving,
	bool	here,
	int16_t chance,
	int16_t goChance
) {
	if (!leaving) {
		if (exe_readS16(STREET_WAITRESS) != 0 ||
			exe_readS16(STREET_SEEN) <= 2 || random_next(100) >= chance) {
			return false;
		}
		street__amigaWalk(false, here);
		exe_writeU16(STREET_WAITRESS, 1);
		if (random_next(100) < goChance) {
			screen_amigaWaitRetraces(100);
			street__amigaWalk(true, here);
			exe_writeU16(STREET_WAITRESS, 0);
			exe_writeU16(STREET_CALLED, 0);
		}

		return true;
	}

	if (exe_readS16(STREET_WAITRESS) != 1 || random_next(100) >= chance) {
		return false;
	}
	street__amigaWalk(true, here);
	exe_writeU16(STREET_WAITRESS, 0);
	exe_writeU16(STREET_CALLED, 0);
	exe_writeU16(STREET_SEEN, 0);

	return true;
}

/** ****************************************************************************
 *
 * \brief	Move the waitress between the left edge and her place.
 *
 * \param	leaving			True when she goes.
 * \param	here			An opponent's car hides her.
 *
 * \details	Port of PC_1f38_99d9 (Amiga 36:01a0). One frame a vertical
 *			blank: the strip comes back, the frame of 57:3d78 goes in at
 *			her column, then what stands before her. The steps are pairs
 *			of a count and a signed byte at 57:3dcc or 57:3ddc. Three
 *			blanks later her place on the floor 57:3d20 gets her, or the
 *			empty street back, so that cars drive before her.
 *
 ******************************************************************************/
static void street__amigaWalk(
	bool leaving,
	bool here
) {
	uint32_t sheet = STREET_AMIGA_SHEETS + (leaving ? 6 : 0);
	uint32_t steps = leaving ? STREET_AMIGA_GOES : STREET_AMIGA_COMES;

	int index = lib_indexFromAmigaId(amiga_readU16(STREET_AMIGA_HUNK, sheet));
	int columns = amiga_readU16(STREET_AMIGA_HUNK, sheet + 2);

	const lib_Resource * pSheet = lib_get(index);

	if (!pSheet || columns <= 0) {
		return;
	}

	int				 width = pSheet->width / columns;
	int				 height = pSheet->height / 2;
	int				 left = leaving ? STREET_AMIGA_STAND_X : -40;
	int				 count = amiga_readU16(STREET_AMIGA_HUNK, steps);
	int				 cell = 0;
	plat_ImageHandle onFloor = 0;
	plat_ImageHandle cover = street__amigaCover(here, &onFloor);
	plat_ImageHandle waitress = screen_amigaMasked(index);

	const int lane[4] = {
		0, STREET_AMIGA_LANE_Y, STREET_AMIGA_LANE_W, STREET_AMIGA_LANE_H
	};

	plat_copyRect(
		0,
		STREET_AMIGA_LANE_PAGE,
		0,
		STREET_AMIGA_LANE_Y,
		STREET_AMIGA_LANE_W,
		STREET_AMIGA_LANE_H
	);
	if (leaving) {
		plat_copyRect(
			STREET_AMIGA_STAND_PAGE,
			STREET_AMIGA_LANE_PAGE,
			STREET_AMIGA_STAND_X,
			STREET_AMIGA_LANE_Y,
			STREET_AMIGA_STAND_W,
			STREET_AMIGA_LANE_H
		);
	}

	for (int step = 0; step < STREET_AMIGA_FRAME_COUNT; step++) {
		cell = *amiga_data(
				   STREET_AMIGA_HUNK, STREET_AMIGA_FRAMES + (uint32_t)step, 1
			   ) -
			1;
		plat_copyRect(
			STREET_AMIGA_LANE_PAGE,
			0,
			0,
			STREET_AMIGA_LANE_Y,
			STREET_AMIGA_LANE_W,
			STREET_AMIGA_LANE_H
		);
		plat_drawImagePart(
			waitress,
			cell % columns * width,
			cell / columns * height,
			width,
			height,
			left,
			STREET_AMIGA_LANE_Y,
			lane
		);
		plat_drawImage(cover, 0, STREET_AMIGA_LANE_Y);
		screen_amigaWaitRetraces(1);

		count--;
		if (count == 0) {
			steps += 4;
			count = amiga_readU16(STREET_AMIGA_HUNK, steps);
		}
		if (count == 0xffff) {
			break;
		}
		left += (int8_t)*amiga_data(STREET_AMIGA_HUNK, steps + 2, 1);
	}
	screen_amigaWaitRetraces(3);

	int floorRows = STREET_AMIGA_LANE_H - STREET_AMIGA_LANE_FLOOR;

	if (leaving) {
		plat_copyRect(
			STREET_AMIGA_STAND_PAGE,
			STREET_AMIGA_FLOOR_PAGE,
			STREET_AMIGA_STAND_X,
			STREET_AMIGA_FLOOR,
			STREET_AMIGA_STAND_W,
			floorRows
		);
	} else {
		plat_selectPage(STREET_AMIGA_FLOOR_PAGE);
		plat_drawImagePart(
			waitress,
			cell % columns * width,
			cell / columns * height + STREET_AMIGA_LANE_FLOOR,
			width,
			floorRows,
			STREET_AMIGA_STAND_X,
			STREET_AMIGA_FLOOR,
			NULL
		);
		plat_drawImagePart(
			onFloor,
			STREET_AMIGA_STAND_X,
			0,
			STREET_AMIGA_STAND_W,
			floorRows,
			STREET_AMIGA_STAND_X,
			STREET_AMIGA_FLOOR,
			NULL
		);
		plat_selectPage(0);
	}
	plat_imageDestroy(waitress);
	plat_imageDestroy(cover);
	plat_imageDestroy(onFloor);
}

/** ****************************************************************************
 *
 * \brief	Cut out what stands before the waitress.
 *
 * \param	here			An opponent's car stands on the street.
 * \param	pOnFloor		Receives the same for the floor, without the
 *							car, from the strip's row 16 on.
 *
 * \return	Overlay for the strip.
 *
 * \details	Mask part of PC_1f38_99d9 (Amiga 36:01a0): picture 335,
 *			the man's outline (316 from row 3), in jail the bars (369),
 *			and 17 rows of the car's outline. The original puts the car
 *			buffer's first row at the strip's row 24, where the car
 *			stands. The port finds the car by drawing it over two
 *			colors.
 *
 ******************************************************************************/
static plat_ImageHandle street__amigaCover(
	bool			   here,
	plat_ImageHandle * pOnFloor
) {
	size_t	  size = STREET_AMIGA_LANE_W * STREET_AMIGA_LANE_H;
	size_t	  floorAt = STREET_AMIGA_LANE_W * STREET_AMIGA_LANE_FLOOR;
	int		  pageRows = STREET_AMIGA_LANE_H - STREET_AMIGA_LANE_FLOOR;
	uint8_t * pMask = calloc(size, 1);
	uint8_t * pLane = calloc(size, 1);

	plat_ImageHandle cover = 0;

	if (!pMask || !pLane) {
		free(pMask);
		free(pLane);

		return 0;
	}

	const int pictures[3] = {
		STREET_AMIGA_COVER, STREET_AMIGA_MAN, STREET_AMIGA_BARS
	};
	const int			 items = globals_place == STREET_AMIGA_JAIL ? 3 : 2;
	const lib_Resource * pPicture;

	for (int item = 0; item < items; item++) {
		int index = lib_indexFromAmigaId(pictures[item]);

		pPicture = lib_get(index);
		if (!pPicture) {
			continue;
		}

		uint8_t * pPixels =
			malloc((size_t)pPicture->width * pPicture->height);
		bool man = item == 1;
		int	 width = man ? STREET_AMIGA_MAN_W : STREET_AMIGA_LANE_W;
		int	 left = man ? STREET_AMIGA_MAN_X : 0;
		int	 skip = man ? 3 : 0;

		if (item == 2) {
			skip = STREET_AMIGA_LANE_Y;
		}

		if (width > pPicture->width) {
			width = pPicture->width;
		}
		if (pPixels && lib_decodePixels(index, pPixels)) {
			for (int row = 0;
				 row < STREET_AMIGA_LANE_H && row + skip < pPicture->height;
				 row++) {
				for (int column = 0; column < width; column++) {
					if (pPixels[(row + skip) * pPicture->width + column]) {
						pMask[row * STREET_AMIGA_LANE_W + left + column] = 1;
					}
				}
			}
		}
		free(pPixels);
	}

	/* The floor gets the mask without the car. */
	*pOnFloor = plat_imageCreateCutout(
		STREET_AMIGA_FLOOR_PAGE,
		0,
		STREET_AMIGA_FLOOR,
		STREET_AMIGA_LANE_W,
		pageRows,
		pMask + floorAt
	);

	if (here) {
		cars_AmigaOpponent opponent;
		cars_AmigaScene	   scene;
		size_t			   carAt = STREET_AMIGA_LANE_W * STREET_AMIGA_CAR_FIRST;

		int		  top = STREET_AMIGA_LANE_Y + STREET_AMIGA_CAR_FIRST;
		size_t	  carSize = STREET_AMIGA_LANE_W * STREET_AMIGA_CAR_ROWS;
		uint8_t * pCar = calloc(carSize, 1);

		street__amigaScene(&opponent, &scene);
		plat_selectPage(STREET_AMIGA_MASK_PAGE);
		for (uint8_t color = 0; pCar && color < 2; color++) {
			plat_fillRect(0, 0, PLAT_WIDTH, PLAT_HEIGHT, color);
			cars_amigaSceneDraw(&scene);
			plat_readPixels(
				STREET_AMIGA_MASK_PAGE,
				0,
				top,
				STREET_AMIGA_LANE_W,
				STREET_AMIGA_CAR_ROWS,
				color ? pLane : pCar
			);
		}
		plat_selectPage(0);
		for (size_t pixel = 0; pCar && pixel < carSize; pixel++) {
			if (pCar[pixel] == pLane[pixel]) {
				pMask[carAt + pixel] = 1;
			}
		}
		free(pCar);
	}

	cover = plat_imageCreateCutout(
		0,
		0,
		STREET_AMIGA_LANE_Y,
		STREET_AMIGA_LANE_W,
		STREET_AMIGA_LANE_H,
		pMask
	);
	free(pMask);
	free(pLane);

	return cover;
}

/** ****************************************************************************
 *
 * \brief	Look under the hood of the opponent's car.
 *
 * \details	Port of PC_1000_a265 (Amiga 43:1066): a new car of the
 *			model (two random draws) shows its engine bay for 110 units
 *			or until a key or a click.
 *
 ******************************************************************************/
static void street__amigaUnderHood(void) {
	plat_copyRect(0, STREET_AMIGA_BAY_PAGE, 24, 0, 200, 189);
	garage_amigaPeek(street_hoodCar());
	screen_amigaShowStatus(NULL);
	screen_amigaWaitKey(STREET_AMIGA_BAY);
	plat_copyRect(STREET_AMIGA_BAY_PAGE, 0, 24, 0, 200, 189);
}

/** ****************************************************************************
 *
 * \brief	Let the player call an opponent met before.
 *
 * \retval	true	An opponent was called.
 * \retval	false	Nobody to call, or the list was left.
 *
 * \details	Port of PC_1000_9a83 and PC_1000_9af4 (Amiga 43:08da,
 *			43:094a) with screen 17. An opponent on the street drives
 *			off first.
 *
 ******************************************************************************/
static bool street__amigaChoose(void) {
	const char * pNames[STREET_LISTED];
	int16_t		 indexes[STREET_LISTED];
	int			 count = 0;
	int			 selected = 0;
	int			 picture;

	screen_amigaShowStatus(NULL);
	*exe_data(STATE_ADS_DONE) = street_rank() == 0 ? 1 : 0;
	for (int index = 0; index < STREET_LISTED; index++) {
		int record = STATE_ADS + index * STATE_AD_SIZE;

		if (*exe_data((uint16_t)(record + STREET_AD_STATE)) == STREET_MET) {
			pNames[count] = hotdata_amigaDriver(index, &picture);
			indexes[count++] = (int16_t)index;
		}
	}
	if (count == 0) {
		screen_amigaMessage(STREET_AMIGA_NOBODY, 0);

		return false;
	}
	if (screen_amigaNames(pNames, count, &selected) != -3) {
		return false;
	}
	if (exe_readS16(STREET_HERE) != 0) {
		street__amigaCar(STREET_AMIGA_OUT);
	}
	street__amigaShowCar(indexes[selected], 0);

	return true;
}
