/* Model equivalence harness (#253): RE_RegisterModel with R_LoadMD3 and R_LoadMD4.
 *
 * Linked with one tree's real tr_model.c, q_shared.c and q_math.c. Each input
 * is registered by its own name, so RE_RegisterModel also reads its _1.md3 and
 * _2.md3 LODs as the engine does. R_FindShader is a stub that records each
 * request and answers with a shader per name, the default shader for names
 * with "noshader", the same way for both trees. For each model it prints the
 * handle, the console, the type, LOD slots and sizes, every converted hunk
 * copy byte for byte, and its frames, tags, surfaces (shaders, triangles, st,
 * vertexes and normals) or MD4 frames, bones, LODs and surfaces as separate
 * keys; then R_LerpTag for every tag of frame 0 (and a missing one) at frame
 * pairs inside, at and past both ends with several fractions, and
 * R_ModelBounds. A rejected model prints its handle 0 and the console. */
#include <stddef.h>
#include "tr_local.h"
#include "real_content_harness.h"

trGlobals_t tr;
glconfig_t glConfig;
refimport_t ri;

void Com_Memset( void *dest, const int value, const size_t count ) { memset( dest, value, count ); }
void Com_Memcpy( void *dest, const void *source, const size_t count ) { memcpy( dest, source, count ); }
void QDECL Com_Printf( const char *format, ... ) { va_list args; va_start( args, format ); RC_ConsoleVPrintf( format, args ); va_end( args ); }
void QDECL Com_Error( int level, const char *format, ... ) { va_list args; va_start( args, format ); RC_VError( level, format, args ); va_end( args ); }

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
static void *RendererHunk( int size, ha_pref preference ) { (void)preference; return RC_HunkAlloc( size ); }

/* RE_BeginRegistration's callees: tr_model.c links them, the loaders never call them */
void R_Init( void ) { RC_Fatal( "R_Init" ); }
void R_ClearFlares( void ) { RC_Fatal( "R_ClearFlares" ); }
void RE_ClearScene( void ) { RC_Fatal( "RE_ClearScene" ); }
void RE_StretchPic( float x, float y, float w, float h, float s1, float t1, float s2, float t2, qhandle_t shader ) {
	(void)x; (void)y; (void)w; (void)h; (void)s1; (void)t1; (void)s2; (void)t2; (void)shader;
	RC_Fatal( "RE_StretchPic" );
}

static int rc_syncs;
void R_SyncRenderThread( void ) { rc_syncs++; }

/* ---- shaders: one per name, requests hashed in order */
#define MAX_RC_SHADERS 1024
static shader_t rc_shaders[MAX_RC_SHADERS];
static int rc_numShaders, rc_numRequests;
static rcHash_t rc_requestHash;

shader_t *R_FindShader( const char *name, int lightmapIndex, qboolean mipRawImage ) {
	char clean[MAX_QPATH + 1], text[MAX_QPATH + 32];
	shader_t *shader;
	int i;

	/* a model's shader name need not be terminated in retail */
	memcpy( clean, name, MAX_QPATH );
	clean[MAX_QPATH] = 0;
	for ( i = 0 ; i < rc_numShaders ; i++ ) {
		if ( rc_shaders[i].lightmapIndex == lightmapIndex && !Q_stricmp( rc_shaders[i].name, clean ) ) break;
	}
	if ( i == rc_numShaders ) {
		if ( rc_numShaders == MAX_RC_SHADERS ) RC_Fatal( "too many shaders" );
		shader = &rc_shaders[rc_numShaders++];
		memset( shader, 0, sizeof( *shader ) );
		Q_strncpyz( shader->name, clean, sizeof( shader->name ) );
		shader->lightmapIndex = lightmapIndex;
		shader->index = i + 1;
		shader->defaultShader = strstr( clean, "noshader" ) != NULL;
	}
	snprintf( text, sizeof( text ), "%d %d %d %s", lightmapIndex, mipRawImage, i + 1, clean );
	RC_HashBytes( &rc_requestHash, text, strlen( text ) + 1 );
	rc_numRequests++;
	return &rc_shaders[i];
}

/* ---- hashing the loaded models: the hunk copy byte for byte (the file
 * formats have no pointers or padding), and its parts as separate keys so a
 * difference says where it is */
static void HashFloatBits( rcHash_t *hash, const float *values, int count ) { RC_HashFloats( hash, values, count ); }

static void PrintMD3( int lod, md3Header_t *header ) {
	rcHash_t hash;
	md3Frame_t *frame;
	md3Tag_t *tag;
	md3Surface_t *surface;
	int i, j;

	RC_PrintBytes( RC_Key( "md3.%d.bytes", lod ), header, RC_HunkBlockSize( header ) > 0 ? (size_t)RC_HunkBlockSize( header ) : 0 );
	RC_HashInit( &hash );
	RC_HashInt( &hash, header->ident );
	RC_HashInt( &hash, header->version );
	RC_HashBytes( &hash, header->name, MAX_QPATH );
	RC_HashInt( &hash, header->flags );
	RC_HashInt( &hash, header->ofsFrames );
	RC_HashInt( &hash, header->ofsTags );
	RC_HashInt( &hash, header->ofsSurfaces );
	RC_HashInt( &hash, header->ofsEnd );
	RC_Print( RC_Key( "md3.%d.header", lod ), "frames %d tags %d surfaces %d skins %d %016llx", header->numFrames,
		header->numTags, header->numSurfaces, header->numSkins, (unsigned long long)hash.value );

	RC_HashInit( &hash );
	frame = (md3Frame_t *)( (byte *)header + header->ofsFrames );
	for ( i = 0 ; i < header->numFrames ; i++, frame++ ) {
		HashFloatBits( &hash, frame->bounds[0], 6 );
		HashFloatBits( &hash, frame->localOrigin, 3 );
		RC_HashFloat( &hash, frame->radius );
		RC_HashBytes( &hash, frame->name, sizeof( frame->name ) );
	}
	RC_PrintHash( RC_Key( "md3.%d.frames", lod ), &hash );

	RC_HashInit( &hash );
	tag = (md3Tag_t *)( (byte *)header + header->ofsTags );
	for ( i = 0 ; i < header->numFrames * header->numTags ; i++, tag++ ) {
		RC_HashBytes( &hash, tag->name, MAX_QPATH );
		HashFloatBits( &hash, tag->origin, 3 );
		HashFloatBits( &hash, tag->axis[0], 9 );
	}
	RC_PrintHash( RC_Key( "md3.%d.tags", lod ), &hash );

	surface = (md3Surface_t *)( (byte *)header + header->ofsSurfaces );
	for ( i = 0 ; i < header->numSurfaces ; i++ ) {
		const md3Shader_t *shader = (const md3Shader_t *)( (byte *)surface + surface->ofsShaders );
		const md3Triangle_t *triangle = (const md3Triangle_t *)( (byte *)surface + surface->ofsTriangles );
		const md3St_t *st = (const md3St_t *)( (byte *)surface + surface->ofsSt );
		const md3XyzNormal_t *xyz = (const md3XyzNormal_t *)( (byte *)surface + surface->ofsXyzNormals );
		char name[MAX_QPATH + 1];

		RC_HashInit( &hash );
		RC_HashInt( &hash, surface->ident );
		RC_HashBytes( &hash, surface->name, MAX_QPATH );
		RC_HashInt( &hash, surface->flags );
		RC_HashInt( &hash, surface->numFrames );
		RC_HashInt( &hash, surface->ofsTriangles );
		RC_HashInt( &hash, surface->ofsShaders );
		RC_HashInt( &hash, surface->ofsSt );
		RC_HashInt( &hash, surface->ofsXyzNormals );
		RC_HashInt( &hash, surface->ofsEnd );
		memcpy( name, surface->name, MAX_QPATH );
		name[MAX_QPATH] = 0;
		for ( j = 0 ; name[j] ; j++ ) if ( name[j] == ' ' ) name[j] = '_';
		RC_Print( RC_Key( "md3.%d.surface.%d", lod, i ), "%s verts %d triangles %d shaders %d %016llx", name[0] ? name : "-",
			surface->numVerts, surface->numTriangles, surface->numShaders, (unsigned long long)hash.value );
		RC_HashInit( &hash );
		for ( j = 0 ; j < surface->numShaders ; j++ ) {
			RC_HashBytes( &hash, shader[j].name, MAX_QPATH );
			RC_HashInt( &hash, shader[j].shaderIndex );
		}
		RC_PrintHash( RC_Key( "md3.%d.surface.%d.shaders", lod, i ), &hash );
		RC_HashInit( &hash );
		for ( j = 0 ; j < surface->numTriangles ; j++ ) RC_HashInts( &hash, triangle[j].indexes, 3 );
		RC_PrintHash( RC_Key( "md3.%d.surface.%d.triangles", lod, i ), &hash );
		RC_HashInit( &hash );
		for ( j = 0 ; j < surface->numVerts ; j++ ) HashFloatBits( &hash, st[j].st, 2 );
		RC_PrintHash( RC_Key( "md3.%d.surface.%d.st", lod, i ), &hash );
		RC_HashInit( &hash );
		for ( j = 0 ; j < surface->numVerts * surface->numFrames ; j++ ) {
			RC_HashInt( &hash, xyz[j].xyz[0] );
			RC_HashInt( &hash, xyz[j].xyz[1] );
			RC_HashInt( &hash, xyz[j].xyz[2] );
		}
		RC_PrintHash( RC_Key( "md3.%d.surface.%d.xyz", lod, i ), &hash );
		RC_HashInit( &hash );
		for ( j = 0 ; j < surface->numVerts * surface->numFrames ; j++ ) RC_HashInt( &hash, xyz[j].normal );
		RC_PrintHash( RC_Key( "md3.%d.surface.%d.normals", lod, i ), &hash );
		surface = (md3Surface_t *)( (byte *)surface + surface->ofsEnd );
	}
}

static void PrintMD4( md4Header_t *header ) {
	rcHash_t hash;
	md4LOD_t *lod;
	int i, j, k, frameSize = (int)offsetof( md4Frame_t, bones ) + header->numBones * (int)sizeof( md4Bone_t );

	RC_PrintBytes( RC_Key( "md4.bytes" ), header, RC_HunkBlockSize( header ) > 0 ? (size_t)RC_HunkBlockSize( header ) : 0 );
	RC_HashInit( &hash );
	RC_HashInt( &hash, header->ident );
	RC_HashInt( &hash, header->version );
	RC_HashBytes( &hash, header->name, MAX_QPATH );
	RC_HashInt( &hash, header->ofsFrames );
	RC_HashInt( &hash, header->ofsLODs );
	RC_HashInt( &hash, header->ofsEnd );
	RC_Print( RC_Key( "md4.header" ), "frames %d bones %d lods %d %016llx", header->numFrames, header->numBones,
		header->numLODs, (unsigned long long)hash.value );
	/* on its own: nothing reads it, and retail left it unswapped on big-endian */
	RC_Print( RC_Key( "md4.boneNames" ), "%d", header->ofsBoneNames );

	RC_HashInit( &hash );
	for ( i = 0 ; i < header->numFrames ; i++ ) {
		const md4Frame_t *frame = (const md4Frame_t *)( (byte *)header + header->ofsFrames + i * frameSize );
		HashFloatBits( &hash, frame->bounds[0], 6 );
		HashFloatBits( &hash, frame->localOrigin, 3 );
		RC_HashFloat( &hash, frame->radius );
		for ( j = 0 ; j < header->numBones ; j++ ) HashFloatBits( &hash, frame->bones[j].matrix[0], 12 );
	}
	RC_PrintHash( RC_Key( "md4.frames" ), &hash );

	lod = (md4LOD_t *)( (byte *)header + header->ofsLODs );
	for ( i = 0 ; i < header->numLODs ; i++ ) {
		md4Surface_t *surface = (md4Surface_t *)( (byte *)lod + lod->ofsSurfaces );
		RC_Print( RC_Key( "md4.lod.%d", i ), "surfaces %d ofsSurfaces %d ofsEnd %d", lod->numSurfaces, lod->ofsSurfaces,
			lod->ofsEnd );
		for ( j = 0 ; j < lod->numSurfaces ; j++ ) {
			const md4Vertex_t *vertex = (const md4Vertex_t *)( (byte *)surface + surface->ofsVerts );
			const md4Triangle_t *triangle = (const md4Triangle_t *)( (byte *)surface + surface->ofsTriangles );
			const int *references = (const int *)( (byte *)surface + surface->ofsBoneReferences );
			RC_HashInit( &hash );
			RC_HashInt( &hash, surface->ident );
			RC_HashBytes( &hash, surface->name, MAX_QPATH );
			RC_HashBytes( &hash, surface->shader, MAX_QPATH );
			RC_HashInt( &hash, surface->shaderIndex );
			RC_HashInt( &hash, surface->ofsHeader );
			RC_HashInt( &hash, surface->numVerts );
			RC_HashInt( &hash, surface->ofsVerts );
			RC_HashInt( &hash, surface->numTriangles );
			RC_HashInt( &hash, surface->ofsTriangles );
			RC_HashInt( &hash, surface->numBoneReferences );
			RC_HashInt( &hash, surface->ofsBoneReferences );
			RC_HashInt( &hash, surface->ofsEnd );
			for ( k = 0 ; k < surface->numTriangles ; k++ ) RC_HashInts( &hash, triangle[k].indexes, 3 );
			RC_HashInts( &hash, references, surface->numBoneReferences );
			for ( k = 0 ; k < surface->numVerts ; k++ ) {
				int w;
				HashFloatBits( &hash, vertex->normal, 3 );
				HashFloatBits( &hash, vertex->texCoords, 2 );
				RC_HashInt( &hash, vertex->numWeights );
				for ( w = 0 ; w < vertex->numWeights ; w++ ) {
					RC_HashInt( &hash, vertex->weights[w].boneIndex );
					RC_HashFloat( &hash, vertex->weights[w].boneWeight );
					HashFloatBits( &hash, vertex->weights[w].offset, 3 );
				}
				vertex = (const md4Vertex_t *)&vertex->weights[vertex->numWeights];
			}
			RC_Print( RC_Key( "md4.lod.%d.surface.%d", i, j ), "verts %d triangles %d %016llx", surface->numVerts,
				surface->numTriangles, (unsigned long long)hash.value );
			surface = (md4Surface_t *)( (byte *)surface + surface->ofsEnd );
		}
		lod = (md4LOD_t *)( (byte *)lod + lod->ofsEnd );
	}
}

/* R_LerpTag for each tag of frame 0 and one that is not there, at frame pairs
 * in range, at the ends and past the last frame, which R_GetTag clamps, with
 * several fractions. Not negative frames: retail did not clamp those, and only
 * a caller's bug, not content, makes one. */
static void PrintTags( qhandle_t handle, const md3Header_t *header ) {
	static const float fractions[] = { 0.0f, 0.25f, 0.5f, 1.0f };
	int last = header ? header->numFrames - 1 : 0;
	int pairs[6][2];
	int numTags = header ? header->numTags : 0, i, p, f;

	pairs[0][0] = 0; pairs[0][1] = 0;
	pairs[1][0] = 0; pairs[1][1] = last;
	pairs[2][0] = last / 2; pairs[2][1] = last / 2 + 1;
	pairs[3][0] = last; pairs[3][1] = 0;
	pairs[4][0] = last; pairs[4][1] = last + 1;
	pairs[5][0] = last + 5; pairs[5][1] = last + 2;
	for ( i = 0 ; i <= numTags ; i++ ) {
		char name[MAX_QPATH + 1];
		rcHash_t hash;
		int found = 0;
		if ( i < numTags ) {
			const md3Tag_t *tag = (const md3Tag_t *)( (const byte *)header + header->ofsTags ) + i;
			memcpy( name, tag->name, MAX_QPATH );
			name[MAX_QPATH] = 0;
		} else {
			strcpy( name, "tag_not_in_this_model" );
		}
		RC_HashInit( &hash );
		for ( p = 0 ; p < 6 ; p++ ) {
			for ( f = 0 ; f < 4 ; f++ ) {
				orientation_t orientation;
				int result;
				memset( &orientation, 0x5a, sizeof( orientation ) );
				result = R_LerpTag( &orientation, handle, pairs[p][0], pairs[p][1], fractions[f], name );
				found += result != 0;
				RC_HashInt( &hash, result );
				HashFloatBits( &hash, orientation.origin, 3 );
				HashFloatBits( &hash, orientation.axis[0], 9 );
			}
		}
		for ( p = 0 ; name[p] ; p++ ) if ( name[p] == ' ' ) name[p] = '_';
		RC_Print( RC_Key( "lerptag.%d", i ), "%s found %d %016llx", name[0] ? name : "-", found,
			(unsigned long long)hash.value );
	}
}

static void PrintBounds( qhandle_t handle ) {
	vec3_t mins, maxs;
	rcHash_t hash;
	memset( mins, 0x5a, sizeof( mins ) );
	memset( maxs, 0x5a, sizeof( maxs ) );
	R_ModelBounds( handle, mins, maxs );
	RC_HashInit( &hash );
	HashFloatBits( &hash, mins, 3 );
	HashFloatBits( &hash, maxs, 3 );
	RC_Print( RC_Key( "bounds" ), "%.9g %.9g %.9g %.9g %.9g %.9g %016llx", mins[0], mins[1], mins[2], maxs[0], maxs[1],
		maxs[2], (unsigned long long)hash.value );
}

static void RunModel( const char *name ) {
	jmp_buf errorJump;
	qhandle_t handle;
	model_t *model;
	int i, j;

	snprintf( rc_prefix, sizeof( rc_prefix ), "model." );
	RC_HunkReset();
	RC_ConsoleReset();
	rc_openFiles = rc_syncs = rc_numShaders = rc_numRequests = 0;
	RC_HashInit( &rc_requestHash );
	memset( &tr, 0, sizeof( tr ) );
	R_ModelInit();

	rc_errorJump = &errorJump;
	if ( setjmp( errorJump ) ) {
		rc_errorJump = NULL;
		RC_Print( RC_Key( "register" ), "error %d", rc_errorLevel );
		RC_Print( RC_Key( "register.message" ), "%s", rc_errorText );
		RC_PrintConsole( "console" );
		return;
	}
	handle = RE_RegisterModel( name );
	rc_errorJump = NULL;
	RC_Print( RC_Key( "register" ), "%d", handle );
	RC_PrintConsole( "console" );
	model = tr.models[tr.numModels - 1];
	RC_Print( RC_Key( "shaders" ), "shaders %d requests %d %016llx", rc_numShaders, rc_numRequests,
		(unsigned long long)rc_requestHash.value );
	if ( !handle ) {
		/* what a MOD_BAD entry keeps besides its type is never used */
		RC_Print( RC_Key( "state" ), "models %d type %d files %d zone %d", tr.numModels, model->type, rc_openFiles,
			rc_zoneBlocks );
		return;
	}
	RC_Print( RC_Key( "state" ), "models %d type %d numLods %d dataSize %d files %d zone %d syncs %d", tr.numModels,
		model->type, model->numLods, model->dataSize, rc_openFiles, rc_zoneBlocks, rc_syncs );
	for ( i = 0 ; i < rc_numShaders ; i++ ) {
		RC_Print( RC_Key( "shader.%d", i + 1 ), "%d %s", rc_shaders[i].defaultShader, rc_shaders[i].name );
	}
	/* which file each LOD slot renders with, by the first slot that has it;
	 * R_ComputeLOD uses only the first numLods */
	{
		char slots[64];
		int length = 0;
		slots[0] = 0;
		for ( i = 0 ; i < model->numLods && i < MD3_MAX_LODS ; i++ ) {
			for ( j = 0 ; j < i && model->md3[j] != model->md3[i] ; j++ ) {}
			length += snprintf( slots + length, sizeof( slots ) - length, "%s%d", i ? " " : "",
				model->md3[i] ? j : -1 );
		}
		RC_Print( RC_Key( "lodslots" ), "%s md4 %d bmodel %d", slots, model->md4 != NULL, model->bmodel != NULL );
	}
	for ( i = 0 ; i < model->numLods && i < MD3_MAX_LODS ; i++ ) {
		for ( j = 0 ; j < i && model->md3[j] != model->md3[i] ; j++ ) {}
		if ( model->md3[i] && j == i ) PrintMD3( i, model->md3[i] );
	}
	if ( model->md4 ) PrintMD4( model->md4 );
	PrintTags( handle, model->md3[0] );
	PrintBounds( handle );
	/* a second registration answers from the cache, without reading files */
	i = rc_openFiles;
	RC_Print( RC_Key( "again" ), "%d models %d", RE_RegisterModel( name ), tr.numModels );
	if ( rc_openFiles != i ) RC_Fatal( "file count changed" );
	RC_PrintConsole( "console.again" );
}

int main( int argc, char **argv ) {
	int traces = 0, i;

	ri.Printf = RendererPrintf;
	ri.Error = RendererError;
	ri.Hunk_Alloc = RendererHunk;
	ri.Malloc = RC_ZoneAlloc;
	ri.Free = RC_ZoneFree;
	ri.FS_ReadFile = RC_ReadFile;
	ri.FS_FreeFile = RC_FreeFile;
	for ( i = RC_ParseArguments( argc, argv, &traces ) ; i < argc ; i++ ) {
		rc_input = argv[i];
		RunModel( argv[i] );
		rc_prefix[0] = 0;
		fflush( stdout );
	}
	return 0;
}
