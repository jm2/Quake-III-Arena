/* RoQ cinematic equivalence harness (#253): CIN_PlayCinematic, CIN_RunCinematic
 * and CIN_DrawCinematic on each movie.
 *
 * It includes one tree's real cl_cin.c, found through that tree's include
 * path, so that it can read each decoded frame (cinTable[].buf) and ask for
 * frames one at a time; it links q_shared.c. The clock is the stub's: before
 * each CIN_RunCinematic it is set to the time of the next frame at the
 * engine's fixed 30 a second, counted from the movie's own start time, so
 * every call decodes at most one frame and every frame is seen. FS reads come
 * from the file, and S_RawSamples and re.DrawStretchRaw hash what they are
 * given, for both trees alike.
 *
 * Each movie plays three times. "hold" (CIN_hold, as the engine plays demoEnd)
 * prints every frame's pixels, the audio submitted since the one before and
 * what CIN_DrawCinematic drew, then the end: frames, a hash of them and their
 * draws, calls, final status, a hash of every call's status, then the audio
 * and S_Update totals and the files. "loop" (CIN_loop, as menus play
 * backgrounds) plays it to the start of a third pass and prints the frames
 * and a hash of each pass. "small" is "hold" on a card with 256-texel
 * textures, which draws resampled frames, and prints only the draws. Console
 * output is printed for the play, the run and the stop. Not CIN_system or no
 * flags: retail's CIN_RunCinematic read cinTable[-1] after the shutdown those
 * end with. Not CIN_UploadCinematic, whose texture size #71 changed on
 * purpose. */
#include <stddef.h>
#include "cl_cin.c"
#include "real_content_harness.h"

clientStatic_t cls;
glconfig_t glConfig;
refexport_t re;
vm_t *uivm;
int s_paintedtime, s_rawend, s_soundtime;
static cvar_t rc_timescale, rc_inGameVideo;
cvar_t *com_timescale = &rc_timescale, *cl_inGameVideo = &rc_inGameVideo;

void Com_Memset( void *dest, const int value, const size_t count ) { memset( dest, value, count ); }
void Com_Memcpy( void *dest, const void *source, const size_t count ) { memcpy( dest, source, count ); }
void QDECL Com_Printf( const char *format, ... ) { va_list args; va_start( args, format ); RC_ConsoleVPrintf( format, args ); va_end( args ); }
void QDECL Com_DPrintf( const char *format, ... ) { va_list args; va_start( args, format ); RC_ConsoleVPrintf( format, args ); va_end( args ); }
void QDECL Com_Error( int level, const char *format, ... ) { va_list args; va_start( args, format ); RC_VError( level, format, args ); va_end( args ); }

static int rc_clock;
int CL_ScaledMilliseconds( void ) { return rc_clock; }
void SCR_AdjustFrom640( float *x, float *y, float *w, float *h ) { (void)x; (void)y; (void)w; (void)h; }
void Con_Close( void ) {}
/* only CL_PlayCinematic_f, SCR_StopCinematic and a CIN_system shutdown use these */
void S_StopAllSounds( void ) { RC_Fatal( "S_StopAllSounds" ); }
char *Cmd_Argv( int arg ) { (void)arg; RC_Fatal( "Cmd_Argv" ); return ""; }
char *Cvar_VariableString( const char *name ) { (void)name; RC_Fatal( "Cvar_VariableString" ); return ""; }
void Cvar_Set( const char *name, const char *value ) { (void)name; (void)value; RC_Fatal( "Cvar_Set" ); }
void Cbuf_ExecuteText( int when, const char *text ) { (void)when; (void)text; RC_Fatal( "Cbuf_ExecuteText" ); }
#ifdef VM_Call
int VM_CallArgs( vm_t *vm, int callNum, const int *args, int argCount ) {
	(void)vm; (void)callNum; (void)args; (void)argCount;
	RC_Fatal( "VM_Call" );
	return 0;
}
#else
int QDECL VM_Call( vm_t *vm, int callNum, ... ) { (void)vm; (void)callNum; RC_Fatal( "VM_Call" ); return 0; }
#endif
/* retail's CIN_DrawCinematic resamples through these for small-texture cards */
void *Hunk_AllocateTempMemory( int size ) { return RC_ZoneAlloc( size ); }
void Hunk_FreeTempMemory( void *buffer ) { RC_ZoneFree( buffer ); }

/* ---- files: one open movie at a time, read from memory as FS_Read does */
static unsigned char *rc_file;
static int rc_fileLength, rc_filePosition, rc_fileOpen, rc_opens, rc_streams;

int FS_FOpenFileRead( const char *qpath, fileHandle_t *file, qboolean uniqueFILE ) {
	void *data;
	int length;
	(void)uniqueFILE;
	*file = 0;
	if ( rc_fileOpen ) RC_Fatal( "a second open movie" );
	length = RC_ReadFile( qpath, &data );
	if ( length < 0 ) return -1;
	rc_file = data;
	rc_fileLength = length;
	rc_filePosition = 0;
	rc_fileOpen = 1;
	rc_opens++;
	*file = 1;
	return length;
}

int FS_Read( void *buffer, int length, fileHandle_t file ) {
	int available;
	if ( file != 1 || !rc_fileOpen || length < 0 ) RC_Fatal( "FS_Read" );
	available = rc_fileLength - rc_filePosition;
	if ( length > available ) length = available;
	memcpy( buffer, rc_file + rc_filePosition, length );
	rc_filePosition += length;
	return length;
}

void FS_FCloseFile( fileHandle_t file ) {
	if ( file != 1 || !rc_fileOpen ) RC_Fatal( "FS_FCloseFile" );
	RC_FreeFile( rc_file );
	rc_file = NULL;
	rc_fileOpen = 0;
}

void Sys_BeginStreamedFile( fileHandle_t file, int readAhead ) { (void)file; (void)readAhead; rc_streams++; }
void Sys_EndStreamedFile( fileHandle_t file ) { (void)file; rc_streams--; }
/* the Unix engine's: a plain FS_Read that returns bytes */
int Sys_StreamedRead( void *buffer, int size, int count, fileHandle_t file ) { return FS_Read( buffer, size * count, file ); }

/* ---- sound and drawing */
static rcHash_t rc_audioHash, rc_frameAudioHash, rc_drawHash;
static int rc_audioCalls, rc_audioSamples, rc_frameAudioCalls, rc_frameAudioSamples, rc_updates, rc_draws;

void S_Update( void ) { rc_updates++; }

void S_RawSamples( int samples, int rate, int width, int channels, const byte *data, float volume ) {
	size_t size;
	if ( samples < 0 || width < 1 || width > 2 || channels < 1 || channels > 2 ) RC_Fatal( "S_RawSamples format" );
	size = (size_t)samples * width * channels;
	RC_HashInt( &rc_audioHash, samples );
	RC_HashInt( &rc_audioHash, rate );
	RC_HashInt( &rc_audioHash, width );
	RC_HashInt( &rc_audioHash, channels );
	RC_HashFloat( &rc_audioHash, volume );
	RC_HashInt( &rc_audioHash, s_rawend );
	RC_HashBytes( &rc_audioHash, data, size );
	RC_HashInt( &rc_frameAudioHash, samples );
	RC_HashInt( &rc_frameAudioHash, channels );
	RC_HashBytes( &rc_frameAudioHash, data, size );
	rc_audioCalls++;
	rc_frameAudioCalls++;
	rc_audioSamples += samples;
	rc_frameAudioSamples += samples;
}

static void DrawStretchRaw( int x, int y, int w, int h, int cols, int rows, const byte *data, int client, qboolean dirty ) {
	if ( cols < 1 || rows < 1 || cols > 4096 || rows > 4096 ) RC_Fatal( "DrawStretchRaw size" );
	RC_HashInt( &rc_drawHash, x );
	RC_HashInt( &rc_drawHash, y );
	RC_HashInt( &rc_drawHash, w );
	RC_HashInt( &rc_drawHash, h );
	RC_HashInt( &rc_drawHash, cols );
	RC_HashInt( &rc_drawHash, rows );
	RC_HashInt( &rc_drawHash, client );
	RC_HashInt( &rc_drawHash, dirty );
	if ( dirty ) RC_HashBytes( &rc_drawHash, data, (size_t)cols * rows * 4 );
	rc_draws++;
}

static void UploadCinematic( int w, int h, int cols, int rows, const byte *data, int client, qboolean dirty ) {
	(void)w; (void)h; (void)cols; (void)rows; (void)data; (void)client; (void)dirty;
	RC_Fatal( "UploadCinematic" );
}

/* ---- playing */
#define RC_MAX_CALLS 200000

static const struct {
	const char *name;
	int bits;
	int maxTextureSize;
} variants[] = {
	{ "hold", CIN_hold, 2048 },
	{ "loop", CIN_loop, 2048 },
	/* a card with 256-texel textures, which draws a 512-wide movie averaged */
	{ "small", CIN_hold, 256 },
};

static void Reset( void ) {
	/* as a fresh engine has them: cl_cin.c's statics start zeroed */
	memset( &cin, 0, sizeof( cin ) );
	memset( cinTable, 0, sizeof( cinTable ) );
	currentHandle = -1;
	CL_handle = -1;
	if ( rc_fileOpen ) RC_Fatal( "a movie was left open" );
	rc_opens = rc_streams = 0;
	rc_audioCalls = rc_audioSamples = rc_frameAudioCalls = rc_frameAudioSamples = rc_updates = rc_draws = 0;
	RC_HashInit( &rc_audioHash );
	RC_HashInit( &rc_frameAudioHash );
	RC_HashInit( &rc_drawHash );
	s_paintedtime = s_rawend = s_soundtime = 0;
	RC_ConsoleReset();
}

static void RunVariant( const char *name, int variant ) {
	jmp_buf errorJump;
	rcHash_t statusHash, passHash;
	int handle, calls = 0, frames = 0, passes = 0, status = FMV_PLAY;
	int passFrames[2] = { 0, 0 };
	uint64_t passHashes[2] = { 0, 0 };
	const char *prefix = variants[variant].name;
	char console[32];

	snprintf( rc_prefix, sizeof( rc_prefix ), "roq." );
	snprintf( console, sizeof( console ), "%s.console.play", prefix );
	Reset();
	glConfig.maxTextureSize = variants[variant].maxTextureSize;
	RC_HashInit( &statusHash );
	RC_HashInit( &passHash );
	rc_clock = 1000;
	rc_errorJump = &errorJump;
	if ( setjmp( errorJump ) ) {
		rc_errorJump = NULL;
		RC_Print( RC_Key( "%s.error", prefix ), "%d %s", rc_errorLevel, rc_errorText );
		RC_PrintConsole( console );
		if ( rc_fileOpen ) FS_FCloseFile( 1 );
		return;
	}
	handle = CIN_PlayCinematic( name, 0, 0, 640, 480, variants[variant].bits );
	RC_Print( RC_Key( "%s.play", prefix ), "%d files %d", handle, rc_fileOpen );
	RC_PrintConsole( console );
	snprintf( console, sizeof( console ), "%s.console.run", prefix );
	while ( handle >= 0 && calls < RC_MAX_CALLS ) {
		cin_cache *movie = &cinTable[handle];
		long before = movie->numQuads;
		/* the time at which frame numQuads + 1 is due */
		rc_clock = (int)movie->startTime + (int)( ( ( movie->numQuads + 1 ) * 100 + 2 ) / 3 );
		status = CIN_RunCinematic( handle );
		calls++;
		RC_HashInt( &statusHash, status );
		if ( movie->buf && movie->dirty ) {
			rcHash_t frameHash;
			int draws = rc_draws;
			frames++;
			RC_HashInit( &frameHash );
			RC_HashBytes( &frameHash, movie->buf, (size_t)movie->xsize * movie->ysize * 4 );
			RC_HashInit( &rc_drawHash );
			CIN_DrawCinematic( handle );
			if ( passes < 2 ) {
				passFrames[passes]++;
				RC_HashU32( &passHash, (uint32_t)frameHash.value );
				RC_HashU32( &passHash, (uint32_t)( frameHash.value >> 32 ) );
				RC_HashU32( &passHash, (uint32_t)rc_drawHash.value );
				RC_HashU32( &passHash, (uint32_t)( rc_drawHash.value >> 32 ) );
			}
			if ( variant == 0 ) {
				RC_Print( RC_Key( "%s.frame.%d", prefix, frames ), "%dx%d %016llx audio %d %d %016llx draw %d %016llx",
					movie->xsize, movie->ysize, (unsigned long long)frameHash.value, rc_frameAudioCalls,
					rc_frameAudioSamples, (unsigned long long)rc_frameAudioHash.value, rc_draws - draws,
					(unsigned long long)rc_drawHash.value );
			} else if ( !( variants[variant].bits & CIN_loop ) ) {
				RC_Print( RC_Key( "%s.frame.%d", prefix, frames ), "draw %d %016llx", rc_draws - draws,
					(unsigned long long)rc_drawHash.value );
			}
			rc_frameAudioCalls = rc_frameAudioSamples = 0;
			RC_HashInit( &rc_frameAudioHash );
		}
		if ( ( variants[variant].bits & CIN_loop ) && movie->numQuads == -1 && before >= 0 ) {
			passHashes[passes++] = passHash.value;
			RC_HashInit( &passHash );
			if ( passes == 2 ) break;
		}
		if ( status != FMV_PLAY ) break;
	}
	rc_errorJump = NULL;
	if ( variants[variant].bits & CIN_loop ) {
		RC_Print( RC_Key( "%s.end", prefix ), "passes %d frames %d %d %016llx %016llx calls %d status %d statuses %016llx "
			"numQuads %ld", passes, passFrames[0], passFrames[1], (unsigned long long)passHashes[0],
			(unsigned long long)passHashes[1], calls, status, (unsigned long long)statusHash.value,
			handle >= 0 ? cinTable[handle].numQuads : -2 );
	} else {
		RC_Print( RC_Key( "%s.end", prefix ), "frames %d %016llx calls %d status %d statuses %016llx numQuads %ld draws %d",
			frames, (unsigned long long)passHash.value, calls, status, (unsigned long long)statusHash.value,
			handle >= 0 ? cinTable[handle].numQuads : -2, rc_draws );
	}
	RC_Print( RC_Key( "%s.audio", prefix ), "calls %d samples %d %016llx updates %d rawend %d", rc_audioCalls,
		rc_audioSamples, (unsigned long long)rc_audioHash.value, rc_updates, s_rawend );
	RC_PrintConsole( console );
	snprintf( console, sizeof( console ), "%s.console.stop", prefix );
	/* a held movie stays open, as it does in the engine until it is stopped */
	if ( handle >= 0 ) CIN_StopCinematic( handle );
	RC_Print( RC_Key( "%s.files", prefix ), "open %d opens %d streams %d zone %d", rc_fileOpen, rc_opens, rc_streams,
		rc_zoneBlocks );
	if ( rc_fileOpen ) FS_FCloseFile( 1 );
	RC_PrintConsole( console );
}

int main( int argc, char **argv ) {
	int traces = 0, i, variant;

	rc_timescale.value = 1.0f;
	rc_timescale.integer = 1;
	rc_inGameVideo.value = 1.0f;
	rc_inGameVideo.integer = 1;
	glConfig.hardwareType = GLHW_GENERIC;
	re.DrawStretchRaw = DrawStretchRaw;
	re.UploadCinematic = UploadCinematic;
	for ( i = RC_ParseArguments( argc, argv, &traces ) ; i < argc ; i++ ) {
		rc_input = argv[i];
		for ( variant = 0 ; variant < (int)( sizeof( variants ) / sizeof( variants[0] ) ) ; variant++ ) {
			RunVariant( argv[i], variant );
		}
		rc_prefix[0] = 0;
		fflush( stdout );
	}
	return 0;
}
