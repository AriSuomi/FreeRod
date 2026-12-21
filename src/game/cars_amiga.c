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
#include "game/exe.h"
#include "game/garage.h"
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

#define CARS_AMIGA_WHEELS	  0x4318
#define CARS_AMIGA_HUNK		  57	 /**< The data hunk (A4 - 0x8000). */
#define CARS_AMIGA_STOCK_WEAR 0x3980 /**< A4-0x4680: model's engine wear. */
#define CARS_AMIGA_CARBS	  0x459a /**< A4-0x3a66: carbs and manifold. */
#define CARS_AMIGA_ENGINE	  0x45b8 /**< A4-0x3a48: by engine. */
#define CARS_AMIGA_GEARBOX	  0x45be /**< A4-0x3a42: by transmission. */
#define CARS_AMIGA_WEIGHT	  0x45da /**< A4-0x3a26: by weight class. */
#define CARS_AMIGA_ROW		  10	 /**< Bytes of a row of the carbs. */
#define CARS_AMIGA_WORN_OUT	  10000	 /**< Engine wear that leaves nothing. */
#define CARS_AMIGA_TOP_SPEED  130	 /**< The fastest a car goes (mph). */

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
 * \param	pPixels			Decoded body.
 * \param	pBody			Body dimensions.
 * \param	field			Model patch resource word.
 * \param	left			Patch column.
 * \param	top				Patch row.
 *
 * \details	Port of BlitCarPatch (Amiga 3:0596). Clip the padded
 * 			right edge of the picture to the visible body.
 *
 ******************************************************************************/
static void cars__amigaPatch(
	uint8_t *			 pPixels,
	const lib_Resource * pBody,
	int					 field,
	int					 left,
	int					 top
) {
	int index = lib_indexFromAmigaId(exe_readU16((uint16_t)field));

	const lib_Resource * pPatch = lib_get(index);

	if (!pPatch || left >= pBody->width || top >= pBody->height) {
		return;
	}
	uint8_t * pData = malloc((size_t)pPatch->width * pPatch->height);
	if (pData && lib_decodePixels(index, pData)) {
		int width = pBody->width - left;
		if (width > pPatch->width) {
			width = pPatch->width;
		}
		for (int row = 0; row < pPatch->height && top + row < pBody->height;
			 row++) {
			memcpy(
				pPixels + (top + row) * pBody->width + left,
				pData + row * pPatch->width,
				(size_t)width
			);
		}
	}
	free(pData);
}

/** ****************************************************************************
 *
 * \brief	Build the modified body before masking color zero.
 *
 * \param	index			Body resource.
 * \param	pParts			Car model and body changes.
 * \param	pPos			Model offsets.
 *
 * \return	Temporary masked image.
 *
 * \details	Body layers of FUN_00221cd6 (Amiga 33:1cd6).
 *
 ******************************************************************************/
static plat_ImageHandle cars__amigaBody(
	int				   index,
	const cars_Parts * pParts,
	const uint8_t *	   pPos
) {
	const lib_Resource * pBody = lib_get(index);

	int				 at = STATE_MODEL_PARTS + pParts->model * STATE_MODEL_SIZE;
	uint16_t		 mods = pParts->mods;
	plat_ImageHandle image = 0;

	if (!(mods & (CARS_MOD_REAR | CARS_MOD_FRONT | CARS_MOD_ROOF))) {
		return screen_amigaMasked(index);
	}
	uint8_t * pPixels = malloc((size_t)pBody->width * pBody->height);
	if (pPixels && lib_decodePixels(index, pPixels)) {
		if (mods & CARS_MOD_REAR) {
			cars__amigaPatch(pPixels, pBody, at + STATE_PARTS_REAR, 0, pPos[7]);
		}
		if (mods & CARS_MOD_FRONT) {
			cars__amigaPatch(
				pPixels, pBody, at + STATE_PARTS_FRONT, pPos[8], pPos[9]
			);
		}
		if (mods & CARS_MOD_ROOF) {
			cars__amigaPatch(pPixels, pBody, at + STATE_PARTS_ROOF, pPos[4], 0);
		}
		image = plat_imageCreate(
			NULL, pBody->width, pBody->height, pPixels, true
		);
	}
	free(pPixels);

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
	int				at = STATE_MODELS + model * STATE_MODEL_SIZE;
	const uint8_t * pPos =
		exe_data((uint16_t)(STATE_MODEL_OFFSETS + 12 * model));
	cars_Parts parts;
	cars_amigaReadParts(current ? -1 : model, &parts);
	int wheel = amiga_readU16(
		CARS_AMIGA_HUNK, CARS_AMIGA_WHEELS + 2 * parts.tires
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

	if (current) {
		exe_writeU16(STATE_CAR_LEFT, (uint16_t)left);
		exe_writeU16(STATE_CAR_TOP, (uint16_t)top);
		exe_writeU16(STATE_CAR_HEIGHT, (uint16_t)pBody->height);
	}

	pCar->left = left;
	pCar->width = width;
	pCar->height = pBody->height;
	pCar->tireHeight = pTire->height;
	pCar->pPos = pPos;
	pCar->body = cars__amigaBody(body, &parts, pPos);
	pCar->shadow = screen_amigaMasked(lib_indexFromAmigaId(179));
	pCar->wheel[2] = screen_amigaMasked(lib_indexFromAmigaId(wheel));
	if (parts.engine == 2 && model != 25) {
		int patch = STATE_MODEL_PARTS + model * STATE_MODEL_SIZE;
		int blower = exe_readS16((uint16_t)(patch + STATE_PARTS_BLOWER));
		pCar->blower = screen_amigaMasked(lib_indexFromAmigaId(blower));
	}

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
 *
 * \details	Port of FUN_00221f10, FUN_00221cd6 and FUN_00222012
 *			(Amiga 33:1f10, 1cd6, 2012).
 *
 ******************************************************************************/
static void cars__amigaLayers(
	const cars__Sprite * pCar,
	int					 bottom,
	int					 lift,
	const int *			 pSets
) {
	int left = pCar->left;
	int top = bottom - pCar->height - lift;
	int width = pCar->width;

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
			0,
			0,
			32,
			pCar->tireHeight,
			left + pCar->pPos[side],
			bottom - lift - pCar->tireHeight,
			NULL
		);
	}
	plat_drawImage(pCar->body, left, top);
	if (pCar->blower) {
		plat_drawImage(
			pCar->blower, left + pCar->pPos[5], top + pCar->pPos[6]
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
		cars__amigaLayers(&car, bottom, 0, sets);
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
 *			9 and 10 of ScrollCarFrame (Amiga 0:01e8).
 *
 ******************************************************************************/
static void cars__amigaLift(
	const cars__Sprite * pCar,
	const int *			 pSets,
	bool				 raising
) {
	for (int step = 0; step <= 41; step++) {
		int position = raising ? step : 41 - step;
		int lift = position > 34 ? position - 34 : 0;
		int top = lift ? 123 : 157 - position;
		int frame = lift ? 0 : 32;

		/* The jack travels before mode 9 and after mode 10. */
		if (position == (raising ? 0 : 34)) {
			garage_amigaBoltSound();
		}

		if (lift == 7) {
			frame = 64;
		}

		plat_copyRect(1, 0, 0, 73, 320, 117);
		cars__amigaLayers(pCar, 152, lift, pSets);
		plat_drawImagePart(pCar->jack, frame, 0, 32, 29, 138, top, NULL);
		screen_amigaWaitRetraces(1);
	}
}

/** ****************************************************************************
 *
 * \brief	Roll one tire out or bring its replacement in.
 *
 * \param	pCar			Car sprites.
 * \param	pSets			Wheel strips at each axle.
 * \param	side			Index in the model's wheel offsets.
 * \param	incoming		True to install the new wheel.
 *
 * \details	Port of TireChangeAnimation (Amiga 33:0d84), mover modes
 *			11 through 14 of ScrollCarFrame (Amiga 0:01e8).
 *
 ******************************************************************************/
static void cars__amigaRoll(
	const cars__Sprite * pCar,
	int *				 pSets,
	int					 side,
	bool				 incoming
) {
	int axle = pCar->left + pCar->pPos[side];
	int steps = 9 + (axle + 33) / 2;
	int height = pCar->tireHeight;

	pSets[side] = 1;
	for (int step = 0; step <= steps; step++) {
		int distance = incoming ? steps - step : step;
		int roll = distance > 9 ? distance - 9 : 0;
		int left = axle - roll * 2;
		int bottom = 145 + (roll ? 9 : distance);
		int frame = (4 - (roll / 2) % 4) % 4;

		plat_copyRect(1, 0, 0, 73, 320, 117);
		cars__amigaLayers(pCar, 152, 7, pSets);
		plat_drawImagePart(pCar->jack, 64, 0, 32, 29, 138, 123, NULL);
		if (roll) {
			plat_drawImagePart(
				pCar->shadow, 0, 0, 32, 4, left, bottom - 4, NULL
			);
		}
		plat_drawImagePart(
			pCar->wheel[incoming ? 2 : 0],
			frame * 32,
			0,
			32,
			height,
			left,
			bottom - height,
			NULL
		);
		screen_amigaWaitRetraces(1);
	}
	if (incoming) {
		pSets[side] = 2;
	}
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

	if (!cars__amigaPrepare(&car, -1, 152)) {
		return;
	}
	int wheel = cars__amigaWord(CARS_AMIGA_WHEELS + oldTires * 2);
	car.wheel[0] = screen_amigaMasked(lib_indexFromAmigaId(wheel));
	car.wheel[1] = screen_amigaMasked(lib_indexFromAmigaId(288));
	car.jack = screen_amigaMasked(lib_indexFromAmigaId(367));
	video_amigaSetPointer(0);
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
	for (int pass = 0; pass < 2; pass++) {
		for (int side = 0; side < 2; side++) {
			cars__amigaRoll(&car, sets, side, pass != 0);
		}
	}
	/* FUN_0019019e (Amiga 24:019e) picks the warble period. */
	random_amigaRuntime();
	cars__amigaLift(&car, sets, false);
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
	cars__amigaLayers(&car, 152, 0, sets);
	cars__amigaFree(&car);
	video_amigaSetPointer(1);
}
