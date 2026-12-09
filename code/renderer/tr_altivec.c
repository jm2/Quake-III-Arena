/*
===========================================================================
This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// tr_altivec.c -- the renderer's busiest vertex loops for a G4
//
// Vertexes go four at a time, so up to three past the last are read, and written
// in the results. There is room: SHADER_MAX_VERTEXES is a multiple of four. The
// vertex arrays all have to be at multiples of 16.

#include "tr_local.h"

#ifdef Q3_ALTIVEC

#include "../qcommon/q_altivec.h"

#define	VEC_SPLAT( x )	{ ( x ), ( x ), ( x ), ( x ) }

/*
=================
VecLoadXyz

Four vertexes, as a vector each of their x, y and z
=================
*/
static ID_INLINE void VecLoadXyz( const vec4_t *in, vecFloat_t *x, vecFloat_t *y, vecFloat_t *z ) {
	const vecFloat_t	*v = (const vecFloat_t *)in;
	const vecFloat_t	xy02 = vec_mergeh( v[0], v[2] );
	const vecFloat_t	xy13 = vec_mergeh( v[1], v[3] );
	const vecFloat_t	z02 = vec_mergel( v[0], v[2] );
	const vecFloat_t	z13 = vec_mergel( v[1], v[3] );

	*x = vec_mergeh( xy02, xy13 );
	*y = vec_mergel( xy02, xy13 );
	*z = vec_mergeh( z02, z13 );
}

/*
=================
VecColors

Four opaque colors, from their red, green and blue. opaque is anything from
255 up.
=================
*/
static ID_INLINE vecUInt_t VecColors( vecFloat_t red, vecFloat_t green, vecFloat_t blue, vecInt_t opaque ) {
	vecByte_t			bytes;

	// the four reds, then the greens, blues and alphas
	bytes = vec_packsu( vec_packsu( vec_cts( red, 0 ), vec_cts( green, 0 ) ),
		vec_packsu( vec_cts( blue, 0 ), opaque ) );
	// a red and a blue in turn, then a green and an alpha
	bytes = vec_mergeh( bytes, vec_sld( bytes, bytes, 8 ) );
	// a red, green, blue and alpha in turn
	return (vecUInt_t)vec_mergeh( bytes, vec_sld( bytes, bytes, 8 ) );
}

/*
=================
R_LerpMeshXyz_AltiVec

The positions of LerpMeshVertexes, two at a time. Their unused fourth floats are
overwritten.
=================
*/
void R_LerpMeshXyz_AltiVec( vec4_t *outXyz, const short *newXyz, float newScale,
						   const short *oldXyz, float oldScale, int numVerts ) {
	const vecFloat_t	newScales = VEC_SPLAT( newScale );
	const vecFloat_t	oldScales = VEC_SPLAT( oldScale );
	const vecByte_t		newAlign = vec_lvsl( 0, newXyz );
	const vecByte_t		oldAlign = vec_lvsl( 0, oldXyz );
	vecFloat_t			*out = (vecFloat_t *)outXyz;
	vecShort_t			newPair, oldPair;

	for ( ; numVerts > 1 ; numVerts -= 2, newXyz += 8, oldXyz += 8, out += 2 ) {
		newPair = vec_perm( vec_ld( 0, newXyz ), vec_ld( 15, newXyz ), newAlign );
		oldPair = vec_perm( vec_ld( 0, oldXyz ), vec_ld( 15, oldXyz ), oldAlign );
		out[0] = vec_madd( vec_ctf( vec_unpackh( newPair ), 0 ), newScales,
			vec_ctf( vec_unpackh( oldPair ), 0 ) * oldScales );
		out[1] = vec_madd( vec_ctf( vec_unpackl( newPair ), 0 ), newScales,
			vec_ctf( vec_unpackl( oldPair ), 0 ) * oldScales );
	}
	if ( numVerts > 0 ) {
		// the last one's eight bytes may be the last there are
		newPair = vec_perm( vec_ld( 0, newXyz ), vec_ld( 7, newXyz ), newAlign );
		oldPair = vec_perm( vec_ld( 0, oldXyz ), vec_ld( 7, oldXyz ), oldAlign );
		out[0] = vec_madd( vec_ctf( vec_unpackh( newPair ), 0 ), newScales,
			vec_ctf( vec_unpackh( oldPair ), 0 ) * oldScales );
	}
}

/*
=================
RB_DiffuseColors_AltiVec

The loop of RB_CalcDiffuseColor
=================
*/
void RB_DiffuseColors_AltiVec( byte *colors, const vec4_t *normals, int numVertexes, const trRefEntity_t *ent ) {
	const vecFloat_t	zero = VEC_SPLAT( 0 );
	const vecFloat_t	dirX = VEC_SPLAT( ent->lightDir[0] );
	const vecFloat_t	dirY = VEC_SPLAT( ent->lightDir[1] );
	const vecFloat_t	dirZ = VEC_SPLAT( ent->lightDir[2] );
	const vecFloat_t	ambientRed = VEC_SPLAT( ent->ambientLight[0] );
	const vecFloat_t	ambientGreen = VEC_SPLAT( ent->ambientLight[1] );
	const vecFloat_t	ambientBlue = VEC_SPLAT( ent->ambientLight[2] );
	const vecFloat_t	directedRed = VEC_SPLAT( ent->directedLight[0] );
	const vecFloat_t	directedGreen = VEC_SPLAT( ent->directedLight[1] );
	const vecFloat_t	directedBlue = VEC_SPLAT( ent->directedLight[2] );
	vecInt_t			opaque = VEC_SPLAT( 1 );
	vecUInt_t			*out = (vecUInt_t *)colors;
	int					i;

	VEC_KEEP( opaque );
	opaque = opaque << 8;

	for ( i = 0 ; i < numVertexes ; i += 4 ) {
		vecFloat_t		x, y, z, incoming;

		VecLoadXyz( normals + i, &x, &y, &z );
		// in the order GCC fuses the C loop's, so that the colors match
		incoming = vec_madd( z, dirZ, vec_madd( x, dirX, y * dirY ) );
		incoming = vec_max( incoming, zero );
		*out++ = VecColors( vec_madd( incoming, directedRed, ambientRed ),
			vec_madd( incoming, directedGreen, ambientGreen ),
			vec_madd( incoming, directedBlue, ambientBlue ), opaque );
	}
}

/*
=================
RB_DlightVertexes_AltiVec

The vertex loop of ProjectDlightTexture
=================
*/
void RB_DlightVertexes_AltiVec( const vec4_t *xyz, int numVertexes, const vec3_t origin, float radius,
							   const vec3_t floatColor, vec2_t *texCoords, byte *clipBits, color4ub_t *colors ) {
	const vecFloat_t	zero = VEC_SPLAT( 0 );
	vecFloat_t			half, one;
	vecInt_t			bit = VEC_SPLAT( 1 );
	const vecFloat_t	originX = VEC_SPLAT( origin[0] );
	const vecFloat_t	originY = VEC_SPLAT( origin[1] );
	const vecFloat_t	originZ = VEC_SPLAT( origin[2] );
	const vecFloat_t	radii = VEC_SPLAT( radius );
	const vecFloat_t	scale = VEC_SPLAT( 1.0f / radius );
	const vecFloat_t	red = VEC_SPLAT( floatColor[0] );
	const vecFloat_t	green = VEC_SPLAT( floatColor[1] );
	const vecFloat_t	blue = VEC_SPLAT( floatColor[2] );
	vecFloat_t			*outCoords = (vecFloat_t *)texCoords;
	vecUInt_t			*outColors = (vecUInt_t *)colors;
	int					i;

	VEC_KEEP( bit );
	one = vec_ctf( bit, 0 );
	half = vec_ctf( bit, 1 );

	for ( i = 0 ; i < numVertexes ; i += 4 ) {
		vecFloat_t		x, y, height, s, t, modulate;
		vecInt_t		clip;
		vecShort_t		clipShorts;

		VecLoadXyz( xyz + i, &x, &y, &height );
		height = originZ - height;
		s = vec_madd( originX - x, scale, half );
		t = vec_madd( originY - y, scale, half );
		*outCoords++ = vec_mergeh( s, t );
		*outCoords++ = vec_mergel( s, t );

		clip = ( (vecInt_t)( s < zero ) & bit ) | ( (vecInt_t)( s > one ) & bit << 1 ) |
			( (vecInt_t)( t < zero ) & bit << 2 ) | ( (vecInt_t)( t > one ) & bit << 3 ) |
			( (vecInt_t)( height > radii ) & bit << 4 ) | ( (vecInt_t)( height < -radii ) & bit << 5 );
		clipShorts = (vecShort_t)vec_pack( clip, clip );
		vec_ste( (vecUInt_t)vec_pack( clipShorts, clipShorts ), i, (unsigned int *)clipBits );

		// full strength within half the radius, and none past all of it
		modulate = ( radii - vec_abs( height ) ) * scale;
		modulate = vec_min( vec_max( modulate + modulate, zero ), one );
		*outColors++ = VecColors( modulate * red, modulate * green, modulate * blue, bit << 8 );
	}
}

#endif
