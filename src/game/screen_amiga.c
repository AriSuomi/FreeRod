/** ****************************************************************************
 *
 * \file	screen_amiga.c
 *
 * \brief	Amiga mode: drawing helpers whose Amiga logic differs from
 * 			the PC's (docs/amiga.md, decision 2b).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/screen.h"

#include "game/amiga.h"
#include "game/effects.h"
#include "game/hotdata.h"
#include "game/input.h"
#include "game/globals.h"
#include "game/video.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "game/lib.h"
#include "game/race.h"
#include "game/amigads.h"
#include "game/exe.h"
#include "game/music.h"
#include "game/state.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define SCREEN_SCREENS		 0x30cc
#define SCREEN_RECORD		 20
#define SCREEN_POINTER		 0x19d0
#define SCREEN_POINTER_SIZE	 18			/**< Bytes of a pointer record. */
#define SCREEN_POINTER_ROWS	 6			/**< Record: rows of the shape. */
#define SCREEN_POINTER_TALL	 17			/**< Most rows: the thumbs. */
#define SCREEN_POINTER_X	 8			/**< Record: hot spot column. */
#define SCREEN_POINTER_Y	 10			/**< Record: hot spot row. */
#define SCREEN_STATION		 23			/**< Gas station hotspots. */
#define SCREEN_QUESTION		 32			/**< The manual question. */
#define SCREEN_SCRAP		 0x5c		/**< Message with a sum. */
#define SCREEN_FLAG_PANEL	 0x48		/**< Record: a panel. */
#define SCREEN_FLAG_BUTTON	 0x10		/**< Record: a button. */
#define SCREEN_FLAG_TEXT	 0x180		/**< Record: a text. */
#define SCREEN_FLAG_CENTERED 0x100		/**< Record: in its middle. */
#define SCREEN_STREET		 21			/**< Street hotspots. */
#define SCREEN_SPOTS		 7			/**< Station events 1..6 plus one. */
#define SCREEN_SELL_LABEL	 0x3a1ad9	/**< "Sell it", screen 7 in sales. */
#define SCREEN_NAMES		 17			/**< List of opponents. */
#define SCREEN_NAME_ROWS	 9			/**< Rows of that list. */
#define SCREEN_LOAD			 27			/**< Saved games to load. */
#define SCREEN_SAVE			 29			/**< Slots to save in. */
#define SCREEN_SAVE_FIELD	 16			/**< Record of its name field. */
#define SCREEN_CARET		 5			/**< Units the caret stays on or off. */
#define SCREEN_UNSET		 0xffffffff /**< Label after OpenScreen. */
#define SCREEN_MUSIC_EVENT	 (-40)		/**< Garage: the music button. */
#define SCREEN_MUSIC_STOP	 0x3a1b66	/**< Its label with music on. */
#define SCREEN_MUSIC_START	 0x3a1b73	/**< Its label with music off. */

#define SCREEN_BANKROLL		 0x15e8
#define SCREEN_AD_ROWS		 24
#define SCREEN_STICKERS		 12	   /**< Sticker sheet hotspots. */
#define SCREEN_STICKER_EVENT (-30) /**< Minus the sticker number. */
#define SCREEN_PRICE		 10	   /**< Asking price of a car. */
#define SCREEN_NONE			 (-1)  /**< Text input without a screen. */
#define SCREEN_DATA			 57
#define SCREEN_FONT_BITMAP	 0x1138
#define SCREEN_FONT_LOCATION 0x12d8
#define SCREEN_FONT_SPACING	 0x1448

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

static void screen__amigaButton(
	uint32_t offset,
	uint32_t overrideLabel
);

static plat_ImageHandle screen__amigaPointer(
	int number
);

static int screen__amigaCenter(
	int			 room,
	const char * pText
);

static void screen__amigaStatus(
	uint32_t label
);

static int16_t screen__amigaEvent(
	int						   screen,
	const input_AmigaMessage * pMessage,
	uint32_t *				   pHover
);

static int16_t screen__amigaWait(
	int				 screen,
	plat_ImageHandle pointer,
	int				 number,
	uint32_t *		 pHover,
	uint16_t *		 pKey
);

static int16_t screen__amigaSpotEvent(
	int						   hunk,
	unsigned				   first,
	const input_AmigaMessage * pMessage,
	uint32_t *				   pLabel,
	bool *					   pKeyed
);

static void screen__amigaRefuse(void);

static int16_t screen__amigaEdit(
	int	   screen,
	int	   number,
	int	   left,
	int	   top,
	char * pText,
	int	   limit
);

static void screen__amigaField(
	int			 left,
	int			 top,
	int			 width,
	const char * pText,
	bool		 caret
);

static bool screen__amigaType(
	char *	 pText,
	int		 limit,
	uint16_t key,
	bool	 numeric
);

static void screen__amigaSlot(
	uint32_t	 base,
	int			 row,
	const char * pName,
	uint8_t		 color
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/
static int	screen__statusLeft = 88;
static int	screen__statusWidth = 160;
static bool screen__seeCar;
static bool screen__noFix;	 /**< No Fix it button on 25 and 26. */
static int	screen__timeout; /**< Units of a wait, 0: no limit. */
static int	screen__ticks;	 /**< Mixed mode: PC ticks in its place. */
static bool screen__selling; /**< Screen 7 offers "Sell it". */
static int	screen__hood[7][4];
static int	screen__rows[SCREEN_AD_ROWS][3];

static plat_ImageHandle screen__pollPointer; /**< Pointer kept by polls. */
static uint32_t			screen__listLabel;	 /**< Status label of lists. */

/** Status label of polls. */
static uint32_t screen__pollHover = SCREEN_UNSET;

/**
 * A key picked the last hotspot of screen_amigaSelect (57:3a90 not 0).
 */
static bool screen__keyed;

/** Station or street records by event: on, left, top, right, bottom. */
static int screen__spots[SCREEN_SPOTS][5];

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Create a sprite with transparent color zero.
 *
 * \param	index			Library index.
 *
 * \return	Image handle, or zero on failure.
 *
 ******************************************************************************/
plat_ImageHandle screen_amigaMasked(
	int index
) {
	const lib_Resource * pResource = lib_get(index);

	if (!pResource) {
		return 0;
	}

	uint8_t * pPixels = malloc((size_t)pResource->width * pResource->height);

	plat_ImageHandle image = 0;

	if (pPixels && lib_decodePixels(index, pPixels)) {
		image = plat_imageCreate(
			pResource->name,
			pResource->width,
			pResource->height,
			pPixels,
			true
		);
	}

	free(pPixels);

	return image;
}

/** ****************************************************************************
 *
 * \brief	Put the pointer image at the mouse position.
 *
 * \param	pointer			Pointer image.
 * \param	number			Pointer record of the image (57:19d0).
 *
 ******************************************************************************/
static void screen__amigaCursor(
	plat_ImageHandle pointer,
	int				 number
) {
	unsigned record = SCREEN_POINTER + SCREEN_POINTER_SIZE * (unsigned)number;
	int16_t	 left;
	int16_t	 top;

	input_amigaPointer(&left, &top);
	left += (int16_t)amiga_readU16(SCREEN_DATA, record + SCREEN_POINTER_X);
	top += (int16_t)amiga_readU16(SCREEN_DATA, record + SCREEN_POINTER_Y);
	plat_setCursor(
		pointer,
		0,
		amiga_readU16(SCREEN_DATA, record + SCREEN_POINTER_ROWS),
		left,
		top
	);
}

/** ****************************************************************************
 *
 * \brief	Wait for vertical blanks.
 *
 * \param	count			Vertical blanks to wait for.
 *
 * \details	Port of WaitRetraces (Amiga 3:06bc): graphics.library WaitTOF
 * 			count times, so a step is a frame of the Amiga display (1/60
 * 			or 1/50 s), where the PC port waits a 72.8 Hz tick. The
 *			pointer is a sprite, so that of open polls follows the mouse.
 *
 ******************************************************************************/
void screen_amigaWaitRetraces(
	int16_t count
) {
	for (int16_t index = 0; index < count; index++) {
		if (screen__pollPointer && video_amigaPointer) {
			screen__amigaCursor(screen__pollPointer, video_amigaPointer);
		}
		input_amigaWaitFrame();
	}
}

/** ****************************************************************************
 *
 * \brief	Wait for dos.library Delay ticks with the pointer on.
 *
 * \param	ticks			Ticks of 1/50 s.
 *
 * \details	For the pauses of the effects. The pointer is a sprite of the
 * 			original and follows the mouse while the game stands still.
 *
 ******************************************************************************/
void screen_amigaDelay(
	int16_t ticks
) {
	int16_t			 frames = video_amigaDelayFrames(ticks);
	plat_ImageHandle pointer = 0;

	if (!screen__pollPointer && video_amigaPointer) {
		pointer = screen__amigaPointer(video_amigaPointer);
		screen__pollPointer = pointer;
	}

	screen_amigaWaitRetraces(frames);

	if (pointer) {
		screen__pollPointer = 0;
		plat_setCursor(0, 0, 0, 0, 0);
		plat_imageDestroy(pointer);
	}
}

/** ****************************************************************************
 *
 * \brief	Measure or draw a string from the Amiga font.
 *
 * \param	left			First column, negative to measure only.
 * \param	top				First row.
 * \param	pText			Text in the Amiga character set.
 * \param	color			Foreground pen.
 *
 * \return	Width in pixels.
 *
 * \details	Text subset of EgaDrawText (Amiga 7:02fc) and
 * 			PC_1f38_17c8 (Amiga 7:0376). Move adds five to the row,
 * 			the font baseline. Glyphs share eight 52-byte rows.
 *
 ******************************************************************************/
int screen_amigaText(
	int			 left,
	int			 top,
	const char * pText,
	uint8_t		 color
) {
	int				width = 0;
	const uint8_t * pRows =
		amiga_data(SCREEN_DATA, SCREEN_FONT_BITMAP, 8 * 52);

	while (*pText) {
		unsigned ch = (unsigned char)*pText++;
		unsigned index = ch >= 32 && ch <= 122 ? ch - 32 : 91;
		unsigned offset = SCREEN_FONT_LOCATION + index * 4;
		int		 start = amiga_readU16(SCREEN_DATA, offset);
		int		 bits = amiga_readU16(SCREEN_DATA, offset + 2);

		if (left >= 0 && pRows && start + bits <= 52 * 8) {
			for (int row = 0; row < 8; row++) {
				for (int col = 0; col < bits; col++) {
					int bit = start + col;

					if (pRows[row * 52 + bit / 8] & (0x80 >> (bit % 8))) {
						int pixel = left + width + col;

						plat_fillRect(pixel, top + row, 1, 1, color);
					}
				}
			}
		}

		unsigned spacing = SCREEN_FONT_SPACING + index * 2;

		width += amiga_readU16(SCREEN_DATA, spacing);
	}

	return width;
}

/** ****************************************************************************
 *
 * \brief	Decode the two interleaved sprite planes.
 *
 * \param	number			Pointer record, 1..6.
 *
 * \return	Pointer image, or zero on failure.
 *
 * \details	Shape part of AmigaSetPointer (Amiga 8:0b82).
 *
 ******************************************************************************/
static plat_ImageHandle screen__amigaPointer(
	int number
) {
	uint8_t	 pixels[16 * SCREEN_POINTER_TALL];
	unsigned record = SCREEN_POINTER + 18 * (unsigned)number;
	uint32_t address = amiga_readU32(SCREEN_DATA, record);
	unsigned rows = amiga_readU16(SCREEN_DATA, record + 6);

	if (!rows || rows > SCREEN_POINTER_TALL) {
		return 0;
	}

	for (unsigned row = 0; row < rows; row++) {
		unsigned offset = (address & 0xffff) + 4 + row * 4;
		int		 hunk = (int)(address >> 16) - 1;
		unsigned low = amiga_readU16(hunk, offset);
		unsigned high = amiga_readU16(hunk, offset + 2);

		for (unsigned col = 0; col < 16; col++) {
			unsigned shift = 15 - col;
			unsigned pen = ((low >> shift) & 1) + 2 * ((high >> shift) & 1);

			pixels[row * 16 + col] = (uint8_t)(pen ? 16 + pen : 0);
		}
	}

	return plat_imageCreate(NULL, 16, (int)rows, pixels, true);
}

/** ****************************************************************************
 *
 * \brief	Find where a centered text starts.
 *
 * \param	room			Width of the place.
 * \param	pText			Text.
 *
 * \return	Distance from the left edge, negative for a wider text.
 *
 * \details	FUN_000502ca (Amiga 4:02ca) and ShowStatus (Amiga 2:0088)
 *			shift right by one, which rounds down. The arrows of the
 *			lists are a pixel wider than their buttons, so they start a
 *			pixel before them.
 *
 ******************************************************************************/
static int screen__amigaCenter(
	int			 room,
	const char * pText
) {
	int gap = room - screen_amigaText(-1, 0, pText, 0);

	return (gap < 0 ? gap - 1 : gap) / 2;
}

/** ****************************************************************************
 *
 * \brief	Center the current hotspot label on the status line.
 *
 * \param	label			Relocated text address, a sticker number
 *							(1..8), or zero to clear.
 *
 * \details	Port of the centered case of ShowStatus (Amiga 2:0088).
 *			Sticker names live outside the hunks, so the elements of
 *			screen 12 that AmigaStickerElements (45:0cd6) points at
 *			them pass the sticker number instead of an address.
 *
 ******************************************************************************/
static void screen__amigaStatus(
	uint32_t label
) {
	const char * pName = NULL;

	if (label) {
		pName = label <= HOTDATA_AMIGA_STICKER_COUNT
			? hotdata_amigaStickerName((int)label)
			: (const char *)amiga_data(
				  (int)(label >> 16) - 1, label & 0xffff, 32
			  );

		if (pName && !memchr(pName, 0, 32)) {
			pName = NULL;
		}
	}
	screen_amigaShowStatus(pName);
}

/** ****************************************************************************
 *
 * \brief	Center a text on the status line.
 *
 * \param	pText			Text, or NULL to clear the line.
 *
 * \details	Port of the centered case of ShowStatus (Amiga 2:0088).
 *
 ******************************************************************************/
void screen_amigaShowStatus(
	const char * pText
) {
	plat_fillRect(
		screen__statusLeft,
		191,
		320 - screen__statusLeft,
		8,
		video_amigaStatusColors[1]
	);

	if (pText) {
		int left = screen__statusLeft +
			screen__amigaCenter(screen__statusWidth, pText);

		screen_amigaText(left, 191, pText, video_amigaStatusColors[0]);
	}
}

/** ****************************************************************************
 *
 * \brief	Clear the status line and center its texts on the screen.
 *
 * \details	Port of InitStatusLine (Amiga 8:0e00).
 *
 ******************************************************************************/
void screen_amigaInitStatus(void) {
	screen__statusLeft = 88;
	screen__statusWidth = 160;
	plat_fillRect(0, 190, PLAT_WIDTH, 10, video_amigaStatusColors[1]);
}

/** ****************************************************************************
 *
 * \brief	The width of the status line right of the bankroll.
 *
 * \return	Pixels.
 *
 ******************************************************************************/
int screen_amigaStatusWidth(void) {
	return screen__statusWidth;
}

/** ****************************************************************************
 *
 * \brief	Set a hood hotspot, with zero width disabling the control.
 *
 * \param	slot			Bolt index or six for the wires.
 * \param	left			First column.
 * \param	top				First row.
 * \param	width			Width in pixels.
 * \param	height			Height in pixels.
 *
 * \details	Port of PC_1f38_40ca (Amiga 00200c6c). Keep the original
 *			action and raw key together even when a part is absent.
 *
 ******************************************************************************/
void screen_amigaHoodBox(
	int slot,
	int left,
	int top,
	int width,
	int height
) {
	int * pBox = screen__hood[slot];

	pBox[0] = left;
	pBox[1] = top;
	pBox[2] = left + width;
	pBox[3] = top + height;
}

/** ****************************************************************************
 *
 * \brief	Match a raw key or the pointer against a screen.
 *
 * \param	screen			Descriptor table index.
 * \param	pMessage		Window message.
 * \param	pHover			Current status label.
 *
 * \return	Selected event, or zero to keep waiting.
 *
 * \details	Hotspot parts of OpenScreen (Amiga 4:05bc), FindHotspot
 * 			(Amiga 4:018c) and FUN_0005026e (Amiga 4:026e). The last
 * 			record has bit one set. Right and bottom are exclusive.
 *			PC_1000_68b3 (Amiga 45:02da) and PC_1000_68e8 (Amiga
 *			45:031c) disable or place garage events 9 through 13.
 *
 ******************************************************************************/
static int16_t screen__amigaEvent(
	int						   screen,
	const input_AmigaMessage * pMessage,
	uint32_t *				   pHover
) {
	if (screen == SCREEN_NONE) {
		bool click = pMessage->messageClass == INPUT_AMIGA_IDCMP_MOUSEBUTTONS &&
			pMessage->code == INPUT_AMIGA_SELECTDOWN;

		return click ? 1003 : 0;
	}

	uint32_t entry = SCREEN_SCREENS + screen * 4;
	uint32_t list = amiga_readU32(SCREEN_DATA, entry);
	int		 hunk = (int)(list >> 16) - 1;
	bool	 key = pMessage->messageClass == INPUT_AMIGA_IDCMP_RAWKEY;
	uint32_t label = 0;
	int16_t	 event = 0;
	bool	 placed = screen == SCREEN_STATION || screen == SCREEN_STREET;

	if (placed) {
		bool keyed = false;

		event = screen__amigaSpotEvent(
			hunk, list & 0xffff, pMessage, &label, &keyed
		);
		if (keyed) {
			return event;
		}
	}
	for (unsigned offset = list & 0xffff; !placed; offset += SCREEN_RECORD) {
		const uint8_t * pItem = amiga_data(hunk, offset, SCREEN_RECORD);

		if (!pItem) {
			break;
		}

		int slot = (int)(offset - (list & 0xffff)) / SCREEN_RECORD;
		if (screen == 5 && slot == 1 && !screen__seeCar) {
			continue;
		}
		if (screen__noFix && slot == 1) {
			continue;
		}
		if (screen == 4 && slot >= 1 && slot <= SCREEN_AD_ROWS) {
			const int * pRow = screen__rows[slot - 1];
			if (!key && pMessage->mouseLeft >= 64 &&
				pMessage->mouseLeft < 256 && pMessage->mouseTop >= pRow[0] &&
				pMessage->mouseTop < pRow[1]) {
				event = (int16_t)pRow[2];
				break;
			}
			continue;
		}
		int16_t	 action = (int16_t)amiga_readU16(hunk, offset + 8);
		bool	 part = screen == 0 && action >= 9 && action <= 13;
		bool	 bolt = screen == 13 && action > 0;
		uint16_t car = part || bolt ? exe_readU16(STATE_CAR) : 0;
		bool	 enabled = (pItem[1] & 1) != 0;
		if (part) {
			enabled = car != 0;
		} else if (bolt) {
			enabled = car && exe_readU16((uint16_t)(car + STATE_CAR_GEARBOX));
		}
		const int * pHood = NULL;
		if (screen == 15 && (action == -13 || (action >= 1 && action <= 6))) {
			pHood = screen__hood[action == -13 ? 6 : action - 1];
			enabled = pHood[2] > pHood[0];
		}
		if (enabled) {
			if (key && !(pMessage->code & INPUT_AMIGA_KEY_UP) &&
				(screen == 6 || pMessage->code == pItem[18] ||
				 pMessage->code == pItem[19])) {
				screen__keyed = true;
				return action;
			}

			int left = (int16_t)amiga_readU16(hunk, offset + 10);
			int top = (int16_t)amiga_readU16(hunk, offset + 12);
			int right = (int16_t)amiga_readU16(hunk, offset + 14);
			int bottom = (int16_t)amiga_readU16(hunk, offset + 16);

			if (pHood) {
				left = pHood[0];
				top = pHood[1];
				right = pHood[2];
				bottom = pHood[3];
			} else if (part) {
				static const int boxes[] = { 2, 3, 0, 4, 1 };

				int model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));
				int at = STATE_MODEL_HOTSPOTS + model * 20;
				int box = at + boxes[action - 9] * 4;

				const uint8_t * pBox = exe_data((uint16_t)box);

				left = exe_readS16(STATE_CAR_LEFT) + pBox[0];
				top = exe_readS16(STATE_CAR_TOP) + pBox[1];
				right = left + pBox[2];
				bottom = top + pBox[3];
			}

			if (pMessage->mouseLeft >= left && pMessage->mouseLeft < right &&
				pMessage->mouseTop >= top && pMessage->mouseTop < bottom) {
				label = amiga_readU32(hunk, offset + 2);
				if (screen == 0 && action == SCREEN_MUSIC_EVENT) {
					/* FUN_002e04d2 (Amiga 45:04d2) sets the label. */
					label = music_amigaOn() ? SCREEN_MUSIC_STOP
											: SCREEN_MUSIC_START;
				}
				int sticker = SCREEN_STICKER_EVENT - action;
				if (screen == SCREEN_STICKERS && sticker >= 1 &&
					sticker <= HOTDATA_AMIGA_STICKER_COUNT) {
					label = (uint32_t)sticker;
				}
				event = action;
				if (!key) {
					break;
				}
			}
		}

		if (pItem[1] & 2) {
			break;
		}
	}

	if (pMessage->messageClass == INPUT_AMIGA_IDCMP_MOUSEBUTTONS &&
		pMessage->code == INPUT_AMIGA_SELECTDOWN && event) {
		return event;
	}

	if (screen == 7 || screen == 9 || screen == SCREEN_NAMES) {
		uint32_t row = event > 0 ? (uint32_t)event : 0;

		if (screen == 7 && event == -3 && screen__selling) {
			label = SCREEN_SELL_LABEL;
		}
		if (label != screen__listLabel) {
			screen__amigaStatus(label);
			screen__listLabel = label;
		}
		if (*pHover != row) {
			*pHover = row;
			return 1004;
		}
		return 0;
	}

	/* Typing a name leaves the marked row and the label alone. */
	if (screen == SCREEN_SAVE && key) {
		return 0;
	}

	if (screen == SCREEN_LOAD || screen == SCREEN_SAVE) {
		int row = screen == SCREEN_LOAD ? event : -event;

		if (label != screen__listLabel) {
			screen__amigaStatus(label);
			screen__listLabel = label;
		}

		/* The buttons are the other sign or above the rows. */
		*pHover = row > 0 ? (uint32_t)row : 0;
		return 0;
	}

	if (label != *pHover) {
		screen__amigaStatus(label);
		*pHover = label;
	}

	return 0;
}

/** ****************************************************************************
 *
 * \brief	Wait for a selection or a text input event.
 *
 * \param	screen			Descriptor table index.
 * \param	pointer			Pointer image.
 * \param	number			Pointer record of the image (57:19d0).
 * \param	pHover			Current status label.
 * \param	pKey			Text key output, NULL for selection only.
 *
 * \return	The selected event number.
 *
 * \details	Port of WaitEvent(1) (Amiga 19:01c6) for the manual
 * 			question and WaitEvent(5) for text. Each unit takes six signals
 * 			and moves the game's clock on; mixed mode has the PC's clock
 * 			and its ticks (screen__ticks) where a rule sets the time.
 * 			A click beside the hotspots ends a text wait without a key.
 * 			Only the loop of AskManualQuestion (50:0000) cycles colors, once
 * 			a unit while the music is on.
 *
 ******************************************************************************/
static int16_t screen__amigaWait(
	int				 screen,
	plat_ImageHandle pointer,
	int				 number,
	uint32_t *		 pHover,
	uint16_t *		 pKey
) {
	int		 signals = 0;
	int		 timeouts = 0;
	uint32_t started = globals_ticks;

	uint32_t mouse =
		INPUT_AMIGA_IDCMP_MOUSEMOVE | INPUT_AMIGA_IDCMP_MOUSEBUTTONS;

	if (!pKey) {
		input_amigaModifyIdcmp(INPUT_AMIGA_IDCMP_RAWKEY | mouse);
	}

	for (;;) {
		input_AmigaMessage message;

		while (input_amigaGetMessage(&message)) {
			int16_t event = screen__amigaEvent(
				screen, &message, pHover
			);

			if (pKey && message.messageClass == INPUT_AMIGA_IDCMP_RAWKEY &&
				!(message.code & INPUT_AMIGA_KEY_UP)) {
				*pKey = input_amigaKeyCode(message.code);
				return event ? event : 1003;
			}
			if (pKey &&
				message.messageClass == INPUT_AMIGA_IDCMP_MOUSEBUTTONS &&
				message.code == INPUT_AMIGA_SELECTDOWN && !event) {
				return 1003;
			}

			if (event) {
				return event;
			}
		}

		screen__amigaCursor(pointer, number);
		input_amigaWaitSignal();
		input_amigaNullEvent();

		if (screen__ticks &&
			globals_ticks - started >= (uint32_t)screen__ticks) {
			return 0;
		}

		if (++signals % 6 == 0) {
			if (amiga_rules()) {
				globals_gameTime++;
			}

			if (pKey) {
				int units = screen__timeout ? screen__timeout : SCREEN_CARET;

				if (signals == 6 * units) {
					return 0;
				}
				continue;
			}
			if (screen__timeout && !screen__ticks &&
				++timeouts == screen__timeout) {
				return 0;
			}
			signals = 0;

			if (screen == SCREEN_QUESTION && !input_amigaEffectsOff() &&
				music_amigaOn()) {
				video_amigaCycleColors();
			}
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Whether a key picked the last hotspot of screen_amigaSelect.
 *
 * \return	False for a click.
 *
 * \details	MainLoop (Amiga 48:09ae) tests 57:3a90, the key of WaitEvent,
 * 			as the input handler has seen the key M already.
 *
 ******************************************************************************/
bool screen_amigaKeyed(void) {
	return screen__keyed;
}

/** ****************************************************************************
 *
 * \brief	Select a hotspot with the screen pointer.
 *
 * \param	screen			Descriptor table index.
 *
 * \return	Selected event.
 *
 * \details	OpenScreen (Amiga 4:05bc) sets 57:496e to 32000, so an old
 *			label stays on the status line until the first message.
 *
 ******************************************************************************/
int16_t screen_amigaSelect(
	int screen
) {
	if (screen == SCREEN_QUESTION) {
		screen__statusLeft = 88;
		screen__statusWidth = 160;
	}

	/* List screens keep the marked row here, the others the label. */
	bool rows = screen == 7 || screen == 9 || screen == SCREEN_NAMES;

	screen__listLabel = SCREEN_UNSET;
	screen__keyed = false;

	uint32_t		 hover = rows ? 0 : SCREEN_UNSET;
	int				 number = video_amigaPointer;
	plat_ImageHandle pointer = screen__amigaPointer(number);
	int16_t			 event =
		screen__amigaWait(screen, pointer, number, &hover, NULL);

	input_amigaModifyIdcmp(0);
	plat_setCursor(0, 0, 0, 0, 0);
	plat_imageDestroy(pointer);
	return event;
}

/** ****************************************************************************
 *
 * \brief	Wait a limited time for a hotspot and keep the messages on.
 *
 * \param	screen			Descriptor table index.
 * \param	units			Six signals per unit.
 * \param	ticks			The PC's limit for mixed mode, 0: units there, too.
 *
 * \return	Selected event, or zero when the time is up.
 *
 * \details	WaitEvent(units) while 57:3a8e is clear (Amiga 19:01c6):
 *			the window keeps its message classes between calls, so
 *			clicks during the caller's drawing are not lost.
 *			screen_amigaPollEnd closes the window messages. OpenScreen
 *			(4:05bc) sets 57:496e to 32000, so an old label stays until
 *			the first message.
 *
 ******************************************************************************/
int16_t screen_amigaPoll(
	int screen,
	int units,
	int ticks
) {
	if (!screen__pollPointer) {
		screen__pollPointer = screen__amigaPointer(video_amigaPointer);
	}
	screen__timeout = units;
	screen__ticks = amiga_rules() ? 0 : ticks;

	int16_t event = screen__amigaWait(
		screen,
		screen__pollPointer,
		video_amigaPointer,
		&screen__pollHover,
		NULL
	);

	screen__timeout = 0;
	screen__ticks = 0;
	return event;
}

/** ****************************************************************************
 *
 * \brief	Wait once for a hotspot and drop what comes afterwards.
 *
 * \param	screen			Descriptor table index.
 * \param	units			Six signals per unit, at least 1.
 * \param	ticks			The PC's limit for mixed mode, 0: units there, too.
 *
 * \return	Selected event, or zero when the time is up.
 *
 * \details	OpenScreen (Amiga 4:05bc), WaitEvent (19:01c6) and
 *			CloseScreen while 57:3a8e is set: the window has no
 *			messages between two waits, so input during the caller's
 *			drawing is lost. OpenScreen sets 57:496e to 32000, so the
 *			first message writes the status line again.
 *
 ******************************************************************************/
int16_t screen_amigaWaitOnce(
	int screen,
	int units,
	int ticks
) {
	uint32_t		 hover = SCREEN_UNSET;
	int				 number = video_amigaPointer;
	plat_ImageHandle pointer = screen__amigaPointer(number);

	screen__timeout = units;
	screen__ticks = amiga_rules() ? 0 : ticks;

	int16_t event = screen__amigaWait(screen, pointer, number, &hover, NULL);

	screen__timeout = 0;
	screen__ticks = 0;
	input_amigaModifyIdcmp(0);
	plat_setCursor(0, 0, 0, 0, 0);
	plat_imageDestroy(pointer);

	return event;
}

/** ****************************************************************************
 *
 * \brief	End the polls of screen_amigaPoll.
 *
 * \details	FUN_0014018c (Amiga 19:018c) after 57:3a8e is set again.
 *
 ******************************************************************************/
void screen_amigaPollEnd(void) {
	input_amigaModifyIdcmp(0);
	plat_setCursor(0, 0, 0, 0, 0);
	plat_imageDestroy(screen__pollPointer);
	screen__pollPointer = 0;
	screen__pollHover = SCREEN_UNSET;
}

/** ****************************************************************************
 *
 * \brief	Load the pointer of the next polls after a change.
 *
 * \details	Shape part of AmigaSetPointer (Amiga 8:0b82) for screens
 *			that call video_amigaSetPointer between polls.
 *
 ******************************************************************************/
void screen_amigaPollPointer(void) {
	plat_imageDestroy(screen__pollPointer);
	screen__pollPointer = screen__amigaPointer(video_amigaPointer);
}

/** ****************************************************************************
 *
 * \brief	Switch off every hotspot of the gas station.
 *
 * \details	Port of PC_1000_b456 (Amiga 54:0000), which clears bit 0
 *			of the records of screen 23. The callers clear the event
 *			flags themselves.
 *
 ******************************************************************************/
void screen_amigaSpotsOff(void) {
	for (int action = 0; action < SCREEN_SPOTS; action++) {
		screen__spots[action][0] = 0;
	}
}

/** ****************************************************************************
 *
 * \brief	Place and switch on a hotspot of the gas station.
 *
 * \param	action			Event of the record (1..6).
 * \param	left			Left edge.
 * \param	top				Top edge.
 * \param	width			Width.
 * \param	height			Height.
 *
 * \details	Port of PC_1000_b49c (Amiga 54:002c). The records keep
 *			their bounds when they are switched off. PC_1000_b425
 *			(Amiga 4:0772) then sorts the records by left and top
 *			edge; screen__amigaSpotEvent searches them in that order.
 *
 ******************************************************************************/
void screen_amigaSpot(
	int action,
	int left,
	int top,
	int width,
	int height
) {
	if (action <= 0 || action >= SCREEN_SPOTS) {
		return;
	}
	screen_amigaSpotEdges(
		action, left, top, left + width - 1, top + height - 1
	);
}

/** ****************************************************************************
 *
 * \brief	Place and switch on a hotspot by its edges.
 *
 * \param	action			Event of the record (1..6).
 * \param	left			Left edge.
 * \param	top				Top edge.
 * \param	right			Right edge, exclusive.
 * \param	bottom			Bottom edge, exclusive.
 *
 * \details	PC_1000_a0f8 (Amiga 43:0ebe) writes the records of screen
 *			21 this way; see screen__amigaSpotEvent for the order.
 *
 ******************************************************************************/
void screen_amigaSpotEdges(
	int action,
	int left,
	int top,
	int right,
	int bottom
) {
	if (action <= 0 || action >= SCREEN_SPOTS) {
		return;
	}
	screen__spots[action][0] = 1;
	screen__spots[action][1] = left;
	screen__spots[action][2] = top;
	screen__spots[action][3] = right;
	screen__spots[action][4] = bottom;
}

/** ****************************************************************************
 *
 * \brief	Match a key or the pointer against placed hotspots.
 *
 * \param	hunk			Hunk of the records.
 * \param	first			Offset of the first record.
 * \param	pMessage		Window message.
 * \param	pLabel			Receives the status label under the pointer.
 * \param	pKeyed			Set when a key selected the event.
 *
 * \return	Event under the pointer or of the key, or zero.
 *
 * \details	FindHotspot (Amiga 4:018c) over screen 23 or 21 with the bits
 *			and bounds of screen_amigaSpot, in the order PC_1000_b425
 *			(Amiga 4:0772) sorts them: by left, then top edge.
 *			PC_1000_b49c stores left + width - 1 and top + height - 1,
 *			and FindHotspot takes them as exclusive edges, as for every
 *			screen.
 *
 ******************************************************************************/
static int16_t screen__amigaSpotEvent(
	int						   hunk,
	unsigned				   first,
	const input_AmigaMessage * pMessage,
	uint32_t *				   pLabel,
	bool *					   pKeyed
) {
	unsigned order[SCREEN_SPOTS];
	int		 count = 0;
	bool	 key = pMessage->messageClass == INPUT_AMIGA_IDCMP_RAWKEY;
	int16_t	 event = 0;

	for (unsigned offset = first; count < SCREEN_SPOTS;
		 offset += SCREEN_RECORD) {
		const uint8_t * pItem = amiga_data(hunk, offset, SCREEN_RECORD);

		if (!pItem) {
			break;
		}

		int action = (int16_t)amiga_readU16(hunk, offset + 8);
		int place = count++;

		if (action <= 0 || action >= SCREEN_SPOTS) {
			action = 0;
		}
		while (place > 0) {
			int other = (int16_t)amiga_readU16(hunk, order[place - 1] + 8);

			if (other <= 0 || other >= SCREEN_SPOTS) {
				other = 0;
			}

			const int * pMine = screen__spots[action];
			const int * pTheirs = screen__spots[other];

			if (pTheirs[1] < pMine[1] ||
				(pTheirs[1] == pMine[1] && pTheirs[2] <= pMine[2])) {
				break;
			}
			order[place] = order[place - 1];
			place--;
		}
		order[place] = offset;
		if (pItem[1] & 2) {
			break;
		}
	}

	for (int index = 0; index < count; index++) {
		unsigned		offset = order[index];
		const uint8_t * pItem = amiga_data(hunk, offset, SCREEN_RECORD);
		int16_t			action = (int16_t)amiga_readU16(hunk, offset + 8);

		if (action <= 0 || action >= SCREEN_SPOTS ||
			!screen__spots[action][0]) {
			continue;
		}
		if (key && !(pMessage->code & INPUT_AMIGA_KEY_UP) &&
			(pMessage->code == pItem[18] || pMessage->code == pItem[19])) {
			*pKeyed = true;
			return action;
		}

		const int * pSpot = screen__spots[action];

		if (pMessage->mouseLeft >= pSpot[1] &&
			pMessage->mouseLeft < pSpot[3] && pMessage->mouseTop >= pSpot[2] &&
			pMessage->mouseTop < pSpot[4]) {
			*pLabel = amiga_readU32(hunk, offset + 2);
			event = action;
			if (!key) {
				break;
			}
		}
	}
	return event;
}

/** ****************************************************************************
 *
 * \brief	Draw a framed button with its centered label.
 *
 * \param	offset			Descriptor in hunk 57.
 * \param	overrideLabel	Alternate text address or zero.
 *
 * \details	Button case of FUN_000502ca (Amiga 4:02ca) and
 * 			DrawFrame (Amiga 7:015c).
 *
 ******************************************************************************/
static void screen__amigaButton(
	uint32_t offset,
	uint32_t overrideLabel
) {
	uint32_t	 label = amiga_readU32(SCREEN_DATA, offset + 2);
	const char * pText = amigads_text(overrideLabel ? overrideLabel : label);
	int			 left = amiga_readU16(SCREEN_DATA, offset + 10) + 1;
	int			 top = amiga_readU16(SCREEN_DATA, offset + 12) + 1;
	int			 width = amiga_readU16(SCREEN_DATA, offset + 14) - left - 1;
	int			 height = amiga_readU16(SCREEN_DATA, offset + 16) - top - 1;

	video_amigaUiColors((int16_t)amiga_readU16(SCREEN_DATA, offset + 6));
	plat_fillRect(left - 3, top - 3, width + 6, height + 6, globals_fillColor);
	plat_fillRect(
		left - 2, top - 2, width + 4, height + 4, video_amigaUiColor3
	);
	plat_fillRect(left - 1, top - 1, width + 2, height + 2, globals_fillColor);
	if (pText) {
		left += screen__amigaCenter(width, pText);
		top += (height - 8) / 2;
		screen_amigaText(left, top, pText, globals_textColor);
	}
}

/** ****************************************************************************
 *
 * \brief	Display the Amiga bankroll and reserve its status area.
 *
 * \details	Port of ShowStatusTitle (Amiga 2:01b8) and the display
 *			part of AddMoney (Amiga 2:015c).
 *
 ******************************************************************************/
void screen_amigaBankroll(void) {
	uint8_t		 ink = video_amigaStatusColors[0];
	const char * pTitle =
		amigads_text(amiga_readU32(SCREEN_DATA, SCREEN_BANKROLL));
	char amount[16];

	plat_fillRect(0, 190, 320, 10, video_amigaStatusColors[1]);
	int left = (screen_amigaText(0, 191, pTitle ? pTitle : "", ink) + 7) & ~7;

	snprintf(
		amount, sizeof amount, "%lu", (unsigned long)exe_readU32(STATE_MONEY)
	);
	screen__statusLeft = left + screen_amigaText(left, 191, amount, ink);
	screen__statusWidth = 320 - screen__statusLeft;
}

/** ****************************************************************************
 *
 * \brief	Set the vertical bounds and event of a screen 4 row.
 *
 * \param	row				Zero-based slot.
 * \param	first			Top row.
 * \param	end				Exclusive bottom.
 * \param	event			Listing number or zero.
 *
 ******************************************************************************/
void screen_amigaAdRow(
	int row,
	int first,
	int end,
	int event
) {
	if (row >= 0 && row < SCREEN_AD_ROWS) {
		screen__rows[row][0] = first;
		screen__rows[row][1] = end;
		screen__rows[row][2] = event;
	}
}

/** ****************************************************************************
 *
 * \brief	Draw screen 5 over the current listings.
 *
 * \param	pTitle			Name of the item.
 * \param	pPrice			Purchase question.
 * \param	car				Enable the preview button.
 *
 * \details	Frame and label cases of FUN_000502ca (Amiga 4:02ca).
 *
 ******************************************************************************/
void screen_amigaBuy(
	const char * pTitle,
	const char * pPrice,
	bool		 car
) {
	uint32_t base = amiga_readU32(SCREEN_DATA, SCREEN_SCREENS + 5 * 4) & 0xffff;
	screen__seeCar = car;
	video_amigaUiColors(1);
	plat_fillRect(34, 97, 252, 46, globals_fillColor);
	plat_fillRect(35, 98, 250, 44, video_amigaUiColor3);
	plat_fillRect(36, 99, 248, 42, globals_fillColor);
	for (int item = car ? 1 : 2; item <= 3; item++) {
		screen__amigaButton(base + item * SCREEN_RECORD, 0);
	}
	video_amigaUiColors(5);
	for (int line = 0; line < 2; line++) {
		const char * pText = line ? pPrice : pTitle;
		int			 left = screen__amigaCenter(320, pText);
		screen_amigaText(left, 101 + 10 * line, pText, globals_textColor);
	}
}

/** ****************************************************************************
 *
 * \brief	Edit a name in the first field of a screen.
 *
 * \param	screen			Descriptor table index.
 * \param	pText			Name buffer, limit + 1 bytes.
 * \param	limit			Maximum number of characters.
 *
 * \return	Negative button event or zero for Return.
 *
 * \details	Port of InputScreen (Amiga 28:0460).
 *
 ******************************************************************************/
int16_t screen_amigaInput(
	int	   screen,
	char * pText,
	int	   limit
) {
	uint32_t field = amiga_readU32(SCREEN_DATA, SCREEN_SCREENS + screen * 4);
	uint32_t offset = field & 0xffff;
	if (screen == SCREEN_PRICE) {
		offset += 5 * SCREEN_RECORD;
	}
	int left = amiga_readU16(SCREEN_DATA, offset + 10);
	int top = amiga_readU16(SCREEN_DATA, offset + 12);

	for (uint32_t item = field & 0xffff;; item += SCREEN_RECORD) {
		uint16_t flags = amiga_readU16(SCREEN_DATA, item);

		if ((flags & 0xffd8) == 0x10) {
			screen__amigaButton(item, 0);
		}
		if (!flags || (flags & 2)) {
			break;
		}
	}

	video_amigaUiColors((int16_t)amiga_readU16(SCREEN_DATA, offset + 6));

	return screen__amigaEdit(
		screen, video_amigaPointer, left, top, pText, limit
	);
}

/** ****************************************************************************
 *
 * \brief	Draw the text of an input field.
 *
 * \param	left			First column.
 * \param	top				First row.
 * \param	width			Width of the field, saved on page 1.
 * \param	pText			The text.
 * \param	caret			Draw the caret after it.
 *
 ******************************************************************************/
static void screen__amigaField(
	int			 left,
	int			 top,
	int			 width,
	const char * pText,
	bool		 caret
) {
	plat_copyRect(1, 0, left, top, width, 8);

	int advance = screen_amigaText(left, top, pText, globals_textColor);

	if (caret) {
		plat_fillRect(left + advance, top, 1, 8, globals_textColor);
	}
}

/** ****************************************************************************
 *
 * \brief	Sound the tones for a refused key and drop the input since.
 *
 * \details	InputErrorSound (Amiga 24:0146), then FUN_0014018c (19:018c),
 * 			which answers all waiting messages.
 *
 ******************************************************************************/
static void screen__amigaRefuse(void) {
	input_AmigaMessage message;

	effects_amigaInputError();

	while (input_amigaGetMessage(&message)) {
	}
}

/** ****************************************************************************
 *
 * \brief	Change a text with a key.
 *
 * \param	pText			Text buffer, limit + 1 bytes.
 * \param	limit			Maximum number of characters.
 * \param	key				Key code, 0 for none.
 * \param	numeric			Take digits only.
 *
 * \retval	true	A key for texts, which also shows the caret.
 * \retval	false	Another key.
 *
 * \details	TextInputKey (Amiga 28:0108).
 *
 ******************************************************************************/
static bool screen__amigaType(
	char *	 pText,
	int		 limit,
	uint16_t key,
	bool	 numeric
) {
	int length = (int)strlen(pText);

	if (key == 8) {
		if (length > 0) {
			pText[length - 1] = 0;
		} else {
			screen__amigaRefuse();
		}

		return true;
	}

	if (key < ' ' || key > 'Z') {
		return false;
	}

	if (numeric && (key < '0' || key > '9')) {
		screen__amigaRefuse();

		return false;
	}

	if (length < limit) {
		pText[length] = (char)key;
		pText[length + 1] = 0;
	} else {
		screen__amigaRefuse();
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Edit a text at a place without a screen.
 *
 * \param	left			First column.
 * \param	top				First row.
 * \param	pText			Text buffer, limit + 1 bytes.
 * \param	limit			Maximum number of characters.
 *
 * \details	TextInput (Amiga 28:036a) as the hall of fame (47:0214) calls
 *			it: no hotspots, only Return ends it. It keeps the colors
 *			and the pointer of video_amigaSetPointer.
 *
 ******************************************************************************/
void screen_amigaEdit(
	int	   left,
	int	   top,
	char * pText,
	int	   limit
) {
	(void)screen__amigaEdit(
		SCREEN_NONE, video_amigaPointer, left, top, pText, limit
	);
}

/** ****************************************************************************
 *
 * \brief	Edit a text until Return or a button.
 *
 * \param	screen			Descriptor table index or SCREEN_NONE.
 * \param	number			Pointer record (57:19d0).
 * \param	left			First column.
 * \param	top				First row.
 * \param	pText			Text buffer, limit + 1 bytes.
 * \param	limit			Maximum number of characters.
 *
 * \return	Negative button event or zero for Return.
 *
 * \details	Port of TextInput (Amiga 28:036a), HUNK_28 (Amiga 28:0000),
 * 			TextInputKey (Amiga 28:0108), FUN_001d027c (Amiga 28:027c)
 * 			and FUN_001d02f0 (Amiga 28:02f0). Restore the field from a
 * 			spare page before redrawing its proportional text. As in
 * 			HUNK_28 the line color becomes the text color for good.
 *			The price takes digits only (57:3bb6) and leaves 57:3bb4
 *			clear, so the space bar clicks and M switches the music.
 *			Empty, it ends with Never mind only.
 *
 ******************************************************************************/
static int16_t screen__amigaEdit(
	int	   screen,
	int	   number,
	int	   left,
	int	   top,
	char * pText,
	int	   limit
) {
	int				 width = limit * 6 + 1;
	bool			 caret = true;
	bool			 numeric = screen == SCREEN_PRICE;
	int16_t			 event;
	uint32_t		 hover = SCREEN_UNSET;
	plat_ImageHandle pointer = screen__amigaPointer(number);

	video_amigaUiColor3 = globals_textColor;
	plat_copyRect(0, 1, left, top, width, 8);
	input_amigaSetTextInput(!numeric);
	plat_beginText(left, top, width, 8, numeric);
	uint32_t mouse =
		INPUT_AMIGA_IDCMP_MOUSEMOVE | INPUT_AMIGA_IDCMP_MOUSEBUTTONS;

	input_amigaModifyIdcmp(INPUT_AMIGA_IDCMP_RAWKEY | mouse);
	for (;;) {
		uint16_t key = 0;

		screen__amigaField(left, top, width, pText, caret);
		event = screen__amigaWait(screen, pointer, number, &hover, &key);
		if (event < 0 || key == 13) {
			if (event == -22 || !numeric || pText[0]) {
				break;
			}
			screen__amigaRefuse();
			continue;
		}
		if (!event) {
			caret = !caret;
		} else if (screen__amigaType(pText, limit, key, numeric)) {
			caret = true;
		}
	}

	plat_endText();
	input_amigaSetTextInput(false);
	input_amigaModifyIdcmp(0);
	plat_setCursor(0, 0, 0, 0, 0);
	plat_imageDestroy(pointer);
	screen__amigaField(left, top, width, pText, false);
	return event < 0 ? event : 0;
}

/** ****************************************************************************
 *
 * \brief	Wait for a key or click with a time limit.
 *
 * \param	units			Six vertical blanks per unit.
 *
 * \details	WaitAnyKey in ShowMessage (Amiga 19:03ee).
 *
 ******************************************************************************/
void screen_amigaWaitKey(
	int units
) {
	screen__timeout = units;
	screen_amigaSelect(6);
	screen__timeout = 0;
}

/** ****************************************************************************
 *
 * \brief	Show a message over the current screen.
 *
 * \param	number			Message index in hunk 57; negative leaves the
 *							bubble on the screen.
 * \param	amount			Number to insert.
 * \param	pTitle			Selected item for offers, otherwise NULL.
 * \param	row				First row of the bubble, -1 for its own.
 *
 * \return Button action or zero for a timed message.
 *
 * \details	Port of ShowBubble (Amiga 2:057c), ShowMessage (19:03ee)
 *			and CloseBubble. Format variable fields in a local copy.
 *
 ******************************************************************************/
static int screen__amigaBubble(
	const char * pTitle,
	int			 number,
	int			 amount,
	int			 row
) {
	bool kept = number < 0;

	number = kept ? -number : number;

	int entry = 0x0bec + number * 10;
	int bubble = amiga_readU16(SCREEN_DATA, entry);
	int base = 0x002a + 18 * bubble;
	int picture = amiga_readU16(SCREEN_DATA, base);
	int lines = amiga_readU16(SCREEN_DATA, base + 2);
	int left = amiga_readU16(SCREEN_DATA, base + 4);
	int top = row >= 0 ? row : amiga_readU16(SCREEN_DATA, base + 6);
	int width = amiga_readU16(SCREEN_DATA, base + 8);
	int height = amiga_readU16(SCREEN_DATA, base + 10);

	if (bubble > 2 || lines > 2) {
		return 0;
	}
	plat_copyRect(0, 1, left, top, width, height);
	plat_ImageHandle sprite = screen_amigaMasked(lib_indexFromAmigaId(picture));
	plat_drawImage(sprite, left, top);
	plat_imageDestroy(sprite);
	video_amigaUiColors(12);
	int origin = left + (int16_t)amiga_readU16(SCREEN_DATA, base + 12);
	int first = top + amiga_readU16(SCREEN_DATA, base + 14);

	for (int line = 0; line < lines; line++) {
		uint32_t	 label = amiga_readU32(SCREEN_DATA, entry + 2 + line * 4);
		const char * pText = amigads_text(label);
		char		 buffer[96];

		if (!pText) {
			continue;
		}
		if (number == 1 || number == 6 || number == 14 ||
			(number == 20 && line == 1)) {
			size_t start = strcspn(pText, "0123456789");
			size_t field = number == 1 ? 5 : 4;
			if (number == 20) {
				field = 2;
			}

			if (strlen(pText + start) >= field) {
				snprintf(
					buffer,
					sizeof buffer,
					"%.*s%d%s",
					(int)start,
					pText,
					amount,
					pText + start + field
				);
				pText = buffer;
			}
		}
		if (number == SCREEN_SCRAP && line == 1) {
			race_amigaAmount(pText, amount, buffer, sizeof buffer);
			pText = buffer;
		}
		int column = origin + screen__amigaCenter(width, pText);
		screen_amigaText(column, first + 9 * line, pText, globals_textColor);
	}
	int action = 0;
	if (pTitle) {
		int		 screen = number == 14 ? 11 : 8;
		uint32_t buttons = amiga_readU32(
							   SCREEN_DATA, SCREEN_SCREENS + screen * 4
						   ) &
			0xffff;

		plat_copyRect(0, 3, 36, 132, 248, 48);
		if (screen == 8) {
			screen_amigaPanel(12, 40, 136, 240, 40, 0);
			video_amigaUiColors(12);
			int pos = 43 + screen__amigaCenter(240, pTitle);
			screen_amigaText(pos, 141, pTitle, globals_textColor);
			buttons += SCREEN_RECORD;
		}
		screen__amigaButton(buttons, 0);
		screen__amigaButton(buttons + SCREEN_RECORD, 0);
		action = screen_amigaSelect(screen);
		plat_copyRect(3, 0, 36, 132, 248, 48);
	} else {
		screen_amigaWaitKey(50);
	}
	if (!kept) {
		plat_copyRect(1, 0, left, top, width, height);
	}
	return action;
}

/** ****************************************************************************
 *
 * \brief	Draw a titled panel with a separator.
 *
 * \param	left			Inside left edge.
 * \param	colors			UI palette entry.
 * \param	top				Inside top edge.
 * \param	width			Inside width.
 * \param	height			Inside height.
 * \param	label			Amiga address of the title.
 *
 * \details	Frame case of FUN_000502ca (Amiga 4:02ca).
 *
 ******************************************************************************/
void screen_amigaPanel(
	int16_t	 colors,
	int		 left,
	int		 top,
	int		 width,
	int		 height,
	uint32_t label
) {
	const char * pText = amigads_text(label);

	video_amigaUiColors(colors);
	plat_fillRect(left - 3, top - 3, width + 6, height + 6, globals_fillColor);
	plat_fillRect(
		left - 2, top - 2, width + 4, height + 4, video_amigaUiColor3
	);
	plat_fillRect(left - 1, top - 1, width + 2, height + 2, globals_fillColor);
	if (pText) {
		int column = left + screen__amigaCenter(width, pText);

		screen_amigaText(column, top, pText, globals_textColor);
		plat_fillRect(left, top + 9, width, 1, video_amigaUiColor3);
	}
}

/** ****************************************************************************
 *
 * \brief	Open the garage menu over the current car.
 *
 * \return	Selected menu event.
 *
 * \details	RunScreenSaved(1) from MainLoop (Amiga 48:09ae).
 *
 ******************************************************************************/
int16_t screen_amigaQuit(void) {
	uint32_t base = amiga_readU32(SCREEN_DATA, SCREEN_SCREENS + 4) & 0xffff;

	plat_copyRect(0, 1, 82, 77, 156, 76);
	screen_amigaPanel(1, 85, 80, 150, 70, amiga_readU32(SCREEN_DATA, base + 2));
	for (int item = 1; item <= 5; item++) {
		screen__amigaButton(base + item * SCREEN_RECORD, 0);
	}
	int16_t event = screen_amigaSelect(1);
	plat_copyRect(1, 0, 82, 77, 156, 76);
	return event;
}

/** ****************************************************************************
 *
 * \brief	Ask whether to change the roof or a bumper.
 *
 * \param	label			Address of the selected work and price.
 * \return	True for OK.
 *
 * \details	Screen 16 of ModifyBody (Amiga 45:0b10).
 *
 ******************************************************************************/
bool screen_amigaBody(
	uint32_t label
) {
	uint32_t base = amiga_readU32(SCREEN_DATA, SCREEN_SCREENS + 16 * 4);
	int16_t	 event;

	plat_copyRect(0, 2, 82, 50, 156, 36);
	screen_amigaPanel(1, 85, 53, 150, 30, label);
	screen__amigaButton((base & 0xffff) + SCREEN_RECORD, 0);
	screen__amigaButton((base & 0xffff) + 2 * SCREEN_RECORD, 0);
	do {
		event = screen_amigaPoll(16, 3000, 0);
	} while (!event);
	screen_amigaPollEnd();
	plat_copyRect(2, 0, 82, 50, 156, 36);

	return event == -20;
}

/** ****************************************************************************
 *
 * \brief	Draw the buttons of a screen without a panel.
 *
 * \param	screen			Descriptor table index.
 *
 * \details	Drawing part of OpenScreen (Amiga 4:05bc) for screens whose
 *			records are all buttons, up to the one with flag bit 1.
 *
 ******************************************************************************/
void screen_amigaButtons(
	int screen
) {
	uint32_t item = amiga_readU32(SCREEN_DATA, SCREEN_SCREENS + screen * 4) &
		0xffff;

	for (;; item += SCREEN_RECORD) {
		screen__amigaButton(item, 0);
		if (amiga_readU16(SCREEN_DATA, item) & 2) {
			break;
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Display a timed message.
 *
 * \param	number			Message index.
 * \param	amount			Number to insert.
 *
 * \details	ShowMessage (Amiga 19:03ee). A negative number leaves the
 *			bubble on the screen.
 *
 ******************************************************************************/
void screen_amigaMessage(
	int number,
	int amount
) {
	screen__amigaBubble(NULL, number, amount, -1);
}

/** ****************************************************************************
 *
 * \brief	Display a timed message at another row.
 *
 * \param	number			Message index.
 * \param	top				First row of the bubble.
 *
 * \details	ShowBubbleAt (Amiga 2:06da) as PC_1000_4ffa (Amiga 53:0316)
 *			calls it, with its wait of 50 units.
 *
 ******************************************************************************/
void screen_amigaMessageAt(
	int number,
	int top
) {
	screen__amigaBubble(NULL, number, 0, top);
}

/** ****************************************************************************
 *
 * \brief	Draw the panels, buttons and texts of a screen.
 *
 * \param	screen			Screen number (57:30cc).
 * \param	pTexts			A text for each text record, NULL for the
 *							record's own.
 * \param	count			Entries of pTexts, later records use their own.
 * \param	skipped			Event of a record left out, 0 for none.
 *
 * \details	Loop of OpenScreen (Amiga 4:0510) over the records with bit
 *			3 or 6 (a panel), 4 (a button), 7 (a text at the left) or 8
 *			(a centered text) of the flags, drawn by 4:02ca.
 *
 ******************************************************************************/
void screen_amigaOpen(
	int					 screen,
	const char * const * pTexts,
	int					 count,
	int					 skipped
) {
	uint32_t entry = SCREEN_SCREENS + (uint32_t)screen * 4;
	uint32_t item = amiga_readU32(SCREEN_DATA, entry) & 0xffff;
	uint16_t flags;
	int		 texts = 0;

	do {
		uint32_t label = amiga_readU32(SCREEN_DATA, item + 2);
		int16_t	 colors = (int16_t)amiga_readU16(SCREEN_DATA, item + 6);
		int		 action = (int16_t)amiga_readU16(SCREEN_DATA, item + 8);
		int		 left = amiga_readU16(SCREEN_DATA, item + 10);
		int		 top = amiga_readU16(SCREEN_DATA, item + 12);
		int		 width = amiga_readU16(SCREEN_DATA, item + 14) - left;
		int		 height = amiga_readU16(SCREEN_DATA, item + 16) - top;

		flags = amiga_readU16(SCREEN_DATA, item);

		if (flags & SCREEN_FLAG_PANEL) {
			screen_amigaPanel(colors, left, top, width, height, label);
		} else if (flags & SCREEN_FLAG_BUTTON) {
			if (action != skipped) {
				screen__amigaButton(item, 0);
			}
		} else if (flags & SCREEN_FLAG_TEXT) {
			const char * pText = texts < count ? pTexts[texts] : NULL;

			texts++;
			pText = pText ? pText : amigads_text(label);

			if (pText) {
				if (flags & SCREEN_FLAG_CENTERED) {
					left += screen__amigaCenter(width, pText);
					top += (height - 8) / 2;
				}

				video_amigaUiColors(colors);
				screen_amigaText(left, top, pText, globals_textColor);
			}
		}

		item += SCREEN_RECORD;
	} while (!(flags & 2));
}

/** ****************************************************************************
 *
 * \brief	Ask what to do with the wrecked car.
 *
 * \param	screen			25 or 26.
 * \param	pTexts			Its texts, as in screen_amigaOpen.
 * \param	count			Entries of pTexts.
 * \param	canPay			The player can pay: there is a Fix it button.
 *
 * \return	1 to fix the car, 2 to junk it.
 *
 * \details	RunScreen (Amiga 4:06f8) in PC_1000_c613 (Amiga 53:047e),
 *			which clears the flags of the first button without money.
 *			The panel stays on the screen.
 *
 ******************************************************************************/
int16_t screen_amigaTow(
	int					 screen,
	const char * const * pTexts,
	int					 count,
	bool				 canPay
) {
	int16_t event;

	screen__noFix = !canPay;
	screen_amigaOpen(screen, pTexts, count, canPay ? 0 : 1);

	do {
		event = screen_amigaSelect(screen);
	} while (event == 0);

	screen__noFix = false;

	return event;
}

/** ****************************************************************************
 *
 * \brief	Wait for a key or click and leave the status line alone.
 *
 * \param	units			Longest wait.
 *
 * \details	WaitEvent(0) and WaitAnyKey (Amiga 19:03d2) on screen 6: the
 *			first call uses up the change of the status text.
 *
 ******************************************************************************/
void screen_amigaWaitStatus(
	int units
) {
	uint32_t		 entry = SCREEN_SCREENS + 6 * 4;
	uint32_t		 item = amiga_readU32(SCREEN_DATA, entry) & 0xffff;
	uint32_t		 hover = amiga_readU32(SCREEN_DATA, item + 2);
	plat_ImageHandle pointer = screen__amigaPointer(video_amigaPointer);

	screen__timeout = units;
	(void)screen__amigaWait(6, pointer, video_amigaPointer, &hover, NULL);
	screen__timeout = 0;
	input_amigaModifyIdcmp(0);
	plat_setCursor(0, 0, 0, 0, 0);
	plat_imageDestroy(pointer);
}

/** ****************************************************************************
 *
 * \brief	Wait for the buyer or seller to accept.
 *
 * \param	pTitle			Selected item.
 * \param	number			Bubble index.
 * \param	amount			Price.
 *
 * \return	True on acceptance.
 *
 * \details	SellSpareParts and AskCounterOffer (Amiga 48:0126, 036a).
 *
 ******************************************************************************/
bool screen_amigaOffer(
	const char * pTitle,
	int			 number,
	int			 amount
) {
	return screen__amigaBubble(pTitle, number, amount, -1) == -20;
}

/** ****************************************************************************
 *
 * \brief	Read a five-digit asking price.
 *
 * \param	pTitle			Car name.
 * \param	pDigits			Retained input buffer.
 *
 * \return	Unsigned word above zero or -1 on cancel.
 *
 * \details	PC_1f38_5da7 (Amiga 28:03e8) on screen 10 and the loops of
 *			OwnedCars (Amiga 48:0480) that ask again after a zero. They
 *			do not redraw the panel, so TextInput saves the field with
 *			the old digits and Backspace brings them back.
 *
 ******************************************************************************/
int screen_amigaPrice(
	const char * pTitle,
	char *		 pDigits
) {
	uint32_t base = amiga_readU32(
						SCREEN_DATA, SCREEN_SCREENS + 40
					) &
		0xffff;
	const char * pPrompt = amigads_text(amiga_readU32(
		SCREEN_DATA, base + 4 * SCREEN_RECORD + 2
	));
	screen_amigaPanel(12, 40, 136, 240, 40, 0);
	video_amigaUiColors(12);
	int pos = 40 + screen__amigaCenter(240, pTitle);
	screen_amigaText(pos, 139, pTitle, globals_textColor);
	if (pPrompt) {
		screen_amigaText(60, 148, pPrompt, globals_textColor);
	}
	uint16_t price;

	do {
		if (screen_amigaInput(SCREEN_PRICE, pDigits, 5) == -22) {
			return -1;
		}

		int value = 0;

		for (const char * pDigit = pDigits; *pDigit; pDigit++) {
			value = value * 10 + (*pDigit - '0');
		}
		price = (uint16_t)value;
	} while (!price);

	return price;
}

/** ****************************************************************************
 *
 * \brief	Draw a row or assemble the selected item caption.
 *
 * \param	cars			Use car records.
 * \param	item			Record offset.
 * \param	top				Row position.
 * \param	ink				Text color.
 * \param	pTitle			Caption buffer or NULL.
 *
 * \details	FUN_00050852 and FormatWearPercent (Amiga 4:0852, 080a).
 *
 ******************************************************************************/
static void screen__amigaRow(
	bool	 cars,
	uint16_t item,
	int		 top,
	uint8_t	 ink,
	char *	 pTitle
) {
	const char * pName;
	const char * pCondition = NULL;
	char		 worn[32];
	if (cars) {
		int lines;
		int model = exe_readS16((uint16_t)(item + STATE_CAR_MODEL));
		pName = hotdata_amigaAd(model, &lines);
	} else {
		int index = exe_readS16((uint16_t)(item + STATE_PART_VALUE));
		int wear = exe_readS16((uint16_t)(item + STATE_PART_KIND));
		pName = amigads_text(amiga_readU32(57, 0x371c + 14 * index));
		pCondition = screen_amigaWear(wear, worn);
	}
	if (!pName) {
		pName = "";
	}
	if (pTitle) {
		const char * pGap = pCondition ? "   " : "";
		const char * pWear = pCondition ? pCondition : "";
		snprintf(pTitle, 96, "%s%s%s", pName, pGap, pWear);
	} else {
		screen_amigaText(40, top, pName, ink);
		if (pCondition) {
			screen_amigaText(219, top, pCondition, ink);
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Select a row and wait for an action on screen 7 or 9.
 *
 * \param	mode			Spare sales, part changes or owned cars.
 * \param	pItems			Record offsets.
 * \param	count			Nonempty list size.
 * \param	pSelected		Current index.
 * \param	pTitle			Selected text buffer.
 *
 * \return	Action button event.
 *
 * \details	RunList and RunListSaved (Amiga 4:08c4, 0fdc).
 *
 ******************************************************************************/
int screen_amigaList(
	screen_AmigaList mode,
	const uint16_t * pItems,
	int				 count,
	int *			 pSelected,
	char *			 pTitle
) {
	screen__selling = mode == SCREEN_AMIGA_SPARES;

	bool	 cars = mode == SCREEN_AMIGA_CARS;
	int		 screen = cars ? 9 : 7;
	uint32_t base = amiga_readU32(
						SCREEN_DATA, SCREEN_SCREENS + screen * 4
					) &
		0xffff;
	int first = count > 10 ? count - 10 : 0;
	if (first > *pSelected) {
		first = *pSelected;
	}
	plat_copyRect(0, 2, 32, 24, 272, 144);
	screen_amigaPanel(1, 40, 30, 240, 89, amiga_readU32(SCREEN_DATA, base + 2));
	screen_amigaPanel(1, 40, 126, 240, 34, 0);
	for (uint32_t item = base + 13 * SCREEN_RECORD;; item += SCREEN_RECORD) {
		bool sell = mode == SCREEN_AMIGA_SPARES &&
			item == base + 13 * SCREEN_RECORD;
		screen__amigaButton(item, sell ? SCREEN_SELL_LABEL : 0);
		if (amiga_readU16(SCREEN_DATA, item) & 2) {
			break;
		}
	}
	plat_ImageHandle pointer = screen__amigaPointer(video_amigaPointer);
	uint32_t		 hover = 0;
	int				 event;

	screen__listLabel = SCREEN_UNSET;
	for (;;) {
		video_amigaUiColors(1);
		plat_fillRect(40, 40, 239, 80, globals_fillColor);
		for (int row = 0; row < 10 && first + row < count; row++) {
			uint8_t ink = hover == (unsigned)(row + 1)
				? video_amigaUiColor3
				: globals_textColor;
			screen__amigaRow(
				cars, pItems[first + row], 40 + row * 8, ink, NULL
			);
		}
		screen__amigaRow(cars, pItems[*pSelected], 0, 0, pTitle);
		plat_fillRect(40, 127, 239, 8, globals_fillColor);
		int pos = 40 + screen__amigaCenter(239, pTitle);
		screen_amigaText(pos, 127, pTitle, globals_textColor);
		event = screen__amigaWait(
			screen, pointer, video_amigaPointer, &hover, NULL
		);
		if (event > 0) {
			if (event <= 10 && first + event <= count) {
				*pSelected = first + event - 1;
			}
		} else if (event >= -10 && event <= -7) {
			static const int steps[] = { -1, -10, 10, 1 };
			first += steps[-event - 7];
			if (first < 0) {
				first = 0;
			} else if (first >= count) {
				first = count - 1;
			}
		} else {
			break;
		}
	}
	input_amigaModifyIdcmp(0);
	plat_setCursor(0, 0, 0, 0, 0);
	plat_imageDestroy(pointer);
	plat_copyRect(2, 0, 32, 24, 272, 144);
	return event;
}

/** ****************************************************************************
 *
 * \brief	Choose a name on screen 17.
 *
 * \param	pNames			Names of the rows.
 * \param	count			Names, at least 1.
 * \param	pSelected		Current index.
 *
 * \return	Action button event: -3 Call or -4 Forget it.
 *
 * \details	RunListSaved and RunList (Amiga 4:0fdc, 08c4) without
 *			conditions. The records give nine rows, the caption line
 *			below and the arrows, whose page step is the row count.
 *
 ******************************************************************************/
int screen_amigaNames(
	const char * const * pNames,
	int					 count,
	int *				 pSelected
) {
	uint32_t base =
		amiga_readU32(SCREEN_DATA, SCREEN_SCREENS + SCREEN_NAMES * 4) & 0xffff;
	int first = 0;

	if (*pSelected > 0 && count > SCREEN_NAME_ROWS) {
		int last = count - SCREEN_NAME_ROWS;

		first = *pSelected < last ? *pSelected : last;
	}
	plat_copyRect(0, 2, 84, 36, 168, 124);
	screen_amigaPanel(
		13, 88, 40, 144, 88, amiga_readU32(SCREEN_DATA, base + 2)
	);
	screen_amigaPanel(13, 88, 128, 144, 27, 0);
	for (uint32_t item = base + 12 * SCREEN_RECORD;; item += SCREEN_RECORD) {
		screen__amigaButton(item, 0);
		if (amiga_readU16(SCREEN_DATA, item) & 2) {
			break;
		}
	}

	plat_ImageHandle pointer = screen__amigaPointer(video_amigaPointer);
	uint32_t		 hover = 0;
	int				 event;

	screen__listLabel = SCREEN_UNSET;

	for (;;) {
		video_amigaUiColors(13);
		plat_fillRect(95, 50, 137, 8 * SCREEN_NAME_ROWS, globals_fillColor);
		for (int row = 0; row < SCREEN_NAME_ROWS && first + row < count;
			 row++) {
			uint8_t ink = hover == (unsigned)(row + 1) ? video_amigaUiColor3
													   : globals_textColor;

			screen_amigaText(95, 50 + row * 8, pNames[first + row], ink);
		}

		const char * pName = pNames[*pSelected];

		plat_fillRect(88, 129, 144, 8, globals_fillColor);
		screen_amigaText(
			88 + screen__amigaCenter(144, pName),
			129,
			pName,
			globals_textColor
		);
		event = screen__amigaWait(
			SCREEN_NAMES, pointer, video_amigaPointer, &hover, NULL
		);
		if (event > 0) {
			if (event <= SCREEN_NAME_ROWS && first + event <= count) {
				*pSelected = first + event - 1;
			}
		} else if (event >= -10 && event <= -7) {
			static const int steps[] = {
				-1, -SCREEN_NAME_ROWS, SCREEN_NAME_ROWS, 1
			};

			first += steps[-event - 7];
			if (first < 0) {
				first = 0;
			} else if (first >= count) {
				first = count - 1;
			}
		} else {
			break;
		}
	}
	input_amigaModifyIdcmp(0);
	plat_setCursor(0, 0, 0, 0, 0);
	plat_imageDestroy(pointer);
	plat_copyRect(2, 0, 84, 36, 168, 124);

	return event;
}

/** ****************************************************************************
 *
 * \brief	Show a small screen over the picture until a button.
 *
 * \param	screen			Screen number (57:30cc).
 * \param	pText			Its text, NULL for the record's own.
 *
 * \return	Selected event.
 *
 * \details	Port of RunScreenSaved (Amiga 4:072a) for the screens 28 and
 *			30, whose first record is the panel around the others.
 *
 ******************************************************************************/
int16_t screen_amigaDialog(
	int			 screen,
	const char * pText
) {
	const char * pTexts[1] = { pText };
	uint32_t	 entry = SCREEN_SCREENS + (uint32_t)screen * 4;
	uint32_t	 panel = amiga_readU32(SCREEN_DATA, entry) & 0xffff;
	int			 left = amiga_readU16(SCREEN_DATA, panel + 10) - 3;
	int			 top = amiga_readU16(SCREEN_DATA, panel + 12) - 3;
	int			 width = amiga_readU16(SCREEN_DATA, panel + 14) + 3 - left;
	int			 height = amiga_readU16(SCREEN_DATA, panel + 16) + 3 - top;

	plat_copyRect(0, 2, left, top, width, height);
	screen_amigaOpen(screen, pTexts, 1, 0);

	int16_t event = screen_amigaSelect(screen);

	plat_copyRect(2, 0, left, top, width, height);

	return event;
}

/** ****************************************************************************
 *
 * \brief	Draw a name of the lists of saved games.
 *
 * \param	base			Offset of the list's first record.
 * \param	row				Row, 0..14.
 * \param	pName			The name.
 * \param	color			Text color.
 *
 * \details	FUN_00050852 (Amiga 4:0852) without a condition.
 *
 ******************************************************************************/
static void screen__amigaSlot(
	uint32_t	 base,
	int			 row,
	const char * pName,
	uint8_t		 color
) {
	uint32_t record = base + (uint32_t)row * SCREEN_RECORD;

	screen_amigaText(
		amiga_readU16(SCREEN_DATA, record + 10),
		amiga_readU16(SCREEN_DATA, record + 12),
		pName,
		color
	);
}

/** ****************************************************************************
 *
 * \brief	Draw or remove the box around a row of saved games.
 *
 * \param	screen			SCREEN_LOAD or SCREEN_SAVE.
 * \param	row				Row, 0..14.
 * \param	marked			true: draw it. false: remove it.
 *
 * \details	DrawBox (Amiga 7:0276): lines just outside the row, in the
 *			line or the background color of the list. It leaves the
 *			list's colors set.
 *
 ******************************************************************************/
void screen_amigaSlotBox(
	int	 screen,
	int	 row,
	bool marked
) {
	uint32_t entry = SCREEN_SCREENS + (uint32_t)screen * 4;
	uint32_t base = amiga_readU32(SCREEN_DATA, entry) & 0xffff;
	uint32_t record = base + (uint32_t)row * SCREEN_RECORD;
	int		 left = amiga_readU16(SCREEN_DATA, record + 10);
	int		 top = amiga_readU16(SCREEN_DATA, record + 12);
	int		 width = amiga_readU16(SCREEN_DATA, record + 14) - left;

	video_amigaUiColors((int16_t)amiga_readU16(SCREEN_DATA, base + 6));

	uint8_t color = marked ? video_amigaUiColor3 : globals_fillColor;

	plat_fillRect(left - 1, top - 1, 1, 10, color);
	plat_fillRect(left + width, top - 1, 1, 10, color);
	plat_fillRect(left, top - 1, width, 1, color);
	plat_fillRect(left, top + 8, width, 1, color);
}

/** ****************************************************************************
 *
 * \brief	Choose a saved game, and type its name when saving.
 *
 * \param	screen			SCREEN_LOAD or SCREEN_SAVE.
 * \param	pNames			Names of the rows.
 * \param	count			Names, 1..15.
 * \param	pSelected		Selected row.
 * \param	pText			Typed name (16 bytes), NULL for SCREEN_LOAD.
 *
 * \return	Event of the button.
 *
 * \details	RunList (Amiga 4:08c4) for screen 27, whose rows have the
 *			events 1..15 and no caption, and FUN_00051046 (4:1046) for
 *			screen 29 with the events -1..-15 and the text input. The
 *			buttons are part of the pictures. Both look at the pointer
 *			once a unit, and a row under it gets the line color.
 *
 ******************************************************************************/
int screen_amigaSlots(
	int					 screen,
	const char * const * pNames,
	int					 count,
	int *				 pSelected,
	char *				 pText
) {
	uint32_t entry = SCREEN_SCREENS + (uint32_t)screen * 4;
	uint32_t base = amiga_readU32(SCREEN_DATA, entry) & 0xffff;
	uint32_t field = base + SCREEN_SAVE_FIELD * SCREEN_RECORD;
	int		 left = amiga_readU16(SCREEN_DATA, field + 10);
	int		 top = amiga_readU16(SCREEN_DATA, field + 12);
	int		 limit = (amiga_readU16(SCREEN_DATA, field + 14) - left) / 6;
	int		 width = limit * 6 + 1;
	int		 marked = -1;
	int		 units = 0;
	bool	 caret = true;
	uint32_t hover = 0;
	int		 event;

	video_amigaUiColors((int16_t)amiga_readU16(SCREEN_DATA, base + 6));

	uint8_t ink = globals_textColor;
	uint8_t line = video_amigaUiColor3;

	for (int row = 0; row < count; row++) {
		screen__amigaSlot(base, row, pNames[row], ink);
	}

	screen_amigaSlotBox(screen, *pSelected, true);

	if (pText) {
		uint32_t mouse =
			INPUT_AMIGA_IDCMP_MOUSEMOVE | INPUT_AMIGA_IDCMP_MOUSEBUTTONS;

		plat_copyRect(0, 1, left, top, width, 8);
		screen__amigaField(left, top, width, pText, caret);
		input_amigaSetTextInput(true);
		plat_beginText(left, top, width, 8, false);
		input_amigaModifyIdcmp(INPUT_AMIGA_IDCMP_RAWKEY | mouse);
	}

	int				 number = video_amigaPointer;
	plat_ImageHandle pointer = screen__amigaPointer(number);

	screen__listLabel = SCREEN_UNSET;
	screen__timeout = 1;

	for (;;) {
		uint16_t key = 0;

		event = screen__amigaWait(
			screen, pointer, number, &hover, pText ? &key : NULL
		);

		if (event == 0) {
			int under = hover <= (uint32_t)count ? (int)hover - 1 : -1;

			if (under != marked) {
				if (under >= 0) {
					screen__amigaSlot(base, under, pNames[under], line);
				}

				if (marked >= 0) {
					screen__amigaSlot(base, marked, pNames[marked], ink);
				}

				marked = under;
			}

			if (pText && ++units == SCREEN_CARET) {
				units = 0;
				caret = !caret;
				screen__amigaField(left, top, width, pText, caret);
			}

			continue;
		}

		int row = pText ? -1 - event : event - 1;

		if (pText && event > 0) {
			if (screen__amigaType(pText, limit, key, false)) {
				caret = true;
				screen__amigaField(left, top, width, pText, caret);
			}
		} else if (row >= 0 && row < count) {
			screen_amigaSlotBox(screen, *pSelected, false);
			screen_amigaSlotBox(screen, row, true);
			*pSelected = row;
		} else if (event < 0) {
			break;
		}
	}

	screen__timeout = 0;
	plat_endText();
	input_amigaSetTextInput(false);
	input_amigaModifyIdcmp(0);
	plat_setCursor(0, 0, 0, 0, 0);
	plat_imageDestroy(pointer);

	if (pText) {
		screen__amigaField(left, top, width, pText, false);
	}

	return event;
}

/** ****************************************************************************
 *
 * \brief	Format the condition for lists and the garage clipboard.
 *
 * \param	wear			Hundredths of a percent or -128.
 * \param	pLine			Scratch space for 32 characters.
 *
 * \return	Condition text or NULL for a part without wear.
 *
 * \details	FormatWearPercent (Amiga 4:080a).
 *
 ******************************************************************************/
const char * screen_amigaWear(
	int	   wear,
	char * pLine
) {
	if (wear == -128) {
		return NULL;
	}
	const char * pWorn = amigads_text(0x3a1070);

	if (wear / 100 && pWorn && strlen(pWorn) >= 3) {
		snprintf(pLine, 32, "%c%-2d%s", *pWorn, wear / 100, pWorn + 3);
		return pLine;
	}
	return amigads_text(0x3a107b);
}
