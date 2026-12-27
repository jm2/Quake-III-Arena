/* Image equivalence harness (#253): R_LoadImage on every texture, skin and
 * picture.
 *
 * Linked with one tree's real image loaders and JPEG library: in the baseline
 * tr_image.c holds LoadTGA, LoadBMP, LoadPCX32 and LoadJPG, in current they
 * are tr_image_tga.c, tr_image_bmp.c, tr_image_pcx.c and tr_image_jpeg.c. The
 * GL and the rest of the renderer are stubs that stop the run if called. Each
 * input is loaded by its own name, and a .jpg with no .tga of the same name is
 * loaded again by the .tga name, as a shader names it, which R_LoadImage turns
 * into the .jpg. For each load it prints the size and a hash of the RGBA
 * pixels with their alpha range and whether they are gray, or the error, the
 * console, and the file buffers and zone blocks still held after the pixels
 * are freed. A .jpg also prints its frame header as the harness reads it.
 * A name of MAX_QPATH characters or more, which no shader can give, is not
 * loaded.
 *
 * Retail's file buffers came from the hunk, so its reads past the end of one
 * found more of the hunk: LoadBMP copies a 1024-byte palette after the header
 * whatever the depth, and LoadJPG's source takes 4096 bytes at a time. The
 * baseline's file buffers have zeroed bytes after the end for those reads;
 * current's are exact. Retail's LoadJPG also wrote four bytes a pixel into the
 * one-byte buffer of a grayscale JPEG, so the baseline does not load those. */
#include <stddef.h>
#include "tr_local.h"
#include "real_content_harness.h"

/* retail's tr_local.h does not declare it */
void R_LoadImage( const char *name, byte **pic, int *width, int *height );

trGlobals_t tr;
glconfig_t glConfig;
glstate_t glState;
refimport_t ri;
cvar_t *r_colorMipLevels, *r_gamma, *r_intensity, *r_overBrightBits, *r_picmip, *r_roundImagesDown,
	*r_simpleMipMaps, *r_texturebits;

void Com_Memset( void *dest, const int value, const size_t count ) { memset( dest, value, count ); }
void Com_Memcpy( void *dest, const void *source, const size_t count ) { memcpy( dest, source, count ); }
void QDECL Com_Printf( const char *format, ... ) { va_list args; va_start( args, format ); RC_ConsoleVPrintf( format, args ); va_end( args ); }
void QDECL Com_Error( int level, const char *format, ... ) { va_list args; va_start( args, format ); RC_VError( level, format, args ); va_end( args ); }

/* ---- the GL and the renderer around the loaders: never reached */
static void StubActiveTexture( GLenum texture ) { (void)texture; RC_Fatal( "qglActiveTextureARB" ); }
static void StubBindTexture( GLenum target, GLuint texture ) { (void)target; (void)texture; RC_Fatal( "qglBindTexture" ); }
static void StubDeleteTextures( GLsizei count, const GLuint *textures ) { (void)count; (void)textures; RC_Fatal( "qglDeleteTextures" ); }
static void StubTexImage2D( GLenum target, GLint level, GLint format, GLsizei width, GLsizei height, GLint border,
	GLenum pixelFormat, GLenum type, const void *pixels ) {
	(void)target; (void)level; (void)format; (void)width; (void)height; (void)border; (void)pixelFormat; (void)type;
	(void)pixels;
	RC_Fatal( "qglTexImage2D" );
}
static void StubTexParameterf( GLenum target, GLenum name, GLfloat value ) { (void)target; (void)name; (void)value; RC_Fatal( "qglTexParameterf" ); }
static void StubTexParameterfv( GLenum target, GLenum name, const GLfloat *value ) { (void)target; (void)name; (void)value; RC_Fatal( "qglTexParameterfv" ); }
void ( *qglActiveTextureARB )( GLenum ) = StubActiveTexture;
void ( *qglBindTexture )( GLenum, GLuint ) = StubBindTexture;
void ( *qglDeleteTextures )( GLsizei, const GLuint * ) = StubDeleteTextures;
void ( *qglTexImage2D )( GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void * ) = StubTexImage2D;
void ( *qglTexParameterf )( GLenum, GLenum, GLfloat ) = StubTexParameterf;
void ( *qglTexParameterfv )( GLenum, GLenum, const GLfloat * ) = StubTexParameterfv;
void GL_Bind( image_t *image ) { (void)image; RC_Fatal( "GL_Bind" ); }
void GL_SelectTexture( int unit ) { (void)unit; RC_Fatal( "GL_SelectTexture" ); }
void GL_CheckErrors( void ) { RC_Fatal( "GL_CheckErrors" ); }
void GLimp_SetGamma( unsigned char red[256], unsigned char green[256], unsigned char blue[256] ) {
	(void)red; (void)green; (void)blue;
	RC_Fatal( "GLimp_SetGamma" );
}
void R_SyncRenderThread( void ) { RC_Fatal( "R_SyncRenderThread" ); }
shader_t *R_FindShader( const char *name, int lightmapIndex, qboolean mipRawImage ) {
	(void)name; (void)lightmapIndex; (void)mipRawImage;
	RC_Fatal( "R_FindShader" );
	return NULL;
}

/* ---- the engine's imports */
static void QDECL RendererPrintf( int level, const char *format, ... ) {
	char text[16];
	va_list args;
	snprintf( text, sizeof( text ), "[%d] ", level );
	RC_ConsoleAppend( text );
	va_start( args, format );
	RC_ConsoleVPrintf( format, args );
	va_end( args );
}
static void QDECL RendererError( int level, const char *format, ... ) { va_list args; va_start( args, format ); RC_VError( level, format, args ); va_end( args ); }
static void *RendererMalloc( int size ) { return RC_ZoneAlloc( size ); }
static void RendererFree( void *pointer ) { RC_ZoneFree( pointer ); }

#if REAL_CONTENT_BASELINE
#define RC_FILE_SLACK 8192
#else
#define RC_FILE_SLACK 0
#endif
static int RendererReadFile( const char *qpath, void **buffer ) {
	unsigned char *data;
	int length;
	if ( !buffer ) return RC_ReadFile( qpath, NULL );
	length = RC_ReadFile( qpath, (void **)&data );
	if ( length < 0 ) { *buffer = NULL; return -1; }
	if ( RC_FILE_SLACK ) {
		data = realloc( data, length + 1 + RC_FILE_SLACK );
		if ( !data ) RC_Fatal( "out of memory reading input" );
		memset( data + length + 1, 0, RC_FILE_SLACK );
	}
	*buffer = data;
	return length;
}
static void RendererFreeFile( void *buffer ) { RC_FreeFile( buffer ); }

/* ---- a JPEG's frame header, read by the harness for both trees */
static int JpegFrame( const char *qpath, char *text, size_t size ) {
	unsigned char *data;
	int length, i, components = 0;
	snprintf( text, size, "no frame header" );
	length = RC_ReadFile( qpath, (void **)&data );
	if ( length < 0 ) return 0;
	if ( length >= 2 && data[0] == 0xff && data[1] == 0xd8 ) {
		for ( i = 2 ; i + 4 <= length && data[i] == 0xff ; ) {
			int marker = data[i + 1], segment = data[i + 2] << 8 | data[i + 3];
			if ( marker == 0xff ) { i++; continue; }
			if ( marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc ) {
				if ( i + 10 <= length ) {
					components = data[i + 9];
					snprintf( text, size, "SOF%d precision %d %dx%d components %d", marker - 0xc0, data[i + 4],
						data[i + 7] << 8 | data[i + 8], data[i + 5] << 8 | data[i + 6], components );
				}
				break;
			}
			if ( marker == 0xd9 || marker == 0xda ) break;
			i += 2 + segment;
		}
	}
	RC_FreeFile( data );
	return components;
}

/* ---- one load */
static void Load( const char *tag, const char *name, int grayJpeg ) {
	jmp_buf errorJump;
	int width = 0, height = 0, files = rc_openFiles, zone = rc_zoneBlocks;
	char text[256];

	RC_ConsoleReset();
	if ( REAL_CONTENT_BASELINE && grayJpeg ) {
		RC_Print( RC_Key( "%s", tag ), "not run: retail writes RGBA past a grayscale JPEG's buffer" );
		RC_Print( RC_Key( "%s.console", tag ), "not run: retail writes RGBA past a grayscale JPEG's buffer" );
		RC_Print( RC_Key( "%s.files", tag ), "not run: retail writes RGBA past a grayscale JPEG's buffer" );
		return;
	}
	rc_errorJump = &errorJump;
	if ( setjmp( errorJump ) ) {
		rc_errorJump = NULL;
		RC_Print( RC_Key( "%s", tag ), "error %d %s", rc_errorLevel, rc_errorText );
	} else {
		byte *pic;
		R_LoadImage( name, &pic, &width, &height );
		rc_errorJump = NULL;
		if ( !pic ) {
			RC_Print( RC_Key( "%s", tag ), "none %dx%d", width, height );
		} else {
			rcHash_t hash;
			int i, count = width * height, low = 255, high = 0, translucent = 0, gray = 1;
			RC_HashInit( &hash );
			RC_HashBytes( &hash, pic, (size_t)count * 4 );
			for ( i = 0 ; i < count ; i++ ) {
				const byte *pixel = pic + i * 4;
				if ( pixel[3] < low ) low = pixel[3];
				if ( pixel[3] > high ) high = pixel[3];
				if ( pixel[3] != 255 ) translucent++;
				if ( pixel[0] != pixel[1] || pixel[1] != pixel[2] ) gray = 0;
			}
			RC_Print( RC_Key( "%s", tag ), "%dx%d %016llx alpha %d..%d translucent %d gray %d", width, height,
				(unsigned long long)hash.value, low, high, translucent, gray );
			RC_ZoneFree( pic );
		}
	}
	{
		/* the console as one key: a line one build prints is one difference */
		char lines[4096];
		char *line = rc_console, *end;
		int length = 0, count = 0;
		lines[0] = 0;
		while ( *line && length < (int)sizeof( lines ) - 1 ) {
			end = strchr( line, '\n' );
			if ( end ) *end = 0;
			length += snprintf( lines + length, sizeof( lines ) - length, "%s\"%s\"", count++ ? " " : "", line );
			if ( !end ) break;
			line = end + 1;
		}
		RC_Print( RC_Key( "%s.console", tag ), "%s", count ? lines : "none" );
		RC_ConsoleReset();
	}
	snprintf( text, sizeof( text ), "open %d zone %d", rc_openFiles - files, rc_zoneBlocks - zone );
	RC_Print( RC_Key( "%s.files", tag ), "%s", text );
	/* what an error left held is not freed: the counts start from it next time */
}

static void RunInput( const char *qpath ) {
	size_t length = strlen( qpath );
	int grayJpeg = 0;

	snprintf( rc_prefix, sizeof( rc_prefix ), "image." );
	/* shaders name images in MAX_QPATH, and retail's R_CreateImage dropped a longer name */
	if ( length >= MAX_QPATH ) {
		RC_Print( RC_Key( "load" ), "not run: longer than an image name" );
		return;
	}
	if ( length > 4 && !Q_stricmp( qpath + length - 4, ".jpg" ) ) {
		char text[256];
		grayJpeg = JpegFrame( qpath, text, sizeof( text ) ) == 1;
		RC_Print( RC_Key( "jpeg" ), "%s", text );
	}
	Load( "load", qpath, grayJpeg );
	/* a .jpg a shader names by its .tga name */
	if ( length > 4 && !Q_stricmp( qpath + length - 4, ".jpg" ) ) {
		char tga[MAX_QPATH];
		Q_strncpyz( tga, qpath, sizeof( tga ) );
		memcpy( tga + length - 4, ".tga", 4 );
		if ( RC_ReadFile( tga, NULL ) < 0 ) Load( "astga", tga, grayJpeg );
	}
}

int main( int argc, char **argv ) {
	int traces = 0, i;

	ri.Printf = RendererPrintf;
	ri.Error = RendererError;
	ri.Malloc = RendererMalloc;
	ri.Free = RendererFree;
	ri.FS_ReadFile = RendererReadFile;
	ri.FS_FreeFile = RendererFreeFile;
#if !REAL_CONTENT_BASELINE
	ri.TryMalloc = RendererMalloc;
#endif
	for ( i = RC_ParseArguments( argc, argv, &traces ) ; i < argc ; i++ ) {
		rc_input = argv[i];
		RunInput( argv[i] );
		rc_prefix[0] = 0;
		fflush( stdout );
	}
	return 0;
}
