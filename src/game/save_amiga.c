/** ****************************************************************************
 *
 * \file	save_amiga.c
 *
 * \brief	Amiga mode: saved games in the original's file format, and the
 * 			same screens on the PC's files in mixed mode.
 *
 * \details	A saved game (StreetRodA.sav .. StreetRodO.sav) holds, in this
 * 			order and big-endian: 46 bytes of state from 57:6438 (the
 * 			player's name, money, list heads and counts), the car in use
 * 			and then the stored cars, each as its 52-byte record followed
 * 			by the 10-byte records of its parts (transmission, engine,
 * 			intake, 3 carburetors, tires; each slot a chain), the spare
 * 			parts, the 4 race counts at 57:3986, the 22 opponents of 8
 * 			bytes at 57:53c8, the game clock (57:3a92) and the route
 * 			(57:403a). Pointers are written as they are; on loading one
 * 			that is not zero only says that a record follows.
 * 			The game state itself keeps the PC's layout (state.h), so
 * 			every field is converted here.
 * 			Mixed mode has the PC's rules and files (HOTROD1.SAV ..
 * 			HOTROD15.SAV, see save.c), so that PC saves can be copied in.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/save.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h> /* snprintf only; no file access or printing */
#include <string.h>

#include "game/amiga.h"
#include "game/amigads.h"
#include "game/calendar.h"
#include "game/cars.h"
#include "game/exe.h"
#include "game/game.h"
#include "game/globals.h"
#include "game/lib.h"
#include "game/race.h"
#include "game/road.h"
#include "game/screen.h"
#include "game/state.h"
#include "game/street.h"
#include "game/video.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define SAVE_AMIGA_DATA		  57	   /**< Data hunk. */
#define SAVE_AMIGA_FILE		  0x42da   /**< 57: pointer to "StreetRod?.sav". */
#define SAVE_AMIGA_LETTER	  9		   /**< Place of the slot's letter in it. */
#define SAVE_AMIGA_NONE		  0x3a42ae /**< Text: no saved games. */
#define SAVE_AMIGA_NO_NAME	  0x3a42de /**< Text: a name is needed. */
#define SAVE_AMIGA_SLOTS	  15	   /**< Files A..O. */
#define SAVE_AMIGA_NAME		  16	   /**< Bytes of the player's name. */
#define SAVE_AMIGA_LOAD_LIST  27	   /**< Screen: games to load. */
#define SAVE_AMIGA_ALERT	  28	   /**< Screen: a text and OK. */
#define SAVE_AMIGA_SAVE_LIST  29	   /**< Screen: slots to save in. */
#define SAVE_AMIGA_REPLACE	  30	   /**< Screen: replace the old game? */
#define SAVE_AMIGA_CANCEL	  (-4)	   /**< Load list: Forget it. */
#define SAVE_AMIGA_YES		  (-20)	   /**< Replace: Go ahead. */
#define SAVE_AMIGA_NO		  (-21)	   /**< Replace: Forget it. */
#define SAVE_AMIGA_LEAVE	  (-24)	   /**< Save list: Forget it. */
#define SAVE_AMIGA_SCREEN	  0x2000   /**< video_amigaSetScreen: palette 0. */
#define SAVE_AMIGA_BACK		  301	   /**< Picture behind both lists. */
#define SAVE_AMIGA_FIELD	  302	   /**< Picture of the name field. */
#define SAVE_AMIGA_LOAD		  303	   /**< Picture of Load Game. */
#define SAVE_AMIGA_SAVE		  304	   /**< Picture of Save Game. */
#define SAVE_AMIGA_FORGET	  305	   /**< Picture of Forget it. */
#define SAVE_AMIGA_FIELD_LEFT 72	   /**< Left edge of the field. */
#define SAVE_AMIGA_FIELD_TOP  169	   /**< Top edge of the field. */
#define SAVE_AMIGA_HEIGHT	  190	   /**< Rows above the status line. */
#define SAVE_AMIGA_DISK_LEFT  240	   /**< Left edge of both disks. */
#define SAVE_AMIGA_DISK_TOP	  100	   /**< Top edge of the first disk. */
#define SAVE_AMIGA_DISK_NEXT  140	   /**< Top edge of the second disk. */

#define SAVE_AMIGA_HEADER	  46	   /**< Bytes of state at 57:6438. */
#define SAVE_AMIGA_CAR		  52	   /**< Bytes of a car record. */
#define SAVE_AMIGA_PART		  10	   /**< Bytes of a part record. */
#define SAVE_AMIGA_CARS_AT	  0x3a5b80 /**< Address of the car records. */
#define SAVE_AMIGA_PARTS_AT	  0x3a5ec0 /**< Address of the part records. */
#define SAVE_AMIGA_COUNTS	  4		   /**< Race counts, words. */
#define SAVE_AMIGA_OPPONENTS  22	   /**< Opponent records. */
#define SAVE_AMIGA_OPPONENT	  8		   /**< Bytes of an opponent. */
#define SAVE_AMIGA_PART_SLOTS 7		   /**< Part chains of a car. */
#define SAVE_AMIGA_BOLTS	  5		   /**< Bolts but those of carburetors. */
#define SAVE_AMIGA_CARBS	  3		   /**< Carburetors of a car. */
#define SAVE_AMIGA_MODELS	  26	   /**< Car models. */
#define SAVE_AMIGA_PAINTS	  14	   /**< Car colors. */
#define SAVE_AMIGA_ROUTE	  0x5e0c   /**< DS: s16, the route. */
#define SAVE_AMIGA_ROUTES	  10	   /**< Routes there are. */

/**
 * Size of a file with every car and part record in use.
 */
#define SAVE_AMIGA_MAX                                          \
	(SAVE_AMIGA_HEADER + STATE_CAR_MAX * SAVE_AMIGA_CAR +       \
	 STATE_PART_MAX * SAVE_AMIGA_PART + SAVE_AMIGA_COUNTS * 2 + \
	 SAVE_AMIGA_OPPONENTS * SAVE_AMIGA_OPPONENT + 6)

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * A saved game being written or read, in memory.
 */
typedef struct save__amiga_stream_tag {
	uint8_t * pData;	/**< The bytes. */
	size_t	  size;		/**< Bytes there are (reading) or room (writing). */
	size_t	  position; /**< Bytes written or read so far. */
	bool	  failed;	/**< Went past the end or read a wrong value. */
} save__AmigaStream;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static void save__amigaFileName(
	int	   slot,
	char * pName,
	size_t size
);

static int save__amigaScan(
	bool withEmpty
);

static void save__amigaDraw(
	int picture,
	int left,
	int top
);

static bool save__amigaBlank(
	const char * pText
);

static uint32_t save__amigaAddress(
	uint16_t record
);

static void save__amigaPut(
	save__AmigaStream * pStream,
	uint32_t			value,
	int					bytes
);

static uint32_t save__amigaGet(
	save__AmigaStream * pStream,
	int					bytes
);

static int16_t save__amigaIndex(
	save__AmigaStream * pStream,
	int					bytes,
	int					count
);

static void save__amigaPutParts(
	save__AmigaStream * pStream,
	uint16_t			part
);

static void save__amigaPutCars(
	save__AmigaStream * pStream,
	uint16_t			car,
	bool				single
);

static uint16_t save__amigaGetParts(
	save__AmigaStream * pStream,
	uint32_t			address
);

static uint16_t save__amigaGetCars(
	save__AmigaStream * pStream,
	uint32_t			address,
	bool				single
);

static bool save__amigaWrite(
	const char * pName
);

static bool save__amigaRead(
	const char * pName,
	bool *		 pOpened
);

static bool save__amigaLoadFile(
	const char * pName,
	bool *		 pOpened
);

static bool save__amigaPartsFit(
	uint16_t part
);

static bool save__amigaCarsFit(
	uint16_t car,
	bool	 single
);

static bool save__amigaStateFits(void);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/** The saved game being written (too large for small stacks). */
static uint8_t save__amigaBuffer[SAVE_AMIGA_MAX];

/** Names in the slots (57:99ec), empty for a free slot. */
static char save__amigaNames[SAVE_AMIGA_SLOTS][SAVE_AMIGA_NAME];

/** Whether the slot has a saved game (57:9adc). */
static bool save__amigaUsed[SAVE_AMIGA_SLOTS];

/** Names in the order of the list (57:4c90). */
static const char * save__amigaList[SAVE_AMIGA_SLOTS];

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Let the player pick a saved game and load it.
 *
 * \retval	0						A game was loaded.
 * \retval	SAVE_AMIGA_CANCELLED	There is none, or the player left the list.
 * \retval	-1						The file could not be read. When it was
 *									there, a new game has been set up.
 *
 * \details	Port of LoadGame (Amiga 44:05d0). The error requester of
 * 			12:0232 is not ported; the port logs the failure.
 *
 ******************************************************************************/
int16_t save_amigaLoad(void) {
	video_amigaFadeToBlack();

	int count = save__amigaScan(false);

	plat_selectPage(0);
	plat_clearPage();
	save__amigaDraw(SAVE_AMIGA_BACK, 0, 0);

	if (count > 0) {
		save__amigaDraw(
			SAVE_AMIGA_LOAD, SAVE_AMIGA_DISK_LEFT, SAVE_AMIGA_DISK_TOP
		);
		save__amigaDraw(
			SAVE_AMIGA_FORGET, SAVE_AMIGA_DISK_LEFT, SAVE_AMIGA_DISK_NEXT
		);
	}

	video_amigaSetScreen(SAVE_AMIGA_SCREEN);
	screen_amigaInitStatus();
	video_amigaSetPointer(2);

	if (count == 0) {
		(void)screen_amigaDialog(
			SAVE_AMIGA_ALERT, amigads_text(SAVE_AMIGA_NONE)
		);

		return SAVE_AMIGA_CANCELLED;
	}

	int selected = 0;
	int event = screen_amigaSlots(
		SAVE_AMIGA_LOAD_LIST, save__amigaList, count, &selected, NULL
	);

	if (event == SAVE_AMIGA_CANCEL) {
		return SAVE_AMIGA_CANCELLED;
	}

	/* The list has only the slots that hold a game. */
	int slot = 0;

	for (int found = 0; slot < SAVE_AMIGA_SLOTS; slot++) {
		if (save__amigaUsed[slot] && found++ == selected) {
			break;
		}
	}

	char name[32];
	bool opened;

	save__amigaFileName(slot, name, sizeof name);

	if (save__amigaLoadFile(name, &opened)) {
		return 0;
	}

	plat_log("could not load %s", name);

	if (opened) {
		game_initNewGame();
	}

	return -1;
}

/** ****************************************************************************
 *
 * \brief	Let the player pick a slot and save the game.
 *
 * \details	Port of SaveGame (Amiga 44:08ea). The list has all 15 slots
 * 			and a field that starts with the player's name; the first
 * 			free slot is selected. A typed name that a slot already has
 * 			picks that slot, so an empty typed name goes to the first
 * 			free slot, also with another row selected. The screen keeps
 * 			the garage's colors and status line. After a failure the
 * 			original shows an error requester (12:0232), the port logs.
 *
 ******************************************************************************/
void save_amigaSave(void) {
	char typed[SAVE_AMIGA_NAME];
	int	 count = save__amigaScan(true);
	int	 selected = 0;

	while (selected < count - 1 && save__amigaUsed[selected]) {
		selected++;
	}

	/* DrawResource clears the picture area; the status line stays. */
	plat_fillRect(0, 0, PLAT_WIDTH, SAVE_AMIGA_HEIGHT, 0);
	save__amigaDraw(SAVE_AMIGA_BACK, 0, 0);
	save__amigaDraw(SAVE_AMIGA_SAVE, SAVE_AMIGA_DISK_LEFT, SAVE_AMIGA_DISK_TOP);
	save__amigaDraw(
		SAVE_AMIGA_FORGET, SAVE_AMIGA_DISK_LEFT, SAVE_AMIGA_DISK_NEXT
	);
	video_amigaSetPointer(2);
	snprintf(typed, sizeof typed, "%s", exe_text(STATE_PLAYER_NAME));

	for (;;) {
		save__amigaDraw(
			SAVE_AMIGA_FIELD, SAVE_AMIGA_FIELD_LEFT, SAVE_AMIGA_FIELD_TOP
		);

		int event = screen_amigaSlots(
			SAVE_AMIGA_SAVE_LIST, save__amigaList, count, &selected, typed
		);

		if (event == SAVE_AMIGA_LEAVE) {
			return;
		}

		bool blank = save__amigaBlank(typed);

		if (blank && save__amigaBlank(save__amigaNames[selected])) {
			(void)screen_amigaDialog(
				SAVE_AMIGA_ALERT, amigads_text(SAVE_AMIGA_NO_NAME)
			);
			continue;
		}

		/* A slot with the typed name is used instead. */
		for (int slot = 0; slot < SAVE_AMIGA_SLOTS; slot++) {
			if (strcmp(typed, save__amigaNames[slot]) == 0) {
				screen_amigaSlotBox(SAVE_AMIGA_SAVE_LIST, selected, false);
				selected = slot;
				break;
			}
		}

		char name[32];
		int	 answer = 0;

		save__amigaFileName(selected, name, sizeof name);

		if (save__amigaUsed[selected]) {
			answer = screen_amigaDialog(SAVE_AMIGA_REPLACE, NULL);
		}

		if (answer == SAVE_AMIGA_NO) {
			continue;
		}

		if (answer == SAVE_AMIGA_YES) {
			plat_deleteSave(name);
		}

		snprintf(
			(char *)exe_data(STATE_PLAYER_NAME),
			SAVE_AMIGA_NAME,
			"%s",
			blank ? save__amigaNames[selected] : typed
		);

		bool written;

		if (amiga_rules()) {
			written = save__amigaWrite(name);
		} else {
			written = save_write(name);
		}

		if (written) {
			return;
		}

		plat_log("could not write %s", name);
		plat_deleteSave(name);
		count = save__amigaScan(true);
	}
}

/** ****************************************************************************
 *
 * \brief	The file name of a slot.
 *
 * \param	slot			Slot, 0..14.
 * \param	pName			Output: "StreetRodA.sav" for slot 0, in mixed mode
 * 							"HOTROD1.SAV".
 * \param	size			Bytes of pName.
 *
 * \details	The original changes the letter in the text at 57:42ca.
 *
 ******************************************************************************/
static void save__amigaFileName(
	int	   slot,
	char * pName,
	size_t size
) {
	if (!amiga_rules()) {
		save_fileName((int16_t)(slot + 1), pName, size);
		return;
	}

	const char * pText =
		amigads_text(amiga_readU32(SAVE_AMIGA_DATA, SAVE_AMIGA_FILE));

	snprintf(pName, size, "%s", pText ? pText : "");

	if (strlen(pName) > SAVE_AMIGA_LETTER) {
		pName[SAVE_AMIGA_LETTER] = (char)('A' + slot);
	}
}

/** ****************************************************************************
 *
 * \brief	Find the saved games and list their names.
 *
 * \param	withEmpty		List all 15 slots, the free ones without a name.
 *
 * \return	Names in save__amigaList.
 *
 * \details	Port of ScanSaveSlots (Amiga 44:0388). A slot holds a game
 * 			when its file has the 46-byte header (36 bytes in a PC file).
 * 			Both headers start with the name.
 *
 ******************************************************************************/
static int save__amigaScan(
	bool withEmpty
) {
	size_t header = amiga_rules() ? SAVE_AMIGA_HEADER : SAVE_HEADER_SIZE;
	int	   count = 0;

	for (int slot = 0; slot < SAVE_AMIGA_SLOTS; slot++) {
		char * pSlot = save__amigaNames[slot];
		char   name[32];
		size_t size = 0;

		save__amigaFileName(slot, name, sizeof name);

		const uint8_t * pFile = plat_readSave(name, &size);
		bool			used = pFile && size >= header;

		memset(pSlot, 0, SAVE_AMIGA_NAME);

		if (used) {
			memcpy(pSlot, pFile, SAVE_AMIGA_NAME - 1);
		}

		plat_freeFile(pFile);
		save__amigaUsed[slot] = used;

		if (used || withEmpty) {
			save__amigaList[count++] = pSlot;
		}
	}

	return count;
}

/** ****************************************************************************
 *
 * \brief	Draw a picture.
 *
 * \param	picture			Amiga resource number.
 * \param	left			First column.
 * \param	top				First row.
 *
 ******************************************************************************/
static void save__amigaDraw(
	int picture,
	int left,
	int top
) {
	plat_drawImage(
		screen_resourceImage(lib_indexFromAmigaId(picture)), left, top
	);
}

/** ****************************************************************************
 *
 * \brief	Tell whether a text has no name.
 *
 * \param	pText			The text.
 *
 * \retval	true	It has only spaces and underscores, or nothing.
 * \retval	false	It has another character.
 *
 * \details	Port of IsBlankName (Amiga 44:0818).
 *
 ******************************************************************************/
static bool save__amigaBlank(
	const char * pText
) {
	return pText[strspn(pText, " _")] == '\0';
}

/** ****************************************************************************
 *
 * \brief	The Amiga address of a car or part record.
 *
 * \param	record			DS offset of the record, or 0.
 *
 * \return	Its address for hunk 57 at 3a0000, or 0.
 *
 * \details	The original writes the addresses of its records. Loading
 * 			only tests them for zero.
 *
 ******************************************************************************/
static uint32_t save__amigaAddress(
	uint16_t record
) {
	if (record == 0) {
		return 0;
	}

	if (record >= STATE_PART_RECORDS) {
		uint32_t part = (record - STATE_PART_RECORDS) / STATE_PART_SIZE;

		return SAVE_AMIGA_PARTS_AT + part * SAVE_AMIGA_PART;
	}

	uint32_t car = (record - STATE_CAR_RECORDS) / STATE_CAR_SIZE;

	return SAVE_AMIGA_CARS_AT + car * SAVE_AMIGA_CAR;
}

/** ****************************************************************************
 *
 * \brief	Add a number to a saved game, high byte first.
 *
 * \param	pStream			The saved game; failed is set when there is no room.
 * \param	value			The number.
 * \param	bytes			Its size, 1..4.
 *
 ******************************************************************************/
static void save__amigaPut(
	save__AmigaStream * pStream,
	uint32_t			value,
	int					bytes
) {
	if (pStream->size - pStream->position < (size_t)bytes) {
		pStream->failed = true;
		return;
	}

	for (int shift = (bytes - 1) * 8; shift >= 0; shift -= 8) {
		pStream->pData[pStream->position++] = (uint8_t)(value >> shift);
	}
}

/** ****************************************************************************
 *
 * \brief	Take a number from a saved game, high byte first.
 *
 * \param	pStream			The saved game; failed is set at its end.
 * \param	bytes			Its size, 1..4.
 *
 * \return	The number, 0 past the end.
 *
 ******************************************************************************/
static uint32_t save__amigaGet(
	save__AmigaStream * pStream,
	int					bytes
) {
	uint32_t value = 0;

	if (pStream->size - pStream->position < (size_t)bytes) {
		pStream->failed = true;
		return 0;
	}

	for (int index = 0; index < bytes; index++) {
		value = (value << 8) | pStream->pData[pStream->position++];
	}

	return value;
}

/** ****************************************************************************
 *
 * \brief	Take a number that is used as an index.
 *
 * \param	pStream			The saved game; failed is set when it is too large.
 * \param	bytes			Its size, 1 or 2.
 * \param	count			Values there are.
 *
 * \return	The number, 0..count - 1.
 *
 * \details	The original trusts its files. The port refuses a damaged
 * 			one as if it were too short.
 *
 ******************************************************************************/
static int16_t save__amigaIndex(
	save__AmigaStream * pStream,
	int					bytes,
	int					count
) {
	uint32_t value = save__amigaGet(pStream, bytes);

	if (value >= (uint32_t)count) {
		pStream->failed = true;
		return 0;
	}

	return (int16_t)value;
}

/** ****************************************************************************
 *
 * \brief	Write a chain of part records.
 *
 * \param	pStream			The saved game.
 * \param	part			DS offset of the first part record, or 0.
 *
 * \details	Port of PC_1000_5795 (Amiga 44:083e): price, condition,
 * 			index and link.
 *
 ******************************************************************************/
static void save__amigaPutParts(
	save__AmigaStream * pStream,
	uint16_t			part
) {
	while (part != 0 && !pStream->failed) {
		uint16_t next = exe_readU16((uint16_t)(part + STATE_PART_NEXT));

		save__amigaPut(pStream, exe_readU16(part), 2);
		save__amigaPut(
			pStream, exe_readU16((uint16_t)(part + STATE_PART_KIND)), 2
		);
		save__amigaPut(
			pStream, exe_readU16((uint16_t)(part + STATE_PART_VALUE)), 2
		);
		save__amigaPut(pStream, save__amigaAddress(next), 4);
		part = next;
	}
}

/** ****************************************************************************
 *
 * \brief	Write a chain of car records with their parts.
 *
 * \param	pStream			The saved game.
 * \param	car				DS offset of the first car record, or 0.
 * \param	single			true: only this car (the car in use).
 *
 * \details	Port of PC_1000_586e (Amiga 44:0870). The Amiga has one bolt
 * 			for each carburetor, the PC's record two. Byte +0x2e has the
 * 			sticker in its high half, then the blower of a won car, the
 * 			roof, the rear and the front bumper (docs/formats.md).
 *
 ******************************************************************************/
static void save__amigaPutCars(
	save__AmigaStream * pStream,
	uint16_t			car,
	bool				single
) {
	while (car != 0 && !pStream->failed) {
		const uint8_t * pCar = exe_data(car);
		uint16_t		next = exe_readU16((uint16_t)(car + STATE_CAR_NEXT));
		uint16_t		modsAt = (uint16_t)(car + STATE_CAR_UNKNOWN_24);
		uint16_t		mods = exe_readU16(modsAt);
		uint8_t			flags = (uint8_t)((mods & CARS_FLAG_BLOWER) |
								  ((mods >> 4) & 0xf0));

		flags |= mods & CARS_MOD_ROOF ? CARS_FLAG_ROOF : 0;
		flags |= mods & CARS_MOD_REAR ? CARS_FLAG_REAR_BUMPER : 0;
		flags |= mods & CARS_MOD_FRONT ? CARS_FLAG_FRONT_BUMPER : 0;

		save__amigaPut(pStream, exe_readU16(car), 2);
		save__amigaPut(
			pStream, exe_readU16((uint16_t)(car + STATE_CAR_MODEL)), 2
		);
		save__amigaPut(pStream, pCar[STATE_CAR_PAINT], 1);
		save__amigaPut(pStream, pCar[STATE_CAR_CLASS], 1);

		for (int slot = 0; slot < SAVE_AMIGA_PART_SLOTS; slot++) {
			int slotAt = car + STATE_CAR_GEARBOX + slot * 2;

			save__amigaPut(
				pStream, save__amigaAddress(exe_readU16((uint16_t)slotAt)), 4
			);
		}

		for (int bolt = 0; bolt < SAVE_AMIGA_BOLTS; bolt++) {
			save__amigaPut(pStream, pCar[STATE_CAR_WEAR + bolt], 1);
		}

		for (int carb = 0; carb < SAVE_AMIGA_CARBS; carb++) {
			save__amigaPut(pStream, pCar[STATE_CAR_CARB_WEAR + carb * 2], 1);
		}

		save__amigaPut(pStream, pCar[STATE_CAR_UNKNOWN_1F], 1);
		save__amigaPut(pStream, pCar[STATE_CAR_UNKNOWN_20], 1);
		save__amigaPut(
			pStream, exe_readU16((uint16_t)(car + STATE_CAR_FUEL)), 2
		);
		save__amigaPut(pStream, flags, 1);
		save__amigaPut(pStream, 0, 1);
		save__amigaPut(pStream, save__amigaAddress(next), 4);

		for (int slot = 0; slot < SAVE_AMIGA_PART_SLOTS; slot++) {
			int slotAt = car + STATE_CAR_GEARBOX + slot * 2;

			save__amigaPutParts(pStream, exe_readU16((uint16_t)slotAt));
		}

		if (single) {
			return;
		}

		car = next;
	}
}

/** ****************************************************************************
 *
 * \brief	Read a chain of part records into new records.
 *
 * \param	pStream			The saved game.
 * \param	address			The saved pointer, 0 for no chain.
 *
 * \return	DS offset of the first new record, or 0.
 *
 * \details	Port of ReadParts (Amiga 44:0474). The port also fails when
 * 			no record is left.
 *
 ******************************************************************************/
static uint16_t save__amigaGetParts(
	save__AmigaStream * pStream,
	uint32_t			address
) {
	uint16_t first = 0;
	uint16_t last = 0;

	while (address != 0 && !pStream->failed) {
		uint16_t price = (uint16_t)save__amigaGet(pStream, 2);
		uint16_t condition = (uint16_t)save__amigaGet(pStream, 2);
		int16_t	 index = save__amigaIndex(pStream, 2, STATE_PARTS_COUNT);

		address = save__amigaGet(pStream, 4);

		if (exe_readU16(STATE_FREE_PARTS) == 0) {
			pStream->failed = true;
			break;
		}

		uint16_t part = cars_allocPart();

		exe_writeU16(part, price);
		exe_writeU16((uint16_t)(part + STATE_PART_KIND), condition);
		exe_writeU16((uint16_t)(part + STATE_PART_VALUE), (uint16_t)index);

		if (last == 0) {
			first = part;
		} else {
			exe_writeU16((uint16_t)(last + STATE_PART_NEXT), part);
		}

		last = part;
	}

	return first;
}

/** ****************************************************************************
 *
 * \brief	Read a chain of car records with their parts.
 *
 * \param	pStream			The saved game.
 * \param	address			The saved pointer, 0 for no cars.
 * \param	single			true: only one car (the car in use).
 *
 * \return	DS offset of the first new record, or 0.
 *
 * \details	Port of ReadCars (Amiga 44:04f6). The original leaves the
 * 			saved link in a single car, the port clears it. See
 * 			save__amigaPutCars for the converted fields.
 *
 ******************************************************************************/
static uint16_t save__amigaGetCars(
	save__AmigaStream * pStream,
	uint32_t			address,
	bool				single
) {
	uint16_t first = 0;
	uint16_t last = 0;

	while (address != 0 && !pStream->failed) {
		if (exe_readU16(STATE_FREE_CARS) == 0) {
			pStream->failed = true;
			break;
		}

		uint16_t  car = cars_allocCar();
		uint8_t * pCar = exe_data(car);
		uint32_t  slots[SAVE_AMIGA_PART_SLOTS];

		exe_writeU16(car, (uint16_t)save__amigaGet(pStream, 2));
		exe_writeU16(
			(uint16_t)(car + STATE_CAR_MODEL),
			(uint16_t)save__amigaIndex(pStream, 2, SAVE_AMIGA_MODELS)
		);
		pCar[STATE_CAR_PAINT] =
			(uint8_t)save__amigaIndex(pStream, 1, SAVE_AMIGA_PAINTS);
		pCar[STATE_CAR_CLASS] = (uint8_t)save__amigaGet(pStream, 1);

		for (int slot = 0; slot < SAVE_AMIGA_PART_SLOTS; slot++) {
			slots[slot] = save__amigaGet(pStream, 4);
		}

		for (int bolt = 0; bolt < SAVE_AMIGA_BOLTS; bolt++) {
			pCar[STATE_CAR_WEAR + bolt] = (uint8_t)save__amigaGet(pStream, 1);
		}

		for (int carb = 0; carb < SAVE_AMIGA_CARBS; carb++) {
			uint8_t level = (uint8_t)save__amigaGet(pStream, 1);

			pCar[STATE_CAR_CARB_WEAR + carb * 2] = level;
			pCar[STATE_CAR_CARB_WEAR + carb * 2 + 1] = level;
		}

		pCar[STATE_CAR_UNKNOWN_1F] = (uint8_t)save__amigaGet(pStream, 1);
		pCar[STATE_CAR_UNKNOWN_20] = (uint8_t)save__amigaGet(pStream, 1);
		exe_writeU16(
			(uint16_t)(car + STATE_CAR_FUEL),
			(uint16_t)save__amigaGet(pStream, 2)
		);

		unsigned flags = save__amigaGet(pStream, 1);
		unsigned mods = (flags & CARS_FLAG_BLOWER) | ((flags & 0xf0) << 4);

		mods |= flags & CARS_FLAG_ROOF ? CARS_MOD_ROOF : 0;
		mods |= flags & CARS_FLAG_REAR_BUMPER ? CARS_MOD_REAR : 0;
		mods |= flags & CARS_FLAG_FRONT_BUMPER ? CARS_MOD_FRONT : 0;
		exe_writeU16(
			(uint16_t)(car + STATE_CAR_UNKNOWN_24), (uint16_t)mods
		);
		(void)save__amigaGet(pStream, 1);
		address = save__amigaGet(pStream, 4);

		for (int slot = 0; slot < SAVE_AMIGA_PART_SLOTS; slot++) {
			int slotAt = car + STATE_CAR_GEARBOX + slot * 2;

			exe_writeU16(
				(uint16_t)slotAt, save__amigaGetParts(pStream, slots[slot])
			);
		}

		if (last == 0) {
			first = car;
		} else {
			exe_writeU16((uint16_t)(last + STATE_CAR_NEXT), car);
		}

		last = car;

		if (single) {
			break;
		}
	}

	return first;
}

/** ****************************************************************************
 *
 * \brief	Write the game into a save file.
 *
 * \param	pName			File name.
 *
 * \retval	true	Saved.
 * \retval	false	Writing failed.
 *
 * \details	Part of SaveGame (Amiga 44:0bc4..0cac): the parts of the
 * 			file in their order (see the file comment).
 *
 ******************************************************************************/
static bool save__amigaWrite(
	const char * pName
) {
	save__AmigaStream stream = {
		save__amigaBuffer, sizeof save__amigaBuffer, 0, false
	};
	const uint8_t * pPlayer = exe_data(STATE_PLAYER_NAME);
	uint16_t		car = exe_readU16(STATE_CAR);
	uint16_t		stored = exe_readU16(STATE_STORED_CARS);
	uint16_t		spare = exe_readU16(STATE_SPARE_PARTS);

	for (int index = 0; index < SAVE_AMIGA_NAME; index++) {
		save__amigaPut(&stream, pPlayer[index], 1);
	}

	save__amigaPut(&stream, exe_readU32(STATE_MONEY), 4);
	save__amigaPut(&stream, exe_readU16(STATE_UNKNOWN_AE), 2);
	save__amigaPut(&stream, save__amigaAddress(car), 4);
	save__amigaPut(&stream, save__amigaAddress(stored), 4);
	save__amigaPut(
		&stream, save__amigaAddress(exe_readU16(STATE_FREE_CARS)), 4
	);
	save__amigaPut(&stream, exe_readU16(STATE_CAR_COUNT), 2);
	save__amigaPut(&stream, save__amigaAddress(spare), 4);
	save__amigaPut(
		&stream, save__amigaAddress(exe_readU16(STATE_FREE_PARTS)), 4
	);
	save__amigaPut(&stream, exe_readU16(STATE_PART_COUNT), 2);
	save__amigaPutCars(&stream, car, true);
	save__amigaPutCars(&stream, stored, false);
	save__amigaPutParts(&stream, spare);

	for (int count = 0; count < SAVE_AMIGA_COUNTS; count++) {
		int countAt = STATE_UNKNOWN_4970 + count * 2;

		save__amigaPut(&stream, exe_readU16((uint16_t)countAt), 2);
	}

	for (int index = 0; index < SAVE_AMIGA_OPPONENTS; index++) {
		int				record = STATE_ADS + index * STATE_AD_SIZE;
		const uint8_t * pAd = exe_data((uint16_t)record);

		save__amigaPut(
			&stream, exe_readU16((uint16_t)(record + STATE_AD_CAR)), 2
		);
		save__amigaPut(&stream, pAd[STATE_AD_COLOR], 1);
		save__amigaPut(&stream, pAd[STREET_AD_STATE], 1);
		save__amigaPut(&stream, pAd[STREET_AD_RACES], 1);
		save__amigaPut(&stream, pAd[STREET_AD_WINS], 1);
		save__amigaPut(
			&stream,
			(uint32_t)((pAd[STATE_AD_WEAR] << 4) | (pAd[STATE_AD_FLAGS] & 0xf)),
			1
		);
		save__amigaPut(&stream, pAd[RACE_AD_NEW_CAR], 1);
	}

	save__amigaPut(&stream, (uint32_t)calendar_elapsed(), 4);
	save__amigaPut(&stream, exe_readU16(SAVE_AMIGA_ROUTE), 2);

	return !stream.failed &&
		plat_writeSave(pName, stream.pData, stream.position);
}

/** ****************************************************************************
 *
 * \brief	Read a save file into the game.
 *
 * \param	pName			File name.
 * \param	pOpened			Output: whether the file was there.
 *
 * \retval	true	Loaded.
 * \retval	false	The file is missing, too short or damaged; the game
 *					state may be partly overwritten.
 *
 * \details	Part of LoadGame (Amiga 44:0702..080c): the header, then the
 * 			record tables are reset (44:0236) and the cars and parts read
 * 			into new records, then the rest.
 *
 ******************************************************************************/
static bool save__amigaRead(
	const char * pName,
	bool *		 pOpened
) {
	size_t	  size = 0;
	uint8_t * pFile = plat_readSave(pName, &size);

	*pOpened = pFile != NULL;

	if (!pFile) {
		return false;
	}

	if (size < SAVE_AMIGA_HEADER) {
		plat_freeFile(pFile);
		return false;
	}

	save__AmigaStream stream = { pFile, size, 0, false };
	uint8_t *		  pPlayer = exe_data(STATE_PLAYER_NAME);

	for (int index = 0; index < SAVE_AMIGA_NAME; index++) {
		pPlayer[index] = (uint8_t)save__amigaGet(&stream, 1);
	}

	pPlayer[SAVE_AMIGA_NAME - 1] = 0;
	exe_writeU32(STATE_MONEY, save__amigaGet(&stream, 4));
	exe_writeU16(STATE_UNKNOWN_AE, (uint16_t)save__amigaGet(&stream, 2));

	uint32_t car = save__amigaGet(&stream, 4);
	uint32_t stored = save__amigaGet(&stream, 4);

	/* The free lists and the counts are made anew. */
	(void)save__amigaGet(&stream, 4);
	(void)save__amigaGet(&stream, 2);

	uint32_t spare = save__amigaGet(&stream, 4);

	(void)save__amigaGet(&stream, 4);
	(void)save__amigaGet(&stream, 2);

	game_initRecords(0);
	exe_writeU16(STATE_CAR, save__amigaGetCars(&stream, car, true));
	exe_writeU16(STATE_STORED_CARS, save__amigaGetCars(&stream, stored, false));
	exe_writeU16(STATE_SPARE_PARTS, save__amigaGetParts(&stream, spare));

	for (int count = 0; count < SAVE_AMIGA_COUNTS; count++) {
		int countAt = STATE_UNKNOWN_4970 + count * 2;

		exe_writeU16(
			(uint16_t)countAt, (uint16_t)save__amigaGet(&stream, 2)
		);
	}

	for (int index = 0; index < SAVE_AMIGA_OPPONENTS; index++) {
		int		  record = STATE_ADS + index * STATE_AD_SIZE;
		uint8_t * pAd = exe_data((uint16_t)record);

		exe_writeU16(
			(uint16_t)(record + STATE_AD_CAR),
			(uint16_t)save__amigaIndex(&stream, 2, SAVE_AMIGA_MODELS)
		);
		pAd[STATE_AD_COLOR] =
			(uint8_t)save__amigaIndex(&stream, 1, SAVE_AMIGA_PAINTS);
		pAd[STREET_AD_STATE] = (uint8_t)save__amigaGet(&stream, 1);
		pAd[STREET_AD_RACES] = (uint8_t)save__amigaGet(&stream, 1);
		pAd[STREET_AD_WINS] = (uint8_t)save__amigaGet(&stream, 1);

		unsigned flags = save__amigaGet(&stream, 1);

		pAd[STATE_AD_FLAGS] = (uint8_t)(flags & 0xf);
		pAd[STATE_AD_WEAR] = (uint8_t)(flags >> 4);
		pAd[RACE_AD_NEW_CAR] = (uint8_t)save__amigaGet(&stream, 1);
	}

	calendar_setElapsed(save__amigaGet(&stream, 4));

	int16_t route = save__amigaIndex(&stream, 2, SAVE_AMIGA_ROUTES);

	plat_freeFile(pFile);

	if (stream.failed) {
		return false;
	}

	exe_writeU16(SAVE_AMIGA_ROUTE, (uint16_t)route);

	return true;
}

/** ****************************************************************************
 *
 * \brief	Load a saved game of the mode's own format.
 *
 * \param	pName			File name.
 * \param	pOpened			Output: whether the file was there.
 *
 * \retval	true	Loaded.
 * \retval	false	The file is missing, too short or damaged; the game
 *					state may be partly overwritten.
 *
 * \details	End of LoadGame (Amiga 44:05d0): the car paint is set
 * 			and the road is laid along the saved route. A PC file has the
 * 			King in the PC's paint 0. Mixed mode gives him the Amiga's, as
 * 			in a new game (game__makeAds).
 *
 ******************************************************************************/
static bool save__amigaLoadFile(
	const char * pName,
	bool *		 pOpened
) {
	if (amiga_rules()) {
		if (!save__amigaRead(pName, pOpened)) {
			return false;
		}
	} else {
		if (!save_read(pName, pOpened) || !save__amigaStateFits()) {
			return false;
		}

		uint16_t king = STATE_ADS + STREET_NOBODY * STATE_AD_SIZE;

		*exe_data((uint16_t)(king + STATE_AD_COLOR)) = GAME_AMIGA_LAST_PAINT;
	}

	uint16_t car = exe_readU16(STATE_CAR);

	if (car != 0) {
		video_amigaSetCarPaint(*exe_data((uint16_t)(car + STATE_CAR_PAINT)));
	}

	road_build(exe_readS16(SAVE_AMIGA_ROUTE));

	return true;
}

/** ****************************************************************************
 *
 * \brief	Tell whether the parts of a chain exist.
 *
 * \param	part			DS offset of the first part record, or 0.
 *
 * \retval	true	All are in the parts table.
 * \retval	false	One is not.
 *
 ******************************************************************************/
static bool save__amigaPartsFit(
	uint16_t part
) {
	while (part != 0) {
		if (exe_readU16((uint16_t)(part + STATE_PART_VALUE)) >=
			STATE_PARTS_COUNT) {
			return false;
		}

		part = exe_readU16((uint16_t)(part + STATE_PART_NEXT));
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Tell whether the cars of a chain and their parts exist.
 *
 * \param	car				DS offset of the first car record, or 0.
 * \param	single			true: only this car (the car in use).
 *
 * \retval	true	All models, paints and parts are in their tables.
 * \retval	false	One is not.
 *
 ******************************************************************************/
static bool save__amigaCarsFit(
	uint16_t car,
	bool	 single
) {
	while (car != 0) {
		uint16_t model = exe_readU16((uint16_t)(car + STATE_CAR_MODEL));
		uint8_t	 paint = *exe_data((uint16_t)(car + STATE_CAR_PAINT));

		if (model >= SAVE_AMIGA_MODELS || paint >= SAVE_AMIGA_PAINTS) {
			return false;
		}

		for (int slot = 0; slot < SAVE_AMIGA_PART_SLOTS; slot++) {
			int slotAt = car + STATE_CAR_GEARBOX + slot * 2;

			if (!save__amigaPartsFit(exe_readU16((uint16_t)slotAt))) {
				return false;
			}
		}

		if (single) {
			break;
		}

		car = exe_readU16((uint16_t)(car + STATE_CAR_NEXT));
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Tell whether a game loaded from a PC file can be shown.
 *
 * \retval	true	All models, paints, parts and the route exist.
 * \retval	false	The file is damaged.
 *
 * \details	Not in the original. PC mode trusts its files as the original
 * 			does. The Amiga's screens use these numbers as indexes, so
 * 			mixed mode refuses the same files as save__amigaRead.
 *
 ******************************************************************************/
static bool save__amigaStateFits(void) {
	if (!save__amigaCarsFit(exe_readU16(STATE_CAR), true) ||
		!save__amigaCarsFit(exe_readU16(STATE_STORED_CARS), false) ||
		!save__amigaPartsFit(exe_readU16(STATE_SPARE_PARTS))) {
		return false;
	}

	for (int index = 0; index < SAVE_AMIGA_OPPONENTS; index++) {
		int		 record = STATE_ADS + index * STATE_AD_SIZE;
		uint16_t model = exe_readU16((uint16_t)(record + STATE_AD_CAR));
		uint8_t	 paint = *exe_data((uint16_t)(record + STATE_AD_COLOR));

		if (model >= SAVE_AMIGA_MODELS || paint >= SAVE_AMIGA_PAINTS) {
			return false;
		}
	}

	return exe_readU16(SAVE_AMIGA_ROUTE) < SAVE_AMIGA_ROUTES;
}
