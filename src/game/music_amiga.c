/** ****************************************************************************
 *
 * \file	music_amiga.c
 *
 * \brief	Amiga mode: the samples of the sound and the music's player.
 *
 * \details	The Amiga game plays 8-bit samples (hunks 16 and 21) through
 * 			audio.device, music and effects alike. All of them are in one
 * 			block of memory made of two files, whose address the original
 * 			keeps in 57:50f4; the port passes offsets into it to the
 * 			platform's channels. The music's notes are rows of four
 * 			channels, played by a timer of their own. See docs/amiga.md,
 * 			A9.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/music.h"

#include <stdlib.h>
#include <string.h>

#include "dos/dos.h"
#include "game/amiga.h"
#include "game/random.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define MUSIC_AMIGA_DISK			 1			 /**< Disk with the files. */
#define MUSIC_AMIGA_WAVE_0			 "srl0.wave" /**< Samples, part 1. */
#define MUSIC_AMIGA_WAVE_1			 "srl1.wave" /**< Samples, part 2. */
#define MUSIC_AMIGA_FILE			 "srl.ins"	 /**< The instruments. */
#define MUSIC_AMIGA_WAVE_START		 0x9374		 /**< Start of part 2. */
#define MUSIC_AMIGA_SIZE			 0xfdb4		 /**< Bytes of both parts. */
#define MUSIC_AMIGA_MAXIMUM			 13			 /**< Instruments at most. */
#define MUSIC_AMIGA_RECORD			 10			 /**< Bytes per instrument. */

#define MUSIC_AMIGA_ENVELOPE_FILE	 "srl.env" /**< The envelopes. */
#define MUSIC_AMIGA_ENVELOPE_SIZE	 16		   /**< Words per envelope. */
#define MUSIC_AMIGA_ENVELOPE_WORDS	 (11 * 16) /**< Words of all envelopes. */
#define MUSIC_AMIGA_RATES			 8		   /**< First rate in one. */

#define MUSIC_AMIGA_TUNE_FILE		 "msr.note" /**< The notes. */
#define MUSIC_AMIGA_TUNE_BYTES		 0x2800		/**< Room for them (hunk 17). */
#define MUSIC_AMIGA_TUNES			 4			/**< Tunes in the file. */
#define MUSIC_AMIGA_RANDOM_TUNES	 3			/**< 57:50fe: all but 4. */

#define MUSIC_AMIGA_DATA			 57		/**< Hunk of the constants. */
#define MUSIC_AMIGA_PERIODS			 0x3ae4 /**< Periods of an octave. */
#define MUSIC_AMIGA_RACE_INSTRUMENTS 0x3704 /**< Of the last tune. */
#define MUSIC_AMIGA_RACE_VOLUMES	 0x370c /**< Of the last tune. */

#define MUSIC_AMIGA_LATCH			 35000 /**< Timer steps per interrupt. */
#define MUSIC_AMIGA_RACE_LATCH		 42000 /**< The same for the last tune. */
#define MUSIC_AMIGA_IDLE_LATCH		 43000 /**< The same without music. */
#define MUSIC_AMIGA_CUE_INSTRUMENT	 6	   /**< Of the opening's notes. */
#define MUSIC_AMIGA_CUE_VOLUME		 50
#define MUSIC_AMIGA_TEMPO			 1000 /**< Steps per unit in tunes. */
#define MUSIC_AMIGA_ROW_TICKS		 2	  /**< Interrupts per row. */
#define MUSIC_AMIGA_FIRST_WAIT		 2	  /**< Rows before a tune starts. */
#define MUSIC_AMIGA_TRANSPOSE		 0x54 /**< Added to the notes at first. */
#define MUSIC_AMIGA_FULL			 15	  /**< Volume before any music. */
#define MUSIC_AMIGA_LEVEL			 9	  /**< Volume of the music, of 15. */
#define MUSIC_AMIGA_OCTAVES			 10	  /**< Octave of the period table. */
#define MUSIC_AMIGA_LOOPS			 5	  /**< Loops per channel. */

#define MUSIC_AMIGA_NOTES			 100  /**< Bytes below are notes. */
#define MUSIC_AMIGA_REST			 0x90 /**< Command: rest. */
#define MUSIC_AMIGA_NEXT_TUNE		 0x95 /**< Command: go on with a tune. */
#define MUSIC_AMIGA_END				 0xa0 /**< Command: end of the music. */
#define MUSIC_AMIGA_SILENT_PERIOD	 128  /**< Period of a silent channel. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * A channel of the music.
 */
typedef struct music__amiga_channel_tag {
	size_t	 position;						/**< 57:50a4: next note. */
	size_t	 loopStarts[MUSIC_AMIGA_LOOPS]; /**< 57:64dc: loop starts. */
	int16_t	 loopCounts[MUSIC_AMIGA_LOOPS]; /**< 57:655a: rounds left. */
	int16_t	 nextInstrument;				/**< 57:6534: for notes to come. */
	int16_t	 nextVolume;					/**< 57:653c: the same. */
	int16_t	 wait;							/**< 57:6544: rows to wait. */
	int16_t	 instrument;					/**< 57:64cc +0: of the note. */
	int16_t	 volume;						/**< +2: volume of the note. */
	uint16_t period;						/**< +4: color clocks a sample. */
	int16_t	 step;							/**< +6: envelope part, 0 none. */
	int16_t	 level;							/**< +8: volume reached. */
	int16_t	 pause;							/**< +10: interrupts to wait. */
	int16_t	 heard;							/**< 57:3b1c: last volume set. */
	bool	 started;						/**< 57:3aaa: sample started. */
	bool	 lent;							/**< 57:3668: an effect has it. */
} music__AmigaChannel;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static bool music__amigaLoadSamples(void);

static bool music__amigaLoadInstruments(void);

static bool music__amigaReadSamples(
	const char * pName,
	size_t		 start,
	size_t		 size
);

static bool music__amigaLoadEnvelopes(void);

static bool music__amigaLoadTunes(void);

static void music__amigaRestart(void);

static void music__amigaStartTimer(void);

static void music__amigaInterrupt(void);

static void music__amigaRow(void);

static uint8_t music__amigaNext(
	music__AmigaChannel * pChannel
);

static void music__amigaCommand(
	uint8_t code,
	int		channel
);

static void music__amigaRepeat(
	music__AmigaChannel * pChannel,
	uint8_t				  value
);

static void music__amigaNote(
	int		channel,
	int16_t instrument,
	int16_t note,
	int16_t volume
);

static int16_t music__amigaNotePeriod(
	int		 channel,
	int16_t	 instrument,
	uint16_t period,
	int16_t	 volume
);

static int16_t music__amigaLevel(
	int16_t part,
	int16_t volume
);

static int16_t music__amigaEnvelopeWord(
	int envelope,
	int word
);

static void music__amigaEnvelope(
	int channel
);

static void music__amigaEnvelopeStep(
	int		channel,
	int		part,
	int16_t change
);

static void music__amigaEnvelopeSlow(
	int channel,
	int part
);

static void music__amigaEnvelopeSet(
	int channel
);

static void music__amigaSetVolume(
	int		channel,
	int16_t volume
);

static uint16_t music__amigaReadU16(
	const uint8_t * pBytes
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/**
 * The samples of both files (57:50f4), or NULL.
 */
static int8_t * music__pAmigaSamples;

/**
 * The instruments (57:5268).
 */
static music_AmigaInstrument music__amigaInstruments[MUSIC_AMIGA_MAXIMUM];

static int music__amigaInstrumentCount; /**< Instruments in the file. */

/**
 * The envelopes (57:5108), 16 words each: eight volumes, eight rates.
 */
static int16_t music__amigaEnvelopes[MUSIC_AMIGA_ENVELOPE_WORDS];

/**
 * The notes of all tunes (hunk 17).
 */
static uint8_t music__amigaTuneData[MUSIC_AMIGA_TUNE_BYTES];

static size_t music__amigaTuneSize; /**< Bytes of notes, 0 without music. */

/**
 * Where the channels of each tune start (57:50b4).
 */
static size_t music__amigaTunes[MUSIC_AMIGA_TUNES][PLAT_CHANNELS];

static music__AmigaChannel music__amigaChannels[PLAT_CHANNELS];

static bool music__amigaDisabled;  /**< No music at all (--no-music). */
static int	music__amigaWanted;	   /**< Tune to start next, 0 any. */
static bool music__amigaPal;	   /**< The timer runs on the PAL clock. */
static bool music__amigaTimerRuns; /**< 57:3a9c: the timer was started. */
static bool music__amigaTimerBusy; /**< 57:3b24: it has something to do. */

static bool		music__amigaOn;			/**< 57:3672: music on (key M). */
static bool		music__amigaAllowed;	/**< 57:3673: music allowed here. */
static bool		music__amigaPlaying;	/**< 57:6552: a tune plays. */
static bool		music__amigaMuted;		/**< 57:3670: all sound off (Ctrl). */
static int16_t	music__amigaTune;		/**< 57:50fc: tune, from 0. */
static int16_t	music__amigaScale;		/**< 57:6530: volume, 15 is full. */
static int16_t	music__amigaRowTick;	/**< 57:6554: interrupts in the row. */
static int16_t	music__amigaRowTicks;	/**< 57:6556: interrupts per row. */
static int16_t	music__amigaTranspose;	/**< 57:6558: added to the notes. */
static uint16_t music__amigaLatch;		/**< 57:6582: the timer's latch. */
static uint16_t music__amigaSavedLatch; /**< 57:52ea: it before a stop. */

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Load the Amiga's sound files and switch the platform's sound to
 * 			the Amiga's channels.
 *
 * \param	pal				PAL Amiga: the channels run on its slower clock.
 *
 * \retval	true	Loaded.
 * \retval	false	A file is missing (logged). The game is silent then.
 *
 * \details	Port of SoundInit (16:01ee) without the audio.device. The
 * 			volume and the latch are those of SoundInitState (16:00da).
 *
 ******************************************************************************/
bool music_amigaLoad(
	bool pal
) {
	if (!music__amigaLoadSamples() || !music__amigaLoadInstruments() ||
		!music__amigaLoadEnvelopes() || !music__amigaLoadTunes()) {
		plat_log("no Amiga sound");
		return false;
	}

	music__amigaPal = pal;
	music__amigaScale = MUSIC_AMIGA_FULL;
	music__amigaLatch = MUSIC_AMIGA_IDLE_LATCH;
	plat_channelsOpen(
		music__pAmigaSamples,
		MUSIC_AMIGA_SIZE,
		pal ? PLAT_CHANNEL_PAL_HZ : PLAT_CHANNEL_NTSC_HZ
	);

	return true;
}

/** ****************************************************************************
 *
 * \brief	Free the samples. Call after plat_shutdown, which ends their
 * 			use.
 *
 ******************************************************************************/
void music_amigaUnload(void) {
	dos_intervalStop();
	free(music__pAmigaSamples);
	music__pAmigaSamples = NULL;
	music__amigaInstrumentCount = 0;
	music__amigaTuneSize = 0;
}

/** ****************************************************************************
 *
 * \brief	An instrument of the music.
 *
 * \param	index			Its number, from 0.
 *
 * \return	The instrument, or NULL when there is none with this number.
 *
 ******************************************************************************/
const music_AmigaInstrument * music_amigaInstrument(
	int index
) {
	if (index < 0 || index >= music__amigaInstrumentCount) {
		return NULL;
	}

	return &music__amigaInstruments[index];
}

/** ****************************************************************************
 *
 * \brief	Load the samples.
 *
 * \retval	true	Loaded.
 * \retval	false	No memory or a file is missing.
 *
 * \details	Port of SoundLoadSamples (16:0000).
 *
 ******************************************************************************/
static bool music__amigaLoadSamples(void) {
	free(music__pAmigaSamples);
	music__pAmigaSamples = calloc(MUSIC_AMIGA_SIZE, 1);

	if (!music__pAmigaSamples) {
		return false;
	}

	return music__amigaReadSamples(
			   MUSIC_AMIGA_WAVE_0,
			   0,
			   MUSIC_AMIGA_WAVE_START
		   ) &&
		music__amigaReadSamples(
			   MUSIC_AMIGA_WAVE_1,
			   MUSIC_AMIGA_WAVE_START,
			   MUSIC_AMIGA_SIZE - MUSIC_AMIGA_WAVE_START
		);
}

/** ****************************************************************************
 *
 * \brief	Read one file of samples into the sample memory.
 *
 * \param	pName			The file.
 * \param	start			Where its first sample goes.
 * \param	size			Samples to take at most.
 *
 * \retval	true	Read.
 * \retval	false	The file is missing.
 *
 * \details	Port of AudioReadSamples (21:05c0).
 *
 ******************************************************************************/
static bool music__amigaReadSamples(
	const char * pName,
	size_t		 start,
	size_t		 size
) {
	size_t			fileSize = 0;
	const uint8_t * pFile = amiga_loadFile(pName, MUSIC_AMIGA_DISK, &fileSize);

	if (!pFile) {
		return false;
	}

	memcpy(
		music__pAmigaSamples + start,
		pFile,
		fileSize < size ? fileSize : size
	);
	plat_freeFile(pFile);

	return true;
}

/** ****************************************************************************
 *
 * \brief	Load the instruments.
 *
 * \retval	true	Loaded.
 * \retval	false	The file is missing.
 *
 * \details	Port of the instrument part of SoundLoadInstruments (16:0068)
 * 			and AudioReadInstruments (21:04ee).
 *
 ******************************************************************************/
static bool music__amigaLoadInstruments(void) {
	size_t			size = 0;
	const uint8_t * pFile =
		amiga_loadFile(MUSIC_AMIGA_FILE, MUSIC_AMIGA_DISK, &size);

	if (!pFile) {
		return false;
	}

	int count = 0;

	while (count < MUSIC_AMIGA_MAXIMUM &&
		   ((size_t)count + 1) * MUSIC_AMIGA_RECORD <= size) {
		const uint8_t * pRecord = pFile + (size_t)count * MUSIC_AMIGA_RECORD;

		music_AmigaInstrument * pInstrument = &music__amigaInstruments[count];
		uint32_t				start = music__amigaReadU16(pRecord + 4) == 0
						   ? 0
						   : MUSIC_AMIGA_WAVE_START;

		pInstrument->envelope = music__amigaReadU16(pRecord);
		pInstrument->cycles = music__amigaReadU16(pRecord + 2);
		pInstrument->length = music__amigaReadU16(pRecord + 6);
		pInstrument->offset = start + music__amigaReadU16(pRecord + 8);
		count++;
	}

	plat_freeFile(pFile);
	music__amigaInstrumentCount = count;

	return count > 0;
}

/** ****************************************************************************
 *
 * \brief	Load the envelopes of the instruments.
 *
 * \retval	true	Loaded.
 * \retval	false	The file is missing.
 *
 * \details	Port of the envelope part of AudioReadInstruments (21:04ee).
 *
 ******************************************************************************/
static bool music__amigaLoadEnvelopes(void) {
	size_t			size = 0;
	const uint8_t * pFile =
		amiga_loadFile(MUSIC_AMIGA_ENVELOPE_FILE, MUSIC_AMIGA_DISK, &size);

	if (!pFile) {
		return false;
	}

	memset(music__amigaEnvelopes, 0, sizeof music__amigaEnvelopes);

	for (size_t word = 0;
		 word < MUSIC_AMIGA_ENVELOPE_WORDS && word * 2 + 2 <= size;
		 word++) {
		music__amigaEnvelopes[word] =
			(int16_t)music__amigaReadU16(pFile + word * 2);
	}

	plat_freeFile(pFile);

	return true;
}

/** ****************************************************************************
 *
 * \brief	Load the tunes and find where their channels start.
 *
 * \retval	true	Loaded.
 * \retval	false	The file is missing or cut.
 *
 * \details	Port of SoundLoadTunes (16:008c) and MusicReadTunes
 * 			(21:096c). A channel ends with 0xff, a tune with 0xef after
 * 			the last channel's end.
 *
 ******************************************************************************/
static bool music__amigaLoadTunes(void) {
	size_t			size = 0;
	const uint8_t * pFile =
		amiga_loadFile(MUSIC_AMIGA_TUNE_FILE, MUSIC_AMIGA_DISK, &size);

	if (!pFile) {
		return false;
	}

	if (size > MUSIC_AMIGA_TUNE_BYTES) {
		size = MUSIC_AMIGA_TUNE_BYTES;
	}

	memcpy(music__amigaTuneData, pFile, size);
	plat_freeFile(pFile);
	music__amigaTuneSize = 0;

	size_t position = 0;

	for (int tune = 0; tune < MUSIC_AMIGA_TUNES; tune++) {
		music__amigaTunes[tune][0] = position;

		for (int channel = 1; channel <= PLAT_CHANNELS; channel++) {
			while (position < size && music__amigaTuneData[position] != 0xff) {
				position++;
			}

			position++;

			if (position >= size) {
				return false;
			}

			if (music__amigaTuneData[position] == 0xef) {
				position++;
				break;
			}

			if (channel < PLAT_CHANNELS) {
				music__amigaTunes[tune][channel] = position;
			}
		}
	}

	music__amigaTuneSize = size;

	return true;
}

/** ****************************************************************************
 *
 * \brief	Keep the music off for the rest of the run (--no-music).
 *
 * \details	Not in the original. No tune starts, no number is drawn for
 * 			one, and the music's switches stay off.
 *
 ******************************************************************************/
void music_amigaDisable(void) {
	music__amigaDisabled = true;
}

/** ****************************************************************************
 *
 * \brief	Choose the tune that starts next (--tune).
 *
 * \param	tune			1..3 in place of the random one, 4 the tune after
 * 							a race.
 *
 * \details	Not in the original. The random number is drawn all the same.
 *
 ******************************************************************************/
void music_amigaSetTune(
	int tune
) {
	music__amigaWanted = tune;
}

/** ****************************************************************************
 *
 * \brief	Start one of the three tunes at random.
 *
 * \details	Port of MusicStartRandom (16:124e), called at the end of the
 * 			opening and after the hall of fame.
 *
 ******************************************************************************/
void music_amigaStartRandom(void) {
	if (music__amigaDisabled) {
		return;
	}

	int wanted = music__amigaWanted;

	music__amigaWanted = 0;
	music__amigaAllowed = true;
	music__amigaOn = true;
	music__amigaRowTicks = MUSIC_AMIGA_ROW_TICKS;
	music__amigaScale = MUSIC_AMIGA_LEVEL;
	music__amigaLatch = MUSIC_AMIGA_LATCH;
	music__amigaTranspose = MUSIC_AMIGA_TRANSPOSE;
	music__amigaTune = random_amigaSound(MUSIC_AMIGA_RANDOM_TUNES);

	if (wanted == MUSIC_AMIGA_TUNES) {
		music_amigaStartRace();

		return;
	}

	if (wanted > 0) {
		music__amigaTune = (int16_t)(wanted - 1);
	}

	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		music__amigaChannels[channel].position =
			music__amigaTunes[music__amigaTune][channel];
	}

	music__amigaRestart();
	music__amigaPlaying = true;
	music__amigaStartTimer();
}

/** ****************************************************************************
 *
 * \brief	Start the tune that plays after beating the King.
 *
 * \details	Port of MusicStartRace (16:12be). The instruments and volumes
 * 			are in 57:3704 and 57:370c; this tune does not set them.
 *
 ******************************************************************************/
void music_amigaStartRace(void) {
	if (music__amigaDisabled) {
		return;
	}

	music__amigaAllowed = true;
	music__amigaOn = true;
	music__amigaLatch = MUSIC_AMIGA_RACE_LATCH;
	music__amigaRowTicks = MUSIC_AMIGA_ROW_TICKS;
	music__amigaTranspose = MUSIC_AMIGA_TRANSPOSE;

	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		music__AmigaChannel * pChannel = &music__amigaChannels[channel];
		uint32_t			  offset = (uint32_t)channel * 2;

		pChannel->position = music__amigaTunes[MUSIC_AMIGA_TUNES - 1][channel];
		pChannel->nextInstrument = (int16_t)amiga_readU16(
			MUSIC_AMIGA_DATA, MUSIC_AMIGA_RACE_INSTRUMENTS + offset
		);
		pChannel->nextVolume = (int16_t)amiga_readU16(
			MUSIC_AMIGA_DATA, MUSIC_AMIGA_RACE_VOLUMES + offset
		);
	}

	music__amigaRestart();
	music__amigaPlaying = true;
	music__amigaStartTimer();
}

/** ****************************************************************************
 *
 * \brief	Stop the music, to go on later from the same place.
 *
 * \details	Port of MusicStop (16:119a). The channels fall silent, but
 * 			their samples run on. The timer keeps running and only looks
 * 			at the envelopes.
 *
 ******************************************************************************/
void music_amigaStop(void) {
	if (!music__amigaOn || !music__amigaPlaying) {
		return;
	}

	music__amigaPlaying = false;

	if (music__amigaLatch != MUSIC_AMIGA_IDLE_LATCH) {
		music__amigaSavedLatch = music__amigaLatch;
		music__amigaLatch = MUSIC_AMIGA_IDLE_LATCH;
	}

	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		music__amigaChannels[channel].step = 0;
		music__amigaSetVolume(channel, 0);
	}
}

/** ****************************************************************************
 *
 * \brief	Let the music go on, if it is on, allowed and stopped.
 *
 * \details	Port of MusicResume (16:11f4). It also sets 57:3660, but not
 * 			57:3668, so a lent channel still plays no notes.
 *
 ******************************************************************************/
void music_amigaResume(void) {
	if (!music__amigaOn || !music__amigaAllowed || music__amigaPlaying) {
		return;
	}

	music__amigaLatch = music__amigaSavedLatch;

	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		music__amigaChannels[channel].step = 0;
	}

	music__amigaPlaying = true;
}

/** ****************************************************************************
 *
 * \brief	Turn the music on or off for the player.
 *
 * \details	The garage's button in MainLoop (48:09ae) and the M key in the
 * 			input handler (22:0000), which calls it only where music is
 * 			allowed.
 *
 ******************************************************************************/
void music_amigaToggle(void) {
	if (music__amigaDisabled) {
		return;
	}

	if (music__amigaOn) {
		music_amigaStop();
		music__amigaOn = false;
	} else {
		music__amigaOn = true;
		music_amigaResume();
	}
}

/** ****************************************************************************
 *
 * \brief	Say whether music may play from here on.
 *
 * \param	allowed			The new value of 57:3673. Without it the music
 * 							stands still. music_amigaResume starts it again.
 *
 ******************************************************************************/
void music_amigaAllow(
	bool allowed
) {
	music__amigaAllowed = allowed && !music__amigaDisabled;
}

/** ****************************************************************************
 *
 * \brief	Whether music may play here.
 *
 * \return	The byte at 57:3673.
 *
 ******************************************************************************/
bool music_amigaAllowed(void) {
	return music__amigaAllowed;
}

/** ****************************************************************************
 *
 * \brief	Whether the player has the music on.
 *
 * \return	The byte at 57:3672.
 *
 ******************************************************************************/
bool music_amigaOn(void) {
	return music__amigaOn;
}

/** ****************************************************************************
 *
 * \brief	Whether a tune plays now.
 *
 * \return	The word at 57:6552.
 *
 ******************************************************************************/
bool music_amigaPlaying(void) {
	return music__amigaPlaying;
}

/** ****************************************************************************
 *
 * \brief	Sound a note of the opening on two channels.
 *
 * \param	first			Channel, 0..3.
 * \param	second			The other channel, one step of the period lower.
 * \param	period			Color clocks per sample on the first.
 *
 * \details	Port of OpeningNoteMiddle, High and Low (16:023c, 0292, 02e6)
 * 			with NoteStartEnvelope (21:0638). The envelope ends the note,
 * 			so the timer runs although no tune plays.
 *
 ******************************************************************************/
void music_amigaCue(
	int		 first,
	int		 second,
	uint16_t period
) {
	const int channels[] = { first, second };

	if (!music_amigaInstrument(MUSIC_AMIGA_CUE_INSTRUMENT)) {
		return;
	}

	for (int index = 0; index < 2; index++) {
		music__AmigaChannel * pChannel = &music__amigaChannels[channels[index]];

		pChannel->level = music__amigaNotePeriod(
			channels[index],
			MUSIC_AMIGA_CUE_INSTRUMENT,
			(uint16_t)(period + index),
			MUSIC_AMIGA_CUE_VOLUME
		);
		pChannel->pause = 0;
		pChannel->step = 1;
	}

	music__amigaStartTimer();
}

/** ****************************************************************************
 *
 * \brief	Silence the music for a scene with sounds of its own.
 *
 * \return	Whether music was allowed, for music_amigaRelease.
 *
 * \details	The start of DrawCar (33:0778) and TireChangeAnimation
 * 			(33:0d84).
 *
 ******************************************************************************/
bool music_amigaHold(void) {
	bool allowed = music__amigaAllowed;

	music__amigaAllowed = false;
	music_amigaStop();

	return allowed;
}

/** ****************************************************************************
 *
 * \brief	End what music_amigaHold began.
 *
 * \param	allowed			What music_amigaHold returned.
 *
 * \details	The end of DrawCar (33:0778) and TireChangeAnimation
 * 			(33:0d84).
 *
 ******************************************************************************/
void music_amigaRelease(
	bool allowed
) {
	music__amigaAllowed = allowed;
	music_amigaResume();
}

/** ****************************************************************************
 *
 * \brief	Lend a channel to an effect or give it back to the music.
 *
 * \param	channel			0..3.
 * \param	lent			True to lend it.
 *
 * \details	Port of MusicLendChannel (16:01a8). The note on a lent
 * 			channel ends, the next ones are left out. The original has
 * 			two flags, 57:3668 and its opposite 57:3660.
 *
 ******************************************************************************/
void music_amigaLend(
	int	 channel,
	bool lent
) {
	music__amigaChannels[channel].lent = lent;

	if (lent) {
		music__amigaChannels[channel].step = 0;
	}
}

/** ****************************************************************************
 *
 * \brief	Turn all sound off or back on (Ctrl).
 *
 * \param	muted			The new value of 57:3670.
 *
 * \details	Port of AudioMute (21:03ec). The music plays on unheard.
 *
 ******************************************************************************/
void music_amigaMute(
	bool muted
) {
	music__amigaMuted = muted;

	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		plat_channelSetVolume(
			channel, muted ? 0 : music__amigaChannels[channel].heard
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Bring the channels to the start of a tune.
 *
 * \details	Port of MusicRestart (16:1146). The tunes start after two
 * 			empty rows.
 *
 ******************************************************************************/
static void music__amigaRestart(void) {
	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		music__AmigaChannel * pChannel = &music__amigaChannels[channel];

		pChannel->wait = MUSIC_AMIGA_FIRST_WAIT;

		for (int loop = 0; loop < MUSIC_AMIGA_LOOPS; loop++) {
			pChannel->loopCounts[loop] = -1;
		}
	}

	music__amigaRowTick = 0;
}

/** ****************************************************************************
 *
 * \brief	Let the timer run for the music and the envelopes.
 *
 * \details	Port of MusicStartTimer (21:0608). The first interrupt comes
 * 			at once. The timer itself is started only once.
 *
 ******************************************************************************/
static void music__amigaStartTimer(void) {
	if (music__amigaTimerBusy || music__amigaTuneSize == 0) {
		return;
	}

	if (music__amigaTimerRuns) {
		dos_intervalSetLatch(1);
	} else {
		dos_intervalStart(
			music__amigaPal ? DOS_CIA_PAL_HZ : DOS_CIA_NTSC_HZ,
			1,
			music__amigaInterrupt
		);
		music__amigaTimerRuns = true;
	}

	music__amigaTimerBusy = true;
}

/** ****************************************************************************
 *
 * \brief	One interrupt of the music's timer.
 *
 * \details	Port of MusicInterrupt (21:12e6). Every 57:6556 interrupts
 * 			there is a row of notes; the envelopes move at each one. Not
 * 			ported: the pitch table at 57:5100, which needs the flags at
 * 			57:367c that nothing in the program sets, and the request of
 * 			AudioClose (57:3aa6) to stop.
 *
 ******************************************************************************/
static void music__amigaInterrupt(void) {
	bool busy = music__amigaPlaying;

	if (music__amigaPlaying && music__amigaAllowed && music__amigaOn) {
		if (music__amigaRowTicks != 0) {
			music__amigaRowTick =
				(int16_t)(music__amigaRowTick % music__amigaRowTicks);
		}

		if (music__amigaRowTick == 0) {
			music__amigaRow();
		}

		music__amigaRowTick++;
		busy = music__amigaPlaying;
	}

	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		if (music__amigaChannels[channel].step != 0) {
			music__amigaEnvelope(channel);
			busy = true;
		}
	}

	if (busy) {
		dos_intervalSetLatch(music__amigaLatch);
	}

	music__amigaTimerBusy = busy;
}

/** ****************************************************************************
 *
 * \brief	Play the next row of the tune on all channels.
 *
 * \details	Port of MusicRow (21:0e5e). A byte below 100 is a note and
 * 			the next one its length in rows, other bytes are commands.
 * 			The code 0xa0 ends the tune, also for the channels after it.
 * 			A channel lent to an effect counts its notes unheard.
 *
 ******************************************************************************/
static void music__amigaRow(void) {
	for (int channel = 0; channel < PLAT_CHANNELS; channel++) {
		music__AmigaChannel * pChannel = &music__amigaChannels[channel];

		if (pChannel->wait != 0) {
			pChannel->wait--;
			continue;
		}

		bool done = false;

		while (!done && music__amigaPlaying) {
			uint8_t code = music__amigaNext(pChannel);

			if (code < MUSIC_AMIGA_NOTES) {
				if (!pChannel->lent) {
					music__amigaNote(
						channel,
						pChannel->nextInstrument,
						(int16_t)(music__amigaTranspose + code),
						pChannel->nextVolume
					);
					pChannel->step = 1;
					pChannel->pause = 0;
					pChannel->level = 0;
				}

				pChannel->wait = (int16_t)(music__amigaNext(pChannel) - 1);
				done = true;
			} else {
				music__amigaCommand(code, channel);
				done = code == MUSIC_AMIGA_REST;
			}
		}

		if (!music__amigaPlaying) {
			return;
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Take the next byte of a channel's notes.
 *
 * \param	pChannel		The channel.
 *
 * \return	The byte. After the end of the file 0xa0, which ends the tune
 * 			where the original would read on in its memory.
 *
 ******************************************************************************/
static uint8_t music__amigaNext(
	music__AmigaChannel * pChannel
) {
	if (pChannel->position >= music__amigaTuneSize) {
		music__amigaPlaying = false;

		return MUSIC_AMIGA_END;
	}

	return music__amigaTuneData[pChannel->position++];
}

/** ****************************************************************************
 *
 * \brief	Carry out a command of a tune.
 *
 * \param	code			The command, 100..255.
 * \param	channel			Channel whose notes have it.
 *
 * \details	Port of MusicCommand (21:0a18). All commands but the end take
 * 			one byte. The jump 0x91 depends on 57:652c in the original,
 * 			which is always 0. An unknown code skips a byte.
 *
 ******************************************************************************/
static void music__amigaCommand(
	uint8_t code,
	int		channel
) {
	music__AmigaChannel * pChannel = &music__amigaChannels[channel];

	if (code == MUSIC_AMIGA_END) {
		music__amigaPlaying = false;

		return;
	}

	if (code == MUSIC_AMIGA_NEXT_TUNE) {
		/* The first channel picks the tune, the others follow it. */
		if (channel == 0) {
			music__amigaTune = (int16_t)((music__amigaTune + 1) %
										 MUSIC_AMIGA_RANDOM_TUNES);
		}

		pChannel->position = music__amigaTunes[music__amigaTune][channel];

		return;
	}

	uint8_t value = music__amigaNext(pChannel);
	int		loop = value % MUSIC_AMIGA_LOOPS;

	switch (code) {
		case 0x80:
			pChannel->nextInstrument = value;
			break;

		case 0x81:
			pChannel->loopStarts[loop] = pChannel->position;
			break;

		case 0x82:
		case 0x91:
			pChannel->position = pChannel->loopStarts[loop];
			break;

		case 0x83:
			music__amigaRepeat(pChannel, value);
			break;

		case 0x84:
			music__amigaRowTicks = (int16_t)(music__amigaRowTicks + value);
			break;

		case 0x85:
			music__amigaRowTicks = (int16_t)(music__amigaRowTicks - value);
			break;

		case 0x86:
			music__amigaTranspose = (int16_t)(music__amigaTranspose + value);
			break;

		case 0x87:
			music__amigaTranspose = (int16_t)(music__amigaTranspose - value);
			break;

		case 0x88:
			pChannel->nextVolume = (int16_t)(pChannel->nextVolume + value);
			break;

		case 0x89:
			pChannel->nextVolume = (int16_t)(pChannel->nextVolume - value);
			break;

		case MUSIC_AMIGA_REST:
			pChannel->wait = (int16_t)(value - 1);
			break;

		case 0x92:
			music__amigaLatch =
				(uint16_t)(music__amigaLatch + value * MUSIC_AMIGA_TEMPO);
			break;

		case 0x93:
			music__amigaLatch =
				(uint16_t)(music__amigaLatch - value * MUSIC_AMIGA_TEMPO);
			break;

		case 0x94:
			music__amigaLatch = (uint16_t)(value * MUSIC_AMIGA_TEMPO);
			break;

		case 0x96:
			pChannel->nextVolume = value;
			break;

		case 0x97:
			music__amigaRowTicks = value;
			break;

		default:
			break;
	}
}

/** ****************************************************************************
 *
 * \brief	Repeat a part of a channel's notes a number of times.
 *
 * \param	pChannel		The channel.
 * \param	value			High four bits: how often to jump back, low four
 * 							bits: the loop.
 *
 * \details	Command 0x83 of MusicCommand (21:0a18). The counter is -1
 * 			outside the loop.
 *
 ******************************************************************************/
static void music__amigaRepeat(
	music__AmigaChannel * pChannel,
	uint8_t				  value
) {
	int		  loop = (value & 0xf) % MUSIC_AMIGA_LOOPS;
	int16_t * pCount = &pChannel->loopCounts[loop];

	if (*pCount == 0) {
		*pCount = -1;

		return;
	}

	*pCount = (int16_t)((*pCount > 0 ? *pCount : value >> 4) - 1);
	pChannel->position = pChannel->loopStarts[loop];
}

/** ****************************************************************************
 *
 * \brief	Start a note.
 *
 * \param	channel			0..3.
 * \param	instrument		Instrument, from 0.
 * \param	note			Note, 12 an octave.
 * \param	volume			Volume before the envelope, 0..64.
 *
 * \details	Port of NoteStart (21:06ba). The table at 57:3ae4 has the
 * 			periods of the highest octave. The volume of the start is the
 * 			step of the envelope's first part.
 *
 ******************************************************************************/
static void music__amigaNote(
	int		channel,
	int16_t instrument,
	int16_t note,
	int16_t volume
) {
	if (!music_amigaInstrument(instrument) || note < 0) {
		/* Not in the original, whose tunes have none. */
		return;
	}

	uint16_t period = amiga_readU16(
		MUSIC_AMIGA_DATA, MUSIC_AMIGA_PERIODS + (uint32_t)(note % 12) * 2
	);

	for (int octave = note / 12; octave < MUSIC_AMIGA_OCTAVES; octave++) {
		period = (uint16_t)(period * 2);
	}

	(void)music__amigaNotePeriod(channel, instrument, period, volume);
}

/** ****************************************************************************
 *
 * \brief	Start a note with a given period.
 *
 * \param	channel			0..3.
 * \param	instrument		Instrument, from 0.
 * \param	period			Color clocks per sample.
 * \param	volume			Volume before the envelope, 0..64.
 *
 * \return	The volume it starts with.
 *
 * \details	Port of NoteStartPeriod (21:0856) and the end of NoteStart.
 *
 ******************************************************************************/
static int16_t music__amigaNotePeriod(
	int		 channel,
	int16_t	 instrument,
	uint16_t period,
	int16_t	 volume
) {
	music__AmigaChannel *		  pChannel = &music__amigaChannels[channel];
	const music_AmigaInstrument * pInstrument =
		&music__amigaInstruments[instrument];

	pChannel->instrument = instrument;
	pChannel->period = period;
	pChannel->volume = volume;

	int16_t rate = music__amigaEnvelopeWord(
		pInstrument->envelope, MUSIC_AMIGA_RATES
	);

	int16_t level = music__amigaLevel((int16_t)(rate / 0x100), volume);

	music_amigaSample(
		channel,
		pInstrument->offset,
		pInstrument->length,
		period,
		level,
		pInstrument->cycles
	);

	return level;
}

/** ****************************************************************************
 *
 * \brief	A volume of an envelope for a note.
 *
 * \param	part			Volume in the envelope, 0..64.
 * \param	volume			Volume of the note, 0..64.
 *
 * \return	Their product, lowered to the level of the music (57:6530,
 * 			15 is full).
 *
 ******************************************************************************/
static int16_t music__amigaLevel(
	int16_t part,
	int16_t volume
) {
	int16_t level = (int16_t)((int16_t)(part * volume) / 0x40);

	return (int16_t)((int16_t)(level * music__amigaScale) / 15);
}

/** ****************************************************************************
 *
 * \brief	A word of an envelope.
 *
 * \param	envelope		Envelope, from 0.
 * \param	word			0..7 the volumes to reach, 8..15 how: the high
 * 							byte is the change per interrupt, else the low
 * 							byte the interrupts per change of 1. The word
 * 							before the first belongs to the envelope before.
 *
 * \return	The word, 0 outside the envelopes (57:5108).
 *
 ******************************************************************************/
static int16_t music__amigaEnvelopeWord(
	int envelope,
	int word
) {
	int index = envelope * MUSIC_AMIGA_ENVELOPE_SIZE + word;

	return index >= 0 && index < MUSIC_AMIGA_ENVELOPE_WORDS
		? music__amigaEnvelopes[index]
		: 0;
}

/** ****************************************************************************
 *
 * \brief	Move the volume of a note along its envelope.
 *
 * \param	channel			0..3.
 *
 * \details	The part of MusicInterrupt (21:12e6) for one channel. The
 * 			original divides by the volume of the note and would stop at
 * 			a volume of 0; the port takes 0 there.
 *
 ******************************************************************************/
static void music__amigaEnvelope(
	int channel
) {
	music__AmigaChannel * pChannel = &music__amigaChannels[channel];

	if (pChannel->pause != 0) {
		pChannel->pause--;

		return;
	}

	int		envelope = music__amigaInstruments[pChannel->instrument].envelope;
	int		part = pChannel->step - 1;
	int16_t rate =
		music__amigaEnvelopeWord(envelope, part + MUSIC_AMIGA_RATES);

	if (rate / 0x100 != 0) {
		int16_t change =
			music__amigaLevel((int16_t)(rate / 0x100), pChannel->volume);

		music__amigaEnvelopeStep(channel, part, (int16_t)(change | 1));

		return;
	}

	int16_t pause = 0;

	if (pChannel->volume != 0) {
		pause = (int16_t)((int16_t)((rate & 0xff) << 6) / pChannel->volume);
		pause = (int16_t)((int16_t)(pause * 15) / music__amigaScale);
	}

	pChannel->pause = pause;

	if (pause == 0) {
		music__amigaEnvelopeStep(channel, part, 0);
	} else {
		pChannel->pause--;
		music__amigaEnvelopeSlow(channel, part);
	}
}

/** ****************************************************************************
 *
 * \brief	Move the volume towards the envelope's next one.
 *
 * \param	channel			0..3.
 * \param	part			Part of the envelope, from 0.
 * \param	change			Change of the volume, 0 to reach it at once.
 *
 * \details	Port of EnvelopeStep (21:0f72). A part with the volume of the
 * 			one before holds the note.
 *
 ******************************************************************************/
static void music__amigaEnvelopeStep(
	int		channel,
	int		part,
	int16_t change
) {
	music__AmigaChannel * pChannel = &music__amigaChannels[channel];

	int		envelope = music__amigaInstruments[pChannel->instrument].envelope;
	int16_t target = music__amigaEnvelopeWord(envelope, part);
	int16_t before = music__amigaEnvelopeWord(envelope, part - 1);
	int16_t level = music__amigaLevel(target, pChannel->volume);

	if (change == 0) {
		pChannel->level = level;
	} else if (target > before) {
		if ((int16_t)(level - pChannel->level) > change) {
			pChannel->level = (int16_t)(pChannel->level + change);
		} else {
			pChannel->level = level;
			pChannel->step++;
		}
	} else if ((int16_t)(pChannel->level - level) > change) {
		pChannel->level = (int16_t)(pChannel->level - change);
	} else {
		pChannel->level = level;

		if (target != before) {
			pChannel->step++;
		}
	}

	music__amigaEnvelopeSet(channel);
}

/** ****************************************************************************
 *
 * \brief	Move the volume by one towards the envelope's next one.
 *
 * \param	channel			0..3.
 * \param	part			Part of the envelope, from 0.
 *
 * \details	Port of EnvelopeStepSlow (21:114c).
 *
 ******************************************************************************/
static void music__amigaEnvelopeSlow(
	int channel,
	int part
) {
	music__AmigaChannel * pChannel = &music__amigaChannels[channel];

	int		envelope = music__amigaInstruments[pChannel->instrument].envelope;
	int16_t target = music__amigaEnvelopeWord(envelope, part);
	int16_t before = music__amigaEnvelopeWord(envelope, part - 1);
	int16_t level = music__amigaLevel(target, pChannel->volume);

	if (target > before) {
		if (pChannel->level < level) {
			pChannel->level++;
		} else {
			pChannel->step++;
		}
	} else if (pChannel->level > level) {
		pChannel->level--;
	} else if (target != before) {
		pChannel->step++;
	}

	music__amigaEnvelopeSet(channel);
}

/** ****************************************************************************
 *
 * \brief	Give a channel the volume its envelope reached.
 *
 * \param	channel			0..3.
 *
 * \details	The common end of EnvelopeStep (21:0f72) and EnvelopeStepSlow
 * 			(21:114c). At volume 0 the note is over.
 *
 ******************************************************************************/
static void music__amigaEnvelopeSet(
	int channel
) {
	music__AmigaChannel * pChannel = &music__amigaChannels[channel];

	music_amigaSet(channel, pChannel->period, pChannel->level);

	if (pChannel->level != 0) {
		return;
	}

	pChannel->step = 0;

	if (pChannel->started) {
		music_amigaSet(channel, MUSIC_AMIGA_SILENT_PERIOD, 0);
		plat_channelStop(channel);
		pChannel->started = false;
	}
}

/** ****************************************************************************
 *
 * \brief	Start a sample on a channel.
 *
 * \param	channel			0..3.
 * \param	offset			First sample in the sample memory.
 * \param	length			Number of samples.
 * \param	period			Color clocks per sample.
 * \param	volume			0..64.
 * \param	cycles			Times to play it, 0 for ever.
 *
 * \details	Port of AudioStart (21:01e6), for the music and the effects.
 *
 ******************************************************************************/
void music_amigaSample(
	int		 channel,
	uint32_t offset,
	uint32_t length,
	uint16_t period,
	int16_t	 volume,
	uint16_t cycles
) {
	music__amigaChannels[channel].heard = volume;
	music__amigaChannels[channel].started = true;
	plat_channelStart(
		channel, offset, length, period, music__amigaMuted ? 0 : volume, cycles
	);
}

/** ****************************************************************************
 *
 * \brief	Set the pitch and the volume of a channel.
 *
 * \param	channel			0..3.
 * \param	period			Color clocks per sample.
 * \param	volume			0..64.
 *
 * \details	Port of AudioSet (21:030c).
 *
 ******************************************************************************/
void music_amigaSet(
	int		 channel,
	uint16_t period,
	int16_t	 volume
) {
	music__amigaChannels[channel].heard = volume;
	plat_channelSet(channel, period, music__amigaMuted ? 0 : volume);
}

/** ****************************************************************************
 *
 * \brief	Set only the volume of a channel.
 *
 * \param	channel			0..3.
 * \param	volume			0..64.
 *
 * \details	Port of AudioSetVolume (21:0376).
 *
 ******************************************************************************/
static void music__amigaSetVolume(
	int		channel,
	int16_t volume
) {
	music__amigaChannels[channel].heard = volume;
	plat_channelSetVolume(channel, music__amigaMuted ? 0 : volume);
}

/** ****************************************************************************
 *
 * \brief	Read a big-endian word of a file.
 *
 * \param	pBytes			Its first byte.
 *
 * \return	The word.
 *
 ******************************************************************************/
static uint16_t music__amigaReadU16(
	const uint8_t * pBytes
) {
	return (uint16_t)(pBytes[0] << 8 | pBytes[1]);
}
