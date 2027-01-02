/** ****************************************************************************
 *
 * \file	files.c
 *
 * \brief	The original files of the game, in the app's own storage.
 *
 * \details	iOS has no functions to read ZIP files, but it has zlib, so
 * 			files_importZip reads the ZIP file's directory itself. It takes
 * 			only the last part of a name in it, so that no entry can be
 * 			written anywhere else.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <zlib.h>

#include "files.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define FILES_MAX_PATH	   64 /**< Longest path of a game file. */
#define FILES_MAX_NAME	   32 /**< Longer names are not the game's. */

#define ZIP_END_SIZE	   22		   /**< End record without its comment. */
#define ZIP_MAX_COMMENT	   65535	   /**< Longest comment after it. */
#define ZIP_ENTRY_SIZE	   46		   /**< Directory entry without texts. */
#define ZIP_LOCAL_SIZE	   30		   /**< Header before an entry's data. */
#define ZIP_END_MARK	   0x06054b50u /**< Starts the end record. */
#define ZIP_ENTRY_MARK	   0x02014b50u /**< Starts a directory entry. */
#define ZIP_LOCAL_MARK	   0x04034b50u /**< Starts a local header. */
#define ZIP_FLAG_ENCRYPTED 1		   /**< The entry has a password. */
#define ZIP_STORED		   0		   /**< Method: not compressed. */
#define ZIP_DEFLATED	   8		   /**< Method: deflate. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * A file of the game.
 */
typedef struct files__file_tag {
	files_Version version;	/**< The version it belongs to. */
	const char *  pName;	/**< The game's spelling of its name. */
	bool		  optional; /**< The game runs without it. */
} files__File;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static const files__File * files__find(
	const char * pName
);

static void files__path(
	const files__File * pFile,
	char *				pPath
);

static uint32_t files__read16(
	const uint8_t * pBytes
);

static uint32_t files__read32(
	const uint8_t * pBytes
);

static const uint8_t * files__zipEnd(
	const uint8_t * pZip,
	size_t			size
);

static void files__zipName(
	const uint8_t * pText,
	size_t			length,
	char *			pName
);

static bool files__zipEntry(
	const uint8_t * pZip,
	size_t			size,
	const uint8_t * pEntry,
	const char *	pName,
	files_Found *	pFound
);

static bool files__inflate(
	const uint8_t * pPacked,
	size_t			packedSize,
	uint8_t *		pData,
	size_t			size
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

static const char * const files__folders[FILES_VERSIONS] = {
	[FILES_DOS] = "original",
	[FILES_AMIGA] = "original/Amiga",
};

static const files__File files__files[] = {
	{ FILES_DOS,	 "Sr.exe",	   false },
	{ FILES_DOS,	 "Lib1",		 false },
	{ FILES_DOS,	 "Lib2",		 false },
	{ FILES_DOS,	 "Hot_data",	 false },
	{ FILES_DOS,	 "Hall_dat",	 true  },
	{ FILES_AMIGA, "Street_Rod", false },
	{ FILES_AMIGA, "libstart.p", false },
	{ FILES_AMIGA, "srl0.wave",	false },
	{ FILES_AMIGA, "srl1.wave",	false },
	{ FILES_AMIGA, "srl.ins",	  false },
	{ FILES_AMIGA, "srl.env",	  false },
	{ FILES_AMIGA, "msr.note",   false },
	{ FILES_AMIGA, "lib.p",		false },
	{ FILES_AMIGA, "SR_data",	  false },
};

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Tell whether a file belongs to the game.
 *
 * \param	pName			Its name without the folder, in any case.
 *
 * \retval	true	files_store takes it.
 * \retval	false	It is something else.
 *
 ******************************************************************************/
bool files_isGameFile(
	const char * pName
) {
	return files__find(pName) != NULL;
}

/** ****************************************************************************
 *
 * \brief	List the needed files of a version that were not copied yet.
 *
 * \param	version			The version.
 * \param	pNames			Output: their names, with commas between them.
 * \param	size			Size of pNames.
 *
 * \return	How many are missing; 0 when the version can be played.
 *
 ******************************************************************************/
int files_missing(
	files_Version version,
	char *		  pNames,
	size_t		  size
) {
	int	   count = 0;
	size_t length = 0;

	pNames[0] = '\0';

	for (size_t index = 0; index < sizeof files__files / sizeof *files__files;
		 index++) {
		const files__File * pFile = &files__files[index];
		char				path[FILES_MAX_PATH];
		struct stat			status;

		if (pFile->version != version || pFile->optional) {
			continue;
		}

		files__path(pFile, path);

		if (stat(path, &status) == 0) {
			continue;
		}

		if (length < size) {
			length += (size_t)snprintf(
				pNames + length,
				size - length,
				"%s%s",
				count > 0 ? ", " : "",
				pFile->pName
			);
		}

		count++;
	}

	return count;
}

/** ****************************************************************************
 *
 * \brief	Copy a file of the game into the app.
 *
 * \param	pName			Its name without the folder, in any case.
 * \param	pData			Its contents.
 * \param	size			Its size.
 * \param	pFound			The version it belongs to is marked here.
 *
 * \retval	true	The file was copied.
 * \retval	false	It is not one of the game, or it could not be written. An
 * 					earlier copy is still there.
 *
 ******************************************************************************/
bool files_store(
	const char *	pName,
	const uint8_t * pData,
	size_t			size,
	files_Found *	pFound
) {
	const files__File * pFile = files__find(pName);

	if (pFile == NULL || size > FILES_MAX_SIZE) {
		return false;
	}

	/* The folder of the Amiga version is in that of the DOS version. */
	(void)mkdir(files__folders[FILES_DOS], 0777);
	(void)mkdir(files__folders[pFile->version], 0777);

	char path[FILES_MAX_PATH];
	char part[FILES_MAX_PATH + 5];

	files__path(pFile, path);
	snprintf(part, sizeof part, "%s.part", path);

	FILE * pOutput = fopen(part, "wb");

	if (pOutput == NULL) {
		return false;
	}

	bool written = fwrite(pData, 1, size, pOutput) == size;

	written = fclose(pOutput) == 0 && written;

	if (!written || rename(part, path) != 0) {
		(void)remove(part);

		return false;
	}

	pFound->versions[pFile->version] = true;

	return true;
}

/** ****************************************************************************
 *
 * \brief	Copy the game's files in a ZIP file into the app.
 *
 * \param	pZip			The ZIP file.
 * \param	size			Its size.
 * \param	pFound			The versions it has files of are marked here.
 *
 * \retval	true	All of the game's files in it were copied, if any.
 * \retval	false	It is not a ZIP file, or a file in it is damaged, has a
 * 					password or could not be written.
 *
 ******************************************************************************/
bool files_importZip(
	const uint8_t * pZip,
	size_t			size,
	files_Found *	pFound
) {
	const uint8_t * pEnd = files__zipEnd(pZip, size);

	if (pEnd == NULL) {
		return false;
	}

	uint32_t count = files__read16(pEnd + 10);
	size_t	 offset = files__read32(pEnd + 16);

	while (count-- > 0) {
		if (offset > size || size - offset < ZIP_ENTRY_SIZE ||
			files__read32(pZip + offset) != ZIP_ENTRY_MARK) {
			return false;
		}

		const uint8_t * pEntry = pZip + offset;
		size_t			nameLength = files__read16(pEntry + 28);
		size_t			length = ZIP_ENTRY_SIZE + nameLength +
			files__read16(pEntry + 30) + files__read16(pEntry + 32);

		if (size - offset < length) {
			return false;
		}

		char name[FILES_MAX_NAME];

		files__zipName(pEntry + ZIP_ENTRY_SIZE, nameLength, name);

		if (files_isGameFile(name) &&
			!files__zipEntry(pZip, size, pEntry, name, pFound)) {
			return false;
		}

		offset += length;
	}

	return true;
}

/** ****************************************************************************
 *
 * \brief	Find a file of the game.
 *
 * \param	pName			Its name in any case.
 *
 * \return	The file, or NULL.
 *
 ******************************************************************************/
static const files__File * files__find(
	const char * pName
) {
	for (size_t index = 0; index < sizeof files__files / sizeof *files__files;
		 index++) {
		if (strcasecmp(files__files[index].pName, pName) == 0) {
			return &files__files[index];
		}
	}

	return NULL;
}

/** ****************************************************************************
 *
 * \brief	Where a file of the game is kept.
 *
 * \param	pFile			The file.
 * \param	pPath			Output: FILES_MAX_PATH characters.
 *
 ******************************************************************************/
static void files__path(
	const files__File * pFile,
	char *				pPath
) {
	snprintf(
		pPath,
		FILES_MAX_PATH,
		"%s/%s",
		files__folders[pFile->version],
		pFile->pName
	);
}

/** ****************************************************************************
 *
 * \brief	Read a 16-bit number, low byte first.
 *
 * \param	pBytes			Its bytes.
 *
 * \return	The number.
 *
 ******************************************************************************/
static uint32_t files__read16(
	const uint8_t * pBytes
) {
	return (uint32_t)pBytes[0] | (uint32_t)pBytes[1] << 8;
}

/** ****************************************************************************
 *
 * \brief	Read a 32-bit number, low byte first.
 *
 * \param	pBytes			Its bytes.
 *
 * \return	The number.
 *
 ******************************************************************************/
static uint32_t files__read32(
	const uint8_t * pBytes
) {
	return files__read16(pBytes) | files__read16(pBytes + 2) << 16;
}

/** ****************************************************************************
 *
 * \brief	Find the record at the end of a ZIP file.
 *
 * \param	pZip			The file.
 * \param	size			Its size.
 *
 * \return	The record, or NULL when this is not a ZIP file.
 *
 ******************************************************************************/
static const uint8_t * files__zipEnd(
	const uint8_t * pZip,
	size_t			size
) {
	for (size_t comment = 0; comment <= ZIP_MAX_COMMENT; comment++) {
		if (size < ZIP_END_SIZE + comment) {
			break;
		}

		const uint8_t * pEnd = pZip + size - ZIP_END_SIZE - comment;

		if (files__read32(pEnd) == ZIP_END_MARK &&
			files__read16(pEnd + 20) == comment) {
			return pEnd;
		}
	}

	return NULL;
}

/** ****************************************************************************
 *
 * \brief	Take the last part of a path in a ZIP file.
 *
 * \param	pText			The path, without a terminator.
 * \param	length			Its length.
 * \param	pName			Output: FILES_MAX_NAME characters; empty when the
 * 							name is too long for one of the game.
 *
 ******************************************************************************/
static void files__zipName(
	const uint8_t * pText,
	size_t			length,
	char *			pName
) {
	size_t start = length;

	while (start > 0 && pText[start - 1] != '/' && pText[start - 1] != '\\') {
		start--;
	}

	length -= start;

	if (length >= FILES_MAX_NAME) {
		length = 0;
	}

	memcpy(pName, pText + start, length);
	pName[length] = '\0';
}

/** ****************************************************************************
 *
 * \brief	Copy a file in a ZIP file into the app.
 *
 * \param	pZip			The ZIP file.
 * \param	size			Its size.
 * \param	pEntry			The file's directory entry.
 * \param	pName			The file's name.
 * \param	pFound			The version it belongs to is marked here.
 *
 * \retval	true	The file was copied.
 * \retval	false	It is damaged, has a password or could not be written.
 *
 ******************************************************************************/
static bool files__zipEntry(
	const uint8_t * pZip,
	size_t			size,
	const uint8_t * pEntry,
	const char *	pName,
	files_Found *	pFound
) {
	uint32_t flags = files__read16(pEntry + 8);
	uint32_t method = files__read16(pEntry + 10);
	uint32_t checksum = files__read32(pEntry + 16);
	size_t	 packedSize = files__read32(pEntry + 20);
	size_t	 dataSize = files__read32(pEntry + 24);
	size_t	 offset = files__read32(pEntry + 42);

	if ((flags & ZIP_FLAG_ENCRYPTED) != 0 || dataSize > FILES_MAX_SIZE ||
		offset > size || size - offset < ZIP_LOCAL_SIZE ||
		files__read32(pZip + offset) != ZIP_LOCAL_MARK) {
		return false;
	}

	/* The texts here can be longer than those in the directory. */
	offset += ZIP_LOCAL_SIZE + files__read16(pZip + offset + 26) +
		files__read16(pZip + offset + 28);

	if (offset > size || size - offset < packedSize) {
		return false;
	}

	/* One byte more, because an empty file would allocate nothing. */
	uint8_t * pData = malloc(dataSize + 1);

	if (pData == NULL) {
		return false;
	}

	bool read = false;

	if (method == ZIP_STORED && packedSize == dataSize) {
		memcpy(pData, pZip + offset, dataSize);
		read = true;
	} else if (method == ZIP_DEFLATED) {
		read = files__inflate(pZip + offset, packedSize, pData, dataSize);
	}

	bool stored = read && crc32(0, pData, (uInt)dataSize) == checksum &&
		files_store(pName, pData, dataSize, pFound);

	free(pData);

	return stored;
}

/** ****************************************************************************
 *
 * \brief	Unpack deflated data.
 *
 * \param	pPacked			The packed data.
 * \param	packedSize		Its size.
 * \param	pData			Output: the data, with room for one byte more.
 * \param	size			Its size.
 *
 * \retval	true	The data has exactly this size.
 * \retval	false	It is damaged.
 *
 ******************************************************************************/
static bool files__inflate(
	const uint8_t * pPacked,
	size_t			packedSize,
	uint8_t *		pData,
	size_t			size
) {
	z_stream stream = {
		.next_in = (Bytef *)pPacked,
		.avail_in = (uInt)packedSize,
		.next_out = pData,
		.avail_out = (uInt)size + 1,
	};

	/* Negative: no zlib header around the data. */
	if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
		return false;
	}

	int result = inflate(&stream, Z_FINISH);

	inflateEnd(&stream);

	return result == Z_STREAM_END && stream.total_out == size;
}
