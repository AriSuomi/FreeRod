/** ****************************************************************************
 *
 * \file	input_amiga.c
 *
 * \brief	Amiga mode: the vertical blank, the game's clock source.
 *
 * \details	The Amiga game paces itself from the vertical blank: its
 * 			interrupt server "VBInt" counts frames and signals the game's
 * 			task each frame. WaitEvent counts 6 signals as one unit of its
 * 			timeout and of the game clock (57:0x3a92), so a unit is 0.1 s
 * 			on an NTSC Amiga (60 Hz, the default) and 0.12 s on a PAL one
 * 			(50 Hz, --pal). The port's vertical blank is the dos timer at
 * 			that rate (dos_setTimerRate). Amiga addresses are hunk:offset
 * 			(docs/amiga.md); hunk 57 is the data hunk.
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

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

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

static void input__amigaVerticalBlank(void);

static void input__amigaServer(void);

static void input__amigaAddServer(void);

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
 * \brief	Start the vertical blank and add the game's interrupt server.
 *
 * \details	The Amiga mode's input_init. The vertical blank is the
 * 			machine's; the server is added by input__amigaAddServer. Not
 * 			ported yet: the input.device handler (22:0954) and the
 * 			Intuition messages that WaitEvent reads (A3b input).
 *
 ******************************************************************************/
void input_amigaInit(void) {
	input__amigaBeam = 0;
	input__amigaFrames = 0;
	input__amigaSignal = false;
	dos_setTimerRate(input__amigaRate);
	dos_setTimerHandler(input__amigaVerticalBlank);
	input__amigaAddServer();
}

/** ****************************************************************************
 *
 * \brief	Remove the game's interrupt server and stop the vertical
 * 			blank.
 *
 * \details	Port of FUN_001707b4 (Amiga 22:07b4): RemIntServer and FreeMem
 * 			of the interrupt structure when it was added. Like the
 * 			original it leaves 57:0x3b5c set.
 *
 ******************************************************************************/
void input_amigaShutdown(void) {
	if (input__amigaServerAdded) {
		dos_setTimerHandler(NULL);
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
 * \brief	The vertical blank interrupt: count the frame and run the
 * 			interrupt servers.
 *
 * \details	Not in the original (the machine's interrupt). The only server
 * 			is the game's, once added.
 *
 ******************************************************************************/
static void input__amigaVerticalBlank(void) {
	input__amigaBeam++;

	if (input__amigaServerAdded) {
		input__amigaServer();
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
