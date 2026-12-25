// cg_smoke.c -- minimods: draws the smoke launcher's clouds (ET_SMOKE entities)
//
// Quake 3's own fog is part of the map file, so a game can't add any while it
// is running. A cloud is made of soft puffs, colored like the maps' grey fog,
// instead, plus a haze over the whole view while you stand in it.

#include "cg_local.h"

#define SMOKE_PUFFS			36
#define PUFF_RADIUS			85.0f	// size of one puff
#define PUFF_WALL_GAP		30.0f	// keep puffs this far off walls
#define PUFF_ALPHA			0.85f
#define SMOKE_GREY			0.46f	// about the maps' mid grey fog, fogparms ( .5 .5 .5 )
// Quake 3's puff picture is brownish: on average ( 0.657 0.521 0.463 ). This
// turns it grey.
#define PUFF_TINT_R			0.70f
#define PUFF_TINT_G			0.89f
#define PUFF_TINT_B			1.0f
#define SMOKE_MAX_HAZE		0.7f	// thickest the haze over your view gets
#define MAX_SMOKE_CLOUDS	128

typedef struct {
	int			entityNum;
	int			startTime;				// 0 = unused
	vec3_t		origin;
	vec3_t		puffs[SMOKE_PUFFS];		// offsets from origin once spread out
} smokeCloud_t;

static smokeCloud_t	smokeClouds[MAX_SMOKE_CLOUDS];
static float		smokeHaze;			// how much smoke is around the eye this frame, 0-1

/*
=================
CG_SmokeStrength

0 = nothing there, 1 = full. Also gives how far it has spread out (0-1).
=================
*/
static float CG_SmokeStrength( int startTime, float *spread ) {
	int		age = cg.time - startTime;
	float	f;

	*spread = 0;
	if ( age < 0 || age >= SMOKE_TIME ) {
		return 0;
	}
	f = (float)age / SMOKE_GROW_TIME;
	if ( f > 1 ) {
		f = 1;
	}
	*spread = 1 - ( 1 - f ) * ( 1 - f );	// fast at first, like an explosion
	if ( age > SMOKE_TIME - SMOKE_FADE_TIME ) {
		return (float)( SMOKE_TIME - age ) / SMOKE_FADE_TIME;
	}
	return f;
}

/*
=================
CG_BuildSmoke

Picks a spot for every puff, without going through walls. Everyone gets the
same cloud: the random numbers start from the explosion time.
=================
*/
static void CG_BuildSmoke( smokeCloud_t *cloud, centity_t *cent ) {
	int			i, j, seed;
	float		len, dot;
	vec3_t		start, dir, end;
	trace_t		tr;

	cloud->entityNum = cent->currentState.number;
	cloud->startTime = cent->currentState.time;
	VectorCopy( cent->lerpOrigin, cloud->origin );
	seed = cloud->startTime + cloud->entityNum;

	VectorCopy( cloud->origin, start );
	for ( i = 0 ; i < SMOKE_PUFFS ; i++ ) {
		// a random spot in a ball
		do {
			for ( j = 0 ; j < 3 ; j++ ) {
				dir[j] = Q_crandom( &seed );
			}
			len = VectorLength( dir );
		} while ( len > 1 );
		VectorScale( dir, SMOKE_RADIUS - PUFF_RADIUS * 0.5f, dir );

		VectorAdd( start, dir, end );
		CG_Trace( &tr, start, NULL, NULL, end, -1, CONTENTS_SOLID );
		if ( tr.fraction < 1 && !tr.startsolid ) {
			// into a floor or wall: send it the other way
			dot = DotProduct( dir, tr.plane.normal );
			VectorMA( dir, -2 * dot, tr.plane.normal, dir );
			VectorAdd( start, dir, end );
			CG_Trace( &tr, start, NULL, NULL, end, -1, CONTENTS_SOLID );
		}
		VectorSubtract( tr.endpos, start, dir );
		if ( tr.fraction < 1 ) {
			len = VectorNormalize( dir ) - PUFF_WALL_GAP;
			VectorScale( dir, len > 0 ? len : 0, dir );
		}
		VectorCopy( dir, cloud->puffs[i] );
	}
}

static smokeCloud_t *CG_FindSmoke( centity_t *cent ) {
	int				i;
	smokeCloud_t	*cloud, *oldest;

	oldest = &smokeClouds[0];
	for ( i = 0, cloud = smokeClouds ; i < MAX_SMOKE_CLOUDS ; i++, cloud++ ) {
		if ( cloud->startTime && cloud->entityNum == cent->currentState.number
			&& cloud->startTime == cent->currentState.time
			&& VectorCompare( cloud->origin, cent->lerpOrigin ) ) {
			return cloud;
		}
		if ( cloud->startTime < oldest->startTime ) {
			oldest = cloud;
		}
	}
	CG_BuildSmoke( oldest, cent );
	return oldest;
}

/*
=================
CG_Smoke

Adds one cloud to the scene
=================
*/
void CG_Smoke( centity_t *cent ) {
	smokeCloud_t	*cloud;
	float			strength, spread, radius, alpha, dist, shade, angle, s, c;
	int				i, j;
	vec3_t			org, left, up;
	polyVert_t		verts[4];

	strength = CG_SmokeStrength( cent->currentState.time, &spread );
	if ( strength <= 0 ) {
		return;
	}
	cloud = CG_FindSmoke( cent );
	radius = PUFF_RADIUS * ( 0.3f + 0.7f * spread );

	for ( i = 0 ; i < SMOKE_PUFFS ; i++ ) {
		VectorMA( cloud->origin, spread, cloud->puffs[i], org );

		// smoke around your eyes: haze (CG_DrawSmokeView). The puffs you are
		// right inside of fade out, so they don't flicker past.
		dist = Distance( org, cg.refdef.vieworg );
		if ( dist < radius ) {
			smokeHaze += strength * ( 1 - dist / radius );
		}
		alpha = strength * PUFF_ALPHA;
		if ( dist < 80 ) {
			alpha *= dist / 80;
		}

		// slowly turning, every other puff the other way
		angle = i * 2.4f + ( cg.time - cloud->startTime ) * ( ( i & 1 ) ? 0.0002f : -0.0002f );
		s = sin( angle ) * radius;
		c = cos( angle ) * radius;
		VectorScale( cg.refdef.viewaxis[1], c, left );
		VectorMA( left, s, cg.refdef.viewaxis[2], left );
		VectorScale( cg.refdef.viewaxis[2], c, up );
		VectorMA( up, -s, cg.refdef.viewaxis[1], up );

		shade = 255 * ( 1 - 0.04f * ( i % 4 ) );	// a little uneven, so it isn't flat
		for ( j = 0 ; j < 4 ; j++ ) {
			verts[j].modulate[0] = shade * PUFF_TINT_R;
			verts[j].modulate[1] = shade * PUFF_TINT_G;
			verts[j].modulate[2] = shade * PUFF_TINT_B;
			verts[j].modulate[3] = 255 * alpha;
			verts[j].st[0] = ( j == 1 || j == 2 ) ? 1 : 0;
			verts[j].st[1] = ( j >= 2 ) ? 1 : 0;
			VectorMA( org, verts[j].st[0] ? -1 : 1, left, verts[j].xyz );
			VectorMA( verts[j].xyz, verts[j].st[1] ? -1 : 1, up, verts[j].xyz );
		}
		trap_R_AddPolyToScene( cgs.media.smokeShader, 4, verts );
	}
}

// before the entities are added
void CG_SmokeNewFrame( void ) {
	smokeHaze = 0;
}

/*
=================
CG_DrawSmokeView

The haze over the view while you are in smoke (under the status bar)
=================
*/
void CG_DrawSmokeView( void ) {
	vec4_t	color;

	if ( smokeHaze <= 0 ) {
		return;
	}
	color[0] = color[1] = color[2] = SMOKE_GREY;
	color[3] = smokeHaze > 1 ? SMOKE_MAX_HAZE : smokeHaze * SMOKE_MAX_HAZE;
	trap_R_SetColor( color );
	trap_R_DrawStretchPic( cg.refdef.x, cg.refdef.y, cg.refdef.width, cg.refdef.height,
		0, 0, 0, 0, cgs.media.whiteShader );
	trap_R_SetColor( NULL );
}

/*
=================
CG_SmokeBetween

Can't see from a to b because of smoke? (the server's G_SmokeBetween, for bots)
=================
*/
qboolean CG_SmokeBetween( const vec3_t a, const vec3_t b ) {
	int		i;
	float	f, spread;
	vec3_t	ab, ac, nearest;

	if ( Distance( a, b ) < 100 ) {
		return qfalse;
	}
	for ( i = 0 ; i < MAX_SMOKE_CLOUDS ; i++ ) {
		if ( !smokeClouds[i].startTime || CG_SmokeStrength( smokeClouds[i].startTime, &spread ) < 0.6f ) {
			continue;
		}
		VectorSubtract( b, a, ab );
		VectorSubtract( smokeClouds[i].origin, a, ac );
		f = DotProduct( ac, ab ) / DotProduct( ab, ab );
		if ( f < 0 ) {
			f = 0;
		} else if ( f > 1 ) {
			f = 1;
		}
		VectorMA( a, f, ab, nearest );
		if ( Distance( nearest, smokeClouds[i].origin ) < SMOKE_RADIUS * 0.75f ) {
			return qtrue;
		}
	}
	return qfalse;
}
