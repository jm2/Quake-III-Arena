/* Shared support for the real-content equivalence harnesses (#253).
 *
 * tests/real_content_equivalence.py builds every harness twice from the same
 * source: once against the baseline tree (id's 1.32c code) and once against
 * the current one, with REAL_CONTENT_BASELINE set to 1 or 0. So everything
 * here has to compile against both trees' headers. A harness is run as
 *
 *     harness [--option value]... <data directory> <qpath>...
 *
 * and prints one canonical line per result, "<qpath> <key> <value>", which the
 * driver compares between the two builds. Keys hold no white space; a value
 * is the rest of the line. Rejecting an input is a result line, not a failure:
 * a harness exits non-zero only for a crash or a bug of its own.
 *
 * The stubs stand in for the engine's FS, hunk, zone and cvar code the same
 * way for both trees, and model what the engine does where a loader can tell:
 * the hunk rounds to 32 bytes and zeroes, the zone zeroes and puts ZONEID right
 * after the caller's rounded block, a file buffer has a NUL after its end.
 * A stub that hid a behavior difference would defeat the comparison. */
#ifndef REAL_CONTENT_HARNESS_H
#define REAL_CONTENT_HARNESS_H

#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef REAL_CONTENT_BASELINE
#error "real_content_equivalence.py sets REAL_CONTENT_BASELINE to 0 or 1"
#endif

/* not every harness uses every helper */
#define RC_FUNCTION static __attribute__((unused))

/* ---- hashing: FNV-1a 64 over explicit little-endian bytes, so a hash means
 * the same thing on every host and a golden could be kept later. */
typedef struct { uint64_t value; } rcHash_t;

RC_FUNCTION void RC_HashInit( rcHash_t *hash ) { hash->value = 14695981039346656037ULL; }
RC_FUNCTION void RC_HashBytes( rcHash_t *hash, const void *data, size_t size ) {
	const unsigned char *bytes = data;
	size_t i;
	for ( i = 0 ; i < size ; i++ ) {
		hash->value = ( hash->value ^ bytes[i] ) * 1099511628211ULL;
	}
}
RC_FUNCTION void RC_HashU32( rcHash_t *hash, uint32_t value ) {
	unsigned char bytes[4];
	bytes[0] = value; bytes[1] = value >> 8; bytes[2] = value >> 16; bytes[3] = value >> 24;
	RC_HashBytes( hash, bytes, 4 );
}
RC_FUNCTION void RC_HashInt( rcHash_t *hash, int value ) { RC_HashU32( hash, (uint32_t)value ); }
RC_FUNCTION void RC_HashFloat( rcHash_t *hash, float value ) {
	uint32_t bits;
	memcpy( &bits, &value, 4 );
	RC_HashU32( hash, bits );
}
RC_FUNCTION void RC_HashFloats( rcHash_t *hash, const float *values, int count ) {
	int i;
	for ( i = 0 ; i < count ; i++ ) RC_HashFloat( hash, values[i] );
}
RC_FUNCTION void RC_HashInts( rcHash_t *hash, const int *values, int count ) {
	int i;
	for ( i = 0 ; i < count ; i++ ) RC_HashInt( hash, values[i] );
}

/* ---- output */
static const char *rc_input;
static char rc_prefix[64];

RC_FUNCTION const char *RC_Key( const char *format, ... ) {
	static char keys[4][256];
	static int next;
	char *key = keys[next++ & 3];
	va_list args;
	size_t length = strlen( rc_prefix );
	memcpy( key, rc_prefix, length );
	va_start( args, format );
	vsnprintf( key + length, sizeof( keys[0] ) - length, format, args );
	va_end( args );
	return key;
}

RC_FUNCTION void RC_Print( const char *key, const char *format, ... ) {
	char value[1200], *p;
	va_list args;
	va_start( args, format );
	vsnprintf( value, sizeof( value ), format, args );
	va_end( args );
	for ( p = value ; *p ; p++ ) {
		if ( *p == '\n' || *p == '\r' ) *p = ' ';
	}
	printf( "%s %s %s\n", rc_input, key, value );
}

RC_FUNCTION void RC_PrintHash( const char *key, const rcHash_t *hash ) {
	RC_Print( key, "%016llx", (unsigned long long)hash->value );
}

RC_FUNCTION void RC_PrintBytes( const char *key, const void *data, size_t size ) {
	rcHash_t hash;
	RC_HashInit( &hash );
	RC_HashBytes( &hash, data, size );
	RC_Print( key, "%lu:%016llx", (unsigned long)size, (unsigned long long)hash.value );
}

/* ---- deterministic pseudo-random queries (xorshift64*), the same in both builds */
static uint64_t rc_random = 0x9e3779b97f4a7c15ULL;
RC_FUNCTION void RC_Seed( const char *text ) {
	rcHash_t hash;
	RC_HashInit( &hash );
	RC_HashBytes( &hash, text, strlen( text ) );
	rc_random = hash.value | 1;
}
RC_FUNCTION uint32_t RC_Random( void ) {
	rc_random ^= rc_random >> 12;
	rc_random ^= rc_random << 25;
	rc_random ^= rc_random >> 27;
	return (uint32_t)( ( rc_random * 2685821657736338717ULL ) >> 32 );
}
/* An exact float in [low, high], on a 1/8 unit lattice half the time so that
 * queries also land on axial planes and brush edges. */
RC_FUNCTION float RC_RandomFloat( float low, float high ) {
	float value = low + ( high - low ) * ( RC_Random() / 4294967296.0f );
	if ( RC_Random() & 1 ) value = (float)(int)( value * 8.0f ) / 8.0f;
	return value;
}

/* ---- console and errors: both builds print the same way, and the harness
 * reports what was printed */
static char rc_console[65536];
static int rc_consoleLength;
static jmp_buf *rc_errorJump;
static char rc_errorText[1024];
static int rc_errorLevel;

RC_FUNCTION void RC_ConsoleReset( void ) { rc_consoleLength = 0; rc_console[0] = 0; }
RC_FUNCTION void RC_ConsoleAppend( const char *text ) {
	size_t length = strlen( text );
	if ( length > sizeof( rc_console ) - 1 - rc_consoleLength ) {
		length = sizeof( rc_console ) - 1 - rc_consoleLength;
	}
	memcpy( rc_console + rc_consoleLength, text, length );
	rc_consoleLength += length;
	rc_console[rc_consoleLength] = 0;
}
RC_FUNCTION void RC_ConsoleVPrintf( const char *format, va_list args ) {
	char text[4096];
	vsnprintf( text, sizeof( text ), format, args );
	RC_ConsoleAppend( text );
}
/* One line per console line, numbered, so an extra or changed message shows. */
RC_FUNCTION void RC_PrintConsole( const char *name ) {
	char *line = rc_console, *end;
	int count = 0;
	while ( *line ) {
		end = strchr( line, '\n' );
		if ( end ) *end = 0;
		RC_Print( RC_Key( "%s.%03d", name, count++ ), "%s", line );
		if ( !end ) break;
		line = end + 1;
	}
	RC_Print( RC_Key( "%s.lines", name ), "%d", count );
	RC_ConsoleReset();
}

RC_FUNCTION void RC_VError( int level, const char *format, va_list args ) {
	vsnprintf( rc_errorText, sizeof( rc_errorText ), format, args );
	rc_errorLevel = level;
	if ( !rc_errorJump ) {
		fprintf( stderr, "%s: error outside a load: %s\n", rc_input ? rc_input : "harness", rc_errorText );
		exit( 3 );
	}
	longjmp( *rc_errorJump, 1 );
}

RC_FUNCTION void RC_Fatal( const char *message ) {
	fprintf( stderr, "%s: harness failure: %s\n", rc_input ? rc_input : "harness", message );
	exit( 3 );
}

/* ---- files: <data directory>/<qpath>, with a NUL after the end like the engine */
static const char *rc_dataDirectory;
static int rc_openFiles;

RC_FUNCTION int RC_ReadFile( const char *qpath, void **buffer ) {
	char path[2048];
	FILE *file;
	long length;
	unsigned char *data;

	if ( buffer ) *buffer = NULL;
	snprintf( path, sizeof( path ), "%s/%s", rc_dataDirectory, qpath );
	file = fopen( path, "rb" );
	if ( !file ) return -1;
	if ( fseek( file, 0, SEEK_END ) || ( length = ftell( file ) ) < 0 || fseek( file, 0, SEEK_SET ) ) RC_Fatal( "cannot size input" );
	if ( !buffer ) { fclose( file ); return (int)length; }
	data = malloc( length + 1 );
	if ( !data ) RC_Fatal( "out of memory reading input" );
	if ( length && fread( data, 1, length, file ) != (size_t)length ) RC_Fatal( "short read" );
	fclose( file );
	data[length] = 0;
	rc_openFiles++;
	*buffer = data;
	return (int)length;
}

RC_FUNCTION void RC_FreeFile( void *buffer ) {
	if ( !buffer ) RC_Fatal( "FS_FreeFile( NULL )" );
	rc_openFiles--;
	free( buffer );
}

/* ---- hunk: one arena, 32-byte rounding, zeroed, each allocation recorded */
#ifndef RC_HUNK_BYTES
#define RC_HUNK_BYTES ( 192 * 1024 * 1024 )
#endif
typedef struct { int offset, size; } rcHunkBlock_t;
static unsigned char *rc_hunk;
static int rc_hunkUsed;
static rcHunkBlock_t *rc_hunkBlocks;
static int rc_numHunkBlocks, rc_maxHunkBlocks;

RC_FUNCTION void RC_HunkReset( void ) {
	static unsigned char *arena;
	if ( !arena ) {
		/* 64-byte aligned, as the engine's cacheline-aligned hunk is */
		arena = malloc( RC_HUNK_BYTES + 64 );
		if ( !arena ) RC_Fatal( "no hunk arena" );
		rc_hunk = arena + ( 64 - ( (uintptr_t)arena & 63 ) );
	}
	rc_hunkUsed = 0;
	rc_numHunkBlocks = 0;
}

RC_FUNCTION void *RC_HunkAlloc( int size ) {
	int rounded;
	if ( size < 0 || size > 0x7fffffff - 31 ) RC_Fatal( "Hunk_Alloc size" );
	rounded = ( size + 31 ) & ~31;
	if ( rounded > RC_HUNK_BYTES - rc_hunkUsed ) {
		/* what the engine's Hunk_Alloc does when the hunk is full */
		static char text[64];
		snprintf( text, sizeof( text ), "Hunk_Alloc failed on %i", size );
		if ( !rc_errorJump ) RC_Fatal( text );
		strcpy( rc_errorText, text );
		rc_errorLevel = 1;
		longjmp( *rc_errorJump, 1 );
	}
	if ( !size ) return rc_hunk + rc_hunkUsed;	/* a marker, as the renderer's dataSize uses */
	if ( rc_numHunkBlocks == rc_maxHunkBlocks ) {
		rc_maxHunkBlocks = rc_maxHunkBlocks ? rc_maxHunkBlocks * 2 : 4096;
		rc_hunkBlocks = realloc( rc_hunkBlocks, rc_maxHunkBlocks * sizeof( *rc_hunkBlocks ) );
		if ( !rc_hunkBlocks ) RC_Fatal( "no hunk block table" );
	}
	rc_hunkBlocks[rc_numHunkBlocks].offset = rc_hunkUsed;
	rc_hunkBlocks[rc_numHunkBlocks].size = size;
	rc_numHunkBlocks++;
	memset( rc_hunk + rc_hunkUsed, 0, rounded );
	rc_hunkUsed += rounded;
	return rc_hunk + rc_hunkUsed - rounded;
}

/* The requested size of the hunk allocation that starts at pointer, or -1. */
RC_FUNCTION int RC_HunkBlockSize( const void *pointer ) {
	int low = 0, high = rc_numHunkBlocks - 1, offset;
	if ( (const unsigned char *)pointer < rc_hunk || (const unsigned char *)pointer >= rc_hunk + rc_hunkUsed ) return -1;
	offset = (int)( (const unsigned char *)pointer - rc_hunk );
	while ( low <= high ) {
		int middle = ( low + high ) / 2;
		if ( rc_hunkBlocks[middle].offset == offset ) return rc_hunkBlocks[middle].size;
		if ( rc_hunkBlocks[middle].offset < offset ) low = middle + 1;
		else high = middle - 1;
	}
	return -1;
}

/* ---- zone: zeroed, with the engine's ZONEID trash tester right after the
 * caller's block rounded to 4 bytes, where Z_Malloc puts it. Z_Free checks it
 * as the engine does, so a write past the end is caught. */
#define RC_ZONEID 0x1d4a11
static int rc_zoneBlocks;

/* The header keeps blocks aligned as memblock_t does. */
#define RC_ZONE_HEADER 16
RC_FUNCTION void *RC_ZoneAlloc( int size ) {
	int rounded, marker = RC_ZONEID;
	unsigned char *block;
	if ( size < 0 || size > 0x7ffffff0 ) RC_Fatal( "Z_Malloc size" );
	rounded = ( size + 3 ) & ~3;
	block = malloc( RC_ZONE_HEADER + rounded + 4 );
	if ( !block ) RC_Fatal( "Z_Malloc failed" );
	memcpy( block, &rounded, sizeof( int ) );
	memset( block + RC_ZONE_HEADER, 0, rounded );
	memcpy( block + RC_ZONE_HEADER + rounded, &marker, 4 );
	rc_zoneBlocks++;
	return block + RC_ZONE_HEADER;
}

RC_FUNCTION void RC_ZoneFree( void *pointer ) {
	unsigned char *block;
	int rounded, marker;
	if ( !pointer ) RC_Fatal( "Z_Free( NULL )" );
	block = (unsigned char *)pointer - RC_ZONE_HEADER;
	memcpy( &rounded, block, sizeof( int ) );
	memcpy( &marker, block + RC_ZONE_HEADER + rounded, 4 );
	if ( marker != RC_ZONEID ) RC_Fatal( "Z_Free: memory block wrote past end" );
	rc_zoneBlocks--;
	free( block );
}

/* ---- cvars: defaults as registered, unless the harness set a value first */
typedef struct { char name[64]; char value[64]; } rcCvarValue_t;
static rcCvarValue_t rc_cvarValues[32];
static int rc_numCvarValues;
static cvar_t rc_cvars[64];
static char rc_cvarStrings[64][2][64];
static int rc_numCvars;

RC_FUNCTION void RC_SetCvar( const char *name, const char *value ) {
	int i;
	for ( i = 0 ; i < rc_numCvarValues ; i++ ) {
		if ( !strcmp( rc_cvarValues[i].name, name ) ) break;
	}
	if ( i == rc_numCvarValues ) {
		if ( rc_numCvarValues == 32 ) RC_Fatal( "too many cvar settings" );
		rc_numCvarValues++;
	}
	snprintf( rc_cvarValues[i].name, sizeof( rc_cvarValues[i].name ), "%s", name );
	snprintf( rc_cvarValues[i].value, sizeof( rc_cvarValues[i].value ), "%s", value );
	for ( i = 0 ; i < rc_numCvars ; i++ ) {
		if ( !strcmp( rc_cvars[i].name, name ) ) {
			snprintf( rc_cvarStrings[i][1], sizeof( rc_cvarStrings[i][1] ), "%s", value );
			rc_cvars[i].string = rc_cvarStrings[i][1];
			rc_cvars[i].value = (float)atof( value );
			rc_cvars[i].integer = atoi( value );
		}
	}
}

RC_FUNCTION cvar_t *RC_CvarGet( const char *name, const char *value, int flags ) {
	int i;
	cvar_t *cvar;
	for ( i = 0 ; i < rc_numCvars ; i++ ) {
		if ( !strcmp( rc_cvars[i].name, name ) ) return &rc_cvars[i];
	}
	if ( rc_numCvars == 64 ) RC_Fatal( "too many cvars" );
	cvar = &rc_cvars[rc_numCvars];
	snprintf( rc_cvarStrings[rc_numCvars][0], sizeof( rc_cvarStrings[0][0] ), "%s", name );
	cvar->name = rc_cvarStrings[rc_numCvars][0];
	cvar->flags = flags;
	rc_numCvars++;
	for ( i = 0 ; i < rc_numCvarValues ; i++ ) {
		if ( !strcmp( rc_cvarValues[i].name, name ) ) value = rc_cvarValues[i].value;
	}
	snprintf( rc_cvarStrings[rc_numCvars - 1][1], sizeof( rc_cvarStrings[0][1] ), "%s", value ? value : "" );
	cvar->string = rc_cvarStrings[rc_numCvars - 1][1];
	cvar->value = (float)atof( cvar->string );
	cvar->integer = atoi( cvar->string );
	return cvar;
}

/* ---- command line */
RC_FUNCTION int RC_ParseArguments( int argc, char **argv, int *traces ) {
	int i = 1;
	while ( i < argc && !strncmp( argv[i], "--", 2 ) ) {
		if ( !strcmp( argv[i], "--traces" ) && i + 1 < argc ) {
			*traces = atoi( argv[i + 1] );
			i += 2;
		} else {
			fprintf( stderr, "unknown option %s\n", argv[i] );
			exit( 2 );
		}
	}
	if ( i + 1 >= argc ) {
		fprintf( stderr, "usage: %s [--traces N] <data directory> <qpath>...\n", argv[0] );
		exit( 2 );
	}
	rc_dataDirectory = argv[i];
	return i + 1;
}

#endif
