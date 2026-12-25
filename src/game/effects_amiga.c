/** ****************************************************************************
 *
 * \file	effects_amiga.c
 *
 * \brief	Amiga mode: the sound effects.
 *
 * \details	Effects of hunk 16, which the game calls through the stubs of
 * 			hunk 24. Each starts one of the samples of music_amiga.c on two
 * 			or four channels. Most of them lend their channels from the
 * 			music first and give them back after a pause of dos ticks, in
 * 			which the game stands still. Two generators pick the pitches:
 * 			the game's (random_amigaSound) and the C runtime's. The engine, the
 * 			siren and the sounds of a drive only play while the music is
 * 			stopped, so they lend nothing. The music's player sounds the
 * 			notes of the opening (music_amigaCue).
 * 			Not ported: 57:3ac2, the instrument each channel played last,
 * 			which nothing reads. Hook: **looks**. In mixed mode the draws do
 * 			not touch the numbers of the rules.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/effects.h"

#include "game/music.h"
#include "game/random.h"
#include "game/screen.h"
#include "game/video.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

/* Samples: offset in the sample memory (57:50f4) and length. */

#define EFFECTS_AMIGA_HUM			0x01d8 /**< Engine, pump, rolling tires. */
#define EFFECTS_AMIGA_HUM_SIZE		0x0200
#define EFFECTS_AMIGA_STARTER		0x0408 /**< The starter. */
#define EFFECTS_AMIGA_STARTER_SIZE	0x1b00
#define EFFECTS_AMIGA_SQUEAL		0x1d08 /**< Tires in a turn. */
#define EFFECTS_AMIGA_SQUEAL_SIZE	0x1000
#define EFFECTS_AMIGA_ERROR			0x3108 /**< Refused key, opening's hits. */
#define EFFECTS_AMIGA_ERROR_SIZE	0x0780
#define EFFECTS_AMIGA_NOISE			0x3888 /**< Spray, sticker, freed part. */
#define EFFECTS_AMIGA_NOISE_SIZE	0x1010
#define EFFECTS_AMIGA_CRASH_SIZE	0x254c /**< The noise for a crash. */
#define EFFECTS_AMIGA_WARBLE		0x5dc8 /**< Short tone. */
#define EFFECTS_AMIGA_WARBLE_SIZE	800
#define EFFECTS_AMIGA_METAL			0x60f4 /**< Bolts, jack, sliding parts. */
#define EFFECTS_AMIGA_METAL_SIZE	0x0c80
#define EFFECTS_AMIGA_SIREN			0x6d74 /**< The police. */
#define EFFECTS_AMIGA_SIREN_SIZE	0x2600

#define EFFECTS_AMIGA_LOOP			0	/**< Cycles: until it is stopped. */
#define EFFECTS_AMIGA_ONCE			1	/**< Cycles: once. */
#define EFFECTS_AMIGA_TWICE			2	/**< Cycles: twice. */
#define EFFECTS_AMIGA_SILENT_PERIOD 128 /**< Period of a silent channel. */

#define EFFECTS_AMIGA_ENGINE_PERIOD 400 /**< Added to an engine's pitch. */

/* Pauses in dos.library Delay ticks (1/50 s). */

#define EFFECTS_AMIGA_PAUSE_TURN  2	 /**< Before a bolt turns. */
#define EFFECTS_AMIGA_PAUSE		  5	 /**< After a short effect. */
#define EFFECTS_AMIGA_PAUSE_ERROR 10 /**< After each error tone. */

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

static void effects__amigaSilence(
	int channel
);

static void effects__amigaPair(
	int		 channel,
	uint32_t offset,
	uint32_t length,
	uint16_t period,
	int16_t	 volume,
	uint16_t cycles
);

static void effects__amigaWarble(
	int		pitch,
	int16_t volume
);

static void effects__amigaErrorTone(
	int16_t volume
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/**
 * 57:3684: the car runs. Without it the engine only rattles.
 */
static bool effects__amigaRuns = true;

/**
 * 57:3686: the siren has channel 0 of the engine.
 */
static bool effects__amigaSirenOn;

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Silence a channel. Its sample runs on unheard.
 *
 * \param	channel			0..3.
 *
 * \details	The AudioSet(0x80, 0, channel) of the original.
 *
 ******************************************************************************/
static void effects__amigaSilence(
	int channel
) {
	music_amigaSet(channel, EFFECTS_AMIGA_SILENT_PERIOD, 0);
}

/** ****************************************************************************
 *
 * \brief	Start a sample on a channel and the one after it.
 *
 * \param	channel			The first channel, 0..2.
 * \param	offset			First sample in the sample memory.
 * \param	length			Number of samples.
 * \param	period			Color clocks per sample.
 * \param	volume			0..64.
 * \param	cycles			Times to play it, 0 for ever.
 *
 ******************************************************************************/
static void effects__amigaPair(
	int		 channel,
	uint32_t offset,
	uint32_t length,
	uint16_t period,
	int16_t	 volume,
	uint16_t cycles
) {
	music_amigaSample(channel, offset, length, period, volume, cycles);
	music_amigaSample(channel + 1, offset, length, period, volume, cycles);
}

/** ****************************************************************************
 *
 * \brief	Sound a short tone.
 *
 * \param	pitch			Added to the period, higher is lower.
 * \param	volume			0..64.
 *
 * \details	Port of PlayWarble (16:0eb8).
 *
 ******************************************************************************/
static void effects__amigaWarble(
	int		pitch,
	int16_t volume
) {
	music_amigaLend(1, true);
	music_amigaLend(3, true);

	for (int channel = 1; channel < PLAT_CHANNELS; channel += 2) {
		music_amigaSample(
			channel,
			EFFECTS_AMIGA_WARBLE,
			EFFECTS_AMIGA_WARBLE_SIZE,
			(uint16_t)(pitch + 220),
			volume,
			EFFECTS_AMIGA_ONCE
		);
	}

	screen_amigaDelay(EFFECTS_AMIGA_PAUSE);
	music_amigaLend(1, false);
	music_amigaLend(3, false);
}

/** ****************************************************************************
 *
 * \brief	Sound one of the two tones for a refused key.
 *
 * \param	volume			0..64.
 *
 * \details	The half of TextInputErrorSound (16:0984). The text input still
 * 			shows its own pointer, so the pause leaves it alone.
 *
 ******************************************************************************/
static void effects__amigaErrorTone(
	int16_t volume
) {
	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		music_amigaSample(
			channel,
			EFFECTS_AMIGA_ERROR,
			EFFECTS_AMIGA_ERROR_SIZE,
			(uint16_t)(channel % 2 ? 300 : 200),
			volume,
			EFFECTS_AMIGA_ONCE
		);
	}

	video_amigaDelay(EFFECTS_AMIGA_PAUSE_ERROR);
}

/** ****************************************************************************
 *
 * \brief	Give all channels back to the music.
 *
 * \details	Port of GiveChannelsBack (24:0000, 16:017e), called after the
 * 			sounds of the paint and the sticker. It stops no sound.
 *
 ******************************************************************************/
void effects_amigaGiveBack(void) {
	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		music_amigaLend(channel, false);
	}
}

/** ****************************************************************************
 *
 * \brief	Sound one stroke of the jack.
 *
 * \param	pitch			Added to the period, higher is lower.
 *
 * \details	Port of JackStepSound (24:006e, 16:0f4c).
 *
 ******************************************************************************/
void effects_amigaJack(
	int pitch
) {
	for (int channel = 2; channel < PLAT_CHANNELS; channel++) {
		music_amigaSample(
			channel,
			EFFECTS_AMIGA_METAL,
			EFFECTS_AMIGA_METAL_SIZE,
			(uint16_t)(pitch + 250),
			52,
			EFFECTS_AMIGA_ONCE
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Start or end the sound of a rolling tire.
 *
 * \param	enable			True to start it.
 *
 * \details	Port of TireChangeSound (24:0080, 16:04f8 and 054a).
 *
 ******************************************************************************/
void effects_amigaTireRoll(
	bool enable
) {
	if (!enable) {
		effects__amigaSilence(0);
		effects__amigaSilence(1);

		return;
	}

	music_amigaSample(
		0,
		EFFECTS_AMIGA_HUM,
		EFFECTS_AMIGA_HUM_SIZE,
		3550,
		28,
		EFFECTS_AMIGA_LOOP
	);
	music_amigaSample(
		1,
		EFFECTS_AMIGA_HUM,
		EFFECTS_AMIGA_HUM_SIZE,
		3650,
		28,
		EFFECTS_AMIGA_LOOP
	);
}

/** ****************************************************************************
 *
 * \brief	Sound the wipe of a sticker.
 *
 * \details	Port of StickerSound (24:0098, 16:0e4a). It plays once. The
 * 			channels stay lent until effects_amigaGiveBack.
 *
 ******************************************************************************/
void effects_amigaSticker(void) {
	music_amigaLend(1, true);
	music_amigaLend(3, true);
	music_amigaSample(
		1,
		EFFECTS_AMIGA_NOISE,
		EFFECTS_AMIGA_NOISE_SIZE,
		330,
		20,
		EFFECTS_AMIGA_ONCE
	);
	music_amigaSample(
		3,
		EFFECTS_AMIGA_NOISE,
		EFFECTS_AMIGA_NOISE_SIZE,
		335,
		20,
		EFFECTS_AMIGA_ONCE
	);
}

/** ****************************************************************************
 *
 * \brief	Sound the spray gun.
 *
 * \details	Port of PaintSound (24:009e, 16:0ddc). It plays once. The
 * 			channels stay lent until effects_amigaGiveBack.
 *
 ******************************************************************************/
void effects_amigaPaint(void) {
	music_amigaLend(1, true);
	music_amigaLend(3, true);
	music_amigaSample(
		1,
		EFFECTS_AMIGA_NOISE,
		EFFECTS_AMIGA_NOISE_SIZE,
		530,
		26,
		EFFECTS_AMIGA_ONCE
	);
	music_amigaSample(
		3,
		EFFECTS_AMIGA_NOISE,
		EFFECTS_AMIGA_NOISE_SIZE,
		535,
		26,
		EFFECTS_AMIGA_ONCE
	);
}

/** ****************************************************************************
 *
 * \brief	Sound a part that comes off.
 *
 * \details	Port of RemovePartSound (24:00a4, 16:0d30). Draws Random(100)
 * 			twice.
 *
 ******************************************************************************/
void effects_amigaRemovePart(void) {
	music_amigaLend(1, true);
	music_amigaLend(3, true);
	music_amigaSample(
		1,
		EFFECTS_AMIGA_NOISE,
		EFFECTS_AMIGA_NOISE_SIZE,
		(uint16_t)(random_amigaSound(100) + 140),
		40,
		EFFECTS_AMIGA_ONCE
	);
	music_amigaSample(
		3,
		EFFECTS_AMIGA_NOISE,
		EFFECTS_AMIGA_NOISE_SIZE,
		(uint16_t)(random_amigaSound(100) + 145),
		40,
		EFFECTS_AMIGA_ONCE
	);
	screen_amigaDelay(EFFECTS_AMIGA_PAUSE);
	music_amigaLend(1, false);
	music_amigaLend(3, false);
}

/** ****************************************************************************
 *
 * \brief	Start or end the sound of the gas pump.
 *
 * \param	enable			True to start it.
 *
 * \details	Port of PumpSound (24:00aa, 16:057e and 0618).
 *
 ******************************************************************************/
void effects_amigaPump(
	bool enable
) {
	if (!enable) {
		for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
			effects__amigaSilence(channel);
		}

		return;
	}

	music_amigaSample(
		0,
		EFFECTS_AMIGA_HUM,
		EFFECTS_AMIGA_HUM_SIZE,
		2850,
		25,
		EFFECTS_AMIGA_LOOP
	);
	music_amigaSample(
		1,
		EFFECTS_AMIGA_METAL,
		EFFECTS_AMIGA_METAL_SIZE,
		550,
		5,
		EFFECTS_AMIGA_LOOP
	);
	music_amigaSample(
		2,
		EFFECTS_AMIGA_HUM,
		EFFECTS_AMIGA_HUM_SIZE,
		1850,
		25,
		EFFECTS_AMIGA_LOOP
	);
	music_amigaSample(
		3,
		EFFECTS_AMIGA_METAL,
		EFFECTS_AMIGA_METAL_SIZE,
		565,
		5,
		EFFECTS_AMIGA_LOOP
	);
}

/** ****************************************************************************
 *
 * \brief	Start or end the sound of a part that slides in.
 *
 * \param	enable			True to start it.
 *
 * \details	Port of PC_1f38_76da (24:00c2, 16:064c and 0748). Starting
 * 			draws Random(100) and Random(200), twice while no music plays.
 * 			Then it takes the other two channels as well.
 *
 ******************************************************************************/
void effects_amigaSlide(
	bool enable
) {
	if (!enable) {
		for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
			effects__amigaSilence(channel);
		}

		music_amigaLend(1, false);
		music_amigaLend(3, false);

		return;
	}

	music_amigaLend(1, true);
	music_amigaLend(3, true);
	music_amigaSample(
		1,
		EFFECTS_AMIGA_METAL,
		EFFECTS_AMIGA_METAL_SIZE,
		(uint16_t)(random_amigaSound(100) + 857),
		32,
		EFFECTS_AMIGA_LOOP
	);
	music_amigaSample(
		3,
		EFFECTS_AMIGA_METAL,
		EFFECTS_AMIGA_METAL_SIZE,
		(uint16_t)(random_amigaSound(200) + 924),
		32,
		EFFECTS_AMIGA_LOOP
	);

	if (!music_amigaPlaying()) {
		music_amigaSample(
			0,
			EFFECTS_AMIGA_METAL,
			EFFECTS_AMIGA_METAL_SIZE,
			(uint16_t)(random_amigaSound(100) + 450),
			32,
			EFFECTS_AMIGA_LOOP
		);
		music_amigaSample(
			2,
			EFFECTS_AMIGA_METAL,
			EFFECTS_AMIGA_METAL_SIZE,
			(uint16_t)(random_amigaSound(200) + 552),
			32,
			EFFECTS_AMIGA_LOOP
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Start or end the sound of a turning bolt or the moving jack.
 *
 * \param	enable			True to start it.
 *
 * \details	Port of BoltTurnSound (24:00da, 16:07bc and 0852). Starting
 * 			pauses first, then draws Random(50) twice.
 *
 ******************************************************************************/
void effects_amigaBoltTurn(
	bool enable
) {
	if (!enable) {
		effects__amigaSilence(1);
		effects__amigaSilence(2);
		music_amigaLend(1, false);
		music_amigaLend(2, false);

		return;
	}

	music_amigaLend(1, true);
	music_amigaLend(2, true);
	screen_amigaDelay(EFFECTS_AMIGA_PAUSE_TURN);
	music_amigaSample(
		1,
		EFFECTS_AMIGA_METAL,
		EFFECTS_AMIGA_METAL_SIZE,
		(uint16_t)(random_amigaSound(50) + 150),
		9,
		EFFECTS_AMIGA_LOOP
	);
	music_amigaSample(
		2,
		EFFECTS_AMIGA_METAL,
		EFFECTS_AMIGA_METAL_SIZE,
		(uint16_t)(random_amigaSound(50) + 150),
		9,
		EFFECTS_AMIGA_LOOP
	);
}

/** ****************************************************************************
 *
 * \brief	Sound the two tones for a key that a text input refuses.
 *
 * \details	Port of InputErrorSound (24:0146, 16:0984).
 *
 ******************************************************************************/
void effects_amigaInputError(void) {
	music_amigaLend(1, true);
	music_amigaLend(3, true);
	effects__amigaErrorTone(26);
	effects__amigaErrorTone(22);
	music_amigaLend(1, false);
	music_amigaLend(3, false);
}

/** ****************************************************************************
 *
 * \brief	Sound the four tones of the drink.
 *
 * \details	Port of PC_1f38_77ba (24:014c), which MainLoop calls.
 *
 ******************************************************************************/
void effects_amigaDrink(void) {
	effects__amigaWarble(10, 60);
	effects__amigaWarble(0, 54);
	effects__amigaWarble(-20, 54);
	effects__amigaWarble(-50, 50);
}

/** ****************************************************************************
 *
 * \brief	Sound the tone of a bolt that is all the way in or out.
 *
 * \details	Port of PC_1f38_77e1 (24:0180). Draws from the C runtime's
 * 			generator.
 *
 ******************************************************************************/
void effects_amigaBoltDone(void) {
	effects__amigaWarble(random_amigaRuntime() % 30 + 60, 44);
}

/** ****************************************************************************
 *
 * \brief	Sound the tone of the last new tire.
 *
 * \details	Port of TireDoneSound (24:019e). Draws from the C runtime's
 * 			generator.
 *
 ******************************************************************************/
void effects_amigaTireDone(void) {
	effects__amigaWarble(random_amigaRuntime() % 50 + 600, 40);
}

/** ****************************************************************************
 *
 * \brief	Sound the tone of a part or the first new tire in its place.
 *
 * \details	Port of PC_1f38_7817 (24:01bc). Draws from the C runtime's
 * 			generator.
 *
 ******************************************************************************/
void effects_amigaPartDone(void) {
	effects__amigaWarble(random_amigaRuntime() % 50 + 400, 60);
}

/** ****************************************************************************
 *
 * \brief	Sound one turn of a bolt, or a bolt that falls.
 *
 * \details	Port of BoltSound (24:01ec, 16:0fae). Draws from the C
 * 			runtime's generator.
 *
 ******************************************************************************/
void effects_amigaBolt(void) {
	int pitch = random_amigaRuntime() % 20 + 10;

	music_amigaLend(1, true);
	music_amigaLend(3, true);
	music_amigaSample(
		1,
		EFFECTS_AMIGA_METAL,
		EFFECTS_AMIGA_METAL_SIZE,
		(uint16_t)(pitch + 130),
		47,
		EFFECTS_AMIGA_ONCE
	);
	music_amigaSample(
		3,
		EFFECTS_AMIGA_METAL,
		EFFECTS_AMIGA_METAL_SIZE,
		(uint16_t)(pitch + 133),
		47,
		EFFECTS_AMIGA_ONCE
	);
	screen_amigaDelay(EFFECTS_AMIGA_PAUSE);
	music_amigaLend(1, false);
	music_amigaLend(3, false);
}

/** ****************************************************************************
 *
 * \brief	Say whether the car that moves next can run.
 *
 * \param	complete		False for a car with missing parts.
 *
 * \details	57:3684, which DrawCar (33:0778) clears while an incomplete
 * 			car leaves or enters the garage.
 *
 ******************************************************************************/
void effects_amigaCarRuns(
	bool complete
) {
	effects__amigaRuns = complete;
}

/** ****************************************************************************
 *
 * \brief	Sound the starter.
 *
 * \details	Port of StarterSound (24:0068, 16:089e). Draws Random(50)
 * 			twice, but nothing for a car that does not run.
 *
 ******************************************************************************/
void effects_amigaStarter(void) {
	if (!effects__amigaRuns) {
		return;
	}

	for (int channel = 0; channel < 2; channel++) {
		music_amigaSample(
			channel,
			EFFECTS_AMIGA_STARTER,
			EFFECTS_AMIGA_STARTER_SIZE,
			(uint16_t)(random_amigaSound(50) + 320),
			36,
			EFFECTS_AMIGA_ONCE
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Start or end the sound of the engine.
 *
 * \param	enable			True to start it.
 *
 * \details	Port of StartEngineSound (24:0018, 16:033e) and
 * 			StopEngineSound (24:003a, 16:03ec). A car that does not run
 * 			sounds like a sliding part, with its random draws.
 *
 ******************************************************************************/
void effects_amigaEngine(
	bool enable
) {
	if (!effects__amigaRuns) {
		effects_amigaSlide(enable);
	} else if (enable) {
		effects__amigaPair(
			0,
			EFFECTS_AMIGA_HUM,
			EFFECTS_AMIGA_HUM_SIZE,
			550,
			20,
			EFFECTS_AMIGA_LOOP
		);
	} else {
		effects__amigaSilence(0);
		effects__amigaSilence(1);
	}
}

/** ****************************************************************************
 *
 * \brief	Set the sound of the engine.
 *
 * \param	pitch			Added to the period, higher is lower.
 * \param	volume			Volume less 6.
 *
 * \details	Port of SetEngineSound (24:001e, 16:039c). The siren keeps
 * 			channel 0.
 *
 ******************************************************************************/
void effects_amigaEngineSet(
	int pitch,
	int volume
) {
	if (!effects__amigaRuns) {
		return;
	}

	for (int channel = effects__amigaSirenOn ? 1 : 0; channel < 2; channel++) {
		music_amigaSet(
			channel,
			(uint16_t)(pitch + EFFECTS_AMIGA_ENGINE_PERIOD),
			(int16_t)(volume + 6)
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Start or end the second voice of the engine.
 *
 * \param	enable			True to start it.
 *
 * \details	Port of StartSecondEngineSound (24:0040, 16:042c) and
 * 			StopSecondEngineSound (24:0062, 16:04c4), for the tune-up.
 *
 ******************************************************************************/
void effects_amigaSecondEngine(
	bool enable
) {
	if (enable) {
		effects__amigaPair(
			2,
			EFFECTS_AMIGA_HUM,
			EFFECTS_AMIGA_HUM_SIZE,
			550,
			30,
			EFFECTS_AMIGA_LOOP
		);
	} else {
		effects__amigaSilence(2);
		effects__amigaSilence(3);
	}
}

/** ****************************************************************************
 *
 * \brief	Set the second voice of the engine.
 *
 * \param	pitch			Added to the period, higher is lower.
 * \param	volume			Volume less 4.
 *
 * \details	Port of SetSecondEngineSound (24:0046, 16:047e).
 *
 ******************************************************************************/
void effects_amigaSecondEngineSet(
	int pitch,
	int volume
) {
	for (int channel = 2; channel < PLAT_CHANNELS; channel++) {
		music_amigaSet(
			channel,
			(uint16_t)(pitch + EFFECTS_AMIGA_ENGINE_PERIOD),
			(int16_t)(volume + 4)
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Start or end the siren of the police.
 *
 * \param	enable			True to start it.
 *
 * \details	Port of SetSirenSound (24:00f2, 16:10a4 and 1108). It takes
 * 			channel 0 from the engine.
 *
 ******************************************************************************/
void effects_amigaSiren(
	bool enable
) {
	if (enable) {
		effects__amigaSirenOn = true;
		music_amigaSample(
			0,
			EFFECTS_AMIGA_SIREN,
			EFFECTS_AMIGA_SIREN_SIZE,
			150,
			54,
			EFFECTS_AMIGA_LOOP
		);
		music_amigaSample(
			2,
			EFFECTS_AMIGA_SIREN,
			EFFECTS_AMIGA_SIREN_SIZE,
			160,
			54,
			EFFECTS_AMIGA_LOOP
		);
	} else if (effects__amigaSirenOn) {
		effects__amigaSilence(2);
		effects__amigaSilence(0);
		effects__amigaSirenOn = false;
	}
}

/** ****************************************************************************
 *
 * \brief	Sound the tires in a turn.
 *
 * \details	Port of PC_1f38_7741 (24:010e, 16:1042). Draws from the C
 * 			runtime's generator. Every step of a turn starts it again.
 *
 ******************************************************************************/
void effects_amigaSqueal(void) {
	effects__amigaPair(
		2,
		EFFECTS_AMIGA_SQUEAL,
		EFFECTS_AMIGA_SQUEAL_SIZE,
		(uint16_t)(random_amigaRuntime() % 30 + 220),
		48,
		EFFECTS_AMIGA_ONCE
	);
}

/** ****************************************************************************
 *
 * \brief	Sound the breakdown of an engine or a gearbox.
 *
 * \details	Port of PC_1f38_7841 (24:01da, 16:0cd8).
 *
 ******************************************************************************/
void effects_amigaBreakdown(void) {
	music_amigaSample(
		2,
		EFFECTS_AMIGA_NOISE,
		EFFECTS_AMIGA_NOISE_SIZE,
		130,
		64,
		EFFECTS_AMIGA_TWICE
	);
	music_amigaSample(
		3,
		EFFECTS_AMIGA_NOISE,
		EFFECTS_AMIGA_NOISE_SIZE,
		140,
		64,
		EFFECTS_AMIGA_TWICE
	);
}

/** ****************************************************************************
 *
 * \brief	Sound a crash.
 *
 * \details	Port of PC_1f38_7863 (24:01e0, 16:0bb8).
 *
 ******************************************************************************/
void effects_amigaCrash(void) {
	static const uint16_t periods[PLAT_CHANNELS] = { 280, 340, 390, 480 };

	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		music_amigaSample(
			channel,
			EFFECTS_AMIGA_NOISE,
			EFFECTS_AMIGA_CRASH_SIZE,
			periods[channel],
			64,
			EFFECTS_AMIGA_ONCE
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Sound the bump of two cars.
 *
 * \details	Port of PC_1f38_790f (24:01e6, 16:0c5e). Draws Random(40)
 * 			twice.
 *
 ******************************************************************************/
void effects_amigaBump(void) {
	for (int channel = 2; channel < PLAT_CHANNELS; channel++) {
		music_amigaSample(
			channel,
			EFFECTS_AMIGA_NOISE,
			EFFECTS_AMIGA_NOISE_SIZE,
			(uint16_t)(random_amigaSound(40) + 310),
			52,
			EFFECTS_AMIGA_ONCE
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Sound a hit of the opening.
 *
 * \param	pitch			Added to the period, higher is lower.
 *
 * \details	Port of OpeningHit (16:0918).
 *
 ******************************************************************************/
void effects_amigaHit(
	int pitch
) {
	effects__amigaPair(
		2,
		EFFECTS_AMIGA_ERROR,
		EFFECTS_AMIGA_ERROR_SIZE,
		(uint16_t)(pitch + 250),
		64,
		EFFECTS_AMIGA_ONCE
	);
}
