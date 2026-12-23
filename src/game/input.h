/** ****************************************************************************
 *
 * \file	input.h
 *
 * \brief	Timer, keyboard and mouse: the game's interrupt handlers and the
 * 			functions that read them.
 *
 * \details	The game reprograms the timer to 72.8 Hz and counts ticks in
 * 			globals_ticks; every delay in the game is measured in these
 * 			ticks. Its own keyboard handler turns scan codes into key codes
 * 			(globals_keyCodes), cursor directions and clicks. In the port
 * 			the handlers run from dos_service (see dos.h).
 *
 ******************************************************************************/

#ifndef GAME_INPUT_H_INCLUDED
#define GAME_INPUT_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define INPUT_TIMER_DIVISOR 0x4000 /**< 1193182 / 16384 = 72.8 Hz. */

#define INPUT_AMIGA_NTSC_HZ 60 /**< Amiga vertical blanks a second (NTSC). */
#define INPUT_AMIGA_PAL_HZ	50 /**< The same on a PAL Amiga (--pal). */

/* Amiga mode: Intuition messages, raw keys, driving bits */

#define INPUT_AMIGA_IDCMP_MOUSEBUTTONS 0x0008 /**< IDCMP class MOUSEBUTTONS. */
#define INPUT_AMIGA_IDCMP_MOUSEMOVE	   0x0010 /**< IDCMP class MOUSEMOVE. */
#define INPUT_AMIGA_IDCMP_RAWKEY	   0x0400 /**< IDCMP class RAWKEY. */

#define INPUT_AMIGA_SELECTDOWN		   0x68 /**< MOUSEBUTTONS: left down. */
#define INPUT_AMIGA_KEY_UP			   0x80 /**< Raw key code bit: released. */

#define INPUT_AMIGA_GAS				   0x01 /**< Driving bit: stick up (gas). */
#define INPUT_AMIGA_BRAKE			   0x02 /**< Driving bit: stick down. */
#define INPUT_AMIGA_LEFT			   0x04 /**< Driving bit: stick left. */
#define INPUT_AMIGA_RIGHT			   0x08 /**< Driving bit: stick right. */
#define INPUT_AMIGA_FIRE			   0x10 /**< Driving bit: fire (shift). */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * The fields of an Intuition IntuiMessage that the Amiga game reads.
 */
typedef struct {
	uint32_t messageClass; /**< IDCMP class (+0x14). */
	uint16_t code;		   /**< Raw key or button code (+0x18). */
	int16_t	 mouseLeft;	   /**< Pointer column on the screen (+0x20). */
	int16_t	 mouseTop;	   /**< Pointer row on the screen (+0x22). */
} input_AmigaMessage;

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

void input_init(void);

void input_shutdown(void);

void input_timerInterrupt(void);

void input_keyboardInterrupt(
	uint8_t scanCode
);

int8_t input_readKey(void);

void input_flush(void);

int16_t input_mouseReset(void);

void input_mouseReadButtons(void);

void input_mouseReadMotion(
	int16_t * pHorizontal,
	int16_t * pVertical
);

void input_mousePoll(void);

void input_readJoystick(void);

void input_waitTicks(
	int16_t ticks
);

void input_beginTextInput(
	int16_t numeric
);

void input_endTextInput(void);

/* Amiga mode (input_amiga.c) */

void input_amigaSetFrameRate(
	uint16_t hertz
);

uint16_t input_amigaFrameRate(void);

void input_amigaInit(void);

void input_amigaShutdown(void);

uint32_t input_amigaFrames(void);

void input_amigaWaitFrame(void);

void input_amigaWaitSignal(void);

void input_amigaNullEvent(void);

void input_amigaCenterPointer(void);

void input_amigaAllowCenter(void);

void input_amigaTestMove(
	int16_t left,
	int16_t top
);

void input_amigaTestClick(
	int16_t left,
	int16_t top
);

void input_amigaModifyIdcmp(
	uint32_t flags
);

bool input_amigaGetMessage(
	input_AmigaMessage * pMessage
);

void input_amigaPointer(
	int16_t * pLeft,
	int16_t * pTop
);

uint16_t input_amigaKeyCode(
	uint16_t rawKey
);

uint16_t input_amigaAnyInput(void);

void input_amigaClearAnyInput(void);

void input_amigaSetTextInput(
	bool active
);

void input_amigaBeginDriving(void);

void input_amigaEndDriving(void);

uint16_t input_amigaDrivingBits(void);

void input_amigaSetDrivingBits(
	uint16_t bits
);

uint16_t input_amigaFire(void);

uint16_t input_amigaEffectsOff(void);

bool input_amigaMusicOn(void);

void input_amigaSetMusicAllowed(
	bool allowed
);

#endif // GAME_INPUT_H_INCLUDED
