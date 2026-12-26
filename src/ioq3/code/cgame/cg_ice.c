// cg_ice.c -- minimods: ice on the map, where the pellets of the freeze gun hit
//
// Where it is and how big: game/bg_ice.c (the server uses that too: you slip on it).
// This draws it: the patch creeps outward, crystals rise when its edge gets to them
// (icicles on walls and ceilings), mist hangs over it, and crystals splinter when
// somebody runs through them. It goes when that part of the map breaks.

#include "cg_local.h"
#include "../game/bg_ice.h"

#define ICE_CRYSTALS	3		// for each pellet
#define ICE_LENGTH		15.0f	// of the usual ones
#define ICE_BIG			5		// one in so many is twice as long

#define MAX_ICE			480		// polygons of patches
#define MAX_CRYSTALS	400
#define MAX_SPLINTERS	90
#define ICE_SIDES		4
#define ICE_FRAGMENTS	48
#define ICE_POINTS		200
#define ICE_BATCH		( 3 * ICE_SIDES * 8 )	// triangles for one call to the engine
#define CRUSH_NEAR		20		// this close to a crystal breaks it...
#define CRUSH_SPEED		120		// ...when you're faster than this

typedef struct {
	int			id;						// of the spot. 0 = unused
	int			spot;
	int			numVerts;
	vec3_t		xyz[MAX_VERTS_ON_POLY];	// from the origin of what it's on
	float		st[MAX_VERTS_ON_POLY][2];
} icePatch_t;

typedef struct {
	int			id, spot;
	float		light;
	vec3_t		origin, dir, side;
	float		length, width;
	float		dist;					// from the middle of the patch
} iceCrystal_t;

typedef struct {
	int			start;					// 0 = unused
	vec3_t		origin, velocity;
	float		size, light;
} iceSplinter_t;

static icePatch_t		patches[MAX_ICE];
static iceCrystal_t		crystals[MAX_CRYSTALS];
static iceSplinter_t	splinters[MAX_SPLINTERS];
static int				nextPatch, nextCrystal, nextSplinter;
static float			spotLight[ICE_SPOTS];
static int				spotDrawn[ICE_SPOTS];	// id of the spot when it got its polygons
static float			spotRadius[ICE_SPOTS];	// now
static int				lastSound, lastCrunch, lastMist;
static polyVert_t		batch[ICE_BATCH * 3];
static int				batched;

void CG_IceClear( void ) {
	BG_IceClear();
	memset( patches, 0, sizeof( patches ) );
	memset( crystals, 0, sizeof( crystals ) );
	memset( splinters, 0, sizeof( splinters ) );
	memset( spotDrawn, 0, sizeof( spotDrawn ) );
	lastSound = lastCrunch = lastMist = 0;
}

// where the thing it's on is now. qfalse: it's not part of the map
static qboolean CG_IceBase( int entity, vec3_t base ) {
	if ( entity == ENTITYNUM_WORLD ) {
		VectorClear( base );
		return qtrue;
	}
	VectorCopy( cg_entities[entity].lerpOrigin, base );
	return cg_entities[entity].currentState.eType == ET_MOVER;
}

// (only for drawing: a hit can arrive when the mover isn't updated yet, and not "valid")
static qboolean CG_IceInSight( int entity ) {
	return entity == ENTITYNUM_WORLD || cg_entities[entity].currentValid;
}

// ------------------------------------------------------------ making it

// points: in the world
static void CG_IceNewPatch( int spot, vec3_t *points, int num, const vec3_t origin, const vec3_t base,
		const vec3_t ax, const vec3_t ay, float lift ) {
	icePatch_t	*p = &patches[nextPatch];
	vec3_t		delta;
	int			j;

	nextPatch = ( nextPatch + 1 ) % MAX_ICE;
	p->id = bg_ice[spot].id;
	p->spot = spot;
	p->numVerts = num < MAX_VERTS_ON_POLY ? num : MAX_VERTS_ON_POLY;
	for ( j = 0 ; j < p->numVerts ; j++ ) {
		VectorSubtract( points[j], origin, delta );
		p->st[j][0] = DotProduct( delta, ax ) * 0.5f / ICE_MAX;
		p->st[j][1] = DotProduct( delta, ay ) * 0.5f / ICE_MAX;
		VectorSubtract( points[j], base, p->xyz[j] );
		VectorMA( p->xyz[j], lift, bg_ice[spot].normal, p->xyz[j] );
	}
}

// how far does this side of a moving thing go in one direction?
static float CG_IceReach( const vec3_t origin, const vec3_t normal, const vec3_t way, int entity ) {
	trace_t	tr;
	vec3_t	from, to;
	float	dist = 0, step = 16;

	while ( step >= 1 && dist < ICE_MAX * 1.42f ) {
		VectorMA( origin, dist + step, way, from );
		VectorMA( from, -2, normal, to );
		VectorMA( from, 2, normal, from );
		CG_Trace( &tr, from, NULL, NULL, to, -1, CONTENTS_SOLID );
		if ( tr.startsolid || tr.entityNum != entity ) {
			step *= 0.5f;
		} else {
			dist += step;
		}
	}
	return dist;
}

// the polygons of a patch, big enough for the biggest it can get
static void CG_IcePatch( int spot, const vec3_t base ) {
	static markFragment_t	fragments[ICE_FRAGMENTS];
	static vec3_t			points[ICE_POINTS];
	vec3_t		origin, normal, ax, ay, corners[4], projection, delta, from, to, buf[2][32];
	trace_t		tr;
	float		radius, reach;
	int			i, j, num, tries, axis, which, entity = bg_ice[spot].entity;

	VectorAdd( bg_ice[spot].origin, base, origin );
	VectorCopy( bg_ice[spot].normal, normal );
	PerpendicularVector( delta, normal );
	RotatePointAroundVector( ax, normal, delta, random() * 360 );
	CrossProduct( ax, normal, ay );
	radius = ICE_MAX;
	for ( i = 0 ; i < 4 ; i++ ) {
		VectorMA( origin, ( i == 1 || i == 2 ) ? radius : -radius, ax, corners[i] );
		VectorMA( corners[i], i >= 2 ? radius : -radius, ay, corners[i] );
	}
	if ( entity == ENTITYNUM_WORLD ) {
		VectorScale( normal, -20, projection );
		num = CG_MarkFragments( 4, (void *)corners, projection, ICE_POINTS, points[0], ICE_FRAGMENTS, fragments );
		for ( i = 0 ; i < num ; i++ ) {
			CG_IceNewPatch( spot, points + fragments[i].firstPoint, fragments[i].numPoints, origin, base, ax, ay, 0 );
		}
		return;
	}

	// a moving thing, a side of it that's straight: cut the square off where the side ends
	for ( axis = 0 ; axis < 3 && fabs( normal[axis] ) < 0.99f ; axis++ ) {
	}
	if ( axis < 3 ) {
		memcpy( buf[0], corners, sizeof( corners ) );
		num = 4;
		which = 0;
		for ( i = 0 ; i < 6 && num ; i++ ) {
			if ( i / 2 == axis ) {
				continue;
			}
			VectorClear( delta );
			delta[i / 2] = ( i & 1 ) ? -1 : 1;
			reach = CG_IceReach( origin, normal, delta, entity );
			// (delta points the other way: to the part that stays)
			VectorScale( delta, -1, delta );
			num = CG_BreakChop( buf[which], num, buf[which ^ 1], delta, DotProduct( origin, delta ) - reach );
			which ^= 1;
		}
		if ( num ) {
			CG_IceNewPatch( spot, buf[which], num, origin, base, ax, ay, 0.2f );
		}
		return;
	}
	// otherwise a square, smaller if it would stick out over an edge
	for ( tries = 0 ; tries < 5 ; tries++, radius *= 0.6f ) {
		for ( i = 0 ; i < 4 ; i++ ) {
			VectorMA( origin, ( i == 1 || i == 2 ) ? radius : -radius, ax, corners[i] );
			VectorMA( corners[i], i >= 2 ? radius : -radius, ay, corners[i] );
			VectorMA( corners[i], 2, normal, from );
			VectorMA( corners[i], -2, normal, to );
			CG_Trace( &tr, from, NULL, NULL, to, -1, CONTENTS_SOLID );
			if ( tr.startsolid || tr.entityNum != entity ) {
				break;
			}
		}
		if ( i == 4 ) {
			CG_IceNewPatch( spot, corners, 4, origin, base, ax, ay, 0.2f );
			return;
		}
	}
}

// origin: in the world. out: away from the middle of the patch, dist: how far
static void CG_IceCrystal( int spot, const vec3_t origin, const vec3_t base, const vec3_t out, float dist ) {
	iceCrystal_t	*c = &crystals[nextCrystal];
	const float		*normal = bg_ice[spot].normal;
	vec3_t			v;
	float			lean, down, size;
	int				i;

	nextCrystal = ( nextCrystal + 1 ) % MAX_CRYSTALS;
	c->id = bg_ice[spot].id;
	c->spot = spot;
	c->dist = dist;
	c->light = spotLight[spot] * ( 0.85f + 0.3f * random() );
	size = 0.45f + 0.55f * random();
	if ( !( rand() % ICE_BIG ) ) {
		size *= 2;
	}
	lean = 0.25f + 0.5f * dist / ICE_MAX;
	down = 0;
	if ( normal[2] < -0.5f ) {
		lean = 0;			// icicles
		size *= 1.8f;
	} else if ( normal[2] < 0.5f ) {
		lean *= 0.5f;
		down = 1.1f;
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		c->dir[i] = normal[i] + out[i] * lean + crandom() * ( lean ? 0.3f : 0.08f );
	}
	c->dir[2] -= down;
	VectorNormalize( c->dir );
	PerpendicularVector( v, c->dir );
	RotatePointAroundVector( c->side, c->dir, v, random() * 360 );
	c->length = ICE_LENGTH * size;
	c->width = c->length * ( 0.12f + 0.07f * random() );
	VectorMA( origin, -1, normal, c->origin );
	VectorSubtract( c->origin, base, c->origin );
}

/*
============
CG_IceHit

A pellet of the freeze gun hit the map here (G_IceHit does the same on the server)
============
*/
void CG_IceHit( const trace_t *hit ) {
	vec3_t	base, origin, spot, end, v, ambient, directed, dir;
	trace_t	tr;
	float	light, reach, dist;
	int		i, k, s, j;

	if ( hit->startsolid || hit->fraction == 1 || !CG_IceBase( hit->entityNum, base ) ) {
		return;
	}
	if ( hit->entityNum != ENTITYNUM_WORLD ) {
		// where CG_Trace had it, a fast platform is somewhere else on the screen
		BG_EvaluateTrajectory( &cg_entities[hit->entityNum].currentState.pos, cg.physicsTime, base );
	}
	VectorSubtract( hit->endpos, base, origin );
	s = BG_IceHit( origin, hit->plane.normal, hit->entityNum, cg.time );

	if ( spotDrawn[s] != bg_ice[s].id ) {
		// as bright as the light there, but never really dark
		VectorMA( hit->endpos, 12, hit->plane.normal, spot );
		light = 0.5f;
		if ( trap_R_LightForPoint( spot, ambient, directed, dir ) ) {
			light += ( ambient[0] + ambient[1] + ambient[2] + 0.5f * ( directed[0] + directed[1] + directed[2] ) ) / 1500;
		}
		spotLight[s] = light > 0.95f ? 0.95f : light;
		// (it had some already when a piece of the map under it broke)
		for ( j = 0 ; j < MAX_ICE ; j++ ) {
			if ( patches[j].id == bg_ice[s].id ) {
				patches[j].id = 0;
			}
		}
		CG_IcePatch( s, base );
		spotDrawn[s] = bg_ice[s].id;
	}
	if ( cg.time - lastSound > 150 || cg.time < lastSound ) {
		lastSound = cg.time;
		trap_S_StartSound( (float *)hit->endpos, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.iceCreepSound );
	}

	reach = bg_ice[s].to * 0.85f;
	VectorAdd( bg_ice[s].origin, base, origin );
	for ( i = 0 ; i < ICE_CRYSTALS ; i++ ) {
		for ( k = 0 ; k < 3 ; k++ ) {
			v[k] = crandom();
		}
		VectorMA( v, -DotProduct( v, hit->plane.normal ), hit->plane.normal, v );
		VectorNormalize( v );
		dist = reach * sqrt( random() );
		VectorMA( origin, dist, v, spot );
		VectorMA( spot, 4, hit->plane.normal, spot );
		VectorMA( spot, -8, hit->plane.normal, end );
		CG_Trace( &tr, spot, NULL, NULL, end, -1, CONTENTS_SOLID );
		if ( !tr.startsolid && tr.fraction < 1 && tr.entityNum == hit->entityNum ) {
			CG_IceCrystal( s, tr.endpos, base, v, dist );
		}
	}
}

// pieces of the map went away, and the ice on them
void CG_IceLost( int chunk, const byte *lost, const vec3_t mins, const vec3_t maxs ) {
	int		i, j;
	vec3_t	mid, lo, hi;

	for ( i = 0 ; i < 3 ; i++ ) {
		lo[i] = mins[i] - 2;
		hi[i] = maxs[i] + 2;
	}

	for ( i = 0 ; i < MAX_ICE ; i++ ) {
		if ( patches[i].id && patches[i].id == bg_ice[patches[i].spot].id && bg_ice[patches[i].spot].entity == ENTITYNUM_WORLD ) {
			VectorClear( mid );
			for ( j = 0 ; j < patches[i].numVerts ; j++ ) {
				VectorMA( mid, 1.0f / patches[i].numVerts, patches[i].xyz[j], mid );
			}
			if ( BoundsIntersectPoint( lo, hi, mid ) && CG_BreakOnLost( chunk, lost, mid ) ) {
				patches[i].id = 0;
				spotDrawn[patches[i].spot] = 0;		// again when it's hit again
			}
		}
	}
	for ( i = 0 ; i < MAX_CRYSTALS ; i++ ) {
		if ( crystals[i].id && bg_ice[crystals[i].spot].entity == ENTITYNUM_WORLD
			&& BoundsIntersectPoint( lo, hi, crystals[i].origin ) && CG_BreakOnLost( chunk, lost, crystals[i].origin ) ) {
			crystals[i].id = 0;
		}
	}
}

// ------------------------------------------------------------ drawing

static void CG_IceFlush( void ) {
	if ( batched ) {
		trap_R_AddPolysToScene( cgs.media.iceCrystalShader, 3, batch, batched );
		batched = 0;
	}
}

static void CG_IceTriangle( const vec3_t a, const vec3_t b, const vec3_t c, float shade, float tip ) {
	polyVert_t	*v;
	int			i;
	float		s, r, g;

	if ( batched == ICE_BATCH ) {
		CG_IceFlush();
	}
	v = batch + batched * 3;
	batched++;
	VectorCopy( a, v[0].xyz );
	VectorCopy( b, v[1].xyz );
	VectorCopy( c, v[2].xyz );
	for ( i = 0 ; i < 3 ; i++, v++ ) {
		s = i == 2 ? shade * tip : shade;
		r = 178 * s;
		g = 226 * s;
		s *= 255;
		v->st[0] = v->st[1] = 0;
		v->modulate[0] = r > 255 ? 255 : r;
		v->modulate[1] = g > 255 ? 255 : g;
		v->modulate[2] = s > 255 ? 255 : s;
		v->modulate[3] = 215;
	}
}

static void CG_IceDrawCrystal( iceCrystal_t *c, const vec3_t base, float size, float glint ) {
	vec3_t		origin, up, out[ICE_SIDES + 1], low[ICE_SIDES + 1], high[ICE_SIDES + 1], tip, n;
	float		length = c->length * size, width = c->width * ( 0.3f + 0.7f * size ), shade;
	int			i;

	VectorAdd( c->origin, base, origin );
	VectorCopy( c->side, out[0] );
	CrossProduct( c->dir, c->side, up );
	VectorCopy( up, out[1] );
	VectorScale( out[0], -1, out[2] );
	VectorScale( out[1], -1, out[3] );
	VectorCopy( out[0], out[4] );
	for ( i = 0 ; i <= ICE_SIDES ; i++ ) {
		VectorMA( origin, width, out[i], low[i] );
		VectorMA( origin, length * 0.62f, c->dir, high[i] );
		VectorMA( high[i], width * 0.85f, out[i], high[i] );
	}
	VectorMA( origin, length, c->dir, tip );
	for ( i = 0 ; i < ICE_SIDES ; i++ ) {
		VectorAdd( out[i], out[i + 1], n );
		// (light from above, a bit from one side)
		shade = c->light * ( 0.78f + 0.2f * n[2] + 0.12f * n[0] + 0.06f * n[1] );
		CG_IceTriangle( low[i], low[i + 1], high[i], shade, 1.1f );
		CG_IceTriangle( low[i + 1], high[i + 1], high[i], shade, 1.1f );
		CG_IceTriangle( high[i], high[i + 1], tip, shade * 1.15f + glint * 0.5f, 1.4f + glint );
	}
}

// somebody ran through it
static void CG_IceCrush( iceCrystal_t *c, const vec3_t origin, const vec3_t velocity ) {
	iceSplinter_t	*s;
	int				i, k, num;

	num = 2 + c->length / 7;
	for ( i = 0 ; i < num ; i++ ) {
		s = &splinters[nextSplinter];
		nextSplinter = ( nextSplinter + 1 ) % MAX_SPLINTERS;
		s->start = cg.time;
		VectorMA( origin, c->length * random(), c->dir, s->origin );
		for ( k = 0 ; k < 3 ; k++ ) {
			s->velocity[k] = velocity[k] * 0.5f + crandom() * 90;
		}
		s->velocity[2] += 110;
		s->size = 1.5f + c->length * 0.12f * random();
		s->light = c->light;
	}
	c->id = 0;
	if ( cg.time - lastCrunch > 90 || cg.time < lastCrunch ) {
		lastCrunch = cg.time;
		trap_S_StartSound( (float *)origin, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.iceCrunchSound );
	}
}

static void CG_IceRunSplinters( void ) {
	iceSplinter_t	*s;
	vec3_t			p, a, b, c, angles, axis[3];
	float			t;
	int				i;

	for ( i = 0, s = splinters ; i < MAX_SPLINTERS ; i++, s++ ) {
		if ( !s->start ) {
			continue;
		}
		t = ( cg.time - s->start ) * 0.001f;
		if ( t < 0 || t > 0.8f ) {
			s->start = 0;
			continue;
		}
		VectorMA( s->origin, t, s->velocity, p );
		p[2] -= 400 * t * t;
		VectorSet( angles, i * 57 + t * 700, i * 91 + t * 500, 0 );
		AnglesToAxis( angles, axis );
		t = s->size * ( 1 - t );
		VectorMA( p, t * 2, axis[0], c );
		VectorMA( p, t, axis[1], a );
		VectorMA( p, -t, axis[1], b );
		CG_IceTriangle( a, b, c, s->light, 1.3f );
		VectorMA( p, t, axis[2], b );
		CG_IceTriangle( a, b, c, s->light * 0.8f, 1.3f );
	}
}

// cold air over ice that was just made
static void CG_IceMist( void ) {
	iceSpot_t	*s;
	vec3_t		base, p, v;
	int			i, k;

	if ( cg.time >= lastMist && cg.time - lastMist < 70 ) {
		return;
	}
	lastMist = cg.time;
	i = rand() % ICE_SPOTS;
	for ( k = 0 ; k < ICE_SPOTS ; k++, i = ( i + 1 ) % ICE_SPOTS ) {
		s = &bg_ice[i];
		if ( spotRadius[i] > 0 && cg.time - s->hit < 6000 && CG_IceInSight( s->entity ) && CG_IceBase( s->entity, base ) ) {
			break;
		}
	}
	if ( k == ICE_SPOTS ) {
		return;
	}
	for ( k = 0 ; k < 3 ; k++ ) {
		p[k] = crandom() * spotRadius[i] * 0.6f;
		v[k] = crandom() * 10;
	}
	VectorMA( p, 7 - DotProduct( p, s->normal ), s->normal, p );
	VectorAdd( p, s->origin, p );
	VectorAdd( p, base, p );
	v[2] += s->normal[2] < -0.5f ? -14 : 5;
	CG_SmokePuff( p, v, 20 + random() * 16, 0.8f, 0.93f, 1, 0.16f, 1700, cg.time, cg.time + 350, 0, cgs.media.smokePuffShader );
}

#define MAX_RUNNERS		16

void CG_AddIce( void ) {
	static vec3_t	feet[MAX_RUNNERS], speed[MAX_RUNNERS];
	int				i, j, numFeet, time;
	icePatch_t		*p;
	iceCrystal_t	*c;
	centity_t		*cent;
	polyVert_t		v[MAX_VERTS_ON_POLY];
	vec3_t			base, delta;
	float			size, melt, s, glint;

	for ( i = 0 ; i < ICE_SPOTS ; i++ ) {
		spotRadius[i] = bg_ice[i].hit ? BG_IceRadius( &bg_ice[i], cg.time ) : 0;
	}

	// who's running?
	numFeet = 0;
	if ( cg.snap->ps.pm_type == PM_NORMAL && cg.predictedPlayerState.groundEntityNum != ENTITYNUM_NONE
		&& cg.predictedPlayerState.persistant[PERS_TEAM] != TEAM_SPECTATOR ) {
		VectorCopy( cg.predictedPlayerState.origin, feet[0] );
		VectorCopy( cg.predictedPlayerState.velocity, speed[0] );
		numFeet = 1;
	}
	for ( i = 0 ; i < cg.snap->numEntities && numFeet < MAX_RUNNERS ; i++ ) {
		cent = &cg_entities[cg.snap->entities[i].number];
		if ( cent->currentState.eType == ET_PLAYER && !( cent->currentState.eFlags & EF_DEAD )
			&& cent->currentState.groundEntityNum != ENTITYNUM_NONE ) {
			VectorCopy( cent->lerpOrigin, feet[numFeet] );
			VectorCopy( cent->currentState.pos.trDelta, speed[numFeet] );
			numFeet++;
		}
	}
	for ( i = j = 0 ; i < numFeet ; i++ ) {
		if ( VectorLength( speed[i] ) > CRUSH_SPEED ) {
			VectorCopy( feet[i], feet[j] );
			VectorCopy( speed[i], speed[j] );
			feet[j][2] += MINS_Z;
			j++;
		}
	}
	numFeet = j;

	for ( i = 0, p = patches ; i < MAX_ICE ; i++, p++ ) {
		if ( !p->id ) {
			continue;
		}
		if ( p->id != bg_ice[p->spot].id || spotRadius[p->spot] <= 0 ) {
			p->id = 0;
			continue;
		}
		if ( !CG_IceInSight( bg_ice[p->spot].entity ) || !CG_IceBase( bg_ice[p->spot].entity, base ) ) {
			continue;
		}
		VectorAdd( p->xyz[0], base, delta );
		if ( CG_OutOfView( delta, 3 * ICE_MAX ) ) {
			continue;
		}
		size = spotRadius[p->spot] / ICE_MAX;
		melt = 1;
		time = bg_ice[p->spot].hit + ICE_TIME - cg.time;
		if ( time < ICE_MELT ) {
			melt = (float)time / ICE_MELT;
		}
		s = spotLight[p->spot] * 255;
		for ( j = 0 ; j < p->numVerts ; j++ ) {
			VectorAdd( p->xyz[j], base, v[j].xyz );
			v[j].st[0] = 0.5f + p->st[j][0] / size;
			v[j].st[1] = 0.5f + p->st[j][1] / size;
			v[j].modulate[0] = v[j].modulate[1] = v[j].modulate[2] = s;
			v[j].modulate[3] = 255 * melt;
		}
		trap_R_AddPolyToScene( cgs.media.icePatchShader, p->numVerts, v );
	}

	for ( i = 0, c = crystals ; i < MAX_CRYSTALS ; i++, c++ ) {
		if ( !c->id ) {
			continue;
		}
		if ( c->id != bg_ice[c->spot].id || spotRadius[c->spot] <= 0 ) {
			c->id = 0;
			continue;
		}
		// it rises when the edge of the ice gets here, and sinks when that melts
		size = ( spotRadius[c->spot] * 0.95f - c->dist ) / 16;
		if ( size <= 0.05f || !CG_IceInSight( bg_ice[c->spot].entity ) || !CG_IceBase( bg_ice[c->spot].entity, base ) ) {
			continue;
		}
		if ( size > 1 ) {
			size = 1;
		}
		time = bg_ice[c->spot].hit + ICE_TIME - cg.time;
		if ( time < ICE_MELT ) {
			size *= (float)time / ICE_MELT;
		}
		VectorAdd( c->origin, base, delta );
		for ( j = 0 ; j < numFeet ; j++ ) {
			if ( fabs( feet[j][0] - delta[0] ) < CRUSH_NEAR && fabs( feet[j][1] - delta[1] ) < CRUSH_NEAR
				&& delta[2] > feet[j][2] - 12 && delta[2] < feet[j][2] + 50 ) {
				break;
			}
		}
		if ( j < numFeet ) {
			CG_IceCrush( c, delta, speed[j] );
			continue;
		}
		if ( CG_OutOfView( delta, c->length + 4 ) ) {
			continue;
		}
		// now and then the light catches one
		glint = sin( cg.time * 0.0021f + i * 1.7f ) * 14 - 13;
		CG_IceDrawCrystal( c, base, size, glint > 0 ? glint : 0 );
	}
	CG_IceRunSplinters();
	CG_IceFlush();
	CG_IceMist();
}
