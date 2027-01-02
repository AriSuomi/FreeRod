/** ****************************************************************************
 *
 * \file	input_amiga.c
 *
 * \brief	Amiga mode: the vertical blank, the game's clock source, and
 * 			the keyboard, mouse and joystick.
 *
 * \details	The Amiga game paces itself from the vertical blank: its
 * 			interrupt server "VBInt" counts frames and signals the game's
 * 			task each frame. WaitEvent counts 6 signals as one unit of its
 * 			timeout and of the game clock (57:0x3a92), so a unit is 0.1 s
 * 			on an NTSC Amiga (60 Hz, the default) and 0.12 s on a PAL one
 * 			(50 Hz, --pal). The port's vertical blank is dos_blankStart.
 * 			Amiga addresses are hunk:offset (docs/amiga.md); hunk 57 is the
 * 			data hunk.
 *
 * 			Input reaches the game through input.device: the game adds a
 * 			handler (22:0000) in front of Intuition. In menus it turns the
 * 			cursor keys and the joystick into pointer moves and the space
 * 			bar and keypad 0 into clicks; while driving it keeps a bit
 * 			word (57:0x40f4: gas, brake, left, right, fire) from the keys,
 * 			the mouse and the joystick. What it passes on goes to a small
 * 			stand-in for Intuition here: the pointer and the window's
 * 			messages, which WaitEvent reads. The port's input.device runs
 * 			at each vertical blank: it reads the host mouse and joystick,
 * 			repeats a held key and sends the timer events (10 a second).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdbool.h>
#include <stddef.h>

#include "game/input.h"

#include "dos/dos.h"
#include "game/amiga.h"
#include "game/music.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define INPUT_AMIGA_HUNK			 57 /**< The data hunk (A4 - 0x8000). */

#define INPUT_AMIGA_KEY_TABLE		 0x39ac /**< Raw key -> key code words. */

#define INPUT_AMIGA_CLASS_NULL		 0 /**< Input event class NULL. */
#define INPUT_AMIGA_CLASS_RAWKEY	 1 /**< Input event class RAWKEY. */
#define INPUT_AMIGA_CLASS_RAWMOUSE	 2 /**< Input event class RAWMOUSE. */
#define INPUT_AMIGA_CLASS_POINTERPOS 4 /**< Input event class POINTERPOS. */
#define INPUT_AMIGA_CLASS_TIMER		 6 /**< Input event class TIMER. */

#define INPUT_AMIGA_LBUTTON			 0x68 /**< RAWMOUSE code: left button. */
#define INPUT_AMIGA_RBUTTON			 0x69 /**< RAWMOUSE code: right button. */
#define INPUT_AMIGA_NOBUTTON		 0xff /**< RAWMOUSE code: motion only. */

#define INPUT_AMIGA_KEY_KEYPAD_0	 0x0f /**< Raw key: keypad 0. */
#define INPUT_AMIGA_KEY_M			 0x37 /**< Raw key: M (music). */
#define INPUT_AMIGA_KEY_SPACE		 0x40 /**< Raw key: space bar. */
#define INPUT_AMIGA_KEY_UP_ARROW	 0x4c /**< Raw key: cursor up. */
#define INPUT_AMIGA_KEY_DOWN		 0x4d /**< Raw key: cursor down. */
#define INPUT_AMIGA_KEY_RIGHT		 0x4e /**< Raw key: cursor right. */
#define INPUT_AMIGA_KEY_LEFT		 0x4f /**< Raw key: cursor left. */
#define INPUT_AMIGA_KEY_CONTROL		 0x63 /**< Raw key: Ctrl (effects). */
#define INPUT_AMIGA_NO_KEY			 0xff /**< No raw key (not mapped). */

#define INPUT_AMIGA_KEY_STEP		 4	   /**< Pointer step of a cursor key. */
#define INPUT_AMIGA_STICK_STEP		 4	   /**< 57:0x6590: joystick step. */
#define INPUT_AMIGA_DEAD_ZONE		 10	   /**< Smaller moves are ignored. */
#define INPUT_AMIGA_MOUSE_MAX		 0x50  /**< Limit of the mouse sums. */
#define INPUT_AMIGA_STEER_STEP		 10	   /**< Mouse sum for one steer step. */
#define INPUT_AMIGA_BRAKE_STEP		 0x14  /**< Mouse sum for one brake step. */
#define INPUT_AMIGA_STICK_LOW		 0x80  /**< dos_joystickRead: half left. */
#define INPUT_AMIGA_STICK_HIGH		 0x180 /**< dos_joystickRead: half right. */

#define INPUT_AMIGA_UNITS			 2	  /**< Mouse units per screen pixel. */
#define INPUT_AMIGA_WIDTH			 320  /**< Screen width in pixels. */
#define INPUT_AMIGA_HEIGHT			 200  /**< Screen height in pixels. */
#define INPUT_AMIGA_CENTER_X		 0xa0 /**< 22:082c: pointer column. */
#define INPUT_AMIGA_CENTER_Y		 100  /**< 22:082c: pointer row. */
#define INPUT_AMIGA_TIMER_MS		 100  /**< input.device timer events. */
#define INPUT_AMIGA_REPEAT_MS		 12	  /**< 22:0898: key repeat delay. */
#define INPUT_AMIGA_QUEUE_SIZE		 32	  /**< Messages kept for the window. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * The fields of an input.device InputEvent that the game reads.
 */
typedef struct {
	uint8_t	 eventClass; /**< ie_Class (+4). */
	uint16_t code;		 /**< ie_Code (+6): raw key or button code. */
	int16_t	 moveX;		 /**< ie_X (+0xa): mouse units moved right. */
	int16_t	 moveY;		 /**< ie_Y (+0xc): mouse units moved down. */
} input__AmigaEvent;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static void input__amigaVerticalBlank(void);

static void input__amigaServer(void);

static void input__amigaAddServer(void);

static void input__amigaAddHandler(void);

static void input__amigaInputDevice(void);

static void input__amigaDriveKey(
	uint8_t scanCode
);

static void input__amigaKeyboard(
	uint8_t scanCode
);

static void input__amigaSend(
	uint8_t	 eventClass,
	uint16_t code,
	int16_t	 moveX,
	int16_t	 moveY
);

static const input__AmigaEvent * input__amigaHandler(
	const input__AmigaEvent * pEvent
);

static bool input__amigaRepeatingKey(
	uint16_t key
);

static const input__AmigaEvent * input__amigaMenuEvent(
	const input__AmigaEvent * pEvent
);

static const input__AmigaEvent * input__amigaDrivingEvent(
	const input__AmigaEvent * pEvent
);

static uint16_t input__amigaJoystick(
	uint16_t bits
);

static uint16_t input__amigaSteerByMouse(
	uint16_t bits
);

static uint16_t input__amigaMouseButtonBits(
	const input__AmigaEvent * pEvent,
	uint16_t				  bits
);

static void input__amigaMouseMotion(
	const input__AmigaEvent * pEvent
);

static uint16_t input__amigaKeyBits(
	const input__AmigaEvent * pEvent,
	uint16_t				  bits
);

static void input__amigaIntuition(
	const input__AmigaEvent * pEvent
);

static void input__amigaQueue(
	uint32_t messageClass,
	uint16_t code
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/**
 * Vertical blanks a second: INPUT_AMIGA_NTSC_HZ or INPUT_AMIGA_PAL_HZ.
 */
static uint16_t input__amigaRate = INPUT_AMIGA_NTSC_HZ;

/**
 * Vertical blanks since the start; what graphics.library's WaitTOF waits
 * for. Counts whether or not the game's server is added.
 */
static uint32_t input__amigaBeam;

/**
 * Frames counted by the game's server: the long at 57:0x40f6 (A4-0x3f0a),
 * which the interrupt data at 57:0x6596 points to.
 */
static uint32_t input__amigaFrames;

/**
 * The game task's vertical blank signal is set: the bit of the mask at
 * 57:0x10f0, allocated with AllocSignal(-1).
 */
static bool input__amigaSignal;

/**
 * The server is added: the word at 57:0x3b5c.
 */
static bool input__amigaServerAdded;

/**
 * The input handler is added (22:0954 succeeded; 57:0x3b5a holds the
 * opposite).
 */
static bool input__amigaHandlerAdded;

/**
 * Scan code set 1 (what dos gives the keyboard handler) to Amiga raw key
 * codes (US keyboard). The PC's keypad sends the cursor-block codes
 * without Num Lock, so Home, PgUp, End, PgDn and Insert stand for keypad
 * 7, 9, 1, 3 and 0, and the arrows for the Amiga's cursor keys.
 */
static const uint8_t input__amigaRawKeys[] = {
	/* 0x00: -, Esc, 1..0, -, =, Backspace, Tab */
	0xff,
	0x45,
	0x01,
	0x02,
	0x03,
	0x04,
	0x05,
	0x06,
	0x07,
	0x08,
	0x09,
	0x0a,
	0x0b,
	0x0c,
	0x41,
	0x42,
	/* 0x10: Q..P, [, ], Enter, Ctrl, A, S */
	0x10,
	0x11,
	0x12,
	0x13,
	0x14,
	0x15,
	0x16,
	0x17,
	0x18,
	0x19,
	0x1a,
	0x1b,
	0x44,
	0x63,
	0x20,
	0x21,
	/* 0x20: D..L, ;, ', `, left Shift, \, Z..V */
	0x22,
	0x23,
	0x24,
	0x25,
	0x26,
	0x27,
	0x28,
	0x29,
	0x2a,
	0x00,
	0x60,
	0x0d,
	0x31,
	0x32,
	0x33,
	0x34,
	/* 0x30: B, N, M, comma, period, /, right Shift, keypad *, Alt,
	 * space, Caps Lock, F1..F5 */
	0x35,
	0x36,
	0x37,
	0x38,
	0x39,
	0x3a,
	0x61,
	0x5d,
	0x64,
	0x40,
	0x62,
	0x50,
	0x51,
	0x52,
	0x53,
	0x54,
	/* 0x40: F6..F10, Num Lock, Scroll Lock, keypad 7, cursor up,
	 * keypad 9, keypad -, cursor left, keypad 5, cursor right,
	 * keypad +, keypad 1 */
	0x55,
	0x56,
	0x57,
	0x58,
	0x59,
	0xff,
	0xff,
	0x3d,
	0x4c,
	0x3f,
	0x4a,
	0x4f,
	0x2e,
	0x4e,
	0x5e,
	0x1d,
	/* 0x50: cursor down, keypad 3, keypad 0, Del */
	0x4d,
	0x1f,
	0x0f,
	0x46,
};

/**
 * Raw key codes that set each driving bit (22:0568): keypad 7, 8, 9 and
 * cursor up for gas, and so on. Their releases clear the bit.
 */
static const uint8_t input__amigaDrivingKeys[4][4] = {
	{ 0x3d, 0x3e, 0x3f, 0x4c }, /* INPUT_AMIGA_GAS */
	{ 0x1d, 0x1e, 0x1f, 0x4d }, /* INPUT_AMIGA_BRAKE */
	{ 0x3d, 0x2d, 0x1d, 0x4f }, /* INPUT_AMIGA_LEFT */
	{ 0x3f, 0x2f, 0x1f, 0x4e }, /* INPUT_AMIGA_RIGHT */
};

/**
 * A key that is not a direction key is down: the word at 57:0x3b58. The
 * handler passes one press, drops its repeats and its release.
 */
static uint16_t input__amigaKeyDown;

/**
 * Driving: the handler keeps the driving bits instead of moving the
 * pointer. The word at 57:0x3b34 (set by 22:0a46, cleared by 22:0a52).
 */
static uint16_t input__amigaDriving;

/**
 * Not in the original: a drive in mixed mode, whose input is the PC's.
 */
static bool input__amigaPcInput;

/**
 * A key, a mouse button or fire was pressed: the word at 57:0x3b38, which
 * the opening (27:0098) and the manual question clear and test.
 */
static uint16_t input__amigaAnyInput;

/**
 * Sound effects off: the word at 57:0x3b36 whose bit 0 Ctrl toggles.
 */
static uint16_t input__amigaEffectsOff;

/**
 * Text input other than numbers runs: the word at 57:0x3bb4. The space bar
 * then types a space and M is a letter.
 */
static uint16_t input__amigaTextInput;

/**
 * Driving bits (INPUT_AMIGA_GAS...): the word at 57:0x40f4.
 */
static uint16_t input__amigaDrivingBits;

/**
 * Sideways mouse travel not yet turned into steering: the word at
 * 57:0x3b3a (-0x50..0x50).
 */
static int16_t input__amigaMouseX;

/**
 * Downward mouse travel not yet turned into braking: the word at
 * 57:0x3b3c (0..0x50).
 */
static int16_t input__amigaMouseY;

/**
 * The joystick was moved: the word at 57:0x3b3e. While set it owns the
 * driving bits.
 */
static uint16_t input__amigaStickUsed;

/**
 * Fire was seen held at the last read: the word at 57:0x3b40, so a held
 * button gives one press.
 */
static uint16_t input__amigaFireHeld;

/**
 * The event the handler sends in place of a key or the joystick: the
 * InputEvent at 57:0x3b42 (class RAWMOUSE, qualifier RELATIVEMOUSE).
 */
static input__AmigaEvent input__amigaMouseEvent = {
	.eventClass = INPUT_AMIGA_CLASS_RAWMOUSE,
	.code = INPUT_AMIGA_NOBUTTON,
};

/**
 * The pointer has been centered once: the word at 57:0x3b82.
 */
static uint16_t input__amigaCentered;

/**
 * Pointer column and row on the screen (Intuition).
 */
static int16_t input__amigaPointerLeft;
static int16_t input__amigaPointerTop; /**< See input__amigaPointerLeft. */

/**
 * Pointer travel in mouse units, before it becomes whole pixels.
 */
static int16_t input__amigaUnitsX;
static int16_t input__amigaUnitsY; /**< See input__amigaUnitsX. */

/**
 * IDCMP classes the window reports (ModifyIDCMP).
 */
static uint32_t input__amigaIdcmp;

/**
 * The window's message port: a ring of messages.
 */
static input_AmigaMessage input__amigaMessages[INPUT_AMIGA_QUEUE_SIZE];
static int				  input__amigaFirst; /**< Oldest message. */
static int				  input__amigaCount; /**< Messages waiting. */

/**
 * Mouse buttons held at the last read (dos_mouseButtons bits).
 */
static uint16_t input__amigaButtons;

/**
 * The key input.device repeats (the last one pressed), or
 * INPUT_AMIGA_NO_KEY, and milliseconds until its next repeat.
 */
static uint8_t input__amigaRepeatKey = INPUT_AMIGA_NO_KEY;
static int32_t input__amigaRepeatWait; /**< See input__amigaRepeatKey. */

/**
 * Milliseconds until input.device's next timer event.
 */
static int32_t input__amigaTimerWait;

/**
 * Vertical blanks times 1000 not yet counted as whole milliseconds by
 * input__amigaInputDevice.
 */
static uint32_t input__amigaInputFraction;

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Choose the rate of the vertical blank.
 *
 * \param	hertz			INPUT_AMIGA_NTSC_HZ (default) or
 * 							INPUT_AMIGA_PAL_HZ.
 *
 * \details	Not in the original, where the display decides. Call before
 * 			input_amigaInit.
 *
 ******************************************************************************/
void input_amigaSetFrameRate(
	uint16_t hertz
) {
	input__amigaRate = hertz;
}

/** ****************************************************************************
 *
 * \brief	Get the rate of the vertical blank.
 *
 * \return	Vertical blanks a second (INPUT_AMIGA_NTSC_HZ or
 * 			INPUT_AMIGA_PAL_HZ).
 *
 * \details	Not in the original; for waits measured in seconds.
 *
 ******************************************************************************/
uint16_t input_amigaFrameRate(void) {
	return input__amigaRate;
}

/** ****************************************************************************
 *
 * \brief	Start the vertical blank, add the game's interrupt server and
 * 			its input handler.
 *
 * \details	The Amiga mode's input_init. The vertical blank is the
 * 			machine's; the server is added by input__amigaAddServer, the
 * 			handler by input__amigaAddHandler (the original's start-up
 * 			calls 22:0716 for it).
 *
 ******************************************************************************/
void input_amigaInit(void) {
	input__amigaBeam = 0;
	input__amigaFrames = 0;
	input__amigaSignal = false;
	dos_blankStart(input__amigaRate, input__amigaVerticalBlank);
	input__amigaAddServer();
	input__amigaAddHandler();
}

/** ****************************************************************************
 *
 * \brief	Remove the game's input handler and interrupt server and stop
 * 			the vertical blank.
 *
 * \details	Port of FUN_00170704 (Amiga 22:0704) and FUN_001707b4 (Amiga
 * 			22:07b4). 22:0704 calls 22:09f4 when the handler was added: it
 * 			gives back the key repeat times saved from the preferences
 * 			(57:0x65a6..0x65b2), removes the handler (IND_REMHANDLER) and
 * 			closes input.device. 22:07b4 does RemIntServer and FreeMem of
 * 			the interrupt structure when it was added; like the original it
 * 			leaves 57:0x3b5c set.
 *
 ******************************************************************************/
void input_amigaShutdown(void) {
	if (input__amigaHandlerAdded) {
		dos_setKeyboardHandler(NULL);
		input__amigaHandlerAdded = false;
	}

	if (input__amigaServerAdded) {
		dos_blankStop();
	}
}

/** ****************************************************************************
 *
 * \brief	Frames counted by the game's interrupt server.
 *
 * \return	The long at 57:0x40f6.
 *
 ******************************************************************************/
uint32_t input_amigaFrames(void) {
	return input__amigaFrames;
}

/** ****************************************************************************
 *
 * \brief	Wait for the next vertical blank.
 *
 * \details	Replaces graphics.library WaitTOF, which the game calls
 * 			through GfxBase (57:0x1088) - 0x10e.
 *
 ******************************************************************************/
void input_amigaWaitFrame(void) {
	uint32_t start = input__amigaBeam;

	while (input__amigaBeam == start) {
		dos_service();
	}
}

/** ****************************************************************************
 *
 * \brief	Wait for the game's vertical blank signal and clear it.
 *
 * \details	The timer part of WaitEvent (Amiga 19:01c6): Wait on the
 * 			signal mask, then SetSignal(0, mask). As with exec's signals,
 * 			frames that passed while the game was busy count once: the
 * 			wait returns at once when the signal is already set.
 *
 ******************************************************************************/
void input_amigaWaitSignal(void) {
	while (!input__amigaSignal) {
		dos_service();
	}

	input__amigaSignal = false;
}

/** ****************************************************************************
 *
 * \brief	Send input.device an empty event, so the handler can move the
 * 			pointer by joystick.
 *
 * \details	Port of FUN_001707d8 (Amiga 22:07d8), which WaitEvent calls at
 * 			each vertical blank signal: IND_WRITEEVENT of a class NULL
 * 			event carrying the window's mouse position (unused).
 *
 ******************************************************************************/
void input_amigaNullEvent(void) {
	input__amigaSend(INPUT_AMIGA_CLASS_NULL, 0, 0, 0);
}

/** ****************************************************************************
 *
 * \brief	Put the pointer in the middle of the screen, the first time
 * 			only.
 *
 * \details	Port of FUN_0017082c (Amiga 22:082c), called with (0xa0, 100)
 * 			when the handler is added and by AmigaSetPointer (9:0b82):
 * 			IND_WRITEEVENT of a POINTERPOS event at twice the position,
 * 			once (57:0x3b82).
 *
 ******************************************************************************/
void input_amigaCenterPointer(void) {
	if (input__amigaCentered != 0) {
		return;
	}

	input__amigaSend(
		INPUT_AMIGA_CLASS_POINTERPOS,
		0,
		INPUT_AMIGA_CENTER_X * INPUT_AMIGA_UNITS,
		INPUT_AMIGA_CENTER_Y * INPUT_AMIGA_UNITS
	);
	input__amigaCentered = 1;
}

/** ****************************************************************************
 *
 * \brief	Let the next pointer change center the pointer again.
 *
 * \details	PC_1000_ab8b (Amiga 43:18d8) clears 57:3b82 on arriving on
 * 			the street.
 *
 ******************************************************************************/
void input_amigaAllowCenter(void) {
	input__amigaCentered = 0;
}

/** ****************************************************************************
 *
 * \brief	Choose the messages the game's window gets.
 *
 * \param	flags			INPUT_AMIGA_IDCMP_ bits; 0 stops them.
 *
 * \details	Stands in for intuition.library ModifyIDCMP. WaitEvent asks
 * 			for RAWKEY, MOUSEBUTTONS and MOUSEMOVE (0x418) and, when it
 * 			leaves, for none (19:018c, after replying to what waits). With
 * 			none, Intuition closes the port and the waiting messages go.
 *
 ******************************************************************************/
void input_amigaModifyIdcmp(
	uint32_t flags
) {
	input__amigaIdcmp = flags;

	if (flags == 0) {
		input__amigaCount = 0;
	}
}

/** ****************************************************************************
 *
 * \brief	Take the oldest message of the game's window.
 *
 * \param	pMessage		Output: the message.
 *
 * \return	false when none waits.
 *
 * \details	Stands in for exec GetMsg on the window's UserPort and
 * 			ReplyMsg.
 *
 ******************************************************************************/
bool input_amigaGetMessage(
	input_AmigaMessage * pMessage
) {
	if (input__amigaCount == 0) {
		return false;
	}

	*pMessage = input__amigaMessages[input__amigaFirst];
	input__amigaFirst = (input__amigaFirst + 1) % INPUT_AMIGA_QUEUE_SIZE;
	input__amigaCount--;

	return true;
}

/** ****************************************************************************
 *
 * \brief	The pointer's position on the screen.
 *
 * \param	pLeft			Output: column (the window's MouseX, +0xe).
 * \param	pTop			Output: row (the window's MouseY, +0xc).
 *
 ******************************************************************************/
void input_amigaPointer(
	int16_t * pLeft,
	int16_t * pTop
) {
	*pLeft = input__amigaPointerLeft;
	*pTop = input__amigaPointerTop;
}

/** ****************************************************************************
 *
 * \brief	The key code of a raw key.
 *
 * \param	rawKey			Amiga raw key code (release bit clear).
 *
 * \return	The word of the table at 57:0x39ac: '0'..'9', 'A'..'Z', ',',
 * 			'.', space, 8 (Backspace) and 13 (Return); 0 for other keys.
 *
 * \details	The table WaitEvent reads to store the key at 57:0x3a90.
 *
 ******************************************************************************/
uint16_t input_amigaKeyCode(
	uint16_t rawKey
) {
	if (rawKey >= INPUT_AMIGA_KEY_UP) {
		return 0;
	}

	return amiga_readU16(
		INPUT_AMIGA_HUNK,
		INPUT_AMIGA_KEY_TABLE + rawKey * 2U
	);
}

/** ****************************************************************************
 *
 * \brief	Whether a key, a mouse button or fire was pressed since
 * 			input_amigaClearAnyInput.
 *
 * \return	The word at 57:0x3b38 (1 or 0).
 *
 ******************************************************************************/
uint16_t input_amigaAnyInput(void) {
	return input__amigaAnyInput;
}

/** ****************************************************************************
 *
 * \brief	Forget earlier presses for input_amigaAnyInput.
 *
 ******************************************************************************/
void input_amigaClearAnyInput(void) {
	input__amigaAnyInput = 0;
}

/** ****************************************************************************
 *
 * \brief	Tell the handler whether text (not a number) is typed.
 *
 * \param	active			true while TextInput runs for text.
 *
 * \details	The word at 57:0x3bb4: TextInput (28:0000) sets it to "not
 * 			numeric" (57:0x3bb6 == 0), 28:02f0 clears it.
 *
 ******************************************************************************/
void input_amigaSetTextInput(
	bool active
) {
	input__amigaTextInput = active ? 1 : 0;
}

/** ****************************************************************************
 *
 * \brief	Let the handler keep the driving bits.
 *
 * \details	Port of FUN_00170a46 (Amiga 22:0a46): 57:0x3b34 = 1 and the
 * 			bits cleared. In mixed mode the PC's keyboard handler, joystick
 * 			and mouse drive the car instead (input__amigaDriveKey,
 * 			input_beginDriving), and input.device rests: it would take
 * 			the presses of the joystick's button and the mouse's motion.
 *
 ******************************************************************************/
void input_amigaBeginDriving(void) {
	input__amigaDriving = 1;
	input__amigaDrivingBits = 0;

	if (!amiga_rules()) {
		input__amigaPcInput = true;
		input__amigaKeyDown = 0;
		dos_setKeyboardHandler(input__amigaDriveKey);
		input_beginDriving();
	}

	/* The Amiga's own drives do not read Esc; those by the PC's rules do. */
	plat_setDriving(true, !amiga_rules());
}

/** ****************************************************************************
 *
 * \brief	Go back to moving the pointer.
 *
 * \details	Port of FUN_00170a52 (Amiga 22:0a52): 57:0x3b34 = 0. In mixed
 * 			mode input.device takes over again. What is still held then
 * 			counts as seen, so it does not click.
 *
 ******************************************************************************/
void input_amigaEndDriving(void) {
	input__amigaDriving = 0;

	if (input__amigaPcInput) {
		input_endDriving();
		dos_setKeyboardHandler(input__amigaKeyboard);
		input__amigaKeyDown = 0;
		input__amigaRepeatKey = INPUT_AMIGA_NO_KEY;
		input__amigaButtons = dos_mouseButtons();
		input__amigaFireHeld = 1;
		input__amigaPcInput = false;
	}

	plat_setDriving(false, false);
}

/** ****************************************************************************
 *
 * \brief	The driving bits.
 *
 * \return	The word at 57:0x40f4 (INPUT_AMIGA_GAS...).
 *
 ******************************************************************************/
uint16_t input_amigaDrivingBits(void) {
	return input__amigaDrivingBits;
}

/** ****************************************************************************
 *
 * \brief	Store the driving bits.
 *
 * \param	bits			New word for 57:0x40f4.
 *
 * \details	TimerIsr2 (42:00b6) clears INPUT_AMIGA_FIRE once it has used
 * 			it.
 *
 ******************************************************************************/
void input_amigaSetDrivingBits(
	uint16_t bits
) {
	input__amigaDrivingBits = bits;
}

/** ****************************************************************************
 *
 * \brief	Whether fire is in the driving bits.
 *
 * \return	INPUT_AMIGA_FIRE or 0.
 *
 * \details	Port of FUN_00170a3e (Amiga 22:0a3e).
 *
 ******************************************************************************/
uint16_t input_amigaFire(void) {
	return input__amigaDrivingBits & INPUT_AMIGA_FIRE;
}

/** ****************************************************************************
 *
 * \brief	Whether Ctrl turned the sound effects off.
 *
 * \return	The word at 57:0x3b36 (bit 0).
 *
 ******************************************************************************/
uint16_t input_amigaEffectsOff(void) {
	return input__amigaEffectsOff;
}

/** ****************************************************************************
 *
 * \brief	The vertical blank interrupt: count the frame, run the
 * 			interrupt servers and input.device.
 *
 * \details	Not in the original (the machine's interrupt). The only server
 * 			is the game's, once added. input.device rests during a drive in
 * 			mixed mode.
 *
 ******************************************************************************/
static void input__amigaVerticalBlank(void) {
	input__amigaBeam++;

	if (input__amigaServerAdded) {
		input__amigaServer();
	}

	if (input__amigaHandlerAdded && !input__amigaPcInput) {
		input__amigaInputDevice();
	}
}

/** ****************************************************************************
 *
 * \brief	The game's vertical blank server "VBInt": count a frame and
 * 			signal the game's task.
 *
 * \details	Port of LAB_000101c0 (Amiga 0:01c0): adds 1 to the long that
 * 			is_Data + 8 points to (57:0x40f6), then Signal(task, mask)
 * 			with the task and mask at is_Data (57:0x659a, 57:0x6596).
 *
 ******************************************************************************/
static void input__amigaServer(void) {
	input__amigaFrames++;
	input__amigaSignal = true;
}

/** ****************************************************************************
 *
 * \brief	Add the game's vertical blank server.
 *
 * \details	Port of FUN_00170734 (Amiga 22:0734): AllocMem of the
 * 			interrupt structure (node type 2, priority -60, name "VBInt",
 * 			data 57:0x6596: signal mask, FindTask(0), pointer to
 * 			57:0x40f6), AddIntServer(INTB_VERTB) and 57:0x3b5c = 1. The
 * 			signal is allocated earlier (57:0x10ec, HUNK_05 5:0000).
 *
 ******************************************************************************/
static void input__amigaAddServer(void) {
	input__amigaSignal = false;
	input__amigaServerAdded = true;
}

/** ****************************************************************************
 *
 * \brief	Add the game's input handler and set the key repeat.
 *
 * \details	Port of FUN_00170716 (Amiga 22:0716) and FUN_00170954 (Amiga
 * 			22:0954): saves the preferences' key repeat times, opens
 * 			input.device, adds the handler (22:0000 through the glue at
 * 			0:01a8, priority 0x33: ahead of Intuition's 50), centers the
 * 			pointer (22:082c) and sets both the repeat delay and the repeat
 * 			period to 12 ms (22:0898: IND_SETTHRESH and IND_SETPERIOD). The
 * 			port's input.device reads the keyboard through dos and the
 * 			mouse and joystick at each vertical blank.
 *
 ******************************************************************************/
static void input__amigaAddHandler(void) {
	input__amigaKeyDown = 0;
	input__amigaDriving = 0;
	input__amigaPcInput = false;
	input__amigaAnyInput = 0;
	input__amigaDrivingBits = 0;
	input__amigaStickUsed = 0;
	input__amigaFireHeld = 0;
	input__amigaCentered = 0;
	input__amigaIdcmp = 0;
	input__amigaCount = 0;
	input__amigaRepeatKey = INPUT_AMIGA_NO_KEY;
	input__amigaTimerWait = INPUT_AMIGA_TIMER_MS;
	input__amigaInputFraction = 0;
	(void)dos_mouseReset();
	input__amigaButtons = 0;
	dos_setKeyboardHandler(input__amigaKeyboard);
	input__amigaHandlerAdded = true;
	input_amigaCenterPointer();
}

/** ****************************************************************************
 *
 * \brief	input.device's work between two vertical blanks: the mouse,
 * 			the key repeat and the timer events.
 *
 * \details	Not in the original (input.device and the hardware). The host
 * 			mouse becomes RAWMOUSE events (2 units a pixel, as the dos
 * 			mouse driver's mickeys), the held key repeats every 12 ms
 * 			after 12 ms, and a TIMER event comes every 100 ms. Outside
 * 			driving the mouse driver is told where the pointer is, so a
 * 			move of the host pointer brings the game's pointer to it.
 *
 ******************************************************************************/
static void input__amigaInputDevice(void) {
	input__amigaInputFraction += 1000U;

	int32_t elapsed = (int32_t)(input__amigaInputFraction / input__amigaRate);

	input__amigaInputFraction %= input__amigaRate;

	int16_t moveX;
	int16_t moveY;

	if (input__amigaDriving == 0) {
		dos_mouseSetPosition(input__amigaPointerLeft, input__amigaPointerTop);
	}

	dos_mouseMotion(&moveX, &moveY);

	if (moveX != 0 || moveY != 0) {
		input__amigaSend(
			INPUT_AMIGA_CLASS_RAWMOUSE,
			INPUT_AMIGA_NOBUTTON,
			moveX,
			moveY
		);
	}

	uint16_t buttons = dos_mouseButtons();
	uint16_t changed = buttons ^ input__amigaButtons;

	input__amigaButtons = buttons;

	if (changed & 1) {
		input__amigaSend(
			INPUT_AMIGA_CLASS_RAWMOUSE,
			(buttons & 1)
				? INPUT_AMIGA_LBUTTON
				: INPUT_AMIGA_LBUTTON | INPUT_AMIGA_KEY_UP,
			0,
			0
		);
	}

	if (changed & 2) {
		input__amigaSend(
			INPUT_AMIGA_CLASS_RAWMOUSE,
			(buttons & 2)
				? INPUT_AMIGA_RBUTTON
				: INPUT_AMIGA_RBUTTON | INPUT_AMIGA_KEY_UP,
			0,
			0
		);
	}

	if (input__amigaRepeatKey != INPUT_AMIGA_NO_KEY) {
		input__amigaRepeatWait -= elapsed;

		while (input__amigaRepeatWait <= 0) {
			input__amigaSend(
				INPUT_AMIGA_CLASS_RAWKEY,
				input__amigaRepeatKey,
				0,
				0
			);
			input__amigaRepeatWait += INPUT_AMIGA_REPEAT_MS;
		}
	}

	input__amigaTimerWait -= elapsed;

	while (input__amigaTimerWait <= 0) {
		input__amigaSend(INPUT_AMIGA_CLASS_TIMER, 0, 0, 0);
		input__amigaTimerWait += INPUT_AMIGA_TIMER_MS;
	}
}

/** ****************************************************************************
 *
 * \brief	The dos keyboard handler of a drive in mixed mode.
 *
 * \param	scanCode		Scan code set 1, bit 7 set for a release.
 *
 * \details	The keys drive as on the PC (input_keyboardInterrupt). Only Ctrl
 * 			and M stay those of the Amiga (input__amigaHandler), since its
 * 			sound plays: Ctrl turns all sound off or on, M the music, where
 * 			it is allowed. Only the first press counts.
 *
 ******************************************************************************/
static void input__amigaDriveKey(
	uint8_t scanCode
) {
	uint8_t index = scanCode & 0x7f;
	bool	released = (scanCode & 0x80) != 0;
	uint8_t rawKey = index < sizeof input__amigaRawKeys
		? input__amigaRawKeys[index]
		: INPUT_AMIGA_NO_KEY;

	if (rawKey != INPUT_AMIGA_KEY_CONTROL && rawKey != INPUT_AMIGA_KEY_M) {
		input_keyboardInterrupt(scanCode);

		return;
	}

	if (released) {
		input__amigaKeyDown = 0;
	} else if (input__amigaKeyDown == 0) {
		input__amigaKeyDown = 1;

		if (rawKey == INPUT_AMIGA_KEY_CONTROL) {
			input__amigaEffectsOff ^= 1;
			music_amigaMute(input__amigaEffectsOff != 0);
		} else if (music_amigaAllowed()) {
			music_amigaToggle();
		}
	}
}

/** ****************************************************************************
 *
 * \brief	The dos keyboard handler of the Amiga mode: send the key to
 * 			input.device as a raw key.
 *
 * \param	scanCode		Scan code set 1, bit 7 set for a release.
 *
 * \details	Not in the original (the Amiga keyboard). A press also starts
 * 			the key repeat for that key; its release stops it.
 *
 ******************************************************************************/
static void input__amigaKeyboard(
	uint8_t scanCode
) {
	uint8_t index = scanCode & 0x7f;

	if (index >= sizeof input__amigaRawKeys) {
		return;
	}

	uint8_t rawKey = input__amigaRawKeys[index];

	if (rawKey == INPUT_AMIGA_NO_KEY) {
		return;
	}

	if (scanCode & 0x80) {
		if (rawKey == input__amigaRepeatKey) {
			input__amigaRepeatKey = INPUT_AMIGA_NO_KEY;
		}

		input__amigaSend(
			INPUT_AMIGA_CLASS_RAWKEY,
			rawKey | INPUT_AMIGA_KEY_UP,
			0,
			0
		);

		return;
	}

	input__amigaRepeatKey = rawKey;
	input__amigaRepeatWait = INPUT_AMIGA_REPEAT_MS;
	input__amigaSend(INPUT_AMIGA_CLASS_RAWKEY, rawKey, 0, 0);
}

/** ****************************************************************************
 *
 * \brief	Pass an event through the game's handler to Intuition.
 *
 * \param	eventClass		INPUT_AMIGA_CLASS_ value.
 * \param	code			Raw key or button code.
 * \param	moveX			Mouse units right (POINTERPOS: column).
 * \param	moveY			Mouse units down (POINTERPOS: row).
 *
 * \details	input.device's handler chain: the game's handler first, then
 * 			Intuition with what it returns.
 *
 ******************************************************************************/
static void input__amigaSend(
	uint8_t	 eventClass,
	uint16_t code,
	int16_t	 moveX,
	int16_t	 moveY
) {
	input__AmigaEvent event = {
		.eventClass = eventClass,
		.code = code,
		.moveX = moveX,
		.moveY = moveY,
	};

	const input__AmigaEvent * pPassed = input__amigaHandler(&event);

	if (pPassed != NULL) {
		input__amigaIntuition(pPassed);
	}
}

/** ****************************************************************************
 *
 * \brief	The game's input handler.
 *
 * \param	pEvent			The event.
 *
 * \return	The event to pass on (pEvent or input__amigaMouseEvent), or
 * 			NULL to drop it.
 *
 * \details	Port of HUNK_22 (Amiga 22:0000), first part. For a raw key
 * 			other than a direction key only the first press passes: its
 * 			repeats and its release are dropped (57:0x3b58). Ctrl toggles
 * 			all sound (57:0x3b36 bit 0, then 21:03ec). M, outside text
 * 			input and with music allowed, starts the music (16:11f4) or
 * 			stops it (16:119a). Clearing 57:0x698c, which starts the
 * 			engine's sound on the road, comes with that sound. Other keys,
 * 			mouse buttons and fire set 57:0x3b38. Not ported: it also
 * 			clears the left Amiga key's qualifier (no Amiga-key
 * 			shortcuts), and the port passes one event at a time where
 * 			input.device may pass a chain.
 *
 ******************************************************************************/
static const input__AmigaEvent * input__amigaHandler(
	const input__AmigaEvent * pEvent
) {
	if (pEvent->eventClass == INPUT_AMIGA_CLASS_RAWKEY) {
		bool	 released = (pEvent->code & INPUT_AMIGA_KEY_UP) != 0;
		uint16_t key = pEvent->code & (uint16_t)~INPUT_AMIGA_KEY_UP;

		if (!input__amigaRepeatingKey(key)) {
			if (input__amigaKeyDown == 0 && !released) {
				input__amigaKeyDown = 1;
			} else {
				if (released) {
					input__amigaKeyDown = 0;
				}

				return NULL;
			}
		}

		if (pEvent->code == INPUT_AMIGA_KEY_CONTROL) {
			input__amigaEffectsOff ^= 1;
			music_amigaMute(input__amigaEffectsOff != 0);
		}

		if (input__amigaTextInput == 0 &&
			pEvent->code == INPUT_AMIGA_KEY_M && music_amigaAllowed()) {
			music_amigaToggle();
		}

		if (pEvent->code != INPUT_AMIGA_KEY_CONTROL &&
			pEvent->code != INPUT_AMIGA_KEY_M) {
			input__amigaAnyInput = 1;
		}
	}

	if (pEvent->eventClass == INPUT_AMIGA_CLASS_TIMER) {
		if (input__amigaJoystick(0) & INPUT_AMIGA_FIRE) {
			input__amigaAnyInput = 1;
		}
	}

	if (input__amigaDriving != 0) {
		return input__amigaDrivingEvent(pEvent);
	}

	return input__amigaMenuEvent(pEvent);
}

/** ****************************************************************************
 *
 * \brief	Whether a raw key is one whose repeats the handler passes.
 *
 * \param	key				Raw key code, release bit clear.
 *
 * \return	true for keypad 1..4 and 6..9 and the cursor keys.
 *
 * \details	Part of HUNK_22 (Amiga 22:0014..0052).
 *
 ******************************************************************************/
static bool input__amigaRepeatingKey(
	uint16_t key
) {
	switch (key) {
		case 0x1d:
		case 0x1e:
		case 0x1f:
		case 0x2d:
		case 0x2f:
		case 0x3d:
		case 0x3e:
		case 0x3f:
		case INPUT_AMIGA_KEY_UP_ARROW:
		case INPUT_AMIGA_KEY_DOWN:
		case INPUT_AMIGA_KEY_RIGHT:
		case INPUT_AMIGA_KEY_LEFT:
			return true;

		default:
			return false;
	}
}

/** ****************************************************************************
 *
 * \brief	The handler outside driving: keys and the joystick move the
 * 			pointer and click.
 *
 * \param	pEvent			The event.
 *
 * \return	The event to pass on, or NULL.
 *
 * \details	Part of HUNK_22 (Amiga 22:0108..02b2). A cursor key moves the
 * 			pointer 4 units, keypad 0 and the space bar (not in text
 * 			input) click; cursor key releases are dropped. At each empty
 * 			event (WaitEvent sends one a frame) the joystick moves the
 * 			pointer 4 units (57:0x6590) a direction, and fire clicks once
 * 			a press; without the joystick the empty event is dropped. The
 * 			mouse sums are cleared.
 *
 ******************************************************************************/
static const input__AmigaEvent * input__amigaMenuEvent(
	const input__AmigaEvent * pEvent
) {
	input__AmigaEvent * pMouse = &input__amigaMouseEvent;

	if (pEvent->eventClass == INPUT_AMIGA_CLASS_RAWMOUSE &&
		(pEvent->code == INPUT_AMIGA_RBUTTON ||
		 pEvent->code == INPUT_AMIGA_LBUTTON)) {
		input__amigaAnyInput = 1;
	}

	if (pEvent->eventClass == INPUT_AMIGA_CLASS_RAWKEY) {
		pMouse->moveY = 0;
		pMouse->moveX = 0;
		pMouse->code = INPUT_AMIGA_NOBUTTON;

		switch (pEvent->code) {
			case INPUT_AMIGA_KEY_SPACE:
				if (input__amigaTextInput != 0) {
					return pEvent;
				}

				pMouse->code = INPUT_AMIGA_LBUTTON;
				return pMouse;

			case INPUT_AMIGA_KEY_KEYPAD_0:
				pMouse->code = INPUT_AMIGA_LBUTTON;
				return pMouse;

			case INPUT_AMIGA_KEY_UP_ARROW:
				pMouse->moveY = -INPUT_AMIGA_KEY_STEP;
				return pMouse;

			case INPUT_AMIGA_KEY_DOWN:
				pMouse->moveY = INPUT_AMIGA_KEY_STEP;
				return pMouse;

			case INPUT_AMIGA_KEY_LEFT:
				pMouse->moveX = -INPUT_AMIGA_KEY_STEP;
				return pMouse;

			case INPUT_AMIGA_KEY_RIGHT:
				pMouse->moveX = INPUT_AMIGA_KEY_STEP;
				return pMouse;

			case INPUT_AMIGA_KEY_UP_ARROW | INPUT_AMIGA_KEY_UP:
			case INPUT_AMIGA_KEY_DOWN | INPUT_AMIGA_KEY_UP:
			case INPUT_AMIGA_KEY_LEFT | INPUT_AMIGA_KEY_UP:
			case INPUT_AMIGA_KEY_RIGHT | INPUT_AMIGA_KEY_UP:
				return NULL;

			default:
				return pEvent;
		}
	}

	if (pEvent->eventClass != INPUT_AMIGA_CLASS_NULL) {
		return pEvent;
	}

	input__amigaMouseX = 0;
	input__amigaMouseY = 0;

	uint16_t bits = input__amigaJoystick(0);

	if (bits == 0) {
		input__amigaFireHeld = 0;

		return NULL;
	}

	pMouse->moveY = 0;
	pMouse->moveX = 0;
	pMouse->code = INPUT_AMIGA_NOBUTTON;

	if (bits & INPUT_AMIGA_RIGHT) {
		pMouse->moveX += INPUT_AMIGA_STICK_STEP;
	}

	if (bits & INPUT_AMIGA_LEFT) {
		pMouse->moveX -= INPUT_AMIGA_STICK_STEP;
	}

	if (bits & INPUT_AMIGA_BRAKE) {
		pMouse->moveY += INPUT_AMIGA_STICK_STEP;
	}

	if (bits & INPUT_AMIGA_GAS) {
		pMouse->moveY -= INPUT_AMIGA_STICK_STEP;
	}

	if ((bits & INPUT_AMIGA_FIRE) == 0) {
		input__amigaFireHeld = 0;
	} else if (input__amigaFireHeld == 0) {
		input__amigaFireHeld = 1;
		pMouse->code = INPUT_AMIGA_LBUTTON;
	}

	return pMouse;
}

/** ****************************************************************************
 *
 * \brief	The handler while driving: keep the driving bits.
 *
 * \param	pEvent			The event.
 *
 * \return	The event to pass on, or NULL.
 *
 * \details	Part of HUNK_22 (Amiga 22:02b6..0362). Empty events are
 * 			dropped, all others pass. Keys set and clear bits at once
 * 			(22:0568), so do the mouse buttons (22:036c: right button gas,
 * 			left button fire); mouse travel is summed (22:03ae). The
 * 			joystick is read only at timer events, 10 times a second
 * 			(22:04b8): while it is moved it owns the bits and fire counts
 * 			once a press; once let go, the bits are cleared once. Without
 * 			the joystick the timer event turns the mouse sums into steering
 * 			and braking (22:0446).
 *
 ******************************************************************************/
static const input__AmigaEvent * input__amigaDrivingEvent(
	const input__AmigaEvent * pEvent
) {
	if (pEvent->eventClass == INPUT_AMIGA_CLASS_NULL) {
		return NULL;
	}

	uint16_t bits = input__amigaDrivingBits;

	switch (pEvent->eventClass) {
		case INPUT_AMIGA_CLASS_TIMER:
			bits = input__amigaJoystick(bits);

			if (input__amigaStickUsed == 0) {
				input__amigaFireHeld = 0;
				bits = input__amigaSteerByMouse(bits);
			} else if (bits == 0) {
				input__amigaStickUsed = 0;
			} else if ((bits & INPUT_AMIGA_FIRE) == 0) {
				input__amigaFireHeld = 0;
			} else if (input__amigaFireHeld == 0) {
				input__amigaFireHeld = 1;
			} else {
				bits &= (uint16_t)~INPUT_AMIGA_FIRE;
			}

			break;

		case INPUT_AMIGA_CLASS_RAWMOUSE:
			bits = input__amigaMouseButtonBits(pEvent, bits);
			input__amigaMouseMotion(pEvent);
			break;

		case INPUT_AMIGA_CLASS_RAWKEY:
			bits = input__amigaKeyBits(pEvent, bits);
			break;

		default:
			break;
	}

	input__amigaDrivingBits = bits;

	return pEvent;
}

/** ****************************************************************************
 *
 * \brief	Read the joystick in port 2.
 *
 * \param	bits			Bits to keep when the joystick rests and was
 * 							not in use.
 *
 * \return	The joystick's bits (INPUT_AMIGA_GAS for up, INPUT_AMIGA_BRAKE
 * 			for down, left, right, fire), or bits when it rests and was not
 * 			in use, or 0 when it rests after use.
 *
 * \details	Port of FUN_001704b8 (Amiga 22:04b8): JOY1DAT (0xdff00c) and
 * 			the fire bit of CIA A (0xbfe001 bit 7). A moved joystick sets
 * 			57:0x3b3e. The port reads the host joystick through dos: half
 * 			way off center counts as moved, button 1 is fire.
 *
 ******************************************************************************/
static uint16_t input__amigaJoystick(
	uint16_t bits
) {
	int16_t	 countX;
	int16_t	 countY;
	uint8_t	 buttons;
	uint16_t stick = 0;

	if (dos_joystickRead(&countX, &countY, &buttons)) {
		if (countX >= INPUT_AMIGA_STICK_HIGH) {
			stick |= INPUT_AMIGA_RIGHT;
		}

		if (countX < INPUT_AMIGA_STICK_LOW) {
			stick |= INPUT_AMIGA_LEFT;
		}

		if (countY >= INPUT_AMIGA_STICK_HIGH) {
			stick |= INPUT_AMIGA_BRAKE;
		}

		if (countY < INPUT_AMIGA_STICK_LOW) {
			stick |= INPUT_AMIGA_GAS;
		}

		if (buttons & 1) {
			stick |= INPUT_AMIGA_FIRE;
		}
	}

	if (stick != 0) {
		input__amigaStickUsed = 1;

		return stick;
	}

	return input__amigaStickUsed == 0 ? bits : 0;
}

/** ****************************************************************************
 *
 * \brief	Turn the mouse sums into steering and braking.
 *
 * \param	bits			Driving bits.
 *
 * \return	The new driving bits.
 *
 * \details	Port of FUN_00170446 (Amiga 22:0446): more than 10 units
 * 			sideways steer that way and use up 10; less stops steering
 * 			and clears the sum. More than 20 units down brake and use up
 * 			20; less (but some) stops braking.
 *
 ******************************************************************************/
static uint16_t input__amigaSteerByMouse(
	uint16_t bits
) {
	uint16_t steer = INPUT_AMIGA_LEFT | INPUT_AMIGA_RIGHT;

	if (input__amigaMouseX > INPUT_AMIGA_STEER_STEP) {
		bits = (uint16_t)((bits & ~INPUT_AMIGA_LEFT) | INPUT_AMIGA_RIGHT);
		input__amigaMouseX -= INPUT_AMIGA_STEER_STEP;
	} else if (input__amigaMouseX < -INPUT_AMIGA_STEER_STEP) {
		bits = (uint16_t)((bits & ~INPUT_AMIGA_RIGHT) | INPUT_AMIGA_LEFT);
		input__amigaMouseX += INPUT_AMIGA_STEER_STEP;
	} else if (input__amigaMouseX != 0) {
		bits &= (uint16_t)~steer;
		input__amigaMouseX = 0;
	}

	if (input__amigaMouseY > INPUT_AMIGA_BRAKE_STEP) {
		bits |= INPUT_AMIGA_BRAKE;
		input__amigaMouseY -= INPUT_AMIGA_BRAKE_STEP;
	} else if (input__amigaMouseY > 0) {
		bits &= (uint16_t)~INPUT_AMIGA_BRAKE;
		input__amigaMouseY = 0;
	}

	return bits;
}

/** ****************************************************************************
 *
 * \brief	Driving bits of the mouse buttons.
 *
 * \param	pEvent			A RAWMOUSE event.
 * \param	bits			Driving bits.
 *
 * \return	The new driving bits.
 *
 * \details	Port of FUN_0017036c (Amiga 22:036c): the right button is gas,
 * 			the left button fire, each while held.
 *
 ******************************************************************************/
static uint16_t input__amigaMouseButtonBits(
	const input__AmigaEvent * pEvent,
	uint16_t				  bits
) {
	switch (pEvent->code) {
		case INPUT_AMIGA_RBUTTON:
			bits |= INPUT_AMIGA_GAS;
			break;

		case INPUT_AMIGA_LBUTTON:
			bits |= INPUT_AMIGA_FIRE;
			break;

		case INPUT_AMIGA_RBUTTON | INPUT_AMIGA_KEY_UP:
			bits &= (uint16_t)~INPUT_AMIGA_GAS;
			break;

		case INPUT_AMIGA_LBUTTON | INPUT_AMIGA_KEY_UP:
			bits &= (uint16_t)~INPUT_AMIGA_FIRE;
			break;

		default:
			break;
	}

	return bits;
}

/** ****************************************************************************
 *
 * \brief	Add mouse travel to the mouse sums.
 *
 * \param	pEvent			A RAWMOUSE event.
 *
 * \details	Port of FUN_001703ae (Amiga 22:03ae): from rest, moves under
 * 			10 units are ignored. The sideways sum stays within -0x50..0x50
 * 			(checked only when it moved sideways), the downward one within
 * 			0..0x50.
 *
 ******************************************************************************/
static void input__amigaMouseMotion(
	const input__AmigaEvent * pEvent
) {
	int16_t moveX = pEvent->moveX;
	int16_t moveY = pEvent->moveY;

	if (input__amigaMouseX == 0 && moveX > -INPUT_AMIGA_DEAD_ZONE &&
		moveX < INPUT_AMIGA_DEAD_ZONE) {
		moveX = 0;
	}

	if (input__amigaMouseY == 0 && moveY > -INPUT_AMIGA_DEAD_ZONE &&
		moveY < INPUT_AMIGA_DEAD_ZONE) {
		moveY = 0;
	}

	input__amigaMouseX = (int16_t)(input__amigaMouseX + moveX);
	input__amigaMouseY = (int16_t)(input__amigaMouseY + moveY);

	if (moveX != 0) {
		if (input__amigaMouseX > INPUT_AMIGA_MOUSE_MAX) {
			input__amigaMouseX = INPUT_AMIGA_MOUSE_MAX;
		} else if (input__amigaMouseX < -INPUT_AMIGA_MOUSE_MAX) {
			input__amigaMouseX = -INPUT_AMIGA_MOUSE_MAX;
		}
	}

	if (input__amigaMouseY > INPUT_AMIGA_MOUSE_MAX) {
		input__amigaMouseY = INPUT_AMIGA_MOUSE_MAX;
	} else if (input__amigaMouseY < 0) {
		input__amigaMouseY = 0;
	}
}

/** ****************************************************************************
 *
 * \brief	Driving bits of the keys.
 *
 * \param	pEvent			A RAWKEY event.
 * \param	bits			Driving bits.
 *
 * \return	The new driving bits.
 *
 * \details	Port of FUN_00170568 (Amiga 22:0568): keypad 7, 8, 9 and
 * 			cursor up are gas; 1, 2, 3 and cursor down brake; 7, 4, 1 and
 * 			cursor left steer left; 9, 6, 3 and cursor right steer right;
 * 			the space bar is fire. A press sets the bit, a release clears
 * 			it.
 *
 ******************************************************************************/
static uint16_t input__amigaKeyBits(
	const input__AmigaEvent * pEvent,
	uint16_t				  bits
) {
	for (int bit = 0; bit < 4; bit++) {
		for (int index = 0; index < 4; index++) {
			uint16_t key = input__amigaDrivingKeys[bit][index];

			if (pEvent->code == key) {
				bits |= (uint16_t)(1U << bit);
			} else if (pEvent->code == (key | INPUT_AMIGA_KEY_UP)) {
				bits &= (uint16_t)~(1U << bit);
			}
		}
	}

	if (pEvent->code == INPUT_AMIGA_KEY_SPACE) {
		bits |= INPUT_AMIGA_FIRE;
	} else if (pEvent->code == (INPUT_AMIGA_KEY_SPACE | INPUT_AMIGA_KEY_UP)) {
		bits &= (uint16_t)~INPUT_AMIGA_FIRE;
	}

	return bits;
}

/** ****************************************************************************
 *
 * \brief	Intuition's part of an event: move the pointer and tell the
 * 			game's window.
 *
 * \param	pEvent			The event the handler passed on.
 *
 * \details	Not in the original (intuition.library), only what the game
 * 			needs: RAWKEY events become RAWKEY messages; RAWMOUSE events
 * 			move the pointer (2 units a pixel, within the 320 x 200
 * 			screen; no mouse acceleration) and become MOUSEMOVE and
 * 			MOUSEBUTTONS messages; POINTERPOS puts the pointer at half its
 * 			position. Each message carries the pointer position. A waiting
 * 			MOUSEMOVE message is updated rather than another one queued.
 *
 ******************************************************************************/
static void input__amigaIntuition(
	const input__AmigaEvent * pEvent
) {
	switch (pEvent->eventClass) {
		case INPUT_AMIGA_CLASS_RAWKEY:
			input__amigaQueue(INPUT_AMIGA_IDCMP_RAWKEY, pEvent->code);
			break;

		case INPUT_AMIGA_CLASS_POINTERPOS:
			input__amigaPointerLeft =
				(int16_t)(pEvent->moveX / INPUT_AMIGA_UNITS);
			input__amigaPointerTop =
				(int16_t)(pEvent->moveY / INPUT_AMIGA_UNITS);
			input__amigaUnitsX = 0;
			input__amigaUnitsY = 0;
			break;

		case INPUT_AMIGA_CLASS_RAWMOUSE: {
			int16_t oldLeft = input__amigaPointerLeft;
			int16_t oldTop = input__amigaPointerTop;

			input__amigaUnitsX = (int16_t)(input__amigaUnitsX + pEvent->moveX);
			input__amigaUnitsY = (int16_t)(input__amigaUnitsY + pEvent->moveY);

			int16_t left = (int16_t)(input__amigaPointerLeft +
									 input__amigaUnitsX / INPUT_AMIGA_UNITS);
			int16_t top = (int16_t)(input__amigaPointerTop +
									input__amigaUnitsY / INPUT_AMIGA_UNITS);

			input__amigaUnitsX %= INPUT_AMIGA_UNITS;
			input__amigaUnitsY %= INPUT_AMIGA_UNITS;

			if (left < 0) {
				left = 0;
			} else if (left >= INPUT_AMIGA_WIDTH) {
				left = INPUT_AMIGA_WIDTH - 1;
			}

			if (top < 0) {
				top = 0;
			} else if (top >= INPUT_AMIGA_HEIGHT) {
				top = INPUT_AMIGA_HEIGHT - 1;
			}

			input__amigaPointerLeft = left;
			input__amigaPointerTop = top;

			if (left != oldLeft || top != oldTop) {
				input__amigaQueue(INPUT_AMIGA_IDCMP_MOUSEMOVE, 0);
			}

			if (pEvent->code != INPUT_AMIGA_NOBUTTON) {
				input__amigaQueue(
					INPUT_AMIGA_IDCMP_MOUSEBUTTONS,
					pEvent->code
				);
			}

			break;
		}

		default:
			break;
	}
}

/** ****************************************************************************
 *
 * \brief	Queue a message for the game's window, if it asked for the
 * 			class.
 *
 * \param	messageClass	INPUT_AMIGA_IDCMP_ value.
 * \param	code			Raw key or button code.
 *
 * \details	Not in the original (Intuition). A full queue drops the new
 * 			message.
 *
 ******************************************************************************/
static void input__amigaQueue(
	uint32_t messageClass,
	uint16_t code
) {
	if ((input__amigaIdcmp & messageClass) == 0) {
		return;
	}

	if (messageClass == INPUT_AMIGA_IDCMP_MOUSEMOVE && input__amigaCount > 0) {
		int last = (input__amigaFirst + input__amigaCount - 1) %
			INPUT_AMIGA_QUEUE_SIZE;
		input_AmigaMessage * pLast = &input__amigaMessages[last];

		if (pLast->messageClass == INPUT_AMIGA_IDCMP_MOUSEMOVE) {
			pLast->mouseLeft = input__amigaPointerLeft;
			pLast->mouseTop = input__amigaPointerTop;

			return;
		}
	}

	if (input__amigaCount == INPUT_AMIGA_QUEUE_SIZE) {
		return;
	}

	int slot = (input__amigaFirst + input__amigaCount) %
		INPUT_AMIGA_QUEUE_SIZE;
	input_AmigaMessage * pMessage = &input__amigaMessages[slot];

	pMessage->messageClass = messageClass;
	pMessage->code = code;
	pMessage->mouseLeft = input__amigaPointerLeft;
	pMessage->mouseTop = input__amigaPointerTop;
	input__amigaCount++;
}

/** ****************************************************************************
 *
 * \brief	Send a scripted pointer move through the Amiga input handler.
 *
 * \param	left			Screen column.
 * \param	top				Screen row.
 *
 * \details	A mouse event like a real one, so the window gets a MOUSEMOVE
 * 			message. A POINTERPOS event sends none.
 *
 ******************************************************************************/
void input_amigaTestMove(
	int16_t left,
	int16_t top
) {
	input__amigaSend(
		INPUT_AMIGA_CLASS_RAWMOUSE,
		INPUT_AMIGA_NOBUTTON,
		(int16_t)((left - input__amigaPointerLeft) * INPUT_AMIGA_UNITS),
		(int16_t)((top - input__amigaPointerTop) * INPUT_AMIGA_UNITS)
	);
}

/** ****************************************************************************
 *
 * \brief	Send a scripted click through the Amiga input handler.
 *
 * \param	left			Screen column.
 * \param	top				Screen row.
 *
 ******************************************************************************/
void input_amigaTestClick(
	int16_t left,
	int16_t top
) {
	input__amigaSend(
		INPUT_AMIGA_CLASS_POINTERPOS,
		0,
		(int16_t)(left * INPUT_AMIGA_UNITS),
		(int16_t)(top * INPUT_AMIGA_UNITS)
	);
	input__amigaSend(INPUT_AMIGA_CLASS_RAWMOUSE, INPUT_AMIGA_LBUTTON, 0, 0);
	input__amigaSend(
		INPUT_AMIGA_CLASS_RAWMOUSE,
		INPUT_AMIGA_LBUTTON | INPUT_AMIGA_KEY_UP,
		0,
		0
	);
}
