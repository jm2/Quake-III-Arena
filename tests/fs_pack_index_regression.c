/* The file lists of all pk3s are kept in the zone, and filling it is fatal. The same pk3s are
 * loaded at every launch, so a downloaded one that did would stop the game from starting.
 * Runs the real FS_AddGameDirectory, FS_LoadZipFile and FS_Shutdown over the pk3s that
 * run_fs_pack_index_tests.sh makes, in a zone of the default size. */
#include <dirent.h>
#include "../code/qcommon/files.c"

#define ZONE_BYTES ( 16 << 20 )	/* DEF_COMZONEMEGS */
#define BLOCK_HEADER 16

qboolean com_fullyInitialized;
cvar_t *com_journal;
fileHandle_t com_journalDataFile;
static int zoneBytes;
static char printed[8192];

static void Check( int ok, const char *message ) {
	if ( !ok ) {
		fprintf( stderr, "Pack index regression failed: %s\n%s", message, printed );
		exit( 1 );
	}
}
void QDECL Com_Error( int level, const char *format, ... ) {
	va_list args;

	(void)level;
	va_start( args, format );
	vfprintf( stderr, format, args );
	va_end( args );
	Check( 0, "the game quits" );
}
void QDECL Com_Printf( const char *format, ... ) {
	size_t used = strlen( printed );
	va_list args;

	va_start( args, format );
	vsnprintf( printed + used, sizeof( printed ) - used, format, args );
	va_end( args );
}
void QDECL Com_DPrintf( const char *format, ... ) { (void)format; }
void QDECL Com_FlightRecord( const char *format, ... ) { (void)format; }
void Com_Memset( void *out, const int value, const size_t size ) { memset( out, value, size ); }
void Com_Memcpy( void *out, const void *in, const size_t size ) { memcpy( out, in, size ); }
void Cmd_RemoveCommand( const char *name ) { (void)name; }
void Sys_EndStreamedFile( fileHandle_t f ) { (void)f; }

/** As in common.c, only Z_Malloc's memory is zeroed, and only it is fatal when the zone is full. */
void *Z_TryTagMalloc( int size, int tag ) {
	byte *block;

	(void)tag;
	if ( size < 0 || size > ZONE_BYTES - BLOCK_HEADER - zoneBytes ) {
		return NULL;
	}
	block = malloc( size + BLOCK_HEADER );
	Check( block != NULL, "host allocation" );
	memset( block, 0xaa, size + BLOCK_HEADER );
	*(int *)block = size + BLOCK_HEADER;
	zoneBytes += size + BLOCK_HEADER;
	return block + BLOCK_HEADER;
}
void *Z_Malloc( int size ) {
	void *p = Z_TryTagMalloc( size, TAG_GENERAL );

	if ( !p ) {
		Com_Error( ERR_FATAL, "Z_Malloc: failed on allocation of %i bytes from the main zone", size );
	}
	memset( p, 0, size );
	return p;
}
void Z_Free( void *p ) {
	byte *block = (byte *)p - BLOCK_HEADER;

	zoneBytes -= *(int *)block;
	free( block );
}

/** The pk3s in a folder, in no particular order. */
char **Sys_ListFiles( const char *directory, const char *extension, char *filter, int *numfiles, qboolean wantsubs ) {
	char **list = calloc( 16, sizeof( *list ) );
	struct dirent *entry;
	DIR *dir = opendir( directory );

	Check( list && dir && !strcmp( extension, ".pk3" ) && !filter && !wantsubs, "only pk3 scans" );
	*numfiles = 0;
	while ( ( entry = readdir( dir ) ) != NULL ) {
		if ( strstr( entry->d_name, ".pk3" ) ) {
			Check( *numfiles < 15, "bounded pk3 list" );
			list[( *numfiles )++] = strdup( entry->d_name );
		}
	}
	closedir( dir );
	return list;
}
void Sys_FreeFileList( char **list ) {
	int i;

	for ( i = 0; list[i]; i++ ) {
		free( list[i] );
	}
	free( list );
}

/** The pk3s in the search path, the last one added first. */
static void CheckLoaded( const char *expected ) {
	char loaded[256] = "";
	searchpath_t *sp;

	for ( sp = fs_searchpaths; sp; sp = sp->next ) {
		if ( sp->pack ) {
			Q_strcat( loaded, sizeof( loaded ), va( "%s/%s ", sp->pack->pakGamename, sp->pack->pakBasename ) );
		}
	}
	if ( strcmp( loaded, expected ) ) {
		fprintf( stderr, "loaded %s\nexpected %s\n", loaded, expected );
		Check( 0, "the wrong pk3s were loaded" );
	}
}

int main( int argc, char **argv ) {
	int pass, files;

	Check( argc == 2, "usage: pack-index-tests <install>" );
	for ( pass = 0; pass < 2; pass++ ) {	// a restart starts again
		printed[0] = 0;
		files = fs_packFiles;
		FS_AddGameDirectory( argv[1], BASEGAME );
		// a3's list does not fit the zone, and a4's is too much with the others'. pak0's would be
		// too, but it is id's; zz's is not.
		CheckLoaded( "baseq3/zz baseq3/pak0 baseq3/a2 baseq3/a1 " );
		Check( strstr( printed, "a3.pk3: no room for its file list" ) && strstr( printed, "a4.pk3: too many files in pk3s" ),
			"a warning for each pk3 left out" );
		FS_AddGameDirectory( argv[1], "missionpack" );
		// in any other folder a pak0 is not id's
		FS_AddGameDirectory( argv[1], "mymod" );
		CheckLoaded( "missionpack/pak0 baseq3/zz baseq3/pak0 baseq3/a2 baseq3/a1 " );
		Check( strstr( printed, "mymod/pak0.pk3: too many files in pk3s" ) != NULL, "a warning for the mod's pk3" );
		Check( fs_packFiles - files == 2 * 12000 + 2 * 8000 + 1, "only the files in loaded pk3s are counted" );
		Check( zoneBytes < ZONE_BYTES * 3 / 4, "the zone has room left" );
		FS_Shutdown( qfalse );
		Check( !zoneBytes, "everything was freed" );
	}
	puts( "pk3s with too many files are left out, and id's paks still load" );
	return 0;
}
