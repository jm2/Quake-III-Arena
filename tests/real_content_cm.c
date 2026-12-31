/* Collision equivalence harness (#253): CM_LoadMap and the collision queries.
 *
 * Linked with one tree's real cm_load.c, cm_patch.c, cm_polylib.c, cm_test.c,
 * cm_trace.c, md4.c, q_shared.c and q_math.c, and only the FS/hunk/zone/cvar
 * stubs of real_content_harness.h. For each map it prints the checksum, the
 * counts, hashes of every loaded array (fields, not struct bytes, so private
 * additions such as cNode_t.parent don't count), every patch collide, seeded
 * point/box/capsule/step traces, contents, leaf and PVS queries, inline-model
 * traces and area connectivity. See tests/real_content_equivalence.py. */
#include "cm_local.h"
#include "cm_patch.h"
#include "real_content_harness.h"

/* ---- engine imports, identical for both trees */
void *Hunk_Alloc( int size, ha_pref preference ) { (void)preference; return RC_HunkAlloc( size ); }
int Hunk_MemoryRemaining( void ) { return RC_HUNK_BYTES - rc_hunkUsed; }
/* only the current tree calls this; the engine's non-debug cost */
int Hunk_AllocationSize( int size ) { return size < 0 || size > 0x7fffffff - 31 ? -1 : ( size + 31 ) & ~31; }
void *Z_Malloc( int size ) { return RC_ZoneAlloc( size ); }
void Z_Free( void *pointer ) { RC_ZoneFree( pointer ); }
int FS_ReadFile( const char *qpath, void **buffer ) { return RC_ReadFile( qpath, buffer ); }
void FS_FreeFile( void *buffer ) { RC_FreeFile( buffer ); }
cvar_t *Cvar_Get( const char *name, const char *value, int flags ) { return RC_CvarGet( name, value, flags ); }
void Com_Memset( void *dest, const int value, const size_t count ) { memset( dest, value, count ); }
void Com_Memcpy( void *dest, const void *source, const size_t count ) { memcpy( dest, source, count ); }
void QDECL Com_Printf( const char *format, ... ) { va_list args; va_start( args, format ); RC_ConsoleVPrintf( format, args ); va_end( args ); }
void QDECL Com_DPrintf( const char *format, ... ) { va_list args; va_start( args, format ); RC_ConsoleVPrintf( format, args ); va_end( args ); }
void QDECL Com_Error( int level, const char *format, ... ) { va_list args; va_start( args, format ); RC_VError( level, format, args ); va_end( args ); }
void BotDrawDebugPolygons( void (*drawPoly)(int color, int numPoints, float *points), int value ) { (void)drawPoly; (void)value; }

static int PlaneIndex( const cplane_t *plane, int count ) {
	if ( !plane ) return -1;
	if ( plane < cm.planes || plane >= cm.planes + count ) RC_Fatal( "plane pointer outside cm.planes" );
	return (int)( plane - cm.planes );
}

static void HashPlane( rcHash_t *hash, const cplane_t *plane ) {
	RC_HashFloats( hash, plane->normal, 3 );
	RC_HashFloat( hash, plane->dist );
	RC_HashInt( hash, plane->type );
	RC_HashInt( hash, plane->signbits );
}

static void HashTrace( rcHash_t *hash, const trace_t *trace ) {
	RC_HashInt( hash, trace->allsolid );
	RC_HashInt( hash, trace->startsolid );
	RC_HashFloat( hash, trace->fraction );
	RC_HashFloats( hash, trace->endpos, 3 );
	HashPlane( hash, &trace->plane );
	RC_HashInt( hash, trace->surfaceFlags );
	RC_HashInt( hash, trace->contents );
	RC_HashInt( hash, trace->entityNum );
}

/* The box hull CM_InitBoxHull adds after each loaded array is included. */
static void PrintStructures( void ) {
	rcHash_t hash;
	int i, j;

	RC_Print( "cm.counts", "shaders %d brushsides %d planes %d nodes %d leafs %d leafbrushes %d leafsurfaces %d "
		"submodels %d brushes %d clusters %d clusterbytes %d vised %d entitychars %d areas %d surfaces %d",
		cm.numShaders, cm.numBrushSides, cm.numPlanes, cm.numNodes, cm.numLeafs, cm.numLeafBrushes,
		cm.numLeafSurfaces, cm.numSubModels, cm.numBrushes, cm.numClusters, cm.clusterBytes, cm.vised,
		cm.numEntityChars, cm.numAreas, cm.numSurfaces );
	RC_Print( "cm.name", "%s", cm.name );

	RC_HashInit( &hash );
	for ( i = 0 ; i < cm.numShaders ; i++ ) {
		RC_HashBytes( &hash, cm.shaders[i].shader, MAX_QPATH );
		RC_HashInt( &hash, cm.shaders[i].surfaceFlags );
		RC_HashInt( &hash, cm.shaders[i].contentFlags );
	}
	RC_PrintHash( "cm.shaders", &hash );

	RC_HashInit( &hash );
	for ( i = 0 ; i < cm.numPlanes + 12 ; i++ ) HashPlane( &hash, &cm.planes[i] );
	RC_PrintHash( "cm.planes", &hash );

	RC_HashInit( &hash );
	for ( i = 0 ; i < cm.numNodes ; i++ ) {
		RC_HashInt( &hash, PlaneIndex( cm.nodes[i].plane, cm.numPlanes + 12 ) );
		RC_HashInts( &hash, cm.nodes[i].children, 2 );
	}
	RC_PrintHash( "cm.nodes", &hash );

	RC_HashInit( &hash );
	for ( i = 0 ; i < cm.numLeafs + 1 ; i++ ) {
		const cLeaf_t *leaf = &cm.leafs[i];
		RC_HashInt( &hash, leaf->cluster );
		RC_HashInt( &hash, leaf->area );
		RC_HashInt( &hash, leaf->firstLeafBrush );
		RC_HashInt( &hash, leaf->numLeafBrushes );
		RC_HashInt( &hash, leaf->firstLeafSurface );
		RC_HashInt( &hash, leaf->numLeafSurfaces );
	}
	RC_PrintHash( "cm.leafs", &hash );

	RC_HashInit( &hash );
	RC_HashInts( &hash, cm.leafbrushes, cm.numLeafBrushes + 1 );
	RC_PrintHash( "cm.leafbrushes", &hash );
	RC_HashInit( &hash );
	RC_HashInts( &hash, cm.leafsurfaces, cm.numLeafSurfaces );
	RC_PrintHash( "cm.leafsurfaces", &hash );

	/* submodel leafs index their own hunk lists through firstLeafBrush */
	RC_HashInit( &hash );
	for ( i = 0 ; i < cm.numSubModels ; i++ ) {
		const cmodel_t *model = &cm.cmodels[i];
		RC_HashFloats( &hash, model->mins, 3 );
		RC_HashFloats( &hash, model->maxs, 3 );
		RC_HashInt( &hash, model->leaf.cluster );
		RC_HashInt( &hash, model->leaf.area );
		RC_HashInt( &hash, model->leaf.numLeafBrushes );
		RC_HashInt( &hash, model->leaf.numLeafSurfaces );
		if ( i ) {
			RC_HashInts( &hash, cm.leafbrushes + model->leaf.firstLeafBrush, model->leaf.numLeafBrushes );
			RC_HashInts( &hash, cm.leafsurfaces + model->leaf.firstLeafSurface, model->leaf.numLeafSurfaces );
		}
	}
	RC_PrintHash( "cm.submodels", &hash );

	RC_HashInit( &hash );
	for ( i = 0 ; i < cm.numBrushes + 1 ; i++ ) {
		const cbrush_t *brush = &cm.brushes[i];
		RC_HashInt( &hash, brush->shaderNum );
		RC_HashInt( &hash, brush->contents );
		RC_HashFloats( &hash, brush->bounds[0], 3 );
		RC_HashFloats( &hash, brush->bounds[1], 3 );
		RC_HashInt( &hash, brush->numsides );
		RC_HashInt( &hash, brush->sides ? (int)( brush->sides - cm.brushsides ) : -1 );
		RC_HashInt( &hash, brush->checkcount );
	}
	RC_PrintHash( "cm.brushes", &hash );

	RC_HashInit( &hash );
	for ( i = 0 ; i < cm.numBrushSides + 6 ; i++ ) {
		RC_HashInt( &hash, PlaneIndex( cm.brushsides[i].plane, cm.numPlanes + 12 ) );
		RC_HashInt( &hash, cm.brushsides[i].surfaceFlags );
		RC_HashInt( &hash, cm.brushsides[i].shaderNum );
	}
	RC_PrintHash( "cm.brushsides", &hash );

	/* an unvised map has one row of 0xff, shared by every cluster */
	RC_PrintBytes( "cm.visibility", cm.visibility, cm.vised ? (size_t)cm.numClusters * cm.clusterBytes : (size_t)cm.clusterBytes );
	RC_PrintBytes( "cm.entities", cm.entityString, cm.numEntityChars );

	RC_HashInit( &hash );
	for ( i = 0 ; i < cm.numAreas ; i++ ) {
		RC_HashInt( &hash, cm.areas[i].floodnum );
		RC_HashInt( &hash, cm.areas[i].floodvalid );
	}
	RC_HashInts( &hash, cm.areaPortals, cm.numAreas * cm.numAreas );
	RC_HashInt( &hash, cm.floodvalid );
	RC_PrintHash( "cm.areas", &hash );

	/* every patch collide, with only the border entries each facet uses */
	for ( i = 0 ; i < cm.numSurfaces ; i++ ) {
		const cPatch_t *patch = cm.surfaces[i];
		const patchCollide_t *pc;
		if ( !patch ) continue;
		RC_HashInit( &hash );
		RC_HashInt( &hash, patch->checkcount );
		RC_HashInt( &hash, patch->surfaceFlags );
		RC_HashInt( &hash, patch->contents );
		pc = patch->pc;
		if ( pc ) {
			RC_HashFloats( &hash, pc->bounds[0], 3 );
			RC_HashFloats( &hash, pc->bounds[1], 3 );
			RC_HashInt( &hash, pc->numPlanes );
			for ( j = 0 ; j < pc->numPlanes ; j++ ) {
				RC_HashFloats( &hash, pc->planes[j].plane, 4 );
				RC_HashInt( &hash, pc->planes[j].signbits );
			}
			RC_HashInt( &hash, pc->numFacets );
			for ( j = 0 ; j < pc->numFacets ; j++ ) {
				const facet_t *facet = &pc->facets[j];
				int borders = facet->numBorders;
				if ( borders < 0 || borders > 4 + 6 + 16 ) RC_Fatal( "facet border count" );
				RC_HashInt( &hash, facet->surfacePlane );
				RC_HashInt( &hash, borders );
				RC_HashInts( &hash, facet->borderPlanes, borders );
				RC_HashInts( &hash, facet->borderInward, borders );
				RC_HashInts( &hash, (const int *)facet->borderNoAdjust, borders );
			}
		} else {
			RC_HashInt( &hash, -1 );
		}
		RC_Print( RC_Key( "cm.patch.%d", i ), "%d %d %016llx", pc ? pc->numPlanes : -1, pc ? pc->numFacets : -1,
			(unsigned long long)hash.value );
	}
}

static void RandomPoint( vec3_t point, const vec3_t mins, const vec3_t maxs ) {
	int i;
	for ( i = 0 ; i < 3 ; i++ ) point[i] = RC_RandomFloat( mins[i], maxs[i] );
}

static int RandomMask( void ) {
	/* the game's MASK_* sets (bg_public.h), and everything */
	static const int masks[] = { -1, CONTENTS_SOLID, CONTENTS_SOLID | CONTENTS_PLAYERCLIP | CONTENTS_BODY,
		CONTENTS_SOLID | CONTENTS_PLAYERCLIP, CONTENTS_WATER | CONTENTS_LAVA | CONTENTS_SLIME,
		CONTENTS_SOLID | CONTENTS_SLIME | CONTENTS_LAVA, CONTENTS_SOLID | CONTENTS_BODY | CONTENTS_CORPSE,
		CONTENTS_SOLID | CONTENTS_MONSTERCLIP, CONTENTS_FOG | CONTENTS_TRIGGER };
	return masks[RC_Random() % ( sizeof( masks ) / sizeof( masks[0] ) )];
}

static void RandomBox( vec3_t mins, vec3_t maxs ) {
	static const vec3_t playerMins = { -15, -15, -24 }, playerMaxs = { 15, 15, 32 };
	int i;
	if ( RC_Random() & 1 ) {
		VectorCopy( playerMins, mins );
		VectorCopy( playerMaxs, maxs );
		return;
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		mins[i] = -RC_RandomFloat( 0, 40 );
		maxs[i] = RC_RandomFloat( 0, 40 );
	}
}

/* Seeded point, box, capsule and short step traces through the world, 16
 * hash buckets per kind, plus point and box queries. */
static void PrintQueries( int traces ) {
	static const char *kinds[4] = { "point", "box", "capsule", "step" };
	vec3_t mins, maxs, start, end, boxMins, boxMaxs;
	rcHash_t buckets[4][16], hash;
	int hits[4] = { 0 }, startsolid[4] = { 0 }, allsolid[4] = { 0 };
	trace_t trace;
	int i, j, k, kind, perKind = traces / 4, list[64], lastLeaf, count, leaf;
	byte areaBits[MAX_MAP_AREA_BYTES];

	RC_Seed( rc_input );
	VectorCopy( cm.cmodels[0].mins, mins );
	VectorCopy( cm.cmodels[0].maxs, maxs );
	for ( i = 0 ; i < 3 ; i++ ) { mins[i] -= 64; maxs[i] += 64; }
	for ( kind = 0 ; kind < 4 ; kind++ ) for ( j = 0 ; j < 16 ; j++ ) RC_HashInit( &buckets[kind][j] );
	for ( kind = 0 ; kind < 4 ; kind++ ) {
		for ( i = 0 ; i < perKind ; i++ ) {
			int mask = RandomMask();
			RandomPoint( start, mins, maxs );
			if ( kind == 3 ) {
				for ( k = 0 ; k < 3 ; k++ ) end[k] = start[k] + ( ( RC_Random() & 3 ) ? RC_RandomFloat( -18, 18 ) : 0 );
				if ( !( RC_Random() & 7 ) ) VectorCopy( start, end );	/* a position test */
			} else {
				RandomPoint( end, mins, maxs );
			}
			if ( kind == 0 ) { VectorClear( boxMins ); VectorClear( boxMaxs ); }
			else RandomBox( boxMins, boxMaxs );
			memset( &trace, 0xa5, sizeof( trace ) );
			CM_BoxTrace( &trace, start, end, boxMins, boxMaxs, 0, mask, kind == 2 );
			HashTrace( &buckets[kind][i * 16 / ( perKind ? perKind : 1 )], &trace );
			hits[kind] += trace.fraction < 1;
			startsolid[kind] += trace.startsolid != 0;
			allsolid[kind] += trace.allsolid != 0;
		}
		for ( j = 0 ; j < 16 ; j++ ) RC_PrintHash( RC_Key( "cm.trace.%s.%02d", kinds[kind], j ), &buckets[kind][j] );
		/* so a reader can see the queries reach geometry */
		RC_Print( RC_Key( "cm.trace.%s.counts", kinds[kind] ), "traces %d hits %d startsolid %d allsolid %d",
			perKind, hits[kind], startsolid[kind], allsolid[kind] );
	}

	RC_HashInit( &hash );
	for ( i = 0 ; i < 4096 ; i++ ) {
		RandomPoint( start, mins, maxs );
		RC_HashInt( &hash, CM_PointContents( start, 0 ) );
		leaf = CM_PointLeafnum( start );
		RC_HashInt( &hash, leaf );
		RC_HashInt( &hash, CM_LeafCluster( leaf ) );
		RC_HashInt( &hash, CM_LeafArea( leaf ) );
	}
	RC_PrintHash( "cm.points", &hash );

	/* full lists, and the overflow convention of a short one */
	RC_HashInit( &hash );
	for ( i = 0 ; i < 2048 ; i++ ) {
		int size = ( i & 1 ) ? 64 : 4;
		RandomPoint( start, mins, maxs );
		for ( k = 0 ; k < 3 ; k++ ) {
			float extent = RC_RandomFloat( 0, ( i & 2 ) ? 512 : 48 );
			boxMins[k] = start[k] - extent;
			boxMaxs[k] = start[k] + RC_RandomFloat( 0, ( i & 2 ) ? 512 : 48 );
		}
		lastLeaf = 0x7eadbeef;
		count = CM_BoxLeafnums( boxMins, boxMaxs, list, size, &lastLeaf );
		RC_HashInt( &hash, count );
		RC_HashInts( &hash, list, count < size ? count : size );
		RC_HashInt( &hash, lastLeaf );
	}
	RC_PrintHash( "cm.boxleafs", &hash );

	RC_HashInit( &hash );
	for ( i = -1 ; i < cm.numClusters ; i++ ) RC_HashBytes( &hash, CM_ClusterPVS( i ), cm.clusterBytes );
	RC_PrintHash( "cm.pvs", &hash );
	RC_HashInit( &hash );
	for ( i = 0 ; i < cm.numLeafs ; i++ ) { RC_HashInt( &hash, CM_LeafCluster( i ) ); RC_HashInt( &hash, CM_LeafArea( i ) ); }
	RC_PrintHash( "cm.leafqueries", &hash );
	RC_Print( "cm.api", "clusters %d inlinemodels %d entitystring %d", CM_NumClusters(), CM_NumInlineModels(),
		(int)strlen( CM_EntityString() ) );

	/* inline models, moved and rotated as movers are */
	for ( i = 1 ; i < CM_NumInlineModels() ; i++ ) {
		clipHandle_t model = CM_InlineModel( i );
		vec3_t modelMins, modelMaxs, origin, angles;
		CM_ModelBounds( model, modelMins, modelMaxs );
		RC_HashInit( &hash );
		RC_HashFloats( &hash, modelMins, 3 );
		RC_HashFloats( &hash, modelMaxs, 3 );
		for ( j = 0 ; j < 256 ; j++ ) {
			vec3_t low, high;
			for ( k = 0 ; k < 3 ; k++ ) {
				low[k] = modelMins[k] - 96;
				high[k] = modelMaxs[k] + 96;
				origin[k] = ( j & 1 ) ? RC_RandomFloat( -64, 64 ) : 0;
				angles[k] = ( j & 2 ) ? RC_RandomFloat( -180, 180 ) : 0;
			}
			RandomPoint( start, low, high );
			RandomPoint( end, low, high );
			if ( j & 4 ) RandomBox( boxMins, boxMaxs );
			else { VectorClear( boxMins ); VectorClear( boxMaxs ); }
			memset( &trace, 0xa5, sizeof( trace ) );
			CM_TransformedBoxTrace( &trace, start, end, boxMins, boxMaxs, model, -1, origin, angles, ( j & 8 ) != 0 );
			HashTrace( &hash, &trace );
			RC_HashInt( &hash, CM_TransformedPointContents( start, model, origin, angles ) );
		}
		RC_PrintHash( RC_Key( "cm.model.%d", i ), &hash );
	}

	/* the temporary box model, traced as a box and as a capsule; a capsule
	 * temp model's handle is one CM_ClipHandleToModel rejects, in both trees
	 * (no game uses it), so only its handle is printed */
	RC_HashInit( &hash );
	for ( i = 0 ; i < 512 ; i++ ) {
		clipHandle_t model;
		vec3_t low = { -128, -128, -128 }, high = { 128, 128, 128 };
		RandomBox( boxMins, boxMaxs );
		model = CM_TempBoxModel( boxMins, boxMaxs, qfalse );
		RandomPoint( start, low, high );
		RandomPoint( end, low, high );
		RandomBox( boxMins, boxMaxs );
		memset( &trace, 0xa5, sizeof( trace ) );
		CM_TransformedBoxTrace( &trace, start, end, boxMins, boxMaxs, model, -1, vec3_origin, vec3_origin, i & 1 );
		HashTrace( &hash, &trace );
		RC_HashInt( &hash, CM_PointContents( start, model ) );
	}
	RC_Print( "cm.tempbox.handles", "%d %d", CM_TempBoxModel( boxMins, boxMaxs, qfalse ),
		CM_TempBoxModel( boxMins, boxMaxs, qtrue ) );
	RC_PrintHash( "cm.tempbox", &hash );

	/* areas: closed, then portals opened in a seeded order, then closed again */
	if ( cm.numAreas > 0 ) {
		int areas = cm.numAreas, opened[64][2], numOpened = 0;
		for ( k = 0 ; k < 3 ; k++ ) {
			RC_HashInit( &hash );
			for ( i = 0 ; i < areas ; i++ ) {
				for ( j = 0 ; j < areas ; j++ ) RC_HashInt( &hash, CM_AreasConnected( i, j ) );
				memset( areaBits, 0xa5, sizeof( areaBits ) );
				RC_HashInt( &hash, CM_WriteAreaBits( areaBits, i ) );
				RC_HashBytes( &hash, areaBits, sizeof( areaBits ) );
			}
			RC_PrintHash( RC_Key( "cm.areaconnect.%d", k ), &hash );
			if ( k == 0 ) {
				for ( numOpened = 0 ; numOpened < 64 ; numOpened++ ) {
					opened[numOpened][0] = RC_Random() % areas;
					opened[numOpened][1] = RC_Random() % areas;
					CM_AdjustAreaPortalState( opened[numOpened][0], opened[numOpened][1], qtrue );
				}
			} else if ( k == 1 ) {
				for ( i = 0 ; i < numOpened ; i++ ) CM_AdjustAreaPortalState( opened[i][0], opened[i][1], qfalse );
			}
		}
	}
}

static void RunMap( const char *name, int traces ) {
	jmp_buf errorJump;
	int checksum = 0x5eed;
	static volatile int loaded;

	RC_HunkReset();
	RC_ConsoleReset();
	rc_openFiles = 0;
	loaded = 0;
	rc_errorJump = &errorJump;
	if ( setjmp( errorJump ) ) {
		rc_errorJump = NULL;
		/* a rejection, or an error from a query of a loaded map */
		RC_Print( loaded ? "cm.queryerror" : "cm.load", "error %d", rc_errorLevel );
		RC_Print( loaded ? "cm.queryerror.message" : "cm.load.message", "%s", rc_errorText );
		RC_Print( loaded ? "cm.queryfiles" : "cm.files", "%d", rc_openFiles );
		RC_PrintConsole( loaded ? "cm.queryconsole" : "cm.console" );
		return;
	}
	CM_LoadMap( name, qfalse, &checksum );
	loaded = 1;
	RC_Print( "cm.load", "ok" );
	RC_Print( "cm.checksum", "%08x", (unsigned)checksum );
	RC_Print( "cm.files", "%d", rc_openFiles );
	RC_PrintConsole( "cm.console" );
	PrintStructures();
	PrintQueries( traces );
	RC_PrintConsole( "cm.queryconsole" );
	rc_errorJump = NULL;
}

int main( int argc, char **argv ) {
	int traces = 80000, i;
	for ( i = RC_ParseArguments( argc, argv, &traces ) ; i < argc ; i++ ) {
		rc_input = argv[i];
		RunMap( argv[i], traces );
		fflush( stdout );
	}
	return 0;
}
