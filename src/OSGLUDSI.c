/*
	OSGLUDSI.c

	Copyright (C) 2026 Paul C. Pratt, Tara Keeling

	You can redistribute this file and/or modify it under the terms
	of version 2 of the GNU General Public License as published by
	the Free Software Foundation.  You should have received a copy
	of the license along with this file; see the file COPYING.

	This file is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	license for more details.
*/

/*
	Operating System GLUe for SDL (1.2 and 2.0) library

	All operating system dependent code for the
	SDL Library should go here.

	This is also the "reference" implementation. General
	comments about what the platform dependent code
	does should go here, and not be repeated for each
	platform. Such comments are labeled with "OSGLUxxx common".

	The SDL port can be used to create a more native port. Once
	the SDL port runs on a new platform, the source code for
	Mini vMac and SDL can be merged together. Then any SDL code
	not used for this platform is removed, then a lot of clean
	up is done step by step to remove the rest of the SDL code.
	This technique is particular useful if you are not very
	familiar with the new platform. It is long but straightforward,
	and you can learn about the platform as you go. The Cocoa
	port was created this way, with no previous knowledge of
	Cocoa or Objective-C.

	The main entry point 'main' is at the end of this file.
*/

#include <assert.h>

#include "OSGCOMUI.h"
#include "OSGCOMUD.h"
#include "CNFUDPIC.h"

#include "nds/arm9/cache.h"
#include "nds/arm9/console.h"
#include "nds/arm9/video.h"
#include "nds/arm9/videoGL.h"
#include "nds/dma.h"
#include "nds/system.h"

#ifdef WantOSGLUDSI

#define ArraySize( a ) ( ( sizeof( ( a ) ) ) / sizeof( ( ( a ) )[ 0 ] ) )

#include "lvgl.h"
#include "ui.h"
#include "ui_selections.h"

#include "ui_events.h"


LOCALVAR blnr HaveSoundOut = falseblnr;

/* --- GBA Slot RAM utilities --- */

#if UseEXTRAM
#define SLOT2_SCRATCH_SIZE 16384

#include <nds/arm9/peripherals/slot2.h>
#include <nds/arm9/cache.h>
#include <nds/arm9/cp15.h>

#define PTR_IS_ODD( ptr ) ( ( ( uint32_t ) ptr ) & 1 )

LOCALVAR blnr slot2IsRAM = falseblnr;
uint16_t* slot2RAM = NULL;
LOCALVAR int slot2RAMSize = 0;

LOCALVAR uint8_t slot2Scratch[ SLOT2_SCRATCH_SIZE ];

LOCALPROC extramWriteByte( volatile uint8_t* ptr, const uint8_t data ) {
	uint16_t word = 0;
	uint8_t lo = 0;
	uint8_t hi = 0;
	blnr odd = falseblnr;

	odd = PTR_IS_ODD( ptr );

	ptr = ( volatile uint8_t* ) ( ( ( uint32_t ) ptr ) & ~1 );
	word = *( ( volatile uint16_t* ) ptr ); 

	if ( ! odd ) {
		// Even address

		hi = ( word >> 8 );
		lo = data;
	} else {
		// Odd address

		hi = data;
		lo = ( word & 0xFF );
	}

	*( ( volatile uint16_t* ) ptr ) = ( hi << 8 ) | lo;
}

LOCALPROC extramMemcpyDstExtram( uint8_t* dst, const uint8_t* src, size_t length ) {
	for ( int i = 0; i < length; i++ ) {
		extramWriteByte( dst++, *src++ );
	}
}

LOCALPROC extramEnableRam( void ) {
	if ( slot2IsRAM )
		return;

	assert( peripheralSlot2Open( SLOT2_PERIPHERAL_EXTRAM ) );
	peripheralSlot2EnableCache( true );

	slot2IsRAM = trueblnr;
}

LOCALPROC extramEnableIO( void ) {
	if ( ! slot2IsRAM )
		return;

	peripheralSlot2DisableCache( );
	peripheralSlot2Close( );

	slot2IsRAM = falseblnr;
}

LOCALFUNC blnr extramInit( void ) {
	if ( ! peripheralSlot2Init( SLOT2_PERIPHERAL_EXTRAM ) )
		return falseblnr;

	if ( ( slot2RAM = peripheralSlot2RamStart( ) ) == NULL )
		return falseblnr;

	if ( ( slot2RAMSize = peripheralSlot2RamSize( ) ) < ( kRAMa_Size + kRAMb_Size ) )
		return falseblnr;

	extramEnableRam( );
	dmaFillWords( 0, slot2RAM, slot2RAMSize );

	return trueblnr;
}

LOCALFUNC int extramFread( void* restrict ptr, size_t size, size_t nItems, FILE* restrict stream ) {
	size_t total = size * nItems;
	size_t bytesRead = 0;
	size_t bytesToRead = 0;
	size_t bytesLeft = 0;
	int count = 0;

	while ( bytesRead < total ) {
		bytesLeft = total - bytesRead;
		bytesToRead = ( bytesLeft > SLOT2_SCRATCH_SIZE ) ? SLOT2_SCRATCH_SIZE : bytesLeft;

		if ( ! bytesToRead )
			break;

		extramEnableIO( );
			count = fread( slot2Scratch, 1, bytesToRead, stream );
		extramEnableRam( );

		if ( ! count )
			break;
		
		extramMemcpyDstExtram( ptr, slot2Scratch, bytesToRead );

		ptr = ( void* restrict ) ( ( uint8_t* ) ptr + count );
		bytesRead+= count;
	}

	return bytesRead;
}

LOCALFUNC int extramFwrite( const void* restrict ptr, size_t size, size_t nItems, FILE* restrict stream ) {
	size_t total = size * nItems;
	size_t bytesWritten = 0;
	size_t bytesToWrite = 0;
	size_t bytesLeft = 0;
	int count = 0;

	while ( bytesWritten < total ) {
		bytesLeft = total - bytesWritten;
		bytesToWrite = ( bytesLeft > SLOT2_SCRATCH_SIZE ) ? SLOT2_SCRATCH_SIZE : bytesLeft;

		if ( ! bytesToWrite )
			break;

		memcpy( slot2Scratch, ptr, bytesToWrite );

		extramEnableIO( );
			count = fwrite( slot2Scratch, 1, bytesToWrite, stream );
		extramEnableRam( );

		if ( ! count )
			break;

		ptr = ( const void* restrict ) ( ( uint8_t* ) ptr + count );
		bytesWritten+= count;
	}

	return bytesWritten;
}

LOCALFUNC int extramFseek( FILE* stream, long offset, int whence ) {
	int res = 0;

	extramEnableIO( );
		res = fseek( stream, offset, whence );
	extramEnableRam( );

	return res;
}

LOCALFUNC long extramFtell( FILE* stream ) {
	int res = 0;

	extramEnableIO( );
		res = ftell( stream );
	extramEnableRam( );

	return res;
}

LOCALFUNC int extramFeof( FILE* stream ) {
	int res = 0;

	extramEnableIO( );
		res = feof( stream );
	extramEnableRam( );

	return res;
}

LOCALFUNC FILE* extramFopen( const char* restrict path, const char* restrict mode ) {
	FILE* res = NULL;

	extramEnableIO( );
		res = fopen( path, mode );
	extramEnableRam( );

	return res;
}

LOCALFUNC int extramFclose( FILE* stream ) {
	int res = 0;

	extramEnableIO( );
		res = fclose( stream );
	extramEnableRam( );

	return res;
}
#endif

/* --- some simple utilities --- */

uint32_t systemGetTicks( void );

GLOBALOSGLUPROC MyMoveBytes(anyp srcPtr, anyp destPtr, si5b byteCount)
{
#if UseEXTRAM
	ui3p start = ( ui3p ) destPtr;
	ui3p end = start + byteCount;

	if ( start >= ( ui3p ) slot2RAM && end < ( ui3p ) ( slot2RAM + byteCount ) )
		extramMemcpyDstExtram( destPtr, srcPtr, byteCount );
	else
		memcpy( ( char* ) destPtr, ( char* ) srcPtr, byteCount );
#else
	(void) memcpy((char *)destPtr, (char *)srcPtr, byteCount);
#endif
}

LOCALINLINEFUNC int clamp( int value, int min, int max ) {
	value = ( value < min ) ? min : value;
	value = ( value > max ) ? max : value;

	return value;
}

/* --- control mode and internationalization --- */

#define NeedCell2PlainAsciiMap 1

#define dbglog_OSGInit (1 && dbglog_HAVE)

#include "INTLCHAR.h"

LOCALVAR char *d_arg = NULL;
LOCALVAR char *n_arg = NULL;

#if CanGetAppPath
LOCALVAR char app_parent[ 256 ];
LOCALVAR char pref_dir[ 256 ];
#endif

#define MyPathSep '/'

LOCALFUNC tMacErr ChildPath(char *x, char *y, char **r)
{
	tMacErr err = mnvm_miscErr;
	int nx = strlen(x);
	int ny = strlen(y);
	{
		if ((nx > 0) && (MyPathSep == x[nx - 1])) {
			--nx;
		}
		{
			int nr = nx + 1 + ny;
			char *p = malloc(nr + 1);
			if (p != NULL) {
				char *p2 = p;
				(void) memcpy(p2, x, nx);
				p2 += nx;
				*p2++ = MyPathSep;
				(void) memcpy(p2, y, ny);
				p2 += ny;
				*p2 = 0;
				*r = p;
				err = mnvm_noErr;
			}
		}
	}

	return err;
}

#if UseActvFile || IncludeSonyNew
LOCALFUNC tMacErr FindOrMakeChild(char *x, char *y, char **r)
{
	tMacErr err;
	struct stat folder_info;
	char *r0;

	if (mnvm_noErr == (err = ChildPath(x, y, &r0))) {
		if (0 != stat(r0, &folder_info)) {
			if (0 != mkdir(r0, S_IRWXU)) {
				err = mnvm_miscErr;
			} else {
				*r = r0;
				err = mnvm_noErr;
			}
		} else {
			if (! S_ISDIR(folder_info.st_mode)) {
				err = mnvm_miscErr;
			} else {
				*r = r0;
				err = mnvm_noErr;
			}
		}
	}

	return err;
}
#endif

LOCALPROC MyMayFree(char *p)
{
	if (NULL != p) {
		free(p);
	}
}

/* --- sending debugging info to file --- */

#if dbglog_HAVE

#ifndef dbglog_ToStdErr
#define dbglog_ToStdErr 0
#endif
#ifndef dbglog_ToSDL_Log
#define dbglog_ToSDL_Log 0
#endif

#if ! dbglog_ToStdErr
LOCALVAR FILE *dbglog_File = NULL;
#endif

LOCALFUNC blnr dbglog_open0(void)
{
#if dbglog_ToStdErr || dbglog_ToSDL_Log
	return trueblnr;
#else
#if CanGetAppPath
	if (NULL == app_parent)
#endif
	{
		dbglog_File = fopen("dbglog.txt", "w");
	}
#if CanGetAppPath
	else {
		char *t = NULL;

		if (mnvm_noErr == ChildPath(app_parent, "dbglog.txt", &t)) {
			dbglog_File = fopen(t, "w");
		}

		MyMayFree(t);
	}
#endif

	return (NULL != dbglog_File);
#endif
}

LOCALPROC dbglog_write0(char *s, uimr L)
{
#if dbglog_ToStdErr
	(void) fwrite(s, 1, L, stderr);
#elif dbglog_ToSDL_Log
	char t[256 + 1];

	if (L > 256) {
		L = 256;
	}
	(void) memcpy(t, s, L);
	t[L] = 1;

	SDL_Log("%s", t);
#else
	if (dbglog_File != NULL) {
		(void) fwrite(s, 1, L, dbglog_File);
	}
#endif
}

LOCALPROC dbglog_close0(void)
{
#if ! dbglog_ToStdErr
	if (dbglog_File != NULL) {
		fclose(dbglog_File);
		dbglog_File = NULL;
	}
#endif
}

#endif

/* --- information about the environment --- */

#define WantColorTransValid 0

#include "COMOSGLU.h"

#include "PBUFSTDC.h"

#include "CONTROLM.h"

/* --- text translation --- */

#if IncludePbufs
/* this is table for Windows, any changes needed for X? */
LOCALVAR const ui3b Native2MacRomanTab[] = {
	0xAD, 0xB0, 0xE2, 0xC4, 0xE3, 0xC9, 0xA0, 0xE0,
	0xF6, 0xE4, 0xB6, 0xDC, 0xCE, 0xB2, 0xB3, 0xB7,
	0xB8, 0xD4, 0xD5, 0xD2, 0xD3, 0xA5, 0xD0, 0xD1,
	0xF7, 0xAA, 0xC5, 0xDD, 0xCF, 0xB9, 0xC3, 0xD9,
	0xCA, 0xC1, 0xA2, 0xA3, 0xDB, 0xB4, 0xBA, 0xA4,
	0xAC, 0xA9, 0xBB, 0xC7, 0xC2, 0xBD, 0xA8, 0xF8,
	0xA1, 0xB1, 0xC6, 0xD7, 0xAB, 0xB5, 0xA6, 0xE1,
	0xFC, 0xDA, 0xBC, 0xC8, 0xDE, 0xDF, 0xF0, 0xC0,
	0xCB, 0xE7, 0xE5, 0xCC, 0x80, 0x81, 0xAE, 0x82,
	0xE9, 0x83, 0xE6, 0xE8, 0xED, 0xEA, 0xEB, 0xEC,
	0xF5, 0x84, 0xF1, 0xEE, 0xEF, 0xCD, 0x85, 0xF9,
	0xAF, 0xF4, 0xF2, 0xF3, 0x86, 0xFA, 0xFB, 0xA7,
	0x88, 0x87, 0x89, 0x8B, 0x8A, 0x8C, 0xBE, 0x8D,
	0x8F, 0x8E, 0x90, 0x91, 0x93, 0x92, 0x94, 0x95,
	0xFD, 0x96, 0x98, 0x97, 0x99, 0x9B, 0x9A, 0xD6,
	0xBF, 0x9D, 0x9C, 0x9E, 0x9F, 0xFE, 0xFF, 0xD8
};
#endif

#if IncludePbufs
LOCALFUNC tMacErr NativeTextToMacRomanPbuf(char *x, tPbuf *r)
{
	if (NULL == x) {
		return mnvm_miscErr;
	} else {
		ui3p p;
		ui5b L = strlen(x);

		p = (ui3p)malloc(L);
		if (NULL == p) {
			return mnvm_miscErr;
		} else {
			ui3b *p0 = (ui3b *)x;
			ui3b *p1 = (ui3b *)p;
			int i;

			for (i = L; --i >= 0; ) {
				ui3b v = *p0++;
				if (v >= 128) {
					v = Native2MacRomanTab[v - 128];
				} else if (10 == v) {
					v = 13;
				}
				*p1++ = v;
			}

			return PbufNewFromPtr(p, L, r);
		}
	}
}
#endif

#if IncludePbufs
/* this is table for Windows, any changes needed for X? */
LOCALVAR const ui3b MacRoman2NativeTab[] = {
	0xC4, 0xC5, 0xC7, 0xC9, 0xD1, 0xD6, 0xDC, 0xE1,
	0xE0, 0xE2, 0xE4, 0xE3, 0xE5, 0xE7, 0xE9, 0xE8,
	0xEA, 0xEB, 0xED, 0xEC, 0xEE, 0xEF, 0xF1, 0xF3,
	0xF2, 0xF4, 0xF6, 0xF5, 0xFA, 0xF9, 0xFB, 0xFC,
	0x86, 0xB0, 0xA2, 0xA3, 0xA7, 0x95, 0xB6, 0xDF,
	0xAE, 0xA9, 0x99, 0xB4, 0xA8, 0x80, 0xC6, 0xD8,
	0x81, 0xB1, 0x8D, 0x8E, 0xA5, 0xB5, 0x8A, 0x8F,
	0x90, 0x9D, 0xA6, 0xAA, 0xBA, 0xAD, 0xE6, 0xF8,
	0xBF, 0xA1, 0xAC, 0x9E, 0x83, 0x9A, 0xB2, 0xAB,
	0xBB, 0x85, 0xA0, 0xC0, 0xC3, 0xD5, 0x8C, 0x9C,
	0x96, 0x97, 0x93, 0x94, 0x91, 0x92, 0xF7, 0xB3,
	0xFF, 0x9F, 0xB9, 0xA4, 0x8B, 0x9B, 0xBC, 0xBD,
	0x87, 0xB7, 0x82, 0x84, 0x89, 0xC2, 0xCA, 0xC1,
	0xCB, 0xC8, 0xCD, 0xCE, 0xCF, 0xCC, 0xD3, 0xD4,
	0xBE, 0xD2, 0xDA, 0xDB, 0xD9, 0xD0, 0x88, 0x98,
	0xAF, 0xD7, 0xDD, 0xDE, 0xB8, 0xF0, 0xFD, 0xFE
};
#endif

#if IncludePbufs
LOCALFUNC blnr MacRomanTextToNativePtr(tPbuf i, blnr IsFileName,
	ui3p *r)
{
	ui3p p;
	void *Buffer = PbufDat[i];
	ui5b L = PbufSize[i];

	p = (ui3p)malloc(L + 1);
	if (p != NULL) {
		ui3b *p0 = (ui3b *)Buffer;
		ui3b *p1 = (ui3b *)p;
		int j;

		if (IsFileName) {
			for (j = L; --j >= 0; ) {
				ui3b x = *p0++;
				if (x < 32) {
					x = '-';
				} else if (x >= 128) {
					x = MacRoman2NativeTab[x - 128];
				} else {
					switch (x) {
						case '/':
						case '<':
						case '>':
						case '|':
						case ':':
							x = '-';
						default:
							break;
					}
				}
				*p1++ = x;
			}
			if ('.' == p[0]) {
				p[0] = '-';
			}
		} else {
			for (j = L; --j >= 0; ) {
				ui3b x = *p0++;
				if (x >= 128) {
					x = MacRoman2NativeTab[x - 128];
				} else if (13 == x) {
					x = '\n';
				}
				*p1++ = x;
			}
		}
		*p1 = 0;

		*r = p;
		return trueblnr;
	}
	return falseblnr;
}
#endif

LOCALPROC NativeStrFromCStr(char *r, char *s)
{
	ui3b ps[ClStrMaxLength];
	int i;
	int L;

	ClStrFromSubstCStr(&L, ps, s);

	for (i = 0; i < L; ++i) {
		r[i] = Cell2PlainAsciiMap[ps[i]];
	}

	r[L] = 0;
}

/* --- drives --- */

/*
	OSGLUxxx common:
	define NotAfileRef to some value that is different
	from any valid open file reference.
*/
#define NotAfileRef NULL

#ifndef UseRWops
#define UseRWops 0
#endif

#if UseRWops
#define MyFilePtr SDL_RWops *
#define MySeek SDL_RWseek
	/*
		unlike fseek, SDL_RWseek returns nonzero value on success
	*/
#define MySeekSet RW_SEEK_SET
#define MySeekCur RW_SEEK_CUR
#define MySeekEnd RW_SEEK_END
#define MyFileRead(ptr, size, nmemb, stream) \
	SDL_RWread(stream, ptr, size, nmemb)
#define MyFileWrite(ptr, size, nmemb, stream) \
	SDL_RWwrite(stream, ptr, size, nmemb)
#define MyFileTell SDL_RWtell
#define MyFileClose SDL_RWclose
#define MyFileOpen SDL_RWFromFile
#else
	#define MyFilePtr FILE *
	#define MySeekSet SEEK_SET
	#define MySeekCur SEEK_CUR
	#define MySeekEnd SEEK_END

	#if UseEXTRAM
		#define MySeek extramFseek
		#define MyFileRead extramFread
		#define MyFileWrite extramFwrite
		#define MyFileTell extramFtell
		#define MyFileClose extramFclose
		#define MyFileOpen extramFopen
		#define MyFileEof extramFeof
	#else
		#define MySeek fseek
		#define MyFileRead fread
		#define MyFileWrite fwrite
		#define MyFileTell ftell
		#define MyFileClose fclose
		#define MyFileOpen fopen
		#define MyFileEof feof
	#endif
#endif

LOCALVAR MyFilePtr Drives[NumDrives]; /* open disk image files */

#if IncludeSonyGetName || IncludeSonyNew
LOCALVAR char *DriveNames[NumDrives];
#endif

LOCALPROC InitDrives(void)
{
	/*
		This isn't really needed, Drives[i] and DriveNames[i]
		need not have valid values when not vSonyIsInserted[i].
	*/
	tDrive i;

	for (i = 0; i < NumDrives; ++i) {
		Drives[i] = NotAfileRef;

#if IncludeSonyGetName || IncludeSonyNew
		DriveNames[i] = NULL;
#endif
	}
}

GLOBALOSGLUFUNC tMacErr vSonyTransfer(blnr IsWrite, ui3p Buffer,
	tDrive Drive_No, ui5r Sony_Start, ui5r Sony_Count,
	ui5r *Sony_ActCount)
{
	/*
		OSGLUxxx common:
		return 0 if it succeeds, nonzero (a
		Macintosh style error code, but -1
		will do) on failure.
	*/
	tMacErr err = mnvm_miscErr;
	MyFilePtr refnum = Drives[Drive_No];
	ui5r NewSony_Count = 0;
	uint32_t delta = 0;
	static uint32_t longest = 0;
	uint32_t pre = 0;

	pre = systemGetTicks( );

	if (MySeek(refnum, Sony_Start, MySeekSet) >= 0) {
		if (IsWrite) {
			NewSony_Count = MyFileWrite(Buffer, 1, Sony_Count, refnum);
		} else {
			NewSony_Count = MyFileRead(Buffer, 1, Sony_Count, refnum);
		}

		if (NewSony_Count == Sony_Count) {
			err = mnvm_noErr;
		}
	}

	if (nullpr != Sony_ActCount) {
		*Sony_ActCount = NewSony_Count;
	}

	delta = systemGetTicks( ) - pre;

	if ( delta > longest )
		longest = delta;

	//printf( "Sony: (%lums); longest: (%lums)\n", delta, longest );

	return err; /*& figure out what really to return &*/
}

GLOBALOSGLUFUNC tMacErr vSonyGetSize(tDrive Drive_No, ui5r *Sony_Count)
{
	/*
		OSGLUxxx common:
		set Sony_Count to the size of disk image number Drive_No.

		return 0 if it succeeds, nonzero (a
		Macintosh style error code, but -1
		will do) on failure.
	*/
	tMacErr err = mnvm_miscErr;
	MyFilePtr refnum = Drives[Drive_No];
	long v;

	if (MySeek(refnum, 0, MySeekEnd) >= 0) {
		v = MyFileTell(refnum);
		if (v >= 0) {
			*Sony_Count = v;
			err = mnvm_noErr;
		}
	}

	return err; /*& figure out what really to return &*/
}

LOCALFUNC tMacErr vSonyEject0(tDrive Drive_No, blnr deleteit)
{
	FILE *refnum = Drives[Drive_No];

	DiskEjectedNotify(Drive_No);

#if HaveAdvisoryLocks
	MyUnlockFile(refnum);
#endif

	MyFileClose(refnum);
	Drives[Drive_No] = NotAfileRef; /* not really needed */

#if IncludeSonyGetName || IncludeSonyNew
	{
		char *s = DriveNames[Drive_No];
		if (NULL != s) {
			if (deleteit) {
				remove(s);
			}
			free(s);
			DriveNames[Drive_No] = NULL; /* not really needed */
		}
	}
#endif

	return mnvm_noErr;
}

GLOBALOSGLUFUNC tMacErr vSonyEject(tDrive Drive_No)
{
	return vSonyEject0(Drive_No, falseblnr);
}

#if IncludeSonyNew
GLOBALOSGLUFUNC tMacErr vSonyEjectDelete(tDrive Drive_No)
{
	return vSonyEject0(Drive_No, trueblnr);
}
#endif

LOCALPROC UnInitDrives(void)
{
	tDrive i;

	for (i = 0; i < NumDrives; ++i) {
		if (vSonyIsInserted(i)) {
			(void) vSonyEject(i);
		}
	}
}

#if IncludeSonyGetName
GLOBALOSGLUFUNC tMacErr vSonyGetName(tDrive Drive_No, tPbuf *r)
{
	char *drivepath = DriveNames[Drive_No];
	if (NULL == drivepath) {
		return mnvm_miscErr;
	} else {
		char *s = strrchr(drivepath, '/');
		if (NULL == s) {
			s = drivepath;
		} else {
			++s;
		}
		return NativeTextToMacRomanPbuf(s, r);
	}
}
#endif

LOCALFUNC blnr Sony_Insert0(FILE *refnum, blnr locked,
	char *drivepath)
{
	tDrive Drive_No;
	blnr IsOk = falseblnr;

	if (! FirstFreeDisk(&Drive_No)) {
		MacMsg(kStrTooManyImagesTitle, kStrTooManyImagesMessage,
			falseblnr);
	} else {
		/* printf("Sony_Insert0 %d\n", (int)Drive_No); */

#if HaveAdvisoryLocks
		if (locked || MyLockFile(refnum))
#endif
		{
			Drives[Drive_No] = refnum;
			DiskInsertNotify(Drive_No, locked);

#if IncludeSonyGetName || IncludeSonyNew
			{
				ui5b L = strlen(drivepath);
				char *p = malloc(L + 1);
				if (p != NULL) {
					(void) memcpy(p, drivepath, L + 1);
				}
				DriveNames[Drive_No] = p;
			}
#endif

			IsOk = trueblnr;
		}
	}

	if (! IsOk) {
		fclose(refnum);
	}

	return IsOk;
}

LOCALFUNC blnr Sony_Insert1(char *drivepath, blnr silentfail)
{
	blnr locked = falseblnr;
	printf("Sony_Insert1 %s\n", drivepath);
	MyFilePtr refnum = MyFileOpen(drivepath, "rb+");
	if (NULL == refnum) {
		locked = trueblnr;
		refnum = MyFileOpen(drivepath, "rb");
	}
	if (NULL == refnum) {
		if (! silentfail) {
			MacMsg(kStrOpenFailTitle, kStrOpenFailMessage, falseblnr);
		}
	} else {
		return Sony_Insert0(refnum, locked, drivepath);
	}
	return falseblnr;
}

LOCALFUNC tMacErr LoadMacRomFrom(char *path)
{
	tMacErr err;
	MyFilePtr ROM_File;
	int File_Size;

	ROM_File = MyFileOpen(path, "rb");
	if (NULL == ROM_File) {
		err = mnvm_fnfErr;
	} else {
		File_Size = MyFileRead(ROM, 1, kROM_Size, ROM_File);
		if (File_Size != kROM_Size) {
#ifdef MyFileEof
			if (MyFileEof(ROM_File))
#else
			if (File_Size > 0)
#endif
			{
				MacMsgOverride(kStrShortROMTitle,
					kStrShortROMMessage);
				err = mnvm_eofErr;
			} else {
				MacMsgOverride(kStrNoReadROMTitle,
					kStrNoReadROMMessage);
				err = mnvm_miscErr;
			}
		} else {
			err = ROM_IsValid();
		}
		MyFileClose(ROM_File);
	}

	return err;
}

LOCALFUNC blnr Sony_Insert2(char *s)
{
	char *d =
#if CanGetAppPath
		(NULL == d_arg) ? app_parent :
#endif
		d_arg;
	blnr IsOk = falseblnr;

	if (NULL == d) {
		IsOk = Sony_Insert1(s, trueblnr);
	} else
	{
		char *t = NULL;

		if (mnvm_noErr == ChildPath(d, s, &t)) {
			IsOk = Sony_Insert1(t, trueblnr);
		}

		MyMayFree(t);
	}

	return IsOk;
}

LOCALFUNC blnr Sony_InsertIth(int i)
{
	blnr v;

	if ((i > 9) || ! FirstFreeDisk(nullpr)) {
		v = falseblnr;
	} else {
		char s[] = "disk?.dsk";

		s[4] = '0' + i;

		v = Sony_Insert2(s);
	}

	return v;
}

LOCALFUNC blnr LoadInitialImages(void)
{
	if (! AnyDiskInserted()) {
		int i;

		for (i = 1; Sony_InsertIth(i); ++i) {
			/* stop on first error (including file not found) */
		}
	}

	return trueblnr;
}

#if IncludeSonyNew
LOCALFUNC blnr WriteZero(FILE *refnum, ui5b L)
{
#define ZeroBufferSize 2048
	ui5b i;
	ui3b buffer[ZeroBufferSize];

	memset(&buffer, 0, ZeroBufferSize);

	while (L > 0) {
		i = (L > ZeroBufferSize) ? ZeroBufferSize : L;
		if (fwrite(buffer, 1, i, refnum) != i) {
			return falseblnr;
		}
		L -= i;
	}
	return trueblnr;
}
#endif

#if IncludeSonyNew
LOCALPROC MakeNewDisk0(ui5b L, char *drivepath)
{
	blnr IsOk = falseblnr;
	FILE *refnum = fopen(drivepath, "wb+");
	if (NULL == refnum) {
		MacMsg(kStrOpenFailTitle, kStrOpenFailMessage, falseblnr);
	} else {
		if (WriteZero(refnum, L)) {
			IsOk = Sony_Insert0(refnum, falseblnr, drivepath);
			refnum = NULL;
		}
		if (refnum != NULL) {
			fclose(refnum);
		}
		if (! IsOk) {
			(void) remove(drivepath);
		}
	}
}
#endif

#if IncludeSonyNew
LOCALPROC MakeNewDisk(ui5b L, char *drivename)
{
	char *d =
#if CanGetAppPath
		(NULL == d_arg) ? app_parent :
#endif
		d_arg;

	if (NULL == d) {
		MakeNewDisk0(L, drivename); /* in current directory */
	} else {
		tMacErr err;
		char *t = NULL;
		char *t2 = NULL;

		if (mnvm_noErr == (err = FindOrMakeChild(d, "out", &t)))
		if (mnvm_noErr == (err = ChildPath(t, drivename, &t2)))
		{
			MakeNewDisk0(L, t2);
		}

		MyMayFree(t2);
		MyMayFree(t);
	}
}
#endif

#if IncludeSonyNew
LOCALPROC MakeNewDiskAtDefault(ui5b L)
{
	char s[ClStrMaxLength + 1];

	NativeStrFromCStr(s, "untitled.dsk");
	MakeNewDisk(L, s);
}
#endif

/* --- ROM --- */

LOCALVAR char *rom_path = NULL;

#if CanGetAppPath
LOCALFUNC tMacErr LoadMacRomFromPrefDir(void)
{
	tMacErr err;
	char *t = NULL;
	char *t2 = NULL;

	if (NULL == pref_dir) {
		err = mnvm_fnfErr;
	} else
	if (mnvm_noErr != (err =
		ChildPath(pref_dir, "mnvm_rom", &t)))
	{
		/* fail */
	} else
	if (mnvm_noErr != (err =
		ChildPath(t, RomFileName, &t2)))
	{
		/* fail */
	} else
	{
		err = LoadMacRomFrom(t2);
	}

	MyMayFree(t2);
	MyMayFree(t);

	return err;
}
#endif

LOCALFUNC tMacErr LoadMacRomFromAppPar(void)
{
	tMacErr err;
	char *d =
#if CanGetAppPath
		(NULL == d_arg) ? app_parent :
#endif
		d_arg;

	if (NULL == d) {
		err = mnvm_fnfErr;
	} else
	{
		char *t = NULL;

		if (mnvm_noErr != (err =
			ChildPath(d, RomFileName, &t)))
		{
			/* fail */
		} else
		{
			err = LoadMacRomFrom(t);
		}

		MyMayFree(t);
	}

	return err;
}

LOCALFUNC blnr LoadMacRom(void)
{
	tMacErr err;

	if ((NULL == rom_path)
		|| (mnvm_fnfErr == (err = LoadMacRomFrom(rom_path))))
	if (mnvm_fnfErr == (err = LoadMacRomFromAppPar()))
#if CanGetAppPath
	if (mnvm_fnfErr == (err = LoadMacRomFromPrefDir()))
#endif
	if (mnvm_fnfErr == (err = LoadMacRomFrom(RomFileName)))
	{
		MacMsgOverride( kStrNoROMTitle, kStrNoROMMessage );
	}

	return trueblnr; /* keep launching Mini vMac, regardless */
}

LOCALVAR blnr wasInitOK = falseblnr;

/* --- DS(i) system definitions --- */

LOCALFUNC void systemSetupTimers( void );
uint32_t systemGetTicks( void );
LOCALFUNC void systemIRQTimer1( void );

/* --- DS(i) system globals --- */

LOCALVAR volatile uint32_t sysTickCounter = 0;

/* --- DS(i) system functions --- */

LOCALFUNC void systemIRQTimer1( void ) {
	sysTickCounter+= 65536;
}

LOCALFUNC void systemSetupTimers( void ) {
	TIMER0_CR = TIMER_DIV_64 | TIMER_ENABLE;
	TIMER0_DATA = TIMER_FREQ_64( 1000 );

	TIMER1_CR = TIMER_CASCADE | TIMER_ENABLE | TIMER_IRQ_REQ;
	TIMER1_DATA = 0;

	irqSet( IRQ_TIMER1, systemIRQTimer1 );
	irqEnable( IRQ_TIMER1 );
}

uint32_t systemGetTicks( void ) {
	return sysTickCounter + TIMER1_DATA;
}

/* --- DS(i) input globals --- */

static touchPosition inputTouchPos = {
	.px = 0,
	.py = 0,
	.rawx = 0,
	.rawy = 0,
	.z1 = 0,
	.z2 = 0
};

static int inputKeysDown = 0;
static int inputKeysHeld = 0;
static int inputKeysUp = 0;

LOCALVAR UIMouseMode inputMouseMode = UI_SEL_MOUSE_MODE_SCALED;
LOCALVAR UIArrowKeys inputArrowMapping = UI_SEL_ARROWK_DPAD;

LOCALVAR int inputBindingUp = MKC_None;
LOCALVAR int inputBindingDown = MKC_None;
LOCALVAR int inputBindingLeft = MKC_None;
LOCALVAR int inputBindingRight = MKC_None;
LOCALVAR int inputBindingA = MKC_None;
LOCALVAR int inputBindingB = MKC_None;
LOCALVAR int inputBindingX = MKC_None;
LOCALVAR int inputBindingY = MKC_None;
LOCALVAR int inputBindingL = MKC_None;
LOCALVAR int inputBindingR = MKC_None;

LOCALVAR int inputMouseButtonBit = 0;
LOCALVAR int inputMouseAcceleration = 2;

/* --- DS(i) video definitions --- */

typedef void ( *RenderScreenProc ) ( void );

typedef enum {
	VIDEO_SCREEN_ON_MAIN_UI_ON_TOUCH = 0,
	VIDEO_SCREEN_ON_TOUCH_UI_ON_MAIN
} ScreenSetup;

LOCALFUNC void videoChangeSetup( ScreenSetup setup );
LOCALFUNC void videoSwapScreens( void );
LOCALFUNC blnr videoUIHasFocus( void );

LOCALFUNC void videoSetupFBTexture( void );
LOCALFUNC void videoSetupMaskTexture( void );
LOCALFUNC void videoVBlankIRQ( void );
LOCALFUNC void videoCalcStrips( void );
LOCALFUNC void videoInit( void );
LOCALFUNC int videoSetupPalette( uint16_t* palette );

LOCALFUNC void videoFrameScaled( void );
LOCALFUNC void videoFrameUnscaled( void );

LOCALFUNC void videoWriteDebug( const char* text );
LOCALFUNC void videoWriteMessage( const char* text );

LOCALFUNC void videoSetupLVGL( void );
LOCALFUNC void videoLVGLFlush( lv_display_t* disp, const lv_area_t* area, uint8_t* buf );
LOCALFUNC void videoLVGLTouchRead( lv_indev_t* indev, lv_indev_data_t* data );

LOCALFUNC void videoSetScaled( void );
LOCALFUNC void videoSetUnscaled( void );

LOCALPROC uiSetupDefaults( void );

/* --- DS(i) video globals --- */

static volatile int videoShowBankA = 0;
static volatile int videoNeedsFlip = 0;

static uint8_t maskTexture[ ( 512 * 8 ) / 4 ];

static int videoFBTexture = 0;
static int videoMaskTexture = 0;

static int palOddTexture = 0;
static int palOddTexture_Inverted = 0;

static int palEvenTexture = 0;
static int palEvenTexture_Inverted = 0;

static int palGreyTexture = 0;
static int palGreyTexture_Inverted = 0;

static int palSubpixelRGB = 0;
static int palSubpixelBGR = 0;

static int textureStarts[ 64 ];
static int textureEnds[ 64 ];

static int screenStarts[ 64 ];
static int screenEnds[ 64 ];

static int textureStartsScaled[ 128 ];
static int textureEndsScaled[ 128 ];

static int textureStartsScaledOffset[ 128 ];
static int textureEndsScaledOffset[ 128 ];

static int screenStartsScaled[ 128 ];
static int screenEndsScaled[ 128 ];

static volatile uint32_t videoScrollWord = 0;

static volatile RenderScreenProc renderFunc = NULL;
static volatile int renderNeedsRefresh = 1;

static volatile uint32_t vblankCount = 0;

static PrintConsole videoMacMsgConsole;

static volatile int videoMacMsgBG = 0;
static volatile int videoMacMsgBGOn = 0;

static volatile int videoUIBGSub = 0;

static uint8_t lvGfxBuffer[ SCREEN_WIDTH * SCREEN_HEIGHT ];
static lv_display_t* lvDisplay = NULL;
static lv_indev_t* lvInput = NULL;

static ScreenSetup videoSetup = VIDEO_SCREEN_ON_MAIN_UI_ON_TOUCH;

static volatile int videoIsInverted = 0;
static volatile int videoIsSubpixel = 0;

static volatile UISubpxOrder videoSubpixelMain = UI_SEL_SUBPX_ORDER_RGB;
static volatile UISubpxOrder videoSubpixelSub = UI_SEL_SUBPX_ORDER_RGB;

/* --- DS(i) video functions --- */

LOCALINLINEFUNC int videoGetOddTexture( void ) {
	return ( videoIsInverted ) ? palOddTexture_Inverted : palOddTexture;
}

LOCALINLINEFUNC int videoGetEvenTexture( void ) {
	return ( videoIsInverted ) ? palEvenTexture_Inverted : palEvenTexture;
}

LOCALINLINEFUNC int videoGetGreyTexture( void ) {
	if ( videoIsSubpixel == 1 ) {
		if ( videoSetup == VIDEO_SCREEN_ON_MAIN_UI_ON_TOUCH )
			return ( videoSubpixelMain == UI_SEL_SUBPX_ORDER_RGB ) ? palSubpixelRGB : palSubpixelBGR;
		else
			return ( videoSubpixelSub == UI_SEL_SUBPX_ORDER_RGB ) ? palSubpixelRGB : palSubpixelBGR;
	}

	return ( videoIsInverted ) ? palGreyTexture_Inverted : palGreyTexture;
}

LOCALFUNC void videoChangeSetup( ScreenSetup setup ) {
	switch ( setup ) {
		case VIDEO_SCREEN_ON_MAIN_UI_ON_TOUCH:
			lcdMainOnTop( );
			break;
		case VIDEO_SCREEN_ON_TOUCH_UI_ON_MAIN:
			lcdMainOnBottom( );
			break;
		default:
			break;
	};

	videoSetup = setup;
	renderNeedsRefresh = 1;
}

LOCALFUNC void videoSwapScreens( void ) {
	switch ( videoSetup ) {
		case VIDEO_SCREEN_ON_MAIN_UI_ON_TOUCH:
			videoChangeSetup( VIDEO_SCREEN_ON_TOUCH_UI_ON_MAIN );
			break;
		case VIDEO_SCREEN_ON_TOUCH_UI_ON_MAIN:
			videoChangeSetup( VIDEO_SCREEN_ON_MAIN_UI_ON_TOUCH );
			break;
		default:
			break;
	};
}

LOCALFUNC void videoSetScaled( void ) {
	renderFunc = videoFrameScaled;
	renderNeedsRefresh = 1;
}

LOCALFUNC void videoSetUnscaled( void ) {
	renderFunc = videoFrameUnscaled;
	renderNeedsRefresh = 1;
}

LOCALFUNC blnr videoUIHasFocus( void ) {
	return ( videoSetup == VIDEO_SCREEN_ON_MAIN_UI_ON_TOUCH ) ? trueblnr : falseblnr;
}

LOCALFUNC void videoSetupLVGL( void ) {
	int i = 0;

	videoUIBGSub = bgInitSub( 2, BgType_Bmp8, BgSize_B8_256x256, 0, 0 );

	for ( i = 0; i < 256; i++ ) {
		BG_PALETTE_SUB[ i ] = RGB8( i, i, i );
	}

    lv_init( );
    lv_tick_set_cb( systemGetTicks );

    assert( ( lvDisplay = lv_display_create( SCREEN_WIDTH, SCREEN_HEIGHT ) ) != NULL );
    assert( ( lvInput = lv_indev_create( ) ) != NULL );

    lv_display_set_flush_cb( lvDisplay, videoLVGLFlush );
    lv_display_set_buffers( lvDisplay, lvGfxBuffer, NULL, sizeof( lvGfxBuffer ), LV_DISPLAY_RENDER_MODE_FULL );
    lv_display_set_color_format( lvDisplay, LV_COLOR_FORMAT_L8 );

    lv_indev_set_type( lvInput, LV_INDEV_TYPE_POINTER );
    lv_indev_set_read_cb( lvInput, videoLVGLTouchRead );

    ui_init( );

	uiSetupDefaults( );

	// HACKHACKHACK
	// This is just so the initial settings are reflected in the emulator
	uiDisplayTabValueChangedCallback( NULL );
	uiEmulatorTabValueChangedCallback( NULL );
	uiMouseTabValueChangedCallback( NULL );
}

LOCALFUNC void videoLVGLFlush( lv_display_t* disp, const lv_area_t* area, uint8_t* buf ) {
    uint16_t* dst = ( uint16_t* ) bgGetGfxPtr( videoUIBGSub );

	DC_FlushRange( buf, sizeof( lvGfxBuffer ) );
    dmaCopyWords( 3, buf, dst, sizeof( lvGfxBuffer ) );
    lv_display_flush_ready( disp );
}

LOCALFUNC void videoLVGLTouchRead( lv_indev_t* indev, lv_indev_data_t* data ) {
	if ( videoUIHasFocus( ) ) {
		if ( ( inputKeysDown | inputKeysHeld ) & KEY_TOUCH )
			data->state = LV_INDEV_STATE_PRESSED;
		else
			data->state = LV_INDEV_STATE_RELEASED;
		
	    data->point.x = inputTouchPos.px;
        data->point.y = inputTouchPos.py;	
	} else {
		data->state = LV_INDEV_STATE_RELEASED;
	}
}

LOCALFUNC void videoWriteDebug( const char* text ) {
}

LOCALFUNC void videoWriteMessage( const char* text ) {
	consoleSelect( &videoMacMsgConsole );
	puts( text );
}

LOCALPROC videoSetupBankB( void ) {
	vramSetBankA( VRAM_A_LCD );
	vramSetBankB( VRAM_B_LCD );
	
	dmaCopyWords( 3, VRAM_A, VRAM_B, 131072 );

	vramSetBankA( VRAM_A_TEXTURE_SLOT0 );
}

LOCALFUNC void videoInit( void ) {
	videoShowBankA = 1;
	videoNeedsFlip = 0;

    videoCalcStrips( );

    videoSetMode( MODE_0_3D );
	videoSetModeSub( MODE_5_2D );

    vramSetBankA( VRAM_A_TEXTURE_SLOT0 );
	vramSetBankC( VRAM_C_SUB_BG );
    vramSetBankE( VRAM_E_TEX_PALETTE );

	vramSetBankD( VRAM_D_MAIN_BG_0x06000000 );

    glInit( );
    glEnable( GL_TEXTURE_2D );
    glEnable( GL_BLEND );

    glClearColor( 0, 0, 0, 31 );
    glClearPolyID( 63 );
    glClearDepth( 0x7FFF );

    glViewport( 0, 0, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1 );

    videoSetupMaskTexture( );
    videoSetupFBTexture( );
	videoSetupBankB( );

    videoSetUnscaled( );

	consoleInit( &videoMacMsgConsole, 1, BgType_Text4bpp, BgSize_T_256x256, 0, 1, true, true );
	videoMacMsgBG = bgInitHidden( 1, BgType_Text4bpp, BgSize_T_256x256, 0, 1 );

	REG_BG0CNT |= BG_PRIORITY_3;
	REG_BG1CNT |= BG_PRIORITY_0;

	//bgShow( videoMacMsgBG );

	consoleSelect( &videoMacMsgConsole );
	consoleSetColor( &videoMacMsgConsole, CONSOLE_LIGHT_RED );

	videoSetupLVGL( );

    irqSet( IRQ_VBLANK, videoVBlankIRQ );
    irqEnable( IRQ_VBLANK );
}

LOCALFUNC void videoCalcStrips( void ) {
    float ts = 0.0f;
    float te = 0.0f;
    float ss = 0.0f;
    float se = 0.0f;
    int i = 0;

    for ( i = 0; i < 512; i+= 8 ) {
        ts = ( ( float ) ( i - 1 ) ) / 512.0f;
        te = ts + ( 8.0f / 512.0f );

        ss = ( ( float ) i ) / 256.0f;
        se = ss + ( 8.0f / 256.0f );

        textureStarts[ i >> 3 ] = floattof32( ts );
        textureEnds[ i >> 3 ] = floattof32( te );

        screenStarts[ i >> 3 ] = floattof32( ss );
        screenEnds[ i >> 3 ] = floattof32( se );
    }

    for ( i = 0; i < 512; i+= 4 ) {
        ts = ( ( float ) ( i - 1 ) ) / 256.0f;
        te = ts + ( 4.0f / 256.0f );

        ss = ( ( float ) i ) / 256.0f;
        se = ss + ( 4.0f / 256.0f );       
        
        textureStartsScaled[ i >> 2 ] = floattof32( ts );
        textureEndsScaled[ i >> 2 ] = floattof32( te );

        screenStartsScaled[ i >> 2 ] = floattof32( ss );
        screenEndsScaled[ i >> 2 ] = floattof32( se );

        ts+= ( 1.0f / 512.0f );
        te+= ( 1.0f / 512.0f );

        textureStartsScaledOffset[ i >> 2 ] = floattof32( ts );
        textureEndsScaledOffset[ i >> 2 ] = floattof32( te );
    }
}

LOCALFUNC void videoSetupMaskTexture( void ) {
    uint16_t texPalette[ 4 ] = {
        RGB15( 0, 0, 31 ),
        RGB15( 0, 31, 0 ),
        RGB15( 0, 31, 0 ),
        RGB15( 0, 31, 0 )
    };
    int texId = 0;

    for ( int i = 0; i < sizeof( maskTexture ); i++ )
        maskTexture[ i ] = 0b00010001;

    assert( glGenTextures( 1, &texId ) == 1 );
    assert( glBindTexture( 0, texId ) == 1 );
    assert( glTexImageNtr2D( GL_RGB4, 512, 8, TEXGEN_TEXCOORD | GL_TEXTURE_COLOR0_TRANSPARENT, NULL, NULL ) == 1 );
    assert( glColorTableNtr( 4, texPalette ) == 1 );

    videoMaskTexture = texId;

    vramSetBankA( VRAM_A_LCD );
        DC_FlushRange( maskTexture, sizeof( maskTexture ) );
        dmaCopyWords( 3, maskTexture, glGetTexturePointer( texId ), sizeof( maskTexture ) );
    vramSetBankA( VRAM_A_TEXTURE_SLOT0 );
}

LOCALFUNC int videoSetupPalette( uint16_t* palette ) {
	int tid = -1;

	assert( glGenTextures( 1, &tid ) );
    assert( glBindTexture( 0, tid ) == 1 );
    assert( glTexImageNtr2D( GL_NOTEXTURE, 0, 0, 0, NULL, NULL ) == 1 );
    assert( glColorTableNtr( 4, palette ) == 1 );

	return tid;
}

LOCALFUNC void videoSetupFBTexture( void ) {
    uint16_t texPaletteOdd[ 4 ] = {
        RGB15( 31, 31, 31 ),
        RGB15( 0, 0, 0 ),
        RGB15( 31, 31, 31 ),
        RGB15( 0, 0, 0 )
    };
    uint16_t texPaletteOdd_Inverted[ 4 ] = {
        RGB15( 0, 0, 0 ),
        RGB15( 31, 31, 31 ),
        RGB15( 0, 0, 0 ),
        RGB15( 31, 31, 31 )
    };
    uint16_t texPaletteEven[ 4 ] = {
        RGB15( 31, 31, 31 ),
        RGB15( 31, 31, 31 ),
        RGB15( 0, 0, 0 ),
        RGB15( 0, 0, 0 )
    };
    uint16_t texPaletteEven_Inverted[ 4 ] = {
        RGB15( 0, 0, 0 ),
        RGB15( 0, 0, 0 ),
        RGB15( 31, 31, 31 ),
        RGB15( 31, 31, 31 )
    };
    uint16_t texPaletteGrey[ 4 ] = {
        RGB15( 31, 31, 31 ),
        RGB15( 15, 15, 15 ),
        RGB15( 15, 15, 15 ),
        RGB15( 0, 0, 0 )
    };
    uint16_t texPaletteGrey_Inverted[ 4 ] = {
        RGB15( 0, 0, 0 ),
        RGB15( 15, 15, 15 ),
		RGB15( 15, 15, 15 ),
        RGB15( 31, 31, 31 )
    };
    uint16_t texPaletteSubpixelRGB[ 4 ] = {
        RGB15( 31, 31, 31 ),	// White
        RGB15( 0, 15, 31 ),		// _gB
        RGB15( 31, 15, 0 ),		// Rg_
        RGB15( 0, 0, 0 )		// Black
    };
    uint16_t texPaletteSubpixelBGR[ 4 ] = {
        RGB15( 31, 31, 31 ),	// White
        RGB15( 31, 15, 0 ),		// Rg_
        RGB15( 0, 15, 31 ),		// _gB
        RGB15( 0, 0, 0 )		// Black
    };

	palOddTexture = videoSetupPalette( texPaletteOdd );
	palOddTexture_Inverted = videoSetupPalette( texPaletteOdd_Inverted );

	palEvenTexture = videoSetupPalette( texPaletteEven );
	palEvenTexture_Inverted = videoSetupPalette( texPaletteEven_Inverted );

	palGreyTexture = videoSetupPalette( texPaletteGrey );
	palGreyTexture_Inverted = videoSetupPalette( texPaletteGrey_Inverted );

	palSubpixelRGB = videoSetupPalette( texPaletteSubpixelRGB );
	palSubpixelBGR = videoSetupPalette( texPaletteSubpixelBGR );

	assert( glGenTextures( 1, &videoFBTexture ) );
    assert( glBindTexture( 0, videoFBTexture ) == 1 );
    assert( glTexImageNtr2D( GL_RGB4, 256, 512, TEXGEN_TEXCOORD, NULL, NULL ) == 1 );
}

LOCALFUNC void videoFrameScaled( void ) {
    static const int orthoLeft = floattof32( 0.0f );
    static const int orthoRight = floattof32( 1.0f );
    static const int orthoBottom = floattof32( 1.0f );
    static const int orthoTop = floattof32( 0.0f );
    static const int orthoNear = floattof32( 0.1f );
    static const int orthoFar = floattof32( 20.0f );
    static const int eye[ 3 ] = {
        floattof32( 0.0f ),
        floattof32( 0.0f ),
        floattof32( 1.0f )
    };
    static const int lookAt[ 3 ] = {
        floattof32( 0.0f ),
        floattof32( 0.0f ),
        floattof32( 0.0f )
    };
    static const int up[ 3 ] = {
        floattof32( 0.0f ),
        floattof32( 1.0f ),
        floattof32( 0.0f )
    };
    static const int fZero = floattof32( 0.0f );
    static const int fOne = floattof32( 1.0f );
    static const int depthNine = floattof32( 9.0f );
    static const int depthTen = floattof32( 10.0f );
    static const int screenScaleY = floattof32( 512.0f / vMacScreenHeight );
    static const int texOffsetStart = floattof32( 1.0f / 512.0f );
    static const int texOffsetEnd = fOne + floattof32( 1.0f / 512.0f );
    int i = 0;

    if ( ! renderNeedsRefresh )
        return;

    glMatrixMode( GL_PROJECTION );
    glLoadIdentity( );

    glOrthof32( orthoLeft, orthoRight, orthoBottom, orthoTop, orthoNear, orthoFar );

    glMatrixMode( GL_MODELVIEW );
    glLoadIdentity( );

    gluLookAtf32(
        eye[ 0 ], eye[ 1 ], eye[ 2 ],
        lookAt[ 0 ], lookAt[ 1 ], lookAt[ 2 ],
        up[ 0 ], up[ 1 ], up[ 2 ]
    );

    glColor3b( 255, 255, 255 );

    glPolyFmt( POLY_ALPHA( 31 ) | POLY_CULL_NONE );
    glBegin( GL_QUAD );
        /* Odd pixels */
        glBindTexture( 0, videoFBTexture );
        glAssignColorTable( videoFBTexture, videoGetGreyTexture( ) );
        for ( i = 0; i < 256; i += 4 ) {
            // Top-left
            glTexCoord2f32( textureEndsScaled[ i >> 2 ], fZero );
            glVertex3v16( screenStartsScaled[ i >> 2 ], fZero, depthNine );

            // Top-right
            glTexCoord2f32( textureStartsScaled[ i >> 2 ], fZero );
            glVertex3v16( screenEndsScaled[ i >> 2 ], fZero, depthNine );

            // Bottom-right
            glTexCoord2f32( textureStartsScaled[ i >> 2 ], fOne );
            glVertex3v16( screenEndsScaled[ i >> 2 ], screenScaleY, depthNine );

            // Bottom-left
            glTexCoord2f32( textureEndsScaled[ i >> 2 ], fOne );
            glVertex3v16( screenStartsScaled[ i >> 2 ], screenScaleY, depthNine );
        }
    glEnd( );

    glPolyFmt( POLY_ALPHA( 15 ) | POLY_CULL_NONE );
    glBegin( GL_QUAD );
        for ( i = 0; i < 256; i += 4 ) {
            // Top-left
            glTexCoord2f32( textureEndsScaled[ i >> 2 ], texOffsetStart );
            glVertex3v16( screenStartsScaled[ i >> 2 ], fZero, depthTen );

            // Top-right
            glTexCoord2f32( textureStartsScaled[ i >> 2 ], texOffsetStart );
            glVertex3v16( screenEndsScaled[ i >> 2 ], fZero, depthTen );

            // Bottom-right
            glTexCoord2f32( textureStartsScaled[ i >> 2 ], texOffsetEnd );
            glVertex3v16( screenEndsScaled[ i >> 2 ], screenScaleY, depthTen );

            // Bottom-left
            glTexCoord2f32( textureEndsScaled[ i >> 2 ], texOffsetEnd );
            glVertex3v16( screenStartsScaled[ i >> 2 ], screenScaleY, depthTen );
        }
    glEnd( );

    glFlush( 0 );
}

LOCALFUNC void videoFrameUnscaled( void ) {
    static const int orthoLeft = floattof32( 0.0f );
    static const int orthoRight = floattof32( 1.0f );
    static const int orthoBottom = floattof32( 1.0f );
    static const int orthoTop = floattof32( 0.0f );
    static const int orthoNear = floattof32( 0.1f );
    static const int orthoFar = floattof32( 20.0f );
    static const int eye[ 3 ] = {
        floattof32( 0.0f ),
        floattof32( 0.0f ),
        floattof32( 1.0f )
    };
    static const int lookAt[ 3 ] = {
        floattof32( 0.0f ),
        floattof32( 0.0f ),
        floattof32( 0.0f )
    };
    static const int up[ 3 ] = {
        floattof32( 0.0f ),
        floattof32( 1.0f ),
        floattof32( 0.0f )
    };
    static const int scaleX = floattof32( 256.0f );
    static const int scaleY = floattof32( 192.0f );
    static const int translateZ = floattof32( 1.0f );
    static const int texCoordsMask[ 4 ][ 2 ] = {
        { floattof32( 0.0f ), floattof32( 0.0f ) }, // Top-left
        { floattof32( 1.0f ), floattof32( 0.0f ) }, // Top-right
        { floattof32( 1.0f ), floattof32( 1.0f ) }, // Bottom-right
        { floattof32( 0.0f ), floattof32( 1.0f ) }  // Bottom-left
    };
    static const int vertCoordsMask[ 4 ][ 3 ] = {
        { floattof32( 0.0f ), floattof32( 0.0f ), floattof32( 10.0f ) },    // Top-left
        { floattof32( 2.0f ), floattof32( 0.0f ), floattof32( 10.0f ) },    // Top-right
        { floattof32( 2.0f ), floattof32( 2.0f ), floattof32( 10.0f ) },    // Bottom-right
        { floattof32( 0.0f ), floattof32( 2.0f ), floattof32( 10.0f ) }     // Bottom-left
    };
    static const int fZero = floattof32( 0.0f );
    static const int fOne = floattof32( 1.0f );
    static const int depthNine = floattof32( 9.0f );
    static const int depthTen = floattof32( 10.0f );
    static const int screenScaleY = floattof32( 2.6666666667f );
	int videoScrollX = 0;
	int videoScrollY = 0;
	uint32_t scrollWord = 0;

	scrollWord = videoScrollWord;
	videoScrollX = ( int ) ( scrollWord & 0xFFFF );
	videoScrollY = ( int ) ( scrollWord >> 16 ) & 0xFFFF;

    glMatrixMode( GL_PROJECTION );
    glLoadIdentity( );

    glOrthof32( orthoLeft, orthoRight, orthoBottom, orthoTop, orthoNear, orthoFar );

    glMatrixMode( GL_MODELVIEW );
    glLoadIdentity( );

    gluLookAtf32(
        eye[ 0 ], eye[ 1 ], eye[ 2 ],
        lookAt[ 0 ], lookAt[ 1 ], lookAt[ 2 ],
        up[ 0 ], up[ 1 ], up[ 2 ]
    );

    glColor3b( 255, 255, 255 );

    glTranslatef32( 
        -( divf32( inttof32( videoScrollX ), scaleX  ) ),
        -( divf32( inttof32( videoScrollY ), scaleY ) ),
        translateZ
    );

    glPolyFmt( POLY_ALPHA( 31 ) | POLY_CULL_NONE | POLY_DEPTH_TEST_LESS );
    glBegin( GL_QUADS );
        /* Odd pixels */
        glBindTexture( 0, videoFBTexture );
        glAssignColorTable( videoFBTexture, videoGetOddTexture( ) );

        for ( int i = 0; i < 512; i += 8 ) {
            // Top-left
            glTexCoord2f32( textureEnds[ i >> 3 ], fZero );
            glVertex3v16( screenStarts[ i >> 3 ], fZero, depthNine );

            // Top-right
            glTexCoord2f32( textureStarts[ i >> 3 ], fZero );
            glVertex3v16( screenEnds[ i >> 3 ], fZero, depthNine );

            // Bottom-right
            glTexCoord2f32( textureStarts[ i >> 3 ], fOne );
            glVertex3v16( screenEnds[ i >> 3 ], screenScaleY, depthNine );

            // Bottom-left
            glTexCoord2f32( textureEnds[ i >> 3 ], fOne );
            glVertex3v16( screenStarts[ i >> 3 ], screenScaleY, depthNine );
        }

        /* Mask texture */
        glBindTexture( 0, videoMaskTexture );

        // Top-left
        glTexCoord2f32( texCoordsMask[ 0 ][ 0 ], texCoordsMask[ 0 ][ 1 ] );
        glVertex3v16( vertCoordsMask[ 0 ][ 0 ], vertCoordsMask[ 0 ][ 1 ], vertCoordsMask[ 0 ][ 2 ] );

        // Top-right
        glTexCoord2f32( texCoordsMask[ 1 ][ 0 ], texCoordsMask[ 1 ][ 1 ] );
        glVertex3v16( vertCoordsMask[ 1 ][ 0 ], vertCoordsMask[ 1 ][ 1 ], vertCoordsMask[ 1 ][ 2 ] );

        // Bottom-right
        glTexCoord2f32( texCoordsMask[ 2 ][ 0 ], texCoordsMask[ 2 ][ 1 ] );
        glVertex3v16( vertCoordsMask[ 2 ][ 0 ], vertCoordsMask[ 2 ][ 1 ], vertCoordsMask[ 2 ][ 2 ] );

        // Bottom-left
        glTexCoord2f32( texCoordsMask[ 3 ][ 0 ], texCoordsMask[ 3 ][ 1 ] );
        glVertex3v16( vertCoordsMask[ 3 ][ 0 ], vertCoordsMask[ 3 ][ 1 ], vertCoordsMask[ 3 ][ 2 ] );
    glEnd( );

    glPolyFmt( POLY_ALPHA( 31 ) | POLY_CULL_NONE | POLY_DEPTH_TEST_EQUAL );
    glBegin( GL_QUADS );
        /* Even pixels */
        glBindTexture( 0, videoFBTexture );
        glAssignColorTable( videoFBTexture, videoGetEvenTexture( ) );

        for ( int i = 0; i < 512; i += 8 ) {
            // Top-left
            glTexCoord2f32( textureEnds[ i >> 3 ], fZero );
            glVertex3v16( screenStarts[ i >> 3 ], fZero, depthTen );

            // Top-right
            glTexCoord2f32( textureStarts[ i >> 3 ], fZero );
            glVertex3v16( screenEnds[ i >> 3 ], fZero, depthTen );

            // Bottom-right
            glTexCoord2f32( textureStarts[ i >> 3 ], fOne );
            glVertex3v16( screenEnds[ i >> 3 ], screenScaleY, depthTen );

            // Bottom-left
            glTexCoord2f32( textureEnds[ i >> 3 ], fOne );
            glVertex3v16( screenStarts[ i >> 3], screenScaleY, depthTen );
        }
    glEnd( );
    glFlush( 0 );
}

/* --- UI System Definitions --- */

#define MaxKeyboardEvents 256

/* --- UI System Types --- */

typedef struct {
	int macKey;
	int down;
} KeyboardEvent;

typedef struct {
	int macKey;
	int shiftMod;
} MacKeyDef;

/* --- UI System Globals --- */

LOCALVAR lv_obj_t* uiFileExplorer = NULL;

LOCALVAR UIEmulatorSpeed speedSetting = UI_SEL_EMULATOR_SPEED_UNLIMITED;

LOCALVAR KeyboardEvent keyboardEvents[ MaxKeyboardEvents ];
LOCALVAR int keyboardEventCount = 0;
LOCALVAR int keyboardEventPos = 0;

LOCALVAR const MacKeyDef keyboardConversionTable[ 128 ] = {
	// Non printable chars
	{ -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 },
	{ -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 },
	{ -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 },
	{ -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 },
	{ MKC_Space, 0 },		// Space
	{ MKC_1, 1 },			// !
	{ MKC_SingleQuote, 1 },	// "
	{ MKC_3, 1 },			// #
	{ MKC_4, 1 },			// $
	{ MKC_5, 1 },			// %
	{ MKC_7, 1 },			// &
	{ MKC_SingleQuote, 0 },	// '
	{ MKC_9, 1 },			// (
	{ MKC_0, 1 },			// )
	{ MKC_8, 1 },			// *
	{ MKC_Equal, 1 },		// +
	{ MKC_Comma, 0 },		// ,
	{ MKC_Minus, 0 },		// -
	{ MKC_Period, 0 },		// .
	{ MKC_Slash, 0 },		// /
	{ MKC_0, 0 },			// 0
	{ MKC_1, 0 },			// 1
	{ MKC_2, 0 },			// 2
	{ MKC_3, 0 },			// 3
	{ MKC_4, 0 },			// 4
	{ MKC_5, 0 },			// 5
	{ MKC_6, 0 },			// 6
	{ MKC_7, 0 },			// 7
	{ MKC_8, 0 },			// 8
	{ MKC_9, 0 },			// 9
	{ MKC_SemiColon, 1 },	// :
	{ MKC_SemiColon, 0 },	// ;
	{ MKC_Comma, 1 },		// <
	{ MKC_Equal, 0 },		// =
	{ MKC_Period, 1 },		// >
	{ MKC_Slash, 1 },		// ?

	{ MKC_2, 1 },			// @
	{ MKC_A, 1 },			// A
	{ MKC_B, 1 },			// B
	{ MKC_C, 1 },			// C
	{ MKC_D, 1 },			// D
	{ MKC_E, 1 },			// E
	{ MKC_F, 1 },			// F
	{ MKC_G, 1 },			// G
	{ MKC_H, 1 },			// H
	{ MKC_I, 1 },			// I
	{ MKC_J, 1 },			// J
	{ MKC_K, 1 },			// K
	{ MKC_L, 1 },			// L
	{ MKC_M, 1 },			// M
	{ MKC_N, 1 },			// N
	{ MKC_O, 1 },			// O
	{ MKC_P, 1 },			// P
	{ MKC_Q, 1 },			// Q
	{ MKC_R, 1 },			// R
	{ MKC_S, 1 },			// S
	{ MKC_T, 1 },			// T
	{ MKC_U, 1 },			// U
	{ MKC_V, 1 },			// V
	{ MKC_W, 1 },			// W
	{ MKC_X, 1 },			// X
	{ MKC_Y, 1 },			// Y
	{ MKC_Z, 1 },			// Z
	{ MKC_LeftBracket, 0 },	// [
	{ MKC_BackSlash, 0 },	// backslash
	{ MKC_RightBracket, 0 },// ]
	{ MKC_6, 1 },			// ^
	{ MKC_Minus, 1 },		// _

	{ MKC_Grave, 0 },		// `
	{ MKC_A, 0 },			// a
	{ MKC_B, 0 },			// b
	{ MKC_C, 0 },			// c
	{ MKC_D, 0 },			// d
	{ MKC_E, 0 },			// e
	{ MKC_F, 0 },			// f
	{ MKC_G, 0 },			// g
	{ MKC_H, 0 },			// h
	{ MKC_I, 0 },			// i
	{ MKC_J, 0 },			// j
	{ MKC_K, 0 },			// k
	{ MKC_L, 0 },			// l
	{ MKC_M, 0 },			// m
	{ MKC_N, 0 },			// n
	{ MKC_O, 0 },			// o
	{ MKC_P, 0 },			// p
	{ MKC_Q, 0 },			// q
	{ MKC_R, 0 },			// r
	{ MKC_S, 0 },			// s
	{ MKC_T, 0 },			// t
	{ MKC_U, 0 },			// u
	{ MKC_V, 0 },			// v
	{ MKC_W, 0 },			// w
	{ MKC_X, 0 },			// x
	{ MKC_Y, 0 },			// y
	{ MKC_Z, 0 },			// z
	{ MKC_LeftBracket, 1 },	// {
	{ MKC_BackSlash, 1 },	// |
	{ MKC_RightBracket, 1 },// }
	{ MKC_Grave, 1 },		// ~
	{ MKC_None, 0 }			// del
};

/* --- Keyboard stuff --- */

LOCALPROC keyboardClearEvents( void ) {
	// 0xFF == -1 == not a key
	memset( keyboardEvents, 0xFF, sizeof( keyboardEvents ) );

	keyboardEventCount = 0;
	keyboardEventPos = 0;
}

LOCALPROC keyboardAddKeyEvent0( int macKey, int down ) {
	assert( keyboardEventCount < MaxKeyboardEvents );

	keyboardEvents[ keyboardEventCount ].macKey = macKey;
	keyboardEvents[ keyboardEventCount++ ].down = down;
}

LOCALPROC keyboardAddKeyEvent( int macKey, int shiftMod ) {
	if ( shiftMod )
		keyboardAddKeyEvent0( MKC_Shift, 1 );

	keyboardAddKeyEvent0( macKey, 1 );
	keyboardAddKeyEvent0( macKey, 0 );

	if ( shiftMod )
		keyboardAddKeyEvent0( MKC_Shift, 0 );
}

LOCALPROC keyboardMacKeyFromKeyboard( int c, int* outMacKey, int* outShiftMod ) {
	assert( outMacKey != NULL );
	assert( outShiftMod != NULL );

	*outMacKey = keyboardConversionTable[ c ].macKey;
	*outShiftMod = keyboardConversionTable[ c ].shiftMod;
}

LOCALPROC keyboardMacKeyFromString( const char* str ) {
	int macKey = 0;
	int shiftMod = 0;

	while ( *str ) {
		keyboardMacKeyFromKeyboard( *str, &macKey, &shiftMod );
		keyboardAddKeyEvent( macKey, shiftMod );

		str++;
	}
}

#define MKC_Unbound 0xFE
#define MKC_Mouse 0xFD

#define DefaultBindingUp MKC_Up
#define DefaultBindingDown MKC_Down
#define DefaultBindingLeft MKC_Left
#define DefaultBindingRight MKC_Right

#define DefaultBindingA MKC_Unbound
#define DefaultBindingB MKC_Unbound
#define DefaultBindingX MKC_Mouse
#define DefaultBindingY MKC_Unbound

#define DefaultBindingL MKC_Mouse
#define DefaultBindingR MKC_Mouse

LOCALVAR const int bindingMacKeyToDropdownIndex[ 256 ] = {
	[ MKC_Unbound ] = 0,
	[ MKC_Mouse ] = 1,
	[ MKC_Up ] = 2,
	[ MKC_Down ] = 3,
	[ MKC_Left ] = 4,
	[ MKC_Right ] = 5,
	[ MKC_Return ] = 6,
	[ MKC_Space ] = 7,
	[ MKC_Tab ] = 8,
	[ MKC_Command ] = 9,
	[ MKC_Shift ] = 10,
	[ MKC_Option ] = 11,
	[ MKC_BackSpace ] = 12,
	[ MKC_Q ] = 13,
	[ MKC_W ] = 14,
	[ MKC_E ] = 15,
	[ MKC_R ] = 16,
	[ MKC_T ] = 17,
	[ MKC_Y ] = 18,
	[ MKC_U ] = 19,
	[ MKC_I ] = 20,
	[ MKC_O ] = 21,
	[ MKC_P ] = 22,
	[ MKC_LeftBracket ] = 23,
	[ MKC_RightBracket ] = 24,
	[ MKC_BackSlash ] = 25,
	[ MKC_A ] = 26,
	[ MKC_S ] = 27,
	[ MKC_D ] = 28,
	[ MKC_F ] = 29,
	[ MKC_G ] = 30,
	[ MKC_H ] = 31,
	[ MKC_J ] = 32,
	[ MKC_K ] = 33,
	[ MKC_L ] = 34,
	[ MKC_SemiColon ] = 35,
	[ MKC_SingleQuote ] = 36,
	[ MKC_Z ] = 37,
	[ MKC_X ] = 38,
	[ MKC_C ] = 39,
	[ MKC_V ] = 40,
	[ MKC_B ] = 41,
	[ MKC_N ] = 42,
	[ MKC_M ] = 43,
	[ MKC_Comma ] = 44,
	[ MKC_Period ] = 45,
	[ MKC_Slash ] = 46,
	[ MKC_Grave ] = 47,
	[ MKC_1 ] = 48,
	[ MKC_2 ] = 49,
	[ MKC_3 ] = 50,
	[ MKC_4 ] = 51,
	[ MKC_5 ] = 52,
	[ MKC_6 ] = 53,
	[ MKC_7 ] = 54,
	[ MKC_8 ] = 55,
	[ MKC_9 ] = 56,
	[ MKC_0 ] = 57,
	[ MKC_Minus ] = 58,
	[ MKC_Equal ] = 59
};

LOCALVAR const int bindingDropdownMacKeys[ ] = {
	MKC_Unbound,
	MKC_Mouse,
	MKC_Up,
	MKC_Down,
	MKC_Left,
	MKC_Right,
	MKC_Return,
	MKC_Space,
	MKC_Tab,
	MKC_Command,
	MKC_Shift,
	MKC_Option,
	MKC_BackSpace,
	MKC_Q,
	MKC_W,
	MKC_E,
	MKC_R,
	MKC_T,
	MKC_Y,
	MKC_U,
	MKC_I,
	MKC_O,
	MKC_P,
	MKC_LeftBracket,
	MKC_RightBracket,
	MKC_BackSlash,
	MKC_A,
	MKC_S,
	MKC_D,
	MKC_F,
	MKC_G,
	MKC_H,
	MKC_J,
	MKC_K,
	MKC_L,
	MKC_SemiColon,
	MKC_SingleQuote,
	MKC_Z,
	MKC_X,
	MKC_C,
	MKC_V,
	MKC_B,
	MKC_N,
	MKC_M,
	MKC_Comma,
	MKC_Period,
	MKC_Slash,
	MKC_Grave,
	MKC_1,
	MKC_2,
	MKC_3,
	MKC_4,
	MKC_5,
	MKC_6,
	MKC_7,
	MKC_8,
	MKC_9,
	MKC_0,
	MKC_Minus,
	MKC_Equal
};

LOCALPROC bindingSetupBinds( void ) {
	uint32_t up = 0;
	uint32_t down = 0;
	uint32_t left = 0;
	uint32_t right = 0;
	uint32_t a = 0;
	uint32_t b = 0;
	uint32_t x = 0;
	uint32_t y = 0;
	uint32_t l = 0;
	uint32_t r = 0;

	up = lv_dropdown_get_selected( ui_uiDropdownDpadUp );
	down = lv_dropdown_get_selected( ui_uiDropdownDpadDown );
	left = lv_dropdown_get_selected( ui_uiDropdownDpadLeft );
	right = lv_dropdown_get_selected( ui_uiDropdownDpadRight );

	a = lv_dropdown_get_selected( ui_uiDropdownA );
	b = lv_dropdown_get_selected( ui_uiDropdownB );
	x = lv_dropdown_get_selected( ui_uiDropdownX );
	y = lv_dropdown_get_selected( ui_uiDropdownY );

	l = lv_dropdown_get_selected( ui_uiDropdownL );
	r = lv_dropdown_get_selected( ui_uiDropdownR );

	up = bindingDropdownMacKeys[ up ];
	down = bindingDropdownMacKeys[ down ];
	left = bindingDropdownMacKeys[ left ];
	right = bindingDropdownMacKeys[ right ];

	a = bindingDropdownMacKeys[ a ];
	b = bindingDropdownMacKeys[ b ];
	x = bindingDropdownMacKeys[ x ];
	y = bindingDropdownMacKeys[ y ];

	l = bindingDropdownMacKeys[ l ];
	r = bindingDropdownMacKeys[ r ];

	if ( up != MKC_None ) inputBindingUp = up;
	if ( down != MKC_None ) inputBindingDown = down;
	if ( left != MKC_None ) inputBindingLeft = left;
	if ( right != MKC_None ) inputBindingRight = right;

	if ( a != MKC_None ) inputBindingA = a;
	if ( b != MKC_None ) inputBindingB = b;
	if ( x != MKC_None ) inputBindingX = x;
	if ( y != MKC_None ) inputBindingY = y;

	if ( l != MKC_None ) inputBindingL = l;
	if ( r != MKC_None ) inputBindingR = r;

	asm volatile( "nop" );
}

/* --- LVGL Helpers --- */

LOCALFUNC blnr uiIsChecked( lv_obj_t* obj ) {
	return lv_obj_has_state( obj, LV_STATE_CHECKED );
}

LOCALFUNC void uiGetDropdownselected( lv_obj_t* obj, char* buf, size_t bufLen ) {
	lv_dropdown_get_selected_str( obj, buf, bufLen );
}

LOCALPROC uiSetupDefaults( void ) {
	// Mouse tab
	lv_dropdown_set_selected( ui_uiDropdownMouseMode, inputMouseMode );
	lv_slider_set_value( ui_uiSliderAcceleration, inputMouseAcceleration, LV_ANIM_OFF );

	switch ( WantInitSpeedValue ) {
		case 1: {
			lv_dropdown_set_selected( ui_uiDropdownEmuSpeed, UI_SEL_EMULATOR_SPEED_1X );
			break;
		}
		case 2: {
			lv_dropdown_set_selected( ui_uiDropdownEmuSpeed, UI_SEL_EMULATOR_SPEED_2X );
			break;
		}
		case 0:
		default: {
			lv_dropdown_set_selected( ui_uiDropdownEmuSpeed, UI_SEL_EMULATOR_SPEED_UNLIMITED );
			break;
		}
	}

	lv_dropdown_set_selected( ui_uiDropdownDpadUp, bindingMacKeyToDropdownIndex[ DefaultBindingUp ] );
	lv_dropdown_set_selected( ui_uiDropdownDpadDown, bindingMacKeyToDropdownIndex[ DefaultBindingDown ] );
	lv_dropdown_set_selected( ui_uiDropdownDpadLeft, bindingMacKeyToDropdownIndex[ DefaultBindingLeft ] );
	lv_dropdown_set_selected( ui_uiDropdownDpadRight, bindingMacKeyToDropdownIndex[ DefaultBindingRight ] );

	lv_dropdown_set_selected( ui_uiDropdownA, bindingMacKeyToDropdownIndex[ DefaultBindingA ] );
	lv_dropdown_set_selected( ui_uiDropdownB, bindingMacKeyToDropdownIndex[ DefaultBindingB ] );
	lv_dropdown_set_selected( ui_uiDropdownX, bindingMacKeyToDropdownIndex[ DefaultBindingX ] );
	lv_dropdown_set_selected( ui_uiDropdownY, bindingMacKeyToDropdownIndex[ DefaultBindingY ] );

	lv_dropdown_set_selected( ui_uiDropdownL, bindingMacKeyToDropdownIndex[ DefaultBindingL ] );
	lv_dropdown_set_selected( ui_uiDropdownR, bindingMacKeyToDropdownIndex[ DefaultBindingR ] );

	bindingSetupBinds( );
}

/* --- LVGL Events --- */

void uiDisplayTabValueChangedCallback( lv_event_t* e ) {
	if ( uiIsChecked( ui_uiSwitchScale ) )
		videoSetScaled( );
	else
		videoSetUnscaled( );

	videoIsInverted = uiIsChecked( ui_uiSwitchInvert ) ? 1 : 0;
	videoIsSubpixel = uiIsChecked( ui_uiSwitchSubpixelMode ) ? 1 : 0;
	
	videoSubpixelMain = lv_dropdown_get_selected( ui_uiDropdownSubpxTop );
	videoSubpixelSub = lv_dropdown_get_selected( ui_uiDropdownSubpxBottom );

	renderNeedsRefresh = 1;
}

void uiCallbackEmulatorReset( lv_event_t* e ) {
	WantMacReset = trueblnr;
}

void uiCallbackEmulatorExit( lv_event_t* e ) {
	RequestMacOff = trueblnr;
}

void uiCallbackEmulatorForceExit( lv_event_t* e ) {
	ForceMacOff = trueblnr;
}

void uiMouseTabBindingChanged( lv_event_t* e ) {
	bindingSetupBinds( );
}

#if MySoundEnabled
LOCALPROC MySound_Start( void );
LOCALPROC MySound_Stop( void );
#endif

void uiEmulatorTabValueChangedCallback( lv_event_t* e ) {
#if MySoundEnabled
	if ( wasInitOK ) {
		if ( uiIsChecked( ui_uiSwitchSound ) ) {
			HaveSoundOut = trueblnr;
			MySound_Start( );
		}
		else {
			MySound_Stop( );
			HaveSoundOut = falseblnr;
		}
	}
#endif

	speedSetting = lv_dropdown_get_selected( ui_uiDropdownEmuSpeed );

	switch ( speedSetting ) {
		case UI_SEL_EMULATOR_SPEED_1X:
			SetSpeedValue( 0 );
			break;
		case UI_SEL_EMULATOR_SPEED_2X:
			SetSpeedValue( 1 );
			break;
		case UI_SEL_EMULATOR_SPEED_UNLIMITED:
			SetSpeedValue( -1 );
			break;
		default:
			speedSetting = UI_SEL_EMULATOR_SPEED_1X;
			SetSpeedValue( 0 );
			break;
	};
}

void uiKeyboardEnterCallback( lv_event_t* e ) {
	const char* buttonText = NULL;
	uint32_t buttonID = 0;
	
	buttonID = lv_keyboard_get_selected_button( ui_uiKeyboardKeyboard );
	buttonText = lv_keyboard_get_button_text( ui_uiKeyboardKeyboard, buttonID );

	if ( strcmp( buttonText, LV_SYMBOL_NEW_LINE ) == 0 ) 
		keyboardAddKeyEvent( MKC_Return, 0 );
}

void uiKeyboardInsertCallback( lv_event_t* e ) {
	// Do nothing if we're already spitting out text
	if ( keyboardEventCount == 0 ) {
		keyboardMacKeyFromString( lv_textarea_get_text( ui_uiKeyboardTextArea ) );
		lv_textarea_set_text( ui_uiKeyboardTextArea, "" );
	}
}

void uiKeyboardBKSPCallback( lv_event_t* e ) {
	if ( keyboardEventCount == 0 )
		keyboardAddKeyEvent( MKC_BackSpace, 0 );
}

void uiKeyboardCommandCallback( lv_event_t* e ) {
	Keyboard_UpdateKeyMap2( MKC_Command, ( uiIsChecked( ui_uiCommandCheckbox ) ) ? trueblnr : falseblnr );
}

void uiKeyboardOptionCallback( lv_event_t* e ) {
	Keyboard_UpdateKeyMap2( MKC_Option, ( uiIsChecked( ui_uiOptionCheckbox ) ) ? trueblnr : falseblnr );
}

void uiKeyboardESCCallback( lv_event_t* e ) {
	if ( keyboardEventCount == 0 )
		keyboardAddKeyEvent( MKC_Escape, 0 );
}

void uiMouseTabValueChangedCallback( lv_event_t* e ) {
	inputMouseMode = lv_dropdown_get_selected( ui_uiDropdownMouseMode );
	inputMouseAcceleration = lv_slider_get_value( ui_uiSliderAcceleration );
}

LOCALPROC uiFileExplorerValueChangedCallback( lv_event_t* e ) {
	const char* selFileName = NULL;
	const char* curPath = NULL;
	char path[ 256 ];

	curPath = lv_file_explorer_get_current_path( uiFileExplorer ) + 2;	// Skip past drive letter
	selFileName = lv_file_explorer_get_selected_file_name( uiFileExplorer );

	snprintf( path, sizeof( path ) - 1, "%s%s", curPath, selFileName );

	Sony_Insert1( path, falseblnr );
}

LOCALFUNC blnr InitInsertDiskUI( void ) {
	assert( ( uiFileExplorer = lv_file_explorer_create( ui_uiTabPageInsert ) ) != NULL );

	lv_obj_set_style_text_font( uiFileExplorer, &lv_font_montserrat_8, LV_PART_MAIN );
	lv_obj_set_style_text_font( uiFileExplorer, &lv_font_montserrat_8, LV_PART_ITEMS );
	lv_obj_set_style_text_font( uiFileExplorer, &lv_font_montserrat_8, LV_PART_SELECTED );
	lv_obj_set_style_text_font( uiFileExplorer, &lv_font_montserrat_8, LV_PART_ANY );

	lv_obj_add_event_cb( uiFileExplorer, uiFileExplorerValueChangedCallback, LV_EVENT_VALUE_CHANGED, NULL );

	lv_file_explorer_open_dir( uiFileExplorer, "C://data/minivmac" );
	lv_file_explorer_set_sort( uiFileExplorer, LV_EXPLORER_SORT_KIND );

	return trueblnr;
}

#include "SCRNEMDV.h"

LOCALFUNC void videoVBlankIRQ( void ) {
	if ( videoNeedsFlip ) {
		if ( videoShowBankA ) {
			vramSetBankB( VRAM_B_LCD );
			vramSetBankA( VRAM_A_TEXTURE_SLOT0 );
		} else {
		 	vramSetBankB( VRAM_B_TEXTURE_SLOT0 );
			vramSetBankA( VRAM_A_LCD );
		}

		videoNeedsFlip = 0;
	}

    vblankCount++;
}

/* --- video out --- */

#if MayFullScreen && (2 == SDL_MAJOR_VERSION)
LOCALVAR int hOffset;
LOCALVAR int vOffset;
#endif

#if VarFullScreen
LOCALVAR blnr UseFullScreen = (WantInitFullScreen != 0);
#endif

#if EnableMagnify
LOCALVAR blnr UseMagnify = (WantInitMagnify != 0);
#endif

LOCALVAR blnr gBackgroundFlag = falseblnr;
LOCALVAR blnr gTrueBackgroundFlag = falseblnr;
LOCALVAR blnr CurSpeedStopped = trueblnr;

LOCALPROC MyDrawChangesAndClear(void)
{
}

GLOBALOSGLUPROC DoneWithDrawingForTick(void)
{
#if EnableFSMouseMotion
	if (HaveMouseMotion) {
		AutoScrollScreen();
	}
#endif
	MyDrawChangesAndClear();
}

/* --- mouse --- */

/* cursor hiding */

LOCALVAR blnr HaveCursorHidden = falseblnr;
LOCALVAR blnr WantCursorHidden = falseblnr;

LOCALPROC ForceShowCursor(void)
{
}

/* cursor moving */

/*
	OSGLUxxx common:
	When "EnableFSMouseMotion" the platform
	specific code can get relative mouse
	motion, instead of absolute coordinates
	on the emulated screen. It should
	set HaveMouseMotion to true when
	it is doing this (normally when in
	full screen mode.)

	This can usually be implemented by
	hiding the platform specific cursor,
	and then keeping it within a box,
	moving the cursor back to the center whenever
	it leaves the box. This requires the
	ability to move the cursor (in MyMoveMouse).
*/

/* cursor state */

LOCALPROC MousePositionNotify(int NewMousePosh, int NewMousePosv)
{
	blnr ShouldHaveCursorHidden = trueblnr;

#if EnableMagnify
	if (UseMagnify) {
		NewMousePosh /= MyWindowScale;
		NewMousePosv /= MyWindowScale;
	}
#endif

#if VarFullScreen
	if (UseFullScreen)
#endif
#if MayFullScreen
	{
		NewMousePosh += ViewHStart;
		NewMousePosv += ViewVStart;
	}
#endif

#if EnableFSMouseMotion
	if (HaveMouseMotion) {
		MyMousePositionSetDelta(NewMousePosh - SavedMouseH,
			NewMousePosv - SavedMouseV);
		SavedMouseH = NewMousePosh;
		SavedMouseV = NewMousePosv;
	} else
#endif
	{
		if (NewMousePosh < 0) {
			NewMousePosh = 0;
			ShouldHaveCursorHidden = falseblnr;
		} else if (NewMousePosh >= vMacScreenWidth) {
			NewMousePosh = vMacScreenWidth - 1;
			ShouldHaveCursorHidden = falseblnr;
		}
		if (NewMousePosv < 0) {
			NewMousePosv = 0;
			ShouldHaveCursorHidden = falseblnr;
		} else if (NewMousePosv >= vMacScreenHeight) {
			NewMousePosv = vMacScreenHeight - 1;
			ShouldHaveCursorHidden = falseblnr;
		}

#if VarFullScreen
		if (UseFullScreen)
#endif
#if MayFullScreen
		{
			ShouldHaveCursorHidden = trueblnr;
		}
#endif

		/* if (ShouldHaveCursorHidden || CurMouseButton) */
		/*
			for a game like arkanoid, would like mouse to still
			move even when outside window in one direction
		*/
		MyMousePositionSet(NewMousePosh, NewMousePosv);
	}

	WantCursorHidden = ShouldHaveCursorHidden;
}

LOCALPROC MousePositionNotifyRelative(int deltah, int deltav)
{
	blnr ShouldHaveCursorHidden = trueblnr;

	MyMousePositionSetDelta(deltah,
		deltav);

	WantCursorHidden = ShouldHaveCursorHidden;
}

/* --- Input --- */

#define HandleDSToMacKey( dskey, mackey ) do { \
	if ( inputKeysDown & dskey ) \
		Keyboard_UpdateKeyMap2( mackey, trueblnr ); \
	if ( inputKeysUp & dskey ) \
		Keyboard_UpdateKeyMap2( mackey, falseblnr ); \
} while ( 0 )

#define NumTouchSamples 4
#define TouchSampleMask ( NumTouchSamples - 1 )

LOCALVAR touchPosition touchBuffer[ NumTouchSamples ];
LOCALVAR int touchIdx = 0;

LOCALPROC inputTouchUpdate( touchPosition* out ) {
	touchPosition* ptr = NULL;
	touchPosition tmp;
	int px = 0;
	int py = 0;
	int i = 0;

	assert( out != NULL );

	if ( inputKeysDown & KEY_TOUCH ) {
		for ( i = 0; i < NumTouchSamples; i++ )
			touchRead( &touchBuffer[ i ] );

		out->px = touchBuffer[ 0 ].px;
		out->py = touchBuffer[ 0 ].py;
		touchIdx = 0;
	}

	if ( inputKeysHeld & KEY_TOUCH ) {
		ptr = &touchBuffer[ touchIdx ];
		touchIdx = ( touchIdx + 1 ) & TouchSampleMask;

		touchRead( ptr );

		for ( i = 0; i < NumTouchSamples; i++ ) {
			px+= touchBuffer[ i ].px;
			py+= touchBuffer[ i ].py;
		}

		// Filtering:
		out->px = px / NumTouchSamples;
		out->py = py / NumTouchSamples;
	}

	if ( inputKeysUp & KEY_TOUCH ) {
		// Fill with last position
		memcpy( &tmp, &touchBuffer[ ( touchIdx - 1 ) & TouchSampleMask ], sizeof( touchPosition ) );

		for ( i = 0; i < NumTouchSamples; i++ )
			memcpy( &touchBuffer[ i ], &tmp, sizeof( touchPosition ) );

		out->px = tmp.px;
		out->py = tmp.py;
		touchIdx = 0;
	}
}

LOCALPROC inputMouseMove_DPAD( void ) {
	int dx = 0;
	int dy = 0;

	dx = ( inputKeysHeld & KEY_LEFT ) ? -1 : dx;
	dx = ( inputKeysHeld & KEY_RIGHT ) ? 1 : dx;

	dy = ( inputKeysHeld & KEY_UP ) ? -1 : dy;
	dy = ( inputKeysHeld & KEY_DOWN ) ? 1 : dy;

	if ( dx || dy ) {
		MousePositionNotifyRelative( 
			dx * inputMouseAcceleration,
			dy * inputMouseAcceleration
		);
	}
}

LOCALPROC inputMouseMove_ABXY( void ) {
	int dx = 0;
	int dy = 0;

	dx = ( inputKeysHeld & KEY_Y ) ? -1 : dx;
	dx = ( inputKeysHeld & KEY_A ) ? 1 : dx;

	dy = ( inputKeysHeld & KEY_X ) ? -1 : dy;
	dy = ( inputKeysHeld & KEY_B ) ? 1 : dy;

	if ( dx || dy ) {
		MousePositionNotifyRelative( 
			dx * inputMouseAcceleration,
			dy * inputMouseAcceleration
		);
	}
}

LOCALPROC inputMouseMove_Scaled( void ) {
	static const int fxMacScreenHeight = inttof32( vMacScreenHeight );
	static const int fxDSScreenHeight = inttof32( SCREEN_HEIGHT );
	int mouseX = 0;
	int mouseY = 0;

	if ( ( ( inputKeysHeld | inputKeysDown )  & KEY_TOUCH ) && ! videoUIHasFocus( ) ) {
		mouseX = inputTouchPos.px << 1;
		mouseY = inttof32( inputTouchPos.py );

		mouseY = divf32( mouseY, fxDSScreenHeight );
		mouseY = mulf32( mouseY, fxMacScreenHeight );

		MousePositionNotify( mouseX, f32toint( mouseY ) );
	}
}

LOCALPROC inputMouseMove_Trackpad( void ) {
	static int lastTouchX = 0;
	static int lastTouchY = 0;
	int dx = 0;
	int dy = 0;

	if ( ! videoUIHasFocus( ) ) {
		if ( inputKeysDown & KEY_TOUCH ) {
			lastTouchX = inputTouchPos.px;
			lastTouchY = inputTouchPos.py;
		}

		if ( inputKeysHeld & KEY_TOUCH ) {
			dx = inputTouchPos.px - lastTouchX;
			dy = inputTouchPos.py - lastTouchY;

			if ( dx || dy ) {
				MousePositionNotifyRelative( 
					dx * inputMouseAcceleration, 
					dy * inputMouseAcceleration
				);
			}

			lastTouchX = inputTouchPos.px;
			lastTouchY = inputTouchPos.py;
		}

		if ( inputKeysUp & KEY_TOUCH ) {
			dx = 0;
			dy = 0;
		}
	}
}

LOCALPROC inputArrowMove_DPAD( void ) {
	if ( inputKeysDown & KEY_LEFT )	Keyboard_UpdateKeyMap2( MKC_Left, trueblnr );
	if ( inputKeysUp & KEY_LEFT ) Keyboard_UpdateKeyMap2( MKC_Left, falseblnr );

	if ( inputKeysDown & KEY_RIGHT ) Keyboard_UpdateKeyMap2( MKC_Right, trueblnr );
	if ( inputKeysUp & KEY_RIGHT ) Keyboard_UpdateKeyMap2( MKC_Right, falseblnr );

	if ( inputKeysDown & KEY_UP ) Keyboard_UpdateKeyMap2( MKC_Up, trueblnr );
	if ( inputKeysUp & KEY_UP ) Keyboard_UpdateKeyMap2( MKC_Up, falseblnr );

	if ( inputKeysDown & KEY_DOWN )	Keyboard_UpdateKeyMap2( MKC_Down, trueblnr );
	if ( inputKeysUp & KEY_DOWN ) Keyboard_UpdateKeyMap2( MKC_Down, falseblnr );
}

LOCALPROC inputArrowMove_ABXY( void ) {
	if ( inputKeysDown & KEY_Y ) Keyboard_UpdateKeyMap2( MKC_Left, trueblnr );
	if ( inputKeysUp & KEY_Y ) Keyboard_UpdateKeyMap2( MKC_Left, falseblnr );

	if ( inputKeysDown & KEY_A ) Keyboard_UpdateKeyMap2( MKC_Right, trueblnr );
	if ( inputKeysUp & KEY_A ) Keyboard_UpdateKeyMap2( MKC_Right, falseblnr );

	if ( inputKeysDown & KEY_X ) Keyboard_UpdateKeyMap2( MKC_Up, trueblnr );
	if ( inputKeysUp & KEY_X ) Keyboard_UpdateKeyMap2( MKC_Up, falseblnr );

	if ( inputKeysDown & KEY_B ) Keyboard_UpdateKeyMap2( MKC_Down, trueblnr );
	if ( inputKeysUp & KEY_B ) Keyboard_UpdateKeyMap2( MKC_Down, falseblnr );
}

LOCALPROC handleSpecificBinding( int bindingKey, int dsKey ) {
	if ( bindingKey == MKC_None )
		return;

	if ( bindingKey == MKC_Mouse ) {
		if ( inputKeysDown & dsKey ) MyMouseButtonSet( trueblnr );
		if ( inputKeysUp & dsKey ) MyMouseButtonSet( falseblnr );
	} else {
		if ( inputKeysDown & dsKey ) Keyboard_UpdateKeyMap2( bindingKey, trueblnr );
		if ( inputKeysUp & dsKey ) Keyboard_UpdateKeyMap2( bindingKey, falseblnr );
	}
}

LOCALPROC inputHandleBindings( void ) {
	handleSpecificBinding( inputBindingUp, KEY_UP );
	handleSpecificBinding( inputBindingDown, KEY_DOWN );
	handleSpecificBinding( inputBindingLeft, KEY_LEFT );
	handleSpecificBinding( inputBindingRight, KEY_RIGHT );

	handleSpecificBinding( inputBindingA, KEY_A );
	handleSpecificBinding( inputBindingB, KEY_B );
	handleSpecificBinding( inputBindingX, KEY_X );
	handleSpecificBinding( inputBindingY, KEY_Y );

	handleSpecificBinding( inputBindingL, KEY_L );
	handleSpecificBinding( inputBindingR, KEY_R );
}

LOCALPROC CheckInputState( void ) {
	static int lastMouseX = 0;
	static int lastMouseY = 0;
	int scrollX = 0;
	int scrollY = 0;

	scanKeys( );

	inputKeysDown = keysDown( );
	inputKeysHeld = keysHeld( );
	inputKeysUp = keysUp( );

	if ( inputKeysDown || inputKeysHeld || inputKeysUp ) {
		if ( ( inputKeysDown | inputKeysUp | inputKeysHeld ) & KEY_TOUCH )
			inputTouchUpdate( &inputTouchPos );

		switch ( inputMouseMode ) {
			case UI_SEL_MOUSE_MODE_DPAD:
				inputMouseMove_DPAD( );
				break;
			case UI_SEL_MOUSE_MODE_ABXY:
				inputMouseMove_ABXY( );
				break;
			case UI_SEL_MOUSE_MODE_SCALED:
				inputMouseMove_Scaled( );
				break;
			case UI_SEL_MOUSE_MODE_TRACKPAD: 
				inputMouseMove_Trackpad( );
				break;
			default:
				break;
		};

		switch ( inputArrowMapping ) {
			case UI_SEL_ARROWK_DPAD:
				inputArrowMove_DPAD( );
				break;
			case UI_SEL_ARROWK_ABXY:
				inputArrowMove_ABXY( );
				break;
			default: break;
		};

		inputHandleBindings( );
	}

	if ( ( CurMouseH != lastMouseX ) || ( CurMouseV != lastMouseY ) ) {
		scrollX = CurMouseH - ( SCREEN_WIDTH / 2 );
		scrollY = CurMouseV - ( SCREEN_HEIGHT / 2 );

		scrollX = ( scrollX < 0 ) ? 0 : scrollX;
		scrollX = ( scrollX > ( vMacScreenWidth - SCREEN_WIDTH ) ) ? vMacScreenWidth - SCREEN_WIDTH : scrollX;

		scrollY = ( scrollY < 0 ) ? 0 : scrollY;
		scrollY = ( scrollY > ( vMacScreenHeight - SCREEN_HEIGHT ) ) ? vMacScreenHeight - SCREEN_HEIGHT : scrollY;

		videoScrollWord = ( scrollX & 0xFFFF ) | ( ( scrollY & 0xFFFF ) << 16 );
		renderNeedsRefresh = 1;
	}

	if ( inputKeysUp & KEY_START ) {
		if ( videoMacMsgBGOn ) {
			videoMacMsgBGOn = 0;

			bgHide( videoMacMsgBG );
			MacMsgDisplayOff( );
		}
	}

	if ( inputKeysUp & KEY_SELECT ) {
		videoSwapScreens( );
	}

	lastMouseX = CurMouseH;
	lastMouseY = CurMouseV;
}

/* --- keyboard input --- */

LOCALPROC DisableKeyRepeat(void)
{
	/*
		OSGLUxxx common:
		If possible and useful, disable keyboard autorepeat.
	*/
}

LOCALPROC RestoreKeyRepeat(void)
{
	/*
		OSGLUxxx common:
		Undo any effects of DisableKeyRepeat.
	*/
}

LOCALPROC ReconnectKeyCodes3(void)
{
}

LOCALPROC DisconnectKeyCodes3(void)
{
	DisconnectKeyCodes2();
	MyMouseButtonSet(falseblnr);
}

/* --- time, date, location --- */

#define dbglog_TimeStuff (0 && dbglog_HAVE)

LOCALVAR ui5b TrueEmulatedTime = 0;
	/*
		OSGLUxxx common:
		The amount of time the program has
		been running, measured in Macintosh
		"ticks". There are 60.14742 ticks per
		second.

		(time when the emulation is
		stopped for more than a few ticks
		should not be counted.)
	*/

#define HaveWorkingTime 1

#define MyInvTimeDivPow 16
#define MyInvTimeDiv (1 << MyInvTimeDivPow)
#define MyInvTimeDivMask (MyInvTimeDiv - 1)
#define MyInvTimeStep 1089590 /* 1000 / 60.14742 * MyInvTimeDiv */

LOCALVAR uint32_t LastTime;

LOCALVAR uint32_t NextIntTime;
LOCALVAR ui5b NextFracTime;

LOCALPROC IncrNextTime(void)
{
	NextFracTime += MyInvTimeStep;
	NextIntTime += (NextFracTime >> MyInvTimeDivPow);
	NextFracTime &= MyInvTimeDivMask;
}

LOCALPROC InitNextTime(void)
{
	NextIntTime = LastTime;
	NextFracTime = 0;
	IncrNextTime();
}

LOCALVAR ui5b NewMacDateInSeconds;

LOCALFUNC blnr UpdateTrueEmulatedTime(void)
{
	/*
		OSGLUxxx common:
		Update TrueEmulatedTime. Needs to convert between how the host
		operating system measures time and Macintosh ticks.
	*/

	uint32_t LatestTime;
	si5b TimeDiff;

	LatestTime = systemGetTicks( );

	if (LatestTime != LastTime) {

		NewMacDateInSeconds = LatestTime / 1000;
			/* no date and time api in SDL */

		LastTime = LatestTime;
		TimeDiff = (LatestTime - NextIntTime);
			/* this should work even when time wraps */
		if (TimeDiff >= 0) {
			if (TimeDiff > 256) {
				/* emulation interrupted, forget it */
				++TrueEmulatedTime;
				InitNextTime();

#if dbglog_TimeStuff
				dbglog_writelnNum("emulation interrupted",
					TrueEmulatedTime);
#endif
			} else {
				do {
					++TrueEmulatedTime;
					IncrNextTime();
					TimeDiff = (LatestTime - NextIntTime);
				} while (TimeDiff >= 0);
			}
			return trueblnr;
		} else {
			if (TimeDiff < -256) {
#if dbglog_TimeStuff
				dbglog_writeln("clock set back");
#endif
				/* clock goofed if ever get here, reset */
				InitNextTime();
			}
		}
	}

	return falseblnr;
}


LOCALFUNC blnr CheckDateTime(void)
{
	/*
		OSGLUxxx common:
		Update CurMacDateInSeconds, the number
		of seconds since midnight January 1, 1904.

		return true if CurMacDateInSeconds is
		different than it was on the last
		call to CheckDateTime.
	*/

	if (CurMacDateInSeconds != NewMacDateInSeconds) {
		CurMacDateInSeconds = NewMacDateInSeconds;
		return trueblnr;
	} else {
		return falseblnr;
	}
}

LOCALPROC StartUpTimeAdjust(void)
{
	/*
		OSGLUxxx common:
		prepare to call UpdateTrueEmulatedTime.

		will be called again when haven't been
		regularly calling UpdateTrueEmulatedTime,
		(such as the emulation has been stopped).
	*/


	LastTime = systemGetTicks( );
	InitNextTime();
}

LOCALFUNC blnr InitLocationDat(void)
{
#if dbglog_OSGInit
	dbglog_writeln("enter InitLocationDat");
#endif

	LastTime = systemGetTicks( );
	InitNextTime();
	NewMacDateInSeconds = LastTime / 1000;
	CurMacDateInSeconds = NewMacDateInSeconds;

	return trueblnr;
}

/* --- sound --- */

#if MySoundEnabled

#define SOUND_SAMPLERATE 22255 /* = round(7833600 * 2 / 704) */

#define kLn2SoundBuffers 4 /* kSoundBuffers must be a power of two */
#define kSoundBuffers (1 << kLn2SoundBuffers)
#define kSoundBuffMask (kSoundBuffers - 1)

#define DesiredMinFilledSoundBuffs 3
	/*
		if too big then sound lags behind emulation.
		if too small then sound will have pauses.
	*/

#define kLnOneBuffLen 8
#define kLnAllBuffLen (kLn2SoundBuffers + kLnOneBuffLen)
#define kOneBuffLen (1UL << kLnOneBuffLen)
#define kAllBuffLen (1UL << kLnAllBuffLen)
#define kLnOneBuffSz (kLnOneBuffLen + kLn2SoundSampSz - 3)
#define kLnAllBuffSz (kLnAllBuffLen + kLn2SoundSampSz - 3)
#define kOneBuffSz (1UL << kLnOneBuffSz)
#define kAllBuffSz (1UL << kLnAllBuffSz)
#define kOneBuffMask (kOneBuffLen - 1)
#define kAllBuffMask (kAllBuffLen - 1)
#define dbhBufferSize (kAllBuffSz + kOneBuffSz)

#define dbglog_SoundStuff (0 && dbglog_HAVE)
#define dbglog_SoundBuffStats (0 && dbglog_HAVE)

LOCALVAR tpSoundSamp TheSoundBuffer = nullpr;
volatile static ui4b ThePlayOffset;
volatile static ui4b TheFillOffset;
volatile static ui4b MinFilledSoundBuffs;
#if dbglog_SoundBuffStats
volatile LOCALVAR ui4b MaxFilledSoundBuffs;
#endif
volatile LOCALVAR ui4b TheWriteOffset;

LOCALPROC MySound_Init0(void)
{
	ThePlayOffset = 0;
	TheFillOffset = 0;
	TheWriteOffset = 0;
}

LOCALPROC MySound_Start0(void)
{
	/* Reset variables */
	MinFilledSoundBuffs = kSoundBuffers + 1;
#if dbglog_SoundBuffStats
	MaxFilledSoundBuffs = 0;
#endif
}

GLOBALOSGLUFUNC tpSoundSamp MySound_BeginWrite(ui4r n, ui4r *actL)
{
	ui4b ToFillLen = kAllBuffLen - (TheWriteOffset - ThePlayOffset);
	ui4b WriteBuffContig =
		kOneBuffLen - (TheWriteOffset & kOneBuffMask);

	if (WriteBuffContig < n) {
		n = WriteBuffContig;
	}
	if (ToFillLen < n) {
		/* overwrite previous buffer */
#if dbglog_SoundStuff
		dbglog_writeln("sound buffer over flow");
#endif
		TheWriteOffset -= kOneBuffLen;
	}

	*actL = n;
	return TheSoundBuffer + (TheWriteOffset & kAllBuffMask);
}

#if 4 == kLn2SoundSampSz
LOCALPROC ConvertSoundBlockToNative(tpSoundSamp p)
{
	int i;

	for (i = kOneBuffLen; --i >= 0; ) {
		*p++ -= 0x8000;
	}
}
#else
#if 0
#define ConvertSoundBlockToNative(p)
#else
LOCALPROC ConvertSoundBlockToNative( tpSoundSamp Ptr ) {
	int i = 0;

	for ( i = 0; i < kOneBuffLen; i++ ) {
		*Ptr++-= 0x80;
	}
}
#endif
#endif

LOCALPROC MySound_WroteABlock(void)
{
#if (4 == kLn2SoundSampSz || 1)
	ui4b PrevWriteOffset = TheWriteOffset - kOneBuffLen;
	tpSoundSamp p = TheSoundBuffer + (PrevWriteOffset & kAllBuffMask);
#endif

#if dbglog_SoundStuff
	dbglog_writeln("enter MySound_WroteABlock");
#endif

	ConvertSoundBlockToNative( ( tpSoundSamp ) p );

	TheFillOffset = TheWriteOffset;

#if dbglog_SoundBuffStats
	{
		ui4b ToPlayLen = TheFillOffset
			- ThePlayOffset;
		ui4b ToPlayBuffs = ToPlayLen >> kLnOneBuffLen;

		if (ToPlayBuffs > MaxFilledSoundBuffs) {
			MaxFilledSoundBuffs = ToPlayBuffs;
		}
	}
#endif
}

LOCALFUNC blnr MySound_EndWrite0(ui4r actL)
{
	blnr v;

	TheWriteOffset += actL;

	if (0 != (TheWriteOffset & kOneBuffMask)) {
		v = falseblnr;
	} else {
		/* just finished a block */

		MySound_WroteABlock();

		v = trueblnr;
	}

	return v;
}

LOCALPROC MySound_SecondNotify0(void)
{
	if (MinFilledSoundBuffs <= kSoundBuffers) {
		if (MinFilledSoundBuffs > DesiredMinFilledSoundBuffs) {
#if dbglog_SoundStuff
			dbglog_writeln("MinFilledSoundBuffs too high");
#endif
			IncrNextTime();
		} else if (MinFilledSoundBuffs < DesiredMinFilledSoundBuffs) {
#if dbglog_SoundStuff
			dbglog_writeln("MinFilledSoundBuffs too low");
#endif
			++TrueEmulatedTime;
		}
#if dbglog_SoundBuffStats
		dbglog_writelnNum("MinFilledSoundBuffs",
			MinFilledSoundBuffs);
		dbglog_writelnNum("MaxFilledSoundBuffs",
			MaxFilledSoundBuffs);
		MaxFilledSoundBuffs = 0;
#endif
		MinFilledSoundBuffs = kSoundBuffers + 1;
	}
}

typedef ui4r trSoundTemp;

#define kCenterTempSound 0x8000

#define AudioStepVal 0x0040

#if 3 == kLn2SoundSampSz
#define ConvertTempSoundSampleFromNative(v) ((v) << 8)
#elif 4 == kLn2SoundSampSz
#define ConvertTempSoundSampleFromNative(v) ((v) + kCenterSound)
#else
#error "unsupported kLn2SoundSampSz"
#endif

#if 3 == kLn2SoundSampSz
#define ConvertTempSoundSampleToNative(v) ((v) >> 8)
#elif 4 == kLn2SoundSampSz
#define ConvertTempSoundSampleToNative(v) ((v) - kCenterSound)
#else
#error "unsupported kLn2SoundSampSz"
#endif

LOCALPROC SoundRampTo(trSoundTemp *last_val, trSoundTemp dst_val,
	tpSoundSamp *stream, int *len)
{
	trSoundTemp diff;
	tpSoundSamp p = *stream;
	int n = *len;
	trSoundTemp v1 = *last_val;

	while ((v1 != dst_val) && (0 != n)) {
		if (v1 > dst_val) {
			diff = v1 - dst_val;
			if (diff > AudioStepVal) {
				v1 -= AudioStepVal;
			} else {
				v1 = dst_val;
			}
		} else {
			diff = dst_val - v1;
			if (diff > AudioStepVal) {
				v1 += AudioStepVal;
			} else {
				v1 = dst_val;
			}
		}

		--n;
		*p++ = ConvertTempSoundSampleToNative(v1);
	}

	*stream = p;
	*len = n;
	*last_val = v1;
}

struct MySoundR {
	tpSoundSamp fTheSoundBuffer;
	volatile ui4b (*fPlayOffset);
	volatile ui4b (*fFillOffset);
	volatile ui4b (*fMinFilledSoundBuffs);

	volatile trSoundTemp lastv;

	blnr wantplaying;
	blnr HaveStartedPlaying;
};
typedef struct MySoundR MySoundR;

static void my_audio_callback(void *udata, uint8_t *stream, int len)
{
	ui4b ToPlayLen;
	ui4b FilledSoundBuffs;
	int i;
	MySoundR *datp = (MySoundR *)udata;
	tpSoundSamp CurSoundBuffer = datp->fTheSoundBuffer;
	ui4b CurPlayOffset = *datp->fPlayOffset;
	trSoundTemp v0 = datp->lastv;
	trSoundTemp v1 = v0;
	tpSoundSamp dst = (tpSoundSamp)stream;

#if kLn2SoundSampSz > 3
	len >>= (kLn2SoundSampSz - 3);
#endif

#if dbglog_SoundStuff
	dbglog_writeln("Enter my_audio_callback");
	dbglog_writelnNum("len", len);
#endif

label_retry:
	ToPlayLen = *datp->fFillOffset - CurPlayOffset;
	FilledSoundBuffs = ToPlayLen >> kLnOneBuffLen;

	if (! datp->wantplaying) {
#if dbglog_SoundStuff
		dbglog_writeln("playing end transistion");
#endif

		SoundRampTo(&v1, kCenterTempSound, &dst, &len);

		ToPlayLen = 0;
	} else if (! datp->HaveStartedPlaying) {
#if dbglog_SoundStuff
		dbglog_writeln("playing start block");
#endif

		if ((ToPlayLen >> kLnOneBuffLen) < 8) {
			ToPlayLen = 0;
		} else {
			tpSoundSamp p = datp->fTheSoundBuffer
				+ (CurPlayOffset & kAllBuffMask);
			trSoundTemp v2 = ConvertTempSoundSampleFromNative(*p);

#if dbglog_SoundStuff
			dbglog_writeln("have enough samples to start");
#endif

			SoundRampTo(&v1, v2, &dst, &len);

			if (v1 == v2) {
#if dbglog_SoundStuff
				dbglog_writeln("finished start transition");
#endif

				datp->HaveStartedPlaying = trueblnr;
			}
		}
	}

	if (0 == len) {
		/* done */

		if (FilledSoundBuffs < *datp->fMinFilledSoundBuffs) {
			*datp->fMinFilledSoundBuffs = FilledSoundBuffs;
		}
	} else if (0 == ToPlayLen) {

#if dbglog_SoundStuff
		dbglog_writeln("under run");
#endif
		for (i = 0; i < len; ++i) {
			*dst++ = ConvertTempSoundSampleToNative(v1);
		}
		*datp->fMinFilledSoundBuffs = 0;
	} else {
		ui4b PlayBuffContig = kAllBuffLen
			- (CurPlayOffset & kAllBuffMask);
		tpSoundSamp p = CurSoundBuffer
			+ (CurPlayOffset & kAllBuffMask);

		if (ToPlayLen > PlayBuffContig) {
			ToPlayLen = PlayBuffContig;
		}
		if (ToPlayLen > len) {
			ToPlayLen = len;
		}

		for (i = 0; i < ToPlayLen; ++i) {
			*dst++ = *p++;
		}
		v1 = ConvertTempSoundSampleFromNative(p[-1]);

		CurPlayOffset += ToPlayLen;
		len -= ToPlayLen;

		*datp->fPlayOffset = CurPlayOffset;

		goto label_retry;
	}

	datp->lastv = v1;
}

volatile LOCALVAR MySoundR cur_audio;

#define SampleCount 512

LOCALPROC MySound_Stop(void)
{
#if dbglog_SoundStuff
	dbglog_writeln("enter MySound_Stop");
#endif

	if (cur_audio.wantplaying && HaveSoundOut) {
		ui4r retry_limit = 50; /* half of a second */

		cur_audio.wantplaying = falseblnr;

label_retry:
		if (kCenterTempSound == cur_audio.lastv) {
#if dbglog_SoundStuff
			dbglog_writeln("reached kCenterTempSound");
#endif

			/* done */
		} else if (0 == --retry_limit) {
#if dbglog_SoundStuff
			dbglog_writeln("retry limit reached");
#endif
			/* done */
		} else
		{
			/*
				give time back, particularly important
				if got here on a suspend event.
			*/

#if dbglog_SoundStuff
			dbglog_writeln("busy, so sleep");
#endif

			//(void) SDL_Delay(10);

			goto label_retry;
		}

		//SDL_PauseAudio(1);
		//ndspChnSetPaused( 0, true );
		#warning TARA: Pause streaming here
	}

#if dbglog_SoundStuff
	dbglog_writeln("leave MySound_Stop");
#endif
}

LOCALPROC MySound_Start(void)
{
	if ((! cur_audio.wantplaying) && HaveSoundOut) {
		MySound_Start0();
		cur_audio.lastv = kCenterTempSound;
		cur_audio.HaveStartedPlaying = falseblnr;
		cur_audio.wantplaying = trueblnr;
	}
}

LOCALPROC MySound_UnInit(void)
{
	mmStreamClose( );
}

static mm_word audioCallback( mm_word length, mm_addr dest, mm_stream_formats format ) {
	DC_FlushRange( TheSoundBuffer, dbhBufferSize );
	my_audio_callback( ( void* ) &cur_audio, dest, length );

	return length;
}

LOCALFUNC blnr MySound_Init(void)
{
	mm_ds_system mmDS = {
		.mod_count = 0,
		.samp_count = 0,
		.mem_bank = 0,
		.fifo_channel = FIFO_MAXMOD
	};
	mm_stream mmStream = {
		.sampling_rate = SOUND_SAMPLERATE,
		.buffer_length = SampleCount,
		.callback = audioCallback,
		.format = MM_STREAM_8BIT_MONO,
		.timer = MM_TIMER3,
		.manual = false
	};

	MySound_Init0();

	cur_audio.fTheSoundBuffer = TheSoundBuffer;
	cur_audio.fPlayOffset = &ThePlayOffset;
	cur_audio.fFillOffset = &TheFillOffset;
	cur_audio.fMinFilledSoundBuffs = &MinFilledSoundBuffs;
	cur_audio.wantplaying = falseblnr;

	HaveSoundOut = trueblnr;
	lv_obj_add_state( ui_uiSwitchSound, LV_STATE_CHECKED );

	assert( mmInit( &mmDS ) == true );
	mmStreamOpen( &mmStream );

	MySound_Start( );

	return trueblnr; /* keep going, even if no sound */
}

GLOBALOSGLUPROC MySound_EndWrite(ui4r actL)
{
	if (MySound_EndWrite0(actL)) {
	}
}

LOCALPROC MySound_SecondNotify(void)
{
	if (HaveSoundOut) {
		MySound_SecondNotify0();
	}
}

#endif

/* --- basic dialogs --- */

LOCALPROC CheckSavedMacMsg(void)
{
	/*
		OSGLUxxx common:
		This is currently only used in the
		rare case where there is a message
		still pending as the program quits.
	*/

	if (nullpr != SavedBriefMsg) {
		char briefMsg0[ClStrMaxLength + 1];
		char longMsg0[ClStrMaxLength + 1];

		NativeStrFromCStr(briefMsg0, SavedBriefMsg);
		NativeStrFromCStr(longMsg0, SavedLongMsg);

		consoleSelect( &videoMacMsgConsole );
		consoleClear( );

		videoWriteMessage( briefMsg0 );
		videoWriteMessage( "\n\n" );
		videoWriteMessage( longMsg0 );

		videoWriteMessage( "\n\n\nPress START to dismiss.\n" );
		videoWriteDebug( "" );

		bgShow( videoMacMsgBG );
		videoMacMsgBGOn = 1;

		SavedBriefMsg = nullpr;
	}
}

/* --- clipboard --- */

#if IncludeHostTextClipExchange
LOCALFUNC uimr MacRoman2UniCodeSize(ui3b *s, uimr L)
{
	uimr i;
	ui3r x;
	uimr n;
	uimr v = 0;

	for (i = 0; i < L; ++i) {
		x = *s++;
		if (x < 128) {
			n = 1;
		} else {
			switch (x) {
				case 0x80: n = 2; break;
					/* LATIN CAPITAL LETTER A WITH DIAERESIS */
				case 0x81: n = 2; break;
					/* LATIN CAPITAL LETTER A WITH RING ABOVE */
				case 0x82: n = 2; break;
					/* LATIN CAPITAL LETTER C WITH CEDILLA */
				case 0x83: n = 2; break;
					/* LATIN CAPITAL LETTER E WITH ACUTE */
				case 0x84: n = 2; break;
					/* LATIN CAPITAL LETTER N WITH TILDE */
				case 0x85: n = 2; break;
					/* LATIN CAPITAL LETTER O WITH DIAERESIS */
				case 0x86: n = 2; break;
					/* LATIN CAPITAL LETTER U WITH DIAERESIS */
				case 0x87: n = 2; break;
					/* LATIN SMALL LETTER A WITH ACUTE */
				case 0x88: n = 2; break;
					/* LATIN SMALL LETTER A WITH GRAVE */
				case 0x89: n = 2; break;
					/* LATIN SMALL LETTER A WITH CIRCUMFLEX */
				case 0x8A: n = 2; break;
					/* LATIN SMALL LETTER A WITH DIAERESIS */
				case 0x8B: n = 2; break;
					/* LATIN SMALL LETTER A WITH TILDE */
				case 0x8C: n = 2; break;
					/* LATIN SMALL LETTER A WITH RING ABOVE */
				case 0x8D: n = 2; break;
					/* LATIN SMALL LETTER C WITH CEDILLA */
				case 0x8E: n = 2; break;
					/* LATIN SMALL LETTER E WITH ACUTE */
				case 0x8F: n = 2; break;
					/* LATIN SMALL LETTER E WITH GRAVE */
				case 0x90: n = 2; break;
					/* LATIN SMALL LETTER E WITH CIRCUMFLEX */
				case 0x91: n = 2; break;
					/* LATIN SMALL LETTER E WITH DIAERESIS */
				case 0x92: n = 2; break;
					/* LATIN SMALL LETTER I WITH ACUTE */
				case 0x93: n = 2; break;
					/* LATIN SMALL LETTER I WITH GRAVE */
				case 0x94: n = 2; break;
					/* LATIN SMALL LETTER I WITH CIRCUMFLEX */
				case 0x95: n = 2; break;
					/* LATIN SMALL LETTER I WITH DIAERESIS */
				case 0x96: n = 2; break;
					/* LATIN SMALL LETTER N WITH TILDE */
				case 0x97: n = 2; break;
					/* LATIN SMALL LETTER O WITH ACUTE */
				case 0x98: n = 2; break;
					/* LATIN SMALL LETTER O WITH GRAVE */
				case 0x99: n = 2; break;
					/* LATIN SMALL LETTER O WITH CIRCUMFLEX */
				case 0x9A: n = 2; break;
					/* LATIN SMALL LETTER O WITH DIAERESIS */
				case 0x9B: n = 2; break;
					/* LATIN SMALL LETTER O WITH TILDE */
				case 0x9C: n = 2; break;
					/* LATIN SMALL LETTER U WITH ACUTE */
				case 0x9D: n = 2; break;
					/* LATIN SMALL LETTER U WITH GRAVE */
				case 0x9E: n = 2; break;
					/* LATIN SMALL LETTER U WITH CIRCUMFLEX */
				case 0x9F: n = 2; break;
					/* LATIN SMALL LETTER U WITH DIAERESIS */
				case 0xA0: n = 3; break;
					/* DAGGER */
				case 0xA1: n = 2; break;
					/* DEGREE SIGN */
				case 0xA2: n = 2; break;
					/* CENT SIGN */
				case 0xA3: n = 2; break;
					/* POUND SIGN */
				case 0xA4: n = 2; break;
					/* SECTION SIGN */
				case 0xA5: n = 3; break;
					/* BULLET */
				case 0xA6: n = 2; break;
					/* PILCROW SIGN */
				case 0xA7: n = 2; break;
					/* LATIN SMALL LETTER SHARP S */
				case 0xA8: n = 2; break;
					/* REGISTERED SIGN */
				case 0xA9: n = 2; break;
					/* COPYRIGHT SIGN */
				case 0xAA: n = 3; break;
					/* TRADE MARK SIGN */
				case 0xAB: n = 2; break;
					/* ACUTE ACCENT */
				case 0xAC: n = 2; break;
					/* DIAERESIS */
				case 0xAD: n = 3; break;
					/* NOT EQUAL TO */
				case 0xAE: n = 2; break;
					/* LATIN CAPITAL LETTER AE */
				case 0xAF: n = 2; break;
					/* LATIN CAPITAL LETTER O WITH STROKE */
				case 0xB0: n = 3; break;
					/* INFINITY */
				case 0xB1: n = 2; break;
					/* PLUS-MINUS SIGN */
				case 0xB2: n = 3; break;
					/* LESS-THAN OR EQUAL TO */
				case 0xB3: n = 3; break;
					/* GREATER-THAN OR EQUAL TO */
				case 0xB4: n = 2; break;
					/* YEN SIGN */
				case 0xB5: n = 2; break;
					/* MICRO SIGN */
				case 0xB6: n = 3; break;
					/* PARTIAL DIFFERENTIAL */
				case 0xB7: n = 3; break;
					/* N-ARY SUMMATION */
				case 0xB8: n = 3; break;
					/* N-ARY PRODUCT */
				case 0xB9: n = 2; break;
					/* GREEK SMALL LETTER PI */
				case 0xBA: n = 3; break;
					/* INTEGRAL */
				case 0xBB: n = 2; break;
					/* FEMININE ORDINAL INDICATOR */
				case 0xBC: n = 2; break;
					/* MASCULINE ORDINAL INDICATOR */
				case 0xBD: n = 2; break;
					/* GREEK CAPITAL LETTER OMEGA */
				case 0xBE: n = 2; break;
					/* LATIN SMALL LETTER AE */
				case 0xBF: n = 2; break;
					/* LATIN SMALL LETTER O WITH STROKE */
				case 0xC0: n = 2; break;
					/* INVERTED QUESTION MARK */
				case 0xC1: n = 2; break;
					/* INVERTED EXCLAMATION MARK */
				case 0xC2: n = 2; break;
					/* NOT SIGN */
				case 0xC3: n = 3; break;
					/* SQUARE ROOT */
				case 0xC4: n = 2; break;
					/* LATIN SMALL LETTER F WITH HOOK */
				case 0xC5: n = 3; break;
					/* ALMOST EQUAL TO */
				case 0xC6: n = 3; break;
					/* INCREMENT */
				case 0xC7: n = 2; break;
					/* LEFT-POINTING DOUBLE ANGLE QUOTATION MARK */
				case 0xC8: n = 2; break;
					/* RIGHT-POINTING DOUBLE ANGLE QUOTATION MARK */
				case 0xC9: n = 3; break;
					/* HORIZONTAL ELLIPSIS */
				case 0xCA: n = 2; break;
					/* NO-BREAK SPACE */
				case 0xCB: n = 2; break;
					/* LATIN CAPITAL LETTER A WITH GRAVE */
				case 0xCC: n = 2; break;
					/* LATIN CAPITAL LETTER A WITH TILDE */
				case 0xCD: n = 2; break;
					/* LATIN CAPITAL LETTER O WITH TILDE */
				case 0xCE: n = 2; break;
					/* LATIN CAPITAL LIGATURE OE */
				case 0xCF: n = 2; break;
					/* LATIN SMALL LIGATURE OE */
				case 0xD0: n = 3; break;
					/* EN DASH */
				case 0xD1: n = 3; break;
					/* EM DASH */
				case 0xD2: n = 3; break;
					/* LEFT DOUBLE QUOTATION MARK */
				case 0xD3: n = 3; break;
					/* RIGHT DOUBLE QUOTATION MARK */
				case 0xD4: n = 3; break;
					/* LEFT SINGLE QUOTATION MARK */
				case 0xD5: n = 3; break;
					/* RIGHT SINGLE QUOTATION MARK */
				case 0xD6: n = 2; break;
					/* DIVISION SIGN */
				case 0xD7: n = 3; break;
					/* LOZENGE */
				case 0xD8: n = 2; break;
					/* LATIN SMALL LETTER Y WITH DIAERESIS */
				case 0xD9: n = 2; break;
					/* LATIN CAPITAL LETTER Y WITH DIAERESIS */
				case 0xDA: n = 3; break;
					/* FRACTION SLASH */
				case 0xDB: n = 3; break;
					/* EURO SIGN */
				case 0xDC: n = 3; break;
					/* SINGLE LEFT-POINTING ANGLE QUOTATION MARK */
				case 0xDD: n = 3; break;
					/* SINGLE RIGHT-POINTING ANGLE QUOTATION MARK */
				case 0xDE: n = 3; break;
					/* LATIN SMALL LIGATURE FI */
				case 0xDF: n = 3; break;
					/* LATIN SMALL LIGATURE FL */
				case 0xE0: n = 3; break;
					/* DOUBLE DAGGER */
				case 0xE1: n = 2; break;
					/* MIDDLE DOT */
				case 0xE2: n = 3; break;
					/* SINGLE LOW-9 QUOTATION MARK */
				case 0xE3: n = 3; break;
					/* DOUBLE LOW-9 QUOTATION MARK */
				case 0xE4: n = 3; break;
					/* PER MILLE SIGN */
				case 0xE5: n = 2; break;
					/* LATIN CAPITAL LETTER A WITH CIRCUMFLEX */
				case 0xE6: n = 2; break;
					/* LATIN CAPITAL LETTER E WITH CIRCUMFLEX */
				case 0xE7: n = 2; break;
					/* LATIN CAPITAL LETTER A WITH ACUTE */
				case 0xE8: n = 2; break;
					/* LATIN CAPITAL LETTER E WITH DIAERESIS */
				case 0xE9: n = 2; break;
					/* LATIN CAPITAL LETTER E WITH GRAVE */
				case 0xEA: n = 2; break;
					/* LATIN CAPITAL LETTER I WITH ACUTE */
				case 0xEB: n = 2; break;
					/* LATIN CAPITAL LETTER I WITH CIRCUMFLEX */
				case 0xEC: n = 2; break;
					/* LATIN CAPITAL LETTER I WITH DIAERESIS */
				case 0xED: n = 2; break;
					/* LATIN CAPITAL LETTER I WITH GRAVE */
				case 0xEE: n = 2; break;
					/* LATIN CAPITAL LETTER O WITH ACUTE */
				case 0xEF: n = 2; break;
					/* LATIN CAPITAL LETTER O WITH CIRCUMFLEX */
				case 0xF0: n = 3; break;
					/* Apple logo */
				case 0xF1: n = 2; break;
					/* LATIN CAPITAL LETTER O WITH GRAVE */
				case 0xF2: n = 2; break;
					/* LATIN CAPITAL LETTER U WITH ACUTE */
				case 0xF3: n = 2; break;
					/* LATIN CAPITAL LETTER U WITH CIRCUMFLEX */
				case 0xF4: n = 2; break;
					/* LATIN CAPITAL LETTER U WITH GRAVE */
				case 0xF5: n = 2; break;
					/* LATIN SMALL LETTER DOTLESS I */
				case 0xF6: n = 2; break;
					/* MODIFIER LETTER CIRCUMFLEX ACCENT */
				case 0xF7: n = 2; break;
					/* SMALL TILDE */
				case 0xF8: n = 2; break;
					/* MACRON */
				case 0xF9: n = 2; break;
					/* BREVE */
				case 0xFA: n = 2; break;
					/* DOT ABOVE */
				case 0xFB: n = 2; break;
					/* RING ABOVE */
				case 0xFC: n = 2; break;
					/* CEDILLA */
				case 0xFD: n = 2; break;
					/* DOUBLE ACUTE ACCENT */
				case 0xFE: n = 2; break;
					/* OGONEK */
				case 0xFF: n = 2; break;
					/* CARON */
				default: n = 1; break;
					/* shouldn't get here */
			}
		}
		v += n;
	}

	return v;
}
#endif

#if IncludeHostTextClipExchange
LOCALPROC MacRoman2UniCodeData(ui3b *s, uimr L, char *t)
{
	uimr i;
	ui3r x;

	for (i = 0; i < L; ++i) {
		x = *s++;
		if (x < 128) {
			*t++ = x;
		} else {
			switch (x) {
				case 0x80: *t++ = 0xC3; *t++ = 0x84; break;
					/* LATIN CAPITAL LETTER A WITH DIAERESIS */
				case 0x81: *t++ = 0xC3; *t++ = 0x85; break;
					/* LATIN CAPITAL LETTER A WITH RING ABOVE */
				case 0x82: *t++ = 0xC3; *t++ = 0x87; break;
					/* LATIN CAPITAL LETTER C WITH CEDILLA */
				case 0x83: *t++ = 0xC3; *t++ = 0x89; break;
					/* LATIN CAPITAL LETTER E WITH ACUTE */
				case 0x84: *t++ = 0xC3; *t++ = 0x91; break;
					/* LATIN CAPITAL LETTER N WITH TILDE */
				case 0x85: *t++ = 0xC3; *t++ = 0x96; break;
					/* LATIN CAPITAL LETTER O WITH DIAERESIS */
				case 0x86: *t++ = 0xC3; *t++ = 0x9C; break;
					/* LATIN CAPITAL LETTER U WITH DIAERESIS */
				case 0x87: *t++ = 0xC3; *t++ = 0xA1; break;
					/* LATIN SMALL LETTER A WITH ACUTE */
				case 0x88: *t++ = 0xC3; *t++ = 0xA0; break;
					/* LATIN SMALL LETTER A WITH GRAVE */
				case 0x89: *t++ = 0xC3; *t++ = 0xA2; break;
					/* LATIN SMALL LETTER A WITH CIRCUMFLEX */
				case 0x8A: *t++ = 0xC3; *t++ = 0xA4; break;
					/* LATIN SMALL LETTER A WITH DIAERESIS */
				case 0x8B: *t++ = 0xC3; *t++ = 0xA3; break;
					/* LATIN SMALL LETTER A WITH TILDE */
				case 0x8C: *t++ = 0xC3; *t++ = 0xA5; break;
					/* LATIN SMALL LETTER A WITH RING ABOVE */
				case 0x8D: *t++ = 0xC3; *t++ = 0xA7; break;
					/* LATIN SMALL LETTER C WITH CEDILLA */
				case 0x8E: *t++ = 0xC3; *t++ = 0xA9; break;
					/* LATIN SMALL LETTER E WITH ACUTE */
				case 0x8F: *t++ = 0xC3; *t++ = 0xA8; break;
					/* LATIN SMALL LETTER E WITH GRAVE */
				case 0x90: *t++ = 0xC3; *t++ = 0xAA; break;
					/* LATIN SMALL LETTER E WITH CIRCUMFLEX */
				case 0x91: *t++ = 0xC3; *t++ = 0xAB; break;
					/* LATIN SMALL LETTER E WITH DIAERESIS */
				case 0x92: *t++ = 0xC3; *t++ = 0xAD; break;
					/* LATIN SMALL LETTER I WITH ACUTE */
				case 0x93: *t++ = 0xC3; *t++ = 0xAC; break;
					/* LATIN SMALL LETTER I WITH GRAVE */
				case 0x94: *t++ = 0xC3; *t++ = 0xAE; break;
					/* LATIN SMALL LETTER I WITH CIRCUMFLEX */
				case 0x95: *t++ = 0xC3; *t++ = 0xAF; break;
					/* LATIN SMALL LETTER I WITH DIAERESIS */
				case 0x96: *t++ = 0xC3; *t++ = 0xB1; break;
					/* LATIN SMALL LETTER N WITH TILDE */
				case 0x97: *t++ = 0xC3; *t++ = 0xB3; break;
					/* LATIN SMALL LETTER O WITH ACUTE */
				case 0x98: *t++ = 0xC3; *t++ = 0xB2; break;
					/* LATIN SMALL LETTER O WITH GRAVE */
				case 0x99: *t++ = 0xC3; *t++ = 0xB4; break;
					/* LATIN SMALL LETTER O WITH CIRCUMFLEX */
				case 0x9A: *t++ = 0xC3; *t++ = 0xB6; break;
					/* LATIN SMALL LETTER O WITH DIAERESIS */
				case 0x9B: *t++ = 0xC3; *t++ = 0xB5; break;
					/* LATIN SMALL LETTER O WITH TILDE */
				case 0x9C: *t++ = 0xC3; *t++ = 0xBA; break;
					/* LATIN SMALL LETTER U WITH ACUTE */
				case 0x9D: *t++ = 0xC3; *t++ = 0xB9; break;
					/* LATIN SMALL LETTER U WITH GRAVE */
				case 0x9E: *t++ = 0xC3; *t++ = 0xBB; break;
					/* LATIN SMALL LETTER U WITH CIRCUMFLEX */
				case 0x9F: *t++ = 0xC3; *t++ = 0xBC; break;
					/* LATIN SMALL LETTER U WITH DIAERESIS */
				case 0xA0: *t++ = 0xE2; *t++ = 0x80; *t++ = 0xA0; break;
					/* DAGGER */
				case 0xA1: *t++ = 0xC2; *t++ = 0xB0; break;
					/* DEGREE SIGN */
				case 0xA2: *t++ = 0xC2; *t++ = 0xA2; break;
					/* CENT SIGN */
				case 0xA3: *t++ = 0xC2; *t++ = 0xA3; break;
					/* POUND SIGN */
				case 0xA4: *t++ = 0xC2; *t++ = 0xA7; break;
					/* SECTION SIGN */
				case 0xA5: *t++ = 0xE2; *t++ = 0x80; *t++ = 0xA2; break;
					/* BULLET */
				case 0xA6: *t++ = 0xC2; *t++ = 0xB6; break;
					/* PILCROW SIGN */
				case 0xA7: *t++ = 0xC3; *t++ = 0x9F; break;
					/* LATIN SMALL LETTER SHARP S */
				case 0xA8: *t++ = 0xC2; *t++ = 0xAE; break;
					/* REGISTERED SIGN */
				case 0xA9: *t++ = 0xC2; *t++ = 0xA9; break;
					/* COPYRIGHT SIGN */
				case 0xAA: *t++ = 0xE2; *t++ = 0x84; *t++ = 0xA2; break;
					/* TRADE MARK SIGN */
				case 0xAB: *t++ = 0xC2; *t++ = 0xB4; break;
					/* ACUTE ACCENT */
				case 0xAC: *t++ = 0xC2; *t++ = 0xA8; break;
					/* DIAERESIS */
				case 0xAD: *t++ = 0xE2; *t++ = 0x89; *t++ = 0xA0; break;
					/* NOT EQUAL TO */
				case 0xAE: *t++ = 0xC3; *t++ = 0x86; break;
					/* LATIN CAPITAL LETTER AE */
				case 0xAF: *t++ = 0xC3; *t++ = 0x98; break;
					/* LATIN CAPITAL LETTER O WITH STROKE */
				case 0xB0: *t++ = 0xE2; *t++ = 0x88; *t++ = 0x9E; break;
					/* INFINITY */
				case 0xB1: *t++ = 0xC2; *t++ = 0xB1; break;
					/* PLUS-MINUS SIGN */
				case 0xB2: *t++ = 0xE2; *t++ = 0x89; *t++ = 0xA4; break;
					/* LESS-THAN OR EQUAL TO */
				case 0xB3: *t++ = 0xE2; *t++ = 0x89; *t++ = 0xA5; break;
					/* GREATER-THAN OR EQUAL TO */
				case 0xB4: *t++ = 0xC2; *t++ = 0xA5; break;
					/* YEN SIGN */
				case 0xB5: *t++ = 0xC2; *t++ = 0xB5; break;
					/* MICRO SIGN */
				case 0xB6: *t++ = 0xE2; *t++ = 0x88; *t++ = 0x82; break;
					/* PARTIAL DIFFERENTIAL */
				case 0xB7: *t++ = 0xE2; *t++ = 0x88; *t++ = 0x91; break;
					/* N-ARY SUMMATION */
				case 0xB8: *t++ = 0xE2; *t++ = 0x88; *t++ = 0x8F; break;
					/* N-ARY PRODUCT */
				case 0xB9: *t++ = 0xCF; *t++ = 0x80; break;
					/* GREEK SMALL LETTER PI */
				case 0xBA: *t++ = 0xE2; *t++ = 0x88; *t++ = 0xAB; break;
					/* INTEGRAL */
				case 0xBB: *t++ = 0xC2; *t++ = 0xAA; break;
					/* FEMININE ORDINAL INDICATOR */
				case 0xBC: *t++ = 0xC2; *t++ = 0xBA; break;
					/* MASCULINE ORDINAL INDICATOR */
				case 0xBD: *t++ = 0xCE; *t++ = 0xA9; break;
					/* GREEK CAPITAL LETTER OMEGA */
				case 0xBE: *t++ = 0xC3; *t++ = 0xA6; break;
					/* LATIN SMALL LETTER AE */
				case 0xBF: *t++ = 0xC3; *t++ = 0xB8; break;
					/* LATIN SMALL LETTER O WITH STROKE */
				case 0xC0: *t++ = 0xC2; *t++ = 0xBF; break;
					/* INVERTED QUESTION MARK */
				case 0xC1: *t++ = 0xC2; *t++ = 0xA1; break;
					/* INVERTED EXCLAMATION MARK */
				case 0xC2: *t++ = 0xC2; *t++ = 0xAC; break;
					/* NOT SIGN */
				case 0xC3: *t++ = 0xE2; *t++ = 0x88; *t++ = 0x9A; break;
					/* SQUARE ROOT */
				case 0xC4: *t++ = 0xC6; *t++ = 0x92; break;
					/* LATIN SMALL LETTER F WITH HOOK */
				case 0xC5: *t++ = 0xE2; *t++ = 0x89; *t++ = 0x88; break;
					/* ALMOST EQUAL TO */
				case 0xC6: *t++ = 0xE2; *t++ = 0x88; *t++ = 0x86; break;
					/* INCREMENT */
				case 0xC7: *t++ = 0xC2; *t++ = 0xAB; break;
					/* LEFT-POINTING DOUBLE ANGLE QUOTATION MARK */
				case 0xC8: *t++ = 0xC2; *t++ = 0xBB; break;
					/* RIGHT-POINTING DOUBLE ANGLE QUOTATION MARK */
				case 0xC9: *t++ = 0xE2; *t++ = 0x80; *t++ = 0xA6; break;
					/* HORIZONTAL ELLIPSIS */
				case 0xCA: *t++ = 0xC2; *t++ = 0xA0; break;
					/* NO-BREAK SPACE */
				case 0xCB: *t++ = 0xC3; *t++ = 0x80; break;
					/* LATIN CAPITAL LETTER A WITH GRAVE */
				case 0xCC: *t++ = 0xC3; *t++ = 0x83; break;
					/* LATIN CAPITAL LETTER A WITH TILDE */
				case 0xCD: *t++ = 0xC3; *t++ = 0x95; break;
					/* LATIN CAPITAL LETTER O WITH TILDE */
				case 0xCE: *t++ = 0xC5; *t++ = 0x92; break;
					/* LATIN CAPITAL LIGATURE OE */
				case 0xCF: *t++ = 0xC5; *t++ = 0x93; break;
					/* LATIN SMALL LIGATURE OE */
				case 0xD0: *t++ = 0xE2; *t++ = 0x80; *t++ = 0x93; break;
					/* EN DASH */
				case 0xD1: *t++ = 0xE2; *t++ = 0x80; *t++ = 0x94; break;
					/* EM DASH */
				case 0xD2: *t++ = 0xE2; *t++ = 0x80; *t++ = 0x9C; break;
					/* LEFT DOUBLE QUOTATION MARK */
				case 0xD3: *t++ = 0xE2; *t++ = 0x80; *t++ = 0x9D; break;
					/* RIGHT DOUBLE QUOTATION MARK */
				case 0xD4: *t++ = 0xE2; *t++ = 0x80; *t++ = 0x98; break;
					/* LEFT SINGLE QUOTATION MARK */
				case 0xD5: *t++ = 0xE2; *t++ = 0x80; *t++ = 0x99; break;
					/* RIGHT SINGLE QUOTATION MARK */
				case 0xD6: *t++ = 0xC3; *t++ = 0xB7; break;
					/* DIVISION SIGN */
				case 0xD7: *t++ = 0xE2; *t++ = 0x97; *t++ = 0x8A; break;
					/* LOZENGE */
				case 0xD8: *t++ = 0xC3; *t++ = 0xBF; break;
					/* LATIN SMALL LETTER Y WITH DIAERESIS */
				case 0xD9: *t++ = 0xC5; *t++ = 0xB8; break;
					/* LATIN CAPITAL LETTER Y WITH DIAERESIS */
				case 0xDA: *t++ = 0xE2; *t++ = 0x81; *t++ = 0x84; break;
					/* FRACTION SLASH */
				case 0xDB: *t++ = 0xE2; *t++ = 0x82; *t++ = 0xAC; break;
					/* EURO SIGN */
				case 0xDC: *t++ = 0xE2; *t++ = 0x80; *t++ = 0xB9; break;
					/* SINGLE LEFT-POINTING ANGLE QUOTATION MARK */
				case 0xDD: *t++ = 0xE2; *t++ = 0x80; *t++ = 0xBA; break;
					/* SINGLE RIGHT-POINTING ANGLE QUOTATION MARK */
				case 0xDE: *t++ = 0xEF; *t++ = 0xAC; *t++ = 0x81; break;
					/* LATIN SMALL LIGATURE FI */
				case 0xDF: *t++ = 0xEF; *t++ = 0xAC; *t++ = 0x82; break;
					/* LATIN SMALL LIGATURE FL */
				case 0xE0: *t++ = 0xE2; *t++ = 0x80; *t++ = 0xA1; break;
					/* DOUBLE DAGGER */
				case 0xE1: *t++ = 0xC2; *t++ = 0xB7; break;
					/* MIDDLE DOT */
				case 0xE2: *t++ = 0xE2; *t++ = 0x80; *t++ = 0x9A; break;
					/* SINGLE LOW-9 QUOTATION MARK */
				case 0xE3: *t++ = 0xE2; *t++ = 0x80; *t++ = 0x9E; break;
					/* DOUBLE LOW-9 QUOTATION MARK */
				case 0xE4: *t++ = 0xE2; *t++ = 0x80; *t++ = 0xB0; break;
					/* PER MILLE SIGN */
				case 0xE5: *t++ = 0xC3; *t++ = 0x82; break;
					/* LATIN CAPITAL LETTER A WITH CIRCUMFLEX */
				case 0xE6: *t++ = 0xC3; *t++ = 0x8A; break;
					/* LATIN CAPITAL LETTER E WITH CIRCUMFLEX */
				case 0xE7: *t++ = 0xC3; *t++ = 0x81; break;
					/* LATIN CAPITAL LETTER A WITH ACUTE */
				case 0xE8: *t++ = 0xC3; *t++ = 0x8B; break;
					/* LATIN CAPITAL LETTER E WITH DIAERESIS */
				case 0xE9: *t++ = 0xC3; *t++ = 0x88; break;
					/* LATIN CAPITAL LETTER E WITH GRAVE */
				case 0xEA: *t++ = 0xC3; *t++ = 0x8D; break;
					/* LATIN CAPITAL LETTER I WITH ACUTE */
				case 0xEB: *t++ = 0xC3; *t++ = 0x8E; break;
					/* LATIN CAPITAL LETTER I WITH CIRCUMFLEX */
				case 0xEC: *t++ = 0xC3; *t++ = 0x8F; break;
					/* LATIN CAPITAL LETTER I WITH DIAERESIS */
				case 0xED: *t++ = 0xC3; *t++ = 0x8C; break;
					/* LATIN CAPITAL LETTER I WITH GRAVE */
				case 0xEE: *t++ = 0xC3; *t++ = 0x93; break;
					/* LATIN CAPITAL LETTER O WITH ACUTE */
				case 0xEF: *t++ = 0xC3; *t++ = 0x94; break;
					/* LATIN CAPITAL LETTER O WITH CIRCUMFLEX */
				case 0xF0: *t++ = 0xEF; *t++ = 0xA3; *t++ = 0xBF; break;
					/* Apple logo */
				case 0xF1: *t++ = 0xC3; *t++ = 0x92; break;
					/* LATIN CAPITAL LETTER O WITH GRAVE */
				case 0xF2: *t++ = 0xC3; *t++ = 0x9A; break;
					/* LATIN CAPITAL LETTER U WITH ACUTE */
				case 0xF3: *t++ = 0xC3; *t++ = 0x9B; break;
					/* LATIN CAPITAL LETTER U WITH CIRCUMFLEX */
				case 0xF4: *t++ = 0xC3; *t++ = 0x99; break;
					/* LATIN CAPITAL LETTER U WITH GRAVE */
				case 0xF5: *t++ = 0xC4; *t++ = 0xB1; break;
					/* LATIN SMALL LETTER DOTLESS I */
				case 0xF6: *t++ = 0xCB; *t++ = 0x86; break;
					/* MODIFIER LETTER CIRCUMFLEX ACCENT */
				case 0xF7: *t++ = 0xCB; *t++ = 0x9C; break;
					/* SMALL TILDE */
				case 0xF8: *t++ = 0xC2; *t++ = 0xAF; break;
					/* MACRON */
				case 0xF9: *t++ = 0xCB; *t++ = 0x98; break;
					/* BREVE */
				case 0xFA: *t++ = 0xCB; *t++ = 0x99; break;
					/* DOT ABOVE */
				case 0xFB: *t++ = 0xCB; *t++ = 0x9A; break;
					/* RING ABOVE */
				case 0xFC: *t++ = 0xC2; *t++ = 0xB8; break;
					/* CEDILLA */
				case 0xFD: *t++ = 0xCB; *t++ = 0x9D; break;
					/* DOUBLE ACUTE ACCENT */
				case 0xFE: *t++ = 0xCB; *t++ = 0x9B; break;
					/* OGONEK */
				case 0xFF: *t++ = 0xCB; *t++ = 0x87; break;
					/* CARON */
				default: *t++ = '?'; break;
					/* shouldn't get here */
			}
		}
	}
}
#endif

#if IncludeHostTextClipExchange
GLOBALOSGLUFUNC tMacErr HTCEexport(tPbuf i)
{
	/*
		OSGLUxxx common:
		PBuf i is an array of Macintosh
		style characters. (using the
		MacRoman character set.)

		Should export this Buffer to the
		native clipboard, performing character
		set translation, and eof character translation
		as needed.

		return 0 if it succeeds, nonzero (a
		Macintosh style error code, but -1
		will do) on failure.
	*/
	tMacErr err;
	char *p;
	ui3p s = PbufDat[i];
	uimr L = PbufSize[i];
	uimr sz = MacRoman2UniCodeSize(s, L);

	if (NULL == (p = malloc(sz + 1))) {
		err = mnvm_miscErr;
	} else {
		MacRoman2UniCodeData(s, L, p);
		p[sz] = 0;

		// TARA:
		// TODO

		// if (0 != SDL_SetClipboardText(p)) {
		// 	err = mnvm_miscErr;
		// } else {
		// 	err = mnvm_noErr;
		// }

		free(p);
	}

	return err;
}
#endif

#if IncludeHostTextClipExchange
LOCALFUNC tMacErr UniCodeStrLength(char *s, uimr *r)
{
	tMacErr err;
	ui3r t;
	ui3r t2;
	char *p = s;
	uimr L = 0;

label_retry:
	if (0 == (t = *p++)) {
		err = mnvm_noErr;
		/* done */
	} else
	if (0 == (0x80 & t)) {
		/* One-byte code */
		L += 1;
		goto label_retry;
	} else
	if (0 == (0x40 & t)) {
		/* continuation code, error */
		err = mnvm_miscErr;
	} else
	if (0 == (t2 = *p++)) {
		err = mnvm_miscErr;
	} else
	if (0x80 != (0xC0 & t2)) {
		/* not a continuation code, error */
		err = mnvm_miscErr;
	} else
	if (0 == (0x20 & t)) {
		/* two bytes */
		L += 2;
		goto label_retry;
	} else
	if (0 == (t2 = *p++)) {
		err = mnvm_miscErr;
	} else
	if (0x80 != (0xC0 & t2)) {
		/* not a continuation code, error */
		err = mnvm_miscErr;
	} else
	if (0 == (0x10 & t)) {
		/* three bytes */
		L += 3;
		goto label_retry;
	} else
	if (0 == (t2 = *p++)) {
		err = mnvm_miscErr;
	} else
	if (0x80 != (0xC0 & t2)) {
		/* not a continuation code, error */
		err = mnvm_miscErr;
	} else
	if (0 == (0x08 & t)) {
		/* four bytes */
		L += 5;
		goto label_retry;
	} else
	{
		err = mnvm_miscErr;
		/* longer code not supported yet */
	}

	*r = L;
	return err;
}
#endif

#if IncludeHostTextClipExchange
LOCALFUNC ui3r UniCodePoint2MacRoman(ui5r x)
{
/*
	adapted from
		http://www.unicode.org/Public/MAPPINGS/VENDORS/APPLE/ROMAN.TXT
*/
	ui3r y;

	if (x < 128) {
		y = x;
	} else {
		switch (x) {
			case 0x00C4: y = 0x80; break;
				/* LATIN CAPITAL LETTER A WITH DIAERESIS */
			case 0x00C5: y = 0x81; break;
				/* LATIN CAPITAL LETTER A WITH RING ABOVE */
			case 0x00C7: y = 0x82; break;
				/* LATIN CAPITAL LETTER C WITH CEDILLA */
			case 0x00C9: y = 0x83; break;
				/* LATIN CAPITAL LETTER E WITH ACUTE */
			case 0x00D1: y = 0x84; break;
				/* LATIN CAPITAL LETTER N WITH TILDE */
			case 0x00D6: y = 0x85; break;
				/* LATIN CAPITAL LETTER O WITH DIAERESIS */
			case 0x00DC: y = 0x86; break;
				/* LATIN CAPITAL LETTER U WITH DIAERESIS */
			case 0x00E1: y = 0x87; break;
				/* LATIN SMALL LETTER A WITH ACUTE */
			case 0x00E0: y = 0x88; break;
				/* LATIN SMALL LETTER A WITH GRAVE */
			case 0x00E2: y = 0x89; break;
				/* LATIN SMALL LETTER A WITH CIRCUMFLEX */
			case 0x00E4: y = 0x8A; break;
				/* LATIN SMALL LETTER A WITH DIAERESIS */
			case 0x00E3: y = 0x8B; break;
				/* LATIN SMALL LETTER A WITH TILDE */
			case 0x00E5: y = 0x8C; break;
				/* LATIN SMALL LETTER A WITH RING ABOVE */
			case 0x00E7: y = 0x8D; break;
				/* LATIN SMALL LETTER C WITH CEDILLA */
			case 0x00E9: y = 0x8E; break;
				/* LATIN SMALL LETTER E WITH ACUTE */
			case 0x00E8: y = 0x8F; break;
				/* LATIN SMALL LETTER E WITH GRAVE */
			case 0x00EA: y = 0x90; break;
				/* LATIN SMALL LETTER E WITH CIRCUMFLEX */
			case 0x00EB: y = 0x91; break;
				/* LATIN SMALL LETTER E WITH DIAERESIS */
			case 0x00ED: y = 0x92; break;
				/* LATIN SMALL LETTER I WITH ACUTE */
			case 0x00EC: y = 0x93; break;
				/* LATIN SMALL LETTER I WITH GRAVE */
			case 0x00EE: y = 0x94; break;
				/* LATIN SMALL LETTER I WITH CIRCUMFLEX */
			case 0x00EF: y = 0x95; break;
				/* LATIN SMALL LETTER I WITH DIAERESIS */
			case 0x00F1: y = 0x96; break;
				/* LATIN SMALL LETTER N WITH TILDE */
			case 0x00F3: y = 0x97; break;
				/* LATIN SMALL LETTER O WITH ACUTE */
			case 0x00F2: y = 0x98; break;
				/* LATIN SMALL LETTER O WITH GRAVE */
			case 0x00F4: y = 0x99; break;
				/* LATIN SMALL LETTER O WITH CIRCUMFLEX */
			case 0x00F6: y = 0x9A; break;
				/* LATIN SMALL LETTER O WITH DIAERESIS */
			case 0x00F5: y = 0x9B; break;
				/* LATIN SMALL LETTER O WITH TILDE */
			case 0x00FA: y = 0x9C; break;
				/* LATIN SMALL LETTER U WITH ACUTE */
			case 0x00F9: y = 0x9D; break;
				/* LATIN SMALL LETTER U WITH GRAVE */
			case 0x00FB: y = 0x9E; break;
				/* LATIN SMALL LETTER U WITH CIRCUMFLEX */
			case 0x00FC: y = 0x9F; break;
				/* LATIN SMALL LETTER U WITH DIAERESIS */
			case 0x2020: y = 0xA0; break;
				/* DAGGER */
			case 0x00B0: y = 0xA1; break;
				/* DEGREE SIGN */
			case 0x00A2: y = 0xA2; break;
				/* CENT SIGN */
			case 0x00A3: y = 0xA3; break;
				/* POUND SIGN */
			case 0x00A7: y = 0xA4; break;
				/* SECTION SIGN */
			case 0x2022: y = 0xA5; break;
				/* BULLET */
			case 0x00B6: y = 0xA6; break;
				/* PILCROW SIGN */
			case 0x00DF: y = 0xA7; break;
				/* LATIN SMALL LETTER SHARP S */
			case 0x00AE: y = 0xA8; break;
				/* REGISTERED SIGN */
			case 0x00A9: y = 0xA9; break;
				/* COPYRIGHT SIGN */
			case 0x2122: y = 0xAA; break;
				/* TRADE MARK SIGN */
			case 0x00B4: y = 0xAB; break;
				/* ACUTE ACCENT */
			case 0x00A8: y = 0xAC; break;
				/* DIAERESIS */
			case 0x2260: y = 0xAD; break;
				/* NOT EQUAL TO */
			case 0x00C6: y = 0xAE; break;
				/* LATIN CAPITAL LETTER AE */
			case 0x00D8: y = 0xAF; break;
				/* LATIN CAPITAL LETTER O WITH STROKE */
			case 0x221E: y = 0xB0; break;
				/* INFINITY */
			case 0x00B1: y = 0xB1; break;
				/* PLUS-MINUS SIGN */
			case 0x2264: y = 0xB2; break;
				/* LESS-THAN OR EQUAL TO */
			case 0x2265: y = 0xB3; break;
				/* GREATER-THAN OR EQUAL TO */
			case 0x00A5: y = 0xB4; break;
				/* YEN SIGN */
			case 0x00B5: y = 0xB5; break;
				/* MICRO SIGN */
			case 0x2202: y = 0xB6; break;
				/* PARTIAL DIFFERENTIAL */
			case 0x2211: y = 0xB7; break;
				/* N-ARY SUMMATION */
			case 0x220F: y = 0xB8; break;
				/* N-ARY PRODUCT */
			case 0x03C0: y = 0xB9; break;
				/* GREEK SMALL LETTER PI */
			case 0x222B: y = 0xBA; break;
				/* INTEGRAL */
			case 0x00AA: y = 0xBB; break;
				/* FEMININE ORDINAL INDICATOR */
			case 0x00BA: y = 0xBC; break;
				/* MASCULINE ORDINAL INDICATOR */
			case 0x03A9: y = 0xBD; break;
				/* GREEK CAPITAL LETTER OMEGA */
			case 0x00E6: y = 0xBE; break;
				/* LATIN SMALL LETTER AE */
			case 0x00F8: y = 0xBF; break;
				/* LATIN SMALL LETTER O WITH STROKE */
			case 0x00BF: y = 0xC0; break;
				/* INVERTED QUESTION MARK */
			case 0x00A1: y = 0xC1; break;
				/* INVERTED EXCLAMATION MARK */
			case 0x00AC: y = 0xC2; break;
				/* NOT SIGN */
			case 0x221A: y = 0xC3; break;
				/* SQUARE ROOT */
			case 0x0192: y = 0xC4; break;
				/* LATIN SMALL LETTER F WITH HOOK */
			case 0x2248: y = 0xC5; break;
				/* ALMOST EQUAL TO */
			case 0x2206: y = 0xC6; break;
				/* INCREMENT */
			case 0x00AB: y = 0xC7; break;
				/* LEFT-POINTING DOUBLE ANGLE QUOTATION MARK */
			case 0x00BB: y = 0xC8; break;
				/* RIGHT-POINTING DOUBLE ANGLE QUOTATION MARK */
			case 0x2026: y = 0xC9; break;
				/* HORIZONTAL ELLIPSIS */
			case 0x00A0: y = 0xCA; break;
				/* NO-BREAK SPACE */
			case 0x00C0: y = 0xCB; break;
				/* LATIN CAPITAL LETTER A WITH GRAVE */
			case 0x00C3: y = 0xCC; break;
				/* LATIN CAPITAL LETTER A WITH TILDE */
			case 0x00D5: y = 0xCD; break;
				/* LATIN CAPITAL LETTER O WITH TILDE */
			case 0x0152: y = 0xCE; break;
				/* LATIN CAPITAL LIGATURE OE */
			case 0x0153: y = 0xCF; break;
				/* LATIN SMALL LIGATURE OE */
			case 0x2013: y = 0xD0; break;
				/* EN DASH */
			case 0x2014: y = 0xD1; break;
				/* EM DASH */
			case 0x201C: y = 0xD2; break;
				/* LEFT DOUBLE QUOTATION MARK */
			case 0x201D: y = 0xD3; break;
				/* RIGHT DOUBLE QUOTATION MARK */
			case 0x2018: y = 0xD4; break;
				/* LEFT SINGLE QUOTATION MARK */
			case 0x2019: y = 0xD5; break;
				/* RIGHT SINGLE QUOTATION MARK */
			case 0x00F7: y = 0xD6; break;
				/* DIVISION SIGN */
			case 0x25CA: y = 0xD7; break;
				/* LOZENGE */
			case 0x00FF: y = 0xD8; break;
				/* LATIN SMALL LETTER Y WITH DIAERESIS */
			case 0x0178: y = 0xD9; break;
				/* LATIN CAPITAL LETTER Y WITH DIAERESIS */
			case 0x2044: y = 0xDA; break;
				/* FRACTION SLASH */
			case 0x20AC: y = 0xDB; break;
				/* EURO SIGN */
			case 0x2039: y = 0xDC; break;
				/* SINGLE LEFT-POINTING ANGLE QUOTATION MARK */
			case 0x203A: y = 0xDD; break;
				/* SINGLE RIGHT-POINTING ANGLE QUOTATION MARK */
			case 0xFB01: y = 0xDE; break;
				/* LATIN SMALL LIGATURE FI */
			case 0xFB02: y = 0xDF; break;
				/* LATIN SMALL LIGATURE FL */
			case 0x2021: y = 0xE0; break;
				/* DOUBLE DAGGER */
			case 0x00B7: y = 0xE1; break;
				/* MIDDLE DOT */
			case 0x201A: y = 0xE2; break;
				/* SINGLE LOW-9 QUOTATION MARK */
			case 0x201E: y = 0xE3; break;
				/* DOUBLE LOW-9 QUOTATION MARK */
			case 0x2030: y = 0xE4; break;
				/* PER MILLE SIGN */
			case 0x00C2: y = 0xE5; break;
				/* LATIN CAPITAL LETTER A WITH CIRCUMFLEX */
			case 0x00CA: y = 0xE6; break;
				/* LATIN CAPITAL LETTER E WITH CIRCUMFLEX */
			case 0x00C1: y = 0xE7; break;
				/* LATIN CAPITAL LETTER A WITH ACUTE */
			case 0x00CB: y = 0xE8; break;
				/* LATIN CAPITAL LETTER E WITH DIAERESIS */
			case 0x00C8: y = 0xE9; break;
				/* LATIN CAPITAL LETTER E WITH GRAVE */
			case 0x00CD: y = 0xEA; break;
				/* LATIN CAPITAL LETTER I WITH ACUTE */
			case 0x00CE: y = 0xEB; break;
				/* LATIN CAPITAL LETTER I WITH CIRCUMFLEX */
			case 0x00CF: y = 0xEC; break;
				/* LATIN CAPITAL LETTER I WITH DIAERESIS */
			case 0x00CC: y = 0xED; break;
				/* LATIN CAPITAL LETTER I WITH GRAVE */
			case 0x00D3: y = 0xEE; break;
				/* LATIN CAPITAL LETTER O WITH ACUTE */
			case 0x00D4: y = 0xEF; break;
				/* LATIN CAPITAL LETTER O WITH CIRCUMFLEX */
			case 0xF8FF: y = 0xF0; break;
				/* Apple logo */
			case 0x00D2: y = 0xF1; break;
				/* LATIN CAPITAL LETTER O WITH GRAVE */
			case 0x00DA: y = 0xF2; break;
				/* LATIN CAPITAL LETTER U WITH ACUTE */
			case 0x00DB: y = 0xF3; break;
				/* LATIN CAPITAL LETTER U WITH CIRCUMFLEX */
			case 0x00D9: y = 0xF4; break;
				/* LATIN CAPITAL LETTER U WITH GRAVE */
			case 0x0131: y = 0xF5; break;
				/* LATIN SMALL LETTER DOTLESS I */
			case 0x02C6: y = 0xF6; break;
				/* MODIFIER LETTER CIRCUMFLEX ACCENT */
			case 0x02DC: y = 0xF7; break;
				/* SMALL TILDE */
			case 0x00AF: y = 0xF8; break;
				/* MACRON */
			case 0x02D8: y = 0xF9; break;
				/* BREVE */
			case 0x02D9: y = 0xFA; break;
				/* DOT ABOVE */
			case 0x02DA: y = 0xFB; break;
				/* RING ABOVE */
			case 0x00B8: y = 0xFC; break;
				/* CEDILLA */
			case 0x02DD: y = 0xFD; break;
				/* DOUBLE ACUTE ACCENT */
			case 0x02DB: y = 0xFE; break;
				/* OGONEK */
			case 0x02C7: y = 0xFF; break;
				/* CARON */
			default: y = '?'; break;
				/* unrecognized */
		}
	}

	return y;
}
#endif

#if IncludeHostTextClipExchange
LOCALPROC UniCodeStr2MacRoman(char *s, char *r)
{
	tMacErr err;
	ui3r t;
	ui3r t2;
	ui3r t3;
	ui3r t4;
	ui5r v;
	char *p = s;
	char *q = r;

label_retry:
	if (0 == (t = *p++)) {
		err = mnvm_noErr;
		/* done */
	} else
	if (0 == (0x80 & t)) {
		*q++ = t;
		goto label_retry;
	} else
	if (0 == (0x40 & t)) {
		/* continuation code, error */
		err = mnvm_miscErr;
	} else
	if (0 == (t2 = *p++)) {
		err = mnvm_miscErr;
	} else
	if (0x80 != (0xC0 & t2)) {
		/* not a continuation code, error */
		err = mnvm_miscErr;
	} else
	if (0 == (0x20 & t)) {
		/* two bytes */
		v = t & 0x1F;
		v = (v << 6) | (t2 & 0x3F);
		*q++ = UniCodePoint2MacRoman(v);
		goto label_retry;
	} else
	if (0 == (t3 = *p++)) {
		err = mnvm_miscErr;
	} else
	if (0x80 != (0xC0 & t3)) {
		/* not a continuation code, error */
		err = mnvm_miscErr;
	} else
	if (0 == (0x10 & t)) {
		/* three bytes */
		v = t & 0x0F;
		v = (v << 6) | (t3 & 0x3F);
		v = (v << 6) | (t2 & 0x3F);
		*q++ = UniCodePoint2MacRoman(v);
		goto label_retry;
	} else
	if (0 == (t4 = *p++)) {
		err = mnvm_miscErr;
	} else
	if (0x80 != (0xC0 & t4)) {
		/* not a continuation code, error */
		err = mnvm_miscErr;
	} else
	if (0 == (0x08 & t)) {
		/* four bytes */
		v = t & 0x07;
		v = (v << 6) | (t4 & 0x3F);
		v = (v << 6) | (t3 & 0x3F);
		v = (v << 6) | (t2 & 0x3F);
		*q++ = UniCodePoint2MacRoman(v);
		goto label_retry;
	} else
	{
		err = mnvm_miscErr;
		/* longer code not supported yet */
	}
}
#endif

#if IncludeHostTextClipExchange
GLOBALOSGLUFUNC tMacErr HTCEimport(tPbuf *r)
{
	/*
		OSGLUxxx common:
		Import the native clipboard as text,
		and convert it to Macintosh format,
		in a Pbuf.

		return 0 if it succeeds, nonzero (a
		Macintosh style error code, but -1
		will do) on failure.
	*/

	tMacErr err;
	uimr L;
	char *s = NULL;
	tPbuf t = NotAPbuf;

	// TARA:
	// TODO
	if (NULL == (s = NULL/*SDL_GetClipboardText()*/)) {
		err = mnvm_miscErr;
	} else
	if (mnvm_noErr != (err =
		UniCodeStrLength(s, &L)))
	{
		/* fail */
	} else
	if (mnvm_noErr != (err =
		PbufNew(L, &t)))
	{
		/* fail */
	} else
	{
		err = mnvm_noErr;

		UniCodeStr2MacRoman(s, PbufDat[t]);
		*r = t;
		t = NotAPbuf;
	}

	if (NotAPbuf != t) {
		PbufDispose(t);
	}

	return err;
}
#endif

/* --- event handling for main window --- */

#define UseMotionEvents 1

#if UseMotionEvents
LOCALVAR blnr CaughtMouse = falseblnr;
#endif

LOCALPROC HandleTheEvent( void ) {
}

/* --- main window creation and disposal --- */

LOCALVAR int my_argc;
LOCALVAR char **my_argv;

LOCALFUNC blnr Screen_Init(void)
{
#if dbglog_OSGInit
	dbglog_writeln("enter Screen_Init");
#endif

	InitKeyCodes();

	return trueblnr;
}

#if MayFullScreen
LOCALVAR blnr GrabMachine = falseblnr;
#endif

#if MayFullScreen
LOCALPROC GrabTheMachine(void)
{
}
#endif

#if MayFullScreen
LOCALPROC UngrabMachine(void)
{
}
#endif

LOCALFUNC blnr CreateMainWindow(void)
{
	return trueblnr;
}

LOCALPROC CloseMainWindow(void)
{
}

#if EnableRecreateW
LOCALFUNC blnr ReCreateMainWindow(void)
{
	ForceShowCursor(); /* hide/show cursor api is per window */

#if MayFullScreen
	if (GrabMachine) {
		GrabMachine = falseblnr;
		UngrabMachine();
	}
#endif

#if EnableMagnify
	UseMagnify = WantMagnify;
#endif
#if VarFullScreen
	UseFullScreen = WantFullScreen;
#endif

	(void) CreateMainWindow();

	return trueblnr;
}
#endif

LOCALPROC ZapWinStateVars(void)
{
}

#if VarFullScreen
LOCALPROC ToggleWantFullScreen(void)
{
	WantFullScreen = ! WantFullScreen;
}
#endif

/* --- SavedTasks --- */

LOCALPROC LeaveBackground(void)
{
	ReconnectKeyCodes3();
	DisableKeyRepeat();
}

LOCALPROC EnterBackground(void)
{
	RestoreKeyRepeat();
	DisconnectKeyCodes3();

	ForceShowCursor();
}

LOCALPROC LeaveSpeedStopped(void)
{
#if MySoundEnabled
	MySound_Start();
#endif

	StartUpTimeAdjust();
}

LOCALPROC EnterSpeedStopped(void)
{
#if MySoundEnabled
	MySound_Stop();
#endif
}

LOCALPROC CheckForSavedTasks(void)
{
	if (MyEvtQNeedRecover) {
		MyEvtQNeedRecover = falseblnr;

		/* attempt cleanup, MyEvtQNeedRecover may get set again */
		MyEvtQTryRecoverFromFull();
	}

	#if EnableFSMouseMotion && HaveWorkingWarp
	if (HaveMouseMotion) {
		MyMouseConstrain();
	}
#endif

	if (RequestMacOff) {
		RequestMacOff = falseblnr;
		if (AnyDiskInserted()) {
			MacMsgOverride(kStrQuitWarningTitle,
				kStrQuitWarningMessage);
		} else {
			ForceMacOff = trueblnr;
		}
	}

	if (ForceMacOff) {
		return;
	}

	if (gTrueBackgroundFlag != gBackgroundFlag) {
		gBackgroundFlag = gTrueBackgroundFlag;
		if (gTrueBackgroundFlag) {
			EnterBackground();
		} else {
			LeaveBackground();
		}
	}

	if (CurSpeedStopped != (SpeedStopped ||
		(gBackgroundFlag && ! RunInBackground
#if EnableAutoSlow && 0
			&& (QuietSubTicks >= 4092)
#endif
		)))
	{
		CurSpeedStopped = ! CurSpeedStopped;
		if (CurSpeedStopped) {
			EnterSpeedStopped();
		} else {
			LeaveSpeedStopped();
		}
	}

	if ((nullpr != SavedBriefMsg) & ! MacMsgDisplayed) {
		MacMsgDisplayOn();
	}

#if EnableRecreateW
	if (0
#if EnableMagnify
		|| (UseMagnify != WantMagnify)
#endif
#if VarFullScreen
		|| (UseFullScreen != WantFullScreen)
#endif
		)
	{
		(void) ReCreateMainWindow();
	}
#endif

#if MayFullScreen
	if (GrabMachine != (
#if VarFullScreen
		UseFullScreen &&
#endif
		! (gTrueBackgroundFlag || CurSpeedStopped)))
	{
		GrabMachine = ! GrabMachine;
		if (GrabMachine) {
			GrabTheMachine();
		} else {
			UngrabMachine();
		}
	}
#endif

#if IncludeSonyNew
	if (vSonyNewDiskWanted) {
#if IncludeSonyNameNew
		if (vSonyNewDiskName != NotAPbuf) {
			ui3p NewDiskNameDat;
			if (MacRomanTextToNativePtr(vSonyNewDiskName, trueblnr,
				&NewDiskNameDat))
			{
				MakeNewDisk(vSonyNewDiskSize, (char *)NewDiskNameDat);
				free(NewDiskNameDat);
			}
			PbufDispose(vSonyNewDiskName);
			vSonyNewDiskName = NotAPbuf;
		} else
#endif
		{
			MakeNewDiskAtDefault(vSonyNewDiskSize);
		}
		vSonyNewDiskWanted = falseblnr;
			/* must be done after may have gotten disk */
	}
#endif

	if (NeedWholeScreenDraw) {
		NeedWholeScreenDraw = falseblnr;
		ScreenChangedAll();
	}

#if NeedRequestIthDisk
	if (0 != RequestIthDisk) {
		Sony_InsertIth(RequestIthDisk);
		RequestIthDisk = 0;
	}
#endif

	if (HaveCursorHidden != (WantCursorHidden
		&& ! (gTrueBackgroundFlag || CurSpeedStopped)))
	{
		HaveCursorHidden = ! HaveCursorHidden;
	}
}

/* --- command line parsing --- */

LOCALFUNC blnr ScanCommandLine(void)
{
	char *pa;
	int i = 1;

#if dbglog_OSGInit
	dbglog_writeln("enter ScanCommandLine"); /*^*/
#endif

label_retry:
	if (i < my_argc) {
		pa = my_argv[i++];
		if ('-' == pa[0]) {
			if ((0 == strcmp(pa, "--rom"))
				|| (0 == strcmp(pa, "-r")))
			{
				if (i < my_argc) {
					rom_path = my_argv[i++];
					goto label_retry;
				}
			} else
			if (0 == strcmp(pa, "-n"))
			{
				if (i < my_argc) {
					n_arg = my_argv[i++];
					goto label_retry;
				}
			} else
			if (0 == strcmp(pa, "-d"))
			{
				if (i < my_argc) {
					d_arg = my_argv[i++];
					goto label_retry;
				}
			} else
			if (('p' == pa[1]) && ('s' == pa[2]) && ('n' == pa[3]))
			{
				/* seen in OS X. ignore */
				goto label_retry;
			} else
			{
				MacMsg(kStrBadArgTitle, kStrBadArgMessage, falseblnr);
#if dbglog_HAVE
				dbglog_writeln("bad command line argument");
				dbglog_writeln(pa);
#endif
			}
		} else {
			(void) Sony_Insert1(pa, falseblnr);
			goto label_retry;
		}
	}

	return trueblnr;
}

/* --- main program flow --- */

LOCALPROC WaitForTheNextEvent(void)
{
}

LOCALPROC CheckForSystemEvents( void ) {
	static uint32_t nextLVGLTick = 0;
	KeyboardEvent* theEvent = NULL;
	uint32_t tickNow = 0;

	tickNow = systemGetTicks( );

	if ( tickNow >= nextLVGLTick && videoUIHasFocus( ) ) {
		lv_timer_handler( );
		nextLVGLTick = tickNow + 100;
	}

	if ( keyboardEventCount ) {
		theEvent = &keyboardEvents[ keyboardEventPos++ ];

		Keyboard_UpdateKeyMap2( theEvent->macKey, theEvent->down );

		if ( keyboardEventPos >= keyboardEventCount ) {
			keyboardEventPos = 0;
			keyboardEventCount = 0;
		}
	}
}

/*
	OSGLUxxx common:
	In general, attempt to emulate one Macintosh tick (1/60.14742
	seconds) for every tick of real time. When done emulating
	one tick, wait for one tick of real time to elapse, by
	calling WaitForNextTick.

	But, Mini vMac can run the emulation at greater than 1x speed, up to
	and including running as fast as possible, by emulating extra cycles
	at the end of the emulated tick. In this case, the extra emulation
	should continue only as long as the current real time tick is not
	over - until ExtraTimeNotOver returns false.
*/

GLOBALOSGLUFUNC blnr ExtraTimeNotOver(void)
{
	UpdateTrueEmulatedTime();

	return TrueEmulatedTime == OnTrueTime;
}

GLOBALOSGLUPROC WaitForNextTick(void)
{
	uint32_t fbOffset = 0;

label_retry:
	CheckForSystemEvents();
	CheckForSavedTasks();
	CheckSavedMacMsg( );

	if (ForceMacOff) {
		return;
	}

	if (CurSpeedStopped) {
		DoneWithDrawingForTick();
		WaitForTheNextEvent();
		CheckInputState( );

		goto label_retry;
	}

#if ! HaveWorkingTime
	++TrueEmulatedTime;
#endif

	if (ExtraTimeNotOver()) {
		//swiWaitForIRQ( );
		goto label_retry;
	}

	if (CheckDateTime()) {
		//printf( "emlagtime = %d\n", EmLagTime );
#if MySoundEnabled
		MySound_SecondNotify();
#endif
#if EnableDemoMsg
		DemoModeSecondNotify();
#endif
	}

	if ((! gBackgroundFlag)
#if UseMotionEvents
		&& (! CaughtMouse)
#endif
		)
	{
		CheckInputState();
	}

	OnTrueTime = TrueEmulatedTime;

#if dbglog_TimeStuff
	dbglog_writelnNum("WaitForNextTick, OnTrueTime", OnTrueTime);
#endif

	if ( screencurrentbuff == NULL )
		return;

	if ( videoNeedsFlip )
		return;

	fbOffset = ( ( uint32_t ) glGetTexturePointer( videoFBTexture ) ) - ( ( uint32_t ) VRAM_A );

	DC_FlushRange( screencurrentbuff, vMacScreenNumBytes );

	if ( videoShowBankA == 1 ) {
		dmaCopyWords(
			3,
			screencurrentbuff,
			( ( uint8_t* ) VRAM_B ) + fbOffset,
			vMacScreenNumBytes
		);
	} else {
		dmaCopyWords(
			3,
			screencurrentbuff,
			( ( uint8_t* ) VRAM_A ) + fbOffset,
			vMacScreenNumBytes
		);
	}

	if ( renderNeedsRefresh ) {
		renderFunc( );
		renderNeedsRefresh = 0;
	}

	videoShowBankA = ! videoShowBankA;
	videoNeedsFlip = 1;
}

/* --- platform independent code can be thought of as going here --- */

#include "PROGMAIN.h"

LOCALPROC ZapOSGLUVars(void)
{
	/*
		OSGLUxxx common:
		Set initial values of variables for
		platform dependent code, where not
		done using c initializers. (such
		as for arrays.)
	*/

	InitDrives();
	ZapWinStateVars();
}

LOCALPROC ReserveAllocAll(void)
{
#if dbglog_HAVE
	dbglog_ReserveAlloc();
#endif
	ReserveAllocOneBlock(&ROM, kROM_Size, 5, falseblnr);

	ReserveAllocOneBlock(&screencomparebuff,
		vMacScreenNumBytes, 5, trueblnr);
#if UseControlKeys
	ReserveAllocOneBlock(&CntrlDisplayBuff,
		vMacScreenNumBytes, 5, falseblnr);
#endif

#if MySoundEnabled
	ReserveAllocOneBlock((ui3p *)&TheSoundBuffer,
		dbhBufferSize, 5, falseblnr);
#endif

	EmulationReserveAlloc();
}

LOCALFUNC blnr AllocMyMemory(void)
{
	uimr n;
	blnr IsOk = falseblnr;

#if UseEXTRAM
	if ( ! extramInit( ) ) {
		MacMsg("Missing EXTRAM", "Could not initialize RAM in slot-2", trueblnr );
		return falseblnr;
	}
#endif

	ReserveAllocOffset = 0;
	ReserveAllocBigBlock = nullpr;
	ReserveAllocAll();
	n = ReserveAllocOffset;
	ReserveAllocBigBlock = (ui3p)calloc(1, n);
	if (NULL == ReserveAllocBigBlock) {
		MacMsg(kStrOutOfMemTitle, kStrOutOfMemMessage, trueblnr);
	} else {
		ReserveAllocOffset = 0;
		ReserveAllocAll();
		if (n != ReserveAllocOffset) {
			/* oops, program error */
		} else {
			IsOk = trueblnr;
		}
	}

	return IsOk;
}

LOCALPROC UnallocMyMemory(void)
{
	if (nullpr != ReserveAllocBigBlock) {
		free((char *)ReserveAllocBigBlock);
	}
}

#if CanGetAppPath
LOCALFUNC blnr InitWhereAmI(void)
{
	return trueblnr; /* keep going regardless */
}
#endif

#if CanGetAppPath
LOCALPROC UninitWhereAmI(void)
{
}
#endif

LOCALFUNC blnr InitFS( void ) {
	int len = 0;

	// if ( nitroFSInit( NULL ) ) {
	// 	strncpy( app_parent, "nitro:/data/minivmac/", sizeof( app_parent ) - 1 );
	// 	strncpy( pref_dir, "nitro:/data/minivmac/", sizeof( pref_dir ) - 1 );

	// 	chdir( app_parent );
	// 	return trueblnr;
	// }
	
	if ( fatInitDefault( ) ) {
		len = snprintf( app_parent, sizeof( app_parent ) - 1, "%s/data/minivmac", fatGetDefaultDrive( ) );
		strncpy( pref_dir, app_parent, len );

		chdir( app_parent );
		return trueblnr;
	}

	MacMsg( "No filesystem", "Could not mount a filesystem.", trueblnr );

	return falseblnr;
}

LOCALFUNC blnr InitOSGLU(void)
{
	/*
		OSGLUxxx common:
		Run all the initializations needed for the program.
	*/

	videoInit( );
	systemSetupTimers( );

#if dbglog_HAVE
	if (dbglog_open())
#endif
	if ( InitFS( ) )
	if ( InitInsertDiskUI( ) )
	if (Screen_Init())
	if (AllocMyMemory())
#if CanGetAppPath
	if (InitWhereAmI())
#endif
	if (ScanCommandLine())
	if (CreateMainWindow())
	if (LoadMacRom())
	if (LoadInitialImages())
	if (InitLocationDat())
#if MySoundEnabled
	if (MySound_Init())
#endif
	if (WaitForRom())
	{
		wasInitOK = trueblnr;

		return trueblnr;
	}

	return falseblnr;
}

LOCALPROC UnInitOSGLU(void)
{
	/*
		OSGLUxxx common:
		Do all clean ups needed before the program quits.
	*/

	// if (MacMsgDisplayed) {
	// 	MacMsgDisplayOff();
	// }

	RestoreKeyRepeat();
#if MayFullScreen
	UngrabMachine();
#endif
#if MySoundEnabled
	MySound_Stop();
#endif
#if MySoundEnabled
	MySound_UnInit();
#endif
#if IncludePbufs
	UnInitPbufs();
#endif
	UnInitDrives();

	ForceShowCursor();

#if dbglog_HAVE
	dbglog_close();
#endif

#if CanGetAppPath
	UninitWhereAmI();
#endif
	UnallocMyMemory();

	CheckSavedMacMsg();

	CloseMainWindow();
}

int main(int argc, char **argv)
{
	my_argc = argc;
	my_argv = argv;

	ZapOSGLUVars();
	if (InitOSGLU()) {
		ProgramMain();
	}

	UnInitOSGLU();

	if ( videoMacMsgBGOn ) {
		do {
			swiWaitForVBlank( );
			CheckForSystemEvents( );
			CheckInputState( );
		} while ( ! ( inputKeysDown & KEY_START ) );
	}

	return 0;
}

#endif /* WantOSGLUSDL */
