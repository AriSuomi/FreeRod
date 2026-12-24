/** ****************************************************************************
 *
 * \file	road_amiga.c
 *
 * \brief	Amiga mode: pictures of the road view.
 *
 * \details	Port of the parts of hunks 37, 38, 55 and 56 that differ from
 *			the PC's road: the view is 320 * 100 pixels in 16 colors, and
 *			the roadside objects, signs and cars are scaled pictures where
 *			the PC draws lines. The walk along the road and the ground are
 *			shared with the PC (roadstate.c, roadview.c, roaddraw.c and
 *			roadcar.c, with branches on amiga_active()).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/road_amiga.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "game/amiga.h"
#include "game/drive.h"
#include "game/driving.h"
#include "game/exe.h"
#include "game/globals.h"
#include "game/lib.h"
#include "game/roadstate.h"
#include "game/state.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define ROAD_AMIGA_DATA		   57	  /**< The data hunk. */
#define ROAD_AMIGA_PICTURES	   39	  /**< Hunk with picture numbers. */
#define ROAD_AMIGA_SHAPES	   56	  /**< Hunk with the object shapes. */
#define ROAD_AMIGA_SWINGING	   0	  /**< 39: 5 words, by position. */
#define ROAD_AMIGA_LOWER_STRIP 0xa	  /**< 39: words by town, 0 in a race. */
#define ROAD_AMIGA_POLICE	   0x12	  /**< 39: 13 words, by position. */
#define ROAD_AMIGA_OPPONENT	   0x2c	  /**< 39: 13 words a class. */
#define ROAD_AMIGA_CLASS_SIZE  0x1a	  /**< Bytes of a class's words. */
#define ROAD_AMIGA_STRIPS	   0x3e48 /**< 57: 11 strip records. */
#define ROAD_AMIGA_STRIP_SIZE  8	  /**< Bytes of a strip record. */
#define ROAD_AMIGA_SWING_LEFT  0x3ea4 /**< 57: 5 words, by position. */
#define ROAD_AMIGA_SHAPE_SIZE  0x36	  /**< Bytes of a shape record. */
#define ROAD_AMIGA_SHAPE_SIZES 0xa	  /**< Shape: 4 bytes a size. */
#define ROAD_AMIGA_SHAPE_COUNT 20	  /**< Shape records. */
#define ROAD_AMIGA_LAST_SIZE   0xb	  /**< Farthest object distance. */
#define ROAD_AMIGA_LAST_STRIP  10	  /**< Farthest strip record. */
#define ROAD_AMIGA_SWING_COUNT 5	  /**< Pictures of the swinging item. */
#define ROAD_AMIGA_SWING_REACH 2	  /**< Farthest position from rest. */

/*
 * Pictures.
 */
#define ROAD_AMIGA_FAR		   0x0d /**< Sky. */
#define ROAD_AMIGA_NEAR		   0x0e /**< Ground at the horizon. */
#define ROAD_AMIGA_OVER_LEFT   0x13 /**< Car body, lower left. */
#define ROAD_AMIGA_OVER_RIGHT  0x14 /**< Car body, lower right. */
#define ROAD_AMIGA_FRAME	   0x2b /**< Frame of the mirror. */
#define ROAD_AMIGA_STRIP_A	   0x2c /**< Strip ROADDRAW_STRIP_A. */
#define ROAD_AMIGA_STRIP_B	   0x2d /**< Strip ROADDRAW_STRIP_B. */
#define ROAD_AMIGA_TOWN		   0x52 /**< Cruise: drawn on the ground. */
#define ROAD_AMIGA_MIRROR_BACK 0x53 /**< Horizon in the mirror. */
#define ROAD_AMIGA_LIGHTS	   0x62 /**< Start lights. */

/*
 * Places on the screen.
 */
#define ROAD_AMIGA_TOWN_LEFT	0x30 /**< Picture 0x52 on picture 0xe. */
#define ROAD_AMIGA_VIEW_TOP		0x12 /**< First row drawn each frame. */
#define ROAD_AMIGA_TOWN_TOP		12
#define ROAD_AMIGA_MIRROR_LEFT	0xf0 /**< The mirror's frame. */
#define ROAD_AMIGA_FRAME_TOP	0x13
#define ROAD_AMIGA_BACK_ROWS	2	 /**< Rows of the mirror's horizon. */
#define ROAD_AMIGA_BACK_ROW		7	 /**< Farthest road row in the mirror. */
#define ROAD_AMIGA_GLASS_LEFT	0xf2 /**< The glass, inclusive. */
#define ROAD_AMIGA_GLASS_RIGHT	0x13d
#define ROAD_AMIGA_GLASS_TOP	0x16
#define ROAD_AMIGA_GLASS_BOTTOM 0x2b
#define ROAD_AMIGA_SIDE_FROM_X	0xf2 /**< Copied to the side mirror. */
#define ROAD_AMIGA_SIDE_FROM_Y	0x1b
#define ROAD_AMIGA_SIDE_WIDTH	0x1a
#define ROAD_AMIGA_SIDE_HEIGHT	0x10
#define ROAD_AMIGA_SIDE_LEFT	7 /**< The side mirror on the screen. */
#define ROAD_AMIGA_SIDE_TOP		(ROAD_AMIGA_ROWS + 1)
#define ROAD_AMIGA_SWING_RIGHT	0x118 /**< Less the word at 57:3ea4. */
#define ROAD_AMIGA_SWING_TOP	0x2d
#define ROAD_AMIGA_LIGHTS_LEFT	0x82
#define ROAD_AMIGA_LIGHTS_TOP	0x12
#define ROAD_AMIGA_LIGHTS_ROWS	0x20

/*
 * Shared state, by DS offset of the PC.
 */
#define ROAD_AMIGA__CLIP_LEFT	0x5e4e /**< 57:3df2: clip box, inclusive. */
#define ROAD_AMIGA__CLIP_TOP	0x5e50 /**< 57:3df4. */
#define ROAD_AMIGA__CLIP_BOTTOM 0x5e52 /**< 57:3df6. */
#define ROAD_AMIGA__CLIP_RIGHT	0x5e54 /**< 57:3df8. */
#define ROAD_AMIGA__RIVAL_MODEL 0x7648 /**< 57:99cc: s16. */
#define ROAD_AMIGA__AUTO_MAY	0x8228 /**< 57:698e: s16. */
#define ROAD_AMIGA__RACING		0x8aca /**< 57:cb08: u8. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/** The pictures PC_3645_2429 (Amiga 38:0000) keeps for the drive. */
typedef struct road__amiga_set_tag {
	roadpic_Picture sky;							  /**< 57:6b28. */
	roadpic_Picture strips[3];						  /**< 57:6b2c.. */
	roadpic_Picture ground;							  /**< 57:6b20. */
	roadpic_Picture town;							  /**< In a cruise. */
	roadpic_Picture overLeft;						  /**< 57:6b08. */
	roadpic_Picture overRight;						  /**< 57:6b00. */
	roadpic_Picture frame;							  /**< 57:6b10. */
	roadpic_Picture mirrorBack;						  /**< 57:6b24. */
	roadpic_Picture lights;							  /**< 57:6b18. */
	roadpic_Picture opponent[ROADPIC_POSITIONS];	  /**< 57:6b60. */
	roadpic_Picture police[ROADPIC_POSITIONS];		  /**< 57:6bc8. */
	roadpic_Picture swinging[ROAD_AMIGA_SWING_COUNT]; /**< 57:6b38. */
	roadpic_Picture shapes[ROAD_AMIGA_SHAPE_COUNT];	  /**< 56:0002. */
} road__AmigaSet;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static int16_t road__amigaWord(
	int		 hunk,
	uint32_t offset
);

static void road__amigaTake(
	roadpic_Picture * pPicture,
	int				  picture,
	bool			  masked
);

static void road__amigaDrop(
	roadpic_Picture * pPicture
);

static void road__amigaCopy(
	const roadpic_Picture * pPicture,
	const roaddraw_Rect *	pRect
);

static void road__amigaWhole(
	const roadpic_Picture * pPicture,
	int16_t					left,
	int16_t					top
);

static void road__amigaSwing(void);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/** 57:6c76: true while the mirror is drawn. */
bool road_amigaMirror;

/** The pictures of the drive. */
static road__AmigaSet road__amigaSet;

/** 57:6c80: position of the swinging item, -2..2. */
static int16_t road__amigaSwingAt;

/** 57:6c82: its direction, 1 or -1. */
static int16_t road__amigaSwingStep;

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Make an image of a picture.
 *
 * \param	picture			Picture number.
 * \param	masked			Color 0 is see-through.
 *
 * \return	The image, which the caller destroys; 0 without the picture.
 *
 * \details	Port of LoadPicture (PC_1f38_683e) and MakeMask (Amiga
 *			3:095e) as the drive uses them.
 *
 ******************************************************************************/
plat_ImageHandle road_amigaImage(
	int	 picture,
	bool masked
) {
	int					 index = lib_indexFromAmigaId(picture);
	const lib_Resource * pResource = lib_get(index);

	if (!pResource) {
		return 0;
	}

	size_t			 size = (size_t)pResource->width * pResource->height;
	uint8_t *		 pPixels = malloc(size);
	plat_ImageHandle image = 0;

	if (pPixels && lib_decodePixels(index, pPixels)) {
		image = plat_imageCreate(
			pResource->name,
			pResource->width,
			pResource->height,
			pPixels,
			masked
		);
	}

	free(pPixels);

	return image;
}

/** ****************************************************************************
 *
 * \brief	Load the pictures of the road.
 *
 * \details	Port of PC_3645_2429 (Amiga 38:0000) and HUNK_55 (the object
 *			shapes, 55:0000). A cruise has the signs of its town, both
 *			other strips and picture 0x52 on the ground; the port keeps
 *			that picture apart and draws it after the ground. A race has
 *			the start lights and 13 pictures each of the opponent's car,
 *			by class, and of the police car. The class (57:56a0, s8, 10
 *			bytes a model) comes from SR_data, not from the program file:
 *			hotdata_amigaLoadModels puts it at STATE_MODEL_PARTS. Hook:
 *			**looks** for all picture numbers (hunk 39) and the shape
 *			records (hunk 56).
 *
 ******************************************************************************/
void road_amigaLoad(void) {
	road__AmigaSet * pSet = &road__amigaSet;
	bool			 racing = *exe_data(ROAD_AMIGA__RACING) != 0;
	int				 town = racing ? 0 : globals_place;

	road_amigaUnload();
	road__amigaTake(&pSet->sky, ROAD_AMIGA_FAR, false);
	road__amigaTake(
		&pSet->strips[0],
		road__amigaWord(
			ROAD_AMIGA_PICTURES,
			(uint32_t)(ROAD_AMIGA_LOWER_STRIP + town * 2)
		),
		false
	);
	road__amigaTake(&pSet->ground, ROAD_AMIGA_NEAR, false);

	if (!racing) {
		road__amigaTake(&pSet->strips[1], ROAD_AMIGA_STRIP_A, false);
		road__amigaTake(&pSet->strips[2], ROAD_AMIGA_STRIP_B, false);
		road__amigaTake(&pSet->town, ROAD_AMIGA_TOWN, false);
	}

	road__amigaTake(&pSet->overLeft, ROAD_AMIGA_OVER_LEFT, true);
	road__amigaTake(&pSet->overRight, ROAD_AMIGA_OVER_RIGHT, true);
	road__amigaTake(&pSet->frame, ROAD_AMIGA_FRAME, true);
	road__amigaTake(&pSet->mirrorBack, ROAD_AMIGA_MIRROR_BACK, false);

	if (racing) {
		int16_t	 model = exe_readS16(ROAD_AMIGA__RIVAL_MODEL);
		uint16_t parts =
			(uint16_t)(STATE_MODEL_PARTS + model * STATE_MODEL_SIZE);

		/* The first byte in the file: the high one of the loaded word. */
		int carClass = (int8_t)(exe_readU16(parts) >> 8);

		road__amigaTake(&pSet->lights, ROAD_AMIGA_LIGHTS, true);
		exe_writeU16(ROADPIC_RACE_START, (uint16_t)pSet->lights.height);

		for (int spot = 0; spot < ROADPIC_POSITIONS; spot++) {
			uint32_t car = (uint32_t)(ROAD_AMIGA_OPPONENT + spot * 2 +
									  carClass * ROAD_AMIGA_CLASS_SIZE);
			uint32_t police = (uint32_t)(ROAD_AMIGA_POLICE + spot * 2);

			road__amigaTake(
				&pSet->opponent[spot],
				road__amigaWord(ROAD_AMIGA_PICTURES, car),
				true
			);
			road__amigaTake(
				&pSet->police[spot],
				road__amigaWord(ROAD_AMIGA_PICTURES, police),
				true
			);
			roadpic_set.pOpponent[spot] = &pSet->opponent[spot];
			roadpic_set.pPolice[spot] = &pSet->police[spot];
		}
	}

	for (int item = 0; item < ROAD_AMIGA_SWING_COUNT; item++) {
		uint32_t offset = (uint32_t)(ROAD_AMIGA_SWINGING + item * 2);

		road__amigaTake(
			&pSet->swinging[item],
			road__amigaWord(ROAD_AMIGA_PICTURES, offset),
			true
		);
	}

	for (int shape = 0; shape < ROAD_AMIGA_SHAPE_COUNT; shape++) {
		uint32_t offset = (uint32_t)(shape * ROAD_AMIGA_SHAPE_SIZE);

		road__amigaTake(
			&pSet->shapes[shape],
			road__amigaWord(ROAD_AMIGA_SHAPES, offset),
			true
		);
	}

	road__amigaSwingAt = 0;
	road__amigaSwingStep = 1;
	road_amigaMirror = false;
}

/** ****************************************************************************
 *
 * \brief	Free the pictures of the road.
 *
 * \details	The original resets its temporary memory with the next screen
 *			(ResetTempMem).
 *
 ******************************************************************************/
void road_amigaUnload(void) {
	road__AmigaSet * pSet = &road__amigaSet;

	road__amigaDrop(&pSet->sky);
	road__amigaDrop(&pSet->ground);
	road__amigaDrop(&pSet->town);
	road__amigaDrop(&pSet->overLeft);
	road__amigaDrop(&pSet->overRight);
	road__amigaDrop(&pSet->frame);
	road__amigaDrop(&pSet->mirrorBack);
	road__amigaDrop(&pSet->lights);

	for (int strip = 0; strip < 3; strip++) {
		road__amigaDrop(&pSet->strips[strip]);
	}

	for (int spot = 0; spot < ROADPIC_POSITIONS; spot++) {
		road__amigaDrop(&pSet->opponent[spot]);
		road__amigaDrop(&pSet->police[spot]);
		roadpic_set.pOpponent[spot] = NULL;
		roadpic_set.pPolice[spot] = NULL;
	}

	for (int item = 0; item < ROAD_AMIGA_SWING_COUNT; item++) {
		road__amigaDrop(&pSet->swinging[item]);
	}

	for (int shape = 0; shape < ROAD_AMIGA_SHAPE_COUNT; shape++) {
		road__amigaDrop(&pSet->shapes[shape]);
	}
}

/** ****************************************************************************
 *
 * \brief	Fill a rectangle of the view inside the clip box.
 *
 * \param	fromColumn		First column, either end.
 * \param	toColumn		Last column, the other end.
 * \param	top				First row.
 * \param	bottom			Last row.
 * \param	color			Color.
 *
 * \details	Port of PC_3645_00e7 (Amiga 0:1144). All ends are inclusive.
 *
 ******************************************************************************/
void road_amigaFill(
	int16_t fromColumn,
	int16_t toColumn,
	int16_t top,
	int16_t bottom,
	uint8_t color
) {
	int16_t clipTop = exe_readS16(ROAD_AMIGA__CLIP_TOP);
	int16_t clipBottom = exe_readS16(ROAD_AMIGA__CLIP_BOTTOM);

	top = top < clipTop ? clipTop : top;
	bottom = bottom > clipBottom ? clipBottom : bottom;

	for (int16_t row = top; row <= bottom; row++) {
		roaddraw_span(fromColumn, toColumn, row, color);
	}
}

/** ****************************************************************************
 *
 * \brief	Draw a part of a masked picture inside the clip box.
 *
 * \param	pPicture		The picture.
 * \param	pRect			The part and where it goes.
 *
 * \details	Port of FUN_00010fc8 (Amiga 0:0fc8): the part is cut to the
 *			picture and to the clip box, both ends inclusive.
 *
 ******************************************************************************/
void road_amigaBlit(
	const roadpic_Picture * pPicture,
	const roaddraw_Rect *	pRect
) {
	if (!pPicture->image) {
		return;
	}

	int left = exe_readS16(ROAD_AMIGA__CLIP_LEFT);
	int top = exe_readS16(ROAD_AMIGA__CLIP_TOP);

	const int clip[4] = {
		left,
		top,
		exe_readS16(ROAD_AMIGA__CLIP_RIGHT) - left + 1,
		exe_readS16(ROAD_AMIGA__CLIP_BOTTOM) - top + 1,
	};

	plat_selectPage(roaddraw_view);
	plat_drawImagePart(
		pPicture->image,
		pRect->sourceLeft,
		pRect->sourceTop,
		pRect->width,
		pRect->height,
		pRect->left,
		pRect->top,
		clip
	);
}

/** ****************************************************************************
 *
 * \brief	Draw a roadside object.
 *
 * \param	column			Column of its middle.
 * \param	row				Row of its foot; at most the view's last.
 * \param	distance		Index of the row it stands on.
 * \param	object			Shape 0..19.
 *
 * \details	Port of PC_3645_3aeb (Amiga 37:0fa4) and PC_3645_2c0a (Amiga
 *			55:003e): a picture with 11 sizes side by side. Ahead the
 *			sizes start 2 rows farther than in the mirror (57:6c76).
 *			The PC's side has no effect: nothing is mirrored.
 *
 ******************************************************************************/
void road_amigaObject(
	int16_t column,
	int16_t row,
	int16_t distance,
	int16_t object
) {
	int16_t size = road_amigaMirror ? distance : (int16_t)(distance - 2);

	if (object < 0 || object >= ROAD_AMIGA_SHAPE_COUNT) {
		return;
	}

	size = size > ROAD_AMIGA_LAST_SIZE ? ROAD_AMIGA_LAST_SIZE : size;
	size = size < 1 ? 0 : (int16_t)(size - 1);

	const uint8_t * pSize = amiga_data(
		ROAD_AMIGA_SHAPES,
		(uint32_t)(object * ROAD_AMIGA_SHAPE_SIZE + ROAD_AMIGA_SHAPE_SIZES +
				   size * 4),
		4
	);

	if (!pSize) {
		return;
	}

	if (row >= ROAD_AMIGA_ROWS) {
		row = ROAD_AMIGA_ROWS - 1;
	}

	roaddraw_Rect rect = {
		pSize[2],
		pSize[3],
		pSize[0],
		pSize[1],
		(int16_t)(column - (pSize[2] >> 1)),
		(int16_t)(row - pSize[3] + 1),
	};

	road_amigaBlit(&road__amigaSet.shapes[object], &rect);
}

/** ****************************************************************************
 *
 * \brief	Draw a sign.
 *
 * \param	column			Column it is anchored at.
 * \param	row				Row of its foot; its middle for anchor 0.
 * \param	distance		Index of the row it stands on.
 * \param	anchor			1: its right end, 0: its middle, -1: its left.
 * \param	clipLeft		In the mirror.
 * \param	strip			ROADDRAW_STRIP_LOWER, _A or _B.
 *
 * \details	Port of PC_3645_3b79 (Amiga 37:0ff0): 11 sizes at 57:3e48,
 *			3 rows farther ahead than in the mirror.
 *
 ******************************************************************************/
void road_amigaStrip(
	int16_t column,
	int16_t row,
	int16_t distance,
	int16_t anchor,
	bool	clipLeft,
	int16_t strip
) {
	int16_t size = clipLeft ? distance : (int16_t)(distance - 3);

	size = size < 0 ? 0 : size;
	size = size > ROAD_AMIGA_LAST_STRIP ? ROAD_AMIGA_LAST_STRIP : size;

	uint32_t record =
		(uint32_t)(ROAD_AMIGA_STRIPS + size * ROAD_AMIGA_STRIP_SIZE);
	roaddraw_Rect rect;

	rect.sourceLeft = road__amigaWord(ROAD_AMIGA_DATA, record);
	rect.sourceTop = road__amigaWord(ROAD_AMIGA_DATA, record + 2);
	rect.width = road__amigaWord(ROAD_AMIGA_DATA, record + 4);
	rect.height = road__amigaWord(ROAD_AMIGA_DATA, record + 6);
	rect.left = column;

	if (anchor == 1) {
		rect.left = (int16_t)(column - rect.width);
	} else if (anchor == 0) {
		rect.left = (int16_t)(column - (rect.width >> 1));
	}

	int16_t rise = anchor == 0 ? (int16_t)(rect.height >> 1) : rect.height;

	rect.top = (int16_t)(row - rise);

	if (clipLeft) {
		roaddraw_clipRowsLeft(&rect);
	} else {
		roaddraw_clipRows(&rect);
	}

	road__amigaCopy(&road__amigaSet.strips[strip - 1], &rect);
}

/** ****************************************************************************
 *
 * \brief	Rows of the ground picture.
 *
 * \return	The height, which the sky of a race is cut by as well
 *			(PC_3645_2982 reads it from this picture for both).
 *
 ******************************************************************************/
int16_t road_amigaNearHeight(void) {
	return road__amigaSet.ground.height;
}

/** ****************************************************************************
 *
 * \brief	Copy a part of the sky to the view.
 *
 * \param	pRect			The part and where it goes.
 *
 ******************************************************************************/
void road_amigaFar(
	const roaddraw_Rect * pRect
) {
	road__amigaCopy(&road__amigaSet.sky, pRect);
}

/** ****************************************************************************
 *
 * \brief	Copy a part of the ground at the horizon to the view.
 *
 * \param	pRect			The part and where it goes.
 *
 * \details	In a cruise the original has drawn picture 0x52 onto the
 *			ground's surface while loading. The cruise copies the ground
 *			at its left edge, so the port draws that picture on top.
 *
 ******************************************************************************/
void road_amigaNear(
	const roaddraw_Rect * pRect
) {
	const roadpic_Picture * pTown = &road__amigaSet.town;

	road__amigaCopy(&road__amigaSet.ground, pRect);

	if (pTown->image) {
		int16_t rows = (int16_t)(pRect->height - ROAD_AMIGA_TOWN_TOP);

		roaddraw_Rect rect = {
			pTown->width,
			rows < pTown->height ? rows : pTown->height,
			0,
			0,
			(int16_t)(pRect->left + ROAD_AMIGA_TOWN_LEFT),
			(int16_t)(pRect->top + ROAD_AMIGA_TOWN_TOP),
		};

		road__amigaCopy(pTown, &rect);
	}
}

/** ****************************************************************************
 *
 * \brief	Draw the mirror's glass and its horizon.
 *
 * \details	Port of PC_3645_3edb (Amiga 37:1320).
 *
 ******************************************************************************/
void road_amigaMirrorBack(void) {
	const roadpic_Picture * pBack = &road__amigaSet.mirrorBack;

	road_amigaFill(
		ROAD_AMIGA_GLASS_LEFT,
		ROAD_AMIGA_GLASS_RIGHT,
		ROAD_AMIGA_GLASS_TOP,
		ROAD_AMIGA_GLASS_BOTTOM,
		0
	);

	roaddraw_Rect rect = {
		pBack->width,
		ROAD_AMIGA_BACK_ROWS,
		0,
		0,
		ROAD_AMIGA_MIRROR_LEFT,
		(int16_t)(roadstate_behind.road[ROAD_AMIGA_BACK_ROW] -
				  ROAD_AMIGA_BACK_ROWS),
	};

	roaddraw_clipRows(&rect);
	road__amigaCopy(pBack, &rect);
}

/** ****************************************************************************
 *
 * \brief	Draw the mirror's frame and copy it to the side mirror.
 *
 * \details	End of PC_3645_43fd (Amiga 37:17fc): picture 0x2b, then the
 *			left part of the glass to the dashboard, 4 of its 6 planes
 *			(57:0fac = 0; the dashboard has only the lower 16 colors
 *			there).
 *
 ******************************************************************************/
void road_amigaMirrorFrame(void) {
	road__amigaWhole(
		&road__amigaSet.frame,
		ROAD_AMIGA_MIRROR_LEFT,
		ROAD_AMIGA_FRAME_TOP
	);
	plat_blit(
		roaddraw_view,
		ROAD_AMIGA_SIDE_FROM_X,
		ROAD_AMIGA_SIDE_FROM_Y,
		0,
		ROAD_AMIGA_SIDE_LEFT,
		ROAD_AMIGA_SIDE_TOP,
		ROAD_AMIGA_SIDE_WIDTH,
		ROAD_AMIGA_SIDE_HEIGHT
	);
}

/** ****************************************************************************
 *
 * \brief	Draw what the driver sees of the car over the view.
 *
 * \details	FUN_0026200c (the item that swings below the mirror), then
 *			PC_3645_3e3c (Amiga 37:12a6): pictures 0x13 and 0x14 in the
 *			lower corners.
 *
 ******************************************************************************/
void road_amigaOverlays(void) {
	const roadpic_Picture * pLeft = &road__amigaSet.overLeft;
	const roadpic_Picture * pRight = &road__amigaSet.overRight;

	road__amigaSwing();
	road__amigaWhole(pLeft, 0, (int16_t)(ROAD_AMIGA_ROWS - pLeft->height));
	road__amigaWhole(
		pRight,
		(int16_t)(PLAT_WIDTH - pRight->width),
		(int16_t)(ROAD_AMIGA_ROWS - pRight->height)
	);
}

/** ****************************************************************************
 *
 * \brief	Draw the start lights of a race.
 *
 * \details	Port of PC_3645_3dc3 (Amiga 37:1242): the right half of
 *			picture 0x62 until "Go !", then the left one, moving up out
 *			of the view once the player drives (57:6c30).
 *
 ******************************************************************************/
void road_amigaStartLights(void) {
	const roadpic_Picture * pLights = &road__amigaSet.lights;

	int16_t height = exe_readS16(ROADPIC_RACE_START);
	int16_t half = (int16_t)(pLights->width / 2);
	int16_t started = exe_readS16(DRIVE_GO);

	if (height <= 0) {
		return;
	}

	exe_writeU16(ROAD_AMIGA__AUTO_MAY, (uint16_t)started);

	roaddraw_Rect rect = {
		half,
		height,
		started == 0 ? half : 0,
		(int16_t)(ROAD_AMIGA_LIGHTS_ROWS - height),
		ROAD_AMIGA_LIGHTS_LEFT,
		ROAD_AMIGA_LIGHTS_TOP,
	};

	road_amigaBlit(pLights, &rect);
}

/** ****************************************************************************
 *
 * \brief	Empty the view before a frame is drawn.
 *
 * \details	Not in the original, which draws over the old frame. The
 *			platform keeps a list of the pictures on a page; a picture
 *			across the edge of two fills would stay in it for ever.
 *
 ******************************************************************************/
void road_amigaNewView(void) {
	plat_selectPage(roaddraw_view);
	plat_fillRect(
		0,
		ROAD_AMIGA_VIEW_TOP,
		PLAT_WIDTH,
		ROAD_AMIGA_ROWS - ROAD_AMIGA_VIEW_TOP,
		0
	);
}

/** ****************************************************************************
 *
 * \brief	Show the view.
 *
 * \details	Port of FUN_000c03a2 (Amiga 11:03a2), which swaps the two
 *			surfaces of the view. The port draws on one page and copies
 *			it: both hold a complete frame.
 *
 ******************************************************************************/
void road_amigaShow(void) {
	plat_blit(roaddraw_view, 0, 0, 0, 0, 0, PLAT_WIDTH, ROAD_AMIGA_ROWS);
}

/** ****************************************************************************
 *
 * \brief	Read a signed word of a hunk.
 *
 * \param	hunk			The hunk.
 * \param	offset			Byte offset in it.
 *
 * \return	The word.
 *
 ******************************************************************************/
static int16_t road__amigaWord(
	int		 hunk,
	uint32_t offset
) {
	return (int16_t)amiga_readU16(hunk, offset);
}

/** ****************************************************************************
 *
 * \brief	Load a picture of the road.
 *
 * \param	pPicture		Output.
 * \param	picture			Picture number.
 * \param	masked			Color 0 is see-through.
 *
 ******************************************************************************/
static void road__amigaTake(
	roadpic_Picture * pPicture,
	int				  picture,
	bool			  masked
) {
	const lib_Resource * pResource = lib_get(lib_indexFromAmigaId(picture));

	memset(pPicture, 0, sizeof *pPicture);
	pPicture->gameId = (int16_t)picture;

	if (pResource) {
		pPicture->width = (int16_t)pResource->width;
		pPicture->height = (int16_t)pResource->height;
		pPicture->image = road_amigaImage(picture, masked);
	}
}

/** ****************************************************************************
 *
 * \brief	Free a picture of the road.
 *
 * \param	pPicture		The picture; cleared.
 *
 ******************************************************************************/
static void road__amigaDrop(
	roadpic_Picture * pPicture
) {
	if (pPicture->image) {
		plat_imageDestroy(pPicture->image);
	}

	memset(pPicture, 0, sizeof *pPicture);
}

/** ****************************************************************************
 *
 * \brief	Copy a part of a picture to the view, color 0 included.
 *
 * \param	pPicture		The picture.
 * \param	pRect			The part and where it goes.
 *
 * \details	Port of BlitPicture (Amiga 3:016e) to a view surface, which
 *			is 320 * 100 pixels; the clip box has no effect.
 *
 ******************************************************************************/
static void road__amigaCopy(
	const roadpic_Picture * pPicture,
	const roaddraw_Rect *	pRect
) {
	static const int surface[4] = { 0, 0, PLAT_WIDTH, ROAD_AMIGA_ROWS };

	if (!pPicture->image) {
		return;
	}

	plat_selectPage(roaddraw_view);
	plat_drawImagePart(
		pPicture->image,
		pRect->sourceLeft,
		pRect->sourceTop,
		pRect->width,
		pRect->height,
		pRect->left,
		pRect->top,
		surface
	);
}

/** ****************************************************************************
 *
 * \brief	Draw a whole masked picture inside the clip box.
 *
 * \param	pPicture		The picture.
 * \param	left			First column.
 * \param	top				First row.
 *
 ******************************************************************************/
static void road__amigaWhole(
	const roadpic_Picture * pPicture,
	int16_t					left,
	int16_t					top
) {
	roaddraw_Rect rect = {
		pPicture->width, pPicture->height, 0, 0, left, top
	};

	road_amigaBlit(pPicture, &rect);
}

/** ****************************************************************************
 *
 * \brief	Move and draw the item that swings below the mirror.
 *
 * \details	Port of FUN_0026200c, FUN_00261f6a and FUN_00261fa0 (Amiga
 *			37:200c, 37:1f6a, 37:1fa0). It rests while the car stands,
 *			swings one position a frame between -2 and 2 while driving
 *			and only to 1 (or -1) when steered right (or left).
 *
 ******************************************************************************/
static void road__amigaSwing(void) {
	int16_t speed = exe_readS16(DRIVING_PLAYER + DRIVING_SPEED);
	int16_t steering = exe_readS16(DRIVING_PLAYER + DRIVING_STEERING);

	if (speed > 0 || road__amigaSwingAt != 0) {
		int16_t lowest = steering < 0 ? -1 : -ROAD_AMIGA_SWING_REACH;
		int16_t highest = steering > 0 ? 1 : ROAD_AMIGA_SWING_REACH;

		if (road__amigaSwingAt <= lowest) {
			road__amigaSwingStep = 1;
		} else if (road__amigaSwingAt >= highest) {
			road__amigaSwingStep = -1;
		}

		road__amigaSwingAt =
			(int16_t)(road__amigaSwingAt + road__amigaSwingStep);
	}

	int		 item = road__amigaSwingAt + ROAD_AMIGA_SWING_REACH;
	uint32_t offset = (uint32_t)(ROAD_AMIGA_SWING_LEFT + item * 2);

	road__amigaWhole(
		&road__amigaSet.swinging[item],
		(int16_t)(ROAD_AMIGA_SWING_RIGHT -
				  road__amigaWord(ROAD_AMIGA_DATA, offset)),
		ROAD_AMIGA_SWING_TOP
	);
}
