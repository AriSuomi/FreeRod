/** ****************************************************************************
 *
 * \file	music_amiga.c
 *
 * \brief	Amiga mode: the samples and instruments of the sound.
 *
 * \details	The Amiga game plays 8-bit samples (hunks 16 and 21) through
 * 			audio.device, music and effects alike. All of them are in one
 * 			block of memory made of two files, whose address the original
 * 			keeps in 57:50f4; the port passes offsets into it to the
 * 			platform's channels. See docs/amiga.md, A9.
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

#include "game/amiga.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define MUSIC_AMIGA_DISK	   1		   /**< Disk with the sound files. */
#define MUSIC_AMIGA_WAVE_0	   "srl0.wave" /**< First part of the samples. */
#define MUSIC_AMIGA_WAVE_1	   "srl1.wave" /**< Second part. */
#define MUSIC_AMIGA_FILE	   "srl.ins"   /**< The instruments. */
#define MUSIC_AMIGA_WAVE_START 0x9374	   /**< Where the second part starts. */
#define MUSIC_AMIGA_SIZE	   0xfdb4	   /**< Bytes of both parts. */
#define MUSIC_AMIGA_MAXIMUM	   13		   /**< Instruments at most. */
#define MUSIC_AMIGA_RECORD	   10		   /**< Bytes per instrument. */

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

static bool music__amigaLoadSamples(void);

static bool music__amigaLoadInstruments(void);

static bool music__amigaReadSamples(
	const char * pName,
	size_t		 start,
	size_t		 size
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
 * \details	Port of the file part of SoundInit (16:01ee). The tunes are
 * 			not loaded yet.
 *
 ******************************************************************************/
bool music_amigaLoad(
	bool pal
) {
	if (!music__amigaLoadSamples() || !music__amigaLoadInstruments()) {
		plat_log("no Amiga sound");
		return false;
	}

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
	free(music__pAmigaSamples);
	music__pAmigaSamples = NULL;
	music__amigaInstrumentCount = 0;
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
 * 			and AudioReadInstruments (21:04ee). The envelopes are not
 * 			loaded yet.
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
