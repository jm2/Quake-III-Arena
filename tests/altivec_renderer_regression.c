/* The renderer's AltiVec loops give what its C ones do, but for rounding (issue
 * #28). Actual LerpMeshVertexes, RB_CalcDiffuseColor, ProjectDlightTexture and
 * tr_altivec.c. */
#include "altivec_gl_stub.h"
#include "../code/renderer/tr_shade.c"
#include "../code/renderer/tr_shade_calc.c"
#include "../code/renderer/tr_surface.c"
#include "../code/renderer/tr_altivec.c"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

trGlobals_t		tr;
glconfig_t		glConfig;
glstate_t		glState;
backEndState_t	backEnd;
refimport_t		ri;
static trRefEntity_t	entity;
static cvar_t			primitives;
cvar_t			*r_primitives = &primitives;
static qboolean			useAltiVec;

qboolean Com_UseAltiVec( void ) { return useAltiVec; }
void QDECL Com_Error( int level, const char *format, ... ) { (void)level; (void)format; exit( 1 ); }
void QDECL Com_Printf( const char *format, ... ) { (void)format; }
void GL_Bind( image_t *image ) { (void)image; }
void GL_State( unsigned long bits ) { (void)bits; }

// for functions that these tests don't call
cvar_t	*r_debugSort, *r_lodCurveError, *r_railCoreWidth, *r_railSegmentLength, *r_railWidth, *r_shownormals, *r_showtris;
void GLimp_LogComment( char *comment ) { (void)comment; }
void RB_ShadowTessEnd( void ) { }
void RB_SurfaceAnim( md4Surface_t *surface ) { (void)surface; }

static void Check( int ok, const char *what, int test, int i ) {
	if ( !ok ) {
		fprintf( stderr, "AltiVec renderer regression failed: %s, test %i, at %i\n", what, test, i );
		exit( 1 );
	}
}

static float Random( float least, float most ) {
	return least + ( most - least ) * ( rand() / (float)RAND_MAX );
}

static qboolean Close( float a, float b, float within ) {
	return fabs( a - b ) <= within;
}

/*
 * ---- models ----
 */

// Memory that ends where a page that can't be read starts.
static byte *BeforeGuard( size_t size, int back ) {
	static byte		*pages;
	const size_t	length = 1 << 20;

	if ( !pages ) {
		pages = mmap( NULL, length + 65536, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0 );
		Check( pages != MAP_FAILED && !mprotect( pages + length, 65536, PROT_NONE ), "guard page", 0, 0 );
	}
	Check( size + back < length, "room for the model", 0, size );
	return pages + length - size - back;
}

static void ClearVertexes( void ) {
	int		i, j;

	for ( i = 0 ; i < SHADER_MAX_VERTEXES ; i++ ) {
		for ( j = 0 ; j < 4 ; j++ ) {
			tess.xyz[i][j] = tess.normal[i][j] = i;
		}
	}
}

static void TestModel( int test ) {
	static vec4_t	xyz[SHADER_MAX_VERTEXES], normal[SHADER_MAX_VERTEXES];
	const int		numVerts = test < 64 ? 1 + test % 16 : 1 + rand() % 300;
	const int		first = rand() % 400;
	const size_t	frameSize = numVerts * 4 * sizeof( short );
	const size_t	size = sizeof( md3Surface_t ) + 2 * frameSize;
	md3Surface_t	*surf = (md3Surface_t *)BeforeGuard( size, test / 16 % 4 * 4 );
	short			*in = (short *)( surf + 1 );
	const float		backlerp = test % 2 ? Random( 0.01f, 0.99f ) : 0;
	int				i, j;

	surf->numVerts = numVerts;
	surf->ofsXyzNormals = sizeof( *surf );
	for ( i = 0 ; i < numVerts * 8 ; i++ ) {
		in[i] = rand();
	}
	entity.e.frame = test / 2 % 2;
	entity.e.oldframe = !entity.e.frame;

	tess.numVertexes = first;
	ClearVertexes();
	useAltiVec = qfalse;
	LerpMeshVertexes( surf, backlerp );
	memcpy( xyz, tess.xyz, sizeof( xyz ) );
	memcpy( normal, tess.normal, sizeof( normal ) );
	ClearVertexes();
	useAltiVec = qtrue;
	LerpMeshVertexes( surf, backlerp );

	for ( i = 0 ; i < SHADER_MAX_VERTEXES ; i++ ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			Check( Close( tess.xyz[i][j], xyz[i][j], 0.001f ), "a model's position", test, i );
			Check( tess.normal[i][j] == normal[i][j], "a model's normal", test, i );
		}
		if ( i < first || i >= first + numVerts ) {
			Check( tess.xyz[i][3] == i, "a position that isn't the model's", test, i );
		}
	}
}

/*
 * ---- lighting ----
 */

static void RandomVertexes( int test ) {
	int		i, j;

	tess.numVertexes = test < 20 ? test : test == 20 ? SHADER_MAX_VERTEXES : rand() % SHADER_MAX_VERTEXES;
	for ( i = 0 ; i < SHADER_MAX_VERTEXES ; i++ ) {
		for ( j = 0 ; j < 4 ; j++ ) {
			tess.xyz[i][j] = Random( -600, 600 );
			tess.normal[i][j] = Random( -1, 1 );
		}
	}
}

static void TestDiffuse( int test ) {
	static color4ub_t	colors[SHADER_MAX_VERTEXES];
	int					i, j;

	RandomVertexes( test );
	for ( i = 0 ; i < 3 ; i++ ) {
		entity.lightDir[i] = Random( -1, 1 );
		entity.ambientLight[i] = (int)Random( 0, 255 );
		entity.directedLight[i] = Random( 0, 400 );
		( (byte *)&entity.ambientLightInt )[i] = entity.ambientLight[i];
	}
	( (byte *)&entity.ambientLightInt )[3] = 255;
	if ( test % 4 == 1 ) {
		// past what R_Ftol converts, which gives 0
		const float		extremes[] = { 3e9f, FLT_MAX, INFINITY, NAN };
		const float		ambients[] = { NAN, INFINITY, -INFINITY, -3e9f };

		for ( i = 0 ; i < 3 ; i++ ) {
			entity.directedLight[i] = extremes[( test / 4 + i ) % 4];
			if ( test % 8 == 5 ) {
				entity.ambientLight[i] = ambients[( test / 8 + i ) % 4];
			}
		}
		// converting those to bytes would be undefined
		entity.ambientLightInt = 0x204060ff;
	}
	if ( test % 4 == 2 ) {
		// a negative dynamic light's: C keeps the low byte of what is below 0
		for ( i = 0 ; i < 3 ; i++ ) {
			entity.directedLight[i] = Random( -400, 0 );
		}
	}
	if ( test % 4 == 3 ) {
		// lighting never set up, as for tr.worldEntity: C gives every vertex an alpha of 0
		VectorClear( entity.lightDir );
		VectorClear( entity.ambientLight );
		VectorClear( entity.directedLight );
		entity.ambientLightInt = 0;
	}

	useAltiVec = qfalse;
	RB_CalcDiffuseColor( tess.svars.colors[0] );
	memcpy( colors, tess.svars.colors, sizeof( colors ) );
	memset( tess.svars.colors, 1, sizeof( tess.svars.colors ) );
	useAltiVec = qtrue;
	RB_CalcDiffuseColor( tess.svars.colors[0] );

	for ( i = 0 ; i < tess.numVertexes ; i++ ) {
		for ( j = 0 ; j < 4 ; j++ ) {
			Check( tess.svars.colors[i][j] == colors[i][j], "a color", test, i );
		}
	}
}

static struct {
	float		texCoords[SHADER_MAX_VERTEXES][2];
	byte		colors[SHADER_MAX_VERTEXES][4];
	int			numIndexes;
	glIndex_t	indexes[SHADER_MAX_INDEXES];
} drawn[2];

static void EnableClientState( GLenum array ) { (void)array; }
static void TexCoordPointer( GLint size, GLenum type, GLsizei stride, const void *texCoords ) {
	Check( size == 2 && type == GL_FLOAT && stride == 0, "the texture coordinates", 0, 0 );
	memcpy( drawn[useAltiVec].texCoords, texCoords, sizeof( drawn[0].texCoords ) );
}
static void ColorPointer( GLint size, GLenum type, GLsizei stride, const void *colors ) {
	Check( size == 4 && type == GL_UNSIGNED_BYTE && stride == 0, "the colors", 0, 0 );
	memcpy( drawn[useAltiVec].colors, colors, sizeof( drawn[0].colors ) );
}
static void DrawElements( GLenum mode, GLsizei count, GLenum type, const void *indexes ) {
	Check( mode == GL_TRIANGLES && type == GL_UNSIGNED_INT, "the triangles", 0, 0 );
	drawn[useAltiVec].numIndexes = count;
	memcpy( drawn[useAltiVec].indexes, indexes, count * sizeof( glIndex_t ) );
}

static void TestDlight( int test, int *numDrawn, int *numCulled ) {
	static dlight_t		light;
	// lights that go to the C loop: it must draw them exactly as it does without AltiVec
	const qboolean		exact = test % 6 == 1 || test % 6 == 3;
	int					i, j;

	RandomVertexes( test + 1 );
	tess.numIndexes = 0;
	for ( i = 0 ; i + 2 < tess.numVertexes && i < 300 ; i++ ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			tess.indexes[tess.numIndexes++] = rand() % tess.numVertexes;
		}
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		light.transformed[i] = Random( -300, 300 );
		light.color[i] = Random( 0, 1 );
		if ( test % 3 == 0 ) {
			// a lit mover's: CG_EntityEffects passes constantLight's 0 to 255
			light.color[i] = (int)Random( 0, 255 );
		}
	}
	if ( test % 6 == 1 ) {
		// past what R_Ftol converts: what the C loop draws
		const float		extremes[] = { 1e8f, INFINITY, NAN };

		for ( i = 0 ; i < 3 ; i++ ) {
			light.color[i] = extremes[( test / 6 + i ) % 3];
		}
	}
	light.radius = Random( 50, 600 );
	if ( test % 6 == 3 ) {
		// what the C loop draws: RE_AddDynamicLightToScene lets infinity and NaN through
		const float		radii[] = { INFINITY, NAN, 0, -100 };

		light.radius = radii[( test / 6 ) % 4];
	}
	light.additive = test % 2;
	tess.dlightBits = 1;
	backEnd.refdef.num_dlights = 1;
	backEnd.refdef.dlights = &light;

	memset( drawn, 0, sizeof( drawn ) );
	for ( useAltiVec = qfalse ; useAltiVec <= qtrue ; useAltiVec++ ) {
		backEnd.pc.c_dlightVertexes = 0;
		ProjectDlightTexture();
		Check( backEnd.pc.c_dlightVertexes == tess.numVertexes, "the number of vertexes", test, 0 );
	}

	Check( drawn[0].numIndexes == drawn[1].numIndexes &&
		!memcmp( drawn[0].indexes, drawn[1].indexes, sizeof( drawn[0].indexes ) ), "the lit triangles", test, drawn[1].numIndexes );
	if ( drawn[0].numIndexes ) {
		for ( i = 0 ; i < tess.numVertexes ; i++ ) {
			if ( exact ) {
				Check( !memcmp( drawn[0].texCoords[i], drawn[1].texCoords[i], sizeof( drawn[0].texCoords[i] ) ) &&
					!memcmp( drawn[0].colors[i], drawn[1].colors[i], 4 ), "a vertex the C loop draws", test, i );
				continue;
			}
			for ( j = 0 ; j < 2 ; j++ ) {
				Check( Close( drawn[0].texCoords[i][j], drawn[1].texCoords[i][j], 0.0001f ), "a texture coordinate", test, i );
			}
			// within 1, as C writes them: past 255 they wrap, so 255 and 0 are neighbors
			for ( j = 0 ; j < 3 ; j++ ) {
				Check( (byte)( drawn[0].colors[i][j] - drawn[1].colors[i][j] + 1 ) <= 2, "a dynamic light's color", test, i );
			}
			Check( drawn[0].colors[i][3] == 255 && drawn[1].colors[i][3] == 255, "a dynamic light's alpha", test, i );
		}
	}
	*numDrawn += drawn[0].numIndexes;
	*numCulled += tess.numIndexes - drawn[0].numIndexes;
}

int main( void ) {
	int		i, numDrawn = 0, numCulled = 0;

	srand( 1 );
	for ( i = 0 ; i < FUNCTABLE_SIZE ; i++ ) {
		tr.sinTable[i] = sin( i * 2 * M_PI / FUNCTABLE_SIZE );
	}
	backEnd.currentEntity = &entity;
	primitives.integer = 2;
	qglColorPointer = ColorPointer;
	qglDrawElements = DrawElements;
	qglEnableClientState = EnableClientState;
	qglTexCoordPointer = TexCoordPointer;

	for ( i = 0 ; i < 500 ; i++ ) {
		TestModel( i );
		TestDiffuse( i );
		TestDlight( i, &numDrawn, &numCulled );
	}
	Check( numDrawn > 1000 && numCulled > 1000, "some of each", numDrawn, numCulled );

	puts( "AltiVec renderer regression passed" );
	return 0;
}
