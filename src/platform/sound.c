/** ****************************************************************************
 *
 * \file	sound.c
 *
 * \brief	Platform sound: the PC speaker and the Amiga's four sample
 * 			channels, played through SDL3 audio.
 *
 * \details	The PC game had one sound device: the speaker, driven by channel 2
 * 			of the timer chip (a square wave of 1193182 Hz / divisor) and
 * 			two bits of port 61h (bit 0: the channel's gate, bit 1: the
 * 			speaker enable, which also moves the speaker by hand while the
 * 			gate is off). This file emulates exactly that.
 *
 * 			Every change (plat_soundSetDivisor, plat_soundSetSpeaker) is
 * 			stamped with the sound clock, which counts steps of the timer
 * 			chip's input clock (PLAT_SOUND_HZ per second), and queued. The
 * 			sound clock follows real time; plat_soundDelay moves it ahead
 * 			without waiting, so effects that changed the speaker faster
 * 			than the game's timer ticks keep their exact timing. The caller
 * 			then waits until real time has caught up (plat_soundAhead).
 *
 * 			SDL's audio thread renders the queue: it runs the channel's
 * 			counter step by step and outputs, per sample, the share of
 * 			the sample's time the speaker was on (so tones above the
 * 			sample rate fade instead of turning into loud false tones),
 * 			without its constant part and slightly muffled, like the small
 * 			speaker. No game code runs in that thread.
 *
 * 			The Amiga game plays samples instead. plat_channelsOpen
 * 			switches to them for the rest of the run: four channels like
 * 			those of the Amiga's sound chip (Paula), changed by the
 * 			plat_channel* calls through the same queue and clock. Each
 * 			channel holds a sample for "period" steps of the Amiga's color
 * 			clock. Channels 0 and 3 are heard left, 1 and 2 right.
 *
 * 			Another platform (STM32) can implement the same calls by
 * 			programming a PWM timer directly and ignoring the queue; the
 * 			channels need a mixer like plat__channelsFrame.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "platform/platform.h"
#include "platform/sound.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define LOG_APP			   SDL_LOG_CATEGORY_APPLICATION
#define SOUND_SAMPLE_HZ	   48000 /**< Samples per second rendered. */
#define SOUND_QUEUE_SIZE   4096	 /**< Changes waiting to be rendered. */
#define SOUND_CHUNK		   512	 /**< Samples rendered in one go. */
#define SOUND_AMPLITUDE	   8000	 /**< Speaker on, of 32767. */
#define SOUND_WAV_HEADER   44	 /**< Bytes before the samples of a WAV. */

#define SOUND_KIND_DIVISOR 0 /**< Change of the channel's divisor. */
#define SOUND_KIND_SPEAKER 1 /**< Change of the port 61h bits. */
#define SOUND_KIND_START   2 /**< An Amiga channel starts a sample. */
#define SOUND_KIND_SET	   3 /**< New period and volume of a channel. */
#define SOUND_KIND_VOLUME  4 /**< New volume of a channel. */
#define SOUND_KIND_STOP	   5 /**< An Amiga channel stops. */

#define SOUND_BIT_GATE	   1 /**< Port 61h bit 0: the counter runs. */
#define SOUND_BIT_ENABLE   2 /**< Port 61h bit 1: output reaches the speaker. */

#define SOUND_SIDES		   2	 /**< Left and right. */
#define SOUND_MAX_VOLUME   64	 /**< Loudest volume of a channel. */
#define SOUND_MAX_PERIOD   65536 /**< What the period 0 means. */

/**
 * Loudness of the channels: two channels of a side at full volume just fill
 * 16 bits.
 */
#define SOUND_CHANNEL_GAIN 2

/**
 * The high-pass of the channels takes 1/1467 of the level away per sample
 * (about 5 Hz).
 */
#define SOUND_CHANNEL_HIGH 1467

/**
 * How far behind the sound clock the renderer is kept at least, in steps
 * (5 ms), so a change is queued before its time is rendered.
 */
#define SOUND_MARGIN (PLAT_SOUND_HZ / 200)

/**
 * When a change would wait longer than this many steps (150 ms) for the
 * renderer, the clocks have drifted apart and are lined up again.
 */
#define SOUND_MAX_LEAD (PLAT_SOUND_HZ * 3 / 20)

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * A change of the speaker or of an Amiga channel.
 */
typedef struct plat__sound_event_tag {
	uint64_t time;	  /**< When, in steps of the renderer's clock. */
	uint8_t	 kind;	  /**< SOUND_KIND_*. */
	uint8_t	 channel; /**< Amiga channel, 0..3. */
	uint16_t value;	  /**< The divisor, or the SOUND_BIT_* bits. */
	uint32_t offset;  /**< First sample. */
	uint32_t length;  /**< Number of samples. */
	uint16_t period;  /**< Color clocks per sample. */
	int16_t	 volume;  /**< 0..64 as asked for. */
	uint16_t cycles;  /**< Times to play, 0 for ever. */
} plat__SoundEvent;

/**
 * An Amiga channel as the renderer sees it.
 */
typedef struct plat__channel_tag {
	bool	 active;   /**< A sample is playing. */
	uint32_t offset;   /**< First sample. */
	uint32_t length;   /**< Number of samples. */
	uint32_t position; /**< Sample being heard, from offset. */
	uint32_t period;   /**< Color clocks per sample from the next one on. */
	uint32_t counter;  /**< Color clocks left of the current sample. */
	int32_t	 volume;   /**< 0..64. */
	uint16_t cycles;   /**< Rounds left, 0 for ever. */
} plat__Channel;

/**
 * The high-pass of one side.
 */
typedef struct plat__sound_side_tag {
	int32_t lastInput; /**< Last raw level. */
	int32_t highPass;  /**< Level without DC. */
} plat__SoundSide;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static uint64_t plat__soundSteps(
	uint64_t nanoseconds
);

static uint64_t plat__soundNow(void);

static void plat__soundAdvance(
	uint64_t now
);

static uint64_t plat__soundColorClock(void);

static void plat__soundPost(
	uint8_t	 kind,
	uint16_t value
);

static void plat__channelPost(
	plat__SoundEvent * pEvent
);

static void plat__soundQueue(
	const plat__SoundEvent * pEvent,
	uint64_t				 now
);

static void plat__soundApply(
	const plat__SoundEvent * pEvent
);

static void plat__channelApply(
	const plat__SoundEvent * pEvent
);

static uint32_t plat__soundUntilEvent(
	uint32_t steps
);

static uint32_t plat__soundNextSteps(void);

static uint32_t plat__soundHalfPeriod(void);

static int16_t plat__soundSample(void);

static int32_t plat__channelRun(
	plat__Channel * pChannel,
	uint32_t		clocks
);

static int16_t plat__soundFilterSide(
	plat__SoundSide * pSide,
	int32_t			  input
);

static void plat__channelsFrame(
	int16_t * pFrame
);

static void SDLCALL plat__soundCallback(
	void *			  pUserData,
	SDL_AudioStream * pStream,
	int				  additional,
	int				  total
);

static void plat__soundWriteU32(
	uint8_t * pBytes,
	uint32_t  value
);

static void plat__soundFinishWav(void);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/**
 * The audio stream, or NULL when there is no sound device. Its lock
 * protects everything below that the audio thread uses.
 */
static SDL_AudioStream * plat__soundStream;

static bool plat__soundOverflowed; /**< Queue overflow already reported. */

/**
 * The sound clock in steps since the platform started. Only the game's
 * thread uses it.
 */
static uint64_t plat__soundClock;

static bool		plat__soundTimed; /**< Changes happen at plat__soundTime. */
static uint64_t plat__soundTime;  /**< Set by plat_soundSetTime, in steps. */

/**
 * Renderer's clock minus sound clock, in steps.
 */
static int64_t plat__soundOffset;

static uint64_t plat__soundLastTime; /**< Time of the newest event. */

/**
 * The queued changes, a ring buffer in time order.
 */
static plat__SoundEvent plat__soundEvents[SOUND_QUEUE_SIZE];

static int plat__soundTail;	 /**< Oldest queued event. */
static int plat__soundCount; /**< Queued events. */

static uint64_t plat__soundRendered;		/**< Steps rendered so far. */
static uint32_t plat__soundStepRest;		/**< Fraction of a step, 1/48000. */
static uint32_t plat__soundDivisor = 65536; /**< Channel 2 divisor, 2... */
static uint32_t plat__soundCounter = 32768; /**< Steps left of this half. */
static bool		plat__soundGate;			/**< Port 61h bit 0. */
static bool		plat__soundEnable;			/**< Port 61h bit 1. */
static bool		plat__soundOutput = true;	/**< Output of channel 2. */
static int32_t	plat__soundLastInput;		/**< Filter: last raw level. */
static int32_t	plat__soundHighPass;		/**< Filter: level without DC. */
static int32_t	plat__soundLowPass;			/**< Filter: muffled level. */

/**
 * The Amiga's sample memory, or NULL while the PC speaker plays.
 */
static const int8_t * plat__pChannelSamples;

static uint32_t		   plat__channelSize;			  /**< Bytes of samples. */
static uint32_t		   plat__channelClock;			  /**< Clocks a second. */
static uint64_t		   plat__channelTimeRest;		  /**< Part of a clock. */
static plat__Channel   plat__channels[PLAT_CHANNELS]; /**< The channels. */
static plat__SoundSide plat__soundSides[SOUND_SIDES]; /**< Filters. */

/**
 * Side each channel is heard on: 0 left, 1 right.
 */
static const uint8_t plat__channelSides[PLAT_CHANNELS] = { 0, 1, 1, 0 };

static FILE *	plat__pSoundWav;	 /**< Recording, or NULL. */
static uint32_t plat__soundWavBytes; /**< Sample bytes recorded. */
static FILE *	plat__pSoundLog;	 /**< Log of the changes, or NULL. */

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Open the sound device and start playing (silence at first).
 *
 * \retval	true	Sound is played.
 * \retval	false	No sound device; the reason is logged. The plat_sound*
 * 					calls still work and keep their timing.
 *
 ******************************************************************************/
bool plat_soundOpen(void) {
	SDL_AudioSpec format = {
		.format = SDL_AUDIO_S16,
		.channels = 1,
		.freq = SOUND_SAMPLE_HZ,
	};

	if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
		SDL_LogWarn(LOG_APP, "no sound: %s", SDL_GetError());
		return false;
	}

	plat__soundStream = SDL_OpenAudioDeviceStream(
		SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
		&format,
		plat__soundCallback,
		NULL
	);

	if (!plat__soundStream) {
		SDL_LogWarn(LOG_APP, "no sound: %s", SDL_GetError());
		return false;
	}

	SDL_ResumeAudioStreamDevice(plat__soundStream);

	return true;
}

/** ****************************************************************************
 *
 * \brief	Stop playing, close the sound device and finish the files of
 * 			plat_soundRecord and plat_soundLog.
 *
 ******************************************************************************/
void plat_soundClose(void) {
	if (plat__soundStream) {
		SDL_DestroyAudioStream(plat__soundStream);
		plat__soundStream = NULL;
	}

	plat__soundFinishWav();
	plat__pChannelSamples = NULL;

	if (plat__pSoundLog) {
		fclose(plat__pSoundLog);
		plat__pSoundLog = NULL;
	}
}

/** ****************************************************************************
 *
 * \brief	Stop the sound while the player is in another app.
 *
 * \param	paused			true to stop it, false to go on.
 *
 * \details	The queued changes stay. plat__soundQueue corrects the clocks
 * 			with the first change after the pause.
 *
 ******************************************************************************/
void plat_soundPause(
	bool paused
) {
	if (!plat__soundStream) {
		return;
	}

	if (paused) {
		SDL_PauseAudioStreamDevice(plat__soundStream);
	} else {
		SDL_ResumeAudioStreamDevice(plat__soundStream);
	}
}

/** ****************************************************************************
 *
 * \brief	Set the divisor of the timer chip's channel 2, the pitch of
 * 			the speaker.
 *
 * \param	divisor			The tone is PLAT_SOUND_HZ / divisor Hz; 0 means
 * 							65536.
 *
 * \details	As on the chip, the running half wave is finished at the old
 * 			pitch.
 *
 ******************************************************************************/
void plat_soundSetDivisor(
	uint16_t divisor
) {
	plat__soundPost(SOUND_KIND_DIVISOR, divisor);
}

/** ****************************************************************************
 *
 * \brief	Set the two speaker bits of port 61h.
 *
 * \param	gate			Bit 0: channel 2 counts, so it makes its square
 * 							wave. When off, its output rests high.
 * \param	enable			Bit 1: the channel's output reaches the speaker.
 * 							With the gate off this moves the speaker
 * 							directly: true pushes it out, false lets go.
 *
 ******************************************************************************/
void plat_soundSetSpeaker(
	bool gate,
	bool enable
) {
	uint16_t bits = 0;

	if (gate) {
		bits |= SOUND_BIT_GATE;
	}

	if (enable) {
		bits |= SOUND_BIT_ENABLE;
	}

	plat__soundPost(SOUND_KIND_SPEAKER, bits);
}

/** ****************************************************************************
 *
 * \brief	Play Amiga sound from now on: four sample channels in stereo
 * 			instead of the speaker.
 *
 * \param	pSamples		Sample memory, 8 bits signed. It is not copied and
 * 							must stay until plat_shutdown.
 * \param	size			Number of samples.
 * \param	clockHz			The Amiga's color clock: PLAT_CHANNEL_NTSC_HZ or
 * 							PLAT_CHANNEL_PAL_HZ.
 *
 * \details	Call before plat_soundRecord and plat_soundLog, whose files
 * 			depend on it. Changes of the speaker are ignored afterwards.
 * 			Before this call the plat_channel* calls do nothing.
 *
 ******************************************************************************/
void plat_channelsOpen(
	const int8_t * pSamples,
	uint32_t	   size,
	uint32_t	   clockHz
) {
	SDL_AudioSpec format = {
		.format = SDL_AUDIO_S16,
		.channels = SOUND_SIDES,
		.freq = SOUND_SAMPLE_HZ,
	};

	if (plat__soundStream) {
		SDL_LockAudioStream(plat__soundStream);

		if (!SDL_SetAudioStreamFormat(plat__soundStream, &format, NULL)) {
			SDL_LogWarn(LOG_APP, "no stereo sound: %s", SDL_GetError());
			SDL_UnlockAudioStream(plat__soundStream);
			SDL_DestroyAudioStream(plat__soundStream);
			plat__soundStream = NULL;
		}
	}

	plat__channelSize = size;
	plat__channelClock = clockHz;
	plat__pChannelSamples = pSamples;

	if (plat__soundStream) {
		SDL_UnlockAudioStream(plat__soundStream);
	}
}

/** ****************************************************************************
 *
 * \brief	Start a sample on an Amiga channel, in place of what it plays.
 *
 * \param	channel			0..3; 0 and 3 are left, 1 and 2 right.
 * \param	offset			First sample in the sample memory.
 * \param	length			Number of samples. Paula plays words, so an odd
 * 							last sample is left out.
 * \param	period			Color clocks per sample, 0 means 65536.
 * \param	volume			0..64; more is 64.
 * \param	cycles			How often to play it, 0 for ever.
 *
 ******************************************************************************/
void plat_channelStart(
	int		 channel,
	uint32_t offset,
	uint32_t length,
	uint16_t period,
	int16_t	 volume,
	uint16_t cycles
) {
	plat__SoundEvent event = {
		.kind = SOUND_KIND_START,
		.channel = (uint8_t)channel,
		.offset = offset,
		.length = length,
		.period = period,
		.volume = volume,
		.cycles = cycles,
	};

	plat__channelPost(&event);
}

/** ****************************************************************************
 *
 * \brief	Change the pitch and the volume of an Amiga channel.
 *
 * \param	channel			0..3.
 * \param	period			Color clocks per sample, from the next sample on.
 * \param	volume			0..64, at once.
 *
 * \details	Does nothing on a channel that plays no sample, like the
 * 			original's ADCMD_PERVOL.
 *
 ******************************************************************************/
void plat_channelSet(
	int		 channel,
	uint16_t period,
	int16_t	 volume
) {
	plat__SoundEvent event = {
		.kind = SOUND_KIND_SET,
		.channel = (uint8_t)channel,
		.period = period,
		.volume = volume,
	};

	plat__channelPost(&event);
}

/** ****************************************************************************
 *
 * \brief	Change only the volume of an Amiga channel.
 *
 * \param	channel			0..3.
 * \param	volume			0..64, at once.
 *
 ******************************************************************************/
void plat_channelSetVolume(
	int		channel,
	int16_t volume
) {
	plat__SoundEvent event = {
		.kind = SOUND_KIND_VOLUME,
		.channel = (uint8_t)channel,
		.volume = volume,
	};

	plat__channelPost(&event);
}

/** ****************************************************************************
 *
 * \brief	Stop an Amiga channel.
 *
 * \param	channel			0..3.
 *
 ******************************************************************************/
void plat_channelStop(
	int channel
) {
	plat__SoundEvent event = {
		.kind = SOUND_KIND_STOP,
		.channel = (uint8_t)channel,
	};

	plat__channelPost(&event);
}

/** ****************************************************************************
 *
 * \brief	Move the sound clock ahead: the changes that follow happen
 * 			this much later.
 *
 * \param	steps			Time in steps of 1 / PLAT_SOUND_HZ seconds.
 *
 * \details	Does not wait. A caller that makes sound in a loop of changes
 * 			and delays must wait itself while plat_soundAhead is large,
 * 			so the sound does not run away from the game.
 *
 ******************************************************************************/
void plat_soundDelay(
	uint32_t steps
) {
	uint64_t now = plat__soundNow();

	if (plat__soundClock < now) {
		plat__soundClock = now;
	}

	plat__soundClock += steps;
}

/** ****************************************************************************
 *
 * \brief	How far the sound clock is ahead of real time.
 *
 * \return	Steps of 1 / PLAT_SOUND_HZ seconds; 0 when plat_soundDelay has
 * 			not moved it ahead or real time has caught up.
 *
 ******************************************************************************/
uint32_t plat_soundAhead(void) {
	uint64_t now = plat__soundNow();

	if (plat__soundClock <= now) {
		return 0;
	}

	return (uint32_t)(plat__soundClock - now);
}

/** ****************************************************************************
 *
 * \brief	Say when the changes of the sound that follow happen, instead
 * 			of now.
 *
 * \param	nanoseconds		The time on the clock of plat_ticksNs, usually a
 * 							little in the past.
 *
 * \details	For a timer whose handler runs later than it was due: its
 * 			changes keep the timer's rhythm. A change never comes before
 * 			one that was already made. Ends with plat_soundEndTime.
 *
 ******************************************************************************/
void plat_soundSetTime(
	uint64_t nanoseconds
) {
	plat__soundTime = plat__soundSteps(nanoseconds);
	plat__soundTimed = true;
}

/** ****************************************************************************
 *
 * \brief	The changes of the sound that follow happen now again.
 *
 ******************************************************************************/
void plat_soundEndTime(void) {
	plat__soundTimed = false;
}

/** ****************************************************************************
 *
 * \brief	Record the sound played from now on as a WAV file (16 bits,
 * 			48000 Hz, mono or in Amiga mode stereo), for tests.
 *
 * \param	pPath			File to write.
 *
 * \retval	true	Recording.
 * \retval	false	The file could not be created, or there is no sound
 * 					device (the reason is logged).
 *
 * \details	The file is complete after plat_shutdown.
 *
 ******************************************************************************/
bool plat_soundRecord(
	const char * pPath
) {
	uint8_t header[SOUND_WAV_HEADER] = { 0 };

	if (!plat__soundStream) {
		SDL_LogError(LOG_APP, "no sound device, nothing to record");
		return false;
	}

	FILE * pFile = fopen(pPath, "wb");

	if (!pFile) {
		SDL_LogError(LOG_APP, "cannot create %s", pPath);
		return false;
	}

	/* The sizes are filled in by plat__soundFinishWav. */
	fwrite(header, 1, sizeof header, pFile);

	SDL_LockAudioStream(plat__soundStream);
	plat__pSoundWav = pFile;
	plat__soundWavBytes = 0;
	SDL_UnlockAudioStream(plat__soundStream);

	return true;
}

/** ****************************************************************************
 *
 * \brief	Write every change of the sound from now on to a text file,
 * 			to compare the port's sound with the original as numbers.
 *
 * \param	pPath			File to write.
 *
 * \retval	true	Logging.
 * \retval	false	The file could not be created (logged).
 *
 * \details	One line per change: the sound clock in steps, a tab, "D" and
 * 			the divisor or "P" and the port 61h bits (1 gate, 2 enable).
 *
 * 			With the Amiga's channels it is the list of
 * 			tools/AmigaSound.java: a line of names, then the color clock,
 * 			the caller (always "-"), the kind (S start, P period and
 * 			volume, V volume, E end), the channel, offset and length (hex),
 * 			period, volume and cycles.
 *
 ******************************************************************************/
bool plat_soundLog(
	const char * pPath
) {
	plat__pSoundLog = fopen(pPath, "w");

	if (!plat__pSoundLog) {
		SDL_LogError(LOG_APP, "cannot create %s", pPath);
		return false;
	}

	if (plat__pChannelSamples) {
		fprintf(
			plat__pSoundLog,
			"cck\tcaller\tkind\tchannel\toffset\tlength\tperiod\t"
			"volume\tcycles\n"
		);
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Convert a time to steps of the sound clock.
 *
 * \param	nanoseconds		Time since the platform started.
 *
 * \return	Steps of 1 / PLAT_SOUND_HZ seconds.
 *
 ******************************************************************************/
static uint64_t plat__soundSteps(
	uint64_t nanoseconds
) {
	/* Whole seconds and the rest separately: no overflow. */
	uint64_t seconds = nanoseconds / SDL_NS_PER_SECOND;
	uint64_t rest = nanoseconds % SDL_NS_PER_SECOND;

	return seconds * PLAT_SOUND_HZ + rest * PLAT_SOUND_HZ / SDL_NS_PER_SECOND;
}

/** ****************************************************************************
 *
 * \brief	Real or simulated time on the sound clock.
 *
 * \return	Steps of 1 / PLAT_SOUND_HZ seconds since the platform started.
 *
 ******************************************************************************/
static uint64_t plat__soundNow(void) {
	return plat__soundSteps(plat_ticksNs());
}

/** ****************************************************************************
 *
 * \brief	Move the sound clock to the time of the next change.
 *
 * \param	now				The time from plat__soundNow.
 *
 * \details	That is now, or the time of plat_soundSetTime. The clock never
 * 			goes back, so the changes stay in order.
 *
 ******************************************************************************/
static void plat__soundAdvance(
	uint64_t now
) {
	uint64_t time = plat__soundTimed ? plat__soundTime : now;

	if (plat__soundClock < time) {
		plat__soundClock = time;
	}
}

/** ****************************************************************************
 *
 * \brief	The sound clock in the Amiga's color clocks, for the log.
 *
 * \return	Color clocks since the platform started.
 *
 ******************************************************************************/
static uint64_t plat__soundColorClock(void) {
	uint64_t seconds = plat__soundClock / PLAT_SOUND_HZ;
	uint64_t rest = plat__soundClock % PLAT_SOUND_HZ;

	return seconds * plat__channelClock +
		rest * plat__channelClock / PLAT_SOUND_HZ;
}

/** ****************************************************************************
 *
 * \brief	Stamp a change of the speaker with the sound clock, log and
 * 			queue it.
 *
 * \param	kind			SOUND_KIND_DIVISOR or SOUND_KIND_SPEAKER.
 * \param	value			The divisor, or the SOUND_BIT_* bits.
 *
 ******************************************************************************/
static void plat__soundPost(
	uint8_t	 kind,
	uint16_t value
) {
	uint64_t now = plat__soundNow();

	if (plat__pChannelSamples) {
		/* The Amiga has no such speaker. */
		return;
	}

	plat__soundAdvance(now);

	if (plat__pSoundLog) {
		fprintf(
			plat__pSoundLog,
			"%llu\t%c\t%u\n",
			(unsigned long long)plat__soundClock,
			kind == SOUND_KIND_DIVISOR ? 'D' : 'P',
			(unsigned)value
		);
	}

	plat__SoundEvent event = { .kind = kind, .value = value };

	plat__soundQueue(&event, now);
}

/** ****************************************************************************
 *
 * \brief	Check a change of an Amiga channel, log and queue it.
 *
 * \param	pEvent			The change without its time.
 *
 * \details	The log has the values as they were given.
 *
 ******************************************************************************/
static void plat__channelPost(
	plat__SoundEvent * pEvent
) {
	static const char letters[] = "DPSPVE";

	uint64_t now = plat__soundNow();

	if (!plat__pChannelSamples || pEvent->channel >= PLAT_CHANNELS) {
		return;
	}

	plat__soundAdvance(now);

	if (plat__pSoundLog) {
		fprintf(
			plat__pSoundLog,
			"%llu\t-\t%c\t%u\t%04x\t%04x\t%u\t%d\t%u\n",
			(unsigned long long)plat__soundColorClock(),
			letters[pEvent->kind],
			(unsigned)pEvent->channel,
			(unsigned)pEvent->offset,
			(unsigned)pEvent->length,
			(unsigned)pEvent->period,
			(int)pEvent->volume,
			(unsigned)pEvent->cycles
		);
	}

	pEvent->length &= ~(uint32_t)1;

	if (pEvent->kind == SOUND_KIND_START &&
		(pEvent->length == 0 || pEvent->offset >= plat__channelSize ||
		 pEvent->length > plat__channelSize - pEvent->offset)) {
		/* Not in the sample memory: only stop what is playing. */
		pEvent->kind = SOUND_KIND_STOP;
	}

	plat__soundQueue(pEvent, now);
}

/** ****************************************************************************
 *
 * \brief	Queue a change for the renderer at the sound clock's time.
 *
 * \param	pEvent			The change; its time is not used.
 * \param	now				The time from plat__soundNow.
 *
 * \details	The renderer's clock runs with the sound device, ahead of real
 * 			time by what is buffered. The offset between the two clocks
 * 			is corrected whenever a change made now would already be in
 * 			the rendered past, or would wait too long. A change whose
 * 			time has passed (plat_soundSetTime) counts from that time, so
 * 			the sound falls behind far enough to keep its rhythm.
 *
 ******************************************************************************/
static void plat__soundQueue(
	const plat__SoundEvent * pEvent,
	uint64_t				 now
) {
	if (!plat__soundStream) {
		return;
	}

	bool overflow = false;

	SDL_LockAudioStream(plat__soundStream);

	uint64_t from = plat__soundClock < now ? plat__soundClock : now;
	int64_t	 lead = (int64_t)from + plat__soundOffset -
		(int64_t)plat__soundRendered;

	if (lead < 0 || lead > (int64_t)SOUND_MAX_LEAD) {
		plat__soundOffset += (int64_t)SOUND_MARGIN - lead;
	}

	uint64_t time = (uint64_t)((int64_t)plat__soundClock + plat__soundOffset);

	if (time < plat__soundLastTime) {
		/* The offset went back: keep the queue in order. */
		time = plat__soundLastTime;
	}

	plat__soundLastTime = time;

	if (plat__soundCount == SOUND_QUEUE_SIZE) {
		/* Make room: the oldest change happens early. */
		plat__soundApply(&plat__soundEvents[plat__soundTail]);
		plat__soundTail = (plat__soundTail + 1) % SOUND_QUEUE_SIZE;
		plat__soundCount--;
		overflow = true;
	}

	int head = (plat__soundTail + plat__soundCount) % SOUND_QUEUE_SIZE;

	plat__soundEvents[head] = *pEvent;
	plat__soundEvents[head].time = time;
	plat__soundCount++;

	SDL_UnlockAudioStream(plat__soundStream);

	if (overflow && !plat__soundOverflowed) {
		plat__soundOverflowed = true;
		SDL_LogWarn(LOG_APP, "sound queue full, timing is off");
	}
}

/** ****************************************************************************
 *
 * \brief	Make a queued change in the emulated timer chip and port, or
 * 			in an Amiga channel.
 *
 * \param	pEvent			The change.
 *
 * \details	Channel 2 runs in mode 3 (square wave): a new divisor counts
 * 			from the next half wave on; while the gate is off the counter
 * 			stands and the output is high; switching the gate on starts a
 * 			new wave.
 *
 ******************************************************************************/
static void plat__soundApply(
	const plat__SoundEvent * pEvent
) {
	if (pEvent->kind >= SOUND_KIND_START) {
		plat__channelApply(pEvent);
		return;
	}

	if (pEvent->kind == SOUND_KIND_DIVISOR) {
		plat__soundDivisor = pEvent->value;

		if (plat__soundDivisor == 0) {
			plat__soundDivisor = 65536;
		}

		if (plat__soundDivisor < 2) {
			/* 1 is not allowed in mode 3. */
			plat__soundDivisor = 2;
		}

		return;
	}

	bool gate = (pEvent->value & SOUND_BIT_GATE) != 0;

	plat__soundEnable = (pEvent->value & SOUND_BIT_ENABLE) != 0;

	if (gate != plat__soundGate) {
		plat__soundGate = gate;
		plat__soundOutput = true;
		plat__soundCounter = plat__soundHalfPeriod();
	}
}

/** ****************************************************************************
 *
 * \brief	Make a queued change in an Amiga channel.
 *
 * \param	pEvent			The change, SOUND_KIND_START or higher.
 *
 * \details	A new volume is heard at once, a new period from the next
 * 			sample on.
 *
 ******************************************************************************/
static void plat__channelApply(
	const plat__SoundEvent * pEvent
) {
	plat__Channel * pChannel = &plat__channels[pEvent->channel];

	if (pEvent->kind == SOUND_KIND_STOP) {
		pChannel->active = false;
		return;
	}

	if (pEvent->kind != SOUND_KIND_START && !pChannel->active) {
		return;
	}

	pChannel->volume = SDL_clamp(pEvent->volume, 0, SOUND_MAX_VOLUME);

	if (pEvent->kind == SOUND_KIND_VOLUME) {
		return;
	}

	pChannel->period = pEvent->period ? pEvent->period : SOUND_MAX_PERIOD;

	if (pEvent->kind == SOUND_KIND_START) {
		pChannel->active = true;
		pChannel->offset = pEvent->offset;
		pChannel->length = pEvent->length;
		pChannel->position = 0;
		pChannel->counter = pChannel->period;
		pChannel->cycles = pEvent->cycles;
	}
}

/** ****************************************************************************
 *
 * \brief	Make the queued changes that are due.
 *
 * \param	steps			Steps wanted.
 *
 * \return	Steps that can be rendered before the next change, at most
 * 			the steps wanted.
 *
 ******************************************************************************/
static uint32_t plat__soundUntilEvent(
	uint32_t steps
) {
	while (plat__soundCount > 0) {
		const plat__SoundEvent * pEvent = &plat__soundEvents[plat__soundTail];

		if (pEvent->time > plat__soundRendered) {
			uint64_t until = pEvent->time - plat__soundRendered;

			return until < steps ? (uint32_t)until : steps;
		}

		plat__soundApply(pEvent);
		plat__soundTail = (plat__soundTail + 1) % SOUND_QUEUE_SIZE;
		plat__soundCount--;
	}

	return steps;
}

/** ****************************************************************************
 *
 * \brief	Length of the next sample to render.
 *
 * \return	Steps, 24 or 25: the rest stays below SOUND_SAMPLE_HZ.
 *
 ******************************************************************************/
static uint32_t plat__soundNextSteps(void) {
	plat__soundStepRest += PLAT_SOUND_HZ;

	uint32_t steps = plat__soundStepRest / SOUND_SAMPLE_HZ;

	plat__soundStepRest %= SOUND_SAMPLE_HZ;

	return steps;
}

/** ****************************************************************************
 *
 * \brief	Length of the half wave channel 2 starts now.
 *
 * \return	Steps: half the divisor; with an odd divisor the high half is
 * 			one step longer than the low half.
 *
 ******************************************************************************/
static uint32_t plat__soundHalfPeriod(void) {
	if (plat__soundOutput) {
		return (plat__soundDivisor + 1) / 2;
	}

	return plat__soundDivisor / 2;
}

/** ****************************************************************************
 *
 * \brief	Render the next sample.
 *
 * \return	The sample.
 *
 * \details	Runs the emulated chip through the steps the sample covers (24
 * 			or 25), making the queued changes at their times, and counts
 * 			the steps with the speaker on. That share is the raw level.
 * 			A high-pass (about 30 Hz) removes its constant part, so a
 * 			speaker held on is silent after a click, and a low-pass
 * 			(about 5 kHz, and nothing at half the sample rate) rounds
 * 			the edges, so the 25 kHz tone the game leaves playing
 * 			between its sounds is next to silent.
 *
 ******************************************************************************/
static int16_t plat__soundSample(void) {
	uint32_t steps = plat__soundNextSteps();
	uint32_t remaining = steps;
	uint32_t high = 0;

	while (remaining > 0) {
		uint32_t run = plat__soundUntilEvent(remaining);

		if (plat__soundGate && plat__soundCounter < run) {
			run = plat__soundCounter;
		}

		if (plat__soundEnable && plat__soundOutput) {
			high += run;
		}

		plat__soundRendered += run;
		remaining -= run;

		if (plat__soundGate) {
			plat__soundCounter -= run;

			if (plat__soundCounter == 0) {
				plat__soundOutput = !plat__soundOutput;
				plat__soundCounter = plat__soundHalfPeriod();
			}
		}
	}

	/* Levels are kept times 256 for the filters. steps is 24 or 25. */
	// NOLINTNEXTLINE(clang-analyzer-core.DivideZero)
	int32_t input = (int32_t)(high * (SOUND_AMPLITUDE * 256) / steps);

	int32_t lastLowPass = plat__soundLowPass;

	plat__soundHighPass = plat__soundHighPass * 255 / 256 + input -
		plat__soundLastInput;
	plat__soundLastInput = input;
	plat__soundLowPass += (plat__soundHighPass - plat__soundLowPass) / 2;

	/* The mean of two samples removes what is left near 24 kHz. */
	return (int16_t)((plat__soundLowPass + lastLowPass) / 512);
}

/** ****************************************************************************
 *
 * \brief	Play an Amiga channel for some time.
 *
 * \param	pChannel		The channel.
 * \param	clocks			Color clocks.
 *
 * \return	Its level (sample times volume), summed over the color clocks.
 *
 ******************************************************************************/
static int32_t plat__channelRun(
	plat__Channel * pChannel,
	uint32_t		clocks
) {
	int32_t sum = 0;

	while (clocks > 0 && pChannel->active) {
		uint32_t run = SDL_min(clocks, pChannel->counter);
		int32_t	 sample =
			plat__pChannelSamples[pChannel->offset + pChannel->position];

		sum += sample * pChannel->volume * (int32_t)run;
		clocks -= run;
		pChannel->counter -= run;

		if (pChannel->counter > 0) {
			continue;
		}

		pChannel->counter = pChannel->period;
		pChannel->position++;

		if (pChannel->position < pChannel->length) {
			continue;
		}

		pChannel->position = 0;

		if (pChannel->cycles == 1) {
			pChannel->active = false;
		} else if (pChannel->cycles > 1) {
			pChannel->cycles--;
		}
	}

	return sum;
}

/** ****************************************************************************
 *
 * \brief	Filter one side of the Amiga's sound.
 *
 * \param	pSide			State of the side's filters.
 * \param	input			The raw level, times 256.
 *
 * \return	The sample.
 *
 * \details	Removes the constant part. There is no low-pass: the game turns
 * 			the switched filter (the power LED) off at its start (23:00ee),
 * 			and Copperline's output is flat to 10 kHz then. A real Amiga
 * 			500 also has a fixed one at about 4.4 kHz, left out here.
 *
 ******************************************************************************/
static int16_t plat__soundFilterSide(
	plat__SoundSide * pSide,
	int32_t			  input
) {
	pSide->highPass += input - pSide->lastInput -
		pSide->highPass / SOUND_CHANNEL_HIGH;
	pSide->lastInput = input;

	return (int16_t)SDL_clamp(pSide->highPass / 256, -32768, 32767);
}

/** ****************************************************************************
 *
 * \brief	Render the next sample of both sides from the Amiga's channels.
 *
 * \param	pFrame			Where to store the left and the right sample.
 *
 * \details	Each output sample is the mean over the time it covers (about
 * 			75 color clocks), so changes and sample steps between two
 * 			output samples are heard at their exact times.
 *
 ******************************************************************************/
static void plat__channelsFrame(
	int16_t * pFrame
) {
	int32_t	 sums[SOUND_SIDES] = { 0 };
	uint32_t remaining = plat__soundNextSteps();
	uint32_t covered = 0;

	while (remaining > 0) {
		uint32_t run = plat__soundUntilEvent(remaining);

		plat__channelTimeRest += (uint64_t)run * plat__channelClock;

		uint32_t clocks = (uint32_t)(plat__channelTimeRest / PLAT_SOUND_HZ);

		plat__channelTimeRest %= PLAT_SOUND_HZ;

		for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
			sums[plat__channelSides[channel]] +=
				plat__channelRun(&plat__channels[channel], clocks);
		}

		covered += clocks;
		plat__soundRendered += run;
		remaining -= run;
	}

	for (int side = 0; side < SOUND_SIDES; side++) {
		int32_t input = covered > 0
			? sums[side] * (SOUND_CHANNEL_GAIN * 256) / (int32_t)covered
			: 0;

		pFrame[side] = plat__soundFilterSide(&plat__soundSides[side], input);
	}
}

/** ****************************************************************************
 *
 * \brief	SDL asks for more sound: render it.
 *
 * \param	pUserData		Not used.
 * \param	pStream			The audio stream; SDL holds its lock.
 * \param	additional		Bytes needed now.
 * \param	total			Bytes wanted in the stream; not used.
 *
 * \details	Runs in SDL's audio thread.
 *
 ******************************************************************************/
static void SDLCALL plat__soundCallback(
	void *			  pUserData,
	SDL_AudioStream * pStream,
	int				  additional,
	int				  total
) {
	static int16_t samples[SOUND_CHUNK * SOUND_SIDES];

	bool amiga = plat__pChannelSamples != NULL;
	int	 frameSize = (int)sizeof samples[0] * (amiga ? SOUND_SIDES : 1);
	int	 needed = (additional + frameSize - 1) / frameSize;

	(void)pUserData;
	(void)total;

	while (needed > 0) {
		int count = needed < SOUND_CHUNK ? needed : SOUND_CHUNK;
		int bytes = count * frameSize;

		for (int index = 0; index < count; index++) {
			if (amiga) {
				plat__channelsFrame(&samples[(ptrdiff_t)index * SOUND_SIDES]);
			} else {
				samples[index] = plat__soundSample();
			}
		}

		SDL_PutAudioStreamData(pStream, samples, bytes);

		if (plat__pSoundWav) {
			/* The PC is little-endian, like WAV. */
			fwrite(samples, 1, (size_t)bytes, plat__pSoundWav);
			plat__soundWavBytes += (uint32_t)bytes;
		}

		needed -= count;
	}
}

/** ****************************************************************************
 *
 * \brief	Store a 32-bit number, low byte first.
 *
 * \param	pBytes			Where to store the 4 bytes.
 * \param	value			The number.
 *
 ******************************************************************************/
static void plat__soundWriteU32(
	uint8_t * pBytes,
	uint32_t  value
) {
	for (int index = 0; index < 4; index++) {
		pBytes[index] = (uint8_t)(value >> (8 * index));
	}
}

/** ****************************************************************************
 *
 * \brief	Write the header of the recording and close it.
 *
 * \details	Call only after the audio stream is gone.
 *
 ******************************************************************************/
static void plat__soundFinishWav(void) {
	uint8_t	 header[SOUND_WAV_HEADER];
	uint32_t channels = plat__pChannelSamples ? SOUND_SIDES : 1;

	if (!plat__pSoundWav) {
		return;
	}

	/* WAV tags are bytes without a terminator. */
	// NOLINTNEXTLINE(bugprone-not-null-terminated-result)
	memcpy(header, "RIFF", 4);
	plat__soundWriteU32(header + 4, plat__soundWavBytes + 36);
	// NOLINTNEXTLINE(bugprone-not-null-terminated-result)
	memcpy(header + 8, "WAVEfmt ", 8);
	plat__soundWriteU32(header + 16, 16);

	/* PCM (1) and the number of channels. */
	plat__soundWriteU32(header + 20, 1 | channels << 16);
	plat__soundWriteU32(header + 24, SOUND_SAMPLE_HZ);
	plat__soundWriteU32(header + 28, SOUND_SAMPLE_HZ * 2 * channels);

	/* Bytes per sample frame, 16 bits per sample. */
	plat__soundWriteU32(header + 32, 2 * channels | 16 << 16);
	// NOLINTNEXTLINE(bugprone-not-null-terminated-result)
	memcpy(header + 36, "data", 4);
	plat__soundWriteU32(header + 40, plat__soundWavBytes);

	fseek(plat__pSoundWav, 0, SEEK_SET);
	fwrite(header, 1, sizeof header, plat__pSoundWav);
	fclose(plat__pSoundWav);
	plat__pSoundWav = NULL;
}
