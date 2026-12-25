// cg_gore.c -- minimods (mm_gore): every weapon kills in its own way, and blood
// behaves like a liquid: it flies in drops, pools, runs down walls, drips from
// ceilings, dries, and sticks to shoes.
//
// All of it is only drawn: nothing here changes the game. The server's one part
// is telling us how a player died (generic1 of a dead player = MOD_*).

#include "cg_local.h"

#define GORE_AMOUNT			2		// how much of everything (1 = half as much)

#define MAX_DROPS			2048	// blood in the air
#define MAX_DECALS			2048	// polygons of blood on surfaces
#define BIG_DECALS			320		// of those, kept for pools and big splats
#define MAX_DRIPS			320		// blood running down walls
#define MAX_POOLS			64
#define MAX_BLEEDERS		16		// fresh corpses
#define MAX_IMPLOSIONS		8
#define MAX_SCREEN_BLOOD	32

#define DECAL_TIME			30000	// ms blood stays
#define DECAL_FADE			3000
#define DROP_GRAVITY		800
#define POOL_RADIUS			65.0f
#define IMPLODE_TIME		1000	// ms the black hole takes to swallow a body
#define IMPLODE_PIECES		11
#define MELT_START			500		// ms after death that a plasma victim starts melting
#define MELT_TIME			2000
#define ASH_START			2200	// ms after death that a lightning victim crumbles
#define ASH_TIME			1800
#define TWITCH_TIME			1500	// ms the current keeps the body moving
#define WOUND_TIME			5000	// ms somebody who got hit leaves a trail
#define KICK_DIST			30		// this close to a loose piece kicks it
#define FOOTPRINTS			16		// steps before shoes are clean
#define SCREEN_BLOOD_TIME	3500

typedef struct {
	vec3_t		org, vel;
	float		size;
	int			startTime;		// may be in the future: hanging from a ceiling
	int			endTime;		// 0 = unused
} goreDrop_t;

typedef struct {
	int			startTime;
	int			endTime;		// 0 = unused
	int			growTime;		// ms to reach full size
	int			numVerts;
	qboolean	ash;			// black instead of red
	vec3_t		xyz[MAX_VERTS_ON_POLY];
	float		st[MAX_VERTS_ON_POLY][2];
} goreDecal_t;

typedef struct {
	vec3_t		start, side, down;
	float		length, width;
	int			startTime;
	int			endTime;
} goreDrip_t;

typedef struct {
	vec3_t		org;
	float		radius;
	int			startTime, endTime;
} gorePool_t;

typedef struct {
	int			entityNum;
	int			mod;
	int			startTime;		// 0 = unused
	int			nextSpurt;
	int			nextSmoke;
	float		yaw;
	vec3_t		org;
	qboolean	pooled;
	qboolean	ashed;
} goreBleeder_t;

typedef struct {
	vec3_t		org;
	int			startTime;		// 0 = unused
	int			nextDrops;
	float		phase[IMPLODE_PIECES];
	float		dist[IMPLODE_PIECES];
	float		height[IMPLODE_PIECES];
} goreImplosion_t;

typedef struct {
	float		x, y, size, run;
	int			startTime;		// 0 = unused
} goreScreen_t;

typedef struct {
	vec3_t		lastPos;
	int			steps;
} goreShoes_t;

static goreDrop_t		drops[MAX_DROPS];
static int				nextDrop;
static goreDecal_t		decals[MAX_DECALS];
static int				nextSmallDecal, nextBigDecal;
static goreDrip_t		drips[MAX_DRIPS];
static int				nextDrip;
static gorePool_t		pools[MAX_POOLS];
static int				nextPool;
static goreBleeder_t	bleeders[MAX_BLEEDERS];
static int				nextBleeder;
static goreImplosion_t	implosions[MAX_IMPLOSIONS];
static int				nextImplosion;
static goreScreen_t		screenBlood[MAX_SCREEN_BLOOD];
static int				nextScreen;
static goreShoes_t		shoes[MAX_CLIENTS];
static int				woundedUntil[MAX_CLIENTS];
static int				nextWoundDrop[MAX_CLIENTS];
static qboolean			decalAsh;		// what CG_GoreDecal is making

// when did each corpse die? (corpses change entity number when the player respawns)
static int				clientDeathTime[MAX_CLIENTS];
static int				corpseDeathTime[MAX_GENTITIES];
static int				corpseSeenFrame[MAX_GENTITIES];

qboolean CG_GoreOn( void ) {
	return cg_blood.integer && mm_gore.integer;
}

/*
======================================================================

BLOOD ON SURFACES

======================================================================
*/

static goreDecal_t *CG_AllocDecal( qboolean big ) {
	goreDecal_t	*d;

	if ( big ) {
		d = &decals[nextBigDecal];
		nextBigDecal = ( nextBigDecal + 1 ) % BIG_DECALS;
	} else {
		d = &decals[BIG_DECALS + nextSmallDecal];
		nextSmallDecal = ( nextSmallDecal + 1 ) % ( MAX_DECALS - BIG_DECALS );
	}
	return d;
}

static void CG_FinishDecal( goreDecal_t *d, int growTime ) {
	d->startTime = cg.time;
	d->endTime = cg.time + DECAL_TIME;
	d->growTime = growTime;
	d->ash = decalAsh;
}

/*
=================
CG_GoreDecal

A stain, rx by ry units (half sizes). With growTime it spreads out from its
middle. "along" is the direction of rx, or NULL for a random one.
=================
*/
#define	GORE_FRAGMENTS	64
#define	GORE_POINTS		256

static void CG_GoreDecal( const vec3_t origin, const vec3_t normal, const vec3_t along,
						 float rx, float ry, int growTime, qboolean big ) {
	static markFragment_t	fragments[GORE_FRAGMENTS];
	static vec3_t			points[GORE_POINTS];
	vec3_t			n, ax, ay, corners[4], projection, delta, p, q;
	float			sx, sy;
	int				i, j, num, tries;
	goreDecal_t		*d;
	trace_t			tr;

	if ( !cg_addMarks.integer ) {
		return;
	}
	VectorNormalize2( normal, n );
	if ( along ) {
		VectorMA( along, -DotProduct( along, n ), n, ax );
	}
	if ( !along || VectorNormalize( ax ) < 0.01f ) {
		PerpendicularVector( p, n );
		RotatePointAroundVector( ax, n, p, random() * 360 );
	}
	CrossProduct( ax, n, ay );		// this way round, or the engine clips it all away

	for ( i = 0 ; i < 4 ; i++ ) {
		sx = ( i == 1 || i == 2 ) ? rx : -rx;
		sy = ( i >= 2 ) ? ry : -ry;
		VectorMA( origin, sx, ax, corners[i] );
		VectorMA( corners[i], sy, ay, corners[i] );
	}
	VectorScale( n, -20, projection );
	num = trap_CM_MarkFragments( 4, (void *)corners, projection, GORE_POINTS, points[0],
		GORE_FRAGMENTS, fragments );

	for ( i = 0 ; i < num ; i++ ) {
		d = CG_AllocDecal( big );
		d->numVerts = fragments[i].numPoints;
		if ( d->numVerts > MAX_VERTS_ON_POLY ) {
			d->numVerts = MAX_VERTS_ON_POLY;
		}
		for ( j = 0 ; j < d->numVerts ; j++ ) {
			VectorCopy( points[fragments[i].firstPoint + j], d->xyz[j] );
			VectorSubtract( d->xyz[j], origin, delta );
			d->st[j][0] = 0.5f + DotProduct( delta, ax ) * 0.5f / rx;
			d->st[j][1] = 0.5f + DotProduct( delta, ay ) * 0.5f / ry;
		}
		CG_FinishDecal( d, growTime );
	}
	if ( num ) {
		return;
	}

	// Map Creator blocks aren't part of the map, so the engine finds nothing
	// there: use a plain square, smaller if it would stick out over an edge
	for ( tries = 0 ; tries < 3 ; tries++ ) {
		for ( i = 0 ; i < 4 ; i++ ) {
			sx = ( i == 1 || i == 2 ) ? rx : -rx;
			sy = ( i >= 2 ) ? ry : -ry;
			VectorMA( origin, sx, ax, corners[i] );
			VectorMA( corners[i], sy, ay, corners[i] );
			VectorMA( corners[i], 2, n, p );
			VectorMA( corners[i], -2, n, q );
			CG_Trace( &tr, p, NULL, NULL, q, -1, CONTENTS_SOLID );
			if ( tr.startsolid || tr.fraction == 1 ) {
				break;
			}
			VectorMA( tr.endpos, 0.2f, n, corners[i] );
		}
		if ( i == 4 ) {
			d = CG_AllocDecal( big );
			d->numVerts = 4;
			for ( j = 0 ; j < 4 ; j++ ) {
				VectorCopy( corners[j], d->xyz[j] );
				d->st[j][0] = ( j == 1 || j == 2 ) ? 1 : 0;
				d->st[j][1] = ( j >= 2 ) ? 1 : 0;
			}
			CG_FinishDecal( d, growTime );
			return;
		}
		rx *= 0.5f;
		ry *= 0.5f;
	}
}

/*
=================
CG_GoreDrip

Blood running down a wall from here
=================
*/
static goreDrip_t *CG_GoreDrip( const vec3_t origin, const vec3_t normal, float maxLength ) {
	goreDrip_t	*d;
	trace_t		tr;
	vec3_t		down, p, q;
	float		len;

	VectorSet( down, 0, 0, -1 );
	VectorMA( down, normal[2], normal, down );
	if ( VectorNormalize( down ) < 0.5f ) {
		return NULL;		// not steep enough to run
	}
	// how far down does the wall go?
	VectorMA( origin, 1, normal, p );
	VectorMA( p, maxLength, down, q );
	CG_Trace( &tr, p, NULL, NULL, q, -1, CONTENTS_SOLID );
	maxLength *= tr.fraction;
	for ( len = 6 ; len < maxLength ; len += 6 ) {
		VectorMA( origin, len, down, p );
		VectorMA( p, -2, normal, q );
		VectorMA( p, 2, normal, p );
		CG_Trace( &tr, p, NULL, NULL, q, -1, CONTENTS_SOLID );
		if ( tr.startsolid || tr.fraction == 1 ) {
			break;
		}
	}
	len -= 6;
	if ( len < 6 ) {
		return NULL;
	}
	d = &drips[nextDrip];
	nextDrip = ( nextDrip + 1 ) % MAX_DRIPS;
	VectorMA( origin, 0.3f, normal, d->start );
	VectorCopy( down, d->down );
	CrossProduct( normal, down, d->side );
	d->length = len;
	d->width = 0.4f + random() * 0.8f;
	d->startTime = cg.time + rand() % 500;
	d->endTime = cg.time + DECAL_TIME;
	return d;
}

// how much of its length a run of blood has covered: quick at first, then it creeps
static float CG_DripLength( float length, int age ) {
	float	f;

	f = 1 - age / 5000.0f;
	if ( f < 0 ) {
		f = 0;
	}
	return length * ( 1 - f * f * f );
}

// a stain on the floor below origin that isn't a pool
static void CG_GoreDecal2Floor( const vec3_t origin, float radius, int growTime ) {
	trace_t		tr;
	vec3_t		end;

	VectorCopy( origin, end );
	end[2] -= 72;
	CG_Trace( &tr, origin, NULL, NULL, end, -1, CONTENTS_SOLID );
	if ( !tr.startsolid && tr.fraction < 1 ) {
		CG_GoreDecal( tr.endpos, tr.plane.normal, NULL, radius, radius, growTime, qtrue );
	}
}

static void CG_GorePool( const vec3_t origin, float radius, int growTime ) {
	trace_t		tr;
	vec3_t		end;
	gorePool_t	*p;

	VectorCopy( origin, end );
	end[2] -= 72;
	CG_Trace( &tr, origin, NULL, NULL, end, -1, CONTENTS_SOLID );
	if ( tr.startsolid || tr.fraction == 1 || tr.plane.normal[2] < 0.7f
		|| ( CG_PointContents( tr.endpos, -1 ) & CONTENTS_NODROP ) ) {
		return;
	}
	CG_GoreDecal( tr.endpos, tr.plane.normal, NULL, radius, radius, growTime, qtrue );
	p = &pools[nextPool];
	nextPool = ( nextPool + 1 ) % MAX_POOLS;
	VectorCopy( tr.endpos, p->org );
	p->radius = radius * 0.6f;		// the stain picture has a ragged edge
	p->startTime = cg.time;
	p->endTime = cg.time + DECAL_TIME * 2 / 3;	// too dry to step in after that
}

/*
======================================================================

BLOOD IN THE AIR

======================================================================
*/

static void CG_GoreDrop( const vec3_t org, const vec3_t vel, float size, int delay ) {
	goreDrop_t	*d;

	d = &drops[nextDrop];
	nextDrop = ( nextDrop + 1 ) % MAX_DROPS;
	VectorCopy( org, d->org );
	VectorCopy( vel, d->vel );
	d->size = size;
	d->startTime = cg.time + delay;
	d->endTime = d->startTime + 3000;
}

// a cone of drops (spread 0 = a beam, 1 = half a ball), or a whole ball without dir
static void CG_GoreSpray( const vec3_t org, const vec3_t dir, float spread, float minSpeed,
						 float maxSpeed, int count ) {
	int		i, j;
	vec3_t	v;

	count *= GORE_AMOUNT;
	while ( count-- > 0 ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			v[j] = crandom();
		}
		VectorNormalize( v );
		if ( dir ) {
			VectorScale( v, spread, v );
			for ( i = 0 ; i < 3 ; i++ ) {
				v[i] += dir[i];
			}
			VectorNormalize( v );
		}
		VectorScale( v, minSpeed + random() * ( maxSpeed - minSpeed ), v );
		CG_GoreDrop( org, v, 0.5f + random() * 1.3f, 0 );
	}
}

// blood that went up high comes down as rain
static void CG_GoreRain( const vec3_t org, float radius, int count ) {
	vec3_t	top, spot, vel;
	trace_t	tr;

	VectorCopy( org, top );
	top[2] += 300;
	CG_Trace( &tr, org, NULL, NULL, top, -1, CONTENTS_SOLID );
	if ( tr.startsolid ) {
		return;
	}
	count *= GORE_AMOUNT;
	while ( count-- > 0 ) {
		VectorCopy( tr.endpos, spot );
		spot[0] += crandom() * radius;
		spot[1] += crandom() * radius;
		spot[2] -= 6;
		VectorSet( vel, crandom() * 25, crandom() * 25, -60 );
		CG_GoreDrop( spot, vel, 0.5f + random() * 0.9f, 500 + rand() % 2400 );
	}
}

// long splashes over the floor, away from the middle
static void CG_GoreStreaks( const vec3_t org, int count, float length ) {
	int		i;
	float	angle, len;
	vec3_t	dir, spot, end;
	trace_t	tr;

	count *= GORE_AMOUNT;
	for ( i = 0 ; i < count ; i++ ) {
		angle = ( i + random() * 0.7f ) * 2 * M_PI / count;
		len = length * ( 0.45f + random() * 0.55f );
		VectorSet( dir, cos( angle ), sin( angle ), 0 );
		VectorMA( org, len * 1.1f, dir, spot );
		CG_Trace( &tr, org, NULL, NULL, spot, -1, CONTENTS_SOLID );
		if ( tr.fraction < 1 ) {
			continue;
		}
		VectorCopy( spot, end );
		end[2] -= 72;
		CG_Trace( &tr, spot, NULL, NULL, end, -1, CONTENTS_SOLID );
		if ( tr.fraction < 1 && !tr.startsolid && !( tr.surfaceFlags & SURF_NOIMPACT ) ) {
			CG_GoreDecal( tr.endpos, tr.plane.normal, dir, len, 5 + random() * 6, 250, qtrue );
		}
	}
}

// a cloud of blood too fine to fall
static void CG_GoreMist( const vec3_t org, int count, float radius ) {
	vec3_t			spot, vel;
	localEntity_t	*le;

	count *= GORE_AMOUNT;
	while ( count-- > 0 ) {
		VectorSet( spot, org[0] + crandom() * radius, org[1] + crandom() * radius, org[2] + crandom() * radius * 0.7f );
		VectorSet( vel, crandom() * 45, crandom() * 45, 10 + random() * 35 );
		le = CG_SmokePuff( spot, vel, 26 + random() * 22, 0.55f, 0.02f, 0.02f, 0.45f, 1300 + random() * 1300, cg.time, 0, 0,
			cgs.media.smokePuffShader );
		le->refEntity.rotation = rand() % 360;
	}
}

static void CG_GoreDropHit( goreDrop_t *d, trace_t *tr ) {
	float	r;
	vec3_t	org, vel;

	d->endTime = 0;
	if ( tr->surfaceFlags & SURF_NOIMPACT ) {
		return;
	}
	r = d->size * ( 3 + random() * 4 );
	// fast drops leave streaks
	CG_GoreDecal( tr->endpos, tr->plane.normal, d->vel,
		r * ( 1 + VectorLength( d->vel ) * 0.0012f ), r, 0, qfalse );
	if ( tr->plane.normal[2] < -0.7f ) {
		// ceiling: comes loose again a bit later
		if ( rand() & 1 ) {
			VectorMA( tr->endpos, 1, tr->plane.normal, org );
			VectorClear( vel );
			CG_GoreDrop( org, vel, d->size, 400 + rand() % 3000 );
		}
	} else if ( tr->plane.normal[2] < 0.3f && d->size > 0.9f && ( rand() & 1 ) ) {
		CG_GoreDrip( tr->endpos, tr->plane.normal, 12 + random() * 50 );
	}
}

static void CG_AddGoreQuad( qhandle_t shader, const vec3_t a, const vec3_t b, const vec3_t side,
						   float wa, float wb, int red, int alpha ) {
	polyVert_t	v[4];
	int			i;

	VectorMA( a, -wa, side, v[0].xyz );
	VectorMA( a, wa, side, v[1].xyz );
	VectorMA( b, wb, side, v[2].xyz );
	VectorMA( b, -wb, side, v[3].xyz );
	for ( i = 0 ; i < 4 ; i++ ) {
		v[i].st[0] = ( i == 1 || i == 2 ) ? 1 : 0;
		v[i].st[1] = ( i >= 2 ) ? 1 : 0;
		v[i].modulate[0] = red;
		v[i].modulate[1] = v[i].modulate[2] = red / 14;
		v[i].modulate[3] = alpha;
	}
	trap_R_AddPolyToScene( shader, 4, v );
}

static void CG_RunDrops( float dt ) {
	int			i;
	goreDrop_t	*d;
	vec3_t		next, view, side, tail;
	trace_t		tr;
	float		len, width;

	for ( i = 0, d = drops ; i < MAX_DROPS ; i++, d++ ) {
		if ( !d->endTime || cg.time < d->startTime ) {
			continue;
		}
		if ( cg.time > d->endTime ) {
			d->endTime = 0;
			continue;
		}
		if ( dt > 0 ) {
			d->vel[2] -= DROP_GRAVITY * dt;
			VectorMA( d->org, dt, d->vel, next );
			CG_Trace( &tr, d->org, NULL, NULL, next, -1, CONTENTS_SOLID );
			if ( tr.startsolid ) {
				d->endTime = 0;
				continue;
			}
			if ( tr.fraction < 1 ) {
				CG_GoreDropHit( d, &tr );
				continue;
			}
			VectorCopy( next, d->org );
		}
		// a short streak along its path
		len = VectorLength( d->vel ) * 0.022f;
		if ( len < d->size * 1.5f ) {
			len = d->size * 1.5f;
		} else if ( len > 14 ) {
			len = 14;
		}
		VectorSubtract( d->org, cg.refdef.vieworg, view );
		// smaller right in front of your eyes, where it would be a big triangle
		width = ( VectorLength( view ) - 20 ) / 180;
		if ( width <= 0 || DotProduct( view, cg.refdef.viewaxis[0] ) < 0 ) {
			continue;		// too close or behind you
		}
		if ( width > 1 ) {
			width = 1;
		}
		len *= 0.3f + 0.7f * width;
		width *= d->size;
		VectorNormalize2( d->vel, tail );
		if ( VectorLength( tail ) < 0.5f ) {
			VectorSet( tail, 0, 0, -1 );
		}
		VectorMA( d->org, -len, tail, tail );
		CrossProduct( d->vel, view, side );
		if ( VectorNormalize( side ) < 0.01f ) {
			continue;
		}
		CG_AddGoreQuad( cgs.media.bloodDropShader, tail, d->org, side, width * 0.25f, width * 0.7f, 130, 235 );
	}
}

static void CG_AddDecals( void ) {
	int			i, j, age;
	goreDecal_t	*d;
	polyVert_t	v[MAX_VERTS_ON_POLY];
	float		grow, shade, alpha;
	vec3_t		delta;

	for ( i = 0, d = decals ; i < MAX_DECALS ; i++, d++ ) {
		if ( !d->endTime ) {
			continue;
		}
		if ( cg.time >= d->endTime ) {
			d->endTime = 0;
			continue;
		}
		// behind you? (its corners can't be further than this from the first)
		VectorSubtract( d->xyz[0], cg.refdef.vieworg, delta );
		if ( DotProduct( delta, cg.refdef.viewaxis[0] ) < -300 ) {
			continue;
		}
		age = cg.time - d->startTime;
		grow = 1;
		if ( age < d->growTime ) {
			grow = 0.12f + 0.88f * sqrt( (float)age / d->growTime );
		}
		shade = 1 - 0.6f * age / DECAL_TIME;		// blood goes dark as it dries
		alpha = 1;
		if ( d->endTime - cg.time < DECAL_FADE ) {
			alpha = (float)( d->endTime - cg.time ) / DECAL_FADE;
		}
		for ( j = 0 ; j < d->numVerts ; j++ ) {
			VectorCopy( d->xyz[j], v[j].xyz );
			v[j].st[0] = 0.5f + ( d->st[j][0] - 0.5f ) / grow;
			v[j].st[1] = 0.5f + ( d->st[j][1] - 0.5f ) / grow;
			v[j].modulate[0] = v[j].modulate[1] = v[j].modulate[2] = d->ash ? 14 : 255 * shade;
			v[j].modulate[3] = 255 * alpha;
		}
		trap_R_AddPolyToScene( cgs.media.bloodDecalShader, d->numVerts, v );
	}
}

static void CG_AddDrips( void ) {
	int			i, age;
	goreDrip_t	*d;
	float		f, len, alpha;
	vec3_t		end, tip;

	for ( i = 0, d = drips ; i < MAX_DRIPS ; i++, d++ ) {
		if ( cg.time >= d->endTime || cg.time <= d->startTime ) {
			continue;
		}
		age = cg.time - d->startTime;
		len = CG_DripLength( d->length, age );
		alpha = 1;
		if ( d->endTime - cg.time < DECAL_FADE ) {
			alpha = (float)( d->endTime - cg.time ) / DECAL_FADE;
		}
		VectorMA( d->start, len, d->down, end );
		VectorMA( end, d->width * 1.6f, d->down, tip );
		f = 110 - 60.0f * age / DECAL_TIME;
		if ( d->width > 2 ) {
			// a smear from something sliding down: ragged, like the stains
			CG_AddGoreQuad( cgs.media.bloodDecalShader, d->start, tip, d->side, d->width * 1.3f, d->width * 2, f * 2.2f, 255 * alpha );
			continue;
		}
		CG_AddGoreQuad( cgs.media.bloodDripShader, d->start, end, d->side, d->width * 0.45f, d->width, f, 225 * alpha );
		CG_AddGoreQuad( cgs.media.bloodDripShader, end, tip, d->side, d->width, d->width * 0.3f, f, 225 * alpha );
	}
}

/*
======================================================================

BLOOD ON THE SCREEN

======================================================================
*/

// blood in your face, if you were close to it and looking at it
static void CG_GoreScreen( const vec3_t org, float range, int count ) {
	vec3_t			dir;
	trace_t			tr;
	float			dist;
	goreScreen_t	*s;

	if ( cg.renderingThirdPerson ) {
		return;
	}
	VectorSubtract( org, cg.refdef.vieworg, dir );
	dist = VectorNormalize( dir );
	if ( dist > range || ( dist > 40 && DotProduct( dir, cg.refdef.viewaxis[0] ) < 0.4f ) ) {
		return;
	}
	CG_Trace( &tr, cg.refdef.vieworg, NULL, NULL, org, -1, CONTENTS_SOLID );
	if ( tr.fraction < 1 ) {
		return;
	}
	count *= GORE_AMOUNT;
	while ( count-- > 0 ) {
		s = &screenBlood[nextScreen];
		nextScreen = ( nextScreen + 1 ) % MAX_SCREEN_BLOOD;
		s->startTime = cg.time + rand() % 80 + 1;
		s->size = 50 + random() * 110;
		s->run = 30 + random() * 90;
		// around the edges, so you can still aim
		s->x = random() * 230;
		if ( rand() & 1 ) {
			s->x = 640 - s->x;
		}
		s->y = random() * 330;
	}
}

void CG_DrawGoreScreen( void ) {
	int				i, age;
	goreScreen_t	*s;
	float			f, x, y, w, h, slide;
	vec4_t			color;

	for ( i = 0, s = screenBlood ; i < MAX_SCREEN_BLOOD ; i++, s++ ) {
		if ( !s->startTime || cg.time < s->startTime ) {
			continue;
		}
		age = cg.time - s->startTime;
		if ( age >= SCREEN_BLOOD_TIME ) {
			s->startTime = 0;
			continue;
		}
		f = (float)age / SCREEN_BLOOD_TIME;
		color[0] = color[1] = color[2] = 1;
		color[3] = 0.85f * ( 1 - f * f );
		slide = s->run * f;

		trap_R_SetColor( color );
		x = s->x - s->size / 2;
		y = s->y - s->size / 2 + slide * 0.25f;
		w = h = s->size;
		CG_AdjustFrom640( &x, &y, &w, &h );
		trap_R_DrawStretchPic( x, y, w, h, 0, 0, 1, 1, cgs.media.bloodScreenShader );

		// and a run below it
		color[0] = 0.4f;
		color[1] = color[2] = 0.02f;
		color[3] *= 0.8f;
		trap_R_SetColor( color );
		x = s->x - 1.5f;
		y = s->y + slide * 0.25f;
		w = 3;
		h = s->size * 0.25f + slide;
		CG_AdjustFrom640( &x, &y, &w, &h );
		trap_R_DrawStretchPic( x, y, w, h, 0, 0, 0, 0, cgs.media.whiteShader );
	}
	trap_R_SetColor( NULL );
}

/*
======================================================================

GIBS

======================================================================
*/

#define NUM_GIB_MODELS	11

static qhandle_t CG_GibModel( int i ) {
	switch ( i % NUM_GIB_MODELS ) {
	case 0: return cgs.media.gibSkull;
	case 1: return cgs.media.gibChest;
	case 2: return cgs.media.gibAbdomen;
	case 3: return cgs.media.gibIntestine;
	case 4: return cgs.media.gibLeg;
	case 5: return cgs.media.gibArm;
	case 6: return cgs.media.gibBrain;
	case 7: return cgs.media.gibForearm;
	case 8: return cgs.media.gibFoot;
	case 9: return cgs.media.gibLeg;
	default: return cgs.media.gibFist;
	}
}

// burnt gibs are black and leave smoke instead of blood
static localEntity_t *CG_GoreGib( const vec3_t org, const vec3_t vel, int model, qboolean burnt ) {
	localEntity_t	*le;
	refEntity_t		*re;
	int				i;

	le = CG_AllocLocalEntity();
	re = &le->refEntity;
	le->leType = LE_FRAGMENT;
	le->leFlags = LEF_GORE | LEF_TUMBLE;
	le->startTime = cg.time;
	le->endTime = cg.time + 9000 + random() * 5000;

	VectorCopy( org, re->origin );
	AxisCopy( axisDefault, re->axis );
	re->hModel = CG_GibModel( model );
	if ( burnt ) {
		le->leFlags |= LEF_BURNT;
		re->customShader = cgs.media.charredShader;
	}

	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time;
	VectorCopy( org, le->pos.trBase );
	VectorCopy( vel, le->pos.trDelta );

	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	for ( i = 0 ; i < 3 ; i++ ) {
		le->angles.trBase[i] = random() * 360;
		le->angles.trDelta[i] = crandom() * 500;
	}

	le->bounceFactor = 0.45f;
	le->leBounceSoundType = LEBS_BLOOD;
	le->leMarkType = burnt ? LEMT_BURN : LEMT_BLOOD;
	return le;
}

// le->radius of a gib is its size (0 = normal). Turning it resets that, so
// this is called again after every turn
void CG_GoreGibScale( localEntity_t *le ) {
	int		i;

	if ( !le->radius ) {
		return;
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorScale( le->refEntity.axis[i], le->radius, le->refEntity.axis[i] );
	}
	le->refEntity.nonNormalizedAxes = qtrue;
}

// small lumps of meat, mostly following dir
static void CG_GoreChunks( const vec3_t org, const vec3_t dir, float speed, float sideways, int count, int flags ) {
	localEntity_t	*le;
	vec3_t			v;

	count *= GORE_AMOUNT;
	while ( count-- > 0 ) {
		VectorScale( dir, speed * ( 0.5f + random() ), v );
		v[0] += crandom() * sideways;
		v[1] += crandom() * sideways;
		v[2] += crandom() * sideways * 0.6f + 90;
		le = CG_GoreGib( org, v, 2 + ( rand() & 1 ), qfalse );		// abdomen or intestine
		le->radius = 0.25f + random() * 0.3f;
		le->leFlags |= flags;
	}
}

// their own head
static void CG_GoreHead( const vec3_t org, const vec3_t dir, int clientNum ) {
	localEntity_t	*le;
	clientInfo_t	*ci;
	vec3_t			v, spot;

	ci = &cgs.clientinfo[clientNum];
	if ( !ci->infoValid || !ci->headModel ) {
		return;
	}
	VectorCopy( org, spot );
	spot[2] += 26;
	VectorScale( dir, 130, v );
	v[0] += crandom() * 50;
	v[1] += crandom() * 50;
	v[2] = 290 + random() * 90;
	le = CG_GoreGib( spot, v, 0, qfalse );
	le->refEntity.hModel = ci->headModel;
	le->refEntity.customSkin = ci->headSkin;
	le->leFlags |= LEF_HEAD;
	le->endTime = cg.time + 25000;
	le->bounceFactor = 0.55f;
}

static void CG_GoreGibs( const vec3_t org, const vec3_t push, float sideways, float up,
						int count, int burntOneIn ) {
	int		i;
	vec3_t	v;

	count *= GORE_AMOUNT;
	for ( i = 0 ; i < count ; i++ ) {
		v[0] = crandom() * sideways + push[0];
		v[1] = crandom() * sideways + push[1];
		v[2] = up * ( 0.4f + random() ) + push[2];
		CG_GoreGib( org, v, i, burntOneIn && ( i % burntOneIn ) == 0 );
	}
}

// a gib in flight (called instead of the normal blood puffs)
void CG_GoreGibTrail( localEntity_t *le ) {
	vec3_t	vel, up;
	int		step;

	step = ( ( le->leFlags & LEF_BURNT ) ? 90 : 55 ) / GORE_AMOUNT;
	if ( le->radius ) {
		step *= 3;		// a small lump
	}
	if ( cg.time / step == ( cg.time - cg.frametime ) / step ) {
		return;
	}
	if ( le->leFlags & LEF_BURNT ) {
		VectorSet( up, 0, 0, 25 );
		CG_SmokePuff( le->refEntity.origin, up, 9, 0.25f, 0.25f, 0.25f, 0.6f, 900, cg.time, 0, 0,
			cgs.media.smokePuffShader );
		return;
	}
	BG_EvaluateTrajectoryDelta( &le->pos, cg.time, vel );
	VectorScale( vel, 0.35f, vel );
	vel[0] += crandom() * 25;
	vel[1] += crandom() * 25;
	CG_GoreDrop( le->refEntity.origin, vel, 0.5f + random(), 0 );
}

// a gib hits something. qtrue = it stuck there
qboolean CG_GoreGibHit( localEntity_t *le, trace_t *tr ) {
	float		r;
	goreDrip_t	*d;

	if ( le->leMarkType != LEMT_BLOOD ) {
		return qfalse;
	}
	le->leMarkType = LEMT_NONE;		// one splat each
	r = 12 + random() * 16;
	if ( le->radius ) {
		r *= 0.6f;
	}
	CG_GoreDecal( tr->endpos, tr->plane.normal, NULL, r, r, 0, qfalse );
	CG_GoreSpray( le->refEntity.origin, tr->plane.normal, 0.9f, 40, 160, 4 );

	if ( ( tr->surfaceFlags & SURF_NOIMPACT ) || tr->plane.normal[2] > 0.3f
		|| ( random() > 0.6f && !( le->leFlags & LEF_PINNED ) ) ) {
		return qfalse;
	}
	// stuck to the wall or ceiling for a moment. It slides down slowly and
	// leaves a smear (a wide run of blood that grows just as fast)
	d = CG_GoreDrip( tr->endpos, tr->plane.normal, 40 + random() * 50 );
	le->color[0] = 0;
	if ( d ) {
		d->startTime = cg.time;
		if ( !( le->leFlags & LEF_PINNED ) ) {
			d->width = le->radius ? 2.5f : 5;
			le->color[0] = d->length;
			le->lifeRate = cg.time;
			VectorCopy( d->down, le->angles.trBase );
		}
	}
	CG_FragmentBounceSound( le, tr );
	VectorMA( tr->endpos, 2, tr->plane.normal, le->pos.trBase );
	VectorCopy( le->pos.trBase, le->refEntity.origin );
	VectorClear( le->pos.trDelta );
	le->pos.trType = TR_STATIONARY;
	le->fadeInTime = cg.time + 1200 + rand() % 3500;		// when it lets go
	if ( le->leFlags & LEF_PINNED ) {
		le->fadeInTime = le->endTime + 1;	// never
	}
	return qtrue;
}

// qtrue while a gib is stuck to a wall
qboolean CG_GoreGibStuck( localEntity_t *le ) {
	if ( !le->fadeInTime ) {
		return qfalse;
	}
	if ( cg.time < le->fadeInTime ) {
		if ( le->color[0] > 0 ) {
			VectorMA( le->pos.trBase, CG_DripLength( le->color[0], cg.time - (int)le->lifeRate ),
				le->angles.trBase, le->refEntity.origin );
		}
		return qtrue;
	}
	le->fadeInTime = 0;
	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time;
	VectorCopy( le->refEntity.origin, le->pos.trBase );
	VectorClear( le->pos.trDelta );
	le->leFlags &= ~LEF_TUMBLE;
	return qfalse;
}

/*
=================
CG_GoreKick

Heads and other pieces on the floor get kicked around by whoever runs into them
=================
*/
static void CG_GoreKick( void ) {
	int				i, n, num;
	centity_t		*cent;
	localEntity_t	*le;
	vec3_t			org[MAX_CLIENTS], vel[MAX_CLIENTS], angles;

	n = 0;
	for ( i = -1 ; i < cg.snap->numEntities && n < MAX_CLIENTS ; i++ ) {
		if ( i < 0 ) {
			if ( cg.predictedPlayerState.pm_type != PM_NORMAL ) {
				continue;
			}
			VectorCopy( cg.predictedPlayerState.origin, org[n] );
			VectorCopy( cg.predictedPlayerState.velocity, vel[n] );
		} else {
			num = cg.snap->entities[i].number;
			cent = &cg_entities[num];
			if ( cent->currentState.eType != ET_PLAYER || num == cg.snap->ps.clientNum
				|| ( cent->currentState.eFlags & EF_DEAD ) ) {
				continue;
			}
			VectorCopy( cent->lerpOrigin, org[n] );
			VectorCopy( cent->currentState.pos.trDelta, vel[n] );
		}
		vel[n][2] = 0;
		org[n][2] -= 20;		// feet
		if ( VectorLength( vel[n] ) > 120 ) {
			n++;
		}
	}
	for ( le = cg_activeLocalEntities.next ; le != &cg_activeLocalEntities ; le = le->next ) {
		if ( le->leType != LE_FRAGMENT || !( le->leFlags & LEF_GORE )
			|| le->fadeInTime ) {
			continue;
		}
		if ( le->pos.trType == TR_STATIONARY && ( le->leFlags & LEF_HEAD ) && ( le->leFlags & LEF_TUMBLE ) ) {
			// came to rest: stand it up, looking at somebody
			le->leFlags &= ~LEF_TUMBLE;
			VectorSet( angles, 0, random() * 360, 0 );
			AnglesToAxis( angles, le->refEntity.axis );
			le->refEntity.origin[2] += 2;
		}
		if ( le->pos.trType != TR_STATIONARY && cg.time - le->angles.trTime < 600 ) {
			continue;		// just came off somebody, or just got kicked
		}
		for ( i = 0 ; i < n ; i++ ) {
			if ( fabs( le->refEntity.origin[2] - org[i][2] ) > 24
				|| Distance( le->refEntity.origin, org[i] ) > KICK_DIST ) {
				continue;
			}
			le->refEntity.origin[2] += 2;
			VectorCopy( le->refEntity.origin, le->pos.trBase );
			VectorScale( vel[i], 1.1f + random() * 0.5f, le->pos.trDelta );
			le->pos.trDelta[0] += crandom() * 60;
			le->pos.trDelta[1] += crandom() * 60;
			le->pos.trDelta[2] = 130 + random() * 110;
			le->pos.trType = TR_GRAVITY;
			le->pos.trTime = cg.time;
			le->leFlags |= LEF_TUMBLE;
			le->angles.trTime = cg.time;
			le->leBounceSoundType = LEBS_BLOOD;
			if ( !( le->leFlags & LEF_BURNT ) ) {
				CG_GoreSpray( le->refEntity.origin, NULL, 0, 40, 160, 2 );
			}
			break;
		}
	}
}

/*
=================
CG_GoreBlackHoles

Black hole BFG balls in flight pull gibs and blood along too, like they pull
players (G_BlackHolePull)
=================
*/
static float CG_HolePull( const vec3_t hole, const vec3_t org, vec3_t dir ) {
	float	dist, pull;

	VectorSubtract( hole, org, dir );
	dist = VectorNormalize( dir );
	if ( dist > BLACKHOLE_RANGE * 0.6f ) {
		return 0;
	}
	if ( dist < BLACKHOLE_MIN_DIST ) {
		dist = BLACKHOLE_MIN_DIST;
	}
	pull = BLACKHOLE_STRENGTH * 2 / ( dist * dist );	// lighter than a whole player
	return pull > BLACKHOLE_MAX_PULL ? BLACKHOLE_MAX_PULL : pull;
}

static void CG_GoreBlackHoles( float dt ) {
	int				i, j;
	entityState_t	*es;
	localEntity_t	*le;
	vec3_t			hole, dir, vel;
	float			pull;

	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		es = &cg.snap->entities[i];
		// a normal BFG ball (mm_blackhole 0) is faster and doesn't pull
		if ( es->eType != ET_MISSILE || es->weapon != WP_BFG
			|| VectorLength( es->pos.trDelta ) > BLACKHOLE_SPEED * 1.5f ) {
			continue;
		}
		VectorCopy( cg_entities[es->number].lerpOrigin, hole );
		for ( le = cg_activeLocalEntities.next ; le != &cg_activeLocalEntities ; le = le->next ) {
			if ( le->leType != LE_FRAGMENT || !( le->leFlags & LEF_GORE ) ) {
				continue;
			}
			pull = CG_HolePull( hole, le->refEntity.origin, dir );
			if ( pull < 400 ) {
				continue;		// too weak to lift it
			}
			if ( le->pos.trType == TR_STATIONARY ) {
				VectorClear( vel );
				le->refEntity.origin[2] += 1;
			} else {
				BG_EvaluateTrajectoryDelta( &le->pos, cg.time, vel );
			}
			VectorMA( vel, pull * dt, dir, le->pos.trDelta );
			VectorCopy( le->refEntity.origin, le->pos.trBase );
			le->pos.trType = TR_GRAVITY;
			le->pos.trTime = cg.time;
			le->fadeInTime = 0;
		}
		for ( j = 0 ; j < MAX_DROPS ; j++ ) {
			if ( drops[j].endTime && cg.time >= drops[j].startTime ) {
				pull = CG_HolePull( hole, drops[j].org, dir );
				VectorMA( drops[j].vel, pull * dt, dir, drops[j].vel );
			}
		}
	}
}

/*
======================================================================

THE BLACK HOLE'S VICTIMS: the body is torn up, spirals into one point,
stretching as it goes, and what doesn't fit bursts back out

======================================================================
*/

static void CG_GoreImplode( const vec3_t org ) {
	goreImplosion_t	*im;
	int				i;

	im = &implosions[nextImplosion];
	nextImplosion = ( nextImplosion + 1 ) % MAX_IMPLOSIONS;
	VectorCopy( org, im->org );
	im->org[2] += 16;
	im->startTime = cg.time;
	im->nextDrops = cg.time;
	for ( i = 0 ; i < IMPLODE_PIECES ; i++ ) {
		im->phase[i] = i * 2 * M_PI / IMPLODE_PIECES + crandom() * 0.3f;
		im->dist[i] = 35 + random() * 45;
		im->height[i] = crandom() * 35;
	}
}

static void CG_RunImplosions( void ) {
	int				i, k;
	goreImplosion_t	*im;
	refEntity_t		re;
	float			f, in, angle, s, c, stretch, squeeze;
	vec3_t			vel, zero;

	for ( k = 0, im = implosions ; k < MAX_IMPLOSIONS ; k++, im++ ) {
		if ( !im->startTime ) {
			continue;
		}
		f = (float)( cg.time - im->startTime ) / IMPLODE_TIME;
		if ( f >= 1 ) {
			im->startTime = 0;
			VectorClear( zero );
			CG_GoreSpray( im->org, NULL, 0, 250, 750, 60 );
			// and a flat ring of it
			for ( i = 0 ; i < 60 * GORE_AMOUNT ; i++ ) {
				angle = i * 2 * M_PI / ( 60 * GORE_AMOUNT );
				VectorSet( vel, cos( angle ) * 800, sin( angle ) * 800, 90 );
				CG_GoreDrop( im->org, vel, 1 + random() * 0.6f, 0 );
			}
			CG_GoreGibs( im->org, zero, 350, 300, 4, 0 );
			CG_GoreScreen( im->org, 350, 6 );
			trap_S_StartSound( im->org, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.gibSound );
			continue;
		}
		in = 1 - f * f;
		for ( i = 0 ; i < IMPLODE_PIECES ; i++ ) {
			// faster and faster towards the middle
			angle = im->phase[i] + 3 * f + 14 * f * f * f;
			c = cos( angle );
			s = sin( angle );
			memset( &re, 0, sizeof( re ) );
			re.hModel = CG_GibModel( i );
			VectorSet( re.origin, im->org[0] + c * im->dist[i] * in,
				im->org[1] + s * im->dist[i] * in, im->org[2] + im->height[i] * in );
			VectorCopy( im->org, re.lightingOrigin );
			re.renderfx = RF_LIGHTING_ORIGIN;
			// long along its path, thin across it
			stretch = 1 + 3 * f * f;
			squeeze = 1 - 0.75f * f;
			VectorSet( re.axis[0], -s * stretch, c * stretch, 0 );
			VectorSet( re.axis[1], -c * squeeze, -s * squeeze, 0 );
			VectorSet( re.axis[2], 0, 0, squeeze );
			re.nonNormalizedAxes = qtrue;
			trap_R_AddRefEntityToScene( &re );

			if ( cg.time >= im->nextDrops ) {
				VectorSet( vel, -s * 180 - c * 260, c * 180 - s * 260, 120 );
				CG_GoreDrop( re.origin, vel, 0.6f + random() * 0.8f, 0 );
			}
		}
		if ( cg.time >= im->nextDrops ) {
			im->nextDrops = cg.time + 50 / GORE_AMOUNT;
		}
		trap_R_AddLightToScene( im->org, 100 + 150 * f, 0.5f, 0.1f, 0.9f );
	}
}

/*
======================================================================

DEATHS

======================================================================
*/

typedef enum {
	GORE_BLEED,			// machine gun and anything else: a slowing heartbeat
	GORE_SHOT,			// shotgun: torn open
	GORE_RAIL,			// out the back, all over the wall
	GORE_SAW,			// gauntlet: cut artery
	GORE_BLAST,			// explosives
	GORE_CHAR,			// lightning gun
	GORE_MELT,			// plasma
	GORE_HOLE,			// black hole BFG
	GORE_SPLAT			// crushed, fell, telefragged
} goreStyle_t;

static goreStyle_t CG_GoreStyle( int mod ) {
	switch ( mod ) {
	case MOD_SHOTGUN:
		return GORE_SHOT;
	case MOD_RAILGUN:
		return GORE_RAIL;
	case MOD_GAUNTLET:
		return GORE_SAW;
	case MOD_GRENADE:
	case MOD_GRENADE_SPLASH:
	case MOD_ROCKET:
	case MOD_ROCKET_SPLASH:
		return GORE_BLAST;
	case MOD_LIGHTNING:
		return GORE_CHAR;
	case MOD_PLASMA:
	case MOD_PLASMA_SPLASH:
		return GORE_MELT;
	case MOD_BFG:
	case MOD_BFG_SPLASH:
		return GORE_HOLE;
	case MOD_CRUSH:
	case MOD_FALLING:
	case MOD_TELEFRAG:
		return GORE_SPLAT;
	default:
		return GORE_BLEED;
	}
}

// which way the shot was going
static void CG_GoreShotDir( const vec3_t org, int victim, int killer, vec3_t dir ) {
	if ( killer >= 0 && killer < MAX_CLIENTS && killer != victim
		&& ( cg_entities[killer].currentValid || killer == cg.snap->ps.clientNum ) ) {
		VectorSubtract( org, cg_entities[killer].lerpOrigin, dir );
		if ( VectorNormalize( dir ) > 1 ) {
			return;
		}
	}
	VectorSet( dir, crandom(), crandom(), 0.3f );
	VectorNormalize( dir );
}

/*
=================
CG_GoreWound

What flies off when they die, whether or not the body stays in one piece
=================
*/
static void CG_GoreWound( const vec3_t origin, int style, const vec3_t dir ) {
	trace_t		tr;
	vec3_t		org, end, spot;
	int			i;

	VectorCopy( origin, org );
	org[2] += 12;

	switch ( style ) {
	case GORE_RAIL:
		CG_GoreSpray( org, dir, 0.16f, 450, 1000, 60 );
		// and a big one straight on the wall behind them
		VectorMA( org, 450, dir, end );
		CG_Trace( &tr, org, NULL, NULL, end, -1, CONTENTS_SOLID );
		if ( tr.fraction < 1 && !tr.startsolid && !( tr.surfaceFlags & SURF_NOIMPACT ) ) {
			CG_GoreDecal( tr.endpos, tr.plane.normal, NULL, 74, 74, 150, qtrue );
			for ( i = 0 ; i < 9 * GORE_AMOUNT ; i++ ) {
				VectorSet( spot, crandom(), crandom(), crandom() );
				VectorMA( spot, -DotProduct( spot, tr.plane.normal ), tr.plane.normal, spot );
				VectorMA( tr.endpos, 32, spot, spot );
				CG_GoreDrip( spot, tr.plane.normal, 40 + random() * 90 );
			}
		}
		CG_GoreChunks( org, dir, 800, 60, 4, LEF_PINNED );	// nailed to that wall
		break;
	case GORE_SHOT:
		CG_GoreSpray( org, dir, 0.55f, 200, 650, 55 );
		CG_GoreChunks( org, dir, 420, 160, 7, 0 );
		break;
	case GORE_BLAST:
		CG_GoreSpray( org, NULL, 0, 200, 600, 60 );
		CG_GoreMist( org, 5, 34 );
		CG_GoreRain( org, 130, 45 );
		break;
	case GORE_SAW:
		CG_GoreSpray( org, NULL, 0, 100, 350, 40 );
		break;
	case GORE_CHAR:
	case GORE_MELT:
	case GORE_HOLE:
		break;		// nothing left to spray
	default:
		CG_GoreSpray( org, dir, 0.7f, 120, 400, 25 );
		break;
	}
}

// EV_DEATH*: they died and the body is still there
void CG_GoreDeath( centity_t *cent, int killer ) {
	entityState_t	*es;
	goreBleeder_t	*b;
	vec3_t			dir;

	es = &cent->currentState;
	if ( es->clientNum >= 0 && es->clientNum < MAX_CLIENTS ) {
		clientDeathTime[es->clientNum] = cg.time;
		woundedUntil[es->clientNum] = 0;
	}
	if ( !CG_GoreOn() ) {
		return;
	}
	CG_GoreShotDir( cent->lerpOrigin, es->number, killer, dir );
	CG_GoreWound( cent->lerpOrigin, CG_GoreStyle( es->generic1 ), dir );
	if ( CG_GoreStyle( es->generic1 ) == GORE_SAW ) {
		CG_GoreScreen( cent->lerpOrigin, 200, 7 );
		if ( cg_gibs.integer && es->clientNum >= 0 && es->clientNum < MAX_CLIENTS ) {
			CG_GoreHead( cent->lerpOrigin, dir, es->clientNum );	// (CG_GoreHeadless)
		}
	} else if ( CG_GoreStyle( es->generic1 ) != GORE_CHAR ) {
		CG_GoreScreen( cent->lerpOrigin, 130, 3 );
	}

	b = &bleeders[nextBleeder];
	nextBleeder = ( nextBleeder + 1 ) % MAX_BLEEDERS;
	memset( b, 0, sizeof( *b ) );
	b->entityNum = es->number;
	b->mod = es->generic1;
	b->startTime = cg.time;
	b->nextSpurt = cg.time + 150;
	b->yaw = random() * 360;
	VectorCopy( cent->lerpOrigin, b->org );
}

// EV_GIB_PLAYER. qfalse = do the normal Quake 3 gibs
qboolean CG_GoreGibPlayer( centity_t *cent, int killer ) {
	vec3_t	dir, push, org;
	int		i, style;

	if ( !CG_GoreOn() || !cg_gibs.integer ) {
		return qfalse;
	}
	for ( i = 0 ; i < MAX_BLEEDERS ; i++ ) {
		if ( bleeders[i].entityNum == cent->currentState.number ) {
			bleeders[i].startTime = 0;		// no corpse left to bleed
		}
	}
	if ( cent->currentState.number < MAX_CLIENTS ) {
		woundedUntil[cent->currentState.number] = 0;
	}
	style = CG_GoreStyle( cent->currentState.generic1 );
	VectorCopy( cent->lerpOrigin, org );
	CG_GoreShotDir( org, cent->currentState.number, killer, dir );

	if ( style == GORE_HOLE ) {
		CG_GoreImplode( org );
		return qtrue;
	}
	CG_GoreWound( org, style, dir );
	CG_GoreScreen( org, 220, 6 );
	VectorClear( push );

	switch ( style ) {
	case GORE_BLAST:		// twice the pieces, some still burning
		CG_GoreGibs( org, push, 420, 420, NUM_GIB_MODELS * 2, 3 );
		CG_GorePool( org, POOL_RADIUS * 1.4f, 400 );
		CG_GoreStreaks( org, 5, 70 );
		break;
	case GORE_RAIL:			// everything follows the beam
		VectorScale( dir, 450, push );
		CG_GoreGibs( org, push, 110, 180, NUM_GIB_MODELS, 0 );
		CG_GoreChunks( org, dir, 800, 90, 5, LEF_PINNED );
		break;
	case GORE_CHAR:			// falls apart like burnt wood
		CG_GoreGibs( org, push, 130, 130, NUM_GIB_MODELS, 1 );
		break;
	case GORE_SPLAT:		// flat
		CG_GoreGibs( org, push, 380, 60, NUM_GIB_MODELS, 0 );
		for ( i = 0 ; i < 60 * GORE_AMOUNT ; i++ ) {
			VectorSet( dir, crandom() * 600, crandom() * 600, 20 + random() * 60 );
			CG_GoreDrop( org, dir, 0.8f + random(), 0 );
		}
		CG_GorePool( org, POOL_RADIUS * 2, 250 );
		CG_GoreStreaks( org, 9, 105 );
		break;
	default:
		VectorScale( dir, 150, push );
		CG_GoreGibs( org, push, 250, 330, NUM_GIB_MODELS + 4, 0 );
		CG_GoreSpray( org, NULL, 0, 150, 450, 30 );
		CG_GorePool( org, POOL_RADIUS, 600 );
		break;
	}
	return qtrue;
}

// somebody lost health: they leave a trail for a while (CG_GoreWounded)
void CG_GorePain( int clientNum ) {
	if ( clientNum >= 0 && clientNum < MAX_CLIENTS ) {
		woundedUntil[clientNum] = cg.time + WOUND_TIME;
	}
}

// somebody got hit but may well live
void CG_GoreHit( const vec3_t origin, int entityNum ) {
	if ( !CG_GoreOn() || ( entityNum == cg.snap->ps.clientNum && !cg.renderingThirdPerson ) ) {
		return;
	}
	CG_GoreSpray( origin, NULL, 0, 60, 260, 4 );
}

/*
=================
CG_RunBleeders

Corpses that just died: spurts to a slowing heartbeat, then a pool
=================
*/
// a jagged spark between two places on the body
static void CG_GoreSpark( const vec3_t org ) {
	polyVert_t	v[4];
	vec3_t		a, b, view, side;
	int			i, j;

	VectorSet( a, org[0] + crandom() * 24, org[1] + crandom() * 24, org[2] - 18 );
	for ( i = 0 ; i < 5 ; i++ ) {
		VectorSet( b, a[0] + crandom() * 13, a[1] + crandom() * 13, a[2] + crandom() * 9 + 2 );
		VectorSubtract( b, a, side );
		VectorSubtract( a, cg.refdef.vieworg, view );
		CrossProduct( side, view, side );
		VectorNormalize( side );
		VectorMA( a, -0.5f, side, v[0].xyz );
		VectorMA( a, 0.5f, side, v[1].xyz );
		VectorMA( b, 0.5f, side, v[2].xyz );
		VectorMA( b, -0.5f, side, v[3].xyz );
		for ( j = 0 ; j < 4 ; j++ ) {
			v[j].st[0] = v[j].st[1] = 0;
			v[j].modulate[0] = 170;
			v[j].modulate[1] = 215;
			v[j].modulate[2] = v[j].modulate[3] = 255;
		}
		trap_R_AddPolyToScene( cgs.media.bloodDropShader, 4, v );
		VectorCopy( b, a );
	}
}

static void CG_RunBleeders( void ) {
	int				i, age, style, n;
	goreBleeder_t	*b;
	centity_t		*cent;
	vec3_t			dir, angles, up;

	for ( i = 0, b = bleeders ; i < MAX_BLEEDERS ; i++, b++ ) {
		if ( !b->startTime ) {
			continue;
		}
		age = cg.time - b->startTime;
		if ( age > 6000 ) {
			b->startTime = 0;
			continue;
		}
		cent = &cg_entities[b->entityNum];
		if ( age < 1700 && ( cent->currentState.eFlags & EF_DEAD ) ) {
			VectorCopy( cent->lerpOrigin, b->org );		// still falling
		}
		style = CG_GoreStyle( b->mod );

		if ( age > 1300 && !b->pooled ) {
			b->pooled = qtrue;
			if ( style == GORE_MELT ) {
				CG_GorePool( b->org, POOL_RADIUS * 1.5f, 4000 );
			} else if ( style != GORE_CHAR ) {
				CG_GorePool( b->org, POOL_RADIUS * ( style == GORE_SAW ? 1.4f : 1 ), 7000 );
			}
		}

		if ( style == GORE_CHAR ) {
			if ( age < 1200 && ( rand() & 1 ) ) {
				trap_R_AddLightToScene( b->org, 80 + random() * 80, 0.4f, 0.6f, 1 );
			}
			if ( age < TWITCH_TIME ) {
				CG_GoreSpark( b->org );
				CG_GoreSpark( b->org );
			}
			if ( age > ASH_START && !b->ashed ) {
				b->ashed = qtrue;
				decalAsh = qtrue;
				CG_GoreDecal2Floor( b->org, 44, ASH_TIME );
				decalAsh = qfalse;
			}
			if ( cg.time >= b->nextSmoke ) {
				b->nextSmoke = cg.time + ( ( age > ASH_START && age < ASH_START + ASH_TIME ) ? 45 : 140 / GORE_AMOUNT );
				VectorCopy( b->org, dir );
				dir[0] += crandom() * 22;
				dir[1] += crandom() * 22;
				dir[2] -= 14;
				VectorSet( up, 0, 0, 35 + random() * 20 );
				CG_SmokePuff( dir, up, 16, 0.2f, 0.2f, 0.2f, 0.5f * ( 1 - age / 6000.0f ), 1600, cg.time, 0, 0,
					cgs.media.smokePuffShader );
			}
			continue;
		}
		if ( cg.time < b->nextSpurt ) {
			continue;
		}
		if ( style == GORE_MELT ) {
			// bubbling
			if ( age > MELT_START && age < MELT_START + MELT_TIME ) {
				b->nextSpurt = cg.time + 90 / GORE_AMOUNT;
				trap_R_AddLightToScene( b->org, 90 + random() * 50, 0.45f, 0.2f, 1 );
				if ( rand() & 1 ) {		// steam
					VectorSet( up, crandom() * 8, crandom() * 8, 40 + random() * 25 );
					CG_SmokePuff( dir, up, 9 + random() * 7, 0.75f, 0.6f, 0.8f, 0.3f, 1100, cg.time, 0, 0,
						cgs.media.smokePuffShader );
				}
				VectorCopy( b->org, dir );
				dir[0] += crandom() * 24;
				dir[1] += crandom() * 24;
				dir[2] -= 18;
				VectorSet( up, crandom() * 30, crandom() * 30, 60 + random() * 90 );
				CG_GoreDrop( dir, up, 0.8f + random(), 0 );
			}
			continue;
		}
		// each beat weaker and later than the last
		if ( age > ( style == GORE_SAW ? 5000 : 3500 ) ) {
			continue;
		}
		b->nextSpurt = cg.time + 380 + age / 8;
		VectorSet( angles, -62 + crandom() * 6, b->yaw + age * 0.02f, 0 );
		AngleVectors( angles, dir, NULL, NULL );
		n = ( style == GORE_SAW ) ? 26 : 12;
		n -= n * age / 6000;
		VectorCopy( b->org, up );
		up[2] -= ( age < 700 ) ? 0 : 14;
		CG_GoreSpray( up, dir, 0.12f, 170 * ( 1 - age / 7000.0f ), ( style == GORE_SAW ? 420 : 300 ) * ( 1 - age / 7000.0f ), n );
	}
}

/*
=================
CG_GoreCorpse

Called for the legs of every player drawn, before the rest is attached to them.
How a corpse looks: burnt black and then falling to ash, or melting into the
floor. qtrue = there's nothing left of it to draw.
=================
*/
qboolean CG_GoreCorpse( centity_t *cent, refEntity_t *legs, refEntity_t *torso, refEntity_t *head ) {
	entityState_t	*es;
	int				age, style, num;
	float			f, flat, wide;

	es = &cent->currentState;
	if ( !( es->eFlags & EF_DEAD ) || !CG_GoreOn() ) {
		return qfalse;
	}
	style = CG_GoreStyle( es->generic1 );
	if ( style != GORE_MELT && style != GORE_CHAR ) {
		return qfalse;
	}

	// a corpse gets a new entity number when its player respawns: remember
	// when it died from the moment we first see it
	num = es->number;
	if ( corpseSeenFrame[num] < cg.clientFrame - 1 || corpseSeenFrame[num] > cg.clientFrame || num < MAX_CLIENTS ) {
		corpseDeathTime[num] = clientDeathTime[es->clientNum];
	}
	corpseSeenFrame[num] = cg.clientFrame;
	age = cg.time - corpseDeathTime[num];
	if ( style == GORE_CHAR ) {
		legs->customShader = torso->customShader = head->customShader = cgs.media.charredShader;
		if ( age < TWITCH_TIME ) {
			// the current is still in it
			f = 1 - (float)age / TWITCH_TIME;
			legs->origin[0] += crandom() * 2.5f * f;
			legs->origin[1] += crandom() * 2.5f * f;
			legs->origin[2] += random() * 5 * f;
			VectorCopy( legs->origin, legs->oldorigin );
			return qfalse;
		}
		if ( age < ASH_START ) {
			return qfalse;
		}
		f = (float)( age - ASH_START ) / ASH_TIME;
		if ( f >= 1 ) {
			return qtrue;		// only the ash is left (CG_RunBleeders)
		}
		flat = 1 - 0.95f * f;
		wide = 1 - 0.25f * f;
	} else {
		if ( age < MELT_START ) {
			return qfalse;
		}
		f = (float)( age - MELT_START ) / MELT_TIME;
		if ( f > 1 ) {
			f = 1;
		}
		flat = 1 - 0.88f * f;
		wide = 1 + 0.35f * f;
	}
	VectorScale( legs->axis[0], wide, legs->axis[0] );
	VectorScale( legs->axis[1], wide, legs->axis[1] );
	VectorScale( legs->axis[2], flat, legs->axis[2] );
	// the model's floor is 24 below its origin
	legs->origin[2] -= 24 * ( 1 - flat );
	VectorCopy( legs->origin, legs->oldorigin );
	legs->nonNormalizedAxes = torso->nonNormalizedAxes = head->nonNormalizedAxes = qtrue;
	return qfalse;
}

// the gauntlet took it off (CG_GoreHead)
qboolean CG_GoreHeadless( centity_t *cent ) {
	return ( cent->currentState.eFlags & EF_DEAD ) && CG_GoreOn() && cg_gibs.integer
		&& CG_GoreStyle( cent->currentState.generic1 ) == GORE_SAW;
}

/*
=================
CG_GoreWounded

Whoever got hit loses drops of blood for a few seconds: follow the trail
=================
*/
static void CG_GoreWounded( centity_t *cent ) {
	int		num;
	vec3_t	org, vel;

	num = cent->currentState.number;
	if ( cent->currentState.eType != ET_PLAYER || num >= MAX_CLIENTS || cg.time > woundedUntil[num]
		|| cg.time < nextWoundDrop[num] || ( cent->currentState.eFlags & EF_DEAD ) ) {
		return;
	}
	// slower as it stops
	nextWoundDrop[num] = cg.time + 60 + 160 * ( WOUND_TIME - ( woundedUntil[num] - cg.time ) ) / WOUND_TIME;
	VectorCopy( cent->lerpOrigin, org );
	org[0] += crandom() * 9;
	org[1] += crandom() * 9;
	VectorSet( vel, crandom() * 25, crandom() * 25, 0 );
	CG_GoreDrop( org, vel, 0.6f + random() * 0.8f, 0 );
}

/*
=================
CG_GoreFootprints

Step in a pool and you leave bloody footprints for a while
=================
*/
static void CG_GoreFootprint( centity_t *cent ) {
	goreShoes_t	*sh;
	vec3_t		move, right, spot, end;
	trace_t		tr;
	float		dist, size;
	int			i;

	if ( cent->currentState.eType != ET_PLAYER || cent->currentState.number >= MAX_CLIENTS
		|| ( cent->currentState.eFlags & EF_DEAD ) || cent->currentState.groundEntityNum == ENTITYNUM_NONE ) {
		return;
	}
	sh = &shoes[cent->currentState.number];
	VectorSubtract( cent->lerpOrigin, sh->lastPos, move );
	move[2] = 0;
	dist = VectorNormalize( move );
	if ( dist < 30 ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, sh->lastPos );
	for ( i = 0 ; i < MAX_POOLS ; i++ ) {
		if ( cg.time < pools[i].endTime && cg.time > pools[i].startTime + 500
			&& fabs( cent->lerpOrigin[2] - 24 - pools[i].org[2] ) < 20 ) {
			VectorSubtract( cent->lerpOrigin, pools[i].org, end );
			end[2] = 0;
			if ( VectorLength( end ) < pools[i].radius + 8 ) {
				sh->steps = FOOTPRINTS;
				return;		// no prints inside the pool itself
			}
		}
	}
	if ( sh->steps <= 0 || dist > 120 ) {
		return;		// clean, or just teleported
	}
	VectorSet( right, move[1], -move[0], 0 );
	VectorMA( cent->lerpOrigin, ( sh->steps & 1 ) ? 7 : -7, right, spot );
	VectorCopy( spot, end );
	end[2] -= 40;
	CG_Trace( &tr, spot, NULL, NULL, end, -1, CONTENTS_SOLID );
	if ( tr.fraction < 1 && !tr.startsolid ) {
		size = 0.45f + 0.55f * sh->steps / FOOTPRINTS;		// less each step
		CG_GoreDecal( tr.endpos, tr.plane.normal, move, 9 * size, 4.5f * size, 0, qfalse );	// sole
		VectorMA( tr.endpos, -9, move, spot );
		CG_GoreDecal( spot, tr.plane.normal, move, 4 * size, 3.5f * size, 0, qfalse );		// heel
	}
	sh->steps--;
}

/*
=================
CG_AddGore

Every frame, after the entities
=================
*/
void CG_AddGore( void ) {
	float	dt;
	int		i;

	if ( !CG_GoreOn() ) {
		return;
	}
	dt = cg.frametime * 0.001f;
	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	if ( dt > 0 ) {
		CG_GoreBlackHoles( dt );
		for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
			CG_GoreFootprint( &cg_entities[cg.snap->entities[i].number] );
			CG_GoreWounded( &cg_entities[cg.snap->entities[i].number] );
		}
		CG_GoreFootprint( &cg_entities[cg.snap->ps.clientNum] );
		CG_GoreWounded( &cg_entities[cg.snap->ps.clientNum] );
		CG_GoreKick();
	}
	CG_RunBleeders();
	CG_RunImplosions();
	CG_RunDrops( dt );
	CG_AddDecals();
	CG_AddDrips();
}
