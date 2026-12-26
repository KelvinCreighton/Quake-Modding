// cg_ice.c -- minimods: ice on the map, where the pellets of the freeze gun hit
//
// Every pellet leaves a patch of ice with a few crystals on it. More shots at the same
// place build it up. It melts after ICE_TIME, and goes when that part of the map breaks.
// Only something to look at: you don't slip on it.

#include "cg_local.h"

#define ICE_TIME		20000	// ms ice stays
#define ICE_MELT		4000	// the last part of that: it gets smaller and thinner
#define ICE_GROW		350		// ms to its full size
#define ICE_PATCH		27.0f	// radius
#define ICE_CRYSTALS	3		// for each pellet
#define ICE_LENGTH		13.0f	// of the biggest ones

#define MAX_ICE			400		// polygons of patches
#define MAX_CRYSTALS	360
#define ICE_SIDES		4
#define ICE_FRAGMENTS	32
#define ICE_POINTS		128
#define ICE_BATCH		( 3 * ICE_SIDES * 8 )	// triangles for one call to the engine

typedef struct {
	int			start;					// 0 = unused
	int			entity;					// what it's on: the places are from its origin
	int			numVerts;
	float		light;
	vec3_t		xyz[MAX_VERTS_ON_POLY];
	float		st[MAX_VERTS_ON_POLY][2];
} icePatch_t;

typedef struct {
	int			start, entity;
	float		light;
	vec3_t		origin, dir, side;
	float		length, width;
} iceCrystal_t;

static icePatch_t		patches[MAX_ICE];
static iceCrystal_t		crystals[MAX_CRYSTALS];
static int				nextPatch, nextCrystal;
static polyVert_t		batch[ICE_BATCH * 3];
static int				batched;

void CG_IceClear( void ) {
	memset( patches, 0, sizeof( patches ) );
	memset( crystals, 0, sizeof( crystals ) );
	nextPatch = nextCrystal = 0;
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

static icePatch_t *CG_IceNewPatch( int entity, float light ) {
	icePatch_t	*p = &patches[nextPatch];

	nextPatch = ( nextPatch + 1 ) % MAX_ICE;
	p->start = cg.time;
	p->entity = entity;
	p->light = light;
	return p;
}

static void CG_IcePatch( const vec3_t origin, const vec3_t normal, const vec3_t base, int entity, float radius, float light ) {
	static markFragment_t	fragments[ICE_FRAGMENTS];
	static vec3_t			points[ICE_POINTS];
	vec3_t		ax, ay, corners[4], projection, delta, from, to;
	icePatch_t	*p;
	trace_t		tr;
	int			i, j, num, tries;

	PerpendicularVector( delta, normal );
	RotatePointAroundVector( ax, normal, delta, random() * 360 );
	CrossProduct( ax, normal, ay );
	for ( i = 0 ; i < 4 ; i++ ) {
		VectorMA( origin, ( i == 1 || i == 2 ) ? radius : -radius, ax, corners[i] );
		VectorMA( corners[i], i >= 2 ? radius : -radius, ay, corners[i] );
	}
	if ( entity == ENTITYNUM_WORLD ) {
		VectorScale( normal, -20, projection );
		num = CG_MarkFragments( 4, (void *)corners, projection, ICE_POINTS, points[0], ICE_FRAGMENTS, fragments );
		for ( i = 0 ; i < num ; i++ ) {
			p = CG_IceNewPatch( entity, light );
			p->numVerts = fragments[i].numPoints < MAX_VERTS_ON_POLY ? fragments[i].numPoints : MAX_VERTS_ON_POLY;
			for ( j = 0 ; j < p->numVerts ; j++ ) {
				VectorCopy( points[fragments[i].firstPoint + j], p->xyz[j] );
				VectorSubtract( p->xyz[j], origin, delta );
				p->st[j][0] = 0.5f + DotProduct( delta, ax ) * 0.5f / radius;
				p->st[j][1] = 0.5f + DotProduct( delta, ay ) * 0.5f / radius;
			}
		}
		return;
	}
	// a moving thing: a square, smaller if it would stick out over an edge
	for ( tries = 0 ; tries < 3 ; tries++, radius *= 0.6f ) {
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
			p = CG_IceNewPatch( entity, light );
			p->numVerts = 4;
			for ( j = 0 ; j < 4 ; j++ ) {
				VectorMA( corners[j], 0.2f, normal, p->xyz[j] );
				VectorSubtract( p->xyz[j], base, p->xyz[j] );
				p->st[j][0] = ( j == 1 || j == 2 ) ? 1 : 0;
				p->st[j][1] = j >= 2 ? 1 : 0;
			}
			return;
		}
	}
}

static void CG_IceCrystal( const vec3_t origin, const vec3_t normal, const vec3_t base, int entity, float size, float light ) {
	iceCrystal_t	*c = &crystals[nextCrystal];
	vec3_t			v;
	int				i;

	nextCrystal = ( nextCrystal + 1 ) % MAX_CRYSTALS;
	c->start = cg.time;
	c->entity = entity;
	c->light = light * ( 0.85f + 0.3f * random() );
	for ( i = 0 ; i < 3 ; i++ ) {
		c->dir[i] = normal[i] + crandom() * 0.55f;
	}
	VectorNormalize( c->dir );
	PerpendicularVector( v, c->dir );
	RotatePointAroundVector( c->side, c->dir, v, random() * 360 );
	c->length = ICE_LENGTH * size * ( 0.45f + 0.55f * random() );
	c->width = c->length * ( 0.13f + 0.08f * random() );
	VectorMA( origin, -1, normal, c->origin );
	VectorSubtract( c->origin, base, c->origin );
}

/*
============
CG_IceHit

A pellet of the freeze gun hit the map here
============
*/
void CG_IceHit( const trace_t *hit ) {
	vec3_t	base, spot, end, v, ambient, directed, dir;
	trace_t	tr;
	float	light, radius;
	int		i, k;

	if ( !cg_addMarks.integer || hit->startsolid || hit->fraction == 1 || !CG_IceBase( hit->entityNum, base ) ) {
		return;
	}
	if ( hit->entityNum != ENTITYNUM_WORLD ) {
		// where CG_Trace had it, a fast platform is somewhere else on the screen
		BG_EvaluateTrajectory( &cg_entities[hit->entityNum].currentState.pos, cg.physicsTime, base );
	}
	// as bright as the light there, but never really dark
	VectorMA( hit->endpos, 12, hit->plane.normal, spot );
	light = 0.5f;
	if ( trap_R_LightForPoint( spot, ambient, directed, dir ) ) {
		light += ( ambient[0] + ambient[1] + ambient[2] + 0.5f * ( directed[0] + directed[1] + directed[2] ) ) / 1500;
	}
	if ( light > 0.95f ) {
		light = 0.95f;
	}

	radius = ICE_PATCH * ( 0.75f + 0.4f * random() );
	CG_IcePatch( hit->endpos, hit->plane.normal, base, hit->entityNum, radius, light );

	CG_IceCrystal( hit->endpos, hit->plane.normal, base, hit->entityNum, 1, light );
	for ( i = 1 ; i < ICE_CRYSTALS ; i++ ) {
		for ( k = 0 ; k < 3 ; k++ ) {
			v[k] = crandom() * radius * 0.6f;
		}
		VectorMA( hit->endpos, 3, hit->plane.normal, spot );
		VectorAdd( spot, v, spot );
		VectorMA( spot, -DotProduct( v, hit->plane.normal ), hit->plane.normal, spot );
		VectorMA( spot, -6, hit->plane.normal, end );
		CG_Trace( &tr, spot, NULL, NULL, end, -1, CONTENTS_SOLID );
		if ( !tr.startsolid && tr.fraction < 1 && tr.entityNum == hit->entityNum ) {
			CG_IceCrystal( tr.endpos, hit->plane.normal, base, hit->entityNum, 0.7f, light );
		}
	}
}

// pieces of the map went away, and the ice on them
void CG_IceLost( int chunk, const byte *lost ) {
	int		i, j;
	vec3_t	mid;

	for ( i = 0 ; i < MAX_ICE ; i++ ) {
		if ( patches[i].start && patches[i].entity == ENTITYNUM_WORLD ) {
			VectorClear( mid );
			for ( j = 0 ; j < patches[i].numVerts ; j++ ) {
				VectorMA( mid, 1.0f / patches[i].numVerts, patches[i].xyz[j], mid );
			}
			if ( CG_BreakOnLost( chunk, lost, mid ) ) {
				patches[i].start = 0;
			}
		}
	}
	for ( i = 0 ; i < MAX_CRYSTALS ; i++ ) {
		if ( crystals[i].start && crystals[i].entity == ENTITYNUM_WORLD
			&& CG_BreakOnLost( chunk, lost, crystals[i].origin ) ) {
			crystals[i].start = 0;
		}
	}
}

// ------------------------------------------------------------ drawing

// how much of it there is: 0 to 1. Forgets it when it's gone
static float CG_IceSize( int *start, float *melt ) {
	int		age = cg.time - *start;
	float	f;

	*melt = 1;
	if ( age < 0 || age >= ICE_TIME ) {
		*start = 0;
		return 0;
	}
	if ( age < ICE_GROW ) {
		f = 1 - (float)age / ICE_GROW;
		return 1 - f * f * 0.9f;
	}
	if ( age > ICE_TIME - ICE_MELT ) {
		*melt = (float)( ICE_TIME - age ) / ICE_MELT;
	}
	return 1;
}

static void CG_IceFlush( void ) {
	if ( batched ) {
		trap_R_AddPolysToScene( cgs.media.iceCrystalShader, 3, batch, batched );
		batched = 0;
	}
}

static void CG_IceTriangle( const vec3_t a, const vec3_t b, const vec3_t c, float shade, float tip ) {
	polyVert_t	*v;
	int			i;
	float		s;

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
		if ( s > 1 ) {
			s = 1;
		}
		v->st[0] = v->st[1] = 0;
		v->modulate[0] = 178 * s;
		v->modulate[1] = 226 * s;
		v->modulate[2] = 255 * s;
		v->modulate[3] = 215;
	}
}

static void CG_IceDrawCrystal( iceCrystal_t *c, const vec3_t base, float size ) {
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
		CG_IceTriangle( high[i], high[i + 1], tip, shade * 1.15f, 1.4f );
	}
}

void CG_AddIce( void ) {
	int				i, j;
	icePatch_t		*p;
	iceCrystal_t	*c;
	polyVert_t		v[MAX_VERTS_ON_POLY];
	vec3_t			base, delta;
	float			size, melt, s;

	for ( i = 0, p = patches ; i < MAX_ICE ; i++, p++ ) {
		if ( !p->start || ( size = CG_IceSize( &p->start, &melt ) ) <= 0 || !CG_IceInSight( p->entity ) || !CG_IceBase( p->entity, base ) ) {
			continue;
		}
		VectorAdd( p->xyz[0], base, delta );
		VectorSubtract( delta, cg.refdef.vieworg, delta );
		if ( DotProduct( delta, cg.refdef.viewaxis[0] ) < -100 ) {
			continue;		// behind you
		}
		size *= 0.6f + 0.4f * melt;
		s = p->light * 255;
		for ( j = 0 ; j < p->numVerts ; j++ ) {
			VectorAdd( p->xyz[j], base, v[j].xyz );
			v[j].st[0] = 0.5f + ( p->st[j][0] - 0.5f ) / size;
			v[j].st[1] = 0.5f + ( p->st[j][1] - 0.5f ) / size;
			v[j].modulate[0] = v[j].modulate[1] = v[j].modulate[2] = s;
			v[j].modulate[3] = 255 * melt;
		}
		trap_R_AddPolyToScene( cgs.media.icePatchShader, p->numVerts, v );
	}
	for ( i = 0, c = crystals ; i < MAX_CRYSTALS ; i++, c++ ) {
		if ( !c->start || ( size = CG_IceSize( &c->start, &melt ) ) <= 0 || !CG_IceInSight( c->entity ) || !CG_IceBase( c->entity, base ) ) {
			continue;
		}
		VectorAdd( c->origin, base, delta );
		VectorSubtract( delta, cg.refdef.vieworg, delta );
		if ( DotProduct( delta, cg.refdef.viewaxis[0] ) < -30 ) {
			continue;
		}
		CG_IceDrawCrystal( c, base, size * melt );
	}
	CG_IceFlush();
}
