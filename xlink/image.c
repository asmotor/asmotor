/*  Copyright 2008-2026 Carsten Elton Sorensen and contributors

    This file is part of ASMotor.

    ASMotor is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    ASMotor is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with ASMotor.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <assert.h>
#include <memory.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// From util
#include "file.h"
#include "fmath.h"
#include "map.h"
#include "mem.h"

// From xlink
#include "object.h"
#include "section.h"
#include "str.h"
#include "xlink.h"

#define WRITE_BLOCK_SIZE 16384

static void
freeVecFileHandle(intptr_t userData, intptr_t v) {
	fclose((FILE*) v);
}

static void
writeRepeatedBytes(FILE* fileHandle, void* data, uint32_t offset, int bytes) {
	fseek(fileHandle, offset, SEEK_SET);
	while (bytes > 0) {
		uint32_t towrite = bytes > WRITE_BLOCK_SIZE ? WRITE_BLOCK_SIZE : bytes;
		if (towrite != fwrite(data, 1, towrite, fileHandle))
			error("Disk possibly full");
		bytes -= towrite;
	}
}

static void*
allocEmptyBytes(void) {
	void* data = (char*) mem_Alloc(WRITE_BLOCK_SIZE);
	if (data == NULL)
		error("Out of memory");

	memset(data, 0xFF, WRITE_BLOCK_SIZE);

	return data;
}

static FILE*
getFileHandle(map_t* fileHandles, uint32_t overlay) {
	intptr_t int_file;
	if (map_Value(fileHandles, overlay, &int_file)) {
		return (FILE*) int_file;
	}

	string* name = str_CreateFormat("%s.%d", g_outputFilename, overlay);
	FILE* new_handle = fopen(str_String(name), "w+b");

	map_Insert(fileHandles, overlay, (intptr_t) new_handle);
	str_Free(name);

	return new_handle;
}

static void
internalWriteBinary(map_t* fileHandles, int padding) {
	FILE* mainFile = getFileHandle(fileHandles, UINT32_MAX);
	assert(mainFile != NULL);

	uint32_t headerSize = ftell(mainFile);
	char* emptyBytes = allocEmptyBytes();

	for (SSection* section = sect_Sections; section != NULL; section = section->nextSection) {
		//	This is a special exported EQU symbol section
		if (sect_IsEquSection(section))
			continue;

		if (section->used && section->assigned && section->imageLocation != -1 && section->group->type != GROUP_BSS) {
			uint32_t startOffset = section->imageLocation;

			if (section->overlay == UINT32_MAX) {
				startOffset += headerSize;
			}

			uint32_t endOffset = startOffset + section->size;
			FILE* file = getFileHandle(fileHandles, section->overlay);
			uint32_t currentFileSize = fsize(file);

			if (startOffset > currentFileSize) {
				fseek(file, currentFileSize, SEEK_SET);
				writeRepeatedBytes(file, emptyBytes, currentFileSize, startOffset - currentFileSize);
			}

			fseek(file, startOffset, SEEK_SET);
			fwrite(section->data, 1, section->size, file);
			if (endOffset > currentFileSize)
				currentFileSize = endOffset;

			fflush(file);
		}
	}

	if (padding != -1) {
		uint32_t mainFileSize = fsize(mainFile);
		int bytesToPad = padding == 0 ? (2u << log2n(mainFileSize)) - mainFileSize : padding - mainFileSize % padding;
		writeRepeatedBytes(mainFile, emptyBytes, mainFileSize, bytesToPad);
	}

	mem_Free(emptyBytes);
}

static bool
intKeyEquals(intptr_t userData, intptr_t element1, intptr_t element2) {
	return element1 == element2;
}

static uint32_t
intKeyHash(intptr_t userData, intptr_t element) {
	return (uint32_t) element;
}

static void
intKeyFree(intptr_t userData, intptr_t element) {}

extern void
image_WriteBinaryToFile(FILE* fileHandle, int padding) {
	map_t* fileHandles = map_Create(intKeyEquals, intKeyHash, intKeyFree, freeVecFileHandle);
	map_Insert(fileHandles, UINT32_MAX, (intptr_t) fileHandle);

	internalWriteBinary(fileHandles, padding);

	map_Free(fileHandles);
}

/* The first section the binary writer places at image offset 0.  The writer
   skips EQU (groupless) sections -- every xasm object carries an
   exported-constants one, and RREL objects carry per-module absolute
   sections -- plus unused, unassigned and BSS sections; none of those occupy
   image bytes, so the entry predicate must look past them too. */
static SSection*
firstImageSection(void) {
	for (SSection* section = sect_Sections; section != NULL; section = section->nextSection) {
		if (sect_IsEquSection(section))
			continue;
		if (section->used && section->assigned && section->imageLocation != -1 && section->group->type != GROUP_BSS)
			return section;
	}
	return NULL;
}

/* The entry symbol must be a code symbol in a section that gets written.
   Every xasm object carries an exported-constants (EQU) section, and the
   assembler mirrors the labels of pinned sections there as section-relative
   EQU exports -- the mechanism by which xlink roots pinned sections -- so
   those shadows must not answer the entry query: search the real sections
   first.  Symbols that exist only in EQU sections (machine-definition
   linker symbols, RREL absolute symbols) fall through to the global search
   and are then judged by the predicate below. */
static SSymbol*
findEntryInRealSections(const char* entry) {
	for (SSection* section = sect_Sections; section != NULL; section = section->nextSection) {
		if (sect_IsEquSection(section))
			continue;
		for (uint32_t i = 0; i < section->totalSymbols; ++i) {
			SSymbol* symbol = &section->symbols[i];
			if ((symbol->type == SYM_EXPORT || symbol->type == SYM_LINKER) && strcmp(symbol->name, entry) == 0)
				return symbol;
		}
	}
	return NULL;
}

/* Amiga-style entry validation, shared by the binary and HC800 writers: with
   -e (or -s, which sets it) given, the entry symbol must be exported and sit
   at the first location of the first section -- the first byte of the flat
   binary image, and address $0000 for the HC800 NP executable, which the
   kernel reti's to.  A mismatch writes nothing and fails the build, exactly
   as the Amiga hunk writer does. */
extern void
image_CheckEntry(const char* entry) {
	if (entry == NULL)
		return;

	SSymbol* entrySymbol = findEntryInRealSections(entry);
	if (entrySymbol == NULL)
		entrySymbol = sect_FindExportedSymbol(entry);
	if (entrySymbol == NULL)
		error("Entry symbol \"%s\" not found (it must be exported)", entry);
	if (entrySymbol->section != firstImageSection() || entrySymbol->value != 0)
		error("The entry symbol must be the first location of the first section in this file format");
}

extern void
image_WriteBinary(const char* outputFilename, int padding, const char* entry) {
	image_CheckEntry(entry);

	FILE* fileHandle = fopen(g_outputFilename, "w+b");
	if (fileHandle == NULL) {
		error("Unable to open \"%s\" for writing", g_outputFilename);
	}

	image_WriteBinaryToFile(fileHandle, padding);
}
