// cg_skull.c -- minimods: the skull lights that repair the map (game/g_skull.c)
//
// The model is id's lamp, taken out of the original map with the light on it by
// src/maps/the_very_end_of_you.py (break/MAP/skull.dat). Drawn as polygons, to keep that light.

#include "cg_local.h"

#define SKULL_SURFS		5
#define SKULL_FILE		24000
#define SKULL_POINTS	400
#define LASER_WIDTH		9
#define EYE_SIZE		7

typedef struct {
	char			name[64];
	int				numVerts, numIndexes;
} skullSurf_t;

typedef struct {
	vec3_t			xyz;
	float			st[2];
	byte			color[4];
} skullVert_t;

static int			skullData[SKULL_FILE / 4];
static qboolean		loaded;
static qhandle_t	surfShader[SKULL_SURFS];
static qhandle_t	laserShader, eyeShader;
static const vec3_t	eyes[2] = { { 31, 11.2f, -6 }, { 31, -11.2f, -6 } };	// left, right

void CG_SkullRegister( const char *map ) {
	fileHandle_t	f;
	int				i, len;
	byte			*p;
	skullSurf_t		*s;

	loaded = qfalse;
	len = trap_FS_FOpenFile( va( "break/%s/skull.dat", map ), &f, FS_READ );
	if ( !f ) {
		return;
	}
	if ( len > 4 && len <= sizeof( skullData ) ) {
		trap_FS_Read( skullData, len, f );
		loaded = skullData[0] == SKULL_SURFS;
	}
	trap_FS_FCloseFile( f );
	for ( i = 0, p = (byte *)( skullData + 1 ) ; loaded && i < SKULL_SURFS ; i++ ) {
		s = (skullSurf_t *)p;
		if ( s->numVerts > SKULL_POINTS ) {
			loaded = qfalse;
			break;
		}
		surfShader[i] = trap_R_RegisterShader( va( "minimods/skull/%s", s->name ) );
		p += sizeof( *s ) + s->numVerts * sizeof( skullVert_t ) + s->numIndexes * 4;
	}
	laserShader = trap_R_RegisterShader( "minimods/skullLaser" );
	eyeShader = trap_R_RegisterShader( "minimods/skullEye" );
}

static void CG_SkullSprite( const vec3_t origin, float size, int brightness ) {
	refEntity_t	re;

	memset( &re, 0, sizeof( re ) );
	re.reType = RT_SPRITE;
	VectorCopy( origin, re.origin );
	re.radius = size;
	re.rotation = 0;
	re.customShader = eyeShader;
	re.shaderRGBA[0] = brightness * 0.3f;
	re.shaderRGBA[1] = brightness;
	re.shaderRGBA[2] = brightness * 0.4f;
	re.shaderRGBA[3] = 255;
	trap_R_AddRefEntityToScene( &re );
}

static void CG_SkullLaser( const vec3_t from, const vec3_t to ) {
	vec3_t		v1, v2, side;
	polyVert_t	v[4];
	int			layer, i;
	float		w;

	VectorSubtract( from, cg.refdef.vieworg, v1 );
	VectorSubtract( to, cg.refdef.vieworg, v2 );
	VectorNormalize( v1 );
	VectorNormalize( v2 );
	CrossProduct( v1, v2, side );
	if ( VectorNormalize( side ) < 0.0001f ) {
		return;
	}
	for ( layer = 0 ; layer < 2 ; layer++ ) {
		w = layer ? LASER_WIDTH * 0.35f : LASER_WIDTH * ( 0.9f + 0.2f * sin( cg.time * 0.05f ) );
		VectorMA( from, w * 0.5f, side, v[0].xyz );
		VectorMA( to, w, side, v[1].xyz );
		VectorMA( to, -w, side, v[2].xyz );
		VectorMA( from, -w * 0.5f, side, v[3].xyz );
		for ( i = 0 ; i < 4 ; i++ ) {
			v[i].st[0] = ( i == 1 || i == 2 ) ? 1 : 0;
			v[i].st[1] = i < 2 ? 0 : 1;
			v[i].modulate[0] = layer ? 170 : 20;
			v[i].modulate[1] = 255;
			v[i].modulate[2] = layer ? 180 : 50;
			v[i].modulate[3] = 255;
		}
		trap_R_AddPolyToScene( laserShader, 4, v );
	}
}

static void CG_SkullPoint( const vec3_t p, vec3_t axis[3], const vec3_t origin, vec3_t out ) {
	VectorMA( origin, p[0], axis[0], out );
	VectorMA( out, p[1], axis[1], out );
	VectorMA( out, p[2], axis[2], out );
}

void CG_Skull( centity_t *cent ) {
	static polyVert_t	points[SKULL_POINTS];
	polyVert_t		poly[4];
	entityState_t	*es = &cent->currentState;
	vec3_t			axis[3], origin, p;
	int				i, k, n, step, *idx;
	float			t;
	byte			*data;
	skullSurf_t		*s;
	skullVert_t		*v;

	if ( !loaded ) {
		return;
	}
	AnglesToAxis( cent->lerpAngles, axis );
	// it floats around a bit, like the lamp always did
	t = cg.time * 0.001f;
	VectorCopy( cent->lerpOrigin, origin );
	origin[0] += 12 * sin( t * 0.05f * 2 * M_PI );
	origin[1] += 12 * sin( t * 0.05f * 2 * M_PI );
	origin[2] += 12 * sin( t * 0.1f * 2 * M_PI );

	for ( i = 0, data = (byte *)( skullData + 1 ) ; i < SKULL_SURFS ; i++ ) {
		s = (skullSurf_t *)data;
		v = (skullVert_t *)( s + 1 );
		idx = (int *)( v + s->numVerts );
		data = (byte *)( idx + s->numIndexes );
		for ( k = 0 ; k < s->numVerts ; k++, v++ ) {
			CG_SkullPoint( v->xyz, axis, origin, points[k].xyz );
			points[k].st[0] = v->st[0];
			points[k].st[1] = v->st[1];
			points[k].modulate[0] = v->color[0];
			points[k].modulate[1] = v->color[1];
			points[k].modulate[2] = v->color[2];
			points[k].modulate[3] = 255;
		}
		step = 3;
		if ( s->numVerts == 4 ) {
			// the glow round the lamp: turned to the viewer
			VectorSubtract( points[0].xyz, points[1].xyz, p );
			t = Distance( points[0].xyz, points[1].xyz );
			if ( Distance( points[0].xyz, points[2].xyz ) < t ) {
				t = Distance( points[0].xyz, points[2].xyz );
			}
			VectorAdd( points[0].xyz, points[1].xyz, p );
			VectorAdd( p, points[2].xyz, p );
			VectorAdd( p, points[3].xyz, p );
			VectorScale( p, 0.25f, p );
			for ( k = 0 ; k < 4 ; k++ ) {
				poly[k] = points[0];
				n = ( k == 0 || k == 3 ) ? 1 : -1;
				VectorMA( p, n * t * 0.5f, cg.refdef.viewaxis[1], poly[k].xyz );
				VectorMA( poly[k].xyz, ( k < 2 ? 1 : -1 ) * t * 0.5f, cg.refdef.viewaxis[2], poly[k].xyz );
				poly[k].st[0] = n > 0 ? 0 : 1;
				poly[k].st[1] = k < 2 ? 0 : 1;
			}
			trap_R_AddPolyToScene( surfShader[i], 4, poly );
			continue;
		}
		for ( k = 0 ; k + 2 < s->numIndexes ; k += step ) {
			poly[0] = points[idx[k]];
			poly[1] = points[idx[k + 1]];
			poly[2] = points[idx[k + 2]];
			trap_R_AddPolyToScene( surfShader[i], 3, poly );
		}
	}

	for ( i = 0 ; i < 2 ; i++ ) {
		CG_SkullPoint( eyes[i], axis, origin, p );
		if ( !es->generic1 ) {
			CG_SkullSprite( p, EYE_SIZE * 0.7f, 120 );
			continue;
		}
		CG_SkullSprite( p, EYE_SIZE * 1.6f, 255 );
		CG_SkullLaser( p, i ? es->angles2 : es->origin2 );
		CG_SkullSprite( i ? es->angles2 : es->origin2, 26 + 5 * sin( cg.time * 0.04f + i ), 255 );
	}
	if ( es->generic1 ) {
		trap_R_AddLightToScene( es->origin2, 170, 0.15f, 1, 0.3f );
	}
}
