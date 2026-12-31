/* Renderer world equivalence harness (#253): RE_LoadWorldMap.
 *
 * Linked with one tree's real tr_bsp.c, tr_curve.c, q_shared.c and q_math.c.
 * The renderer imports are stubs that record what the loader asks for:
 * R_CreateImage hashes each upload's pixels, R_FindShader hashes the requests
 * in order and R_RemapShader keeps each remap. R_FindShader answers with a
 * shader per name and lightmap index, the default shader for names with
 * "noshader", a sky for names with "sky", and fog parameters made from the
 * name, the same way for both trees. Each map loads at the overbright
 * settings r_mapOverBrightBits/tr.overbrightBits 2/1, 1/1, 2/0, 1/0 and 0/0,
 * and with r_vertexLight. For each it prints the lightmap uploads, the shaders
 * and requests, planes, nodes and leafs, mark surfaces, every surface, fogs,
 * brush models, visibility, the entity string, the light grid and the
 * lightmap slots.
 *
 * The world's dataSize grows with srfGridMesh_t's private LOD fields, so the
 * hunk is reported as the bytes outside grid structures plus each grid's
 * allocation less its structure, which must both be unchanged. Stub
 * allocations stay off the hunk, so it holds only the loader's own. */
#include "tr_local.h"
#include "real_content_harness.h"

trGlobals_t tr;
glconfig_t glConfig;
refimport_t ri;
cvar_t *r_vertexLight, *r_lightmap, *r_mapOverBrightBits, *r_singleShader, *r_fullbright, *r_subdivisions;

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

/* ---- recorded imports */
#define MAX_RC_SHADERS 4096
#define MAX_RC_IMAGES 512
#define MAX_RC_REMAPS 256
static shader_t rc_shaders[MAX_RC_SHADERS], rc_defaultShader;
static int rc_numShaders;
static rcHash_t rc_requestHash;
static char rc_remaps[MAX_RC_REMAPS][200];
static int rc_numRequests, rc_numRemaps, rc_syncs;
static image_t rc_images[MAX_RC_IMAGES];
static char rc_imageLines[MAX_RC_IMAGES][200];
static int rc_numImages;
static model_t rc_models[MAX_MOD_KNOWN];

/* Every shader request, in order, goes into one hash: a real map makes one per
 * surface. The shaders they made are printed one by one, and so are remaps. */
static void LogRequest( const char *format, ... ) {
	char text[200];
	va_list args;
	va_start( args, format );
	vsnprintf( text, sizeof( text ), format, args );
	va_end( args );
	RC_HashBytes( &rc_requestHash, text, strlen( text ) + 1 );
	rc_numRequests++;
}

shader_t *R_FindShader( const char *name, int lightmapIndex, qboolean mipRawImage ) {
	char clean[MAX_QPATH + 1];
	shader_t *shader;
	rcHash_t hash;
	int i;

	/* a BSP name need not be terminated */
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
		shader->isSky = strstr( clean, "sky" ) != NULL;
		RC_HashInit( &hash );
		RC_HashBytes( &hash, clean, strlen( clean ) );
		shader->fogParms.color[0] = ( hash.value & 255 ) / 255.0f;
		shader->fogParms.color[1] = ( ( hash.value >> 8 ) & 255 ) / 255.0f;
		shader->fogParms.color[2] = ( ( hash.value >> 16 ) & 255 ) / 255.0f;
		shader->fogParms.depthForOpaque = ( ( hash.value >> 24 ) & 1023 ) - 64.0f;
	}
	LogRequest( "%d %d %d %s", lightmapIndex, mipRawImage, i + 1, clean );
	return &rc_shaders[i];
}

void R_RemapShader( const char *oldShader, const char *newShader, const char *timeOffset ) {
	if ( rc_numRemaps == MAX_RC_REMAPS ) RC_Fatal( "too many remaps" );
	snprintf( rc_remaps[rc_numRemaps++], sizeof( rc_remaps[0] ), "%s %s %s", oldShader, newShader, timeOffset );
}

void R_SyncRenderThread( void ) { rc_syncs++; }

image_t *R_CreateImage( const char *name, const byte *pic, int width, int height, qboolean mipmap,
		qboolean allowPicmip, int wrapClampMode ) {
	image_t *image;
	rcHash_t hash;
	if ( rc_numImages == MAX_RC_IMAGES ) RC_Fatal( "too many images" );
	if ( width < 0 || height < 0 || width > 4096 || height > 4096 ) RC_Fatal( "image dimensions" );
	RC_HashInit( &hash );
	RC_HashBytes( &hash, pic, (size_t)width * height * 4 );
	snprintf( rc_imageLines[rc_numImages], sizeof( rc_imageLines[0] ), "%s %dx%d mipmap %d picmip %d wrap %d %016llx",
		name, width, height, mipmap, allowPicmip, wrapClampMode, (unsigned long long)hash.value );
	image = &rc_images[rc_numImages];
	memset( image, 0, sizeof( *image ) );
	Q_strncpyz( image->imgName, name, sizeof( image->imgName ) );
	image->width = width;
	image->height = height;
	rc_numImages++;
	return image;
}

/* As tr_model.c's, which is the same in both trees, but off the hunk. */
model_t *R_AllocModel( void ) {
	model_t *model;
	if ( tr.numModels == MAX_MOD_KNOWN ) return NULL;
	model = &rc_models[tr.numModels];
	memset( model, 0, sizeof( *model ) );
	model->index = tr.numModels;
	tr.models[tr.numModels] = model;
	tr.numModels++;
	return model;
}

/* ---- hashing the loaded world */
static void HashPlane( rcHash_t *hash, const cplane_t *plane ) {
	RC_HashFloats( hash, plane->normal, 3 );
	RC_HashFloat( hash, plane->dist );
	RC_HashInt( hash, plane->type );
	RC_HashInt( hash, plane->signbits );
}

static void HashVerts( rcHash_t *hash, const drawVert_t *verts, int count ) {
	int i;
	for ( i = 0 ; i < count ; i++ ) {
		RC_HashFloats( hash, verts[i].xyz, 3 );
		RC_HashFloats( hash, verts[i].st, 2 );
		RC_HashFloats( hash, verts[i].lightmap, 2 );
		RC_HashFloats( hash, verts[i].normal, 3 );
		RC_HashBytes( hash, verts[i].color, 4 );
	}
}

/* Retail R_StitchPatches read one float past a zone LOD array, usually the
 * zone's ZONEID; master reads 0 there (1a3a69d). Hash those entries as 0 and
 * count them in their own key, so that change is visible on its own. */
static int HashLodErrors( rcHash_t *hash, const float *errors, int count, int *nonzero ) {
	int i, zoneid = 0;
	uint32_t bits;
	*nonzero = 0;
	for ( i = 0 ; i < count ; i++ ) {
		memcpy( &bits, &errors[i], 4 );
		if ( bits == RC_ZONEID ) { zoneid++; bits = 0; }
		if ( bits ) *nonzero = 1;
		RC_HashU32( hash, bits );
	}
	return zoneid;
}

static int SurfaceIndex( const world_t *world, const msurface_t *surface ) {
	if ( surface < world->surfaces || surface >= world->surfaces + world->numsurfaces ) RC_Fatal( "surface pointer" );
	return (int)( surface - world->surfaces );
}

static int NodeIndex( const world_t *world, const mnode_t *node ) {
	if ( !node ) return -1;
	if ( node < world->nodes || node >= world->nodes + world->numnodes ) RC_Fatal( "node pointer" );
	return (int)( node - world->nodes );
}

static void PrintSurfaces( const world_t *world, int *gridRounded, int *gridPayload, int *grids ) {
	int i, j, zoneid, nonzero, size;
	rcHash_t hash, lod;

	for ( i = 0 ; i < world->numsurfaces ; i++ ) {
		const msurface_t *surface = &world->surfaces[i];
		surfaceType_t type = *surface->data;
		RC_HashInit( &hash );
		RC_HashInt( &hash, surface->viewCount );
		RC_HashInt( &hash, surface->shader ? surface->shader->index : -1 );
		RC_HashInt( &hash, type );
		if ( type != SF_FLARE ) RC_HashInt( &hash, surface->fogIndex );
		switch ( type ) {
		case SF_FACE: {
			const srfSurfaceFace_t *face = (const srfSurfaceFace_t *)surface->data;
			HashPlane( &hash, &face->plane );
			RC_HashInts( &hash, face->dlightBits, SMP_FRAMES );
			RC_HashInt( &hash, face->numPoints );
			RC_HashInt( &hash, face->numIndices );
			/* not ofsIndices, which follows the host's struct layout; slot 7
			 * holds the color as bytes */
			for ( j = 0 ; j < face->numPoints ; j++ ) {
				RC_HashFloats( &hash, face->points[j], 7 );
				RC_HashBytes( &hash, &face->points[j][7], 4 );
			}
			RC_HashInts( &hash, (const int *)( (const byte *)face + face->ofsIndices ), face->numIndices );
			RC_Print( RC_Key( "surface.%d", i ), "face %d %d %016llx", face->numPoints, face->numIndices,
				(unsigned long long)hash.value );
			break;
		}
		case SF_GRID: {
			const srfGridMesh_t *grid = (const srfGridMesh_t *)surface->data;
			RC_HashInts( &hash, grid->dlightBits, SMP_FRAMES );
			RC_HashFloats( &hash, grid->meshBounds[0], 6 );
			RC_HashFloats( &hash, grid->localOrigin, 3 );
			RC_HashFloat( &hash, grid->meshRadius );
			RC_HashFloats( &hash, grid->lodOrigin, 3 );
			RC_HashFloat( &hash, grid->lodRadius );
			RC_HashInt( &hash, grid->lodFixed );
			RC_HashInt( &hash, grid->lodStitched );
			RC_HashInt( &hash, grid->width );
			RC_HashInt( &hash, grid->height );
			HashVerts( &hash, grid->verts, grid->width * grid->height );
			RC_Print( RC_Key( "surface.%d", i ), "grid %dx%d %016llx", grid->width, grid->height,
				(unsigned long long)hash.value );
			RC_HashInit( &lod );
			zoneid = HashLodErrors( &lod, grid->widthLodError, grid->width, &nonzero );
			RC_PrintHash( RC_Key( "surface.%d.widthLodError", i ), &lod );
			RC_HashInit( &lod );
			zoneid += HashLodErrors( &lod, grid->heightLodError, grid->height, &nonzero );
			/* retail left this hunk copy all zero (60b8909) */
			if ( nonzero ) RC_PrintHash( RC_Key( "surface.%d.heightLodError", i ), &lod );
			else RC_Print( RC_Key( "surface.%d.heightLodError", i ), "zero" );
			RC_Print( RC_Key( "surface.%d.lodError.zoneid", i ), "%d", zoneid );
			size = RC_HunkBlockSize( grid );
			if ( size < (int)sizeof( srfGridMesh_t ) ) RC_Fatal( "grid outside the hunk" );
			*gridRounded += ( size + 31 ) & ~31;
			*gridPayload += size - (int)sizeof( srfGridMesh_t );
			( *grids )++;
			break;
		}
		case SF_TRIANGLES: {
			const srfTriangles_t *triangles = (const srfTriangles_t *)surface->data;
			RC_HashInts( &hash, triangles->dlightBits, SMP_FRAMES );
			RC_HashFloats( &hash, triangles->bounds[0], 6 );
			RC_HashFloats( &hash, triangles->localOrigin, 3 );
			RC_HashFloat( &hash, triangles->radius );
			RC_HashInt( &hash, triangles->numIndexes );
			RC_HashInts( &hash, triangles->indexes, triangles->numIndexes );
			RC_HashInt( &hash, triangles->numVerts );
			HashVerts( &hash, triangles->verts, triangles->numVerts );
			RC_Print( RC_Key( "surface.%d", i ), "triangles %d %d %016llx", triangles->numVerts, triangles->numIndexes,
				(unsigned long long)hash.value );
			break;
		}
		case SF_FLARE: {
			const srfFlare_t *flare = (const srfFlare_t *)surface->data;
			RC_HashFloats( &hash, flare->origin, 3 );
			RC_HashFloats( &hash, flare->normal, 3 );
			RC_HashFloats( &hash, flare->color, 3 );
			RC_Print( RC_Key( "surface.%d", i ), "flare %016llx", (unsigned long long)hash.value );
			/* retail gives q3dm17's flares a fog past the array; master clamps (cdcf1280) */
			RC_Print( RC_Key( "surface.%d.fogIndex", i ), "%d", surface->fogIndex );
			break;
		}
		default:
			RC_Print( RC_Key( "surface.%d", i ), "type %d %016llx", type, (unsigned long long)hash.value );
			break;
		}
	}
}

static void PrintWorld( void ) {
	const world_t *world = tr.world;
	rcHash_t hash;
	int i, gridRounded = 0, gridPayload = 0, grids = 0, clusters = 0, points;

	RC_Print( RC_Key( "name" ), "%s %s", world->name, world->baseName );
	RC_Print( RC_Key( "counts" ), "shaders %d planes %d nodes %d decisionnodes %d surfaces %d marksurfaces %d fogs %d "
		"clusters %d clusterbytes %d lightmaps %d models %d", world->numShaders, world->numplanes, world->numnodes,
		world->numDecisionNodes, world->numsurfaces, world->nummarksurfaces, world->numfogs, world->numClusters,
		world->clusterBytes, tr.numLightmaps, tr.numModels );

	RC_HashInit( &hash );
	for ( i = 0 ; i < world->numShaders ; i++ ) {
		RC_HashBytes( &hash, world->shaders[i].shader, MAX_QPATH );
		RC_HashInt( &hash, world->shaders[i].surfaceFlags );
		RC_HashInt( &hash, world->shaders[i].contentFlags );
	}
	RC_PrintHash( RC_Key( "shaders" ), &hash );

	/* R_LoadPlanes allocates two per plane but loads one */
	RC_HashInit( &hash );
	for ( i = 0 ; i < world->numplanes ; i++ ) HashPlane( &hash, &world->planes[i] );
	RC_PrintHash( RC_Key( "planes" ), &hash );

	RC_HashInit( &hash );
	for ( i = 0 ; i < world->numnodes ; i++ ) {
		const mnode_t *node = &world->nodes[i];
		RC_HashInt( &hash, node->contents );
		RC_HashInt( &hash, node->visframe );
		RC_HashFloats( &hash, node->mins, 3 );
		RC_HashFloats( &hash, node->maxs, 3 );
		RC_HashInt( &hash, NodeIndex( world, node->parent ) );
		if ( node->contents == CONTENTS_NODE ) {
			RC_HashInt( &hash, (int)( node->plane - world->planes ) );
			RC_HashInt( &hash, NodeIndex( world, node->children[0] ) );
			RC_HashInt( &hash, NodeIndex( world, node->children[1] ) );
		} else {
			RC_HashInt( &hash, node->cluster );
			RC_HashInt( &hash, node->area );
			RC_HashInt( &hash, (int)( node->firstmarksurface - world->marksurfaces ) );
			RC_HashInt( &hash, node->nummarksurfaces );
			if ( node->cluster >= clusters ) clusters = node->cluster + 1;
		}
	}
	RC_PrintHash( RC_Key( "nodes" ), &hash );

	RC_HashInit( &hash );
	for ( i = 0 ; i < world->nummarksurfaces ; i++ ) RC_HashInt( &hash, SurfaceIndex( world, world->marksurfaces[i] ) );
	RC_PrintHash( RC_Key( "marksurfaces" ), &hash );

	PrintSurfaces( world, &gridRounded, &gridPayload, &grids );

	RC_HashInit( &hash );
	for ( i = 0 ; i < world->numfogs ; i++ ) {
		const fog_t *fog = &world->fogs[i];
		RC_HashInt( &hash, fog->originalBrushNumber );
		RC_HashFloats( &hash, fog->bounds[0], 6 );
		RC_HashBytes( &hash, &fog->colorInt, 4 );
		RC_HashFloat( &hash, fog->tcScale );
		RC_HashFloats( &hash, fog->parms.color, 3 );
		RC_HashFloat( &hash, fog->parms.depthForOpaque );
		RC_HashInt( &hash, fog->hasSurface );
		RC_HashFloats( &hash, fog->surface, 4 );
	}
	RC_PrintHash( RC_Key( "fogs" ), &hash );

	RC_HashInit( &hash );
	for ( i = 1 ; i < tr.numModels ; i++ ) {
		const model_t *model = tr.models[i];
		const bmodel_t *bmodel = model->bmodel;
		RC_HashBytes( &hash, model->name, strlen( model->name ) + 1 );
		RC_HashInt( &hash, model->type );
		RC_HashInt( &hash, model->index );
		RC_HashInt( &hash, model->dataSize );
		if ( bmodel ) {
			RC_HashInt( &hash, (int)( bmodel - world->bmodels ) );
			RC_HashFloats( &hash, bmodel->bounds[0], 6 );
			RC_HashInt( &hash, bmodel->numSurfaces ? SurfaceIndex( world, bmodel->firstSurface ) : -1 );
			RC_HashInt( &hash, bmodel->numSurfaces );
		}
	}
	RC_PrintHash( RC_Key( "bmodels" ), &hash );

	RC_PrintBytes( RC_Key( "vis" ), world->vis, world->vis ? (size_t)world->numClusters * world->clusterBytes : 0 );
	/* sized from the leaf clusters, before the vis lump's count replaced them */
	RC_PrintBytes( RC_Key( "novis" ), world->novis, ( clusters + 63 ) & ~63 );
	RC_PrintBytes( RC_Key( "entities" ), world->entityString, world->entityString ? strlen( world->entityString ) : 0 );
	RC_Print( RC_Key( "entityparse" ), "%d", world->entityParsePoint && world->entityString ?
		(int)( world->entityParsePoint - world->entityString ) : -1 );

	RC_HashInit( &hash );
	RC_HashFloats( &hash, world->lightGridOrigin, 3 );
	RC_HashFloats( &hash, world->lightGridSize, 3 );
	RC_HashFloats( &hash, world->lightGridInverseSize, 3 );
	RC_HashInts( &hash, world->lightGridBounds, 3 );
	RC_PrintHash( RC_Key( "lightgrid" ), &hash );
	points = world->lightGridBounds[0] * world->lightGridBounds[1] * world->lightGridBounds[2];
	if ( world->lightGridData ) RC_PrintBytes( RC_Key( "lightgriddata" ), world->lightGridData, (size_t)points * 8 );
	else RC_Print( RC_Key( "lightgriddata" ), "none" );

	RC_HashInit( &hash );
	for ( i = 0 ; i < tr.numLightmaps ; i++ ) RC_HashInt( &hash, tr.lightmaps[i] ? (int)( tr.lightmaps[i] - rc_images ) : -1 );
	RC_Print( RC_Key( "lightmapslots" ), "%d %016llx", tr.numLightmaps, (unsigned long long)hash.value );
	RC_HashInit( &hash );
	RC_HashFloats( &hash, tr.sunDirection, 3 );
	RC_PrintHash( RC_Key( "sun" ), &hash );

	/* structures with pointers make this one differ between hosts */
	RC_Print( RC_Key( "hunk.outsideGrids" ), "%d", world->dataSize - gridRounded );
	RC_Print( RC_Key( "hunk.gridPayload" ), "%d grids %d", gridPayload, grids );
}

static void PrintRequests( void ) {
	int i;
	for ( i = 0 ; i < rc_numImages ; i++ ) RC_Print( RC_Key( "image.%d", i ), "%s", rc_imageLines[i] );
	for ( i = 0 ; i < rc_numShaders ; i++ ) {
		RC_Print( RC_Key( "shader.%d", i + 1 ), "%d %s", rc_shaders[i].lightmapIndex, rc_shaders[i].name );
	}
	for ( i = 0 ; i < rc_numRemaps ; i++ ) RC_Print( RC_Key( "remap.%d", i ), "%s", rc_remaps[i] );
	RC_Print( RC_Key( "requests" ), "images %d shaders %d requests %d %016llx remaps %d syncs %d", rc_numImages,
		rc_numShaders, rc_numRequests, (unsigned long long)rc_requestHash.value, rc_numRemaps, rc_syncs );
}

static const struct {
	const char *name;
	const char *mapOverBrightBits;
	int overbrightBits;
	const char *vertexLight;
} variants[] = {
	{ "ob2-1", "2", 1, "0" },
	{ "ob1-1", "1", 1, "0" },
	{ "ob2-0", "2", 0, "0" },
	{ "ob1-0", "1", 0, "0" },
	{ "ob0-0", "0", 0, "0" },
	{ "vertex", "2", 1, "1" },
};

static void RunVariant( const char *name, int variant ) {
	jmp_buf errorJump;

	snprintf( rc_prefix, sizeof( rc_prefix ), "world.%s.", variants[variant].name );
	RC_HunkReset();
	RC_ConsoleReset();
	rc_openFiles = 0;
	rc_numShaders = rc_numRequests = rc_numRemaps = rc_syncs = rc_numImages = 0;
	RC_HashInit( &rc_requestHash );
	memset( &tr, 0, sizeof( tr ) );
	memset( &glConfig, 0, sizeof( glConfig ) );
	tr.overbrightBits = variants[variant].overbrightBits;
	tr.identityLight = 1.0f / ( 1 << tr.overbrightBits );
	tr.identityLightByte = 255 * tr.identityLight;
	/* R_ModelInit's default model, and tr_shader.c's default shader */
	tr.numModels = 1;
	tr.models[0] = &rc_models[0];
	memset( &rc_defaultShader, 0, sizeof( rc_defaultShader ) );
	Q_strncpyz( rc_defaultShader.name, "<default>", sizeof( rc_defaultShader.name ) );
	rc_defaultShader.defaultShader = qtrue;
	tr.defaultShader = &rc_defaultShader;
	RC_SetCvar( "r_mapOverBrightBits", variants[variant].mapOverBrightBits );
	RC_SetCvar( "r_vertexLight", variants[variant].vertexLight );

	rc_errorJump = &errorJump;
	if ( setjmp( errorJump ) ) {
		rc_errorJump = NULL;
		RC_Print( RC_Key( "load" ), "error %d", rc_errorLevel );
		RC_Print( RC_Key( "load.message" ), "%s", rc_errorText );
		RC_Print( RC_Key( "state" ), "worldMapLoaded %d world %d files %d zone %d", tr.worldMapLoaded, tr.world != NULL,
			rc_openFiles, rc_zoneBlocks );
		PrintRequests();
		RC_PrintConsole( "console" );
		return;
	}
	RE_LoadWorldMap( name );
	rc_errorJump = NULL;
	RC_Print( RC_Key( "load" ), "ok" );
	RC_Print( RC_Key( "state" ), "worldMapLoaded %d world %d files %d zone %d", tr.worldMapLoaded, tr.world != NULL,
		rc_openFiles, rc_zoneBlocks );
	PrintRequests();
	RC_PrintConsole( "console" );
	if ( tr.world ) PrintWorld();
}

int main( int argc, char **argv ) {
	int traces = 0, i, variant;

	ri.Printf = RendererPrintf;
	ri.Error = RendererError;
	ri.Hunk_Alloc = RendererHunk;
	ri.Malloc = RC_ZoneAlloc;
	ri.Free = RC_ZoneFree;
	ri.FS_ReadFile = RC_ReadFile;
	ri.FS_FreeFile = RC_FreeFile;
	/* tr_init.c's defaults */
	r_mapOverBrightBits = RC_CvarGet( "r_mapOverBrightBits", "2", 0 );
	r_vertexLight = RC_CvarGet( "r_vertexLight", "0", 0 );
	r_lightmap = RC_CvarGet( "r_lightmap", "0", 0 );
	r_singleShader = RC_CvarGet( "r_singleShader", "0", 0 );
	r_fullbright = RC_CvarGet( "r_fullbright", "0", 0 );
	r_subdivisions = RC_CvarGet( "r_subdivisions", "4", 0 );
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
