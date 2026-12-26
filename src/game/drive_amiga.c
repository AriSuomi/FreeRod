/** ****************************************************************************
 *
 * \file	drive_amiga.c
 *
 * \brief	Amiga mode: drive the car behind the dashboard.
 *
 * \details	Port of hunk 42 (the drive and its steps), hunk 34 (the
 *			dashboard with the steering wheel and the gear knob) and the
 *			gauges of hunk 29. The original shows two bitmaps, the road
 *			in rows 0..99 with 16 colors and the dashboard below it with
 *			64, and its copper list changes six colors from row 117 on.
 *			The port draws both on page 0 and splits the palette
 *			(plat_setSplit). The player's car moves as on the PC
 *			(drive_moveCar in drive.c). The engine sounds in a race, and
 *			on a cruise while the music is off. Mixed mode shows and
 *			sounds all this too, but its steps are the PC's (drive_step),
 *			whose timer moves the car.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/drive.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "game/amiga.h"
#include "game/effects.h"
#include "game/driving.h"
#include "game/exe.h"
#include "game/globals.h"
#include "game/input.h"
#include "game/lib.h"
#include "game/music.h"
#include "game/race.h"
#include "game/random.h"
#include "game/road.h"
#include "game/road_amiga.h"
#include "game/roaddraw.h"
#include "game/roadstate.h"
#include "game/screen.h"
#include "game/state.h"
#include "game/video.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define DRIVE_AMIGA_DATA	 57	 /**< The data hunk. */
#define DRIVE_AMIGA_PICTURES 35	 /**< Hunk with picture numbers. */
#define DRIVE_AMIGA_NEEDLES	 30	 /**< Hunk with places of needles. */
#define DRIVE_AMIGA_VIEW	 1	 /**< Page the road is drawn on. */
#define DRIVE_AMIGA_GAUGES	 9	 /**< Page: dashboard under the needles. */
#define DRIVE_AMIGA_UNDER	 10	 /**< Page: wheel under its mark. */
#define DRIVE_AMIGA_STATUS	 191 /**< Screen row of the status text. */
#define DRIVE_AMIGA_TOP		 100 /**< Screen row of the dashboard. */
#define DRIVE_AMIGA_ROWS	 90	 /**< Rows above its status line. */

/*
 * Pictures and tables.
 */
#define DRIVE_AMIGA_WINDSHIELD 0x15	  /**< Picture: around the road. */
#define DRIVE_AMIGA_DASHBOARD  0x0c	  /**< Picture. */
#define DRIVE_AMIGA_HAND	   0x48	  /**< Picture: hand on the knob. */
#define DRIVE_AMIGA_PIECES	   0x62	  /**< 35: 7 rows of 4 words, -1 none. */
#define DRIVE_AMIGA_HAND_ROW   0x9a	  /**< 35: 3 words, row 7. */
#define DRIVE_AMIGA_CLOCKS	   0xa0	  /**< 35: 4 words, clock pictures. */
#define DRIVE_AMIGA_GATES	   0x3d2c /**< 57: gate and knob, 3 pairs. */
#define DRIVE_AMIGA_PLACES	   0x3d38 /**< 57: 9 places of the knob. */
#define DRIVE_AMIGA_AUTOMATIC  0x3d5c /**< 57: 3 places of the lever. */
#define DRIVE_AMIGA_SPLIT	   0x31c2 /**< 57: 6 pairs color, 0x0RGB. */
#define DRIVE_AMIGA_MARK_ROWS  0x14c  /**< 30: row by |position|, words. */
#define DRIVE_AMIGA_STEPS	   0x4100 /**< 57: revs a step adds, by gear. */
#define DRIVE_AMIGA_REVS	   0x410a /**< 57: revs per mph, by gear. */
#define DRIVE_AMIGA_RIM_LEFT   0x48	  /**< Left part of the rim, column. */
#define DRIVE_AMIGA_RIM_TOP	   0x2c	  /**< Its row on the dashboard. */
#define DRIVE_AMIGA_TITLE	   0x15ec /**< 57: pointer, title of a race. */
#define DRIVE_AMIGA_GEARS	   0x0072 /**< 57: 7 pointers, 0..4, N, D. */
#define DRIVE_AMIGA_READY	   0x4114 /**< 57: "Get ready !". */
#define DRIVE_AMIGA_GO		   0x4120 /**< 57: "Go !". */
#define DRIVE_AMIGA_BLANK	   0x4126 /**< 57: 4 spaces. */
#define DRIVE_AMIGA_CRUISE	   0x412c /**< 57: "Cruising in town...". */

/*
 * The palette below the split.
 */
#define DRIVE_AMIGA_SPLIT_ROW	 117 /**< First screen row. */
#define DRIVE_AMIGA_SPLIT_COLORS 6

/*
 * Places on the dashboard.
 */
#define DRIVE_AMIGA_CLOCK_LEFT 0x78
#define DRIVE_AMIGA_CLOCK_TOP  0xf
#define DRIVE_AMIGA_GATE_LEFT  0x110
#define DRIVE_AMIGA_GATE_TOP   0x2c
#define DRIVE_AMIGA_KNOB_DOWN  5	/**< Rows the knob is lower. */
#define DRIVE_AMIGA_KNOB_MASK  0xf	/**< Planes the knob's mask is made of. */
#define DRIVE_AMIGA_HAND_LEFT  20	/**< Columns the hand starts left. */
#define DRIVE_AMIGA_HAND_UP	   10	/**< Rows the hand starts above. */
#define DRIVE_AMIGA_SPEED_LEFT 0xc4 /**< Column of the speed needle. */
#define DRIVE_AMIGA_REVS_LEFT  0x91 /**< Column of the revs needle. */
#define DRIVE_AMIGA_NEEDLE_TOP 0x1c /**< Row of both. */
#define DRIVE_AMIGA_MARK_LEFT  0xa9 /**< Column of the mark, straight. */
#define DRIVE_AMIGA_MARK_SIZE  4

#define DRIVE_AMIGA_LAST_SPEED 0x82	  /**< Last position of a needle. */
#define DRIVE_AMIGA_REVS_STEP  0x2b	  /**< Revs a position. */
#define DRIVE_AMIGA_HIGH_REVS  0x157c /**< The engine sounds higher. */
#define DRIVE_AMIGA_NEEDLE_PEN 1
#define DRIVE_AMIGA_MARK_PEN   15
#define DRIVE_AMIGA_NO_MARK	   100	/**< 57:6994 before the first wheel. */
#define DRIVE_AMIGA_MOST	   0x18 /**< Most the wheel turns. */

/*
 * States of the gear knob (57:3d28).
 */
#define DRIVE_AMIGA_KNOB_REST	0	 /**< Nothing moves. */
#define DRIVE_AMIGA_KNOB_START	1	 /**< The hand leaves the wheel. */
#define DRIVE_AMIGA_KNOB_BARE	2	 /**< The knob without the hand. */
#define DRIVE_AMIGA_KNOB_MOVE	3	 /**< The hand moves the knob. */
#define DRIVE_AMIGA_KNOB_THERE	100	 /**< The hand lets go. */
#define DRIVE_AMIGA_KNOB_CLEAR	0x65 /**< The gate is covered. */
#define DRIVE_AMIGA_KNOB_RETURN 0x66 /**< The hand is on the wheel. */

/*
 * Shared state, by DS offset of the PC.
 */
#define DRIVE_AMIGA__CRUISE_STEP 0x6c82 /**< 57:9994: s16. */
#define DRIVE_AMIGA__PLACE		 0x7d30 /**< 57:996c: s16, player's tile. */
#define DRIVE_AMIGA__WHEEL		 0x82c2 /**< 57:6994: s16, wheel shown. */
#define DRIVE_AMIGA__AUTO_MAY	 0x8228 /**< 57:698e: s16. */
#define DRIVE_AMIGA__FLAGS \
	(DRIVING_PLAYER + DRIVING_FLAGS) /**< 57:cbc6: u16. */
#define DRIVE_AMIGA__RIVAL_FLAGS \
	(DRIVING_OPPONENT + DRIVING_FLAGS) /**< 57:cc8e: u16. */

#define DRIVE_AMIGA_READY_BLANKS 0x6e	/**< "Get ready !" lasts so long. */
#define DRIVE_AMIGA_READY_RANGE	 0x67	/**< Random blanks added to it. */
#define DRIVE_AMIGA_CRUISE_TOP	 0x125c /**< Most revs of a cruise. */
#define DRIVE_AMIGA_CRUISE_SHIFT 0x1194 /**< A cruise shifts up above. */
#define DRIVE_AMIGA_JUMPED		 0x81	/**< Flags: moved before "Go !". */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/** Pieces of picture row 0..7 of the steering wheel. */
typedef enum drive__amiga_piece_tag {
	DRIVE_AMIGA_UPPER_LEFT = 0, /**< At 0x48, 0x14. */
	DRIVE_AMIGA_UPPER_RIGHT,	/**< At 0xd8, 0x14. */
	DRIVE_AMIGA_FAR_LEFT,		/**< At 0x18, 0x2c. */
	DRIVE_AMIGA_LEFT,			/**< At 0x48, 0x2c. */
	DRIVE_AMIGA_MIDDLE,			/**< At 0x78, 0x2c. */
	DRIVE_AMIGA_RIGHT,			/**< At 0xd8, 0x2c. */
	DRIVE_AMIGA_FAR_RIGHT,		/**< At 0x110, 0x2c. */
	DRIVE_AMIGA_ONE_HAND		/**< RIGHT while the other hand shifts. */
} drive__AmigaPiece;

/** A needle: FUN_1f38_0137 or FUN_1f38_02ae. */
typedef struct drive__amiga_needle_tag {
	int16_t fromLeft; /**< One end. */
	int16_t fromTop;
	int16_t toLeft; /**< The other end. */
	int16_t toTop;
	int16_t left; /**< The rectangle kept under it. */
	int16_t top;
	int16_t width;
	int16_t height;
} drive__AmigaNeedle;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static int16_t drive__amigaPlayer(
	int offset
);

static void drive__amigaSetPlayer(
	int		offset,
	int16_t value
);

static int16_t drive__amigaWord(
	int		 hunk,
	uint32_t offset
);

static const char * drive__amigaPointed(
	uint32_t offset
);

static void drive__amigaPicture(
	int	 picture,
	int	 page,
	int	 left,
	int	 top,
	bool masked
);

static void drive__amigaEngine(
	int16_t revs,
	bool	racing
);

static void drive__amigaSetUp(void);

static void drive__amigaShow(void);

static void drive__amigaSplit(void);

static void drive__amigaText(
	uint32_t offset
);

static void drive__amigaPiece(
	drive__AmigaPiece piece,
	int				  column
);

static void drive__amigaLetGo(void);

static int16_t drive__amigaWheel(
	int16_t position,
	int16_t shown
);

static void drive__amigaMark(
	int16_t position,
	int16_t shown
);

static void drive__amigaGate(void);

static void drive__amigaKnob(void);

static void drive__amigaHand(void);

static bool drive__amigaAimKnob(
	int16_t gear,
	int16_t shown
);

static int16_t drive__amigaShift(
	int16_t wheel,
	int16_t shown
);

static void drive__amigaNeedleAt(
	int16_t				 value,
	bool				 revs,
	drive__AmigaNeedle * pNeedle
);

static int16_t drive__amigaMoveNeedle(
	int16_t value,
	int16_t shown,
	bool	revs,
	bool	first
);

static bool drive__amigaMoved(
	int16_t value,
	int16_t shown
);

static int16_t drive__amigaStep(void);

static int16_t drive__amigaCruise(void);

static int16_t drive__amigaRace(void);

static bool drive__amigaOver(void);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/** 57:3d68: clock picture of the next drive with an automatic. */
static int16_t drive__amigaClock;

/** 57:3d28: what the gear knob does. */
static int16_t drive__amigaKnobState;

/** 57:6ae6: gear the knob moves to. */
static int16_t drive__amigaKnobGear;

/** 57:6ae8, 6aea, 6aec: word index of its place, of the last one, step. */
static int16_t drive__amigaKnobAt;
static int16_t drive__amigaKnobEnd;
static int16_t drive__amigaKnobStep;

/** 57:6aee: offset of the places in hunk 57. */
static uint32_t drive__amigaKnobPlaces;

/** 57:6a1e, 6a22: pictures of the gate and of its knob. */
static int16_t drive__amigaGatePicture;
static int16_t drive__amigaKnobPicture;

/** 57:9996: frame at which "Go !" shows. */
static uint32_t drive__amigaStartAt;

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Drive in Amiga mode: cruise to a place or race.
 *
 * \return	What the last step returned (not 0).
 *
 * \details	Port of HUNK_42 (PC_1000_8e2d, Amiga 42:0000) and
 *			PC_1f38_7b22 (Amiga 34:0a5e). The paint of the car becomes
 *			colors 6 and 7, in a race the opponent's colors 8 and 9.
 *			After the set-up (drive__amigaSetUp) every pass makes a frame
 *			of the road and a step, then the gear knob, the needles and
 *			the wheel follow. At the end the picture fades out, but for
 *			the split's colors, and the hands leave the wheel. The scene
 *			stays: the results of a race show in front of it. The engine
 *			sounds on until the results (race_amigaResult) or the end of
 *			a cruise (game_amigaDrive).
 *
 *			The Amiga's flag for a new gear stays set until the knob is
 *			there. The PC's is cleared after a frame (drive__drawGear),
 *			as is the one of mixed mode, because the pull of a gear is
 *			chosen by it (drive__pickRange).
 *
 ******************************************************************************/
int16_t drive_amigaRun(void) {
	uint16_t car = exe_readU16(STATE_CAR);
	bool	 automatic = exe_readS16(DRIVE_AUTOMATIC) != 0;
	int16_t	 result;

	exe_writeU16(DRIVE_GO, 0);
	exe_writeU16(DRIVE_AMIGA__AUTO_MAY, 0);
	video_amigaPaintColors6And7(
		(int8_t)*exe_data((uint16_t)(car + STATE_CAR_PAINT))
	);

	if (*exe_data(DRIVE_RACING) != 0) {
		video_amigaPaintColors8And9(video_amigaPaint);
	}

	plat_setCursor(0, 0, 0, 0, 0);
	video_amigaFadeToBlack();
	drive__amigaSetUp();

	int16_t shownGear = drive__amigaPlayer(DRIVING_GEAR);
	int16_t shownSpeed = drive__amigaPlayer(DRIVING_SPEED);
	int16_t shownRevs = drive__amigaPlayer(DRIVING_REVS);

	drive__amigaShow();
	input_amigaBeginDriving();

	bool racing = *exe_data(DRIVE_RACING) != 0;
	bool engine = false;

	if (racing) {
		music_amigaAllow(false);
	}

	/* On a cruise the music plays on. */
	if (racing || !music_amigaOn()) {
		music_amigaStop();
		effects_amigaEngine(true);
		drive__amigaEngine(shownRevs, false);
	}

	for (;;) {
		roadstate_frame();
		result = drive__amigaStep();

		if (result != 0) {
			break;
		}

		int16_t wheel = drive__amigaPlayer(DRIVING_WHEEL);
		int16_t speed = drive__amigaPlayer(DRIVING_SPEED);
		int16_t revs = drive__amigaPlayer(DRIVING_REVS);
		bool	shifted = drive__amigaPlayer(DRIVING_GEAR_CHANGED) != 0;

		if (!amiga_rules()) {
			drive__amigaSetPlayer(DRIVING_GEAR_CHANGED, 0);
		}

		if (drive__amigaKnobState != DRIVE_AMIGA_KNOB_REST || shifted) {
			if (drive__amigaKnobState == DRIVE_AMIGA_KNOB_REST) {
				drive__amigaKnobState = DRIVE_AMIGA_KNOB_START;
			}

			shownGear = drive__amigaShift(wheel, shownGear);
		}

		if (drive__amigaMoved(speed, shownSpeed)) {
			shownSpeed =
				drive__amigaMoveNeedle(speed, shownSpeed, false, false);
		}

		if (!automatic && drive__amigaMoved(revs, shownRevs)) {
			shownRevs = drive__amigaMoveNeedle(revs, shownRevs, true, false);
		}

		if (racing) {
			drive__amigaEngine(revs, true);
		} else if (!music_amigaOn()) {
			/* 57:698c: a cruise starts the engine again. */
			if (!engine) {
				effects_amigaEngine(true);
				engine = true;
			}

			drive__amigaEngine(revs, false);
		}

		if (wheel != exe_readS16(DRIVE_AMIGA__WHEEL)) {
			wheel =
				drive__amigaWheel(wheel, exe_readS16(DRIVE_AMIGA__WHEEL));
			exe_writeU16(DRIVE_AMIGA__WHEEL, (uint16_t)wheel);
		}
	}

	if (!amiga_rules()) {
		driving_end();
	}

	effects_amigaSiren(false);
	music_amigaAllow(true);
	input_amigaEndDriving();
	video_amigaFadeToBlack();
	drive__amigaLetGo();
	plat_setSplit(PLAT_HEIGHT);
	road_amigaUnload();

	return result;
}

/** ****************************************************************************
 *
 * \brief	Set the sound of the engine for its revs.
 *
 * \param	revs			Revs a minute.
 * \param	racing			Whether high revs sound higher, as in a race.
 *
 * \details	Part of PC_1f38_7b22 (Amiga 34:0a5e).
 *
 ******************************************************************************/
static void drive__amigaEngine(
	int16_t revs,
	bool	racing
) {
	if (racing && revs >= DRIVE_AMIGA_HIGH_REVS) {
		effects_amigaEngineSet(180 - revs / 32, (revs + 19) / 256);
	} else {
		effects_amigaEngineSet(240 - revs / 32, (revs + 14) / 256);
	}
}

/** ****************************************************************************
 *
 * \brief	Show the gear in the status line of a race.
 *
 * \param	index			0..4 gear, 5 "N", 6 "D".
 *
 * \details	Port of PC_1f38_22e9 (Amiga 2:0792), the partner of
 *			ui_statusGear. ShowStatus(57:155a) clears the line from the
 *			first multiple of 8 after the title on, so a message there
 *			goes too.
 *
 ******************************************************************************/
void drive_amigaShowGear(
	int16_t index
) {
	const char * pTitle = drive__amigaPointed(DRIVE_AMIGA_TITLE);
	int			 left = (screen_amigaText(-1, 0, pTitle, 0) + 7) & ~7;

	plat_selectPage(0);
	plat_fillRect(
		left,
		DRIVE_AMIGA_STATUS,
		PLAT_WIDTH - left,
		8,
		video_amigaStatusColors[1]
	);
	screen_amigaText(
		left,
		DRIVE_AMIGA_STATUS,
		drive__amigaPointed(DRIVE_AMIGA_GEARS + 4 * (uint32_t)index),
		video_amigaStatusColors[0]
	);
}

/** ****************************************************************************
 *
 * \brief	Read a word of the player's driving record.
 *
 * \param	offset			Offset of the word (DRIVING_...).
 *
 * \return	The word.
 *
 ******************************************************************************/
static int16_t drive__amigaPlayer(
	int offset
) {
	return exe_readS16((uint16_t)(DRIVING_PLAYER + offset));
}

/** ****************************************************************************
 *
 * \brief	Write a word of the player's driving record.
 *
 * \param	offset			Offset of the word (DRIVING_...).
 * \param	value			The word.
 *
 ******************************************************************************/
static void drive__amigaSetPlayer(
	int		offset,
	int16_t value
) {
	exe_writeU16((uint16_t)(DRIVING_PLAYER + offset), (uint16_t)value);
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
static int16_t drive__amigaWord(
	int		 hunk,
	uint32_t offset
) {
	return (int16_t)amiga_readU16(hunk, offset);
}

/** ****************************************************************************
 *
 * \brief	The text a pointer of the data hunk leads to.
 *
 * \param	offset			Offset of the pointer in hunk 57.
 *
 * \return	The text, "" if there is none.
 *
 ******************************************************************************/
static const char * drive__amigaPointed(
	uint32_t offset
) {
	uint32_t	 address = amiga_readU32(DRIVE_AMIGA_DATA, offset);
	const char * pText = (const char *)amiga_data(
		(int)(address >> 16) - 1, address & 0xffff, 1
	);

	return pText ? pText : "";
}

/** ****************************************************************************
 *
 * \brief	Draw a picture above the status line.
 *
 * \param	picture			Picture number.
 * \param	page			Page drawn on.
 * \param	left			First column.
 * \param	top				First screen row.
 * \param	masked			Color 0 is see-through.
 *
 ******************************************************************************/
static void drive__amigaPicture(
	int	 picture,
	int	 page,
	int	 left,
	int	 top,
	bool masked
) {
	static const int clip[4] = {
		0, 0, PLAT_WIDTH, DRIVE_AMIGA_TOP + DRIVE_AMIGA_ROWS
	};
	const lib_Resource * pResource = lib_get(lib_indexFromAmigaId(picture));
	plat_ImageHandle	 image = road_amigaImage(picture, masked);

	if (!pResource || !image) {
		return;
	}

	plat_selectPage(page);
	plat_drawImagePart(
		image, 0, 0, pResource->width, pResource->height, left, top, clip
	);
	plat_selectPage(0);
	plat_imageDestroy(image);
}

/** ****************************************************************************
 *
 * \brief	Draw the dashboard and load the road.
 *
 * \details	Part of PC_1f38_7b22 (Amiga 34:0a5e) up to the first picture
 *			of the drive. The top of the windshield (picture 0x15) stays
 *			in both surfaces of the view, whose road starts at row 0x12.
 *			With an automatic one of four clocks takes the tachometer's
 *			place, the next one each drive. The gate's pictures are
 *			chosen by PC_1f38_12f7 (34:04c0), which also clears the
 *			record's +0x1a. Everything is drawn while the palette is
 *			black. Hook: **looks** for all pictures.
 *
 ******************************************************************************/
static void drive__amigaSetUp(void) {
	int16_t shifting = drive__amigaPlayer(DRIVING_SHIFTING);
	int		gate = 0;

	roaddraw_view = DRIVE_AMIGA_VIEW;
	plat_selectPage(0);
	plat_fillRect(0, 0, PLAT_WIDTH, PLAT_HEIGHT, 0);
	drive__amigaPicture(
		DRIVE_AMIGA_WINDSHIELD, DRIVE_AMIGA_VIEW, 0, 0, false
	);
	drive__amigaPicture(
		DRIVE_AMIGA_DASHBOARD, 0, 0, DRIVE_AMIGA_TOP, false
	);

	if (exe_readS16(DRIVE_AUTOMATIC) != 0) {
		uint32_t clock =
			(uint32_t)(DRIVE_AMIGA_CLOCKS + drive__amigaClock * 2);

		drive__amigaPicture(
			drive__amigaWord(DRIVE_AMIGA_PICTURES, clock),
			0,
			DRIVE_AMIGA_CLOCK_LEFT,
			DRIVE_AMIGA_TOP + DRIVE_AMIGA_CLOCK_TOP,
			false
		);
		drive__amigaClock = (int16_t)((drive__amigaClock + 1) & 3);
	}

	road_amigaLoad();

	if (shifting == 0) {
		gate = drive__amigaPlayer(DRIVING_GEARS) - 2;
	}

	uint32_t pictures = (uint32_t)(DRIVE_AMIGA_GATES + gate * 4);

	drive__amigaGatePicture = drive__amigaWord(DRIVE_AMIGA_DATA, pictures);
	drive__amigaKnobPicture =
		drive__amigaWord(DRIVE_AMIGA_DATA, pictures + 2);
	drive__amigaKnobState = DRIVE_AMIGA_KNOB_REST;
	drive__amigaKnobGear = 0;
	drive__amigaSetPlayer(DRIVING_GEAR_CHANGED, 0);

	int16_t speed = drive__amigaPlayer(DRIVING_SPEED);
	int16_t revs = drive__amigaPlayer(DRIVING_REVS);

	(void)drive__amigaMoveNeedle(speed, speed, false, true);

	if (exe_readS16(DRIVE_AUTOMATIC) == 0) {
		(void)drive__amigaMoveNeedle(revs, revs, true, true);
	}

	roadstate_start();
	plat_blit(
		0,
		0,
		DRIVE_AMIGA_TOP,
		DRIVE_AMIGA_UNDER,
		0,
		DRIVE_AMIGA_TOP,
		PLAT_WIDTH,
		DRIVE_AMIGA_ROWS
	);
	(void)drive__amigaWheel(0, DRIVE_AMIGA_NO_MARK);
	exe_writeU16(DRIVE_AMIGA__WHEEL, 0);
}

/** ****************************************************************************
 *
 * \brief	Show the road and the dashboard.
 *
 * \details	Port of PC_1f38_0dbd (Amiga 8:08fc) for mode 4: the bitplanes
 *			on (so the split's colors show at once), the status line, in
 *			a race with its title, and the fade in to palette 1.
 *
 ******************************************************************************/
static void drive__amigaShow(void) {
	drive__amigaSplit();
	video_amigaSetStatusColors(1);
	screen_amigaInitStatus();

	if (*exe_data(DRIVE_RACING) != 0) {
		screen_amigaText(
			0,
			DRIVE_AMIGA_STATUS,
			drive__amigaPointed(DRIVE_AMIGA_TITLE),
			video_amigaStatusColors[0]
		);
	}

	video_amigaFadeIn(1);
}

/** ****************************************************************************
 *
 * \brief	Split the palette as the copper list does.
 *
 * \details	The end of FUN_000c01a2 (Amiga 11:01a2): from screen row 117
 *			on six colors come from 57:31c2. They are written into the
 *			copper list, so fades do not change them there. Hook:
 *			**looks**.
 *
 ******************************************************************************/
static void drive__amigaSplit(void) {
	plat_setSplit(DRIVE_AMIGA_SPLIT_ROW);

	for (int entry = 0; entry < DRIVE_AMIGA_SPLIT_COLORS; entry++) {
		uint32_t offset = (uint32_t)(DRIVE_AMIGA_SPLIT + entry * 4);
		uint16_t index = amiga_readU16(DRIVE_AMIGA_DATA, offset);
		uint16_t color = amiga_readU16(DRIVE_AMIGA_DATA, offset + 2);

		video_amigaSetSplitColor((int16_t)index, color);
	}
}

/** ****************************************************************************
 *
 * \brief	Show a text on the status line.
 *
 * \param	offset			Offset of the text in hunk 57.
 *
 ******************************************************************************/
static void drive__amigaText(
	uint32_t offset
) {
	drive_amigaStatus((const char *)amiga_data(DRIVE_AMIGA_DATA, offset, 1));
}

/** ****************************************************************************
 *
 * \brief	Show a text of a drive on the status line.
 *
 * \param	pText			The text.
 *
 ******************************************************************************/
void drive_amigaStatus(
	const char * pText
) {
	plat_selectPage(0);
	screen_amigaShowStatus(pText);
}

/** ****************************************************************************
 *
 * \brief	Draw a piece of the steering wheel.
 *
 * \param	piece			Row of the picture table.
 * \param	column			Column of the picture table.
 *
 * \details	Port of FUN_002300ca (Amiga 34:00ca) and of the table HUNK_34
 *			loads. Each row of pictures has one place.
 *
 ******************************************************************************/
static void drive__amigaPiece(
	drive__AmigaPiece piece,
	int				  column
) {
	static const int16_t places[][2] = {
		{ 0x48,	0x14 },
		{ 0xd8,	0x14 },
		{ 0x18,	0x2c },
		{ 0x48,	0x2c },
		{ 0x78,	0x2c },
		{ 0xd8,	0x2c },
		{ 0x110, 0x2c },
		{ 0xd8,	0x2c },
	};
	uint32_t offset = piece == DRIVE_AMIGA_ONE_HAND
		? DRIVE_AMIGA_HAND_ROW
		: (uint32_t)(DRIVE_AMIGA_PIECES + (int)piece * 8);
	int16_t	 picture = drive__amigaWord(
		 DRIVE_AMIGA_PICTURES, offset + (uint32_t)column * 2
	 );

	if (picture >= 0) {
		drive__amigaPicture(
			picture,
			0,
			places[piece][0],
			DRIVE_AMIGA_TOP + places[piece][1],
			false
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Draw the straight steering wheel without hands.
 *
 * \details	Port of FUN_00230160 (Amiga 34:0160). Column 2 of the hand's
 *			row is the left part of the rim.
 *
 ******************************************************************************/
static void drive__amigaLetGo(void) {
	drive__amigaPiece(DRIVE_AMIGA_UPPER_LEFT, 0);
	drive__amigaPiece(DRIVE_AMIGA_UPPER_RIGHT, 0);
	drive__amigaPiece(DRIVE_AMIGA_FAR_LEFT, 0);
	drive__amigaPicture(
		drive__amigaWord(DRIVE_AMIGA_PICTURES, DRIVE_AMIGA_HAND_ROW + 4),
		0,
		DRIVE_AMIGA_RIM_LEFT,
		DRIVE_AMIGA_TOP + DRIVE_AMIGA_RIM_TOP,
		false
	);
	drive__amigaPiece(DRIVE_AMIGA_MIDDLE, 2);
	drive__amigaPiece(DRIVE_AMIGA_ONE_HAND, 1);
	drive__amigaPiece(DRIVE_AMIGA_FAR_RIGHT, 0);
}

/** ****************************************************************************
 *
 * \brief	Turn the steering wheel.
 *
 * \param	position		Where to, -24..24.
 * \param	shown			Position shown, DRIVE_AMIGA_NO_MARK at first.
 *
 * \return	The position shown now: 0 on the way to the other side.
 *
 * \details	Port of PC_1f38_1130 (Amiga 34:01f8). The wheel has three
 *			pictures (left, straight, right) made of pieces; while the
 *			right hand shifts, its pieces show one without it.
 *
 ******************************************************************************/
static int16_t drive__amigaWheel(
	int16_t position,
	int16_t shown
) {
	bool both = drive__amigaKnobState == DRIVE_AMIGA_KNOB_REST;

	if (shown == 0 && position < 0) {
		if (both) {
			drive__amigaPiece(DRIVE_AMIGA_UPPER_RIGHT, 1);
		}

		drive__amigaPiece(DRIVE_AMIGA_LEFT, 0);
		drive__amigaPiece(DRIVE_AMIGA_MIDDLE, 1);

		if (both) {
			drive__amigaPiece(DRIVE_AMIGA_RIGHT, 1);
			drive__amigaPiece(DRIVE_AMIGA_FAR_RIGHT, 1);
		} else {
			drive__amigaPiece(DRIVE_AMIGA_ONE_HAND, 0);
		}
	} else if (shown == 0 && position > 0) {
		drive__amigaPiece(DRIVE_AMIGA_UPPER_LEFT, 3);
		drive__amigaPiece(DRIVE_AMIGA_FAR_LEFT, 3);
		drive__amigaPiece(DRIVE_AMIGA_LEFT, 3);
		drive__amigaPiece(DRIVE_AMIGA_MIDDLE, 3);
		drive__amigaPiece(DRIVE_AMIGA_RIGHT, 0);
	} else if (shown < 0 && position >= 0) {
		position = 0;
		drive__amigaPiece(DRIVE_AMIGA_UPPER_RIGHT, 0);
		drive__amigaPiece(DRIVE_AMIGA_LEFT, 2);
		drive__amigaPiece(DRIVE_AMIGA_MIDDLE, 2);

		if (both) {
			drive__amigaPiece(DRIVE_AMIGA_RIGHT, 2);
			drive__amigaPiece(DRIVE_AMIGA_FAR_RIGHT, 0);
		} else {
			drive__amigaPiece(DRIVE_AMIGA_ONE_HAND, 1);
		}
	} else if (shown > 0 && position < 1) {
		position = 0;
		drive__amigaPiece(DRIVE_AMIGA_UPPER_LEFT, 0);
		drive__amigaPiece(DRIVE_AMIGA_FAR_LEFT, 0);
		drive__amigaPiece(DRIVE_AMIGA_LEFT, 2);
		drive__amigaPiece(DRIVE_AMIGA_MIDDLE, 2);

		if (both) {
			drive__amigaPiece(DRIVE_AMIGA_RIGHT, 2);
		} else {
			drive__amigaPiece(DRIVE_AMIGA_ONE_HAND, 1);
		}
	}

	drive__amigaMark(position, shown);

	return position;
}

/** ****************************************************************************
 *
 * \brief	Move the mark on the rim of the steering wheel.
 *
 * \param	position		Where to, -24..24.
 * \param	shown			Position shown; one beyond 24 counts as 0.
 *
 * \details	Port of FUN_001e0956 (Amiga 29:0956). What was under the
 *			mark (4 * 4 pixels) is put back; then the pixels at the new
 *			place are kept and the mark is drawn with four lines.
 *
 ******************************************************************************/
static void drive__amigaMark(
	int16_t position,
	int16_t shown
) {
	int16_t reach = (int16_t)(shown < 0 ? -shown : shown);

	if (reach > DRIVE_AMIGA_MOST) {
		shown = 0;
		reach = 0;
	}

	uint32_t row = (uint32_t)(DRIVE_AMIGA_MARK_ROWS + reach * 2);
	int16_t	 left = (int16_t)(DRIVE_AMIGA_MARK_LEFT + shown * 2);
	int16_t	 top = (int16_t)(DRIVE_AMIGA_TOP +
							 drive__amigaWord(DRIVE_AMIGA_NEEDLES, row));

	plat_blit(
		DRIVE_AMIGA_UNDER,
		left,
		top,
		0,
		left,
		top,
		DRIVE_AMIGA_MARK_SIZE,
		DRIVE_AMIGA_MARK_SIZE
	);

	reach = (int16_t)(position < 0 ? -position : position);
	row = (uint32_t)(DRIVE_AMIGA_MARK_ROWS + reach * 2);
	left = (int16_t)(DRIVE_AMIGA_MARK_LEFT + position * 2);
	top = (int16_t)(DRIVE_AMIGA_TOP +
					drive__amigaWord(DRIVE_AMIGA_NEEDLES, row));
	plat_blit(
		0,
		left,
		top,
		DRIVE_AMIGA_UNDER,
		left,
		top,
		DRIVE_AMIGA_MARK_SIZE,
		DRIVE_AMIGA_MARK_SIZE
	);

	plat_selectPage(0);
	plat_fillRect(left + 1, top, 2, 4, DRIVE_AMIGA_MARK_PEN);
	plat_fillRect(left, top + 1, 4, 2, DRIVE_AMIGA_MARK_PEN);
}

/** ****************************************************************************
 *
 * \brief	Draw the gate of the gear shift without its knob.
 *
 * \details	Port of FUN_002305ac (Amiga 34:05ac), which first waits for
 *			the beam to reach line 0xeb.
 *
 ******************************************************************************/
static void drive__amigaGate(void) {
	drive__amigaPicture(
		drive__amigaGatePicture,
		0,
		DRIVE_AMIGA_GATE_LEFT,
		DRIVE_AMIGA_TOP + DRIVE_AMIGA_GATE_TOP,
		false
	);
}

/** ****************************************************************************
 *
 * \brief	Draw the knob at its place in the gate.
 *
 * \details	Port of FUN_002305de (Amiga 34:05de): cuts the mask out of the
 *			gate and ORs the picture in. The mask (3:095e, 3:086c) has
 *			the depth of the road's view, 4 of the picture's 6 planes, so
 *			its pixels of color 16 are not cut out and mix with the gate.
 *
 ******************************************************************************/
static void drive__amigaKnob(void) {
	static const int clip[4] = {
		0, 0, PLAT_WIDTH, DRIVE_AMIGA_TOP + DRIVE_AMIGA_ROWS
	};
	int index = lib_indexFromAmigaId(drive__amigaKnobPicture);

	const lib_Resource * pKnob = lib_get(index);
	uint32_t			 place =
		drive__amigaKnobPlaces + (uint32_t)drive__amigaKnobAt * 2;

	if (!pKnob) {
		return;
	}

	int left = DRIVE_AMIGA_GATE_LEFT +
		drive__amigaWord(DRIVE_AMIGA_DATA, place) - pKnob->width / 2;
	int top = DRIVE_AMIGA_TOP + DRIVE_AMIGA_GATE_TOP + DRIVE_AMIGA_KNOB_DOWN +
		drive__amigaWord(DRIVE_AMIGA_DATA, place + 2) - pKnob->height / 2;
	size_t			 size = (size_t)pKnob->width * pKnob->height;
	uint8_t *		 pPixels = malloc(size);
	uint8_t *		 pBelow = malloc(size);
	plat_ImageHandle image = 0;

	if (pPixels && pBelow && lib_decodePixels(index, pPixels)) {
		plat_readPixels(0, left, top, pKnob->width, pKnob->height, pBelow);

		for (size_t pixel = 0; pixel < size; pixel++) {
			if (pPixels[pixel] != 0 &&
				(pPixels[pixel] & DRIVE_AMIGA_KNOB_MASK) == 0) {
				pPixels[pixel] |= pBelow[pixel];
			}
		}

		image = plat_imageCreate(
			pKnob->name, pKnob->width, pKnob->height, pPixels, true
		);
	}

	free(pPixels);
	free(pBelow);

	if (!image) {
		return;
	}

	plat_selectPage(0);
	plat_drawImagePart(
		image, 0, 0, pKnob->width, pKnob->height, left, top, clip
	);
	plat_imageDestroy(image);
}

/** ****************************************************************************
 *
 * \brief	Draw the hand on the knob.
 *
 * \details	Port of FUN_002306b2 (Amiga 34:06b2).
 *
 ******************************************************************************/
static void drive__amigaHand(void) {
	uint32_t place =
		drive__amigaKnobPlaces + (uint32_t)drive__amigaKnobAt * 2;

	drive__amigaPicture(
		DRIVE_AMIGA_HAND,
		0,
		DRIVE_AMIGA_GATE_LEFT - DRIVE_AMIGA_HAND_LEFT +
			drive__amigaWord(DRIVE_AMIGA_DATA, place),
		DRIVE_AMIGA_TOP + DRIVE_AMIGA_GATE_TOP - DRIVE_AMIGA_HAND_UP +
			drive__amigaWord(DRIVE_AMIGA_DATA, place + 2),
		true
	);
}

/** ****************************************************************************
 *
 * \brief	Choose the way of the knob to a gear.
 *
 * \param	gear			The gear it goes to.
 * \param	shown			The gear it is at.
 *
 * \retval	true			It has to move.
 * \retval	false			It is there. The lever of an automatic is the
 *							same for all gears but neutral.
 *
 * \details	First part of PC_1f38_14f2 (Amiga 34:0774). The places are
 *			pairs of words; the knob moves from one to the next.
 *
 ******************************************************************************/
static bool drive__amigaAimKnob(
	int16_t gear,
	int16_t shown
) {
	static const int16_t stops[] = { 0, 2, 6, 0xc, 0x10 };

	drive__amigaKnobGear = gear;

	if (drive__amigaPlayer(DRIVING_SHIFTING) != 0) {
		if ((gear != 0) == (shown != 0)) {
			return false;
		}

		drive__amigaKnobPlaces = DRIVE_AMIGA_AUTOMATIC;
		drive__amigaKnobStep = gear < 1 ? -2 : 2;
		drive__amigaKnobAt = gear < 1 ? 4 : 0;
		drive__amigaKnobEnd = gear < 1 ? 0 : 4;

		return true;
	}

	if (gear == shown) {
		return false;
	}

	drive__amigaKnobPlaces = DRIVE_AMIGA_PLACES;
	drive__amigaKnobAt = stops[shown >= 0 && shown < 4 ? shown : 4];
	drive__amigaKnobEnd = stops[gear >= 0 && gear < 4 ? gear : 4];
	drive__amigaKnobStep = shown < gear ? 2 : -2;

	return true;
}

/** ****************************************************************************
 *
 * \brief	Move the gear knob by a frame.
 *
 * \param	wheel			Position of the steering wheel.
 * \param	shown			The gear the knob is at.
 *
 * \return	The gear it is at now.
 *
 * \details	Port of PC_1f38_14f2 (Amiga 34:0774). The hand leaves the
 *			wheel, takes the knob from place to place and goes back; if
 *			the gear has changed meanwhile it starts again.
 *
 ******************************************************************************/
static int16_t drive__amigaShift(
	int16_t wheel,
	int16_t shown
) {
	switch (drive__amigaKnobState) {
		case DRIVE_AMIGA_KNOB_START:
			if (!drive__amigaAimKnob(
					drive__amigaPlayer(DRIVING_GEAR), shown
				)) {
				drive__amigaSetPlayer(DRIVING_GEAR_CHANGED, 0);
				drive__amigaKnobState = DRIVE_AMIGA_KNOB_REST;

				return drive__amigaKnobGear;
			}

			if (wheel < 0) {
				drive__amigaPiece(DRIVE_AMIGA_UPPER_RIGHT, 0);
				drive__amigaPiece(DRIVE_AMIGA_ONE_HAND, 0);
				drive__amigaPiece(DRIVE_AMIGA_FAR_RIGHT, 0);
			} else if (wheel == 0) {
				drive__amigaPiece(DRIVE_AMIGA_ONE_HAND, 1);
			}

			drive__amigaKnobState++;
			break;

		case DRIVE_AMIGA_KNOB_BARE:
		case DRIVE_AMIGA_KNOB_THERE:
			drive__amigaGate();
			drive__amigaKnob();
			drive__amigaKnobState++;
			break;

		case DRIVE_AMIGA_KNOB_MOVE:
			drive__amigaGate();
			drive__amigaHand();

			if (drive__amigaKnobAt == drive__amigaKnobEnd) {
				drive__amigaKnobState = DRIVE_AMIGA_KNOB_THERE;
			} else {
				drive__amigaKnobAt =
					(int16_t)(drive__amigaKnobAt + drive__amigaKnobStep);
			}

			break;

		case DRIVE_AMIGA_KNOB_CLEAR:
			drive__amigaPiece(DRIVE_AMIGA_FAR_RIGHT, 0);
			drive__amigaKnobState++;
			break;

		case DRIVE_AMIGA_KNOB_RETURN:
			if (wheel < 0) {
				drive__amigaPiece(DRIVE_AMIGA_UPPER_RIGHT, 1);
				drive__amigaPiece(DRIVE_AMIGA_RIGHT, 1);
				drive__amigaPiece(DRIVE_AMIGA_FAR_RIGHT, 1);
			} else if (wheel == 0) {
				drive__amigaPiece(DRIVE_AMIGA_RIGHT, 2);
			}

			if (drive__amigaPlayer(DRIVING_GEAR) == drive__amigaKnobGear) {
				drive__amigaSetPlayer(DRIVING_GEAR_CHANGED, 0);
				drive__amigaKnobState = DRIVE_AMIGA_KNOB_REST;
			} else {
				drive__amigaKnobState = DRIVE_AMIGA_KNOB_START;
			}

			return drive__amigaKnobGear;

		default:
			break;
	}

	return shown;
}

/** ****************************************************************************
 *
 * \brief	Find the ends of a needle.
 *
 * \param	value			Speed, or revs.
 * \param	revs			The tachometer's needle.
 * \param	pNeedle			Output, in screen rows.
 *
 * \details	Port of PC_1f38_0137 and PC_1f38_02ae (Amiga 29:0388,
 *			29:042a): 64 places of four signed bytes in hunk 30. The
 *			rectangle kept under a needle starts at its upper left end.
 *
 ******************************************************************************/
static void drive__amigaNeedleAt(
	int16_t				 value,
	bool				 revs,
	drive__AmigaNeedle * pNeedle
) {
	int16_t column = revs ? DRIVE_AMIGA_REVS_LEFT : DRIVE_AMIGA_SPEED_LEFT;
	int16_t row = DRIVE_AMIGA_TOP + DRIVE_AMIGA_NEEDLE_TOP;

	if (revs) {
		value /= DRIVE_AMIGA_REVS_STEP;
	}

	value = value < 0 ? 0 : value;
	value = value > DRIVE_AMIGA_LAST_SPEED ? DRIVE_AMIGA_LAST_SPEED : value;

	uint32_t		index = (uint32_t)(value * 63 / 100);
	const uint8_t * pEnds = amiga_data(DRIVE_AMIGA_NEEDLES, index * 4, 4);

	if (!pEnds) {
		return;
	}

	pNeedle->fromLeft = (int16_t)(column + (int8_t)pEnds[0]);
	pNeedle->fromTop = (int16_t)(row + (int8_t)pEnds[1]);
	pNeedle->toLeft = (int16_t)(column + (int8_t)pEnds[2]);
	pNeedle->toTop = (int16_t)(row + (int8_t)pEnds[3]);
	pNeedle->left = pNeedle->toLeft < pNeedle->fromLeft ? pNeedle->toLeft
														: pNeedle->fromLeft;
	pNeedle->top = pNeedle->toTop < pNeedle->fromTop ? pNeedle->toTop
													 : pNeedle->fromTop;
	pNeedle->width = revs ? 0x16 : 0x20;
	pNeedle->height = revs ? 0xf : 0x10;
}

/** ****************************************************************************
 *
 * \brief	Move a needle.
 *
 * \param	value			Speed or revs to show.
 * \param	shown			Value shown.
 * \param	revs			The tachometer's needle.
 * \param	first			No needle is shown yet.
 *
 * \return	The value.
 *
 * \details	Port of PC_1f38_0425 (Amiga 29:074c); with first of
 *			PC_1f38_01d2 and PC_1f38_0349 (29:0528, 29:0640).
 *
 ******************************************************************************/
static int16_t drive__amigaMoveNeedle(
	int16_t value,
	int16_t shown,
	bool	revs,
	bool	first
) {
	drive__AmigaNeedle needle = { 0 };

	if (!first) {
		drive__amigaNeedleAt(shown, revs, &needle);
		plat_blit(
			DRIVE_AMIGA_GAUGES,
			needle.left,
			needle.top,
			0,
			needle.left,
			needle.top,
			needle.width,
			needle.height
		);
	}

	drive__amigaNeedleAt(value, revs, &needle);
	plat_blit(
		0,
		needle.left,
		needle.top,
		DRIVE_AMIGA_GAUGES,
		needle.left,
		needle.top,
		needle.width,
		needle.height
	);
	screen_line(
		0,
		needle.fromLeft,
		needle.fromTop,
		needle.toLeft,
		needle.toTop,
		DRIVE_AMIGA_NEEDLE_PEN
	);

	return value;
}

/** ****************************************************************************
 *
 * \brief	Whether a needle has to move.
 *
 * \param	value			The value.
 * \param	shown			The value shown.
 *
 * \return	true when they differ by more than 1.
 *
 ******************************************************************************/
static bool drive__amigaMoved(
	int16_t value,
	int16_t shown
) {
	int16_t apart = (int16_t)(value - shown);

	return apart > 1 || apart < -1;
}

/** ****************************************************************************
 *
 * \brief	Run a step of the drive.
 *
 * \retval	0				The drive goes on.
 * \retval	other			The drive is over.
 *
 * \details	Port of PC_1000_8ea8 (Amiga 42:059a). Unlike on the PC the
 *			player's car moves here, once a frame, not in a timer
 *			handler. Mixed mode runs the PC's step.
 *
 ******************************************************************************/
static int16_t drive__amigaStep(void) {
	if (!amiga_rules()) {
		return drive_step();
	}

	if (*exe_data(DRIVE_RACING) == 0) {
		return drive__amigaCruise();
	}

	drive_moveCar();

	return drive__amigaRace();
}

/** ****************************************************************************
 *
 * \brief	Run a step of a cruise to a place.
 *
 * \retval	0				The cruise goes on.
 * \retval	other			The car is there, or fire ended it.
 *
 * \details	Half of PC_1000_8ea8 (Amiga 42:059a); as drive__cruise of the
 *			PC, but only fire (57:40f4) ends it early.
 *
 ******************************************************************************/
static int16_t drive__amigaCruise(void) {
	int16_t state = exe_readS16(DRIVE_STATE);

	if (state == 0) {
		exe_writeU16(DRIVE_STATE, 1);
		drive__amigaText(DRIVE_AMIGA_CRUISE);
		drive__amigaSetPlayer(DRIVING_GEAR_CHANGED, 1);
		drive__amigaSetPlayer(DRIVING_GEAR, 1);

		if (drive__amigaPlayer(DRIVING_SHIFTING) == 1) {
			drive__amigaSetPlayer(DRIVING_SHIFTING, 2);
		}

		exe_writeU16(
			DRIVE_AMIGA__CRUISE_STEP,
			amiga_readU16(DRIVE_AMIGA_DATA, DRIVE_AMIGA_STEPS)
		);

		return 0;
	}

	if (state != 1) {
		return (int16_t)(state - 1);
	}

	uint16_t next = (uint16_t)(exe_readS16(DRIVE_AMIGA__PLACE) + 1);

	if (input_amigaFire() != 0 || (road_table[ROAD_LEFT + next] & 1) != 0 ||
		(road_table[ROAD_RIGHT + next] & 1) != 0) {
		return 1;
	}

	int16_t gear = drive__amigaPlayer(DRIVING_GEAR);
	int16_t revs = (int16_t)(drive__amigaPlayer(DRIVING_REVS) +
							 exe_readS16(DRIVE_AMIGA__CRUISE_STEP));

	revs = revs > DRIVE_AMIGA_CRUISE_TOP ? DRIVE_AMIGA_CRUISE_TOP : revs;
	drive__amigaSetPlayer(DRIVING_REVS, revs);

	if (gear != 0) {
		int16_t perMph = drive__amigaWord(
			DRIVE_AMIGA_DATA, (uint32_t)(DRIVE_AMIGA_REVS + gear * 2)
		);

		drive__amigaSetPlayer(DRIVING_SPEED, (int16_t)(revs / perMph));
	}

	if (revs <= DRIVE_AMIGA_CRUISE_SHIFT) {
		return 0;
	}

	if (gear >= drive__amigaPlayer(DRIVING_GEARS)) {
		exe_writeU16(DRIVE_AMIGA__CRUISE_STEP, 0);

		return 0;
	}

	gear++;
	drive__amigaSetPlayer(DRIVING_GEAR_CHANGED, 1);
	drive__amigaSetPlayer(DRIVING_GEAR, gear);

	uint32_t row = (uint32_t)gear * 2;
	uint32_t revsAt = DRIVE_AMIGA_REVS + row;
	int16_t	 perMph = drive__amigaWord(DRIVE_AMIGA_DATA, revsAt);

	exe_writeU16(
		DRIVE_AMIGA__CRUISE_STEP,
		amiga_readU16(DRIVE_AMIGA_DATA, DRIVE_AMIGA_STEPS + row)
	);
	drive__amigaSetPlayer(
		DRIVING_REVS, (int16_t)(drive__amigaPlayer(DRIVING_SPEED) * perMph)
	);

	return 0;
}

/** ****************************************************************************
 *
 * \brief	Run a step of a race.
 *
 * \retval	0				The race goes on.
 * \retval	other			One of the cars has an outcome.
 *
 * \details	Half of PC_1000_8ea8 (Amiga 42:059a), by DS:0x79a6: 0 "Get
 *			ready !", 1 waiting 110 to 212 vertical blanks for "Go !",
 *			during which a moving car jumps the light, 2 and 3 the race
 *			until and after the player's car moves.
 *
 ******************************************************************************/
static int16_t drive__amigaRace(void) {
	switch (exe_readS16(DRIVE_STATE)) {
		case 0:
			exe_writeU16(DRIVE_STATE, 1);
			drive__amigaText(DRIVE_AMIGA_READY);
			drive__amigaStartAt = input_amigaFrames() +
				DRIVE_AMIGA_READY_BLANKS +
				(uint32_t)random_next(DRIVE_AMIGA_READY_RANGE);
			break;

		case 1:
			if (drive__amigaPlayer(DRIVING_SPEED) > 0) {
				uint16_t flags = exe_readU16(DRIVE_AMIGA__FLAGS);

				exe_writeU16(
					DRIVE_AMIGA__FLAGS, (uint16_t)(flags | DRIVE_AMIGA_JUMPED)
				);

				return 1;
			}

			if ((int32_t)(input_amigaFrames() - drive__amigaStartAt) >= 0) {
				exe_writeU16(DRIVE_STATE, 2);
				drive__amigaText(DRIVE_AMIGA_GO);
				exe_writeU16(DRIVE_GO, 1);
			}

			break;

		case 2:
			if (race_testFlags != RACE_NO_TEST) {
				return 1;
			}

			driving_move();

			if (drive__amigaOver()) {
				return 1;
			}

			if (drive__amigaPlayer(DRIVING_SPEED) > 0) {
				drive__amigaText(DRIVE_AMIGA_BLANK);
				exe_writeU16(DRIVE_STATE, 3);
			}

			return 0;

		case 3:
			if (drive__amigaOver()) {
				return 1;
			}

			driving_move();

			return 0;

		default:
			return exe_readS16(DRIVE_STATE);
	}

	return drive__amigaOver() ? 1 : 0;
}

/** ****************************************************************************
 *
 * \brief	Whether a car of the race has an outcome.
 *
 * \return	true when either record has a flag set.
 *
 ******************************************************************************/
static bool drive__amigaOver(void) {
	return exe_readU16(DRIVE_AMIGA__FLAGS) != 0 ||
		exe_readU16(DRIVE_AMIGA__RIVAL_FLAGS) != 0;
}
