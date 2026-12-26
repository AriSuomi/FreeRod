/** ****************************************************************************
 *
 * \file	amiga.c
 *
 * \brief	Data of the Amiga program, read from Street_Rod.
 *
 * \details	Street_Rod is an AmigaDOS hunk file: a header with the memory
 * 			size of each hunk, then the hunks (code, data or BSS), each
 * 			followed by relocation and symbol blocks. amiga_load reads it
 * 			as tools/AmigaFlat.java does and keeps every hunk in its own
 * 			buffer of its full memory size, relocated to the Ghidra
 * 			addresses.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/amiga.h"

#include <stdio.h> /* snprintf only; no file access or printing */
#include <stdlib.h>
#include <string.h>

#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define AMIGA_FILE		   "Street_Rod"		 /**< The Amiga program. */
#define AMIGA_PROGRAM_DISK 1				 /**< Disk that holds it. */
#define AMIGA_DISK_FOLDER  "SR1AMIGA_DISK%d" /**< A disk as extracted. */
#define AMIGA_MAX_HUNKS	   128				 /**< Street_Rod has 68. */

/**
 * Address step between hunks: hunk N starts at AMIGA_HUNK_SLOT * (N + 1),
 * as in the Ghidra import (tools/AmigaFlat.java).
 */
#define AMIGA_HUNK_SLOT	   0x10000UL

#define AMIGA_HUNK_HEADER  0x3f3 /**< First longword of the file. */
#define AMIGA_HUNK_CODE	   0x3e9 /**< Code hunk. */
#define AMIGA_HUNK_DATA	   0x3ea /**< Initialized data hunk. */
#define AMIGA_HUNK_BSS	   0x3eb /**< Zeroed data hunk. */
#define AMIGA_HUNK_RELOC32 0x3ec /**< 32-bit relocations. */
#define AMIGA_HUNK_SYMBOL  0x3f0 /**< Symbol names. */
#define AMIGA_HUNK_DEBUG   0x3f1 /**< Debug information. */
#define AMIGA_HUNK_END	   0x3f2 /**< End of a hunk. */

#define AMIGA_SIZE_MASK	   0x3fffffffUL /**< Longwords without the flags. */
#define AMIGA_FLAGS_EXTRA  0xc0000000UL /**< An attribute longword follows. */
#define AMIGA_NAME_MASK	   0x00ffffffUL /**< Symbol name length. */

#define AMIGA_DATA_HUNK	   57	   /**< Data and BSS, reached through A4. */
#define AMIGA_CHECK_OFFSET 0x1128  /**< Hunk 57 offset of a known text. */
#define AMIGA_CHECK_TEXT   "LIB.P" /**< That text. */

/**
 * Hunk 57: AMIGA_PALETTE_COUNT palettes of 32 colors, 0x0RGB words, one
 * after the other (docs/formats.md).
 */
#define AMIGA_PALETTES		0x170e
#define AMIGA_PALETTE_BYTES 0x40 /**< One palette. */
#define AMIGA_BASE_COLORS	32	 /**< Colors of a palette. */
#define AMIGA_COLOR_STEP	17	 /**< 4-bit to 8-bit color component. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * One hunk of the program.
 */
typedef struct amiga__hunk_tag {
	uint8_t * pData; /**< Contents; the BSS part is zero. */
	uint32_t  size;	 /**< Memory size in bytes. */
} amiga__Hunk;

/**
 * Read position in the program file.
 */
typedef struct amiga__reader_tag {
	const uint8_t * pFile;	  /**< The file contents. */
	size_t			size;	  /**< The file size in bytes. */
	size_t			position; /**< Next byte to read. */
	bool			failed;	  /**< A read went past the end. */
} amiga__Reader;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static uint32_t amiga__bigU32(
	const uint8_t * pBytes
);

static uint32_t amiga__next(
	amiga__Reader * pReader
);

static void amiga__skipLongs(
	amiga__Reader * pReader,
	uint32_t		count
);

static bool amiga__readHeader(
	amiga__Reader * pReader
);

static bool amiga__relocate(
	amiga__Reader * pReader,
	int				hunk
);

static bool amiga__readHunks(
	amiga__Reader * pReader
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

static amiga__Hunk amiga__hunks[AMIGA_MAX_HUNKS]; /**< The loaded hunks. */
static int		   amiga__hunkCount;			  /**< Hunks in the file. */
static bool		   amiga__loaded;				  /**< amiga_load succeeded. */
static bool		   amiga__pcRules;				  /**< Mixed mode was chosen. */

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Load the Amiga program Street_Rod.
 *
 * \retval	true	The program was loaded; Amiga mode is active.
 * \retval	false	The file is missing, corrupt or another version; the
 * 					reason is logged.
 *
 * \details	The file is looked for as amiga_loadFile does. Its hunks stay
 * 			in memory until amiga_unload.
 *
 ******************************************************************************/
bool amiga_load(void) {
	amiga_unload();

	size_t			size = 0;
	const uint8_t * pFile =
		amiga_loadFile(AMIGA_FILE, AMIGA_PROGRAM_DISK, &size);

	if (!pFile) {
		return false;
	}

	amiga__Reader reader = { pFile, size, 0, false };
	bool		  parsed = amiga__readHeader(&reader) &&
		amiga__readHunks(&reader);

	plat_freeFile(pFile);

	uint32_t		checkLength = sizeof AMIGA_CHECK_TEXT;
	const uint8_t * pCheck = parsed
		? amiga_data(AMIGA_DATA_HUNK, AMIGA_CHECK_OFFSET, checkLength)
		: NULL;
	bool			expected =
		pCheck && memcmp(pCheck, AMIGA_CHECK_TEXT, checkLength) == 0;

	if (!expected) {
		plat_log("%s: not the expected Amiga version", AMIGA_FILE);
		amiga_unload();
		return false;
	}

	amiga__loaded = true;

	return true;
}

/** ****************************************************************************
 *
 * \brief	Free the Amiga program.
 *
 * \details	Pointers returned by amiga_data are invalid after this call.
 *
 ******************************************************************************/
void amiga_unload(void) {
	for (int hunk = 0; hunk < amiga__hunkCount; hunk++) {
		free(amiga__hunks[hunk].pData);
		amiga__hunks[hunk].pData = NULL;
		amiga__hunks[hunk].size = 0;
	}

	amiga__hunkCount = 0;
	amiga__loaded = false;
}

/** ****************************************************************************
 *
 * \brief	Choose mixed mode: Amiga looks and sound with the PC's rules.
 *
 * \details	Holds until the program ends, whenever amiga_load is called.
 * 			Without the Amiga program it changes nothing.
 *
 ******************************************************************************/
void amiga_usePcRules(void) {
	amiga__pcRules = true;
}

/** ****************************************************************************
 *
 * \brief	Tell whether the game looks and sounds like the Amiga's.
 *
 * \retval	true	Amiga or mixed mode: amiga_load succeeded.
 * \retval	false	PC mode.
 *
 * \details	For pictures, palettes, layouts, fonts, texts, sounds and the
 * 			program flow. See amiga_rules for what changes the game.
 *
 ******************************************************************************/
bool amiga_looks(void) {
	return amiga__loaded;
}

/** ****************************************************************************
 *
 * \brief	Tell whether the game follows the Amiga's rules.
 *
 * \retval	true	Amiga mode: amiga_load succeeded, no amiga_usePcRules.
 * \retval	false	PC or mixed mode.
 *
 * \details	For arithmetic, prices, random draws, timing, driving and the
 * 			format of saved files.
 *
 ******************************************************************************/
bool amiga_rules(void) {
	return amiga__loaded && !amiga__pcRules;
}

/** ****************************************************************************
 *
 * \brief	Load one of the Amiga game files.
 *
 * \param	pName			File name on the Amiga disk, e.g. "lib.p".
 * \param	disk			Disk that holds it, 1 or 2.
 * \param	pSize			Output: the file size in bytes.
 *
 * \return	The file contents, to be released with plat_freeFile. NULL if
 * 			the file cannot be read; the reason is logged.
 *
 * \details	The data folder holds the disks either as extracted
 * 			(SR1AMIGA_DISK1/, SR1AMIGA_DISK2/) or all files in one folder.
 * 			The disk folder is tried first.
 *
 ******************************************************************************/
const uint8_t * amiga_loadFile(
	const char * pName,
	int			 disk,
	size_t *	 pSize
) {
	char folder[32];
	char path[96];

	snprintf(folder, sizeof folder, AMIGA_DISK_FOLDER, disk);
	snprintf(path, sizeof path, "%s/%s", folder, pName);

	bool extracted = plat_fileExists(PLAT_FOLDER_AMIGA, path);

	return plat_loadFile(PLAT_FOLDER_AMIGA, extracted ? path : pName, pSize);
}

/** ****************************************************************************
 *
 * \brief	Get bytes of a hunk.
 *
 * \param	hunk			Hunk number, 0..67.
 * \param	offset			Offset in the hunk.
 * \param	length			Bytes needed from there.
 *
 * \return	Pointer to the bytes, or NULL if they are not all in the hunk
 * 			or the program is not loaded.
 *
 * \details	Values in the hunks are big-endian, as on the 68000.
 *
 ******************************************************************************/
const uint8_t * amiga_data(
	int		 hunk,
	uint32_t offset,
	uint32_t length
) {
	if (hunk < 0 || hunk >= amiga__hunkCount) {
		return NULL;
	}

	const amiga__Hunk * pHunk = &amiga__hunks[hunk];
	bool				inside = offset <= pHunk->size &&
		length <= pHunk->size - offset;

	return inside ? pHunk->pData + offset : NULL;
}

/** ****************************************************************************
 *
 * \brief	Read a big-endian 16-bit value from a hunk.
 *
 * \param	hunk			Hunk number.
 * \param	offset			Offset in the hunk.
 *
 * \return	The value, or 0 if it is outside the hunk.
 *
 ******************************************************************************/
uint16_t amiga_readU16(
	int		 hunk,
	uint32_t offset
) {
	const uint8_t * pBytes = amiga_data(hunk, offset, 2);

	return pBytes ? (uint16_t)((pBytes[0] << 8) | pBytes[1]) : 0;
}

/** ****************************************************************************
 *
 * \brief	Read a big-endian 32-bit value from a hunk.
 *
 * \param	hunk			Hunk number.
 * \param	offset			Offset in the hunk.
 *
 * \return	The value, or 0 if it is outside the hunk.
 *
 ******************************************************************************/
uint32_t amiga_readU32(
	int		 hunk,
	uint32_t offset
) {
	const uint8_t * pBytes = amiga_data(hunk, offset, 4);

	return pBytes ? amiga__bigU32(pBytes) : 0;
}

/** ****************************************************************************
 *
 * \brief	Multiply two longs as the Amiga program's C runtime does.
 *
 * \param	left			First factor.
 * \param	right			Second factor.
 *
 * \return	The low 32 bits of the product.
 *
 * \details	Port of Mul32 (Amiga 0:1ecc, register arguments D0 and D1):
 * 			three 16-bit multiplications, the product modulo 2^32.
 *
 ******************************************************************************/
int32_t amiga_mul32(
	int32_t left,
	int32_t right
) {
	return (int32_t)((uint32_t)left * (uint32_t)right);
}

/** ****************************************************************************
 *
 * \brief	Divide two longs as the Amiga program's C runtime does.
 *
 * \param	dividend		Number divided (D0).
 * \param	divisor			Number it is divided by (D1).
 *
 * \return	The quotient, rounded toward zero; 0 for a divisor of 0.
 *
 * \details	Port of SDiv32 (Amiga 0:1eec, register arguments): the
 * 			signs are taken off, 00011f1e divides, and the quotient gets
 * 			the sign back when the signs differ. A divisor of 0 makes
 * 			the 68000 trap (the game would crash); the port logs it and
 * 			returns 0.
 *
 ******************************************************************************/
int32_t amiga_div32(
	int32_t dividend,
	int32_t divisor
) {
	if (divisor == 0) {
		plat_log("Amiga: long division by zero");

		return 0;
	}

	if (dividend == INT32_MIN && divisor == -1) {
		return INT32_MIN;
	}

	return dividend / divisor;
}

/** ****************************************************************************
 *
 * \brief	Set the screen colors to one of the Amiga palettes.
 *
 * \param	number			Palette 0..AMIGA_PALETTE_COUNT - 1.
 *
 * \details	Sets colors 0..31 from the palette table in hunk 57 and
 * 			colors 32..63 to the same colors at half brightness, as the
 * 			Amiga's Extra Half-Brite mode shows them (each 4-bit component
 * 			shifted right by one). Not a port of an Amiga function: the
 * 			Amiga's palette code (8:0282, 8:0470) reads the same tables;
 * 			fades and car paint come with step A5 of docs/amiga.md.
 *
 ******************************************************************************/
void amiga_setPalette(
	int number
) {
	if (number < 0 || number >= AMIGA_PALETTE_COUNT) {
		return;
	}

	uint32_t table = AMIGA_PALETTES + (uint32_t)number * AMIGA_PALETTE_BYTES;

	for (int color = 0; color < AMIGA_BASE_COLORS; color++) {
		uint16_t word = amiga_readU16(AMIGA_DATA_HUNK, table + color * 2);
		int		 red = (word >> 8) & 0xf;
		int		 green = (word >> 4) & 0xf;
		int		 blue = word & 0xf;

		plat_setPaletteEntry(
			color,
			(uint8_t)(red * AMIGA_COLOR_STEP),
			(uint8_t)(green * AMIGA_COLOR_STEP),
			(uint8_t)(blue * AMIGA_COLOR_STEP)
		);
		plat_setPaletteEntry(
			color + AMIGA_BASE_COLORS,
			(uint8_t)((red >> 1) * AMIGA_COLOR_STEP),
			(uint8_t)((green >> 1) * AMIGA_COLOR_STEP),
			(uint8_t)((blue >> 1) * AMIGA_COLOR_STEP)
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Read a big-endian 32-bit value.
 *
 * \param	pBytes			The four bytes to read.
 *
 * \return	The value.
 *
 ******************************************************************************/
static uint32_t amiga__bigU32(
	const uint8_t * pBytes
) {
	return ((uint32_t)pBytes[0] << 24) | ((uint32_t)pBytes[1] << 16) |
		((uint32_t)pBytes[2] << 8) | pBytes[3];
}

/** ****************************************************************************
 *
 * \brief	Read the next longword of the program file.
 *
 * \param	pReader			Read position.
 *
 * \return	The value, or 0 past the end of the file (pReader->failed is
 * 			then set).
 *
 ******************************************************************************/
static uint32_t amiga__next(
	amiga__Reader * pReader
) {
	if (pReader->failed || pReader->position > pReader->size ||
		pReader->size - pReader->position < 4) {
		pReader->failed = true;
		return 0;
	}

	uint32_t value = amiga__bigU32(pReader->pFile + pReader->position);

	pReader->position += 4;

	return value;
}

/** ****************************************************************************
 *
 * \brief	Skip longwords of the program file.
 *
 * \param	pReader			Read position.
 * \param	count			Longwords to skip.
 *
 ******************************************************************************/
static void amiga__skipLongs(
	amiga__Reader * pReader,
	uint32_t		count
) {
	size_t bytes = (size_t)count * 4;

	if (pReader->failed || bytes > pReader->size - pReader->position) {
		pReader->failed = true;
		return;
	}

	pReader->position += bytes;
}

/** ****************************************************************************
 *
 * \brief	Read the hunk header and allocate the hunks.
 *
 * \param	pReader			Read position, at the start of the file.
 *
 * \retval	true	amiga__hunks holds a zeroed buffer for every hunk.
 * \retval	false	The file is not a loadable hunk file; logged.
 *
 ******************************************************************************/
static bool amiga__readHeader(
	amiga__Reader * pReader
) {
	if (amiga__next(pReader) != AMIGA_HUNK_HEADER) {
		plat_log("%s: not an Amiga program", AMIGA_FILE);
		return false;
	}

	/* Names of resident libraries, ended by a zero longword. */
	uint32_t nameLongs;

	while ((nameLongs = amiga__next(pReader)) != 0 && !pReader->failed) {
		amiga__skipLongs(pReader, nameLongs);
	}

	uint32_t count = amiga__next(pReader);
	uint32_t first = amiga__next(pReader);
	uint32_t last = amiga__next(pReader);
	bool	 valid = !pReader->failed && count > 0 &&
		count <= AMIGA_MAX_HUNKS && first == 0 && last == count - 1;

	if (!valid) {
		plat_log("%s: bad hunk table", AMIGA_FILE);
		return false;
	}

	for (uint32_t hunk = 0; hunk < count; hunk++) {
		uint32_t value = amiga__next(pReader);

		if ((value & AMIGA_FLAGS_EXTRA) == AMIGA_FLAGS_EXTRA) {
			amiga__next(pReader);
		}

		uint32_t size = (value & AMIGA_SIZE_MASK) * 4;

		amiga__hunks[hunk].pData = calloc(size > 0 ? size : 1, 1);
		amiga__hunks[hunk].size = size;
		amiga__hunkCount++;

		if (!amiga__hunks[hunk].pData || pReader->failed) {
			plat_log("%s: cannot load hunk %u", AMIGA_FILE, (unsigned)hunk);
			return false;
		}
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Apply one RELOC32 block to a hunk.
 *
 * \param	pReader			Read position, after the block type.
 * \param	hunk			The hunk the block belongs to.
 *
 * \retval	true	All relocations were applied.
 * \retval	false	The block is corrupt; logged.
 *
 * \details	Each group names a target hunk and offsets in this hunk; the
 * 			target hunk's address is added to the longword at each offset.
 *
 ******************************************************************************/
static bool amiga__relocate(
	amiga__Reader * pReader,
	int				hunk
) {
	uint32_t count;

	while ((count = amiga__next(pReader)) != 0 && !pReader->failed) {
		uint32_t target = amiga__next(pReader);

		if (hunk < 0 || target >= (uint32_t)amiga__hunkCount) {
			plat_log("%s: bad relocation", AMIGA_FILE);
			return false;
		}

		uint32_t base = (uint32_t)(AMIGA_HUNK_SLOT * (target + 1));

		for (uint32_t index = 0; index < count; index++) {
			uint32_t  site = amiga__next(pReader);
			uint8_t * pSite = (uint8_t *)amiga_data(hunk, site, 4);

			if (!pSite || pReader->failed) {
				plat_log("%s: bad relocation", AMIGA_FILE);
				return false;
			}

			uint32_t value = amiga__bigU32(pSite) + base;

			pSite[0] = (uint8_t)(value >> 24);
			pSite[1] = (uint8_t)(value >> 16);
			pSite[2] = (uint8_t)(value >> 8);
			pSite[3] = (uint8_t)value;
		}
	}

	return !pReader->failed;
}

/** ****************************************************************************
 *
 * \brief	Read the hunks and their relocation blocks.
 *
 * \param	pReader			Read position, after the hunk header.
 *
 * \retval	true	All hunks were read and relocated.
 * \retval	false	The file is corrupt or uses an unknown block; logged.
 *
 ******************************************************************************/
static bool amiga__readHunks(
	amiga__Reader * pReader
) {
	int hunk = -1;

	while (pReader->size - pReader->position >= 4) {
		uint32_t type = amiga__next(pReader) & AMIGA_SIZE_MASK;
		bool	 valid = true;

		switch (type) {
			case AMIGA_HUNK_CODE:
			case AMIGA_HUNK_DATA: {
				uint32_t		longs = amiga__next(pReader) & AMIGA_SIZE_MASK;
				uint32_t		bytes = longs * 4;
				const uint8_t * pSource = pReader->pFile + pReader->position;

				hunk++;
				valid = hunk < amiga__hunkCount &&
					bytes <= amiga__hunks[hunk].size;
				amiga__skipLongs(pReader, longs);

				if (valid && !pReader->failed) {
					memcpy(amiga__hunks[hunk].pData, pSource, bytes);
				}
				break;
			}

			case AMIGA_HUNK_BSS:
				hunk++;
				amiga__next(pReader);
				valid = hunk < amiga__hunkCount;
				break;

			case AMIGA_HUNK_RELOC32:
				valid = amiga__relocate(pReader, hunk);
				break;

			case AMIGA_HUNK_SYMBOL: {
				uint32_t nameLongs;

				while ((nameLongs = amiga__next(pReader)) != 0 &&
					   !pReader->failed) {
					/* The name, then its value. */
					uint32_t skip = (nameLongs & AMIGA_NAME_MASK) + 1;

					amiga__skipLongs(pReader, skip);
				}
				break;
			}

			case AMIGA_HUNK_DEBUG:
				amiga__skipLongs(pReader, amiga__next(pReader));
				break;

			case AMIGA_HUNK_END:
				break;

			default:
				plat_log(
					"%s: unknown hunk block 0x%x",
					AMIGA_FILE,
					(unsigned)type
				);
				return false;
		}

		if (!valid || pReader->failed) {
			plat_log("%s: corrupt hunk %d", AMIGA_FILE, hunk);
			return false;
		}
	}

	if (hunk != amiga__hunkCount - 1) {
		plat_log("%s: %d of %d hunks", AMIGA_FILE, hunk + 1, amiga__hunkCount);
		return false;
	}

	return true;
}
