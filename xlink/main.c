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

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "str.h"

#include "amiga.h"
#include "assign.h"
#include "coco.h"
#include "commodore.h"
#include "foenix.h"
#include "gameboy.h"
#include "group.h"
#include "hc800.h"
#include "image.h"
#include "listfile.h"
#include "machinedefinition.h"
#include "mapfile.h"
#include "object.h"
#include "patch.h"
#include "section.h"
#include "sega.h"
#include "smart.h"
#include "xlink.h"

#define FF_GAME_BOY      (FILE_FORMAT_BINARY | FILE_FORMAT_GAME_BOY)
#define FF_AMIGA         (FILE_FORMAT_BINARY | FILE_FORMAT_AMIGA_EXECUTABLE | FILE_FORMAT_AMIGA_LINK_OBJECT)
#define FF_CBM           (FILE_FORMAT_BINARY | FILE_FORMAT_CBM_PRG)
#define FF_MEGA_DRIVE    (FILE_FORMAT_BINARY | FILE_FORMAT_MEGA_DRIVE)
#define FF_MASTER_SYSTEM (FILE_FORMAT_BINARY | FILE_FORMAT_MASTER_SYSTEM)
#define FF_HC800_KERNEL  (FILE_FORMAT_BINARY | FILE_FORMAT_HC800_KERNEL)
#define FF_HC800         (FILE_FORMAT_BINARY | FILE_FORMAT_HC800)
#define FF_FOENIX_A2560  (FILE_FORMAT_BINARY | FILE_FORMAT_PGZ)
#define FF_FOENIX_F256   (FILE_FORMAT_BINARY | FILE_FORMAT_F256_KUP | FILE_FORMAT_F256_KUP_PAD | FILE_FORMAT_PGZ)
#define FF_COCO          (FILE_FORMAT_BINARY | FILE_FORMAT_COCO_BIN)
#define FF_MEGA65        (FILE_FORMAT_BINARY | FILE_FORMAT_MEGA65_PRG)

FileFormat g_allowedFormats = 0;
uint16_t g_cbmHeaderAddress = 0;

static FileFormat g_outputFormat = FILE_FORMAT_NONE;
static uint8_t* g_hc800Config = NULL;
static int g_binaryPad = -1;
static const char* g_smartlink = NULL;
static const char* g_entry = NULL;
static const char* g_mapFilename = NULL;
static const char* g_listFilename = NULL;
static bool g_targetDefined = false;

const char* g_outputFilename = NULL;

static bool
format_SupportsReloc(FileFormat type) {
	return type == FILE_FORMAT_AMIGA_EXECUTABLE || type == FILE_FORMAT_AMIGA_LINK_OBJECT;
}

static bool
format_SupportsOverlay(FileFormat type) {
	return type == FILE_FORMAT_CBM_PRG || type == FILE_FORMAT_MEGA65_PRG;
}

static bool
format_SupportsOnlySectionRelativeReloc(FileFormat type) {
	return type == FILE_FORMAT_AMIGA_EXECUTABLE;
}

static bool
format_SupportsImports(FileFormat type) {
	return type == FILE_FORMAT_AMIGA_LINK_OBJECT;
}

static void
printUsage(void) {
	printf("xlink (ASMotor v" ASMOTOR_VERSION ")\n"
	       "\n"
	       "Usage: xlink [options] file1 [file2 [... filen]]\n"
	       "\n"
	       "Options: (a forward slash (/) can be used instead of the dash (-))\n"
	       "\n"
	       "    -h  This text\n"
	       "\n"
	       "    -a <file>  Machine definition file\n"
	       "\n"
	       "    -c <config>  Machine definition\n"
	       "          -c amiga     Amiga\n"
	       "          -c cbm64     Commodore 64\n"
	       "          -c cbm128    Commodore 128 unbanked\n"
	       "          -c cbm128f   Commodore 128 Function ROM (32 KiB)\n"
	       "          -c cbm128fl  Commodore 128 Function ROM Low (16 KiB)\n"
	       "          -c cbm128fh  Commodore 128 Function ROM High (16 KiB)\n"
	       "          -c cbm264    Commodore 264/TED series\n"
	       "          -c ngb       Game Boy ROM image\n"
	       "          -c ngbs      Game Boy small mode (32 KiB)\n"
	       "          -c smd       Sega Mega Drive\n"
	       "          -c sms       Sega Master System (32 KiB)\n"
	       "          -c smsb      Sega Master System banked (64+ KiB)\n"
	       "          -c hc8b      HC800 16 KiB ROM\n"
	       "          -c hc8s      HC800 small mode (64 KiB text + data + bss)\n"
	       "          -c hc8sh     HC800 small Harvard mode (64 KiB text + data, 64 KiB data + bss)\n"
	       "          -c hc8m      HC800 medium mode (32 KiB text + data + bss, 32 KiB sized\n"
	       "                       banks text)\n"
	       "          -c hc8mh     HC800 medium Harvard executable (32 KiB text + 32 KiB\n"
	       "                       sized text banks, 64 KiB data + bss)\n"
	       "          -c hc8l      HC800 large mode (32 KiB text + data + bss, 32 KiB sized\n"
	       "                       banks text + data + bss)\n"
	       "          -c fxa2560x  Foenix A2560X/K\n"
	       "          -c fxf256jrs Foenix F256 Jr. small mode (64 KiB, I/O hole)\n"
	       "          -c coco      Tandy TRS-80 Color Computer\n"
	       "          -c mega65    MEGA65 unbanked\n"
	       "\n"
	       "    -e <symbol>  Code entry point when supported by output format.\n"
	       "                 Will override \"-s\" option\n"
	       "\n"
	       "    -f <format>  File format\n"
	       "          -f amigaexe  Amiga executable\n"
	       "          -f amigalink Amiga link object\n"
	       "          -f bin       Binary\n"
	       "          -f cbm       Commodore .PRG\n"
	       "          -f ngb       Game Boy ROM\n"
	       "          -f smd       Sega Mega Drive/Genesis ROM\n"
	       "          -f sms       Sega Master System ROM\n"
	       "          -f hc800     HC800 executable\n"
	       "          -f hc800k    HC800 kernel\n"
	       "          -f fxpgz     Foenix PGZ\n"
	       "          -f fxkup     Foenix F256 Kernel User Program\n"
	       "          -f fxkupp    Foenix F256 Kernel User Program, slot padding\n"
	       "          -f cocobin   TRS-80 Color Computer .bin\n"
	       "          -f mega65    MEGA65 .PRG\n"
	       "\n"
	       "    -l <listfile> Write a listfile to <listfile>\n"
	       "\n"
	       "    -m <mapfile>  Write a mapfile to <mapfile>\n"
	       "\n"
	       "    -o <output>   Write output to file <output>\n"
	       "\n"
	       "    -s <symbol>   Strip unused sections, rooting the section containing <symbol>\n"
	       "                  <symbol> is used as entry point when support by output format\n");
	exit(EXIT_SUCCESS);
}

static void
handleFileFormatOption(const string* target) {
	if (str_EqualConst(target, "amigaexe")) { /* Amiga executable */
		g_outputFormat = FILE_FORMAT_AMIGA_EXECUTABLE;
	} else if (str_EqualConst(target, "amigalink")) { /* Amiga executable */
		g_outputFormat = FILE_FORMAT_AMIGA_LINK_OBJECT;
	} else if (str_EqualConst(target, "bin")) { /* Binary */
		g_outputFormat = FILE_FORMAT_BINARY;
	} else if (str_EqualConst(target, "cbm")) { /* Commodore .prg */
		g_outputFormat = FILE_FORMAT_CBM_PRG;
	} else if (str_EqualConst(target, "ngb")) { /* Gameboy ROM image */
		g_outputFormat = FILE_FORMAT_GAME_BOY;
	} else if (str_EqualConst(target, "smd")) { /* Sega Mega Drive/Genesis */
		g_outputFormat = FILE_FORMAT_MEGA_DRIVE;
	} else if (str_EqualConst(target, "sms")) { /* Sega Master System */
		g_outputFormat = FILE_FORMAT_MASTER_SYSTEM;
	} else if (str_EqualConst(target, "hc800k")) { /* HC800 16 KiB text + data, 16 KiB bss */
		g_outputFormat = FILE_FORMAT_HC800_KERNEL;
	} else if (str_EqualConst(target, "hc800")) { /* HC800, CODE: 64 KiB text + data + bss */
		g_outputFormat = FILE_FORMAT_HC800;
	} else if (str_EqualConst(target, "fxpgz")) { /* Foenix PGZ */
		g_outputFormat = FILE_FORMAT_PGZ;
	} else if (str_EqualConst(target, "fxkup")) { /* Foenix F256 Kernel User Program */
		g_outputFormat = FILE_FORMAT_F256_KUP;
	} else if (str_EqualConst(target, "fxkupp")) { /* Foenix F256 Kernel User Program */
		g_outputFormat = FILE_FORMAT_F256_KUP_PAD;
	} else if (str_EqualConst(target, "cocobin")) { /* CoCo BIN */
		g_outputFormat = FILE_FORMAT_COCO_BIN;
	} else if (str_EqualConst(target, "mega65")) { /* MEGA65 .prg */
		g_outputFormat = FILE_FORMAT_MEGA65_PRG;
	} else {
		error("Unknown format \"%s\"", str_String(target));
	}
}

static void
handleLegacyTargetOption(const string* target) {
	if (str_EqualConst(target, "a")) { /* Amiga executable */
		group_SetupAmiga();
		g_outputFormat = FILE_FORMAT_AMIGA_EXECUTABLE;
		g_allowedFormats = FF_AMIGA;
	} else if (str_EqualConst(target, "b")) { /* Amiga link object */
		group_SetupAmiga();
		g_outputFormat = FILE_FORMAT_AMIGA_LINK_OBJECT;
		g_allowedFormats = FF_AMIGA;
	} else if (str_EqualConst(target, "g")) { /* Gameboy ROM image */
		group_SetupGameboy();
		g_outputFormat = FILE_FORMAT_GAME_BOY;
		g_allowedFormats = FF_GAME_BOY;
	} else if (str_EqualConst(target, "s")) { /* Gameboy small mode ROM image */
		group_SetupSmallGameboy();
		g_outputFormat = FILE_FORMAT_GAME_BOY;
		g_allowedFormats = FF_GAME_BOY;
	} else if (str_EqualConst(target, "c64")) { /* Commodore 64 .prg */
		commodore_SetupCommodore64();
		g_cbmHeaderAddress = 0x0801;
		g_outputFormat = FILE_FORMAT_CBM_PRG;
		g_allowedFormats = FF_CBM;
	} else if (str_EqualConst(target, "c128")) { /* Commodore 128 .prg */
		commodore_SetupUnbankedCommodore128();
		g_cbmHeaderAddress = 0x1C01;
		g_outputFormat = FILE_FORMAT_CBM_PRG;
		g_allowedFormats = FF_CBM;
	} else if (str_EqualConst(target, "c128f")) { /* Commodore 128 Function ROM */
		commodore_SetupCommodore128FunctionROM();
		g_outputFormat = FILE_FORMAT_BINARY;
		g_allowedFormats = FILE_FORMAT_BINARY;
		g_binaryPad = 0x8000;
	} else if (str_EqualConst(target, "c128fl")) { /* Commodore 128 Function ROM Low */
		commodore_SetupCommodore128FunctionROMLow();
		g_outputFormat = FILE_FORMAT_BINARY;
		g_allowedFormats = FILE_FORMAT_BINARY;
		g_binaryPad = 0x4000;
	} else if (str_EqualConst(target, "c128fh")) { /* Commodore 128 Function ROM High */
		commodore_SetupCommodore128FunctionROMHigh();
		g_allowedFormats = FILE_FORMAT_BINARY;
		g_binaryPad = 0x4000;
	} else if (str_EqualConst(target, "c264")) { /* Commodore 264 series .prg */
		commodore_SetupCommodore264();
		g_cbmHeaderAddress = 0x1001;
		g_outputFormat = FILE_FORMAT_CBM_PRG;
		g_allowedFormats = FF_CBM;
	} else if (str_EqualConst(target, "md")) { /* Sega Mega Drive/Genesis */
		group_SetupSegaMegaDrive();
		g_outputFormat = FILE_FORMAT_MEGA_DRIVE;
		g_allowedFormats = FF_MEGA_DRIVE;
	} else if (str_EqualConst(target, "ms8")) { /* Sega Master System 8 KiB */
		group_SetupSegaMasterSystem(0x2000);
		g_outputFormat = FILE_FORMAT_MASTER_SYSTEM;
		g_allowedFormats = FF_MASTER_SYSTEM;
		g_binaryPad = 0x2000;
	} else if (str_EqualConst(target, "ms16")) { /* Sega Master System 16 KiB */
		group_SetupSegaMasterSystem(0x4000);
		g_outputFormat = FILE_FORMAT_MASTER_SYSTEM;
		g_allowedFormats = FF_MASTER_SYSTEM;
		g_binaryPad = 0x4000;
	} else if (str_EqualConst(target, "ms32")) { /* Sega Master System 32 KiB */
		group_SetupSegaMasterSystem(0x8000);
		g_outputFormat = FILE_FORMAT_MASTER_SYSTEM;
		g_allowedFormats = FF_MASTER_SYSTEM;
		g_binaryPad = 0x8000;
	} else if (str_EqualConst(target, "ms48")) { /* Sega Master System 48 KiB */
		group_SetupSegaMasterSystem(0xC000);
		g_outputFormat = FILE_FORMAT_MASTER_SYSTEM;
		g_allowedFormats = FF_MASTER_SYSTEM;
		g_binaryPad = 0xC000;
	} else if (str_EqualConst(target, "msb")) { /* Sega Master System 64+ KiB */
		group_SetupSegaMasterSystemBanked();
		g_outputFormat = FILE_FORMAT_MASTER_SYSTEM;
		g_allowedFormats = FF_MASTER_SYSTEM;
		g_binaryPad = 0;
	} else if (str_EqualConst(target, "hc8b")) { /* HC800 16 KiB text + data, 16 KiB bss */
		group_SetupHC8XXROM();
		g_outputFormat = FILE_FORMAT_HC800_KERNEL;
		g_allowedFormats = FF_HC800_KERNEL;
		g_binaryPad = 0;
	} else if (str_EqualConst(target, "hc8s")) { /* HC800, CODE: 64 KiB text + data + bss */
		group_SetupHC8XXSmall();
		g_outputFormat = FILE_FORMAT_HC800;
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigSmall;
	} else if (str_EqualConst(target, "hc8sh")) { /* HC800 CODE: 64 KiB text, DATA: 64 KiB data + bss */
		group_SetupHC8XXSmallHarvard();
		g_outputFormat = FILE_FORMAT_HC800;
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigSmallHarvard;
	} else if (str_EqualConst(target, "hc8m")) { /* HC800, CODE: 32 KiB text + data + bss, CODE: 32 KiB sized banks text */
		group_SetupHC8XXMedium();
		g_outputFormat = FILE_FORMAT_HC800;
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigMedium;
	} else if (str_EqualConst(target,
	                          "hc8mh")) { /* HC800, CODE: 32 KiB text, CODE: 32 KiB sized text banks, DATA: 64 KiB data + bss */
		group_SetupHC8XXMediumHarvard();
		g_outputFormat = FILE_FORMAT_HC800;
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigMediumHarvard;
	} else if (str_EqualConst(target,
	                          "hc8l")) { /* HC800, CODE: 32 KiB text + data + bss, CODE: 32 KiB sized banks text + data + bss */
		group_SetupHC8XXLarge();
		g_outputFormat = FILE_FORMAT_HC800;
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigLarge;
	} else if (str_EqualConst(target, "fxa2560x")) { /* Foenix A2560X/K */
		foenix_SetupFoenixA2560XGroups();
		g_outputFormat = FILE_FORMAT_PGZ;
		g_allowedFormats = FF_FOENIX_A2560;
	} else if (str_EqualConst(target, "fxf256jrs")) { /* Foenix F256 Jr */
		foenix_SetupFoenixF256JrSmallGroups();
		g_outputFormat = FILE_FORMAT_PGZ;
		g_allowedFormats = FF_FOENIX_F256;
	} else if (str_EqualConst(target, "coco")) { /* TRS Color Computer */
		group_SetupCoCo();
		g_outputFormat = FILE_FORMAT_COCO_BIN;
		g_allowedFormats = FF_COCO;
	} else {
		error("Unknown target \"%s\"", str_String(target));
	}
}

static void
handleMemoryConfigurationOption(const string* target) {
	if (str_EqualConst(target, "amiga")) { /* Amiga */
		group_SetupAmiga();
		g_allowedFormats = FF_AMIGA;
	} else if (str_EqualConst(target, "c64")) { /* Commodore 64 .prg */
		commodore_SetupCommodore64();
		g_cbmHeaderAddress = 0x0801;
		g_allowedFormats = FF_CBM;
	} else if (str_EqualConst(target, "c128")) { /* Commodore 128 .prg */
		commodore_SetupUnbankedCommodore128();
		g_cbmHeaderAddress = 0x1C01;
		g_allowedFormats = FF_CBM;
	} else if (str_EqualConst(target, "c128f")) { /* Commodore 128 Function ROM */
		commodore_SetupCommodore128FunctionROM();
		g_allowedFormats = FILE_FORMAT_BINARY;
		g_binaryPad = 0x8000;
	} else if (str_EqualConst(target, "c128fl")) { /* Commodore 128 Function ROM Low */
		commodore_SetupCommodore128FunctionROMLow();
		g_allowedFormats = FILE_FORMAT_BINARY;
		g_binaryPad = 0x4000;
	} else if (str_EqualConst(target, "c128fh")) { /* Commodore 128 Function ROM High */
		commodore_SetupCommodore128FunctionROMHigh();
		g_allowedFormats = FILE_FORMAT_BINARY;
		g_binaryPad = 0x4000;
	} else if (str_EqualConst(target, "c264")) { /* Commodore 264 series .prg */
		commodore_SetupCommodore264();
		g_cbmHeaderAddress = 0x1001;
		g_allowedFormats = FF_CBM;
	} else if (str_EqualConst(target, "ngb")) { /* Gameboy ROM image */
		group_SetupGameboy();
		g_allowedFormats = FF_GAME_BOY;
	} else if (str_EqualConst(target, "ngbs")) { /* Gameboy small mode ROM image */
		group_SetupSmallGameboy();
		g_allowedFormats = FF_GAME_BOY;
	} else if (str_EqualConst(target, "smd")) { /* Sega Mega Drive/Genesis */
		group_SetupSegaMegaDrive();
		g_allowedFormats = FF_MEGA_DRIVE;
	} else if (str_EqualConst(target, "sms8")) { /* Sega Master System 8 KiB */
		group_SetupSegaMasterSystem(0x2000);
		g_allowedFormats = FF_MASTER_SYSTEM;
		g_binaryPad = 0x2000;
	} else if (str_EqualConst(target, "sms16")) { /* Sega Master System 16 KiB */
		group_SetupSegaMasterSystem(0x4000);
		g_allowedFormats = FF_MASTER_SYSTEM;
		g_binaryPad = 0x4000;
	} else if (str_EqualConst(target, "sms32")) { /* Sega Master System 32 KiB */
		group_SetupSegaMasterSystem(0x8000);
		g_allowedFormats = FF_MASTER_SYSTEM;
		g_binaryPad = 0x8000;
	} else if (str_EqualConst(target, "smsb")) { /* Sega Master System 64+ KiB */
		group_SetupSegaMasterSystemBanked();
		g_allowedFormats = FF_MASTER_SYSTEM;
		g_binaryPad = 0;
	} else if (str_EqualConst(target, "hc800b")) { /* HC800 16 KiB text + data, 16 KiB bss */
		group_SetupHC8XXROM();
		g_allowedFormats = FF_HC800_KERNEL;
		g_binaryPad = 0;
	} else if (str_EqualConst(target, "hc8s")) { /* HC800, CODE: 64 KiB text + data + bss */
		group_SetupHC8XXSmall();
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigSmall;
	} else if (str_EqualConst(target, "hc8sh")) { /* HC800 CODE: 64 KiB text, DATA: 64 KiB data + bss */
		group_SetupHC8XXSmallHarvard();
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigSmallHarvard;
	} else if (str_EqualConst(target, "hc8m")) { /* HC800, CODE: 32 KiB text + data + bss, CODE: 32 KiB sized banks text */
		group_SetupHC8XXMedium();
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigMedium;
	} else if (str_EqualConst(target,
	                          "hc8mh")) { /* HC800, CODE: 32 KiB text, CODE: 32 KiB sized text banks, DATA: 64 KiB data + bss */
		group_SetupHC8XXMediumHarvard();
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigMediumHarvard;
	} else if (str_EqualConst(target,
	                          "hc8l")) { /* HC800, CODE: 32 KiB text + data + bss, CODE: 32 KiB sized banks text + data + bss */
		group_SetupHC8XXLarge();
		g_allowedFormats = FF_HC800;
		g_hc800Config = hc800_ConfigLarge;
	} else if (str_EqualConst(target, "fxa2560x")) { /* Foenix A2560X/K */
		foenix_SetupFoenixA2560XGroups();
		g_allowedFormats = FF_FOENIX_A2560;
	} else if (str_EqualConst(target, "fxf256jrs")) { /* Foenix F256 Jr */
		foenix_SetupFoenixF256JrSmallGroups();
		g_allowedFormats = FF_FOENIX_F256;
	} else if (str_EqualConst(target, "coco")) { /* TRS Color Computer */
		group_SetupCoCo();
		g_allowedFormats = FF_COCO;
	} else if (str_EqualConst(target, "mega65")) { /* MEGA65 */
		commodore_SetupMega65();
		g_allowedFormats = FF_MEGA65;
	} else {
		error("Unknown target \"%s\"", str_String(target));
	}
}

static void
writeOutput(void) {
	switch (g_outputFormat) {
		case FILE_FORMAT_NONE:
			error("Output format not specified");
			break;
		case FILE_FORMAT_MEGA_DRIVE:
			sega_WriteMegaDriveImage(g_outputFilename);
			break;
		case FILE_FORMAT_MASTER_SYSTEM:
			sega_WriteMasterSystemImage(g_outputFilename, g_binaryPad);
			break;
		case FILE_FORMAT_GAME_BOY:
			gameboy_WriteImage(g_outputFilename);
			break;
		case FILE_FORMAT_BINARY:
			image_WriteBinary(g_outputFilename, g_binaryPad, g_entry);
			break;
		case FILE_FORMAT_CBM_PRG:
			commodore_WritePrg(g_outputFilename, g_entry, g_cbmHeaderAddress);
			break;
		case FILE_FORMAT_AMIGA_EXECUTABLE:
			amiga_WriteExecutable(g_outputFilename, g_entry, false);
			break;
		case FILE_FORMAT_AMIGA_LINK_OBJECT:
			amiga_WriteLinkObject(g_outputFilename, false);
			break;
		case FILE_FORMAT_HC800_KERNEL:
			hc800_WriteKernal(g_outputFilename);
			break;
		case FILE_FORMAT_HC800:
			hc800_WriteExecutable(g_outputFilename, g_hc800Config, g_entry);
			break;
		case FILE_FORMAT_PGZ:
			foenix_WriteExecutablePGZ(g_outputFilename, g_entry);
			break;
		case FILE_FORMAT_F256_KUP:
			foenix_WriteExecutableKUP(g_outputFilename, g_entry, false);
			break;
		case FILE_FORMAT_F256_KUP_PAD:
			foenix_WriteExecutableKUP(g_outputFilename, g_entry, true);
			break;
		case FILE_FORMAT_COCO_BIN:
			coco_WriteQuickloadBin(g_outputFilename, g_entry);
			break;
		case FILE_FORMAT_MEGA65_PRG:
			commodore_WriteMega65Prg(g_outputFilename, g_entry);
			break;
	}
}

static int
handleOption(const char* option, const char* nextArg) {
	/* Returns the number of command-line tokens consumed, 0 for unknown options. */
	const bool spaced = option[1] == 0;
	const char* argument = spaced ? nextArg : &option[1];
	switch (tolower(option[0])) {
		case '?':
		case 'h':
			printUsage();
			break;
		case 'a': { /* Memory map */
			if (g_targetDefined)
				error("more than one target (option \"a\", \"t\", \"c\") defined");

			g_targetDefined = true;
			{
				if (argument == NULL || argument[0] == 0)
					error("option \"%c\" needs an argument", (char)tolower(option[0]));
				string* filename = str_Create(argument);
				str_ToLowerReplace(&filename);
				mdef_Read(filename);
				str_Free(filename);
			}
			return spaced ? 2 : 1;
		}
		case 'c': { /* Memory configuration */
			if (g_targetDefined)
				error("more than one target (option \"a\", \"t\", \"c\") defined");

			g_targetDefined = true;
			{
				if (argument == NULL || argument[0] == 0)
					error("option \"%c\" needs an argument", (char)tolower(option[0]));
				string* target = str_Create(argument);
				str_ToLowerReplace(&target);
				handleMemoryConfigurationOption(target);
				str_Free(target);
			}
			return spaced ? 2 : 1;
		}
		case 'e': /* Entry point */
			if (argument == NULL || argument[0] == 0)
				error("option \"e\" needs an argument");
			g_entry = argument;

			return spaced ? 2 : 1;
		case 'f': { /* File format */
			{
				if (argument == NULL || argument[0] == 0)
					error("option \"%c\" needs an argument", (char)tolower(option[0]));
				string* target = str_Create(argument);
				str_ToLowerReplace(&target);
				handleFileFormatOption(target);
				str_Free(target);
			}
			return spaced ? 2 : 1;
		}
		case 'l': /* Map file */
			if (argument == NULL || argument[0] == 0)
				error("option \"l\" needs an argument");

			g_listFilename = argument;
			return spaced ? 2 : 1;
		case 'm': /* Map file */
			if (argument == NULL || argument[0] == 0)
				error("option \"m\" needs an argument");

			g_mapFilename = argument;
			return spaced ? 2 : 1;
		case 'o': /* Output filename */
			if (argument == NULL || argument[0] == 0)
				error("option \"o\" needs an argument");

			g_outputFilename = argument;
			return spaced ? 2 : 1;
		case 's': /* Smart linking */
			if (argument == NULL || argument[0] == 0)
				error("option \"s\" needs an argument");

			g_smartlink = argument;
			if (g_entry == NULL)
				g_entry = g_smartlink;

			return spaced ? 2 : 1;
		case 't': { /* Target */
			if (g_targetDefined)
				error("more than one target (option \"a\", \"t\", \"c\") defined");

			fprintf(stderr, "Warning: option -t is deprecated and has been replaced with -f and -c\n");
			g_targetDefined = true;

			{
				if (argument == NULL || argument[0] == 0)
					error("option \"%c\" needs an argument", (char)tolower(option[0]));
				string* target = str_Create(argument);
				str_ToLowerReplace(&target);
				handleLegacyTargetOption(target);
				str_Free(target);
			}
			return spaced ? 2 : 1;
		}
		default:
			break;
	}
	return 0;
}

int
main(int argc, char* argv[]) {
	int argn = 1;

	if (argc == 1) {
		printUsage();
	}

	while (argn < argc && (argv[argn][0] == '-' || argv[argn][0] == '/')) {
		int consumed = handleOption(&argv[argn][1], argn + 1 < argc ? argv[argn + 1] : NULL);
		if (consumed == 0)
			error("Unknown option \"%s\"", argv[argn]);
		argn += consumed;
	}

	if (!g_targetDefined) {
		error("No target machine defined");
	}

	if ((g_outputFormat & g_allowedFormats) == 0) {
		error("Memory/machine configuration does not support output format");
	}

	if (format_SupportsReloc(g_outputFormat) && (g_mapFilename != NULL || g_listFilename != NULL)) {
		error("Output format does not support producing a mapfile");
	}

	group_InitMemoryChunks();

	if (argn == argc) {
		error("No files specified");
	}

	while (argn < argc && argv[argn]) {
		obj_Read(argv[argn++]);
	}

	smart_Process(g_smartlink);

	if (group_NeedsOverlay() && !format_SupportsOverlay(g_outputFormat)) {
		error("Output format does not support overlay files");
	}

	if (!format_SupportsReloc(g_outputFormat)) {
		assign_Process();
		sect_SortSections();
		sect_ResolveUnresolved();
	}

	patch_Process(format_SupportsReloc(g_outputFormat), format_SupportsOnlySectionRelativeReloc(g_outputFormat),
	              format_SupportsImports(g_outputFormat));

	if (g_outputFilename != NULL) {
		writeOutput();
	}

	if (g_mapFilename != NULL)
		map_Write(g_mapFilename);
	if (g_listFilename != NULL)
		list_Write(g_listFilename);

	return EXIT_SUCCESS;
}
