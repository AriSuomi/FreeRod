/** ****************************************************************************
 *
 * \file	exe.c
 *
 * \brief	Initialized data of the original program, read from Sr.exe.
 *
 * \details	Sr.exe is packed with Microsoft EXEPACK. exe_load unpacks it
 * 			(as tools/Unexepack.java does), copies the data segment into a
 * 			64 KB buffer and the font into its own table, and releases the
 * 			rest. In Amiga mode the buffer is built from the Amiga program
 * 			instead (game/amigads.c); there is no load image and no font.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/exe.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game/amiga.h"
#include "game/amigads.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define EXE_FILE "Sr.exe" /**< The original program. */

/**
 * Paragraph of the data segment in the load image. Ghidra loads the image
 * at segment 1000 and shows the data segment as 4e96.
 */
#define EXE_DATA_PARAGRAPH 0x3e96

#define EXE_DATA_SIZE	   0x10000L /**< A whole segment. */
#define EXE_FONT_SEGMENT   0x6a2a	/**< DS offset: segment of the font. */
#define EXE_CHECK_OFFSET   0x4aff	/**< DS offset of a known text. */
#define EXE_CHECK_TEXT	   "What"	/**< Start of that text. */
#define EXE_FIRST_GLYPH	   0x20		/**< Character of glyph 0. */

#define EXE_HEADER_SIZE	   0x1c /**< Bytes of the MZ header used. */
#define EXE_PACK_HEADER	   16	/**< Bytes of the EXEPACK header used. */
#define EXE_COMMAND_FILL   0xb0 /**< EXEPACK: repeat one byte. */
#define EXE_COMMAND_COPY   0xb2 /**< EXEPACK: copy bytes. */
#define EXE_COMMAND_MASK   0xfe /**< Command without the last-block bit. */
#define EXE_COMMAND_LAST   0x01 /**< Bit of the last block. */
#define EXE_SKIP_VARIANT   0x12 /**< Entry IP of stubs with a skip length. */
#define EXE_FONT_BYTES	   (EXE_FONT_GLYPHS * EXE_GLYPH_BYTES)

#define EXE_COVER_FAR_MAX  512 /**< Far regions the coverage keeps. */
#define EXE_COVER_LINE	   48  /**< Room for one line of the coverage. */
#define EXE_COVER_HEADER   4   /**< Lines of the coverage besides regions. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * How a byte of the data segment was used first (--ds-coverage).
 */
typedef enum exe__access_tag {
	EXE_ACCESS_NONE = 0, /**< Not used yet. */
	EXE_ACCESS_WRITE,	 /**< Stored before it was read. */
	EXE_ACCESS_WORD,	 /**< Read as part of a 16-bit value. */
	EXE_ACCESS_LONG,	 /**< Read as part of a 32-bit value. */
	EXE_ACCESS_TEXT,	 /**< Read as part of a text. */
	EXE_ACCESS_POINTER,	 /**< Reached through exe_data (read or stored). */
	EXE_ACCESS_CHANGED	 /**< When saving: a pointer byte that changed. */
} exe__Access;

/**
 * Bytes of another segment read through exe_far or exe_glyph.
 */
typedef struct exe__far_region_tag {
	uint16_t segment; /**< Segment as the data segment holds it. */
	uint16_t offset;  /**< Offset in that segment. */
	uint16_t length;  /**< Bytes read. */
} exe__FarRegion;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static uint16_t exe__fileU16(
	const uint8_t * pBytes
);

static uint8_t * exe__unpack(
	const uint8_t * pFile,
	long			fileSize,
	long *			pImageSize
);

static bool exe__decompress(
	uint8_t * pBuffer,
	long	  packedSize,
	long	  imageSize
);

static void exe__cover(
	uint16_t	offset,
	long		length,
	exe__Access access
);

static void exe__coverFar(
	uint16_t segment,
	uint16_t offset,
	uint16_t length
);

static exe__Access exe__coverKind(
	long offset
);

static int exe__compareFar(
	const void * pLeft,
	const void * pRight
);

static void exe__saveCoverage(void);

static bool exe__loadAmiga(void);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

static uint8_t * exe__pData; /**< Copy of the data segment, 64 KB. */

static uint16_t exe__fontSegment; /**< Segment of the font in the image. */

static const char * exe__pCoveragePath; /**< --ds-coverage file, or NULL. */
static uint8_t *	exe__pFirstAccess;	/**< exe__Access of each DS byte. */
static uint8_t *	exe__pInitial;		/**< The data segment at the start. */

static exe__FarRegion * exe__pFarRegions; /**< Far reads, unsorted. */
static int				exe__farCount;	  /**< Entries used. */
static bool				exe__farFull;	  /**< More were left out. */

/** Names of exe__Access in the coverage file. */
static const char * const exe__accessNames[] = {
	"none",
	"write",
	"word",
	"long",
	"text",
	"pointer",
	"pointer-changed",
};

static uint8_t * exe__pImage;	 /**< The unpacked load image, for exe_far. */
static long		 exe__imageSize; /**< Its size in bytes. */

/**
 * The font: for each character 0x20..0x7a its width in pixels and 8 rows
 * of pixels, leftmost pixel in bit 7.
 */
static uint8_t exe__font[EXE_FONT_BYTES];

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Read Sr.exe and keep its load image, data segment and font.
 *
 * \retval	true	The data is available.
 * \retval	false	Sr.exe is missing or is not the expected program; the
 * 					reason is logged.
 *
 * \details	In Amiga mode (amiga_rules) the data segment is built from the
 * 			Amiga program instead; Sr.exe is not read. In mixed mode
 * 			amigads_addLooks lays the Amiga's looks over the PC's data.
 *
 ******************************************************************************/
bool exe_load(void) {
	if (amiga_rules()) {
		return exe__loadAmiga();
	}

	size_t			fileSize;
	const uint8_t * pFile = plat_loadFile(PLAT_FOLDER_PC, EXE_FILE, &fileSize);

	if (!pFile) {
		plat_log("cannot read %s", EXE_FILE);
		return false;
	}

	long	  imageSize = 0;
	uint8_t * pImage = exe__unpack(pFile, (long)fileSize, &imageSize);

	plat_freeFile(pFile);

	if (!pImage) {
		plat_log("%s is not the EXEPACK-packed game program", EXE_FILE);
		return false;
	}

	long dataStart = EXE_DATA_PARAGRAPH * 16L;
	long checkEnd = dataStart + EXE_FONT_SEGMENT + 2;
	bool usable = imageSize >= checkEnd;

	if (usable) {
		const uint8_t * pCheck = pImage + dataStart + EXE_CHECK_OFFSET;

		usable = memcmp(pCheck, EXE_CHECK_TEXT, strlen(EXE_CHECK_TEXT)) == 0;
	}

	long fontStart = 0;

	if (usable) {
		const uint8_t * pSegment = pImage + dataStart + EXE_FONT_SEGMENT;

		exe__fontSegment = exe__fileU16(pSegment);
		fontStart = exe__fontSegment * 16L;
		usable = fontStart + EXE_FONT_BYTES <= imageSize;
	}

	exe__pData = usable ? calloc(1, EXE_DATA_SIZE) : NULL;

	if (!exe__pData) {
		plat_log("%s is not the expected version of the game", EXE_FILE);
		free(pImage);
		return false;
	}

	long initialized = imageSize - dataStart;

	if (initialized > EXE_DATA_SIZE) {
		initialized = EXE_DATA_SIZE;
	}

	memcpy(exe__pData, pImage + dataStart, (size_t)initialized);
	memcpy(exe__font, pImage + fontStart, EXE_FONT_BYTES);
	exe__pImage = pImage;
	exe__imageSize = imageSize;

	if (amiga_looks()) {
		int problems = amigads_addLooks(exe__pData);

		if (problems > 0) {
			plat_log("Amiga data: %d regions not filled", problems);
		}
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Write the data segment as it is now to a file.
 *
 * \param	pPath			The file.
 *
 * \retval	true	Written.
 * \retval	false	No data segment, or the file could not be written.
 *
 * \details	For checks of the Amiga mode: the image it builds against the
 * 			PC one (--ds-dump).
 *
 ******************************************************************************/
bool exe_dumpData(
	const char * pPath
) {
	return exe__pData && plat_writeFile(pPath, exe__pData, EXE_DATA_SIZE);
}

/** ****************************************************************************
 *
 * \brief	Inspect the segment for a test dump without recording reads.
 *
 * \return	The loaded segment, or NULL before loading.
 *
 ******************************************************************************/
const uint8_t * exe_peekData(void) {
	return exe__pData;
}

/** ****************************************************************************
 *
 * \brief	Release the data read by exe_load.
 *
 ******************************************************************************/
void exe_unload(void) {
	if (exe__pFirstAccess) {
		exe__saveCoverage();
	}

	free(exe__pFirstAccess);
	free(exe__pInitial);
	free(exe__pFarRegions);
	exe__pFirstAccess = NULL;
	exe__pInitial = NULL;
	exe__pFarRegions = NULL;
	free(exe__pData);
	free(exe__pImage);
	exe__pData = NULL;
	exe__pImage = NULL;
	exe__imageSize = 0;
}

/** ****************************************************************************
 *
 * \brief	Address of constant data in another segment of the game.
 *
 * \param	segment			Segment as the data segment holds it (a paragraph
 * 							of the load image; Ghidra shows it 0x1000
 * 							higher).
 * \param	offset			Offset in that segment.
 * \param	length			Bytes that will be read.
 *
 * \return	Pointer into the load image, NULL when the bytes are not all
 * 			in it. The image is as Sr.exe holds it: what the game stores
 * 			in its data segment later is only in exe_data.
 *
 ******************************************************************************/
const uint8_t * exe_far(
	uint16_t segment,
	uint16_t offset,
	uint16_t length
) {
	long start = segment * 16L + offset;

	if (exe__pImage == NULL || start + length > exe__imageSize) {
		return NULL;
	}

	exe__coverFar(segment, offset, length);

	return exe__pImage + start;
}

/** ****************************************************************************
 *
 * \brief	Address of a byte of the game's data segment.
 *
 * \param	offset			DS offset in Sr_unpacked.exe.
 *
 * \return	Pointer into the copy of the data segment. Offsets past the
 * 			initialized data are zero until something is stored there.
 *
 ******************************************************************************/
uint8_t * exe_data(
	uint16_t offset
) {
	exe__cover(offset, 1, EXE_ACCESS_POINTER);

	return exe__pData + offset;
}

/** ****************************************************************************
 *
 * \brief	A zero-terminated text of the game's data segment.
 *
 * \param	offset			DS offset of the text.
 *
 * \return	The text.
 *
 ******************************************************************************/
const char * exe_text(
	uint16_t offset
) {
	if (exe__pFirstAccess) {
		long end = offset;

		while (end < EXE_DATA_SIZE - 1 && exe__pData[end] != 0) {
			end++;
		}

		exe__cover(offset, end - offset + 1, EXE_ACCESS_TEXT);
	}

	return (const char *)(exe__pData + offset);
}

/** ****************************************************************************
 *
 * \brief	Read a 16-bit value of the data segment.
 *
 * \param	offset			DS offset of the value.
 *
 * \return	The value.
 *
 ******************************************************************************/
uint16_t exe_readU16(
	uint16_t offset
) {
	exe__cover(offset, 2, EXE_ACCESS_WORD);

	return exe__fileU16(exe__pData + offset);
}

/** ****************************************************************************
 *
 * \brief	Read a signed 16-bit value of the data segment.
 *
 * \param	offset			DS offset of the value.
 *
 * \return	The value.
 *
 ******************************************************************************/
int16_t exe_readS16(
	uint16_t offset
) {
	return (int16_t)exe_readU16(offset);
}

/** ****************************************************************************
 *
 * \brief	Store a 16-bit value in the data segment.
 *
 * \param	offset			DS offset of the value.
 * \param	value			The value.
 *
 ******************************************************************************/
void exe_writeU16(
	uint16_t offset,
	uint16_t value
) {
	uint8_t * pBytes = exe__pData + offset;

	exe__cover(offset, 2, EXE_ACCESS_WRITE);
	pBytes[0] = (uint8_t)(value & 0xff);
	pBytes[1] = (uint8_t)(value >> 8);
}

/** ****************************************************************************
 *
 * \brief	The font data of a character.
 *
 * \param	character		The character.
 *
 * \return	EXE_GLYPH_BYTES bytes: the width in pixels, then 8 rows of
 * 			pixels with the leftmost pixel in bit 7. Characters outside
 * 			0x20..0x7a get the glyph of the space, as in the game's text
 * 			drawing (FUN_31a0_113a).
 *
 ******************************************************************************/
const uint8_t * exe_glyph(
	char character
) {
	int glyph = (uint8_t)character - EXE_FIRST_GLYPH;

	if (glyph < 0 || glyph >= EXE_FONT_GLYPHS) {
		glyph = 0;
	}

	exe__coverFar(
		exe__fontSegment,
		(uint16_t)(glyph * EXE_GLYPH_BYTES),
		EXE_GLYPH_BYTES
	);

	return &exe__font[glyph * EXE_GLYPH_BYTES];
}

/** ****************************************************************************
 *
 * \brief	Read a little-endian 16-bit value.
 *
 * \param	pBytes			The two bytes.
 *
 * \return	The value.
 *
 ******************************************************************************/
static uint16_t exe__fileU16(
	const uint8_t * pBytes
) {
	return (uint16_t)(pBytes[0] | (pBytes[1] << 8));
}

/** ****************************************************************************
 *
 * \brief	Unpack an EXEPACK-packed program into its load image.
 *
 * \param	pFile			Contents of the .exe file.
 * \param	fileSize		Size of the file.
 * \param	pImageSize		Output: size of the load image.
 *
 * \return	The load image (to be released with free), or NULL when the
 * 			file is not an EXEPACK-packed program.
 *
 * \details	The EXEPACK header is at CS:0 of the packed image: +0 the real
 * 			IP, +2 the real CS, +6 the size of the unpacker, +8 SP, +10
 * 			SS, +12 the unpacked size in paragraphs, +14 (stubs whose
 * 			entry is at 0x12) a skip length; "RB" comes right before the
 * 			entry point. Relocations are not applied: the data the port
 * 			reads holds no far pointers except the font segment, which is
 * 			used relative to the image.
 *
 ******************************************************************************/
static uint8_t * exe__unpack(
	const uint8_t * pFile,
	long			fileSize,
	long *			pImageSize
) {
	if (fileSize < EXE_HEADER_SIZE || pFile[0] != 'M' || pFile[1] != 'Z') {
		return NULL;
	}

	long headerSize = exe__fileU16(pFile + 8) * 16L;
	long entryOffset = exe__fileU16(pFile + 0x14);
	long codeSegment = exe__fileU16(pFile + 0x16) * 16L;
	long packHeader = headerSize + codeSegment;

	if (entryOffset < 2 || packHeader + EXE_PACK_HEADER > fileSize ||
		packHeader + entryOffset > fileSize) {
		return NULL;
	}

	const uint8_t * pSignature = pFile + packHeader + entryOffset - 2;

	if (pSignature[0] != 'R' || pSignature[1] != 'B') {
		return NULL;
	}

	long imageSize = exe__fileU16(pFile + packHeader + 12) * 16L;
	long skipSize = 0;

	if (entryOffset == EXE_SKIP_VARIANT) {
		skipSize = (exe__fileU16(pFile + packHeader + 14) - 1) * 16L;
	}

	long packedSize = codeSegment - skipSize;

	if (packedSize <= 0 || imageSize <= 0) {
		return NULL;
	}

	long	  bufferSize = imageSize > packedSize ? imageSize : packedSize;
	uint8_t * pBuffer = malloc((size_t)bufferSize);

	if (!pBuffer) {
		return NULL;
	}

	memcpy(pBuffer, pFile + headerSize, (size_t)packedSize);

	if (!exe__decompress(pBuffer, packedSize, imageSize)) {
		free(pBuffer);
		return NULL;
	}

	*pImageSize = imageSize;

	return pBuffer;
}

/** ****************************************************************************
 *
 * \brief	Decompress EXEPACK data in place, from the end backwards.
 *
 * \param	pBuffer			Buffer holding the packed data, large enough for
 * 							the image.
 * \param	packedSize		Bytes of packed data.
 * \param	imageSize		Bytes of the unpacked image.
 *
 * \retval	true	The buffer holds the image.
 * \retval	false	The packed data is damaged.
 *
 * \details	After 0xFF padding the data ends with blocks read backwards: a
 * 			command byte, a 16-bit length, and for 0xB0 one byte to
 * 			repeat, for 0xB2 that many bytes to copy. Bit 0 of the command
 * 			marks the last block.
 *
 ******************************************************************************/
static bool exe__decompress(
	uint8_t * pBuffer,
	long	  packedSize,
	long	  imageSize
) {
	long source = packedSize - 1;
	long destination = imageSize - 1;

	while (source >= 0 && pBuffer[source] == 0xff) {
		source--;
	}

	for (;;) {
		if (source < 2) {
			return false;
		}

		uint8_t command = pBuffer[source];
		long	length = (pBuffer[source - 1] << 8) | pBuffer[source - 2];

		source -= 3;

		if (length > destination + 1) {
			return false;
		}

		if ((command & EXE_COMMAND_MASK) == EXE_COMMAND_FILL) {
			if (source < 0) {
				return false;
			}

			uint8_t value = pBuffer[source--];

			for (long count = 0; count < length; count++) {
				pBuffer[destination--] = value;
			}

		} else if ((command & EXE_COMMAND_MASK) == EXE_COMMAND_COPY) {
			if (length > source + 1) {
				return false;
			}

			for (long count = 0; count < length; count++) {
				pBuffer[destination--] = pBuffer[source--];
			}

		} else {
			return false;
		}

		if (command & EXE_COMMAND_LAST) {
			return true;
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Read a 32-bit value of the data segment.
 *
 * \param	offset			DS offset of the value.
 *
 * \return	The value.
 *
 ******************************************************************************/
uint32_t exe_readU32(
	uint16_t offset
) {
	exe__cover(offset, 4, EXE_ACCESS_LONG);

	uint32_t high = exe_readU16((uint16_t)(offset + 2));

	return (high << 16) | exe_readU16(offset);
}

/** ****************************************************************************
 *
 * \brief	Store a 32-bit value in the data segment.
 *
 * \param	offset			DS offset of the value.
 * \param	value			The value.
 *
 ******************************************************************************/
void exe_writeU32(
	uint16_t offset,
	uint32_t value
) {
	exe_writeU16(offset, (uint16_t)(value & 0xffff));
	exe_writeU16((uint16_t)(offset + 2), (uint16_t)(value >> 16));
}

/** ****************************************************************************
 *
 * \brief	Start recording which bytes of the data segment the game reads
 * 			(--ds-coverage), for the Amiga mode's PC-layout data segment.
 *
 * \param	pPath			File that exe_unload writes: one line per region
 * 							of bytes whose first use was a read (word, long,
 * 							text, pointer), then the far regions read.
 *
 * \retval	true	Recording; call after exe_load.
 * \retval	false	No data segment or no memory; the reason is logged.
 *
 * \details	Each byte keeps the kind of its first use. Bytes stored before
 * 			they were read need no initial value and are left out. Bytes
 * 			reached through exe_data are only known by their first byte;
 * 			"pointer-changed" marks those whose value changed by the end.
 *
 ******************************************************************************/
bool exe_recordCoverage(
	const char * pPath
) {
	if (!exe__pData) {
		plat_log("--ds-coverage needs the data segment of %s", EXE_FILE);
		return false;
	}

	exe__pFirstAccess = calloc(1, EXE_DATA_SIZE);
	exe__pInitial = malloc(EXE_DATA_SIZE);
	exe__pFarRegions = malloc(EXE_COVER_FAR_MAX * sizeof(exe__FarRegion));

	if (!exe__pFirstAccess || !exe__pInitial || !exe__pFarRegions) {
		plat_log("no memory for --ds-coverage");
		free(exe__pFirstAccess);
		free(exe__pInitial);
		free(exe__pFarRegions);
		exe__pFirstAccess = NULL;
		exe__pInitial = NULL;
		exe__pFarRegions = NULL;
		return false;
	}

	memcpy(exe__pInitial, exe__pData, EXE_DATA_SIZE);
	exe__farCount = 0;
	exe__farFull = false;
	exe__pCoveragePath = pPath;

	return true;
}

/** ****************************************************************************
 *
 * \brief	Tell the coverage that bytes of the data segment were stored
 * 			through a pointer (loaded from a file).
 *
 * \param	offset			DS offset of the first byte.
 * \param	length			Bytes stored.
 *
 * \details	Without --ds-coverage nothing happens.
 *
 ******************************************************************************/
void exe_noteWrite(
	uint16_t offset,
	uint16_t length
) {
	exe__cover(offset, length, EXE_ACCESS_WRITE);
}

/** ****************************************************************************
 *
 * \brief	Record the first use of bytes of the data segment.
 *
 * \param	offset			DS offset of the first byte.
 * \param	length			Bytes used.
 * \param	access			How they are used.
 *
 ******************************************************************************/
static void exe__cover(
	uint16_t	offset,
	long		length,
	exe__Access access
) {
	if (!exe__pFirstAccess) {
		return;
	}

	for (long index = 0; index < length; index++) {
		uint8_t * pFirst = &exe__pFirstAccess[(uint16_t)(offset + index)];

		if (*pFirst == EXE_ACCESS_NONE) {
			*pFirst = (uint8_t)access;
		}
	}
}

/** ****************************************************************************
 *
 * \brief	Record a read of bytes of another segment.
 *
 * \param	segment			Segment as the data segment holds it.
 * \param	offset			Offset in that segment.
 * \param	length			Bytes read.
 *
 ******************************************************************************/
static void exe__coverFar(
	uint16_t segment,
	uint16_t offset,
	uint16_t length
) {
	if (!exe__pFarRegions) {
		return;
	}

	long end = (long)offset + length;

	for (int index = 0; index < exe__farCount; index++) {
		exe__FarRegion * pRegion = &exe__pFarRegions[index];
		long			 regionEnd = (long)pRegion->offset + pRegion->length;

		if (pRegion->segment == segment && offset <= regionEnd &&
			pRegion->offset <= end) {
			/* Touching or overlapping: one region of both. */
			uint16_t start =
				offset < pRegion->offset ? offset : pRegion->offset;

			if (end < regionEnd) {
				end = regionEnd;
			}

			pRegion->offset = start;
			pRegion->length = (uint16_t)(end - start);
			return;
		}
	}

	if (exe__farCount == EXE_COVER_FAR_MAX) {
		if (!exe__farFull) {
			plat_log("--ds-coverage: over %d far regions", EXE_COVER_FAR_MAX);
			exe__farFull = true;
		}

		return;
	}

	exe__FarRegion * pRegion = &exe__pFarRegions[exe__farCount++];

	pRegion->segment = segment;
	pRegion->offset = offset;
	pRegion->length = length;
}

/** ****************************************************************************
 *
 * \brief	What the coverage file says about a byte of the data segment.
 *
 * \param	offset			DS offset of the byte.
 *
 * \return	Its first use; EXE_ACCESS_NONE for bytes stored first,
 * 			EXE_ACCESS_CHANGED for pointer bytes whose value changed.
 *
 ******************************************************************************/
static exe__Access exe__coverKind(
	long offset
) {
	exe__Access access = (exe__Access)exe__pFirstAccess[offset];

	if (access == EXE_ACCESS_WRITE) {
		return EXE_ACCESS_NONE;
	}

	if (access == EXE_ACCESS_POINTER &&
		exe__pInitial[offset] != exe__pData[offset]) {
		return EXE_ACCESS_CHANGED;
	}

	return access;
}

/** ****************************************************************************
 *
 * \brief	Order far regions by their address in the load image (qsort).
 *
 * \param	pLeft			A region.
 * \param	pRight			Another region.
 *
 * \return	Negative, zero or positive as for qsort.
 *
 ******************************************************************************/
static int exe__compareFar(
	const void * pLeft,
	const void * pRight
) {
	const exe__FarRegion * pFirst = pLeft;
	const exe__FarRegion * pSecond = pRight;

	long firstStart = pFirst->segment * 16L + pFirst->offset;
	long secondStart = pSecond->segment * 16L + pSecond->offset;

	if (firstStart != secondStart) {
		return firstStart < secondStart ? -1 : 1;
	}

	return (int)pFirst->length - (int)pSecond->length;
}

/** ****************************************************************************
 *
 * \brief	Write the coverage file of --ds-coverage.
 *
 * \details	Runs of bytes with the same kind become one region. Far
 * 			regions of one segment that touch or overlap are joined.
 *
 ******************************************************************************/
static void exe__saveCoverage(void) {
	int	 farCount = exe__farCount;
	long regionCount = 0;

	for (long offset = 0; offset < EXE_DATA_SIZE; offset++) {
		exe__Access kind = exe__coverKind(offset);

		if (kind != EXE_ACCESS_NONE &&
			(offset == 0 || exe__coverKind(offset - 1) != kind)) {
			regionCount++;
		}
	}

	size_t capacity =
		(size_t)(regionCount + farCount + EXE_COVER_HEADER) * EXE_COVER_LINE;
	char * pText = malloc(capacity);

	if (!pText) {
		plat_log("no memory to write %s", exe__pCoveragePath);
		return;
	}

	size_t used = (size_t)snprintf(
		pText,
		capacity,
		"# FreeRod data segment coverage: first use of each byte\n"
		"# area\toffset\tlength\tkind\n"
	);
	long start = 0;

	while (start < EXE_DATA_SIZE) {
		exe__Access kind = exe__coverKind(start);
		long		end = start + 1;

		while (end < EXE_DATA_SIZE && exe__coverKind(end) == kind) {
			end++;
		}

		if (kind != EXE_ACCESS_NONE) {
			used += (size_t)snprintf(
				pText + used,
				capacity - used,
				"ds\t0x%04lx\t%ld\t%s\n",
				start,
				end - start,
				exe__accessNames[kind]
			);
		}

		start = end;
	}

	qsort(
		exe__pFarRegions,
		(size_t)farCount,
		sizeof(exe__FarRegion),
		exe__compareFar
	);

	for (int index = 0; index < farCount;) {
		exe__FarRegion region = exe__pFarRegions[index++];
		long		   regionEnd = (long)region.offset + region.length;

		while (index < farCount &&
			   exe__pFarRegions[index].segment == region.segment &&
			   exe__pFarRegions[index].offset <= regionEnd) {
			long nextEnd = (long)exe__pFarRegions[index].offset +
				exe__pFarRegions[index].length;

			if (nextEnd > regionEnd) {
				regionEnd = nextEnd;
			}

			index++;
		}

		used += (size_t)snprintf(
			pText + used,
			capacity - used,
			"far\t0x%04x:0x%04x\t%ld\tbytes\n",
			(unsigned)region.segment,
			(unsigned)region.offset,
			regionEnd - region.offset
		);
	}

	if (plat_writeFile(exe__pCoveragePath, (const uint8_t *)pText, used)) {
		plat_log(
			"wrote %s: %ld regions, %d far",
			exe__pCoveragePath,
			regionCount,
			farCount
		);
	}

	free(pText);
}

/** ****************************************************************************
 *
 * \brief	Build the data segment of the Amiga mode.
 *
 * \retval	true	The image is there; regions the Amiga program could not
 * 					fill are logged and stay zero.
 * \retval	false	Out of memory.
 *
 * \details	The image has the PC layout (docs/amiga.md, decision 2), filled
 * 			by amigads_build. exe_far and exe_glyph have nothing to serve
 * 			yet (far data: A4/A6; the font: A7).
 *
 ******************************************************************************/
static bool exe__loadAmiga(void) {
	exe__pData = calloc(1, EXE_DATA_SIZE);

	if (!exe__pData) {
		plat_log("out of memory for the data segment");
		return false;
	}

	int problems = amigads_build(exe__pData);

	if (problems != 0) {
		plat_log("Amiga data: %d regions not filled", problems);
	}

	return true;
}
