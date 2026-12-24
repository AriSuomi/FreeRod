/** ****************************************************************************
 *
 * \file	cars_amiga.c
 *
 * \brief	Amiga mode: stock car display and integer top speed.
 *
 * \details	Where the PC computes with the 8087 (cars_measure), the
 * 			Amiga program works in whole percent with its own runtime's
 * 			long multiplication and division (docs/amiga.md, A3b). The
 * 			parts come from the same PC-layout state as on the PC
 * 			(cars_readParts); the tables are read from the Amiga data
 * 			hunk 57 (A4 is hunk 57 + 0x8000).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/cars.h"

#include <stdlib.h>
#include <string.h>

#include "game/amiga.h"
#include "game/effects.h"
#include "game/exe.h"
#include "game/hotdata.h"
#include "game/lib.h"
#include "game/music.h"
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

#define CARS_AMIGA_WHEELS		0x4318
#define CARS_AMIGA_HUNK			57	   /**< The data hunk (A4 - 0x8000). */
#define CARS_AMIGA_STOCK_WEAR	0x3980 /**< A4-0x4680: model's engine wear. */
#define CARS_AMIGA_CARBS		0x459a /**< A4-0x3a66: carbs and manifold. */
#define CARS_AMIGA_ENGINE		0x45b8 /**< A4-0x3a48: by engine. */
#define CARS_AMIGA_GEARBOX		0x45be /**< A4-0x3a42: by transmission. */
#define CARS_AMIGA_WEIGHT		0x45da /**< A4-0x3a26: by weight class. */
#define CARS_AMIGA_ROW			10	   /**< Bytes of a row of the carbs. */
#define CARS_AMIGA_WORN_OUT		10000  /**< Engine wear that leaves nothing. */
#define CARS_AMIGA_TOP_SPEED	130	   /**< The fastest a car goes (mph). */
#define CARS_AMIGA_SHEET		281	   /**< Sticker sheet picture (0x119). */
#define CARS_AMIGA_HAND			315	   /**< Wiping hand picture (0x13b). */
#define CARS_AMIGA_DOOR_WIDTH	64	   /**< Door surface 57:3d10. */
#define CARS_AMIGA_DOOR_HEIGHT	25
#define CARS_AMIGA_WIPE_STEP	8	 /**< Columns per wipe step. */
#define CARS_AMIGA_STICKER_BITS 0x1f /**< Sticker in the high byte of +0x24. */
#define CARS_AMIGA_GARAGE		366	 /**< Garage picture (0x16e). */
#define CARS_AMIGA_LIFTED		6	 /**< Rows the jack lifts the car. */
#define CARS_AMIGA_DROP			8	 /**< Rows from a hub to the floor. */
#define CARS_AMIGA_JACK_LEVEL	32	 /**< Jack cell with a level handle. */
#define CARS_AMIGA_JACK_TRAVEL	2	 /**< Retraces per row of the jack. */
#define CARS_AMIGA_JACK_PITCH	280	 /**< Pitch at 0, less 4 a row (0:0dba). */
#define CARS_AMIGA_HANDLE_UP	12	 /**< Retraces with the handle up. */
#define CARS_AMIGA_HANDLE_LEVEL 27	 /**< Retraces with it level. */
#define CARS_AMIGA_GROUND		73	 /**< Top of the saved garage rows. */
#define CARS_AMIGA_GROUND_ROWS	79	 /**< Rows down to DrawCar's 0x98. */
#define CARS_AMIGA_TURN			4	 /**< Pixels per wheel cell. */
#define CARS_AMIGA_FRONT_ROWS	64	 /**< Most rows a foreground masks. */
#define CARS_AMIGA_LAST_SHIFT	14	 /**< Last shift of FUN_00010604. */
#define CARS_AMIGA_LAST_MODEL	25	 /**< The car without a blower. */
#define CARS_AMIGA_HEAD			14	 /**< Most driver rows, low roof. */

/*
 * Retraces TireChangeAnimation (33:0d84) stands still between its phases.
 * The time goes into loading pictures and blits, so these are measured
 * (Copperline, A500, NTSC, 1940 Chevrolet), less the pauses of the effects.
 */
#define CARS_AMIGA_WAIT_JACK	45	/**< Before the jack comes up. */
#define CARS_AMIGA_WAIT_STROKE	8	/**< Before the first stroke. */
#define CARS_AMIGA_WAIT_OUT		14	/**< Before the first old wheel. */
#define CARS_AMIGA_WAIT_OUT_2	106 /**< Before the second old wheel. */
#define CARS_AMIGA_WAIT_FLOOR	9	/**< Old wheel on the floor. */
#define CARS_AMIGA_WAIT_IN		133 /**< Before the first new wheel. */
#define CARS_AMIGA_WAIT_IN_2	32	/**< Before the second new wheel. */
#define CARS_AMIGA_WAIT_ARRIVED 6	/**< New wheel below its hub. */
#define CARS_AMIGA_WAIT_FITTED	2	/**< New wheel on its hub. */
#define CARS_AMIGA_WAIT_LOWER	26	/**< Before the car comes down. */
#define CARS_AMIGA_WAIT_END		4	/**< Before the pointer is back. */

/* The same for the wipe of ApplySticker (45:0f26), WaitRetraces(2) included. */
#define CARS_AMIGA_WAIT_HAND  5 /**< Before the hand appears. */
#define CARS_AMIGA_WAIT_WIPE  3 /**< Before the next step. */
#define CARS_AMIGA_WAIT_WIPED 2 /**< Around the last step, without hand. */

/*
 * dos.library Delay ticks of DrawCar (33:0778).
 */
#define CARS_AMIGA_PAUSE_START	10 /**< After the car buffer is drawn. */
#define CARS_AMIGA_PAUSE_IN		6  /**< Before a car comes in. */
#define CARS_AMIGA_PAUSE_OUT	10 /**< Before the starter. */
#define CARS_AMIGA_PAUSE_ENGINE 32 /**< Before a car drives off. */
#define CARS_AMIGA_PAUSE_END	5  /**< When the car has moved. */

/*
 * The engine of a moving car (effects_amigaEngineSet).
 */
#define CARS_AMIGA_ENGINE_PITCH	 200 /**< Lowest pitch, 0..9 are added. */
#define CARS_AMIGA_ENGINE_VOLUME 17
#define CARS_AMIGA_BRAKE_PITCH	 400 /**< A car rolls to its place. */
#define CARS_AMIGA_BRAKE_VOLUME	 12
#define CARS_AMIGA_GO_PITCH		 195 /**< A car speeds up. */
#define CARS_AMIGA_GO_VOLUME	 20

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

typedef struct cars__sprite_tag {
	plat_ImageHandle body;		 /**< Painted body. */
	plat_ImageHandle blower;	 /**< Optional engine detail. */
	plat_ImageHandle shadow;	 /**< Ends of the ground shadow. */
	plat_ImageHandle wheel[3];	 /**< Old, empty hub and replacement. */
	plat_ImageHandle jack;		 /**< Jack strip. */
	plat_ImageHandle driver;	 /**< Driver behind the body, or 0. */
	int				 driverSkip; /**< Driver rows cut off at the top. */
	int				 driverRows; /**< Driver rows drawn. */
	int				 driverDown; /**< Rows from the body top to them. */
	int				 left;		 /**< Body origin. */
	int				 width;		 /**< Body width. */
	int				 height;	 /**< Body height. */
	int				 tireHeight; /**< Wheel strip height. */
	const uint8_t *	 pPos;		 /**< Model offsets. */
} cars__Sprite;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static int16_t cars__amigaWord(
	uint32_t offset
);

static void cars__amigaClippedLayers(
	const cars__Sprite * pCar,
	int					 top,
	int					 bottom,
	int					 lift,
	const int *			 pSets,
	int					 frame,
	const int *			 pClip
);

static int cars__amigaEngineIn(void);

static void cars__amigaEngineOut(void);

static void cars__amigaTurnWheels(
	int	  speed,
	bool  backward,
	int * pShown
);

static bool cars__amigaCompose(
	cars__Sprite *	   pCar,
	const cars_Parts * pParts,
	bool			   blower,
	bool			   place,
	int				   bottom
);

static void cars__amigaJack(
	const cars__Sprite * pCar,
	const int *			 pSets,
	int					 lift,
	int					 cell,
	int					 top
);

static void cars__amigaDrawDriver(
	const cars__Sprite * pCar,
	int					 top,
	const int *			 pClip
);

static int cars__amigaRollIn(
	cars__Sprite *			pCar,
	const cars_AmigaScene * pScene
);

static void cars__amigaRollOut(
	cars__Sprite *			pCar,
	const cars_AmigaScene * pScene
);

static void cars__amigaPause(
	const cars_AmigaScene * pScene,
	int16_t					ticks
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/** Distance since the wheels last turned (57:687a, mover +0xa2). */
static int16_t cars__amigaWheelStep;
/** Wheel cell of the moving car, 0..3 (57:687c, mover +0xa4). */
static int16_t cars__amigaWheelTurn;
/** Wheel cell the car picture shows (the last one FUN_00010986 copied). */
static int	   cars__amigaShown;

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	What the top speed of a car is made of, as the Amiga sees it.
 *
 * \param	model			-1 for the car in use; otherwise a model, as it
 * 							comes.
 * \param	pParts			Receives the parts.
 *
 * \details	The car record GetTopSpeed (Amiga 49:05ac) and
 * 			MakeModelDrivingRecord (49:0492) make up for a model: as on
 * 			the PC (cars_readParts), except that the engine's wear is
 * 			the word 57:0x3980 (-128). The body bits of that record are
 * 			left unset on the stack, as on the PC; 0 is taken.
 *
 ******************************************************************************/
void cars_amigaReadParts(
	int16_t		 model,
	cars_Parts * pParts
) {
	cars_readParts(model, pParts);

	if (model >= 0) {
		pParts->engineWear = cars__amigaWord(CARS_AMIGA_STOCK_WEAR);
	}
}

/** ****************************************************************************
 *
 * \brief	How good the parts of a car are, in percent.
 *
 * \param	pParts			The car (cars_amigaReadParts).
 *
 * \return	70..100 for a sound car: the factor of cars_measure times
 * 			100.
 *
 * \details	Port of HUNK_49 (Amiga 49:0000). Each term is a word
 * 			product divided as a word: engine * 25 / 100 (57:0x45b8),
 * 			transmission * 15 / 100 (57:0x45be), carburetors with
 * 			manifold * 15 / 100 (57:0x459a), (1 - |tuning|) * 20 / 8
 * 			(the PC has 0.2 * (1 - |tuning / 8|)), weight * 10 / 88
 * 			(57:0x45da), 9 for a chopped roof, 5 without front and 1
 * 			without rear bumper. The sum times (10000 - engine wear) /
 * 			10000, times 8 for the first transmission (else 10), times
 * 			3 / 100, plus 70.
 *
 ******************************************************************************/
int32_t cars_amigaFactor(
	const cars_Parts * pParts
) {
	int16_t engine = cars__amigaWord(CARS_AMIGA_ENGINE + pParts->engine * 2);
	int16_t gearbox =
		cars__amigaWord(CARS_AMIGA_GEARBOX + pParts->gearbox * 2);
	int16_t carbs = cars__amigaWord(
		CARS_AMIGA_CARBS + pParts->carb * CARS_AMIGA_ROW + pParts->intake * 2
	);
	int16_t weight =
		cars__amigaWord(CARS_AMIGA_WEIGHT + pParts->weightClass * 2);
	int16_t tuning = pParts->tuning;

	if (tuning < 0) {
		tuning = (int16_t)-tuning;
	}

	int16_t sum = (int16_t)((int16_t)(engine * 25) / 100);

	sum = (int16_t)(sum + (int16_t)(gearbox * 15) / 100);
	sum = (int16_t)(sum + (int16_t)(carbs * 15) / 100);
	sum = (int16_t)(sum + (int16_t)((1 - tuning) * 20) / 8);
	sum = (int16_t)(sum + (int16_t)(weight * 10) / 88);
	sum = (int16_t)(sum + (pParts->roof != 0 ? 9 : 0));
	sum = (int16_t)(sum + (pParts->front != 0 ? 5 : 0));
	sum = (int16_t)(sum + (pParts->rear != 0 ? 1 : 0));

	int16_t left = (int16_t)(CARS_AMIGA_WORN_OUT - pParts->engineWear);
	int32_t factor =
		amiga_div32(amiga_mul32(sum, left), CARS_AMIGA_WORN_OUT);

	factor = amiga_mul32(factor, pParts->gearbox == 0 ? 8 : 10);
	factor = amiga_div32(amiga_mul32(factor, 3), 100);

	return factor + 70;
}

/** ****************************************************************************
 *
 * \brief	The top speed for a factor.
 *
 * \param	factor			From cars_amigaFactor.
 *
 * \return	factor * 13 / 10 mph, at most 130.
 *
 * \details	The end of GetTopSpeed (Amiga 49:06d6) and of
 * 			MakeDrivingRecord (49:0278).
 *
 ******************************************************************************/
int16_t cars_amigaSpeed(
	int32_t factor
) {
	int32_t speed = amiga_div32(amiga_mul32(factor, 13), 10);

	if (speed > CARS_AMIGA_TOP_SPEED) {
		speed = CARS_AMIGA_TOP_SPEED;
	}

	return (int16_t)speed;
}

/** ****************************************************************************
 *
 * \brief	The top speed of a car.
 *
 * \param	model			-1 for the car in use; otherwise a model, as it
 * 							comes.
 *
 * \return	Speed in mph, at most 130.
 *
 * \details	Port of GetTopSpeed (Amiga 49:05ac), the partner of
 * 			FUN_1000_e218 (cars_maxSpeed).
 *
 ******************************************************************************/
int16_t cars_amigaMaxSpeed(
	int16_t model
) {
	cars_Parts parts;

	cars_amigaReadParts(model, &parts);

	return cars_amigaSpeed(cars_amigaFactor(&parts));
}

/** ****************************************************************************
 *
 * \brief	A signed word of the Amiga data hunk.
 *
 * \param	offset			Offset in hunk 57.
 *
 * \return	The word.
 *
 ******************************************************************************/
static int16_t cars__amigaWord(
	uint32_t offset
) {
	return (int16_t)amiga_readU16(CARS_AMIGA_HUNK, offset);
}

/** ****************************************************************************
 *
 * \brief	Copy a body patch, including pixels that clear the car.
 *
 * \param	image			Body.
 * \param	field			Model patch resource word.
 * \param	left			Patch column.
 * \param	top				Patch row.
 *
 * \details	Port of BlitCarPatch (Amiga 3:0596). The padded right edge
 * 			of the picture is cut off at the visible body.
 *
 ******************************************************************************/
static void cars__amigaPatch(
	plat_ImageHandle image,
	int				 field,
	int				 left,
	int				 top
) {
	int index = lib_indexFromAmigaId(exe_readU16((uint16_t)field));

	const lib_Resource * pPatch = lib_get(index);

	if (!pPatch) {
		return;
	}

	const int		 part[] = { 0, 0, pPatch->width, pPatch->height };
	plat_ImageHandle patch = screen_amigaMasked(index);

	plat_imageStamp(image, patch, part, left, top, false);
	plat_imageDestroy(patch);
}

/** ****************************************************************************
 *
 * \brief	Put a sticker into an image, keeping it under color 0.
 *
 * \param	image			Body or door.
 * \param	sticker			Sticker number, 1..8.
 * \param	left			Door column in the image.
 * \param	top				Door row in the image.
 *
 * \details	The PC_1f38_af50 (Amiga 4:0416) masked blit of the sticker
 *			cases of FUN_00221cd6 (Amiga 33:1cd6) and ApplySticker
 *			(Amiga 45:0d10). The record at 57:54a4 + 16 * sticker
 *			gives the sheet rectangle of picture 281 and the place on
 *			the door.
 *
 ******************************************************************************/
static void cars__amigaSticker(
	plat_ImageHandle image,
	int				 sticker,
	int				 left,
	int				 top
) {
	const int16_t *	 pRect = hotdata_amigaSticker(sticker);
	const int		 part[] = { pRect[0], pRect[1], pRect[2], pRect[3] };
	plat_ImageHandle sheet =
		screen_amigaMasked(lib_indexFromAmigaId(CARS_AMIGA_SHEET));

	plat_imageStamp(
		image, sheet, part, left + pRect[4], top + pRect[5], true
	);
	plat_imageDestroy(sheet);
}

/** ****************************************************************************
 *
 * \brief	Build the body with its changes.
 *
 * \param	index			Body resource.
 * \param	pParts			Car model and body changes.
 * \param	pPos			Model offsets.
 *
 * \return	Temporary masked image.
 *
 * \details	Body layers of FUN_00221cd6 (Amiga 33:1cd6): the sticker
 *			(Amiga byte +0x2e, bits 4..7), then the rear, front and
 *			roof patches.
 *
 ******************************************************************************/
static plat_ImageHandle cars__amigaBody(
	int				   index,
	const cars_Parts * pParts,
	const uint8_t *	   pPos
) {
	int				 at = STATE_MODEL_PARTS + pParts->model * STATE_MODEL_SIZE;
	uint16_t		 mods = pParts->mods;
	int				 sticker = (mods >> 8) & CARS_AMIGA_STICKER_BITS;
	plat_ImageHandle image = screen_amigaMasked(index);

	if (sticker > HOTDATA_AMIGA_STICKER_COUNT) {
		sticker = 0;
	}
	if (sticker) {
		cars__amigaSticker(image, sticker, pPos[10], pPos[11]);
	}
	if (mods & CARS_MOD_REAR) {
		cars__amigaPatch(image, at + STATE_PARTS_REAR, 0, pPos[7]);
	}
	if (mods & CARS_MOD_FRONT) {
		cars__amigaPatch(image, at + STATE_PARTS_FRONT, pPos[8], pPos[9]);
	}
	if (mods & CARS_MOD_ROOF) {
		cars__amigaPatch(image, at + STATE_PARTS_ROOF, pPos[4], 0);
	}

	return image;
}

/** ****************************************************************************
 *
 * \brief	Prepare the car layers for display or a tire change.
 *
 * \param	pCar			Sprite handles and geometry.
 * \param	model			Model number or -1 for the current car.
 * \param	bottom			First row below the tires.
 *
 * \return	True when the car and wheel resources exist.
 *
 * \details	Port of the stationary setup of DrawCar (Amiga 33:0778).
 *
 ******************************************************************************/
static bool cars__amigaPrepare(
	cars__Sprite * pCar,
	int16_t		   model,
	int			   bottom
) {
	bool	 current = model < 0;
	uint16_t car = exe_readU16(STATE_CAR);

	if (current) {
		model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));
	}
	cars_Parts parts;

	cars_amigaReadParts(current ? -1 : model, &parts);

	return cars__amigaCompose(
		pCar,
		&parts,
		parts.engine == 2 && model != CARS_AMIGA_LAST_MODEL,
		current,
		bottom
	);
}

/** ****************************************************************************
 *
 * \brief	Create the layers of a car from its parts.
 *
 * \param	pCar			Sprite handles and geometry.
 * \param	pParts			Model, tires and body changes.
 * \param	blower			The engine detail shows.
 * \param	place			Keep the car's place for the hotspots.
 * \param	bottom			First row below the tires.
 *
 * \return	True when the car and wheel resources exist.
 *
 * \details	The layers of PC_1f38_8866 (Amiga 33:0000).
 *
 ******************************************************************************/
static bool cars__amigaCompose(
	cars__Sprite *	   pCar,
	const cars_Parts * pParts,
	bool			   blower,
	bool			   place,
	int				   bottom
) {
	int				model = pParts->model;
	int				at = STATE_MODELS + model * STATE_MODEL_SIZE;
	const uint8_t * pPos =
		exe_data((uint16_t)(STATE_MODEL_OFFSETS + 12 * model));
	int wheel = amiga_readU16(
		CARS_AMIGA_HUNK, CARS_AMIGA_WHEELS + 2 * pParts->tires
	);
	int body =
		lib_indexFromAmigaId(exe_readU16((uint16_t)(at + STATE_MODEL_BODY)));
	const lib_Resource * pBody = lib_get(body);
	const lib_Resource * pTire = lib_get(lib_indexFromAmigaId(wheel));

	if (!pBody || !pTire) {
		return false;
	}
	int width = pBody->width;
	int left = ((20 - (width + 12) / 16) / 2) * 16 + 2;
	int top = bottom - pBody->height;

	if (place) {
		exe_writeU16(STATE_CAR_LEFT, (uint16_t)left);
		exe_writeU16(STATE_CAR_TOP, (uint16_t)top);
		exe_writeU16(STATE_CAR_HEIGHT, (uint16_t)pBody->height);
	}

	pCar->left = left;
	pCar->width = width;
	pCar->height = pBody->height;
	pCar->tireHeight = pTire->height;
	pCar->pPos = pPos;
	pCar->body = cars__amigaBody(body, pParts, pPos);
	pCar->shadow = screen_amigaMasked(lib_indexFromAmigaId(179));
	pCar->wheel[2] = screen_amigaMasked(lib_indexFromAmigaId(wheel));
	if (blower) {
		int patch = STATE_MODEL_PARTS + model * STATE_MODEL_SIZE;
		int detail = exe_readS16((uint16_t)(patch + STATE_PARTS_BLOWER));
		pCar->blower = screen_amigaMasked(lib_indexFromAmigaId(detail));
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Seat the driver of an opponent's car.
 *
 * \param	pCar			Car sprites.
 * \param	picture			Resource number of the driver.
 * \param	chopped			The roof is chopped.
 *
 * \details	Part of PC_1f38_8866 (Amiga 33:0000) for parameter 4. The
 *			driver sits with the lower edge at the model's third and
 *			fourth byte of 57:57a4 and is drawn before the body. Under
 *			a chopped roof the lowest rows go, half of what is above
 *			13, and then all but 14 at the top.
 *
 ******************************************************************************/
static void cars__amigaDriver(
	cars__Sprite * pCar,
	int			   picture,
	bool		   chopped
) {
	int					 index = lib_indexFromAmigaId(picture);
	const lib_Resource * pDriver = lib_get(index);

	if (!pDriver) {
		return;
	}

	int height = pDriver->height;
	int below = 0;
	int above = 0;

	if (chopped) {
		if (height >= CARS_AMIGA_HEAD) {
			below = (height - CARS_AMIGA_HEAD + 1) >> 1;
		}
		if (height - below > CARS_AMIGA_HEAD) {
			above = height - below - CARS_AMIGA_HEAD;
		}
	}
	pCar->driver = screen_amigaMasked(index);
	pCar->driverSkip = above;
	pCar->driverRows = height - below - above;
	pCar->driverDown = above + below + pCar->pPos[3] - height;
}

/** ****************************************************************************
 *
 * \brief	Prepare the car that moves through a scene.
 *
 * \param	pCar			Sprite handles and geometry.
 * \param	pScene			Bottom row and the opponent, if any.
 *
 * \return	True when the car and wheel resources exist.
 *
 * \details	Start of DrawCar (Amiga 33:0778). An opponent's car has the
 *			model's own tires, body changes from its flags (parameter
 *			4) and a driver. The body's first row is 57:1562, bottom -
 *			height - 1, so its last one is bottom - 2.
 *
 ******************************************************************************/
static bool cars__amigaSceneCar(
	cars__Sprite *			pCar,
	const cars_AmigaScene * pScene
) {
	const cars_AmigaOpponent * pOther = pScene->pOpponent;
	cars_Parts				   parts;

	if (!pOther) {
		return cars__amigaPrepare(pCar, -1, pScene->bottom - 1);
	}

	cars_amigaReadParts(pOther->model, &parts);
	parts.mods = (uint16_t)(pOther->sticker << 8);
	if (pOther->flags & CARS_FLAG_FRONT_BUMPER) {
		parts.mods |= CARS_MOD_FRONT;
	}
	if (pOther->flags & CARS_FLAG_REAR_BUMPER) {
		parts.mods |= CARS_MOD_REAR;
	}
	if (pOther->flags & CARS_FLAG_ROOF) {
		parts.mods |= CARS_MOD_ROOF;
	}

	bool blower = (pOther->flags & CARS_FLAG_BLOWER) != 0 &&
		pOther->model != CARS_AMIGA_LAST_MODEL;

	if (!cars__amigaCompose(pCar, &parts, blower, true, pScene->bottom - 1)) {
		return false;
	}
	cars__amigaDriver(
		pCar, pOther->driver, (pOther->flags & CARS_FLAG_ROOF) != 0
	);

	return true;
}

/** ****************************************************************************
 *
 * \brief	Release the temporary car layers.
 *
 * \param	pCar			Car sprites.
 *
 ******************************************************************************/
static void cars__amigaFree(
	const cars__Sprite * pCar
) {
	plat_imageDestroy(pCar->body);
	plat_imageDestroy(pCar->shadow);
	plat_imageDestroy(pCar->blower);
	plat_imageDestroy(pCar->jack);
	plat_imageDestroy(pCar->driver);
	for (int index = 0; index < 3; index++) {
		plat_imageDestroy(pCar->wheel[index]);
	}
}

/** ****************************************************************************
 *
 * \brief	Draw the shadow, wheels, body and optional blower.
 *
 * \param	pCar			Car sprites.
 * \param	bottom			First row below the shadow.
 * \param	lift			Height above the floor.
 * \param	pSets			Wheel strip index at each axle.
 * \param	frame			Turn of the wheels, a 32 pixel cell (0..3).
 * \param	pClip			Rectangle the car is limited to (left, top,
 *							width, height), or NULL.
 *
 * \details	Port of FUN_00221f10, FUN_00221cd6 and FUN_00222012
 *			(Amiga 33:1f10, 1cd6, 2012). The clip stands for the window
 *			of a mover blit and for the car pictures the station cuts
 *			out of the car buffer.
 *
 ******************************************************************************/
static void cars__amigaLayers(
	const cars__Sprite * pCar,
	int					 bottom,
	int					 lift,
	const int *			 pSets,
	int					 frame,
	const int *			 pClip
) {
	int left = pCar->left;
	int top = bottom - pCar->height - lift;
	int width = pCar->width;

	if (pClip) {
		cars__amigaClippedLayers(pCar, top, bottom, lift, pSets, frame, pClip);
		return;
	}
	plat_fillRect(left + 16, bottom - 4, width - 32, 4, 53);
	for (int side = 0; side < 2; side++) {
		plat_drawImagePart(
			pCar->shadow,
			side * 16,
			0,
			16,
			4,
			left + side * (width - 16),
			bottom - 4,
			NULL
		);
		plat_drawImagePart(
			pCar->wheel[pSets[side]],
			frame * 32,
			0,
			32,
			pCar->tireHeight,
			left + pCar->pPos[side],
			bottom - lift - pCar->tireHeight,
			NULL
		);
	}
	cars__amigaDrawDriver(pCar, top, NULL);
	plat_drawImage(pCar->body, left, top);
	if (pCar->blower) {
		plat_drawImage(
			pCar->blower, left + pCar->pPos[5], top + pCar->pPos[6]
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Draw the driver before the body goes over them.
 *
 * \param	pCar			Car sprites.
 * \param	top				Top row of the body.
 * \param	pClip			Rectangle (left, top, width, height), or NULL.
 *
 * \details	See cars__amigaDriver.
 *
 ******************************************************************************/
static void cars__amigaDrawDriver(
	const cars__Sprite * pCar,
	int					 top,
	const int *			 pClip
) {
	if (!pCar->driver) {
		return;
	}
	plat_drawImagePart(
		pCar->driver,
		0,
		pCar->driverSkip,
		PLAT_WIDTH,
		pCar->driverRows,
		pCar->left + pCar->pPos[2],
		top + pCar->driverDown,
		pClip
	);
}

/** ****************************************************************************
 *
 * \brief	Draw the shadow, wheels, body and blower within a rectangle.
 *
 * \param	pCar			Car sprites.
 * \param	top				Top row of the body.
 * \param	bottom			First row below the shadow.
 * \param	lift			Height above the floor.
 * \param	pSets			Wheel strip index at each axle.
 * \param	frame			Turn of the wheels, a 32 pixel cell (0..3).
 * \param	pClip			Rectangle (left, top, width, height).
 *
 * \details	The layers of cars__amigaLayers in the same order.
 *
 ******************************************************************************/
static void cars__amigaClippedLayers(
	const cars__Sprite * pCar,
	int					 top,
	int					 bottom,
	int					 lift,
	const int *			 pSets,
	int					 frame,
	const int *			 pClip
) {
	int left = pCar->left;
	int width = pCar->width;
	int fillLeft = left + 16;
	int fillRight = left + width - 16;
	int fillTop = bottom - 4;
	int fillBottom = bottom;

	if (fillLeft < pClip[0]) {
		fillLeft = pClip[0];
	}
	if (fillRight > pClip[0] + pClip[2]) {
		fillRight = pClip[0] + pClip[2];
	}
	if (fillTop < pClip[1]) {
		fillTop = pClip[1];
	}
	if (fillBottom > pClip[1] + pClip[3]) {
		fillBottom = pClip[1] + pClip[3];
	}
	if (fillRight > fillLeft && fillBottom > fillTop) {
		plat_fillRect(
			fillLeft, fillTop, fillRight - fillLeft, fillBottom - fillTop, 53
		);
	}
	for (int side = 0; side < 2; side++) {
		plat_drawImagePart(
			pCar->shadow,
			side * 16,
			0,
			16,
			4,
			left + side * (width - 16),
			bottom - 4,
			pClip
		);
		plat_drawImagePart(
			pCar->wheel[pSets[side]],
			frame * 32,
			0,
			32,
			pCar->tireHeight,
			left + pCar->pPos[side],
			bottom - lift - pCar->tireHeight,
			pClip
		);
	}
	cars__amigaDrawDriver(pCar, top, pClip);
	plat_drawImagePart(
		pCar->body, 0, 0, width, pCar->height, left, top, pClip
	);
	if (pCar->blower) {
		plat_drawImagePart(
			pCar->blower,
			0,
			0,
			PLAT_WIDTH,
			PLAT_HEIGHT,
			left + pCar->pPos[5],
			top + pCar->pPos[6],
			pClip
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Draw a car at rest in the garage or a classified preview.
 *
 * \param	model			Model number or -1 for the current car.
 * \param	bottom			First row below the tires.
 *
 * \details	Stationary paths of DrawCar (Amiga 33:0778),
 *			FUN_00221f10 (Amiga 33:1f10), FUN_00221cd6 (Amiga 33:1cd6)
 *			and FUN_00222012 (Amiga 33:2012).
 *
 ******************************************************************************/
void cars_amigaDraw(
	int16_t model,
	int		bottom
) {
	cars__Sprite car = { 0 };
	const int	 sets[] = { 2, 2 };

	if (cars__amigaPrepare(&car, model, bottom)) {
		cars__amigaLayers(&car, bottom, 0, sets, 0, NULL);
		cars__amigaFree(&car);
	}
}

/** ****************************************************************************
 *
 * \brief	Lift or lower the car on the jack.
 *
 * \param	pCar			Car sprites.
 * \param	pSets			Fitted wheel strips.
 * \param	raising			True for the upward movement.
 *
 * \details	Port of TireChangeAnimation (Amiga 33:0d84), mover modes
 *			9 and 10 of ScrollCarFrame (Amiga 0:01e8). FUN_00010b1c
 *			and FUN_00010b56 (Amiga 0:0b1c, 0:0b56) draw seven steps,
 *			the first or last one with the car on the floor. The code
 *			waits 10 and 25 frames in a stroke; with the blits it takes
 *			12 and 27, and the jack 2 a row (Copperline, A500, NTSC).
 *
 ******************************************************************************/
static void cars__amigaLift(
	const cars__Sprite * pCar,
	const int *			 pSets,
	bool				 raising
) {
	for (int step = 0; step <= 41; step++) {
		int position = raising ? step : 41 - step;
		int lift = position > 35 ? position - 35 : 0;
		int top = position > 34 ? 123 : 157 - position;

		/* The jack travels before mode 9 and after mode 10. */
		if (!raising && position == 34) {
			effects_amigaBoltTurn(true);
		}

		/* Each row of the car is one stroke: handle up, then level. */
		if (position > 34) {
			effects_amigaJack(CARS_AMIGA_JACK_PITCH - 4 * position);
			cars__amigaJack(pCar, pSets, lift, 0, top);
			screen_amigaWaitRetraces(CARS_AMIGA_HANDLE_UP);
		}
		cars__amigaJack(pCar, pSets, lift, CARS_AMIGA_JACK_LEVEL, top);
		screen_amigaWaitRetraces(
			position > 34 ? CARS_AMIGA_HANDLE_LEVEL : CARS_AMIGA_JACK_TRAVEL
		);

		if (raising && position == 34) {
			effects_amigaBoltTurn(false);
			screen_amigaWaitRetraces(CARS_AMIGA_WAIT_STROKE);
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Draw the car and the jack before the bare garage.
 *
 * \param	pCar			Car sprites.
 * \param	pSets			Fitted wheel strips.
 * \param	lift			Rows the car is off the floor.
 * \param	cell			Column of the jack's cell in picture 367.
 * \param	top				First row of the jack.
 *
 * \details	Composition of TireChangeAnimation (Amiga 33:0d84). The cells
 *			0 and 1 have the handle up and level; the others are not used
 *			for the raised car.
 *
 ******************************************************************************/
static void cars__amigaJack(
	const cars__Sprite * pCar,
	const int *			 pSets,
	int					 lift,
	int					 cell,
	int					 top
) {
	plat_copyRect(1, 0, 0, 73, 320, 117);
	cars__amigaLayers(pCar, CARS_AMIGA_FLOOR, lift, pSets, 0, NULL);
	plat_drawImagePart(pCar->jack, cell, 0, 32, 29, 138, top, NULL);
}

/** ****************************************************************************
 *
 * \brief	Draw the raised car and the tire that is on its way.
 *
 * \param	pCar			Car sprites.
 * \param	pSets			Wheel strips at each axle.
 * \param	side			Index in the model's wheel offsets.
 * \param	incoming		True for the new wheel.
 * \param	distance		Steps from the hub: rows down, then pairs of
 *							pixels to the left.
 * \param	shadow			True to draw the tire's own shadow.
 *
 * \details	Composition of TireChangeAnimation (Amiga 33:0d84). The spokes
 *			(FUN_0001091a, Amiga 0:091a) turn every second step: from
 *			the first one going out, from the second one coming in.
 *
 ******************************************************************************/
static void cars__amigaTire(
	const cars__Sprite * pCar,
	const int *			 pSets,
	int					 side,
	bool				 incoming,
	int					 distance,
	bool				 shadow
) {
	int roll = distance > CARS_AMIGA_DROP ? distance - CARS_AMIGA_DROP : 0;
	int left = pCar->left + pCar->pPos[side] - roll * 2;
	int bottom = 145 + (roll ? CARS_AMIGA_DROP : distance);
	int turns = (incoming ? roll : roll + 1) / 2;
	int frame = (4 - turns % 4) % 4;

	cars__amigaJack(pCar, pSets, CARS_AMIGA_LIFTED, CARS_AMIGA_JACK_LEVEL, 123);
	if (shadow) {
		plat_drawImagePart(
			pCar->shadow, 0, 0, 32, 4, left, bottom - 4, NULL
		);
	}
	plat_drawImagePart(
		pCar->wheel[incoming ? 2 : 0],
		frame * 32,
		0,
		32,
		pCar->tireHeight,
		left,
		bottom - pCar->tireHeight,
		NULL
	);
}

/** ****************************************************************************
 *
 * \brief	Roll one old tire out.
 *
 * \param	pCar			Car sprites.
 * \param	pSets			Wheel strips at each axle.
 * \param	side			Index in the model's wheel offsets.
 *
 * \details	Port of TireChangeAnimation (Amiga 33:0d84), mover modes
 *			13 and 11 of ScrollCarFrame (Amiga 0:01e8). The tire has its
 *			own shadow as long as it rolls.
 *
 ******************************************************************************/
static void cars__amigaTireOut(
	const cars__Sprite * pCar,
	int *				 pSets,
	int					 side
) {
	int steps = CARS_AMIGA_DROP + (pCar->left + pCar->pPos[side] + 33) / 2;

	screen_amigaWaitRetraces(
		side == 0 ? CARS_AMIGA_WAIT_OUT : CARS_AMIGA_WAIT_OUT_2
	);
	pSets[side] = 1;
	effects_amigaTireRoll(true);

	for (int step = 0; step <= steps; step++) {
		cars__amigaTire(
			pCar, pSets, side, false, step, step > CARS_AMIGA_DROP
		);
		screen_amigaWaitRetraces(1);

		if (step == CARS_AMIGA_DROP) {
			screen_amigaWaitRetraces(CARS_AMIGA_WAIT_FLOOR);
		}
	}

	effects_amigaTireRoll(false);
}

/** ****************************************************************************
 *
 * \brief	Bring one new tire in and fit it.
 *
 * \param	pCar			Car sprites.
 * \param	pSets			Wheel strips at each axle.
 * \param	side			Index in the model's wheel offsets.
 *
 * \details	Port of TireChangeAnimation (Amiga 33:0d84), mover modes
 *			12 and 14 of ScrollCarFrame (Amiga 0:01e8). The tire keeps
 *			its shadow until one retrace before it goes up.
 *
 ******************************************************************************/
static void cars__amigaTireIn(
	const cars__Sprite * pCar,
	int *				 pSets,
	int					 side
) {
	int steps = CARS_AMIGA_DROP + (pCar->left + pCar->pPos[side] + 33) / 2;

	/* The tire is still beyond the left edge at the first distance. */
	for (int distance = steps; distance >= 0; distance--) {
		cars__amigaTire(
			pCar, pSets, side, true, distance, distance >= CARS_AMIGA_DROP
		);
		screen_amigaWaitRetraces(1);

		if (distance == steps) {
			screen_amigaWaitRetraces(
				side == 0 ? CARS_AMIGA_WAIT_IN : CARS_AMIGA_WAIT_IN_2
			);
			effects_amigaTireRoll(true);
		} else if (distance == CARS_AMIGA_DROP) {
			screen_amigaWaitRetraces(CARS_AMIGA_WAIT_ARRIVED);
			cars__amigaTire(pCar, pSets, side, true, distance, false);
			screen_amigaWaitRetraces(1);
		}
	}
	effects_amigaTireRoll(false);

	if (side == 0) {
		effects_amigaPartDone();
	} else {
		effects_amigaTireDone();
	}

	screen_amigaWaitRetraces(CARS_AMIGA_WAIT_FITTED);

	pSets[side] = 2;
	cars__amigaJack(pCar, pSets, CARS_AMIGA_LIFTED, CARS_AMIGA_JACK_LEVEL, 123);
}

/** ****************************************************************************
 *
 * \brief	Jack up the car, remove both tires and fit the replacements.
 *
 * \param	oldTires		Previous subtype.
 *
 * \details	Port of TireChangeAnimation (Amiga 33:0d84). Use page one
 *			for the bare garage and masked layers for the blitter.
 *
 ******************************************************************************/
void cars_amigaChangeTires(
	int oldTires
) {
	cars__Sprite car = { 0 };
	int			 sets[] = { 0, 0 };

	if (!cars__amigaPrepare(&car, -1, CARS_AMIGA_FLOOR)) {
		return;
	}

	bool music = music_amigaHold();

	int wheel = cars__amigaWord(CARS_AMIGA_WHEELS + oldTires * 2);
	car.wheel[0] = screen_amigaMasked(lib_indexFromAmigaId(wheel));
	car.wheel[1] = screen_amigaMasked(lib_indexFromAmigaId(288));
	car.jack = screen_amigaMasked(lib_indexFromAmigaId(367));
	video_amigaSetPointer(0);
	effects_amigaBoltTurn(true);
	screen_amigaWaitRetraces(CARS_AMIGA_WAIT_JACK);
	plat_drawImagePart(
		screen_resourceImage(lib_indexFromAmigaId(366)),
		0,
		73,
		320,
		117,
		0,
		73,
		NULL
	);
	/* The fourth jack cell covers its parked position. */
	plat_drawImagePart(
		screen_resourceImage(lib_indexFromAmigaId(367)),
		96,
		0,
		32,
		29,
		138,
		157,
		NULL
	);
	plat_copyRect(0, 1, 0, 73, 320, 117);
	cars__amigaLift(&car, sets, true);
	for (int side = 0; side < 2; side++) {
		cars__amigaTireOut(&car, sets, side);
	}
	for (int side = 0; side < 2; side++) {
		cars__amigaTireIn(&car, sets, side);
	}
	screen_amigaWaitRetraces(CARS_AMIGA_WAIT_LOWER);
	cars__amigaLift(&car, sets, false);
	effects_amigaBoltTurn(false);
	music_amigaRelease(music);
	screen_amigaWaitRetraces(CARS_AMIGA_WAIT_END);
	plat_copyRect(1, 0, 0, 73, 320, 117);
	plat_drawImagePart(
		screen_resourceImage(lib_indexFromAmigaId(366)),
		138,
		157,
		32,
		29,
		138,
		157,
		NULL
	);
	cars__amigaLayers(&car, CARS_AMIGA_FLOOR, 0, sets, 0, NULL);
	cars__amigaFree(&car);
	video_amigaSetPointer(1);
}

/** ****************************************************************************
 *
 * \brief	Start the engine of a car that comes in.
 *
 * \return	The pitch of the engine.
 *
 * \details	Part of DrawCar (Amiga 33:0778) for modes 1 and 3. One
 * 			runtime rand() (0:1af0) picks the pitch.
 *
 ******************************************************************************/
static int cars__amigaEngineIn(void) {
	effects_amigaEngine(true);

	int pitch = random_amigaRuntime() % 10 + CARS_AMIGA_ENGINE_PITCH;

	effects_amigaEngineSet(pitch, CARS_AMIGA_ENGINE_VOLUME - 7);
	effects_amigaEngineSet(pitch + 6, CARS_AMIGA_ENGINE_VOLUME - 4);

	return pitch;
}

/** ****************************************************************************
 *
 * \brief	Start a car and its engine to drive off.
 *
 * \details	Part of DrawCar (Amiga 33:0778) for modes 2 and 4, with its
 * 			Delays: the starter needs them to be heard, as the engine
 * 			takes its channels. An incomplete car only rattles.
 *
 ******************************************************************************/
static void cars__amigaEngineOut(void) {
	video_amigaDelay(CARS_AMIGA_PAUSE_START);
	video_amigaDelay(CARS_AMIGA_PAUSE_OUT);
	effects_amigaStarter();
	video_amigaDelay(CARS_AMIGA_PAUSE_ENGINE);
	effects_amigaEngine(true);

	int pitch = random_amigaRuntime() % 10 + CARS_AMIGA_ENGINE_PITCH;

	effects_amigaEngineSet(pitch, CARS_AMIGA_ENGINE_VOLUME);
	effects_amigaEngineSet(pitch - 3, CARS_AMIGA_ENGINE_VOLUME + 1);
}

/** ****************************************************************************
 *
 * \brief	Put the bare garage floor on page one for a moving car.
 *
 * \details	DrawCar (Amiga 33:0778) restores 57:3d20, the rows that
 *			FUN_002e05c0 (Amiga 45:05c0) saved from picture 366, under
 *			the car. The mover takes the background from there.
 *
 ******************************************************************************/
static void cars__amigaGround(void) {
	plat_drawImagePart(
		screen_resourceImage(lib_indexFromAmigaId(CARS_AMIGA_GARAGE)),
		0,
		CARS_AMIGA_GROUND,
		320,
		CARS_AMIGA_GROUND_ROWS,
		0,
		CARS_AMIGA_GROUND,
		NULL
	);
	plat_copyRect(0, 1, 0, CARS_AMIGA_GROUND, 320, CARS_AMIGA_GROUND_ROWS);
}

/** ****************************************************************************
 *
 * \brief	Draw one blitter step of a car driving in or out.
 *
 * \param	pCar			Car sprites; the step sets their left edge.
 * \param	origin			Left edge of the blit window, two pixels left
 *							of the body.
 * \param	speed			Pixels per step (003b0026).
 * \param	backward		True while the car drives out to the left
 *							(003b0024).
 * \param	pShown			Wheel cell of the moving picture.
 *
 * \details	Port of FUN_0001091a and FUN_00010748 (Amiga 0:091a,
 *			0:0748). The wheels turn by one cell every four pixels.
 *			FUN_00010986 and FUN_00010a34 (Amiga 0:0986, 0:0a34) copy
 *			the new cell into the moving picture. The mover waits for
 *			lines 0xd2..0xe6 (FUN_0001057a) before each blit and masks
 *			the car over the floor from page one. Columns left of the
 *			screen stay hidden.
 *
 ******************************************************************************/
static void cars__amigaMoveStep(
	cars__Sprite * pCar,
	int			   origin,
	int			   speed,
	bool		   backward,
	int *		   pShown
) {
	const int sets[] = { 2, 2 };
	int		  top = CARS_AMIGA_FLOOR - pCar->height;

	cars__amigaTurnWheels(speed, backward, pShown);
	pCar->left = origin + 2;
	plat_copyRect(1, 0, 0, top, 320, pCar->height);
	cars__amigaLayers(pCar, CARS_AMIGA_FLOOR, 0, sets, *pShown, NULL);
	screen_amigaWaitRetraces(1);
}

/** ****************************************************************************
 *
 * \brief	Turn the wheels of a moving car.
 *
 * \param	speed			Pixels per step (003b0026).
 * \param	backward		True while the car drives to the left
 *							(003b0024).
 * \param	pShown			Wheel cell of the moving picture.
 *
 * \details	Port of FUN_0001091a (Amiga 0:091a). The wheels turn by one
 *			cell every four pixels.
 *
 ******************************************************************************/
static void cars__amigaTurnWheels(
	int	  speed,
	bool  backward,
	int * pShown
) {
	if (!backward) {
		cars__amigaWheelStep = (int16_t)(cars__amigaWheelStep + speed);
		if (cars__amigaWheelStep >= CARS_AMIGA_TURN) {
			cars__amigaWheelStep = 0;
			cars__amigaWheelTurn = (int16_t)(cars__amigaWheelTurn + 1);
			if (cars__amigaWheelTurn >= 4) {
				cars__amigaWheelTurn = 0;
			}
			*pShown = cars__amigaWheelTurn;
		}
	} else {
		cars__amigaWheelStep = (int16_t)(cars__amigaWheelStep - speed);
		if (cars__amigaWheelStep <= 0) {
			cars__amigaWheelStep = CARS_AMIGA_TURN;
			cars__amigaWheelTurn = (int16_t)(cars__amigaWheelTurn - 1);
			if (cars__amigaWheelTurn < 0) {
				cars__amigaWheelTurn = 3;
			}
			*pShown = cars__amigaWheelTurn;
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Drive the current car in from the left and park it.
 *
 * \details	Mode 1 of DrawCar (Amiga 33:0778) with mover mode 1 of
 *			ScrollCarFrame (Amiga 0:01e8). The engine sound
 *			FUN_00190018 (Amiga 24:0018) draws like a sliding part
 *			only when 57:3684 is clear, i.e. for an incomplete car.
 *			Then one runtime rand() (0:1af0) picks a tone period.
 *			FUN_000102e8 widens the window by one word every eight
 *			steps of two pixels from beyond the left edge. After the
 *			sound of FUN_00010d9c, FUN_00010388 moves it one pixel per
 *			step for (20 - words) / 2 words; one more step at shift 0
 *			parks it where cars_amigaDraw puts it.
 *
 ******************************************************************************/
void cars_amigaDriveIn(void) {
	cars__Sprite car = { 0 };
	bool		 complete = cars_isComplete(exe_readU16(STATE_CAR), 1) != 0;
	int			 shown = 0;

	if (!cars__amigaPrepare(&car, -1, CARS_AMIGA_FLOOR)) {
		return;
	}

	bool music = music_amigaHold();

	int words = (car.width + 12) / 16;
	int columns = (20 - words) >> 1;

	video_amigaSetPointer(0);
	cars__amigaGround();
	cars__amigaWheelStep = 0;
	cars__amigaWheelTurn = 0;
	effects_amigaCarRuns(complete);
	(void)cars__amigaEngineIn();

	for (int count = 1; count <= words + 1; count++) {
		for (int shift = 0; shift < 16; shift += 2) {
			int origin = 16 * (count - words - 2) + shift;

			cars__amigaMoveStep(&car, origin, 2, false, &shown);
		}
	}

	effects_amigaEngineSet(CARS_AMIGA_BRAKE_PITCH, CARS_AMIGA_BRAKE_VOLUME);

	for (int column = 0; column < columns; column++) {
		for (int shift = 0; shift < 16; shift++) {
			cars__amigaMoveStep(&car, 16 * column + shift, 1, false, &shown);
		}
	}
	cars__amigaMoveStep(&car, 16 * columns, 1, false, &shown);
	effects_amigaEngine(false);
	effects_amigaCarRuns(true);
	music_amigaRelease(music);
	cars__amigaFree(&car);
	video_amigaSetPointer(1);
}

/** ****************************************************************************
 *
 * \brief	Drive the current car out of the garage to the left.
 *
 * \details	Mode 4 of DrawCar (Amiga 33:0778) with mover mode 4 of
 *			ScrollCarFrame (Amiga 0:01e8), called by OwnedCars (Amiga
 *			48:0480). FUN_00190068 (Amiga 24:0068) draws Random(50)
 *			twice for a complete car, FUN_00190018 the sliding part
 *			draws for an incomplete one, then one runtime rand().
 *			FUN_000104b4 moves the parked car one pixel per step back to
 *			column zero. FUN_000104fe then hides one word every eight
 *			steps of two pixels. Mode 4 keeps the wheel phase of the
 *			last mover. It also keeps that mover's position and size.
 *			The port assumes those belong to the parked car.
 *
 ******************************************************************************/
void cars_amigaDriveOut(void) {
	cars__Sprite car = { 0 };
	bool		 complete = cars_isComplete(exe_readU16(STATE_CAR), 1) != 0;
	int			 shown = 0;

	if (!cars__amigaPrepare(&car, -1, CARS_AMIGA_FLOOR)) {
		return;
	}

	bool music = music_amigaHold();

	int words = (car.width + 12) / 16;
	int column = (20 - words) >> 1;

	video_amigaSetPointer(0);
	cars__amigaGround();
	effects_amigaCarRuns(complete);
	cars__amigaEngineOut();

	do {
		column--;
		for (int shift = 15; shift >= 0; shift--) {
			cars__amigaMoveStep(&car, 16 * column + shift, 1, true, &shown);
		}
	} while (column > 0);
	for (int count = 0; count <= words; count++) {
		for (int shift = 14; shift >= 0; shift -= 2) {
			int origin = 16 * (column - 1 - count) + shift;

			cars__amigaMoveStep(&car, origin, 2, true, &shown);
		}
	}
	effects_amigaEngine(false);
	effects_amigaCarRuns(true);
	video_amigaDelay(CARS_AMIGA_PAUSE_END);
	music_amigaRelease(music);
	cars__amigaFree(&car);
	video_amigaSetPointer(1);
}

/** ****************************************************************************
 *
 * \brief	Draw one blitter step of a car moving through a scene.
 *
 * \param	pCar			Car sprites; the step sets their left edge.
 * \param	pScene			Bottom row, floor page and foreground.
 * \param	origin			Left edge of the blit, two pixels left of the
 *							body.
 * \param	windowLeft		Left edge of the blit window.
 * \param	windowRight		First column right of the blit window.
 * \param	speed			Pixels per step for the wheels (003b0026).
 *
 * \details	Port of FUN_00010748 and FUN_00010bd6 (Amiga 0:0748,
 *			0:0bd6). The floor comes back inside the window only. The
 *			blit starts at the body's first row and has height + 1 -
 *			57:6970 rows (57:6850, the BLTSIZE of FUN_00010ae2), so
 *			the last rows of the wheels and the shadow stay in the car
 *			buffer when something stands before them. With
 *			a foreground (DrawCar parameter 6), FUN_00010bd6 clears
 *			the car's mask under picture 342 (loaded by FUN_000405f4,
 *			Amiga 3:05f4) in a band of at most 64 rows (57:6890) that
 *			ends 57:6970 rows above the bottom. The port draws the
 *			floor seen through that mask over the car instead.
 *
 ******************************************************************************/
static void cars__amigaSceneStep(
	cars__Sprite *			pCar,
	const cars_AmigaScene * pScene,
	int						origin,
	int						windowLeft,
	int						windowRight,
	int						speed
) {
	const int sets[] = { 2, 2 };
	int		  bottom = pScene->bottom;
	int		  top = bottom - 1 - pCar->height;
	int		  clip[4] = { windowLeft, top, windowRight - windowLeft, 0 };
	int		  from = windowLeft < 0 ? 0 : windowLeft;
	int		  to = windowRight > PLAT_WIDTH ? PLAT_WIDTH : windowRight;

	clip[3] = pCar->height + 1 - pScene->gap;
	cars__amigaTurnWheels(speed, false, &cars__amigaShown);
	pCar->left = origin + 2;
	if (to > from) {
		plat_copyRect(pScene->floorPage, 0, from, top, to - from, clip[3]);
	}
	cars__amigaLayers(pCar, bottom - 1, 0, sets, cars__amigaShown, clip);

	int band = clip[3];

	if (band > CARS_AMIGA_FRONT_ROWS) {
		band = CARS_AMIGA_FRONT_ROWS;
	}
	if (band > pScene->frontRows) {
		band = pScene->frontRows;
	}
	if (pScene->front && band > 0) {
		plat_drawImagePart(
			pScene->front,
			0,
			pScene->frontRows - band,
			PLAT_WIDTH,
			band,
			0,
			bottom - pScene->gap - band,
			clip
		);
	}
	screen_amigaWaitRetraces(1);
}

/** ****************************************************************************
 *
 * \brief	Drive the current car in from the left and stop it.
 *
 * \param	pScene			Bottom row, floor page and foreground.
 *
 * \details	DrawCar (Amiga 33:0778) mode 1 outside the garage, as the
 *			gas station calls it: the same blitter phases as
 *			cars_amigaDriveIn. 57:3684 stays set (57:451c is not 1),
 *			so FUN_00190018 draws nothing; one runtime rand() follows.
 *			The window grows from the left edge while the car comes in,
 *			then spans words + 1 words. The caller sets the pointer.
 *
 ******************************************************************************/
void cars_amigaSceneIn(
	const cars_AmigaScene * pScene
) {
	cars__Sprite car = { 0 };

	if (!cars__amigaSceneCar(&car, pScene)) {
		return;
	}

	bool music = music_amigaHold();

	(void)cars__amigaRollIn(&car, pScene);
	effects_amigaEngine(false);
	cars__amigaPause(pScene, CARS_AMIGA_PAUSE_END);
	music_amigaRelease(music);
	cars__amigaFree(&car);
}

/** ****************************************************************************
 *
 * \brief	Drive a car in from the left and on out to the right.
 *
 * \param	pScene			Bottom row, floor page and foreground.
 *
 * \details	DrawCar (Amiga 33:0778) mode 3: mode 1, then the mover of
 *			mode 2 at once, without its pauses, starter and random
 *			draws.
 *
 ******************************************************************************/
void cars_amigaScenePass(
	const cars_AmigaScene * pScene
) {
	cars__Sprite car = { 0 };

	if (!cars__amigaSceneCar(&car, pScene)) {
		return;
	}

	bool music = music_amigaHold();

	int pitch = cars__amigaRollIn(&car, pScene);

	effects_amigaEngineSet(pitch - 3, CARS_AMIGA_ENGINE_VOLUME + 1);
	cars__amigaRollOut(&car, pScene);
	effects_amigaEngine(false);
	cars__amigaPause(pScene, CARS_AMIGA_PAUSE_END);
	music_amigaRelease(music);
	cars__amigaFree(&car);
}

/** ****************************************************************************
 *
 * \brief	Wait as the original does around a moving car.
 *
 * \param	pScene			Scene; pauses says whether to wait.
 * \param	ticks			dos.library Delay ticks.
 *
 * \details	Delay calls of DrawCar (Amiga 33:0778). Only the garage
 *			still leaves them out (docs/amiga.md).
 *
 ******************************************************************************/
static void cars__amigaPause(
	const cars_AmigaScene * pScene,
	int16_t					ticks
) {
	if (pScene->pauses) {
		video_amigaDelay(ticks);
	}
}

/** ****************************************************************************
 *
 * \brief	Move a car in from the left edge to its place.
 *
 * \param	pCar			Car sprites.
 * \param	pScene			Bottom row, floor page and foreground.
 *
 * \return	The pitch of the engine.
 *
 * \details	Mover mode 1 as described at cars_amigaSceneIn.
 *
 ******************************************************************************/
static int cars__amigaRollIn(
	cars__Sprite *			pCar,
	const cars_AmigaScene * pScene
) {
	int words = (pCar->width + 12) / 16;
	int columns = (20 - words) >> 1;

	video_amigaSetPointer(0);
	cars__amigaPause(pScene, CARS_AMIGA_PAUSE_START);
	cars__amigaPause(pScene, CARS_AMIGA_PAUSE_IN);
	cars__amigaWheelStep = 0;
	cars__amigaWheelTurn = 0;
	cars__amigaShown = 0;

	int pitch = cars__amigaEngineIn();

	for (int count = 1; count <= words + 1; count++) {
		for (int shift = 0; shift < 16; shift += 2) {
			int origin = 16 * (count - words - 2) + shift;

			cars__amigaSceneStep(pCar, pScene, origin, 0, 16 * count, 2);
		}
	}

	effects_amigaEngineSet(CARS_AMIGA_BRAKE_PITCH, CARS_AMIGA_BRAKE_VOLUME);

	for (int column = 0; column <= columns; column++) {
		int left = 16 * column;
		int right = 16 * (column + words + 1);
		int last = column < columns ? 15 : 0;

		for (int shift = 0; shift <= last; shift++) {
			cars__amigaSceneStep(
				pCar, pScene, left + shift, left, right, 1
			);
		}
	}

	return pitch;
}

/** ****************************************************************************
 *
 * \brief	Drive the stopped car out to the right.
 *
 * \param	pScene			Bottom row, floor page and foreground.
 *
 * \details	DrawCar (Amiga 33:0778) mode 2 with mover mode 2 of
 *			ScrollCarFrame (FUN_000103e6, Amiga 0:03e6). DrawCar splits
 *			320 - 16 * columns - width into whole words (57:687e) and
 *			the rest (57:6886); the gas station leaves 57:451c at 3, so
 *			16 pixels less for 57:451c = 6 do not apply. FUN_00190068
 *			draws Random(50) twice (57:3684 is set), then one runtime
 *			rand(). FUN_000105c0 moves the car one pixel per step over
 *			the whole words in a window of words + 1, FUN_00010d80
 *			revs the engine, and the rest less two follows at one pixel.
 *			Then FUN_00010604 moves two pixels per step from the rest
 *			on while the window loses a word on the left every word,
 *			its right edge fixed, until one word is left. The rest is
 *			0 or 8, as all bodies are a multiple of 8 wide. With a rest
 *			of 8 the window reaches column 336 and restores the floor in
 *			the first word of the next rows, which never shows.
 *
 ******************************************************************************/
void cars_amigaSceneOut(
	const cars_AmigaScene * pScene
) {
	cars__Sprite car = { 0 };

	if (!cars__amigaSceneCar(&car, pScene)) {
		return;
	}

	bool music = music_amigaHold();

	video_amigaSetPointer(0);
	cars__amigaEngineOut();
	cars__amigaShown = 0;
	cars__amigaRollOut(&car, pScene);
	effects_amigaEngine(false);
	cars__amigaPause(pScene, CARS_AMIGA_PAUSE_END);
	music_amigaRelease(music);
	cars__amigaFree(&car);
}

/** ****************************************************************************
 *
 * \brief	Move a parked car out over the right edge.
 *
 * \param	pCar			Car sprites.
 * \param	pScene			Bottom row, floor page and foreground.
 *
 * \details	Mover mode 2 as described at cars_amigaSceneOut.
 *
 ******************************************************************************/
static void cars__amigaRollOut(
	cars__Sprite *			pCar,
	const cars_AmigaScene * pScene
) {
	int words = (pCar->width + 12) / 16;
	int column = (20 - words) >> 1;
	int span = PLAT_WIDTH - pScene->margin - 16 * column - pCar->width;
	int full = span >> 4;
	int rest = span & 15;

	for (int word = column; word < column + full; word++) {
		for (int shift = 0; shift < 16; shift++) {
			cars__amigaSceneStep(
				pCar,
				pScene,
				16 * word + shift,
				16 * word,
				16 * (word + words + 1),
				1
			);
		}
	}

	int at = column + full;

	effects_amigaEngineSet(CARS_AMIGA_GO_PITCH, CARS_AMIGA_GO_VOLUME);

	if (rest > 2) {
		for (int shift = 0; shift <= rest - 2; shift++) {
			cars__amigaSceneStep(
				pCar, pScene, 16 * at + shift, 16 * at, 16 * (at + words + 1), 1
			);
		}
	}

	int right = 16 * (at + words);
	int shift = rest;

	for (int word = at; word < at + words; word++) {
		int step = 2;

		for (;;) {
			cars__amigaSceneStep(
				pCar, pScene, 16 * word + shift, 16 * word, right, 2
			);
			if (shift >= CARS_AMIGA_LAST_SHIFT) {
				break;
			}
			shift += step;
			if (shift > CARS_AMIGA_LAST_SHIFT) {
				shift = shift - step + 1;
				step = 1;
			}
		}
		shift = 0;
	}
}

/** ****************************************************************************
 *
 * \brief	Draw the stopped car of a scene.
 *
 * \param	pScene			Bottom row and the opponent, if any.
 *
 * \details	Stands for the car buffer DrawCar (Amiga 33:0778) leaves,
 *			whose mask the waitress passes behind (36:01a0).
 *
 ******************************************************************************/
void cars_amigaSceneDraw(
	const cars_AmigaScene * pScene
) {
	cars__Sprite car = { 0 };
	const int	 sets[] = { 2, 2 };

	if (cars__amigaSceneCar(&car, pScene)) {
		cars__amigaLayers(
			&car, pScene->bottom - 1, 0, sets, cars__amigaShown, NULL
		);
		cars__amigaFree(&car);
	}
}

/** ****************************************************************************
 *
 * \brief	Draw the stopped car within a rectangle.
 *
 * \param	bottom			First row below the tires.
 * \param	pClip			Rectangle (left, top, width, height).
 *
 * \details	Stands for the parts of the car buffer that DrawCar (Amiga
 *			33:0778) and the gas station copy with CopySpriteRect and
 *			BlitPicture: the picture the mover left, with the wheel
 *			cell it showed last.
 *
 ******************************************************************************/
void cars_amigaDrawParked(
	int			bottom,
	const int * pClip
) {
	cars__Sprite car = { 0 };
	const int	 sets[] = { 2, 2 };

	if (cars__amigaPrepare(&car, -1, bottom)) {
		cars__amigaLayers(&car, bottom, 0, sets, cars__amigaShown, pClip);
		cars__amigaFree(&car);
	}
}

/** ****************************************************************************
 *
 * \brief	Build the door of the current car with an optional sticker.
 *
 * \param	sticker			Sticker number (1..8), or 0 for the clean door.
 * \param	pLeft			Receives the screen column of the door.
 * \param	pTop			Receives the screen row of the door.
 *
 * \return	Opaque 64 x 25 image, or zero.
 *
 * \details	PC_1f38_8866 (Amiga 33:0000) copies the door 57:3d10 from
 *			the plain body at the model offsets +10 and +11 as the car
 *			drives into the garage, and DrawCar (33:0778) adds the car
 *			origin to 57:1574 and 57:1576. The port draws the parked
 *			car and takes the door from the decoded body instead.
 *			Columns past the body stay color 0.
 *
 ******************************************************************************/
static plat_ImageHandle cars__amigaDoor(
	int16_t sticker,
	int *	pLeft,
	int *	pTop
) {
	uint16_t car = exe_readU16(STATE_CAR);
	int		 model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));
	int		 at = STATE_MODELS + model * STATE_MODEL_SIZE;
	int		 index =
		lib_indexFromAmigaId(exe_readU16((uint16_t)(at + STATE_MODEL_BODY)));
	const uint8_t * pPos =
		exe_data((uint16_t)(STATE_MODEL_OFFSETS + 12 * model));
	const int part[] = {
		pPos[10], pPos[11], CARS_AMIGA_DOOR_WIDTH, CARS_AMIGA_DOOR_HEIGHT
	};

	*pLeft = exe_readS16(STATE_CAR_LEFT) + pPos[10];
	*pTop = exe_readS16(STATE_CAR_TOP) + pPos[11];

	uint8_t * pBlank = calloc(CARS_AMIGA_DOOR_WIDTH, CARS_AMIGA_DOOR_HEIGHT);

	if (!pBlank) {
		return 0;
	}

	plat_ImageHandle body = screen_amigaMasked(index);
	plat_ImageHandle image = !body
		? 0
		: plat_imageCreate(
			  NULL, CARS_AMIGA_DOOR_WIDTH, CARS_AMIGA_DOOR_HEIGHT, pBlank, false
		  );

	free(pBlank);
	plat_imageStamp(image, body, part, 0, 0, false);
	plat_imageDestroy(body);
	if (sticker > 0 && sticker <= HOTDATA_AMIGA_STICKER_COUNT) {
		cars__amigaSticker(image, sticker, 0, 0);
	}

	return image;
}

/** ****************************************************************************
 *
 * \brief	Put back the clean door of the current car.
 *
 * \details	RestoreRectToDisplay of 57:3d10 at 57:1574 in PaintCar
 *			(Amiga 45:0992), which takes the sticker off the screen.
 *
 ******************************************************************************/
void cars_amigaCleanDoor(void) {
	int				 left;
	int				 top;
	plat_ImageHandle door = cars__amigaDoor(0, &left, &top);

	if (door) {
		plat_drawImage(door, left, top);
		plat_imageDestroy(door);
	}
}

/** ****************************************************************************
 *
 * \brief	Wipe a sticker onto the door of the current car.
 *
 * \param	sticker			Sticker number, 1..8.
 *
 * \details	Sticker case of ApplySticker (Amiga 45:0e02..0fac). The
 *			door with the sticker is uncovered 8 columns at a time with
 *			the first 8 columns of hand 315 over the newest ones,
 *			showing each step after WaitRetraces(2). The last step has
 *			no hand. The blits take more frames, so the waits are
 *			measured (Copperline, A500, NTSC).
 *
 ******************************************************************************/
void cars_amigaWipeSticker(
	int16_t sticker
) {
	int				 left;
	int				 top;
	plat_ImageHandle door = cars__amigaDoor(sticker, &left, &top);
	plat_ImageHandle hand =
		screen_amigaMasked(lib_indexFromAmigaId(CARS_AMIGA_HAND));

	if (!door) {
		plat_imageDestroy(hand);
		return;
	}
	effects_amigaSticker();

	for (int column = 0; column < CARS_AMIGA_DOOR_WIDTH;
		 column += CARS_AMIGA_WIPE_STEP) {
		bool last = column >= CARS_AMIGA_DOOR_WIDTH - CARS_AMIGA_WIPE_STEP;

		if (!column) {
			screen_amigaWaitRetraces(CARS_AMIGA_WAIT_HAND);
		} else if (last) {
			screen_amigaWaitRetraces(CARS_AMIGA_WAIT_WIPED);
		} else {
			screen_amigaWaitRetraces(CARS_AMIGA_WAIT_WIPE);
		}
		plat_drawImagePart(
			door,
			0,
			0,
			column + CARS_AMIGA_WIPE_STEP,
			CARS_AMIGA_DOOR_HEIGHT,
			left,
			top,
			NULL
		);
		if (hand && !last) {
			plat_drawImagePart(
				hand,
				0,
				0,
				CARS_AMIGA_WIPE_STEP,
				CARS_AMIGA_DOOR_HEIGHT,
				left + column,
				top,
				NULL
			);
		}
	}
	plat_drawImage(door, left, top);
	screen_amigaWaitRetraces(CARS_AMIGA_WAIT_WIPED);
	effects_amigaGiveBack();
	plat_imageDestroy(door);
	plat_imageDestroy(hand);
}
