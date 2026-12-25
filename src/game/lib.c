/** ****************************************************************************
 *
 * \file	lib.c
 *
 * \brief	Graphics libraries Lib1 and Lib2.
 *
 * \details	Loads both library files, parses their entry tables and decodes
 * 			resources to indexed pixels. In Amiga mode the files are the
 * 			Amiga's libstart.p and lib.p: big-endian 28-byte entries, 1 to
 * 			6 planes, no start marker, the same packing with the Amiga's
 * 			token tables (docs/formats.md).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdio.h> /* snprintf only; no file access or printing */
#include <stdlib.h>
#include <string.h>

#include "game/lib.h"
#include "game/amiga.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define LIB_TOTAL_RESOURCES	 277  /**< OpenLibraries requires 0x115. */
#define LIB_ENTRY_SIZE		 30	  /**< Bytes per library entry. */
#define LIB_MARKER			 0xBC /**< First byte of each resource. */
#define LIB_FILE_COUNT		 2	  /**< Lib1 and Lib2. */
#define LIB_TOKENS			 16	  /**< Tokens of a resource at most. */
#define LIB_PC_PLANES		 4	  /**< Planes of a PC image or sprite. */

#define LIB_AMIGA_RESOURCES	 381 /**< libstart.p 6, lib.p 375. */
#define LIB_AMIGA_ENTRY_SIZE 28	 /**< Bytes per Amiga entry. */
#define LIB_AMIGA_MAX_PLANES 6	 /**< 64 colors (Extra Half-Brite). */

/**
 * Resources at most: the Amiga's count, the larger one.
 */
#define LIB_MAX_RESOURCES LIB_AMIGA_RESOURCES

/**
 * Amiga resource numbers: libstart.p from 1000, lib.p from 1, the bases
 * FUN_000604ca (Amiga 5:04ca) sets for FUN_000603ec (Amiga 5:03ec).
 */
#define LIB_AMIGA_START_BASE 1000
#define LIB_AMIGA_LIB_BASE	 1

/**
 * Hunk 58 of Street_Rod: the Amiga's run lengths (+0x00) and byte values
 * (+0x10) for the 16 per-resource tokens.
 */
#define LIB_AMIGA_TOKEN_HUNK	58
#define LIB_AMIGA_TOKEN_LENGTHS 0x00
#define LIB_AMIGA_TOKEN_VALUES	0x10

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * One library file.
 */
typedef struct lib__file_tag {
	const char * pFileName; /**< File name on the disk. */
	const char * pName;		/**< Resource name prefix, e.g. "lib1". */
	int			 disk;		/**< Amiga disk, 1 or 2; 0 on the PC. */
} lib__File;

/**
 * A PC resource number and the Amiga picture shown for it (step A4).
 */
typedef struct lib__amiga_picture_tag {
	uint16_t gameId;  /**< PC resource number. */
	uint16_t amigaId; /**< Amiga picture number. */
} lib__AmigaPicture;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static uint16_t lib__readU16(
	const uint8_t * pBytes
);

static uint32_t lib__readU32(
	const uint8_t * pBytes
);

static uint16_t lib__readBigU16(
	const uint8_t * pBytes
);

static uint32_t lib__readBigU32(
	const uint8_t * pBytes
);

static void lib__readTokens(
	lib_Resource *	pResource,
	const uint8_t * pTokens
);

static bool lib__parseLibrary(
	int				fileIndex,
	const uint8_t * pFile,
	size_t			size
);

static bool lib__parseAmigaLibrary(
	const char *	pLibraryName,
	const uint8_t * pFile,
	size_t			size
);

static int lib__unpack(
	const lib_Resource * pResource,
	uint8_t *			 pOutput,
	int					 outputSize
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/**
 * DS:0x4eee: run lengths for the 16 per-resource tokens.
 */
static const uint8_t lib__tokenLengths[16] = {
	1, 1, 2, 3, 4, 2, 3, 5, 6, 6, 4, 7, 7, 5, 8, 8
};

/**
 * PC resource numbers and their Amiga pictures, sorted by PC number
 * (tools/amiga_res.tsv). PC numbers missing here have no Amiga picture.
 */
static const lib__AmigaPicture lib__amigaPictures[] = {
#include "game/amigares_table.inc"
};

/** Entries of lib__amigaPictures. */
#define LIB_AMIGA_PICTURE_COUNT \
	((int)(sizeof lib__amigaPictures / sizeof lib__amigaPictures[0]))

/*
 * Kept unformatted: clang-format would join the two rows into one long
 * line.
 */
/* clang-format off */
/**
 * DS:0x4efe: byte values for the 16 per-resource tokens.
 */
static const uint8_t lib__tokenValues[16] = {
	0x00, 0xff, 0x00, 0x00, 0x00, 0xff, 0xff, 0x00,
	0xff, 0x00, 0xff, 0xff, 0x00, 0xff, 0xff, 0x00
};
/* clang-format on */

/**
 * The PC libraries.
 */
static const lib__File lib__pcFiles[LIB_FILE_COUNT] = {
	{ "Lib1", "lib1", 0 },
	{ "Lib2", "lib2", 0 },
};

/**
 * The Amiga libraries.
 */
static const lib__File lib__amigaFiles[LIB_FILE_COUNT] = {
	{ "libstart.p", "libstart", 1 },
	{ "lib.p",	   "lib",	  2 },
};

/**
 * Contents of both library files, from plat_loadFile or amiga_loadFile.
 */
static const uint8_t * lib__files[LIB_FILE_COUNT];

static lib_Resource lib__resources[LIB_MAX_RESOURCES]; /**< All resources. */
static int			lib__count;						   /**< Loaded. */
static int			lib__firstCount;				   /**< In the 1st file. */

/**
 * Token tables in use: the PC's above, or the Amiga's from Street_Rod.
 */
static const uint8_t * lib__pTokenLengths = lib__tokenLengths;
static const uint8_t * lib__pTokenValues = lib__tokenValues; /**< Values. */

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Load both graphics libraries.
 *
 * \retval	true	Both libraries were loaded.
 * \retval	false	A file is missing or corrupt; the reason is logged.
 *
 * \details	The files Lib1 and Lib2 are loaded with plat_loadFile from the
 * 			platform's data folder. In Amiga mode libstart.p and lib.p
 * 			are loaded with amiga_loadFile, and the token tables are the
 * 			Amiga's (amiga_load must have succeeded before).
 *
 ******************************************************************************/
bool lib_open(void) {
	bool amiga = amiga_looks();
	int	 expected = amiga ? LIB_AMIGA_RESOURCES : LIB_TOTAL_RESOURCES;

	const lib__File * pFiles = amiga ? lib__amigaFiles : lib__pcFiles;

	lib_close();

	if (amiga) {
		lib__pTokenLengths = amiga_data(
			LIB_AMIGA_TOKEN_HUNK,
			LIB_AMIGA_TOKEN_LENGTHS,
			LIB_TOKENS
		);
		lib__pTokenValues = amiga_data(
			LIB_AMIGA_TOKEN_HUNK,
			LIB_AMIGA_TOKEN_VALUES,
			LIB_TOKENS
		);

		if (!lib__pTokenLengths || !lib__pTokenValues) {
			plat_log("Amiga token tables not found");
			return false;
		}
	} else {
		lib__pTokenLengths = lib__tokenLengths;
		lib__pTokenValues = lib__tokenValues;
	}

	for (int index = 0; index < LIB_FILE_COUNT; index++) {
		const lib__File * pFile = &pFiles[index];
		size_t			  size = 0;

		lib__files[index] = amiga
			? amiga_loadFile(pFile->pFileName, pFile->disk, &size)
			: plat_loadFile(PLAT_FOLDER_PC, pFile->pFileName, &size);

		if (!lib__files[index]) {
			lib_close();
			return false;
		}

		bool parsed;

		if (amiga) {
			parsed =
				lib__parseAmigaLibrary(pFile->pName, lib__files[index], size);
		} else {
			parsed = lib__parseLibrary(index, lib__files[index], size);
		}

		if (!parsed) {
			lib_close();
			return false;
		}

		if (index == 0) {
			lib__firstCount = lib__count;
		}
	}

	if (lib__count != expected) {
		plat_log(
			"libraries hold %d resources, expected %d",
			lib__count,
			expected
		);
		lib_close();
		return false;
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Free both graphics libraries.
 *
 * \details	Resources returned by lib_get are invalid after this call.
 *
 ******************************************************************************/
void lib_close(void) {
	for (int index = 0; index < LIB_FILE_COUNT; index++) {
		plat_freeFile(lib__files[index]);
		lib__files[index] = NULL;
	}

	lib__count = 0;
}

/** ****************************************************************************
 *
 * \brief	Number of resources in both libraries.
 *
 * \return	The number of resources, 0 when the libraries are not loaded.
 *
 ******************************************************************************/
int lib_count(void) {
	return lib__count;
}

/** ****************************************************************************
 *
 * \brief	Get a resource.
 *
 * \param	id				Resource index, 0..lib_count() - 1.
 *
 * \return	Pointer to the resource. NULL if id is out of range.
 *
 ******************************************************************************/
const lib_Resource * lib_get(
	int id
) {
	bool valid = id >= 0 && id < lib__count;

	return valid ? &lib__resources[id] : NULL;
}

/** ****************************************************************************
 *
 * \brief	Convert the game's resource number to a resource index.
 *
 * \param	gameId			PC resource number used by the original code.
 *
 * \return	Resource index, or -1 for an invalid number.
 *
 * \details	Port of LibIndexFromId (1f38:6057), 16-color path: numbers
 * 			1..9 are lib1/000..008 and 1000.. are lib2/000... The CGA
 * 			remap table (DS:0x7c6) is not needed because the port always
 * 			uses the 16-color libraries.
 *
 * 			In Amiga mode the PC code reused unchanged still passes PC
 * 			numbers: the A4 table (tools/amiga_res.tsv) gives the Amiga
 * 			picture shown in their place, -1 when there is none. Amiga
 * 			ports pass Amiga numbers to lib_indexFromAmigaId instead.
 *
 ******************************************************************************/
int lib_indexFromGameId(
	int gameId
) {
	if (amiga_looks()) {
		for (int entry = 0; entry < LIB_AMIGA_PICTURE_COUNT; entry++) {
			if (lib__amigaPictures[entry].gameId == gameId) {
				return lib_indexFromAmigaId(lib__amigaPictures[entry].amigaId);
			}
		}

		return -1;
	}

	int	 index = gameId < 1000 ? gameId - 1 : gameId - 0x3df;
	bool valid = index >= 0 && index < lib__count;

	return valid ? index : -1;
}

/** ****************************************************************************
 *
 * \brief	Convert an Amiga picture number to a resource index.
 *
 * \param	amigaId			Amiga picture number.
 *
 * \return	Resource index, or -1 for an invalid number or on the PC.
 *
 * \details	Amiga numbers: 1000.. are libstart/000.. and 1.. are
 * 			lib/000... The Amiga keeps one library open at a time and
 * 			subtracts its base (FUN_000603ec, Amiga 5:03ec); the two
 * 			ranges do not overlap, so the port keeps both open.
 *
 ******************************************************************************/
int lib_indexFromAmigaId(
	int amigaId
) {
	if (!amiga_looks()) {
		return -1;
	}

	int index = amigaId >= LIB_AMIGA_START_BASE
		? amigaId - LIB_AMIGA_START_BASE
		: lib__firstCount + amigaId - LIB_AMIGA_LIB_BASE;

	if (amigaId >= LIB_AMIGA_START_BASE && index >= lib__firstCount) {
		return -1;
	}

	bool valid = index >= 0 && index < lib__count;

	return valid ? index : -1;
}

/** ****************************************************************************
 *
 * \brief	Find the PC resource number an Amiga picture stands for.
 *
 * \param	amigaId			Amiga picture number.
 *
 * \return	The PC resource number, or 0 when the A4 table has none.
 *
 * \details	The reverse of the A4 table: tables the PC code reads hold PC
 * 			numbers, so the Amiga mode fills them from the Amiga's
 * 			tables through this (game/amigads.c).
 *
 ******************************************************************************/
int lib_gameIdFromAmigaId(
	int amigaId
) {
	for (int entry = 0; entry < LIB_AMIGA_PICTURE_COUNT; entry++) {
		if (lib__amigaPictures[entry].amigaId == amigaId) {
			return lib__amigaPictures[entry].gameId;
		}
	}

	return 0;
}

/** ****************************************************************************
 *
 * \brief	Decode a resource to indexed pixels.
 *
 * \param	id				Resource index.
 * \param	pPixels			Output, width * height bytes.
 *
 * \retval	true	The resource was decoded.
 * \retval	false	The id is invalid or the data is corrupt.
 *
 * \details	Each output byte is a color index 0..15. 1-plane images give 0
 * 			or 4 (white in the game palette). In Amiga mode the index is
 * 			0..63 (5 planes: 0..31, 6 planes: Extra Half-Brite), and
 * 			1-plane images give 0 or 1.
 *
 ******************************************************************************/
bool lib_decodePixels(
	int		  id,
	uint8_t * pPixels
) {
	const lib_Resource * pResource = lib_get(id);

	if (!pResource) {
		return false;
	}

	int	 width = pResource->width;
	int	 height = pResource->height;
	int	 bytesPerRow = (width + 7) / 8;
	int	 planeSize = bytesPerRow * height;
	int	 planeCount = pResource->planeCount;
	int	 bufferPlanes = planeCount > LIB_PC_PLANES ? planeCount : LIB_PC_PLANES;
	bool pcMono = planeCount == 1 && !amiga_looks();

	uint8_t * pPlanar = calloc((size_t)planeSize, (size_t)bufferPlanes);

	if (!pPlanar) {
		return false;
	}

	int decoded = lib__unpack(pResource, pPlanar, planeSize * bufferPlanes);

	if (decoded != planeSize * planeCount) {
		plat_log(
			"%s: decoded %d bytes, expected %d",
			pResource->name,
			decoded,
			planeSize * planeCount
		);
		free(pPlanar);
		return false;
	}

	/*
	 * Planar: all rows of plane 0, then the next planes (EGA: 1..3, Amiga:
	 * up to 5). Each plane is one bit of the color index.
	 */
	for (int row = 0; row < height; row++) {
		for (int column = 0; column < width; column++) {
			int		byteOffset = row * bytesPerRow + column / 8;
			int		shift = 7 - (column & 7);
			uint8_t color = 0;

			for (int plane = 0; plane < planeCount; plane++) {
				int bits = pPlanar[plane * planeSize + byteOffset] >> shift;

				color |= (uint8_t)((bits & 1) << plane);
			}

			pPixels[row * width + column] =
				pcMono ? (uint8_t)(color * 4) : color;
		}
	}

	free(pPlanar);

	return true;
}

/** ****************************************************************************
 *
 * \brief	Read a little-endian 16-bit value.
 *
 * \param	pBytes			The two bytes to read.
 *
 * \return	The value.
 *
 ******************************************************************************/
static uint16_t lib__readU16(
	const uint8_t * pBytes
) {
	return (uint16_t)(pBytes[0] | (pBytes[1] << 8));
}

/** ****************************************************************************
 *
 * \brief	Read a little-endian 32-bit value.
 *
 * \param	pBytes			The four bytes to read.
 *
 * \return	The value.
 *
 ******************************************************************************/
static uint32_t lib__readU32(
	const uint8_t * pBytes
) {
	uint32_t low = lib__readU16(pBytes);
	uint32_t high = lib__readU16(pBytes + 2);

	return low | (high << 16);
}

/** ****************************************************************************
 *
 * \brief	Read a big-endian 16-bit value.
 *
 * \param	pBytes			The two bytes to read.
 *
 * \return	The value.
 *
 ******************************************************************************/
static uint16_t lib__readBigU16(
	const uint8_t * pBytes
) {
	return (uint16_t)((pBytes[0] << 8) | pBytes[1]);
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
static uint32_t lib__readBigU32(
	const uint8_t * pBytes
) {
	uint32_t high = lib__readBigU16(pBytes);
	uint32_t low = lib__readBigU16(pBytes + 2);

	return (high << 16) | low;
}

/** ****************************************************************************
 *
 * \brief	Copy the token bytes of a library entry.
 *
 * \param	pResource		Resource to fill in.
 * \param	pTokens			The token field of the entry (PC: offset 7,
 * 							Amiga: offset 6).
 *
 * \details	The tokens are up to 16 bytes, zero-terminated when fewer.
 *
 ******************************************************************************/
static void lib__readTokens(
	lib_Resource *	pResource,
	const uint8_t * pTokens
) {
	while (pResource->tokenCount < LIB_TOKENS &&
		   pTokens[pResource->tokenCount]) {
		pResource->tokens[pResource->tokenCount] =
			pTokens[pResource->tokenCount];
		pResource->tokenCount++;
	}
}

/** ****************************************************************************
 *
 * \brief	Parse the entry table of one library file.
 *
 * \param	fileIndex		0 for Lib1, 1 for Lib2.
 * \param	pFile			The file contents.
 * \param	size			The file size in bytes.
 *
 * \retval	true	All entries were added to lib__resources.
 * \retval	false	The file is corrupt; the reason is logged.
 *
 ******************************************************************************/
static bool lib__parseLibrary(
	int				fileIndex,
	const uint8_t * pFile,
	size_t			size
) {
	const char * pLibraryName = fileIndex == 0 ? "lib1" : "lib2";

	if (size < 2) {
		plat_log("%s: file too small", pLibraryName);
		return false;
	}

	int	   count = lib__readU16(pFile);
	size_t dataStart = 2 + (size_t)count * LIB_ENTRY_SIZE;

	if (dataStart > size || lib__count + count > LIB_TOTAL_RESOURCES) {
		plat_log("%s: bad resource count %d", pLibraryName, count);
		return false;
	}

	for (int index = 0; index < count; index++) {
		const uint8_t * pEntry = pFile + 2 + index * LIB_ENTRY_SIZE;
		lib_Resource *	pResource = &lib__resources[lib__count];

		memset(pResource, 0, sizeof *pResource);
		pResource->width = lib__readU16(pEntry);
		pResource->height = lib__readU16(pEntry + 2);
		pResource->unpackedSize = lib__readU16(pEntry + 4);
		pResource->flag = pEntry[6];
		pResource->planeCount =
			pResource->flag == LIB_FLAG_MONO ? 1 : LIB_PC_PLANES;
		lib__readTokens(pResource, pEntry + 7);

		size_t	 start = dataStart + lib__readU32(pEntry + 24);
		uint16_t packedSize = lib__readU16(pEntry + 28);
		bool	 inFile = start + packedSize <= size;

		if (!inFile || packedSize == 0 || pFile[start] != LIB_MARKER) {
			plat_log(
				"%s/%03d: bad data offset",
				pLibraryName,
				index
			);
			return false;
		}

		pResource->pPacked = pFile + start + 1;
		pResource->packedSize = (uint16_t)(packedSize - 1);
		snprintf(
			pResource->name,
			sizeof pResource->name,
			"%s/%03d",
			pLibraryName,
			index
		);
		lib__count++;
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Parse the entry table of one Amiga library file.
 *
 * \param	pLibraryName	"libstart" or "lib", for names and messages.
 * \param	pFile			The file contents.
 * \param	size			The file size in bytes.
 *
 * \retval	true	All entries were added to lib__resources.
 * \retval	false	The file is corrupt; the reason is logged.
 *
 * \details	Big-endian u16 count, then 28-byte entries: +0 width, +2
 * 			height, +4 planes (1, 4, 5 or 6), +5 zero, +6 16 token bytes,
 * 			+22 u32 data offset from the end of the table, +26 u16 packed
 * 			size. The packed data has no start marker. Read by
 * 			FUN_000604ca (Amiga 5:04ca) into 32-byte records.
 *
 ******************************************************************************/
static bool lib__parseAmigaLibrary(
	const char *	pLibraryName,
	const uint8_t * pFile,
	size_t			size
) {
	if (size < 2) {
		plat_log("%s: file too small", pLibraryName);
		return false;
	}

	int	   count = lib__readBigU16(pFile);
	size_t dataStart = 2 + (size_t)count * LIB_AMIGA_ENTRY_SIZE;

	if (dataStart > size || lib__count + count > LIB_MAX_RESOURCES) {
		plat_log("%s: bad resource count %d", pLibraryName, count);
		return false;
	}

	for (int index = 0; index < count; index++) {
		const uint8_t * pEntry = pFile + 2 + index * LIB_AMIGA_ENTRY_SIZE;
		lib_Resource *	pResource = &lib__resources[lib__count];

		memset(pResource, 0, sizeof *pResource);
		pResource->width = lib__readBigU16(pEntry);
		pResource->height = lib__readBigU16(pEntry + 2);
		pResource->planeCount = pEntry[4];
		pResource->flag =
			pResource->planeCount == 1 ? LIB_FLAG_MONO : LIB_FLAG_IMAGE;
		lib__readTokens(pResource, pEntry + 6);

		long unpacked = (long)((pResource->width + 7) / 8) *
			pResource->height * pResource->planeCount;
		size_t	 start = dataStart + lib__readBigU32(pEntry + 22);
		uint16_t packedSize = lib__readBigU16(pEntry + 26);
		bool	 inFile = start <= size && packedSize <= size - start;
		bool	 validPlanes = pResource->planeCount >= 1 &&
			pResource->planeCount <= LIB_AMIGA_MAX_PLANES;

		if (!inFile || packedSize == 0 || !validPlanes ||
			unpacked > UINT16_MAX) {
			plat_log(
				"%s/%03d: bad entry",
				pLibraryName,
				index
			);
			return false;
		}

		pResource->unpackedSize = (uint16_t)unpacked;
		pResource->pPacked = pFile + start;
		pResource->packedSize = packedSize;
		snprintf(
			pResource->name,
			sizeof pResource->name,
			"%s/%03d",
			pLibraryName,
			index
		);
		lib__count++;
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Unpack the run-length data of a resource.
 *
 * \param	pResource		The resource.
 * \param	pOutput			Output buffer.
 * \param	outputSize		Size of the output buffer in bytes.
 *
 * \return	The number of bytes written, or -1 if the output would
 * 			overflow or the data ends early.
 *
 * \details	Port of LibDecode (1e92:0006). For each input byte: 0x00 or
 * 			0xFF followed by a count n gives the byte n + 1 times; one of
 * 			the resource's tokens gives a run from the token tables; any
 * 			other byte is copied as is. HUNK_25 (Amiga 25:0000) uses
 * 			00 00 and FF 00 to quote the first two token bytes.
 *
 ******************************************************************************/
static int lib__unpack(
	const lib_Resource * pResource,
	uint8_t *			 pOutput,
	int					 outputSize
) {
	uint8_t tokenNumber[256] = { 0 };

	for (int index = 0; index < pResource->tokenCount; index++) {
		tokenNumber[pResource->tokens[index]] = (uint8_t)(index + 1);
	}

	const uint8_t * pSource = pResource->pPacked;
	int				remaining = pResource->packedSize;
	int				written = 0;
	bool			amiga = amiga_looks();

	while (remaining > 0) {
		uint8_t code = *pSource++;
		uint8_t value;
		int		runLength;

		remaining--;

		if (code == 0x00 || code == 0xff) {
			if (remaining <= 0) {
				return -1;
			}

			remaining--;
			runLength = *pSource++ + 1;
			value = code;

			if (amiga && runLength == 1) {
				int index = code == 0x00 ? 0 : 1;

				if (index >= pResource->tokenCount) {
					return -1;
				}

				value = pResource->tokens[index];
			}

		} else if (tokenNumber[code]) {
			runLength = lib__pTokenLengths[tokenNumber[code] - 1];
			value = lib__pTokenValues[tokenNumber[code] - 1];

		} else {
			runLength = 1;
			value = code;
		}

		if (written + runLength > outputSize) {
			return -1;
		}

		memset(pOutput + written, value, (size_t)runLength);
		written += runLength;
	}

	return written;
}
