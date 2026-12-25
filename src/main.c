/** ****************************************************************************
 *
 * \file	main.c
 *
 * \brief	FreeRod entry point.
 *
 * \details	Phase 4 (in progress): the start of the original main
 * 			(1000:066f), the opening (logo, title, credits), the manual
 * 			question and the loading of the game data (FUN_1000_39c0),
 * 			then the game. Quit ends the program. The resource viewer
 * 			opens with --viewer.
 *
 * 			Opening: Enter, Esc, Space or a mouse click skips a screen.
 * 			Viewer: Right/Left (or PageDown/PageUp) = next/previous
 * 			resource, Home = title, Esc = quit; in Amiga mode 0..6 =
 * 			palette.
 *
 * 			Switches of the original (any case): 1, nomouse, demo, auto,
 * 			nouemem.
 *
 * 			Options:
 * 			--data DIR			folder with the original game files
 * 								(default: original, with --amiga
 * 								original/Amiga)
 * 			--amiga				Amiga mode: use the Amiga files
 * 								(docs/amiga.md), opening, question, name and
 * 								resource viewer
 * 			--amiga-looks		mixed mode, not finished: the Amiga's looks
 * 								and sound with the PC's rules. Reads the PC
 * 								files (--data) and the Amiga files
 * 			--amiga-data DIR	folder with the Amiga files (default:
 * 								original/Amiga)
 * 			--saves DIR			folder for saved games (default: saves)
 * 			--mod DIR			folder with replacement PNGs, e.g.
 * 								mods/hires (lib1/000.png, ...); Amiga
 * 								mode uses its subfolder amiga
 * 								(amiga/lib/000.png, ...)
 * 			--viewer			skip the opening, start in the viewer
 * 			--show N			resource the viewer shows first
 * 								(default 0)
 * 			--scale N			initial window size multiplier (default 3)
 * 			--render-scale N	scene resolution multiplier (default 4)
 * 			--screenshot FILE	viewer: show one frame, save the composed
 * 								scene as BMP, and exit
 * 			--frames N			viewer: exit after N frames (for
 * 								automated runs)
 * 			--skip-opening		start at the manual question
 * 			--seed N			seed from N seconds (0..29999)
 * 			--fixed-clock		simulate time, scripted input only
 * 			--state-dump FILE	save game state as text at --shot-at
 * 			--shot-at TICKS		save the picture and/or state when
 * 								the game reaches TICKS (PC 72.8 Hz,
 * 								Amiga vertical blanks)
 * 			--click-at TICKS X Y	click at column X, row Y at that time
 * 								(for automated runs; up to 16, in order)
 * 			--move-at TICKS X Y	the same without a click: only move the
 * 								pointer; counts as one of the clicks
 * 			--keys-at TICKS TEXT	type TEXT from that time on, one key per
 * 								pass; "<" is Backspace, "!" is Enter, "^"
 * 								is Ctrl, "~" waits 40 ticks (up to 4
 * 								texts, in order)
 * 			--joystick-at TICKS X Y BUTTONS	use a test joystick and
 * 								move it from that time on: X, Y -100
 * 								(left, up) .. 100 percent, BUTTONS bit 0
 * 								button 1, bit 1 button 2 (up to 16, in
 * 								order)
 * 			--drive-log			log both cars after each step of a race, by
 * 								the PC's rules. To compare two runs, each
 * 								race starts with the same BIOS tick count
 * 								modulo 48 and the same wait for a step
 * 			--drive-at STEP X Y BUTTONS	with --drive-log, --joystick-at
 * 								after that step of a race (up to 32, in
 * 								order; every race starts over)
 * 			--race-result FLAGS SPEED	ends every race at "Go !" with
 * 								this outcome (bits 0..7 for
 * 								DS:0x799c, 0x100 won, 0x200 against
 * 								the King) and the speed
 * 								at the end (mph); C notation (0x41)
 * 			--game-time UNITS	the first new game starts this long after
 * 								June 16 (PC: 6552 ticks a day, Amiga:
 * 								3600 units; the summer has 91 days)
 * 			--poke-at TICKS OFFSET VALUE	write a byte into the data
 * 								segment at that time (up to 32, in
 * 								order); C notation (0x4972)
 * 			--random-state A B C	Amiga mode: set the three words of the
 * 								random generator once the road is made
 * 								(1..30000), so that captures do not
 * 								depend on what the road used
 * 			--random-at TICKS A B C	the same in every mode, at that time
 * 								(up to 8, in order)
 * 			--accept-bets		the opponent on the street takes every
 * 								bet (for automated runs)
 * 			--sound-test		play test tones and noise on the speaker
 * 								(about 2.5 seconds) and exit; with
 * 								--amiga play every sample
 * 			--no-music			Amiga mode: never play music, nor draw the
 * 								random number that picks a tune
 * 			--tune N			Amiga mode: start with tune 1..3, or 4, that
 * 								after beating the King
 * 			--sound-wav FILE	record the sound as a WAV file
 * 			--sound-log FILE	write every change of the speaker (time,
 * 								divisor or port bits) or of the
 * 								Amiga's channels to a text file
 * 			--ds-coverage FILE	write which bytes of the data segment
 * 								the game read before storing them
 * 			--ds-dump FILE		write the data segment as loaded (64 KB;
 * 								in Amiga mode the image built from the
 * 								Amiga program)
 * 			--pal				Amiga mode: 50 vertical blanks a second
 * 								(a PAL Amiga) instead of 60 (NTSC)
 * 			--timing-test		measure the clock (the 72.8 Hz timer, in
 * 								Amiga mode the vertical blank) and the
 * 								Amiga runtime's rand, log them and exit
 * 			--input-test		Amiga mode: send test keys and joystick
 * 								moves through the input handler, log the
 * 								window's messages, the pointer and the
 * 								driving bits and exit
 * 			--rules-test		print prices, speeds and driving records of
 * 								the mode's rules as text and exit
 * 			--palette-test		Amiga mode: run the color functions
 * 								(fades, car paint, nearest colors,
 * 								screen flags), log the colors and exit
 * 			--version			print the version and exit
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h> /* snprintf only; no file access or printing */
#include <stdlib.h>
#include <string.h>

#include "dos/dos.h"
#include "game/amiga.h"
#include "game/hotdata.h"
#include "game/road.h"
#include "game/challenge.h"
#include "game/cursor.h"
#include "game/drive.h"
#include "game/driving.h"
#include "game/exe.h"
#include "game/game.h"
#include "game/globals.h"
#include "game/input.h"
#include "game/lib.h"
#include "game/music.h"
#include "game/opening.h"
#include "game/question.h"
#include "game/random.h"
#include "game/race.h"
#include "game/rules.h"
#include "game/save.h"
#include "game/screen.h"
#include "game/video.h"
#include "platform/platform.h"
#include "version.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define MAIN_TITLE			 "FreeRod " FREEROD_VERSION /**< Window title. */

#define MAIN_EXIT_CODE		 5	/**< ExitGame ends the program with exit(5). */
#define MAIN_KEY_PAUSE		 40 /**< Ticks "~" waits in --keys-at. */
#define MAIN_MAX_CLICKS		 32 /**< Test clicks at most. */
#define MAIN_MAX_KEYS		 4	/**< Key texts at most. */
#define MAIN_MAX_MOVES		 16 /**< Test joystick moves at most. */
#define MAIN_MAX_POKES		 32 /**< Test writes at most. */
#define MAIN_MAX_STEERS		 32 /**< Test joystick moves of a race at most. */
#define MAIN_MAX_DRAWS		 8	/**< Test random states at most. */

#define MAIN_BIOS_EVERY		 3	/**< Countdown to a BIOS tick, at its start. */
#define MAIN_STEP_EVERY		 3	/**< BIOS ticks between steps of a race. */
#define MAIN_STEP_CYCLE		 48 /**< Steps and wear meet again after so many. */
#define MAIN_WEAR_CYCLE		 16 /**< BIOS ticks between wear of the engine. */

#define MAIN_BEATS			 8	   /**< Beats of the interval timer test. */
#define MAIN_BEAT_LATCH		 35000 /**< Timer latch of the first beats. */
#define MAIN_BEAT_LATCH_SLOW 42000 /**< Latch of the last beats. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * Command-line options.
 */
typedef struct main__options_tag {
	const char * pDataDir;	  /**< Folder with the game files. */
	const char * pAmigaDir;	  /**< Folder with the Amiga files. */
	bool		 amiga;		  /**< Use the Amiga files. */
	bool		 mixed;		  /**< With the PC's rules. */
	const char * pSaveDir;	  /**< Folder for saved games. */
	const char * pModDir;	  /**< Replacement folder, or NULL. */
	const char * pScreenshot; /**< Screenshot file, or NULL. */
	const char * pStateDump;  /**< Test state file, or NULL. */
	int			 seed;		  /**< Seed time, or -1 for default. */
	int			 random[3];	  /**< Generator words, or 0 to leave them. */
	bool		 fixedClock;  /**< Simulate one ms per poll. */
	bool		 viewerOnly;  /**< Skip the opening. */
	int			 show;		  /**< Resource shown first. */
	int			 windowScale; /**< Window size multiplier. */
	int			 renderScale; /**< Scene resolution multiplier. */
	long		 maxFrames;	  /**< Frames to run, or -1 for no limit. */
	bool		 skipOpening; /**< Start at the manual question. */
	long		 shotAt;	  /**< Tick of the capture, or -1. */
	int			 clickCount;  /**< Test clicks given. */
	int			 clickNext;	  /**< Next test click to make. */
	int			 keysCount;	  /**< Key texts given. */
	int			 keysNext;	  /**< Key text being typed. */
	int			 moveCount;	  /**< Test joystick moves given. */
	int			 moveNext;	  /**< Next test joystick move to make. */
	bool		 driveLog;	  /**< Log the steps of a race. */
	int			 steerCount;  /**< Joystick moves of a race given. */
	int			 steerNext;	  /**< Next one to make. */
	int			 pokeCount;	  /**< Test writes given. */
	int			 pokeNext;	  /**< Next test write to make. */
	int			 drawCount;	  /**< Test random states given. */
	int			 drawNext;	  /**< Next test random state to set. */
	bool		 soundTest;	  /**< Play the test sounds and exit. */
	const char * pSoundWav;	  /**< Sound recording, or NULL. */
	const char * pSoundLog;	  /**< Log of the speaker, or NULL. */
	const char * pCoverage;	  /**< Data segment coverage, or NULL. */
	const char * pDsDump;	  /**< Data segment dump file, or NULL. */
	bool		 pal;		  /**< Amiga mode: 50 Hz vertical blank. */
	bool		 timingTest;  /**< Measure the clock and exit. */
	bool		 inputTest;	  /**< Test the Amiga input and exit. */
	bool		 paletteTest; /**< Test the Amiga colors and exit. */
	bool		 rulesTest;	  /**< Print the rules and exit. */
	bool		 showVersion; /**< Print the version and exit. */
} main__Options;

/**
 * A test click (--click-at).
 */
typedef struct main__click_tag {
	long tick;	 /**< Tick of the game clock. */
	int	 column; /**< Column of the click. */
	int	 row;	 /**< Row of the click. */
	bool move;	 /**< Only move the pointer (--move-at). */
} main__Click;

/**
 * Test keys (--keys-at).
 */
typedef struct main__keys_tag {
	long		 tick;	/**< Tick of the game clock. */
	const char * pText; /**< Keys still to type. */
} main__Keys;

/**
 * A move of the test joystick (--joystick-at).
 */
typedef struct main__joystick_move_tag {
	long	 tick;		 /**< Tick of the game clock. */
	int16_t	 horizontal; /**< -32767 (left) .. 32767 (right). */
	int16_t	 vertical;	 /**< -32767 (up) .. 32767 (down). */
	unsigned buttons;	 /**< PLAT_JOY_BUTTON_* bits held. */
} main__JoystickMove;

/**
 * A sample for the Amiga's sound test.
 */
typedef struct main__sample_tag {
	uint32_t offset; /**< First sample in the sample memory. */
	uint16_t length; /**< Number of samples. */
	uint16_t period; /**< Color clocks per sample. */
	uint16_t cycles; /**< Times to play, 0 for ever. */
} main__Sample;

/**
 * A test write into the data segment (--poke-at).
 */
typedef struct main__poke_tag {
	long	 tick;	 /**< Tick of the game clock. */
	uint16_t offset; /**< DS offset. */
	uint8_t	 value;	 /**< The new byte. */
} main__Poke;

/**
 * A state of the random generator (--random-at).
 */
typedef struct main__draw_tag {
	long tick;	   /**< Tick of the game clock. */
	int	 state[3]; /**< The three words. */
} main__Draw;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static void main__exitGame(void);

static bool main__loadModels(void);

static int main__rulesTest(
	bool amiga
);

static void main__testHook(void);

static void main__parseMove(
	char **				 pWords,
	main__JoystickMove * pMove
);

static void main__moveStick(
	const main__JoystickMove * pMove
);

static void main__driveHook(void);

static long main__testNumber(
	const char * pValue,
	long		 maximum
);

static bool main__parseRandom(
	const char * pOption,
	char **		 pWords,
	int *		 pState
);

static void main__setRandom(
	const int * pState
);

static void main__soundTest(void);

static void main__amigaSoundTest(
	uint32_t clockHz
);

static void main__amigaTestSample(
	const main__Sample * pSample,
	int					 channel,
	uint32_t			 clockHz
);

static void main__amigaIntervalTest(
	uint32_t clockHz
);

static void main__amigaIntervalBeat(void);

static void main__timingTest(
	int16_t rate
);

static void main__inputTest(void);

static void main__pointerTest(void);

static void main__paletteTest(void);

static void main__logAmigaColors(
	const char * pWhat
);

static void main__logAmigaInput(void);

static const char * main__resourceKindName(
	const lib_Resource * pResource
);

static void main__showResource(
	int id
);

static bool main__equalsIgnoringCase(
	const char * pText,
	const char * pLowerCase
);

static bool main__parseSwitch(
	const char * pArgument
);

static bool main__parseOptions(
	int				argc,
	char **			pArgv,
	main__Options * pOptions
);

static int16_t main__percentToAxis(
	int percent
);

static int main__nextResource(
	int current,
	int key
);

static void main__runViewer(
	int	 shown,
	long maxFrames
);

static int main__setViewerPalette(
	int id
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/**
 * The options, for main__testHook.
 */
static main__Options main__options;

static int main__beats; /**< Beats of the interval timer test so far. */

/**
 * The test clicks of the --click-at options, in order.
 */
static main__Click main__clicks[MAIN_MAX_CLICKS];

/**
 * The test keys of the --keys-at options, in order.
 */
static main__Keys main__keys[MAIN_MAX_KEYS];

/**
 * The test joystick moves of the --joystick-at options, in order.
 */
static main__JoystickMove main__moves[MAIN_MAX_MOVES];

/**
 * The test joystick moves of the --drive-at options, in order, by step.
 */
static main__JoystickMove main__steers[MAIN_MAX_STEERS];

/** Last step of a race that was logged, or -1 outside a race. */
static int16_t main__driveStep = -1;

/**
 * The test writes of the --poke-at options, in order.
 */
static main__Poke main__pokes[MAIN_MAX_POKES];

/**
 * The test random states of the --random-at options, in order.
 */
static main__Draw main__draws[MAIN_MAX_DRAWS];

/**
 * Amiga viewer palette override, or -1 to follow the picture.
 */
static int main__amigaPalette = -1;

/**
 * Amiga mode: the replacement folder, the amiga subfolder of --mod.
 */
static char main__amigaModDir[512];
static char main__amigaSaveDir[512]; /**< Saves with Amiga looks. */

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Program entry point.
 *
 * \param	argc			Number of arguments.
 * \param	pArgv			Arguments, see the switches and options in the file
 * 							comment.
 *
 * \return	0 on success, 1 when loading or setup fails, 2 for a bad
 * 			option, 5 when the PC game ends.
 *
 * \details	Port of the start of main (1000:066f). Not ported: the
 * 			memory check (FUN_1000_05c6), the video adapter detection
 * 			and setup (FUN_1000_0226 and the calls after it; the port is
 * 			EGA/VGA), and the steps after OpenLibraries. The opening is
 * 			reached in the original through FUN_1000_503f and
 * 			FUN_1000_39c0, which also start the music (Phase 5).
 *
 * 			When the main loop returns, the player has quit and ExitGame
 * 			follows: exit code 5 on the PC (1000:0fea), 0 on the Amiga
 * 			(19:0000, called by main at 1:032e). Not ported: the
 * 			Amiga's change to screen colors 3 and its two delays before
 * 			the screen closes.
 *
 ******************************************************************************/
int main(
	int		argc,
	char ** pArgv
) {
	main__Options options = {
		.pDataDir = NULL,
		.pAmigaDir = NULL,
		.amiga = false,
		.mixed = false,
		.pSaveDir = "saves",
		.pModDir = NULL,
		.pScreenshot = NULL,
		.pStateDump = NULL,
		.seed = -1,
		.fixedClock = false,
		.viewerOnly = false,
		.show = 0,
		.windowScale = 3,
		.renderScale = 4,
		.maxFrames = -1,
		.skipOpening = false,
		.shotAt = -1,
		.clickCount = 0,
		.clickNext = 0,
		.keysCount = 0,
		.keysNext = 0,
		.moveCount = 0,
		.driveLog = false,
		.steerCount = 0,
		.moveNext = 0,
		.soundTest = false,
		.pSoundWav = NULL,
		.pSoundLog = NULL,
		.pCoverage = NULL,
		.pDsDump = NULL,
		.pal = false,
		.timingTest = false,
		.inputTest = false,
		.paletteTest = false,
		.rulesTest = false,
		.showVersion = false,
	};

	globals_mouseAllowed = 1;
	globals_demoSwitch = 0;
	globals_autoSwitch = 0;

	if (!main__parseOptions(argc, pArgv, &options)) {
		return 2;
	}

	if (options.showVersion) {
		plat_print(MAIN_TITLE);
		return 0;
	}

	if (!options.pAmigaDir) {
		/* With --amiga alone, --data names the Amiga files. */
		bool only = options.amiga && !options.mixed && options.pDataDir;

		options.pAmigaDir = only ? options.pDataDir : "original/Amiga";
	}

	if (!options.pDataDir) {
		options.pDataDir = "original";
	}

	plat_setDataDir(PLAT_FOLDER_PC, options.pDataDir);
	plat_setDataDir(PLAT_FOLDER_AMIGA, options.pAmigaDir);

	if (options.mixed) {
		amiga_usePcRules();
	}

	if (options.amiga) {
		snprintf(
			main__amigaSaveDir,
			sizeof main__amigaSaveDir,
			options.mixed ? "%s/mixed" : "%s/amiga",
			options.pSaveDir
		);
		options.pSaveDir = main__amigaSaveDir;
	}

	plat_setSaveDir(options.pSaveDir);
	plat_setTestClock(options.fixedClock, options.seed);

	if (options.rulesTest) {
		return main__rulesTest(options.amiga);
	}

	if (!plat_init(MAIN_TITLE, options.windowScale, options.renderScale)) {
		return 1;
	}

	const char * pModDir = options.pModDir;

	if (options.amiga && pModDir) {
		snprintf(
			main__amigaModDir,
			sizeof main__amigaModDir,
			"%s/amiga",
			pModDir
		);
		pModDir = main__amigaModDir;
	}

	plat_setModDir(pModDir);

	bool stick = options.moveCount > 0 || options.steerCount > 0;

	if (stick && !plat_attachTestJoystick()) {
		plat_shutdown();
		return 1;
	}
	dos_setQuitHandler(main__exitGame);

	/* Before the recordings: they depend on the kind of sound. */
	bool amigaSound = options.amiga && music_amigaLoad(options.pal);

	if (options.pSoundWav && !plat_soundRecord(options.pSoundWav)) {
		plat_shutdown();
		return 1;
	}

	if (options.pSoundLog && !plat_soundLog(options.pSoundLog)) {
		plat_shutdown();
		return 1;
	}

	if (options.soundTest) {
		if (amigaSound) {
			main__amigaSoundTest(
				options.pal ? PLAT_CHANNEL_PAL_HZ : PLAT_CHANNEL_NTSC_HZ
			);
		} else if (!options.amiga) {
			main__soundTest();
		}

		plat_shutdown();
		music_amigaUnload();
		return options.amiga && !amigaSound ? 1 : 0;
	}

	screen_initSurfaces();

	if (options.amiga && !amiga_load()) {
		plat_log(
			"could not load the Amiga program from %s",
			options.pAmigaDir
		);
		plat_shutdown();
		return 1;
	}

	if (options.amiga) {
		random_amigaReset();
		video_amigaInit();
		input_amigaSetFrameRate(
			options.pal ? INPUT_AMIGA_PAL_HZ : INPUT_AMIGA_NTSC_HZ
		);
	}

	input_init();

	if (options.timingTest || options.inputTest || options.paletteTest) {
		if (options.timingTest) {
			main__timingTest(
				options.pal ? INPUT_AMIGA_PAL_HZ : INPUT_AMIGA_NTSC_HZ
			);
		}

		if (options.inputTest) {
			main__inputTest();
		}

		if (options.paletteTest) {
			main__paletteTest();
		}

		input_shutdown();
		plat_shutdown();
		amiga_unload();
		return 0;
	}

	main__setViewerPalette(-1);

	if (!lib_open()) {
		plat_log(
			"could not load the graphics libraries from %s",
			options.amiga ? options.pAmigaDir : options.pDataDir
		);
		input_shutdown();
		plat_shutdown();
		amiga_unload();
		return 1;
	}

	if (!exe_load()) {
		input_shutdown();
		plat_shutdown();
		lib_close();
		amiga_unload();
		return 1;
	}

	if (options.pDsDump && !exe_dumpData(options.pDsDump)) {
		plat_log("could not write %s", options.pDsDump);
	}

	if (options.pCoverage && !exe_recordCoverage(options.pCoverage)) {
		input_shutdown();
		plat_shutdown();
		lib_close();
		exe_unload();
		return 1;
	}

	if (!options.amiga) {
		/* The cursor shapes are PC data; the viewer hides the cursor. */
		cursor_init();
	}

	main__options = options;

	bool testing = options.shotAt >= 0 || options.clickCount > 0 ||
		options.keysCount > 0 || options.moveCount > 0 || options.driveLog ||
		options.pokeCount > 0 || options.drawCount > 0;

	if (testing) {
		dos_setServiceHook(main__testHook);
	}

	bool quit = false;

	if (options.amiga && !options.viewerOnly) {
		random_next(-1);

		if (!options.skipOpening) {
			opening_amigaShow();
		} else {
			music_amigaStartRandom();
		}

		bool models = main__loadModels();

		hotdata_loadHallOfFame();

		road_init();

		if (options.random[0] != 0) {
			main__setRandom(options.random);
		}

		video_amigaFadeToBlack();

		/* Amiga main (1:032e) tests the result, then always continues. */
		int16_t correct = question_amigaAsk();

		if (options.fixedClock) {
			plat_log("Amiga manual answer %s", correct ? "correct" : "wrong");
		}
		if (!models) {
			plat_log("cannot load the car models");
		} else {
			int16_t result = game_amigaRun();

			if (options.fixedClock) {
				plat_log("Amiga game result %d", (int)result);
			}

			quit = result == 0;
		}
	} else if (!options.viewerOnly) {
		game_skipOpening = options.skipOpening;
		game_run();
		quit = true;
	}

	dos_setServiceHook(NULL);
	plat_setCursor(0, 0, 0, 0, 0);
	input_shutdown();

	int exitCode = 0;

	if (options.pStateDump ||
		(options.fixedClock && !options.viewerOnly && options.shotAt >= 0)) {
		plat_log("game ended before --shot-at %ld", options.shotAt);
		exitCode = 1;
	} else if (quit) {
		exitCode = options.amiga ? 0 : MAIN_EXIT_CODE;
	} else {
		/* From here on the port's resource viewer, not the game. */
		plat_selectPage(0);

		if (options.show < 0 || options.show >= lib_count()) {
			options.show = 0;
		}

		main__showResource(options.show);

		if (options.pScreenshot) {
			plat_present();

			bool saved = plat_saveSceneScreenshot(options.pScreenshot);

			plat_log(
				"%s %s",
				saved ? "saved" : "failed to save",
				options.pScreenshot
			);
			exitCode = saved ? 0 : 1;
		} else {
			main__runViewer(options.show, options.maxFrames);
		}
	}

	plat_shutdown();
	lib_close();
	exe_unload();
	amiga_unload();
	music_amigaUnload();

	return exitCode;
}

/** ****************************************************************************
 *
 * \brief	End the program: give back the timer and the keyboard, close
 * 			the window and exit.
 *
 * \details	Port of ExitGame (1000:0fea), which the port also runs when
 * 			the window is closed. Not ported: the demo cleanup, the video
 * 			reset ([0x78c2] with FUN_1000_e610) and the speaker.
 *
 ******************************************************************************/
static void main__exitGame(void) {
	if (globals_timerInstalled != 0) {
		input_shutdown();
	}

	plat_shutdown();
	lib_close();
	exe_unload();
	amiga_unload();
	music_amigaUnload();
	exit(MAIN_EXIT_CODE);
}

/** ****************************************************************************
 *
 * \brief	Name of the kind of a resource, for the window title.
 *
 * \param	pResource		The resource.
 *
 * \return	"image", "sprite" or "1-plane".
 *
 ******************************************************************************/
static const char * main__resourceKindName(
	const lib_Resource * pResource
) {
	switch (pResource->flag) {
		case LIB_FLAG_IMAGE:
			return "image";

		case LIB_FLAG_SPRITE:
			return "sprite";

		default:
			return "1-plane";
	}
}

/** ****************************************************************************
 *
 * \brief	Show one resource and describe it in the window title.
 *
 * \param	id				Resource index.
 *
 * \details	Full screens are drawn at the origin, smaller resources are
 * 			centered.
 *
 ******************************************************************************/
static void main__showResource(
	int id
) {
	int					 palette = main__setViewerPalette(id);
	const lib_Resource * pResource = lib_get(id);
	plat_ImageHandle	 image = screen_resourceImage(id);

	plat_clearImages();
	plat_clearPixels();

	if (image) {
		int left = pResource->width >= PLAT_WIDTH
			? 0
			: (PLAT_WIDTH - pResource->width) / 2;
		int top = pResource->height >= PLAT_HEIGHT
			? 0
			: (PLAT_HEIGHT - pResource->height) / 2;

		plat_drawImage(image, left, top);
	}

	char kind[32];

	if (amiga_looks()) {
		snprintf(
			kind,
			sizeof kind,
			"%d planes  palette %d",
			pResource->planeCount,
			palette
		);
	} else {
		snprintf(kind, sizeof kind, "%s", main__resourceKindName(pResource));
	}

	char title[160];

	snprintf(
		title,
		sizeof title,
		MAIN_TITLE " - %s (%d/%d)  %dx%d  %s%s",
		pResource->name,
		id,
		lib_count() - 1,
		pResource->width,
		pResource->height,
		kind,
		plat_imageIsReplaced(image) ? "  [replaced]" : ""
	);
	plat_setTitle(title);
}

/** ****************************************************************************
 *
 * \brief	Compare a text with a lower-case word, ignoring case.
 *
 * \param	pText			Text to check.
 * \param	pLowerCase		Word in lower case.
 *
 * \retval	true	The text is the word in any case.
 * \retval	false	It is not.
 *
 * \details	Stands in for stricmp, which is not standard C.
 *
 ******************************************************************************/
static bool main__equalsIgnoringCase(
	const char * pText,
	const char * pLowerCase
) {
	while (*pText && *pLowerCase) {
		char letter = *pText;

		if (letter >= 'A' && letter <= 'Z') {
			letter = (char)(letter - 'A' + 'a');
		}

		if (letter != *pLowerCase) {
			return false;
		}

		pText++;
		pLowerCase++;
	}

	return *pText == *pLowerCase;
}

/** ****************************************************************************
 *
 * \brief	Handle a command-line switch of the original game.
 *
 * \param	pArgument		The argument.
 *
 * \retval	true	It was a switch of the original.
 * \retval	false	It was not.
 *
 * \details	Port of the switch loop of main (1000:066f). "1" chose one
 * 			floppy drive for OpenLibraries; the port has no floppies and
 * 			ignores it. "demo" started the self-playing mode, which is
 * 			not ported (its random clicker FUN_1000_1bae is missing), so
 * 			it is ignored too and globals_demoSwitch stays 0.
 *
 ******************************************************************************/
static bool main__parseSwitch(
	const char * pArgument
) {
	if (strcmp(pArgument, "1") == 0 ||
		main__equalsIgnoringCase(pArgument, "demo")) {
		return true;
	}

	if (main__equalsIgnoringCase(pArgument, "nomouse")) {
		globals_mouseAllowed = 0;
	} else if (main__equalsIgnoringCase(pArgument, "auto")) {
		globals_autoSwitch = 1;
	} else if (main__equalsIgnoringCase(pArgument, "nouemem")) {
		globals_noUememSwitch = 1;
	} else {
		return false;
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Read the three words of the random generator.
 *
 * \param	pOption			Name of the option, for the message.
 * \param	pWords			Three command-line values.
 * \param	pState			Output: the words.
 *
 * \return	True when all three are in 1..RANDOM_SEED_RANGE.
 *
 ******************************************************************************/
static bool main__parseRandom(
	const char * pOption,
	char **		 pWords,
	int *		 pState
) {
	for (int word = 0; word < 3; word++) {
		pState[word] = atoi(pWords[word]);

		if (pState[word] < 1 || pState[word] > RANDOM_SEED_RANGE) {
			plat_log(
				"%s needs three numbers in 1..%d",
				pOption,
				RANDOM_SEED_RANGE
			);
			return false;
		}
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Set the random generator of the game.
 *
 * \param	pState			The three words.
 *
 ******************************************************************************/
static void main__setRandom(
	const int * pState
) {
	globals_randomSeed1 = (int16_t)pState[0];
	globals_randomSeed2 = (int16_t)pState[1];
	globals_randomSeed3 = (int16_t)pState[2];
}

/** ****************************************************************************
 *
 * \brief	Read a nonnegative decimal test argument.
 *
 * \param	pValue			Command-line value.
 * \param	maximum			Largest accepted number.
 *
 * \return	The number, or -1 for invalid input.
 *
 ******************************************************************************/
static long main__testNumber(
	const char * pValue,
	long		 maximum
) {
	char * pEnd;

	errno = 0;
	long value = strtol(pValue, &pEnd, 10);

	if (*pValue < '0' || *pValue > '9' || *pEnd || errno == ERANGE ||
		value > maximum) {
		return -1;
	}

	return value;
}

/** ****************************************************************************
 *
 * \brief	Read the command-line switches and options.
 *
 * \param	argc			Number of arguments.
 * \param	pArgv			Arguments.
 * \param	pOptions		Options to update; keeps defaults for options not
 * 							given.
 *
 * \retval	true	All arguments were valid.
 * \retval	false	An option is unknown or has no value; the reason is
 * 					logged.
 *
 ******************************************************************************/
static bool main__parseOptions(
	int				argc,
	char **			pArgv,
	main__Options * pOptions
) {
	for (int index = 1; index < argc; index++) {
		const char * pOption = pArgv[index];

		if (main__parseSwitch(pOption)) {
			continue;
		}

		if (strcmp(pOption, "--skip-opening") == 0) {
			pOptions->skipOpening = true;
			continue;
		}

		if (strcmp(pOption, "--fixed-clock") == 0) {
			pOptions->fixedClock = true;
			continue;
		}

		if (strcmp(pOption, "--sound-test") == 0) {
			pOptions->soundTest = true;
			continue;
		}

		if (strcmp(pOption, "--no-music") == 0) {
			music_amigaDisable();
			continue;
		}

		if (strcmp(pOption, "--accept-bets") == 0) {
			challenge_testAccept = true;
			continue;
		}

		if (strcmp(pOption, "--drive-log") == 0) {
			pOptions->driveLog = true;
			continue;
		}

		if (strcmp(pOption, "--viewer") == 0) {
			pOptions->viewerOnly = true;
			continue;
		}

		if (strcmp(pOption, "--amiga") == 0) {
			pOptions->amiga = true;
			continue;
		}

		if (strcmp(pOption, "--amiga-looks") == 0) {
			pOptions->mixed = true;
			continue;
		}

		if (strcmp(pOption, "--rules-test") == 0) {
			pOptions->rulesTest = true;
			continue;
		}

		if (strcmp(pOption, "--pal") == 0) {
			pOptions->pal = true;
			continue;
		}

		if (strcmp(pOption, "--timing-test") == 0) {
			pOptions->timingTest = true;
			continue;
		}

		if (strcmp(pOption, "--input-test") == 0) {
			pOptions->inputTest = true;
			continue;
		}

		if (strcmp(pOption, "--palette-test") == 0) {
			pOptions->paletteTest = true;
			continue;
		}

		if (strcmp(pOption, "--version") == 0) {
			pOptions->showVersion = true;
			continue;
		}

		bool hasValue = index + 1 < argc;

		if (!hasValue) {
			plat_log("unknown option or missing value: %s", pOption);
			return false;
		}

		const char * pValue = pArgv[++index];

		if (strcmp(pOption, "--data") == 0) {
			pOptions->pDataDir = pValue;
		} else if (strcmp(pOption, "--amiga-data") == 0) {
			pOptions->pAmigaDir = pValue;
		} else if (strcmp(pOption, "--saves") == 0) {
			pOptions->pSaveDir = pValue;
		} else if (strcmp(pOption, "--mod") == 0) {
			pOptions->pModDir = pValue;
		} else if (strcmp(pOption, "--show") == 0) {
			pOptions->show = atoi(pValue);
		} else if (strcmp(pOption, "--scale") == 0) {
			pOptions->windowScale = atoi(pValue);
		} else if (strcmp(pOption, "--render-scale") == 0) {
			pOptions->renderScale = atoi(pValue);
		} else if (strcmp(pOption, "--screenshot") == 0) {
			pOptions->pScreenshot = pValue;
		} else if (strcmp(pOption, "--state-dump") == 0) {
			pOptions->pStateDump = pValue;
		} else if (strcmp(pOption, "--seed") == 0) {
			/* Keep the initial generator value (seconds + 1) in 1..30000. */
			pOptions->seed =
				(int)main__testNumber(pValue, RANDOM_SEED_RANGE - 1);

			if (pOptions->seed < 0) {
				plat_log("--seed needs 0..%d", RANDOM_SEED_RANGE - 1);
				return false;
			}
		} else if (strcmp(pOption, "--tune") == 0) {
			int tune = (int)main__testNumber(pValue, 4);

			if (tune < 1) {
				plat_log("--tune needs 1..4");
				return false;
			}

			music_amigaSetTune(tune);
		} else if (strcmp(pOption, "--sound-wav") == 0) {
			pOptions->pSoundWav = pValue;
		} else if (strcmp(pOption, "--sound-log") == 0) {
			pOptions->pSoundLog = pValue;
		} else if (strcmp(pOption, "--ds-coverage") == 0) {
			pOptions->pCoverage = pValue;
		} else if (strcmp(pOption, "--ds-dump") == 0) {
			pOptions->pDsDump = pValue;
		} else if (strcmp(pOption, "--frames") == 0) {
			pOptions->maxFrames = atol(pValue);
		} else if (strcmp(pOption, "--shot-at") == 0) {
			pOptions->shotAt = main__testNumber(pValue, INT32_MAX);

			if (pOptions->shotAt < 0) {
				plat_log("--shot-at needs a nonnegative tick");
				return false;
			}
		} else if (strcmp(pOption, "--keys-at") == 0) {
			if (index + 1 >= argc || pOptions->keysCount == MAIN_MAX_KEYS) {
				plat_log(
					"--keys-at needs TICKS TEXT (at most %d)",
					MAIN_MAX_KEYS
				);
				return false;
			}

			main__keys[pOptions->keysCount].tick = atol(pValue);
			main__keys[pOptions->keysCount].pText = pArgv[++index];
			pOptions->keysCount++;
		} else if (strcmp(pOption, "--random-state") == 0) {
			if (index + 2 >= argc) {
				plat_log("--random-state needs A B C");
				return false;
			}

			if (!main__parseRandom(
					pOption, pArgv + index, pOptions->random
				)) {
				return false;
			}

			index += 2;
		} else if (strcmp(pOption, "--random-at") == 0) {
			if (index + 3 >= argc || pOptions->drawCount == MAIN_MAX_DRAWS) {
				plat_log(
					"--random-at needs TICKS A B C (at most %d)",
					MAIN_MAX_DRAWS
				);
				return false;
			}

			main__Draw * pDraw = &main__draws[pOptions->drawCount++];

			pDraw->tick = atol(pValue);

			if (!main__parseRandom(
					pOption, pArgv + index + 1, pDraw->state
				)) {
				return false;
			}

			index += 3;
		} else if (strcmp(pOption, "--game-time") == 0) {
			long units = main__testNumber(pValue, INT32_MAX);

			if (units < 0) {
				plat_log("--game-time needs a nonnegative number");
				return false;
			}

			game_testTime = (uint32_t)units;
		} else if (strcmp(pOption, "--race-result") == 0) {
			if (index + 1 >= argc) {
				plat_log("--race-result needs FLAGS SPEED");
				return false;
			}

			race_testFlags = (int32_t)strtol(pValue, NULL, 0);
			race_testSpeed = (int16_t)atoi(pArgv[++index]);
		} else if (strcmp(pOption, "--click-at") == 0 ||
				   strcmp(pOption, "--move-at") == 0) {
			if (index + 2 >= argc || pOptions->clickCount == MAIN_MAX_CLICKS) {
				plat_log(
					"%s needs TICKS X Y (at most %d)",
					pOption,
					MAIN_MAX_CLICKS
				);
				return false;
			}

			int click = pOptions->clickCount++;

			main__clicks[click].tick = atol(pValue);
			main__clicks[click].column = atoi(pArgv[++index]);
			main__clicks[click].row = atoi(pArgv[++index]);
			main__clicks[click].move = strcmp(pOption, "--move-at") == 0;
		} else if (strcmp(pOption, "--poke-at") == 0) {
			if (index + 2 >= argc || pOptions->pokeCount == MAIN_MAX_POKES) {
				plat_log(
					"--poke-at needs TICKS OFFSET VALUE (at most %d)",
					MAIN_MAX_POKES
				);
				return false;
			}

			main__Poke * pPoke = &main__pokes[pOptions->pokeCount++];

			pPoke->tick = atol(pValue);
			pPoke->offset = (uint16_t)strtol(pArgv[++index], NULL, 0);
			pPoke->value = (uint8_t)strtol(pArgv[++index], NULL, 0);
		} else if (strcmp(pOption, "--joystick-at") == 0) {
			if (index + 3 >= argc || pOptions->moveCount == MAIN_MAX_MOVES) {
				plat_log("--joystick-at needs TICKS X Y BUTTONS (at most 16)");
				return false;
			}

			main__parseMove(
				&pArgv[index], &main__moves[pOptions->moveCount++]
			);
			index += 3;
		} else if (strcmp(pOption, "--drive-at") == 0) {
			if (index + 3 >= argc || pOptions->steerCount == MAIN_MAX_STEERS) {
				plat_log("--drive-at needs STEP X Y BUTTONS (at most 32)");
				return false;
			}

			main__parseMove(
				&pArgv[index], &main__steers[pOptions->steerCount++]
			);
			index += 3;
		} else {
			plat_log("unknown option: %s", pOption);
			return false;
		}
	}

	if (pOptions->amiga && pOptions->mixed) {
		plat_log("use --amiga or --amiga-looks, not both");
		return false;
	}

	/* Mixed mode is Amiga mode with other rules. */
	pOptions->amiga = pOptions->amiga || pOptions->mixed;

	if (pOptions->steerCount > 0 && !pOptions->driveLog) {
		plat_log("--drive-at needs --drive-log");
		return false;
	}

	if (pOptions->fixedClock && pOptions->pSoundWav) {
		plat_log("--fixed-clock disables audio playback and --sound-wav");
		return false;
	}

	if (pOptions->pStateDump && pOptions->pScreenshot &&
		strcmp(pOptions->pStateDump, pOptions->pScreenshot) == 0) {
		plat_log("use separate files for --state-dump and --screenshot");
		return false;
	}

	bool amigaOnly = pOptions->amiga && !pOptions->mixed;

	if (pOptions->pStateDump &&
		(pOptions->shotAt < 0 || pOptions->viewerOnly || amigaOnly ||
		 pOptions->timingTest || pOptions->inputTest ||
		 pOptions->paletteTest || pOptions->soundTest)) {
		plat_log("--state-dump requires --shot-at, and not --amiga");
		return false;
	}

	if (pOptions->pScreenshot && pOptions->shotAt < 0) {
		/* A screenshot of the viewer. */
		pOptions->viewerOnly = true;
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Load the opponents, bets and car models of the mode.
 *
 * \retval	true	Loaded.
 * \retval	false	A file is missing or wrong.
 *
 * \details	PC: Hot_data. Amiga: SR_data. Mixed: Hot_data for the rules, then
 * 			the looks from SR_data.
 *
 ******************************************************************************/
static bool main__loadModels(void) {
	bool rules = amiga_rules() || hotdata_load();

	return rules && (!amiga_looks() || hotdata_amigaLoadModels());
}

/** ****************************************************************************
 *
 * \brief	Print the rules of the mode (--rules-test), without a window.
 *
 * \param	amiga			Amiga or mixed mode.
 *
 * \return	Exit code: 0, or 1 when the files could not be loaded.
 *
 * \details	Not in the original. Mixed mode must print the same as PC mode.
 *
 ******************************************************************************/
static int main__rulesTest(
	bool amiga
) {
	bool program = !amiga || amiga_load();
	bool loaded = program && exe_load() && main__loadModels();

	if (loaded) {
		rules_test();
	}

	exe_unload();
	amiga_unload();

	return loaded ? 0 : 1;
}

/** ****************************************************************************
 *
 * \brief	Play test sounds on the speaker (--sound-test), to check the
 * 			platform's sound without the game.
 *
 * \details	Not in the original. A quarter second each: four tones (262,
 * 			330, 392, 523 Hz), silence, noise made by moving the speaker
 * 			by hand with the gate off (800 changes, 151..650 steps
 * 			apart), silence, a 25 kHz tone (what SpeakerOn leaves
 * 			playing: should not be heard) and silence.
 *
 ******************************************************************************/
static void main__soundTest(void) {
	static const uint16_t tones[] = { 262, 330, 392, 523 };

	uint32_t quarter = DOS_PIT_HZ / 4;

	dos_setSpeakerPort(DOS_SPEAKER_GATE | DOS_SPEAKER_DATA);

	for (size_t tone = 0; tone < sizeof tones / sizeof tones[0]; tone++) {
		dos_setSpeakerDivisor((uint16_t)(DOS_PIT_HZ / tones[tone]));
		dos_speakerDelay(quarter);
	}

	dos_setSpeakerPort(0);
	dos_speakerDelay(quarter);

	for (uint32_t change = 0; change < 800; change++) {
		dos_setSpeakerPort((change & 1) ? 0 : DOS_SPEAKER_DATA);
		dos_speakerDelay(151 + change * 37 % 500);
	}

	dos_setSpeakerPort(0);
	dos_speakerDelay(quarter);

	dos_setSpeakerDivisor((uint16_t)(DOS_PIT_HZ / 25000));
	dos_setSpeakerPort(DOS_SPEAKER_GATE | DOS_SPEAKER_DATA);
	dos_speakerDelay(quarter);
	dos_setSpeakerPort(0);
	dos_speakerDelay(quarter);

	/* Let the sound device play what is still buffered. */
	for (int wait = 0; wait < 200; wait++) {
		dos_service();
	}
}

/** ****************************************************************************
 *
 * \brief	Play every sample of the Amiga game (--amiga --sound-test).
 *
 * \param	clockHz			Color clocks a second.
 *
 * \details	Not in the original. The eight samples of the effects (hunk
 * 			16) at one of their pitches, then the instruments of the
 * 			music, one after the other on channels 0, 1, 2, 3, 0...
 * 			At last the beats of main__amigaIntervalTest.
 *
 ******************************************************************************/
static void main__amigaSoundTest(
	uint32_t clockHz
) {
	static const main__Sample effects[] = {
		{ 0x01d8, 0x0200, 550, 0 }, /* Engine, pump, rolling tires. */
		{ 0x0408, 0x1b00, 320, 1 }, /* Starter. */
		{ 0x1d08, 0x1000, 220, 1 }, /* Squealing tires. */
		{ 0x3108, 0x0780, 250, 1 }, /* Hits of the opening. */
		{ 0x3888, 0x254c, 280, 1 }, /* Crash. */
		{ 0x5dc8, 0x0320, 280, 1 }, /* Warble. */
		{ 0x60f4, 0x0c80, 550, 0 }, /* Bolts, jack, sliding parts. */
		{ 0x6d74, 0x2600, 150, 0 }, /* Siren. */
	};

	int channel = 0;

	for (size_t effect = 0; effect < sizeof effects / sizeof effects[0];
		 effect++) {
		main__amigaTestSample(&effects[effect], channel, clockHz);
		channel = (channel + 1) % PLAT_CHANNELS;
	}

	const music_AmigaInstrument * pInstrument = music_amigaInstrument(0);

	for (int index = 1; pInstrument; index++) {
		main__Sample sample = {
			pInstrument->offset,
			pInstrument->length,
			220,
			pInstrument->cycles,
		};

		main__amigaTestSample(&sample, channel, clockHz);
		channel = (channel + 1) % PLAT_CHANNELS;
		pInstrument = music_amigaInstrument(index);
	}

	main__amigaIntervalTest(clockHz);

	/* Let the sound device play what is still buffered. */
	for (int wait = 0; wait < 200; wait++) {
		dos_service();
	}
}

/** ****************************************************************************
 *
 * \brief	Play one sample and a short silence.
 *
 * \param	pSample			The sample. One without end plays for half a
 * 							second, then as long a fourth higher at half the
 * 							volume.
 * \param	channel			Channel to play it on.
 * \param	clockHz			Color clocks a second.
 *
 ******************************************************************************/
static void main__amigaTestSample(
	const main__Sample * pSample,
	int					 channel,
	uint32_t			 clockHz
) {
	plat_channelStart(
		channel,
		pSample->offset,
		pSample->length,
		pSample->period,
		64,
		pSample->cycles
	);

	if (pSample->cycles == 0) {
		dos_speakerDelay(DOS_PIT_HZ / 2);
		plat_channelSet(channel, (uint16_t)(pSample->period * 3 / 4), 32);
		dos_speakerDelay(DOS_PIT_HZ / 2);
		plat_channelStop(channel);
	} else {
		uint64_t clocks = (uint64_t)pSample->length * pSample->period;

		clocks *= pSample->cycles;
		dos_speakerDelay((uint32_t)(clocks * DOS_PIT_HZ / clockHz));
	}

	dos_speakerDelay(DOS_PIT_HZ / 10);
}

/** ****************************************************************************
 *
 * \brief	Play eight beats with the interval timer.
 *
 * \param	clockHz			Color clocks a second.
 *
 * \details	Not in the original. dos_service runs only every 20 ms or so,
 * 			as in a slow frame. The sound log must still have beats 175000
 * 			color clocks apart (latch 35000), from the sixth on 210000
 * 			(42000, set by the fourth beat after its interval began).
 *
 ******************************************************************************/
static void main__amigaIntervalTest(
	uint32_t clockHz
) {
	/* The samples before may still be ahead of real time. */
	while (plat_soundAhead() > 0) {
		dos_service();
	}

	main__beats = 0;
	dos_intervalStart(
		clockHz == PLAT_CHANNEL_PAL_HZ ? DOS_CIA_PAL_HZ : DOS_CIA_NTSC_HZ,
		MAIN_BEAT_LATCH,
		main__amigaIntervalBeat
	);

	while (main__beats < MAIN_BEATS) {
		plat_delayMs(20);
		dos_service();
	}
}

/** ****************************************************************************
 *
 * \brief	One beat: the handler of main__amigaIntervalTest.
 *
 ******************************************************************************/
static void main__amigaIntervalBeat(void) {
	main__beats++;
	plat_channelStart(main__beats % PLAT_CHANNELS, 0x60f4, 0x400, 200, 64, 1);

	if (main__beats == MAIN_BEATS / 2) {
		dos_intervalSetLatch(MAIN_BEAT_LATCH_SLOW);
	}

	if (main__beats == MAIN_BEATS) {
		dos_intervalStop();
	}
}

/** ****************************************************************************
 *
 * \brief	Measure the clock (--timing-test), to check the timer without
 * 			the game.
 *
 * \details	Not in the original. PC mode: the time of 73 waits for a
 * 			retrace (a 72.8 Hz tick each: about 1000 ms). Amiga mode: the
 * 			time of as many WaitRetraces steps as vertical blanks in a
 * 			second, then of 10 WaitEvent units (6 vertical blank signals
 * 			each: 1000 ms NTSC, 1200 ms PAL) with the frames counted, and
 * 			the first 8 numbers of the runtime's rand. Mixed mode also
 * 			counts the ticks of the PC's timer in 10 seconds (728 and 182
 * 			BIOS ticks) with the vertical blanks in the same time (600).
 *
 * \param	rate			Amiga mode: vertical blanks a second.
 *
 ******************************************************************************/
static void main__timingTest(
	int16_t rate
) {
	if (!amiga_looks()) {
		uint32_t start = plat_ticksMs();

		screen_waitRetraces(73);
		plat_log(
			"73 retraces: %lu ms",
			(unsigned long)(plat_ticksMs() - start)
		);

		return;
	}

	input_amigaWaitFrame();

	uint32_t start = plat_ticksMs();

	screen_amigaWaitRetraces(rate);
	plat_log(
		"%d vertical blanks: %lu ms",
		rate,
		(unsigned long)(plat_ticksMs() - start)
	);

	input_amigaWaitSignal();

	uint32_t firstFrame = input_amigaFrames();

	start = plat_ticksMs();

	for (int signal = 0; signal < 60; signal++) {
		input_amigaWaitSignal();
	}

	plat_log(
		"10 WaitEvent units: %lu ms, %lu frames",
		(unsigned long)(plat_ticksMs() - start),
		(unsigned long)(input_amigaFrames() - firstFrame)
	);

	char line[96];
	int	 length = 0;

	for (int draw = 0; draw < 8; draw++) {
		length += snprintf(
			line + length,
			sizeof line - (size_t)length,
			" %d",
			random_amigaRuntime()
		);
	}

	plat_log("rand:%s", line);

	if (amiga_rules()) {
		return;
	}

	uint32_t firstTick = globals_ticks;
	uint32_t firstBios = globals_biosTicks;

	firstFrame = input_amigaFrames();
	start = plat_ticksMs();

	while (plat_ticksMs() - start < 10000) {
		dos_service();
	}

	plat_log(
		"10000 ms: %lu ticks, %lu BIOS ticks, %lu vertical blanks",
		(unsigned long)(globals_ticks - firstTick),
		(unsigned long)(globals_biosTicks - firstBios),
		(unsigned long)(input_amigaFrames() - firstFrame)
	);
}

/** ****************************************************************************
 *
 * \brief	Test the Amiga input (--input-test) without the game.
 *
 * \details	Not in the original. In menu mode: A (a RAWKEY message,
 * 			key code 'A'), cursor right (the pointer moves from 160,100
 * 			to 162,100), Insert (keypad 0) and the space bar (two
 * 			clicks); their releases are dropped. With the test joystick:
 * 			right and down at an empty event (pointer +2,+2); then
 * 			driving: up with fire (bits 0x11 at the next timer event,
 * 			0x01 at the one after, fire counting once), let go (0). The
 * 			driving steps wait 6 frames each: one timer event at 60 Hz.
 * 			Last the host pointer: at 40,30 the pointer goes there; after
 * 			cursor right (42,30) and a host move to 41,31 it is at 41,31.
 * 			After another cursor right, a drive starts and the host moves
 * 			1 pixel: no steering (bits 0).
 *
 ******************************************************************************/
static void main__inputTest(void) {
	if (!amiga_looks()) {
		plat_log("--input-test: Amiga mode only");

		return;
	}

	input_amigaWaitFrame();
	main__logAmigaInput();
	input_amigaModifyIdcmp(
		INPUT_AMIGA_IDCMP_RAWKEY | INPUT_AMIGA_IDCMP_MOUSEBUTTONS |
		INPUT_AMIGA_IDCMP_MOUSEMOVE
	);
	input_amigaClearAnyInput();
	dos_pressKey('a');
	dos_pressKey(PLAT_KEY_RIGHT);
	dos_pressKey(PLAT_KEY_INSERT);
	dos_pressKey(' ');
	main__logAmigaInput();
	plat_log(
		"any input %u, key code of 0x20: 0x%02x",
		(unsigned)input_amigaAnyInput(),
		(unsigned)input_amigaKeyCode(0x20)
	);

	if (!plat_attachTestJoystick()) {
		plat_log("no test joystick");
		input_amigaModifyIdcmp(0);

		return;
	}

	plat_setTestJoystick(32767, 32767, 0);
	input_amigaWaitFrame(); /* the stick is read at the next poll */
	input_amigaNullEvent();
	main__logAmigaInput();
	input_amigaBeginDriving();
	plat_setTestJoystick(0, -32768, PLAT_JOY_BUTTON_1);

	for (int step = 0; step < 3; step++) {
		if (step == 2) {
			plat_setTestJoystick(0, 0, 0);
		}

		/* 6 frames: one timer event at 60 Hz */
		for (int frame = 0; frame < 6; frame++) {
			input_amigaWaitFrame();
		}

		plat_log(
			"driving bits 0x%02x",
			(unsigned)input_amigaDrivingBits()
		);
	}

	input_amigaEndDriving();
	main__pointerTest();
	input_amigaModifyIdcmp(0);
}

/** ****************************************************************************
 *
 * \brief	The host pointer's part of --input-test.
 *
 * \details	Not in the original. The values are in main__inputTest.
 *
 ******************************************************************************/
static void main__pointerTest(void) {
	plat_setTestPointer(40, 30);
	input_amigaWaitFrame();
	main__logAmigaInput();
	dos_pressKey(PLAT_KEY_RIGHT);
	main__logAmigaInput();
	plat_setTestPointer(41, 31);
	input_amigaWaitFrame();
	main__logAmigaInput();

	for (int press = 0; press < 10; press++) {
		dos_pressKey(PLAT_KEY_RIGHT);
	}

	input_amigaWaitFrame();
	main__logAmigaInput();
	input_amigaBeginDriving();
	plat_setTestPointer(42, 31);

	for (int frame = 0; frame < 6; frame++) {
		input_amigaWaitFrame();
	}

	plat_log(
		"driving bits 0x%02x after a small move",
		(unsigned)input_amigaDrivingBits()
	);
	input_amigaEndDriving();
}

/** ****************************************************************************
 *
 * \brief	Test the Amiga colors (--palette-test) without the game.
 *
 * \details	Not in the original. Logs the 32 color registers and the
 * 			frames each step took: a fade in of palette 0 (16 frames),
 * 			car paint 3 (colors 1..9), a fade to black (as many frames as
 * 			the brightest component), screen flags 0x8 with paint 2
 * 			(color 31 from 57:0x42fc), three color cycles of palette 2,
 * 			the status and UI colors of palette 0 and a few nearest
 * 			colors.
 *
 ******************************************************************************/
static void main__paletteTest(void) {
	if (!amiga_looks()) {
		plat_log("--palette-test: Amiga mode only");

		return;
	}

	input_amigaWaitFrame(); /* the timer catches up after start-up */

	uint32_t start = input_amigaFrames();

	video_amigaFadeIn(0);
	plat_log("fade in 0: %u frames", (unsigned)(input_amigaFrames() - start));
	main__logAmigaColors("palette 0");

	video_amigaSetCarPaint(3);
	main__logAmigaColors("paint 3");

	start = input_amigaFrames();
	video_amigaFadeToBlack();
	plat_log(
		"fade to black: %u frames",
		(unsigned)(input_amigaFrames() - start)
	);
	main__logAmigaColors("black");

	video_amigaPaint = 2;
	start = input_amigaFrames();
	video_amigaSetScreen(0x8);
	plat_log(
		"screen 0x8: %u frames, status colors %u %u",
		(unsigned)(input_amigaFrames() - start),
		(unsigned)video_amigaStatusColors[0],
		(unsigned)video_amigaStatusColors[1]
	);
	main__logAmigaColors("screen 0x8");

	video_amigaUiColors(11);
	plat_log(
		"ui colors 11: %u %u %u",
		(unsigned)globals_textColor,
		(unsigned)globals_fillColor,
		(unsigned)video_amigaUiColor3
	);
	plat_log(
		"nearest 0x000 %d, 0xfff %d, 0x777 %d, 0x0bf %d",
		(int)video_amigaNearestColor(0x000),
		(int)video_amigaNearestColor(0xfff),
		(int)video_amigaNearestColor(0x777),
		(int)video_amigaNearestColor(0x0bf)
	);

	video_amigaFadePalette(0, 2, 0);

	for (int cycle = 0; cycle < 3; cycle++) {
		video_amigaCycleColors();
		plat_log(
			"cycle %d: 3 %03x 8 %03x 20 %03x",
			cycle,
			(unsigned)video_amigaColor(3),
			(unsigned)video_amigaColor(8),
			(unsigned)video_amigaColor(20)
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Log the 32 Amiga color registers.
 *
 * \param	pWhat			Label of the line.
 *
 * \details	Not in the original; for main__paletteTest.
 *
 ******************************************************************************/
static void main__logAmigaColors(
	const char * pWhat
) {
	char line[32 * 4 + 1];
	int	 length = 0;

	for (int16_t index = 0; index < 32; index++) {
		length += snprintf(
			&line[length],
			sizeof line - (size_t)length,
			"%03x ",
			(unsigned)(video_amigaColor(index) & 0xfff)
		);
	}

	line[length - 1] = '\0';
	plat_log("%s: %s", pWhat, line);
}

/** ****************************************************************************
 *
 * \brief	Log the Amiga window's messages and the pointer.
 *
 * \details	Not in the original; for main__inputTest.
 *
 ******************************************************************************/
static void main__logAmigaInput(void) {
	input_AmigaMessage message;

	while (input_amigaGetMessage(&message)) {
		plat_log(
			"message 0x%03lx code 0x%02x at %d,%d",
			(unsigned long)message.messageClass,
			(unsigned)message.code,
			message.mouseLeft,
			message.mouseTop
		);
	}

	int16_t left;
	int16_t top;

	input_amigaPointer(&left, &top);
	plat_log("pointer %d,%d", left, top);
}

/** ****************************************************************************
 *
 * \brief	The resource to show after a key press.
 *
 * \param	current			Resource shown now.
 * \param	key				Key code from plat_getKey.
 *
 * \return	The resource index to show.
 *
 ******************************************************************************/
static int main__nextResource(
	int current,
	int key
) {
	int count = lib_count();

	switch (key) {
		case PLAT_KEY_RIGHT:
		case PLAT_KEY_PAGE_DOWN:
			return (current + 1) % count;

		case PLAT_KEY_LEFT:
		case PLAT_KEY_PAGE_UP:
			return (current + count - 1) % count;

		case PLAT_KEY_HOME:
			return 0;

		default:
			return current;
	}
}

/** ****************************************************************************
 *
 * \brief	Run the viewer until the window closes or Esc is pressed.
 *
 * \param	shown			Resource shown at the start.
 * \param	maxFrames		Frames to run, or -1 for no limit.
 *
 ******************************************************************************/
static void main__runViewer(
	int	 shown,
	long maxFrames
) {
	long frames = 0;
	bool running = true;

	while (running && (maxFrames < 0 || frames < maxFrames)) {
		int key;

		running = plat_poll();

		while ((key = plat_getKey()) != PLAT_KEY_NONE) {
			if (key == PLAT_KEY_ESCAPE) {
				running = false;
			}

			bool paletteKey = amiga_looks() && key >= '0' &&
				key < '0' + AMIGA_PALETTE_COUNT;

			if (paletteKey || (amiga_looks() && key == 'a')) {
				main__amigaPalette = paletteKey ? key - '0' : -1;
				main__showResource(shown);
			}

			int next = main__nextResource(shown, key);

			if (next != shown) {
				shown = next;
				main__showResource(shown);
			}
		}

		plat_present();
		frames++;
	}
}

/** ****************************************************************************
 *
 * \brief	Set the colors the viewer shows resources in.
 *
 * \param	id				Resource index, or -1 before opening the libraries.
 *
 * \return	Palette number for the window title, zero on PC.
 *
 * \details	Amiga screen choices from ShowOpening (1:0072),
 * 			AskManualQuestion (50:0000) and hunks 53 and 54.
 * 			Unmapped pictures use palette zero. Keys 0..6 override
 * 			the selection until A restores automatic selection.
 *
 ******************************************************************************/
static int main__setViewerPalette(
	int id
) {
	if (!amiga_looks()) {
		video_setGamePalette();

		return 0;
	}

	static const struct {
		int picture; /**< Amiga picture number. */
		int palette; /**< Palette used by its screen. */
	} choices[] = {
		{ 1000, 2 },
		{ 1001, 6 },
		{ 1003, 5 },
		{ 1004, 5 },
		{ 1005, 4 },
		{ 125,  1 },
		{ 126,  1 },
		{ 338,  3 },
		{ 339,  3 },
	};

	int palette = 0;

	if (main__amigaPalette >= 0) {
		palette = main__amigaPalette;
	} else if (id >= 0) {
		size_t count = sizeof choices / sizeof choices[0];

		for (size_t index = 0; index < count; index++) {
			if (id == lib_indexFromAmigaId(choices[index].picture)) {
				palette = choices[index].palette;
				break;
			}
		}
	}

	amiga_setPalette(palette);

	return palette;
}

/** ****************************************************************************
 *
 * \brief	Inject test input and capture the requested outputs.
 *
 * \details	Runs from dos_service. A joystick move is seen from the next
 * 			event poll on. The click is latched like a click of
 * 			the click key at the given position. After the capture the
 * 			program ends with exit code 0 (1 when saving failed).
 *
 ******************************************************************************/
static void main__testHook(void) {
	uint32_t ticks = amiga_looks() ? input_amigaFrames() : globals_ticks;

	while (main__options.pokeNext < main__options.pokeCount &&
		   ticks >= (uint32_t)main__pokes[main__options.pokeNext].tick) {
		const main__Poke * pPoke = &main__pokes[main__options.pokeNext++];

		*exe_data(pPoke->offset) = pPoke->value;
	}

	while (main__options.drawNext < main__options.drawCount &&
		   ticks >= (uint32_t)main__draws[main__options.drawNext].tick) {
		main__setRandom(main__draws[main__options.drawNext++].state);
	}

	int	 click = main__options.clickNext;
	bool clickDue = click < main__options.clickCount &&
		ticks >= (uint32_t)main__clicks[click].tick;

	if (clickDue) {
		main__options.clickNext++;
		if (amiga_looks() && main__clicks[click].move) {
			input_amigaTestMove(
				(int16_t)main__clicks[click].column,
				(int16_t)main__clicks[click].row
			);
		} else if (amiga_looks()) {
			input_amigaTestClick(
				(int16_t)main__clicks[click].column,
				(int16_t)main__clicks[click].row
			);
		} else {
			globals_cursorX = (int16_t)main__clicks[click].column;
			globals_cursorY = (int16_t)main__clicks[click].row;
			globals_cursorMoved = 1;
			if (!main__clicks[click].move) {
				globals_leftClickX = globals_cursorX;
				globals_leftClickY = globals_cursorY;
				globals_leftClick = 1;
			}
		}
	}

	int	 move = main__options.moveNext;
	bool moveDue = move < main__options.moveCount &&
		ticks >= (uint32_t)main__moves[move].tick;

	if (moveDue) {
		main__options.moveNext++;
		main__moveStick(&main__moves[move]);
	}

	if (main__options.driveLog) {
		main__driveHook();
	}

	while (main__options.keysNext < main__options.keysCount &&
		   main__keys[main__options.keysNext].pText[0] == '\0') {
		main__options.keysNext++;
	}

	int	 typed = main__options.keysNext;
	bool keyDue = typed < main__options.keysCount &&
		ticks >= (uint32_t)main__keys[typed].tick && globals_lastKey == 0;

	if (keyDue) {
		char key = *main__keys[typed].pText++;

		if (key == '~') {
			main__keys[typed].tick = (long)ticks + MAIN_KEY_PAUSE;
		} else if (key == '<') {
			dos_pressKey(PLAT_KEY_BACKSPACE);
		} else if (key == '!') {
			dos_pressKey(PLAT_KEY_ENTER);
		} else if (key == '^') {
			dos_pressKey(PLAT_KEY_CONTROL);
		} else {
			dos_pressKey(key);
		}
	}

	bool shotDue = main__options.shotAt >= 0 &&
		(main__options.pScreenshot || main__options.pStateDump) &&
		ticks >= (uint32_t)main__options.shotAt;

	if (shotDue) {
		bool saved = true;

		if (main__options.pStateDump) {
			saved = save_dumpState(main__options.pStateDump);
			plat_log(
				"%s %s",
				saved ? "saved" : "failed to save",
				main__options.pStateDump
			);
		}

		if (main__options.pScreenshot) {
			plat_present();

			bool picture = plat_saveSceneScreenshot(main__options.pScreenshot);

			plat_log(
				"%s %s",
				picture ? "saved" : "failed to save",
				main__options.pScreenshot
			);
			saved = saved && picture;
		}

		input_shutdown();
		plat_shutdown();
		lib_close();
		exe_unload();
		exit(saved ? 0 : 1);
	}
}

/** ****************************************************************************
 *
 * \brief	Read a move of the test joystick.
 *
 * \param	pWords			Time or step, X and Y in percent, buttons.
 * \param	pMove			Output: the move.
 *
 ******************************************************************************/
static void main__parseMove(
	char **				 pWords,
	main__JoystickMove * pMove
) {
	pMove->tick = atol(pWords[0]);
	pMove->horizontal = main__percentToAxis(atoi(pWords[1]));
	pMove->vertical = main__percentToAxis(atoi(pWords[2]));
	pMove->buttons = (unsigned)atoi(pWords[3]);
}

/** ****************************************************************************
 *
 * \brief	Move the test joystick.
 *
 * \param	pMove			Where to.
 *
 ******************************************************************************/
static void main__moveStick(
	const main__JoystickMove * pMove
) {
	plat_setTestJoystick(pMove->horizontal, pMove->vertical, pMove->buttons);
}

/** ****************************************************************************
 *
 * \brief	Follow a race for --drive-log and --drive-at.
 *
 * \details	The timer moves the player's car every 12th tick, counted from
 * 			whenever the program started, and the engine wears by the BIOS
 * 			tick count. Two runs that reach the race at different times
 * 			would therefore not drive alike. So the engine does not wear
 * 			before "Get ready !", and from there on both counts start the
 * 			same. The first step after that is 12 ticks later. The times
 * 			follow when the result shows them.
 *
 ******************************************************************************/
static void main__driveHook(void) {
	bool racing = *exe_data(DRIVE_RACING) != 0;

	rules_logTimes();

	if (!racing || exe_readS16(DRIVE_STATE) == 0) {
		main__driveStep = -1;
		main__options.steerNext = 0;

		if (racing) {
			globals_biosTicks -= globals_biosTicks % MAIN_WEAR_CYCLE;
			globals_biosTicks++;
		}

		return;
	}

	if (main__driveStep < 0) {
		globals_biosCountdown = MAIN_BIOS_EVERY;
		*exe_data(DRIVE_STEP_WAIT) = MAIN_STEP_EVERY;
		globals_biosTicks += MAIN_STEP_CYCLE - 1;
		globals_biosTicks -= globals_biosTicks % MAIN_STEP_CYCLE;
	}

	int16_t step = exe_readS16(DRIVING_PLAYER + DRIVING_TIME);

	if (step == main__driveStep) {
		return;
	}

	main__driveStep = step;
	rules_logStep();

	while (main__options.steerNext < main__options.steerCount &&
		   step >= main__steers[main__options.steerNext].tick) {
		main__moveStick(&main__steers[main__options.steerNext++]);
	}
}

/** ****************************************************************************
 *
 * \brief	Turn a percentage of a joystick axis into its position.
 *
 * \param	percent			-100 (left, up) .. 100 (right, down); clamped.
 *
 * \return	The position, -32767 .. 32767.
 *
 ******************************************************************************/
static int16_t main__percentToAxis(
	int percent
) {
	if (percent < -100) {
		percent = -100;
	} else if (percent > 100) {
		percent = 100;
	}

	return (int16_t)(percent * 32767 / 100);
}
