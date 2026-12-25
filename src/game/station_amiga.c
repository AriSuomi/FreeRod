/** ****************************************************************************
 *
 * \file	station_amiga.c
 *
 * \brief	Amiga mode: Gus' Gas.
 *
 * \details	Port of PC_1000_b8a1 (Amiga 54:0656) and its helpers in hunk
 *			54. The Amiga station has its own pictures (338 to 342), a
 *			rag in place of the squeegee, the windshields as hotspots
 *			and a pump meter drawn with lines. The original cuts parts
 *			of the car out of the DrawCar buffer to put them between the
 *			pump or the attendant and their foreground; the port draws
 *			the stopped car again, limited to the same rectangles.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/station.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "game/amiga.h"
#include "game/cars.h"
#include "game/effects.h"
#include "game/exe.h"
#include "game/game.h"
#include "game/globals.h"
#include "game/lib.h"
#include "game/music.h"
#include "game/screen.h"
#include "game/state.h"
#include "game/video.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define STATION_AMIGA_PLACE	 3	 /**< 57:451c at the station. */
#define STATION_AMIGA_GARAGE 1	 /**< 57:451c after leaving. */
#define STATION_AMIGA_SCREEN 23	 /**< Screen 0x17. */
#define STATION_AMIGA_WAIT	 3	 /**< WaitEvent units per poll. */
#define STATION_AMIGA_BOTTOM 182 /**< DrawCar bottom row (0xb6). */
#define STATION_AMIGA_GAP	 6	 /**< 57:6970: car rows not drawn. */
#define STATION_AMIGA_FLOOR	 79	 /**< FUN_002e05c0: rows above bottom. */
#define STATION_AMIGA_ROWS	 81	 /**< FUN_002e05c0: rows it saves. */
#define STATION_AMIGA_PLACES 6	 /**< Bytes a model at 57:5ae4. */

/*
 * Pictures (resource numbers).
 */
#define STATION_AMIGA_POSES	 338 /**< 0x152: the attendant, 4 poses. */
#define STATION_AMIGA_PUMP	 339 /**< 0x153: behind the pump column. */
#define STATION_AMIGA_EMPTY	 340 /**< 0x154: pump without the nozzle. */
#define STATION_AMIGA_SCENE	 341 /**< 0x155: the station. */
#define STATION_AMIGA_FRONT	 342 /**< 0x156: mask of the foreground. */
#define STATION_AMIGA_HUNG	 307 /**< 0x133: pump with the nozzle. */
#define STATION_AMIGA_NOZZLE 308 /**< 0x134: nozzle in the filler. */
#define STATION_AMIGA_CAP	 309 /**< 0x135: open filler. */
#define STATION_AMIGA_BUCKET 310 /**< 0x136: bucket without the rag. */

/*
 * Places on the screen.
 */
#define STATION_AMIGA_POSE_X	200 /**< The attendant's rectangle. */
#define STATION_AMIGA_POSE_Y	96
#define STATION_AMIGA_POSE_W	48
#define STATION_AMIGA_POSE_H	52
#define STATION_AMIGA_POSE_BACK 7  /**< Pose rows above the floor. */
#define STATION_AMIGA_PUMP_X	56 /**< The pump column. */
#define STATION_AMIGA_PUMP_Y	114
#define STATION_AMIGA_PUMP_W	24
#define STATION_AMIGA_PUMP_H	62
#define STATION_AMIGA_BUCKET_X	95 /**< The bucket. */
#define STATION_AMIGA_BUCKET_Y	177
#define STATION_AMIGA_BUCKET_W	24
#define STATION_AMIGA_BUCKET_H	14
#define STATION_AMIGA_CAP_LEFT	16 /**< Cap box: left of the filler. */
#define STATION_AMIGA_CAP_UP	5  /**< Cap box: rows above it. */
#define STATION_AMIGA_CAP_W		24
#define STATION_AMIGA_CAP_H		12
#define STATION_AMIGA_METER_Y	123 /**< Row of the meter lines (0x7b). */
#define STATION_AMIGA_LIGHT		15	/**< Pen of a lit meter line. */
#define STATION_AMIGA_PIECE_UP	33	/**< Car rows the attendant covers. */

/*
 * Pages that stand for the saved rectangles.
 */
#define STATION_AMIGA_FLOOR_PAGE  4 /**< 57:3d20, the floor. */
#define STATION_AMIGA_POSE_PAGE	  5 /**< Behind the attendant. */
#define STATION_AMIGA_BUCKET_PAGE 6 /**< The bucket with the rag. */
#define STATION_AMIGA_CAP_PAGE	  7 /**< Cap box before the pump. */
#define STATION_AMIGA_FREE_PAGE	  8 /**< Cap box with the pump free. */

/*
 * Events of screen 23 and pointers.
 */
#define STATION_AMIGA_RAG	   1 /**< The rag in the bucket. */
#define STATION_AMIGA_PUMP_HIT 2 /**< The pump. */
#define STATION_AMIGA_GUS	   3 /**< The attendant. */
#define STATION_AMIGA_FILLER   4 /**< The tank cap. */
#define STATION_AMIGA_FRONT_WS 5 /**< The front windshield. */
#define STATION_AMIGA_REAR_WS  6 /**< The rear windshield. */
#define STATION_AMIGA_HAND	   2 /**< Pointer: empty hand. */
#define STATION_AMIGA_HOLDING  3 /**< Pointer: the nozzle. */
#define STATION_AMIGA_WIPING   4 /**< Pointer: the rag. */

/*
 * Gas and money.
 */
#define STATION_AMIGA_FILL	   30  /**< Units per fill. */
#define STATION_AMIGA_TANK	   190 /**< Units of a full tank. */
#define STATION_AMIGA_KEEP	   170 /**< Most units kept on leaving. */
#define STATION_AMIGA_FINE	   10  /**< Dollars for a nozzle left out. */
#define STATION_AMIGA_PATIENCE 40  /**< Idle polls before service. */
#define STATION_AMIGA_FLOW	   3   /**< Meter ticks before a fill. */

/*
 * Vertical blanks the original spends on loading and drawing, measured in
 * Copperline (docs/amiga.md). The Delays of DrawCar come on top.
 */
#define STATION_AMIGA_WAIT_IN	  34 /**< Before the car comes in. */
#define STATION_AMIGA_WAIT_PARKED 5	 /**< Before the pointer is back. */
#define STATION_AMIGA_WAIT_CAP	  13 /**< Before the filler shows open. */
#define STATION_AMIGA_WAIT_POSE	  3	 /**< Before each pose of Gus. */
#define STATION_AMIGA_WAIT_OUT	  41 /**< Before the car leaves. */
#define STATION_AMIGA_WAIT_HOME	  4	 /**< Before the scene fades out. */

/*
 * Messages.
 */
#define STATION_AMIGA_SERVICE  0x44 /**< Full service. */
#define STATION_AMIGA_NOT_FULL 0x45 /**< The tank is not full. */
#define STATION_AMIGA_HEY	   0x46 /**< Pay attention. */
#define STATION_AMIGA_GO_AWAY  0x47 /**< Get out of my face. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * State of a visit: the locals of PC_1000_b8a1 that PC_1000_b717 gets,
 * the hotspot flags 57:4cde..4ce2 and the car's places 57:1566..1572.
 */
typedef struct station__amiga_visit_tag {
	int16_t			hand;		  /**< Pointer: 2, 3 nozzle, 4 rag. */
	int16_t			fills;		  /**< Fills the tank has room for. */
	int16_t			price;		  /**< Dollars per fill. */
	int16_t			patience;	  /**< Idle polls left. */
	int16_t			ticks;		  /**< Meter ticks since the last fill. */
	uint16_t		meter;		  /**< 57:4cd0: meter tick count. */
	bool			selfService;  /**< False once the attendant came. */
	bool			nozzleInTank; /**< The nozzle is in the filler. */
	bool			nozzleOnPump; /**< The nozzle hangs on the pump. */
	bool			fineDue;	  /**< A nozzle left out costs $10. */
	bool			pumping;	  /**< Gas flows. */
	bool			pumped;		  /**< Some gas was bought. */
	bool			ragOn;		  /**< 57:4cde: the rag is a hotspot. */
	bool			pumpOn;		  /**< 57:4ce0: the pump is a hotspot. */
	bool			capOn;		  /**< 57:4ce2: the cap is a hotspot. */
	int				pumpWidth;	  /**< 57:4ce4: pump columns redrawn. */
	int				fillerX;	  /**< 57:1570. */
	int				fillerY;	  /**< 57:1572. */
	int				frontX;		  /**< 57:1568: front windshield. */
	int				frontY;		  /**< 57:156a. */
	int				rearX;		  /**< 57:156c: rear windshield. */
	int				rearY;		  /**< 57:156e. */
	bool			rear;		  /**< 57:1566: the car has a rear one. */
	cars_AmigaScene scene;		  /**< Floor and foreground. */
} station__AmigaVisit;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static void station__amigaPlaces(
	station__AmigaVisit * pVisit
);

static void station__amigaFront(
	station__AmigaVisit * pVisit
);

static void station__amigaSpotsOff(
	station__AmigaVisit * pVisit
);

static void station__amigaSpotsStart(
	station__AmigaVisit * pVisit
);

static void station__amigaSpotsPumping(
	station__AmigaVisit * pVisit
);

static void station__amigaSpotsNozzle(
	station__AmigaVisit * pVisit
);

static void station__amigaSpotsRag(
	station__AmigaVisit * pVisit
);

static void station__amigaCap(
	const station__AmigaVisit * pVisit,
	int							picture
);

static void station__amigaPump(
	bool hung,
	int	 width
);

static void station__amigaStands(
	station__AmigaVisit * pVisit
);

static void station__amigaMeter(
	station__AmigaVisit * pVisit,
	int					  step
);

static void station__amigaPointer(
	station__AmigaVisit * pVisit,
	int16_t				  number
);

static void station__amigaPay(
	int32_t dollars
);

static void station__amigaLeave(
	station__AmigaVisit * pVisit
);

static void station__amigaDraw(
	int picture,
	int left,
	int top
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
 * \brief	Drive into the gas station, fill the tank and drive away.
 *
 * \details	Port of PC_1000_b8a1 (Amiga 54:0656). Picture 341 with the
 *			sitting attendant (pose 0 of 338) is saved as the floor
 *			(FUN_002e05c0(0xb6), Amiga 45:05c0), the car drives in
 *			behind the foreground of mask 342 (DrawCar mode 1) and the
 *			pump column is built from 339, the car and 340 or 307.
 *			WaitEvent(3) on screen 23 then gives: the timeout, which
 *			counts down 40 idle polls before full service at twice the
 *			price or ticks the meter and fills 30 units every fourth
 *			tick; the rag (1), which only changes the pointer and the
 *			hotspots; the pump (2), which takes the nozzle or hangs it
 *			up and leaves after gas was bought or without the money
 *			for a fill; the attendant (3), a message; the cap (4),
 *			which takes the nozzle out or puts it in and starts the
 *			gas. The windshields (5, 6) do nothing. Prices, fills and the
 *			fine are the PC's. Mixed mode has its times, too: 20 ticks per
 *			idle poll and 76 per fill (0.27 and 1.04 s, not 0.3 and 1.2).
 *
 ******************************************************************************/
void station_amigaVisit(void) {
	uint16_t			car = exe_readU16(STATE_CAR);
	station__AmigaVisit visit = { 0 };
	plat_ImageHandle	poses =
		screen_amigaMasked(lib_indexFromAmigaId(STATION_AMIGA_POSES));

	visit.scene.bottom = STATION_AMIGA_BOTTOM;
	visit.scene.floorPage = STATION_AMIGA_FLOOR_PAGE;
	visit.scene.gap = STATION_AMIGA_GAP;
	visit.scene.pauses = true;
	globals_place = STATION_AMIGA_PLACE;

	plat_drawImage(
		screen_resourceImage(lib_indexFromAmigaId(STATION_AMIGA_SCENE)), 0, 0
	);
	plat_copyRect(
		0,
		STATION_AMIGA_POSE_PAGE,
		STATION_AMIGA_POSE_X,
		STATION_AMIGA_POSE_Y,
		STATION_AMIGA_POSE_W,
		STATION_AMIGA_POSE_H
	);
	plat_drawImagePart(
		poses,
		0,
		0,
		STATION_AMIGA_POSE_W,
		STATION_AMIGA_POSE_H,
		STATION_AMIGA_POSE_X,
		STATION_AMIGA_POSE_Y,
		NULL
	);
	plat_imageDestroy(poses);
	plat_copyRect(
		0,
		STATION_AMIGA_FLOOR_PAGE,
		0,
		STATION_AMIGA_BOTTOM - STATION_AMIGA_FLOOR,
		PLAT_WIDTH,
		STATION_AMIGA_ROWS
	);

	/*
	 * AmigaSetScreen(0x10) shows the status line with the bankroll and
	 * fades in palette 3.
	 */
	video_amigaSetStatusColors(3);
	screen_amigaBankroll();
	video_amigaSetScreen(0x10);
	video_amigaPaint = *exe_data((uint16_t)(car + STATE_CAR_PAINT));
	video_amigaSetCarPaint(video_amigaPaint);

	station__amigaFront(&visit);
	screen_amigaWaitRetraces(STATION_AMIGA_WAIT_IN);
	cars_amigaSceneIn(&visit.scene);
	screen_amigaWaitRetraces(STATION_AMIGA_WAIT_PARKED);
	station__amigaPlaces(&visit);
	video_amigaSetPointer(STATION_AMIGA_HAND);

	visit.hand = STATION_AMIGA_HAND;
	video_amigaSetPointer(STATION_AMIGA_HAND);
	screen_amigaPollPointer();
	plat_copyRect(
		0,
		STATION_AMIGA_BUCKET_PAGE,
		STATION_AMIGA_BUCKET_X,
		STATION_AMIGA_BUCKET_Y,
		STATION_AMIGA_BUCKET_W,
		STATION_AMIGA_BUCKET_H
	);

	int capLeft = visit.fillerX - STATION_AMIGA_CAP_LEFT;
	int capTop = visit.fillerY - STATION_AMIGA_CAP_UP;

	plat_copyRect(
		0,
		STATION_AMIGA_CAP_PAGE,
		capLeft,
		capTop,
		STATION_AMIGA_CAP_W,
		STATION_AMIGA_CAP_H
	);

	/*
	 * 57:1544 is clear while the original puts both pumps into its work
	 * picture, so the screen keeps the rows the mover left there.
	 */
	plat_copyRect(
		0,
		STATION_AMIGA_FREE_PAGE,
		capLeft,
		capTop,
		STATION_AMIGA_CAP_W,
		STATION_AMIGA_CAP_H
	);
	plat_selectPage(STATION_AMIGA_FREE_PAGE);
	station__amigaPump(false, STATION_AMIGA_PUMP_W);
	plat_selectPage(0);
	visit.pumpWidth = visit.fillerX - STATION_AMIGA_PUMP_X;
	if (STATION_AMIGA_PUMP_W < visit.pumpWidth) {
		visit.pumpWidth = STATION_AMIGA_PUMP_W;
	}

	visit.patience = STATION_AMIGA_PATIENCE;
	visit.nozzleInTank = false;
	visit.nozzleOnPump = true;
	visit.selfService = true;
	visit.fineDue = true;
	visit.price = 1;
	visit.pumping = false;
	visit.fills = (int16_t)((STATION_AMIGA_TANK -
							 exe_readS16((uint16_t)(car + STATE_CAR_FUEL))) /
							STATION_AMIGA_FILL);
	screen_amigaWaitRetraces(STATION_AMIGA_WAIT_CAP);
	station__amigaCap(&visit, STATION_AMIGA_CAP);
	station__amigaSpotsStart(&visit);

	for (;;) {
		int ticks = visit.pumping
			? STATION_FILL_TICKS / (STATION_AMIGA_FLOW + 1)
			: STATION_TICKS;

		int16_t event = screen_amigaPoll(
			STATION_AMIGA_SCREEN, STATION_AMIGA_WAIT, ticks
		);
		int32_t money = (int32_t)exe_readU32(STATE_MONEY);

		switch (event) {
			case 0:
				if (visit.hand == STATION_AMIGA_WIPING) {
					break;
				}
				if (!visit.pumping) {
					visit.patience--;
					if (visit.patience > 0) {
						break;
					}
					station__amigaSpotsOff(&visit);
					visit.price = (int16_t)(visit.price * 2);
					station__amigaStands(&visit);
					screen_amigaMessage(STATION_AMIGA_SERVICE, 0);
					visit.selfService = false;
					if (visit.pumped) {
						station__amigaLeave(&visit);
						return;
					}
					visit.fineDue = false;
					if (visit.hand == STATION_AMIGA_HAND) {
						station__amigaPump(false, visit.pumpWidth);
						visit.nozzleOnPump = false;
					}
					station__amigaCap(&visit, STATION_AMIGA_NOZZLE);
					visit.nozzleInTank = true;
					station__amigaPointer(&visit, STATION_AMIGA_HAND);
					station__amigaMeter(&visit, 1);
					visit.pumping = true;
					break;
				}
				station__amigaMeter(&visit, 2);
				visit.ticks++;
				if (visit.ticks <= STATION_AMIGA_FLOW) {
					break;
				}
				visit.ticks = 0;
				visit.fills--;

				uint16_t fuelAt = (uint16_t)(car + STATE_CAR_FUEL);

				exe_writeU16(
					fuelAt,
					(uint16_t)(exe_readS16(fuelAt) + STATION_AMIGA_FILL)
				);
				visit.pumped = true;
				station__amigaPay(money < visit.price ? money : visit.price);
				money = (int32_t)exe_readU32(STATE_MONEY);
				if (visit.fills == 0 || money < visit.price) {
					station__amigaMeter(&visit, 3);
					if (!visit.selfService) {
						station__amigaLeave(&visit);
						return;
					}
					visit.pumping = false;
				}
				break;

			case STATION_AMIGA_RAG:
				if (!visit.ragOn) {
					break;
				}
				if (visit.hand == STATION_AMIGA_HAND) {
					station__amigaPointer(&visit, STATION_AMIGA_WIPING);
					station__amigaDraw(
						STATION_AMIGA_BUCKET,
						STATION_AMIGA_BUCKET_X,
						STATION_AMIGA_BUCKET_Y
					);
					station__amigaSpotsRag(&visit);
				} else {
					station__amigaPointer(&visit, STATION_AMIGA_HAND);
					plat_copyRect(
						STATION_AMIGA_BUCKET_PAGE,
						0,
						STATION_AMIGA_BUCKET_X,
						STATION_AMIGA_BUCKET_Y,
						STATION_AMIGA_BUCKET_W,
						STATION_AMIGA_BUCKET_H
					);
					station__amigaSpotsStart(&visit);
				}
				break;

			case STATION_AMIGA_PUMP_HIT:
				if (!visit.pumpOn) {
					break;
				}
				if (visit.hand == STATION_AMIGA_HAND) {
					station__amigaPointer(&visit, STATION_AMIGA_HOLDING);
					station__amigaPump(false, visit.pumpWidth);
					visit.nozzleOnPump = false;
					station__amigaSpotsNozzle(&visit);
					visit.pumping = false;
					break;
				}
				if (money < visit.price || visit.pumped) {
					visit.fineDue = false;
					station__amigaLeave(&visit);
					return;
				}
				station__amigaPointer(&visit, STATION_AMIGA_HAND);
				station__amigaPump(true, visit.pumpWidth);
				visit.nozzleOnPump = true;
				station__amigaSpotsStart(&visit);
				visit.pumping = false;
				break;

			case STATION_AMIGA_GUS:
				screen_amigaMessage(STATION_AMIGA_GO_AWAY, 0);
				break;

			case STATION_AMIGA_FILLER:
				if (!visit.capOn) {
					break;
				}
				if (visit.hand == STATION_AMIGA_HAND) {
					station__amigaMeter(&visit, 3);
					station__amigaCap(&visit, STATION_AMIGA_CAP);
					visit.nozzleInTank = false;
					station__amigaPointer(&visit, STATION_AMIGA_HOLDING);
					if (visit.fills > 0 && visit.price <= money) {
						screen_amigaMessage(STATION_AMIGA_NOT_FULL, 0);
					}
					station__amigaSpotsNozzle(&visit);
					visit.pumping = false;
				} else if (visit.fills == 0 || money < visit.price) {
					screen_amigaMessage(STATION_AMIGA_HEY, 0);
				} else {
					station__amigaCap(&visit, STATION_AMIGA_NOZZLE);
					visit.nozzleInTank = true;
					station__amigaPointer(&visit, STATION_AMIGA_HAND);
					station__amigaMeter(&visit, 1);
					station__amigaSpotsPumping(&visit);
					visit.pumping = true;
				}
				break;

			default:
				break;
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Find the filler and the windshields of the stopped car.
 *
 * \param	pVisit			Visit; receives the places.
 *
 * \details	PC_1f38_8866 (Amiga 33:0000) reads the 6 bytes of the model
 *			at 57:5ae4 (SR_data block 6, loaded into STATE_MODEL_POS),
 *			unsigned: filler, rear and front windshield.
 *			DrawCar (Amiga 33:0778) mode 1 adds the car's left edge
 *			(57:1560) and top row (57:1562, bottom minus the body
 *			height minus one) to the filler, and to the windshields
 *			when the front one is not zero. 57:1566 says whether both
 *			bytes of the rear one are set.
 *
 ******************************************************************************/
static void station__amigaPlaces(
	station__AmigaVisit * pVisit
) {
	uint16_t		car = exe_readU16(STATE_CAR);
	int				model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));
	const uint8_t * pBytes =
		exe_data((uint16_t)(STATE_MODEL_POS + model * STATION_AMIGA_PLACES));
	int left = exe_readS16(STATE_CAR_LEFT);
	int top = exe_readS16(STATE_CAR_TOP);

	pVisit->fillerX = pBytes[0] + left;
	pVisit->fillerY = pBytes[1] + top;
	pVisit->rearX = pBytes[2];
	pVisit->rearY = pBytes[3];
	pVisit->rear = pBytes[2] != 0 && pBytes[3] != 0;
	pVisit->frontX = pBytes[4];
	pVisit->frontY = pBytes[5];
	if (pVisit->frontX > 0) {
		pVisit->frontX += left;
		pVisit->frontY += top;
		pVisit->rearX += left;
		pVisit->rearY += top;
	}
}

/** ****************************************************************************
 *
 * \brief	Make the foreground the car passes behind.
 *
 * \param	pVisit			Visit; receives the image in its scene.
 *
 * \details	DrawCar parameter 6 (0x156): FUN_000405f4 (Amiga 3:05f4)
 *			puts mask 342 into the bottom rows of the mask bitmap
 *			57:4b08, so that its last row meets the car's row 57:6970
 *			above the bottom. On the screen that is rows 107..175 from
 *			column 0, where the mask matches picture 341. The image
 *			holds the floor (page 57:3d20) where the mask is set.
 *
 ******************************************************************************/
static void station__amigaFront(
	station__AmigaVisit * pVisit
) {
	int					 index = lib_indexFromAmigaId(STATION_AMIGA_FRONT);
	const lib_Resource * pMask = lib_get(index);

	plat_imageDestroy(pVisit->scene.front);
	pVisit->scene.front = 0;
	if (!pMask) {
		return;
	}

	int		  width = pMask->width;
	int		  rows = pMask->height;
	size_t	  size = (size_t)width * (size_t)rows;
	uint8_t * pBits = malloc(size);

	if (pBits && lib_decodePixels(index, pBits)) {
		int top = STATION_AMIGA_BOTTOM - STATION_AMIGA_GAP - rows;

		pVisit->scene.front = plat_imageCreateCutout(
			STATION_AMIGA_FLOOR_PAGE, 0, top, width, rows, pBits
		);
		pVisit->scene.frontRows = rows;
	}
	free(pBits);
}

/** ****************************************************************************
 *
 * \brief	Switch off every hotspot of the station.
 *
 * \param	pVisit			Visit.
 *
 * \details	Port of PC_1000_b456 (Amiga 54:0000).
 *
 ******************************************************************************/
static void station__amigaSpotsOff(
	station__AmigaVisit * pVisit
) {
	screen_amigaSpotsOff();
	pVisit->capOn = false;
	pVisit->pumpOn = false;
	pVisit->ragOn = false;
}

/** ****************************************************************************
 *
 * \brief	Hotspots with an empty hand: the pump and the rag.
 *
 * \param	pVisit			Visit.
 *
 * \details	Port of PC_1000_b4de (Amiga 54:0082).
 *
 ******************************************************************************/
static void station__amigaSpotsStart(
	station__AmigaVisit * pVisit
) {
	station__amigaSpotsOff(pVisit);
	screen_amigaSpot(STATION_AMIGA_PUMP_HIT, 0x3e, 0x72, 0xc, 0x14);
	screen_amigaSpot(STATION_AMIGA_RAG, 0x54, 0xa8, 0x1f, 0xf);
	pVisit->pumpOn = true;
	pVisit->ragOn = true;
}

/** ****************************************************************************
 *
 * \brief	Hotspot while the gas flows: the cap.
 *
 * \param	pVisit			Visit.
 *
 * \details	Port of PC_1000_b525 (Amiga 54:00d6).
 *
 ******************************************************************************/
static void station__amigaSpotsPumping(
	station__AmigaVisit * pVisit
) {
	station__amigaSpotsOff(pVisit);
	screen_amigaSpot(
		STATION_AMIGA_FILLER,
		pVisit->fillerX - 10,
		pVisit->fillerY - 5,
		0x12,
		0xc
	);
	pVisit->capOn = true;
}

/** ****************************************************************************
 *
 * \brief	Hotspots while holding the nozzle: the pump and the cap.
 *
 * \param	pVisit			Visit.
 *
 * \details	Port of PC_1000_b552 (Amiga 54:0118).
 *
 ******************************************************************************/
static void station__amigaSpotsNozzle(
	station__AmigaVisit * pVisit
) {
	station__amigaSpotsOff(pVisit);
	screen_amigaSpot(STATION_AMIGA_PUMP_HIT, 0x36, 0x72, 0xc, 0x14);
	screen_amigaSpot(
		STATION_AMIGA_FILLER, pVisit->fillerX - 1, pVisit->fillerY - 1, 10, 9
	);
	pVisit->capOn = true;
	pVisit->pumpOn = true;
}

/** ****************************************************************************
 *
 * \brief	Hotspots while holding the rag.
 *
 * \param	pVisit			Visit.
 *
 * \details	Port of PC_1000_b59b (Amiga 54:0174): the windshields, the
 *			bucket and the attendant.
 *
 ******************************************************************************/
static void station__amigaSpotsRag(
	station__AmigaVisit * pVisit
) {
	station__amigaSpotsOff(pVisit);
	if (pVisit->rear) {
		screen_amigaSpot(
			STATION_AMIGA_REAR_WS, pVisit->rearX, pVisit->rearY, 0x14, 0x13
		);
	}
	screen_amigaSpot(
		STATION_AMIGA_FRONT_WS, pVisit->frontX, pVisit->frontY, 0x16, 0x13
	);
	screen_amigaSpot(STATION_AMIGA_RAG, 0x3e, 0xa5, 0x35, 0x12);
	screen_amigaSpot(STATION_AMIGA_GUS, 0xc4, 0x5a, 0x10, 0xe);
	pVisit->ragOn = true;
}

/** ****************************************************************************
 *
 * \brief	Draw the cap box with the open filler or the nozzle.
 *
 * \param	pVisit			Visit.
 * \param	picture			STATION_AMIGA_CAP or STATION_AMIGA_NOZZLE.
 *
 * \details	Port of PC_1000_b61b (Amiga 54:0202): the box saved with the
 *			nozzle on the pump, or the one saved after the free pump was
 *			drawn, with the picture in its bottom right corner.
 *
 ******************************************************************************/
static void station__amigaCap(
	const station__AmigaVisit * pVisit,
	int							picture
) {
	int					 left = pVisit->fillerX - STATION_AMIGA_CAP_LEFT;
	int					 top = pVisit->fillerY - STATION_AMIGA_CAP_UP;
	int					 index = lib_indexFromAmigaId(picture);
	const lib_Resource * pPicture = lib_get(index);
	const int			 clip[4] = {
		   left, top, STATION_AMIGA_CAP_W, STATION_AMIGA_CAP_H
	};

	plat_copyRect(
		pVisit->nozzleOnPump ? STATION_AMIGA_CAP_PAGE : STATION_AMIGA_FREE_PAGE,
		0,
		left,
		top,
		STATION_AMIGA_CAP_W,
		STATION_AMIGA_CAP_H
	);
	if (!pPicture) {
		return;
	}

	plat_ImageHandle image = screen_amigaMasked(index);

	plat_drawImagePart(
		image,
		0,
		0,
		pPicture->width,
		pPicture->height,
		left + STATION_AMIGA_CAP_W - pPicture->width,
		top + STATION_AMIGA_CAP_H - pPicture->height,
		clip
	);
	plat_imageDestroy(image);
}

/** ****************************************************************************
 *
 * \brief	Draw the pump column with the nozzle hung up or taken.
 *
 * \param	hung			True for the nozzle on the pump.
 * \param	width			Columns drawn from the left (57:4ce4).
 *
 * \details	Port of FUN_00370410 (Amiga 54:0410) with the pictures the
 *			station builds: 339, the car rows that DrawCar copied to
 *			57:4cd2 (from the top of the body, at most 62 rows and 5
 *			fewer than the body has) and 307 or 340 on top.
 *
 ******************************************************************************/
static void station__amigaPump(
	bool hung,
	int	 width
) {
	const int clip[4] = {
		STATION_AMIGA_PUMP_X, STATION_AMIGA_PUMP_Y, width, STATION_AMIGA_PUMP_H
	};

	if (width <= 0) {
		return;
	}
	plat_drawImagePart(
		screen_resourceImage(lib_indexFromAmigaId(STATION_AMIGA_PUMP)),
		0,
		0,
		STATION_AMIGA_PUMP_W,
		STATION_AMIGA_PUMP_H,
		STATION_AMIGA_PUMP_X,
		STATION_AMIGA_PUMP_Y,
		clip
	);

	int height = exe_readS16(STATE_CAR_HEIGHT);
	int rows = height - (STATION_AMIGA_GAP - 1);
	int top = STATION_AMIGA_BOTTOM - height;

	if (rows > STATION_AMIGA_PUMP_H) {
		rows = STATION_AMIGA_PUMP_H;
	}

	int bottom = top + rows;

	if (top < STATION_AMIGA_PUMP_Y) {
		top = STATION_AMIGA_PUMP_Y;
	}
	if (bottom > STATION_AMIGA_PUMP_Y + STATION_AMIGA_PUMP_H) {
		bottom = STATION_AMIGA_PUMP_Y + STATION_AMIGA_PUMP_H;
	}
	if (bottom > top) {
		const int piece[4] = { STATION_AMIGA_PUMP_X, top, width, bottom - top };

		cars_amigaDrawParked(STATION_AMIGA_BOTTOM - 1, piece);
	}

	int index = lib_indexFromAmigaId(
		hung ? STATION_AMIGA_HUNG : STATION_AMIGA_EMPTY
	);
	plat_ImageHandle image = screen_amigaMasked(index);

	plat_drawImagePart(
		image,
		0,
		0,
		STATION_AMIGA_PUMP_W,
		STATION_AMIGA_PUMP_H,
		STATION_AMIGA_PUMP_X,
		STATION_AMIGA_PUMP_Y,
		clip
	);
	plat_imageDestroy(image);
}

/** ****************************************************************************
 *
 * \brief	Let the attendant get up.
 *
 * \param	pVisit			Visit; its foreground follows the new floor.
 *
 * \details	Port of FUN_003702b6 (Amiga 54:02b6): pose 3 of 338 goes
 *			into the floor (rows 7 on, from row 103), then poses 1 to 3
 *			appear with the car rows DrawCar copied to 57:4cda in front
 *			(from the car's top row 57:1562, 33 rows fewer than the
 *			body), ten vertical blanks and the drawing apart.
 *
 ******************************************************************************/
static void station__amigaStands(
	station__AmigaVisit * pVisit
) {
	plat_ImageHandle poses =
		screen_amigaMasked(lib_indexFromAmigaId(STATION_AMIGA_POSES));
	int floor = STATION_AMIGA_POSE_Y + STATION_AMIGA_POSE_BACK;
	int floorRows = STATION_AMIGA_POSE_H - STATION_AMIGA_POSE_BACK;

	plat_selectPage(STATION_AMIGA_FLOOR_PAGE);
	plat_copyRect(
		STATION_AMIGA_POSE_PAGE,
		STATION_AMIGA_FLOOR_PAGE,
		STATION_AMIGA_POSE_X,
		floor,
		STATION_AMIGA_POSE_W,
		floorRows
	);
	plat_drawImagePart(
		poses,
		3 * STATION_AMIGA_POSE_W,
		STATION_AMIGA_POSE_BACK,
		STATION_AMIGA_POSE_W,
		floorRows,
		STATION_AMIGA_POSE_X,
		floor,
		NULL
	);
	plat_selectPage(0);
	station__amigaFront(pVisit);

	int height = exe_readS16(STATE_CAR_HEIGHT);
	int top = STATION_AMIGA_BOTTOM - height - 1;
	int rows = height - STATION_AMIGA_PIECE_UP;
	int poseBottom = STATION_AMIGA_POSE_Y + STATION_AMIGA_POSE_H;

	if (top < STATION_AMIGA_POSE_Y) {
		rows -= STATION_AMIGA_POSE_Y - top;
		top = STATION_AMIGA_POSE_Y;
	}
	if (top + rows > poseBottom) {
		rows = poseBottom - top;
	}

	const int piece[4] = {
		STATION_AMIGA_POSE_X, top, STATION_AMIGA_POSE_W, rows
	};

	for (int pose = 1; pose <= 3; pose++) {
		screen_amigaWaitRetraces(STATION_AMIGA_WAIT_POSE);
		plat_copyRect(
			STATION_AMIGA_POSE_PAGE,
			0,
			STATION_AMIGA_POSE_X,
			STATION_AMIGA_POSE_Y,
			STATION_AMIGA_POSE_W,
			STATION_AMIGA_POSE_H
		);
		plat_drawImagePart(
			poses,
			pose * STATION_AMIGA_POSE_W,
			0,
			STATION_AMIGA_POSE_W,
			STATION_AMIGA_POSE_H,
			STATION_AMIGA_POSE_X,
			STATION_AMIGA_POSE_Y,
			NULL
		);
		if (rows > 0) {
			cars_amigaDrawParked(STATION_AMIGA_BOTTOM - 1, piece);
		}
		screen_amigaWaitRetraces(10);
	}
	plat_imageDestroy(poses);
}

/** ****************************************************************************
 *
 * \brief	Start, tick or stop the pump meter.
 *
 * \param	pVisit			Visit.
 * \param	step			1 start, 2 tick, 3 stop.
 *
 * \details	Port of PC_1f38_1e93 (Amiga 54:0562). DrawHorizontalLine
 *			(Amiga 7:00fa) draws from x to x + length - 1 in pen
 *			57:1547. A tick lights or clears two pixels at (51, 123),
 *			every fourth tick two at (48, 123); the stop clears four
 *			from (49, 123).
 *
 ******************************************************************************/
static void station__amigaMeter(
	station__AmigaVisit * pVisit,
	int					  step
) {
	if (step == 1) {
		pVisit->meter = 0;
		effects_amigaPump(true);
		if (!amiga_rules()) {
			/* The PC counts a fill from the start of the pump. */
			pVisit->ticks = 0;
		}
	} else if (step == 2) {
		uint8_t pen = (pVisit->meter & 1) ? STATION_AMIGA_LIGHT : 0;

		plat_fillRect(0x33, STATION_AMIGA_METER_Y, 2, 1, pen);
		pVisit->meter++;
		if ((pVisit->meter & 3) == 0) {
			pen = (pVisit->meter & 4) ? STATION_AMIGA_LIGHT : 0;
			plat_fillRect(0x30, STATION_AMIGA_METER_Y, 2, 1, pen);
		}
	} else if (step == 3) {
		plat_fillRect(0x31, STATION_AMIGA_METER_Y, 4, 1, 0);
		effects_amigaPump(false);
	}
}

/** ****************************************************************************
 *
 * \brief	Change what the hand holds.
 *
 * \param	pVisit			Visit.
 * \param	number			Pointer 2, 3 or 4.
 *
 * \details	AmigaSetPointer (Amiga 8:0b82): colors, centering and the
 *			shape of the following polls.
 *
 ******************************************************************************/
static void station__amigaPointer(
	station__AmigaVisit * pVisit,
	int16_t				  number
) {
	pVisit->hand = number;
	video_amigaSetPointer(number);
	screen_amigaPollPointer();
}

/** ****************************************************************************
 *
 * \brief	Take money from the bankroll.
 *
 * \param	dollars			Amount, at most the bankroll.
 *
 * \details	AddMoney (Amiga 2:015c) with a negative amount.
 *
 ******************************************************************************/
static void station__amigaPay(
	int32_t dollars
) {
	exe_writeU32(STATE_MONEY, exe_readU32(STATE_MONEY) - (uint32_t)dollars);
	screen_amigaBankroll();
}

/** ****************************************************************************
 *
 * \brief	Put things back, drive out and go home.
 *
 * \param	pVisit			Visit.
 *
 * \details	Port of PC_1000_b717 (Amiga 54:0482). The pointer goes;
 *			a nozzle in the tank is put back with the cap closed, one
 *			off the pump is hung up, each costing $10 (at most the
 *			bankroll) while the fine is due. The tank keeps at most 170
 *			units. 57:3673 (music allowed) is set before DrawCar mode
 *			2, which starts the music when the car is gone. Then
 *			CloseScreen(1), ResetTempMem, 57:451c = 1 and PC_1000_8d26
 *			drives home.
 *
 ******************************************************************************/
static void station__amigaLeave(
	station__AmigaVisit * pVisit
) {
	uint16_t car = exe_readU16(STATE_CAR);
	int32_t	 money;

	video_amigaSetPointer(0);
	plat_setCursor(0, 0, 0, 0, 0);
	if (pVisit->nozzleInTank) {
		station__amigaCap(pVisit, STATION_AMIGA_CAP);
		if (pVisit->fineDue) {
			money = (int32_t)exe_readU32(STATE_MONEY);
			station__amigaPay(
				money < STATION_AMIGA_FINE ? money : STATION_AMIGA_FINE
			);
			pVisit->fineDue = false;
		}
	}
	if (!pVisit->nozzleOnPump) {
		station__amigaPump(true, pVisit->pumpWidth);
		if (pVisit->fineDue) {
			money = (int32_t)exe_readU32(STATE_MONEY);
			station__amigaPay(
				money < STATION_AMIGA_FINE ? money : STATION_AMIGA_FINE
			);
		}
	}

	uint16_t fuelAt = (uint16_t)(car + STATE_CAR_FUEL);

	if (exe_readS16(fuelAt) > STATION_AMIGA_KEEP) {
		exe_writeU16(fuelAt, STATION_AMIGA_KEEP);
	}
	screen_amigaWaitRetraces(STATION_AMIGA_WAIT_OUT);
	music_amigaAllow(true);
	cars_amigaSceneOut(&pVisit->scene);
	screen_amigaWaitRetraces(STATION_AMIGA_WAIT_HOME);
	plat_imageDestroy(pVisit->scene.front);
	pVisit->scene.front = 0;
	screen_amigaPollEnd();
	globals_place = STATION_AMIGA_GARAGE;
	game_amigaDrive();
}

/** ****************************************************************************
 *
 * \brief	Draw a picture without transparency.
 *
 * \param	picture			Resource number.
 * \param	left			Left edge.
 * \param	top				Top row.
 *
 * \details	DrawResourceAt (Amiga 2:039a) with -1.
 *
 ******************************************************************************/
static void station__amigaDraw(
	int picture,
	int left,
	int top
) {
	plat_drawImage(
		screen_resourceImage(lib_indexFromAmigaId(picture)), left, top
	);
}
