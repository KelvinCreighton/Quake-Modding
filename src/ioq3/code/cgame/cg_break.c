// cg_break.c -- minimods: the breakable map, what the players see (see game/bg_break.h)
//
// A whole section is drawn by the engine, like a door. A broken one is drawn here, as
// polygons: the sides of its pieces that show. Pieces that come off fly around as
// shards, and big parts fall in one piece and shatter where they land.

#include "cg_local.h"
#include "../game/bg_break.h"

#define CACHE_VERTS		125000		// what shows of all broken sections together
#define CACHE_RUNS		12000
#define DRAW_POLYS		"26000"		// the engine's limits (its own: 600 and 3000)
#define DRAW_VERTS		"130000"

#define MAX_FALLS		4
#define FALL_VERTS		5200
#define FALL_RUNS		400
#define FALL_PIECES		900

#define MAX_SHARDS		140
#define SHARD_POLYS		18
#define SHARD_VERTS		80
#define GLOW_TIME		500			// ms: the light on a piece that was just repaired
#define LAND_SHARDS		30			// from something big that lands

typedef struct {
	unsigned short	firstVert, firstCover, material;
	byte			numVerts, numCovers, piece, shared;
	short			pad;
} visPoly_t;

typedef struct {
	short			xyz[3], st[2];	// 1/8 unit, 1/1024 texture
	byte			color[4];
	short			pad;
} visVert_t;

typedef struct {
	int				numPolys, numVerts, numCovers, pad;
} vis_t;							// then the polys, covers (shorts) and verts

// (not as an int: that only works on multiples of 4)
#define COPY_COLOR( a, b )	( ( b )[0] = ( a )[0], ( b )[1] = ( a )[1], ( b )[2] = ( a )[2], ( b )[3] = 255 )
#define PAD4( n )			( ( (int)( n ) + 3 ) & ~3 )
#define VIS_POLYS( v )		( (visPoly_t *)( ( v ) + 1 ) )
#define VIS_COVERS( v )		( (unsigned short *)( (byte *)( ( v ) + 1 ) + PAD4( ( v )->numPolys * sizeof( visPoly_t ) ) ) )
#define VIS_VERTS( v )		( (visVert_t *)( (byte *)VIS_COVERS( v ) + PAD4( ( v )->numCovers * 2 ) ) )

typedef struct {					// polygons with the same texture and size
	short			material, numVerts;
	int				first, count;
} run_t;

typedef struct {
	int				id, start, duration, topple, dist;
	vec3_t			pivot, axis;
	int				numVerts, numRuns, numPieces;
	run_t			runs[FALL_RUNS];
	polyVert_t		verts[FALL_VERTS];
	int				pieces[FALL_PIECES];
} fall_t;

typedef struct {
	int				start, end, lastMove;
	qboolean		glow;					// not loose: the green light on a piece that's back
	vec3_t			origin, velocity, axis;
	float			angle, spin;
	int				numPolys;
	short			material[SHARD_POLYS];
	byte			count[SHARD_POLYS];
	polyVert_t		verts[SHARD_VERTS];		// round the middle of the piece
} shard_t;

typedef struct {
	vec3_t			v[3], normal;
} markTri_t;

static qboolean		breakable;
static int			visPool[BRK_VIS_POOL / 4], visUsed;
static vis_t		*vis[BRK_CHUNKS];

static polyVert_t	cacheVerts[CACHE_VERTS];
static run_t		cacheRuns[CACHE_RUNS];
static int			cacheVertsUsed, cacheRunsUsed;
static struct { int first, count, polys; } drawn[BRK_CHUNKS];

static byte			allThere[BRK_PIECES], noneThere[BRK_PIECES], newAlive[BRK_PIECES];
static byte			fallMask[BRK_CHUNKS][BRK_PIECES];
static byte			*there[BRK_CHUNKS];		// which pieces to draw
static int			lastFall[BRK_CHUNKS];
static byte			rebuild[BRK_CHUNKS];		// what shows of it has changed
static qboolean		anyRebuild;

static fall_t		falls[MAX_FALLS];
static shard_t		shards[MAX_SHARDS];
static int			nextShard, lastCrack, lastMend;

#define MAX_NAMES	96
static qhandle_t	materials[MAX_NAMES];
static sfxHandle_t	crackSound[3], fallSound, crashSound, mendSound;
static qhandle_t	glowShader;

#define MAX_MARK_TRIS	24000
static markTri_t	markTris[MAX_MARK_TRIS];

// ------------------------------------------------------------ data

static void CG_BreakLook( void ) {
	int		c;

	for ( c = 0 ; c < brk.numChunks ; c++ ) {
		there[c] = brk.state[c] == BRK_WHOLE ? allThere : brk.state[c] == BRK_GONE ? noneThere : brk.alive[c];
	}
}

static qboolean CG_BreakOpen( int c ) {
	int		size = brk.chunk[c].visSize;

	if ( vis[c] ) {
		return qtrue;
	}
	if ( visUsed + size > sizeof( visPool )
		|| BG_BreakRead( va( "%03i.vis", c ), (byte *)visPool + visUsed, size ) != size ) {
		return qfalse;
	}
	vis[c] = (vis_t *)( (byte *)visPool + visUsed );
	visUsed += size;
	return qtrue;
}

static void CG_BreakClose( int c ) {
	int		i, size;
	byte	*p, *next;

	drawn[c].count = drawn[c].polys = 0;
	if ( !vis[c] ) {
		return;
	}
	size = brk.chunk[c].visSize;
	p = (byte *)vis[c];
	next = p + size;
	memmove( p, next, (byte *)visPool + visUsed - next );
	visUsed -= size;
	vis[c] = NULL;
	for ( i = 0 ; i < brk.numChunks ; i++ ) {
		if ( vis[i] && (byte *)vis[i] > p ) {
			vis[i] = (vis_t *)( (byte *)vis[i] - size );
		}
	}
}

static qboolean CG_BreakShows( const visPoly_t *p, const unsigned short *covers, int c ) {
	int		i;

	if ( p->shared ) {
		return there[c][p->piece] != there[covers[0] >> 8][covers[0] & 255];
	}
	if ( !there[c][p->piece] ) {
		return qfalse;
	}
	if ( !p->numCovers ) {
		return qtrue;
	}
	for ( i = 0 ; i < p->numCovers ; i++ ) {
		if ( !there[covers[i] >> 8][covers[i] & 255] ) {
			return qtrue;
		}
	}
	return qfalse;
}

/*
============
CG_BreakGather

The polygons of a section that show, sorted: one call to the engine for each run
============
*/
static qboolean CG_BreakGather( int c, polyVert_t *verts, int *numVerts, int maxVerts, run_t *runs, int *numRuns, int maxRuns ) {
	static int		heads[MAX_NAMES * 16], next[8192];
	static short	used[MAX_NAMES * 16];
	int				i, k, n, numUsed, key;
	vis_t			*v = vis[c];
	visPoly_t		*p = VIS_POLYS( v );
	unsigned short	*covers = VIS_COVERS( v );
	visVert_t		*from, *vv = VIS_VERTS( v );
	polyVert_t		*to;
	run_t			*run;

	numUsed = 0;
	n = v->numPolys < ARRAY_LEN( next ) ? v->numPolys : ARRAY_LEN( next );
	for ( i = 0 ; i < n ; i++, p++ ) {
		if ( p->material >= MAX_NAMES || !CG_BreakShows( p, covers + p->firstCover, c ) ) {
			continue;
		}
		key = p->material * 16 + p->numVerts;
		if ( !heads[key] ) {
			used[numUsed++] = key;
		}
		next[i] = heads[key];
		heads[key] = i + 1;
	}
	for ( k = 0 ; k < numUsed ; k++ ) {
		key = used[k];
		if ( *numRuns < maxRuns ) {
			run = &runs[( *numRuns )++];
			run->material = key >> 4;
			run->numVerts = key & 15;
			run->first = *numVerts;
			run->count = 0;
			for ( i = heads[key] ; i && *numVerts + run->numVerts <= maxVerts ; i = next[i - 1] ) {
				from = vv + VIS_POLYS( v )[i - 1].firstVert;
				to = verts + *numVerts;
				for ( n = 0 ; n < run->numVerts ; n++, from++, to++ ) {
					to->xyz[0] = from->xyz[0] * 0.125f;
					to->xyz[1] = from->xyz[1] * 0.125f;
					to->xyz[2] = from->xyz[2] * 0.125f;
					to->st[0] = from->st[0] * ( 1.0f / 1024 );
					to->st[1] = from->st[1] * ( 1.0f / 1024 );
					COPY_COLOR( from->color, to->modulate );
				}
				*numVerts += run->numVerts;
				run->count++;
			}
		}
		heads[key] = 0;
	}
	return *numVerts + 16 < maxVerts && *numRuns < maxRuns;
}

static qboolean CG_BreakBuild( int c ) {
	int			i;
	qboolean	ok;

	drawn[c].first = cacheRunsUsed;
	drawn[c].count = drawn[c].polys = 0;
	if ( !vis[c] ) {
		return qtrue;
	}
	ok = CG_BreakGather( c, cacheVerts, &cacheVertsUsed, CACHE_VERTS, cacheRuns, &cacheRunsUsed, CACHE_RUNS );
	drawn[c].count = cacheRunsUsed - drawn[c].first;
	for ( i = drawn[c].first ; i < cacheRunsUsed ; i++ ) {
		drawn[c].polys += cacheRuns[i].count;
	}
	return ok;
}

// sections that are gone don't need their data (once nothing of them is falling)
static void CG_BreakForget( void ) {
	int		c;

	for ( c = 0 ; c < brk.numChunks ; c++ ) {
		if ( brk.state[c] == BRK_GONE && brk.col[c] ) {
			BG_BreakClose( c, BRK_GONE );
			CG_BreakClose( c );
		}
	}
	CG_BreakLook();
}

// section c changed: it and its broken neighbours look different
static void CG_BreakRebuild( int c, const vec3_t mins, const vec3_t maxs ) {
	int			i, num;
	vec3_t		lo, hi;
	byte		near[BRK_CHUNKS];

	for ( i = 0 ; i < 3 ; i++ ) {
		lo[i] = mins[i] - 1;
		hi[i] = maxs[i] + 1;
	}
	num = BG_BreakNear( lo, hi, near );
	for ( i = 0 ; i < num ; i++ ) {
		rebuild[near[i]] = qtrue;
	}
	rebuild[c] = anyRebuild = qtrue;
}

// ...and that's done here, once for everything that broke in this frame
static void CG_BreakUpdate( void ) {
	int			i;
	qboolean	ok = qtrue;

	if ( !anyRebuild ) {
		return;
	}
	CG_BreakLook();
	for ( i = 0 ; i < brk.numChunks ; i++ ) {
		if ( rebuild[i] && vis[i] ) {
			ok &= CG_BreakBuild( i );
		}
		rebuild[i] = qfalse;
	}
	anyRebuild = qfalse;
	if ( !ok ) {
		// full of old versions: start again
		cacheVertsUsed = cacheRunsUsed = 0;
		for ( i = 0 ; i < brk.numChunks ; i++ ) {
			CG_BreakBuild( i );
		}
	}
}

// ------------------------------------------------------------ shards

static void CG_BreakRotation( const vec3_t axis, float degrees, vec3_t m[3] ) {
	float	c = cos( DEG2RAD( degrees ) ), s = sin( DEG2RAD( degrees ) ), t = 1 - c;
	float	x = axis[0], y = axis[1], z = axis[2];

	VectorSet( m[0], t * x * x + c, t * x * y - s * z, t * x * z + s * y );
	VectorSet( m[1], t * x * y + s * z, t * y * y + c, t * y * z - s * x );
	VectorSet( m[2], t * x * z - s * y, t * y * z + s * x, t * z * z + c );
}

static void CG_BreakMiddle( int code, vec3_t mid ) {
	vec3_t	lo, hi;

	BG_BreakBounds( code >> 8, code & 255, lo, hi );
	VectorAdd( lo, hi, mid );
	VectorScale( mid, 0.5f, mid );
}

static void CG_BreakDust( const vec3_t origin, float radius, float alpha, int time ) {
	vec3_t	up;

	VectorSet( up, crandom() * 30, crandom() * 30, 12 + random() * 25 );
	CG_SmokePuff( origin, up, radius, 0.62f, 0.58f, 0.52f, alpha, time, cg.time, 0, 0, cgs.media.smokePuffShader );
}

// a loose piece, now at "origin" and turned by m (NULL: not at all)
static void CG_BreakShard( int code, const vec3_t origin, vec3_t m[3], const vec3_t velocity ) {
	int				c = code >> 8, piece = code & 255, i, k, n;
	vis_t			*v = vis[c];
	visPoly_t		*p;
	visVert_t		*from;
	unsigned short	*covers;
	shard_t			*s;
	vec3_t			mid, d;

	if ( !v || !brk.col[c] ) {
		return;
	}
	s = &shards[nextShard];
	nextShard = ( nextShard + 1 ) % MAX_SHARDS;
	CG_BreakMiddle( code, mid );
	covers = VIS_COVERS( v );
	s->numPolys = n = 0;
	for ( i = 0, p = VIS_POLYS( v ) ; i < v->numPolys && s->numPolys < SHARD_POLYS ; i++, p++ ) {
		if ( p->material >= MAX_NAMES || n + p->numVerts > SHARD_VERTS
			|| ( p->piece != piece && !( p->shared && covers[p->firstCover] == code ) ) ) {
			continue;
		}
		s->material[s->numPolys] = p->material;
		s->count[s->numPolys++] = p->numVerts;
		from = VIS_VERTS( v ) + p->firstVert;
		for ( k = 0 ; k < p->numVerts ; k++, n++, from++ ) {
			d[0] = ( from->xyz[0] * 0.125f - mid[0] ) * 0.93f;
			d[1] = ( from->xyz[1] * 0.125f - mid[1] ) * 0.93f;
			d[2] = ( from->xyz[2] * 0.125f - mid[2] ) * 0.93f;
			if ( m ) {
				s->verts[n].xyz[0] = DotProduct( d, m[0] );
				s->verts[n].xyz[1] = DotProduct( d, m[1] );
				s->verts[n].xyz[2] = DotProduct( d, m[2] );
			} else {
				VectorCopy( d, s->verts[n].xyz );
			}
			s->verts[n].st[0] = from->st[0] * ( 1.0f / 1024 );
			s->verts[n].st[1] = from->st[1] * ( 1.0f / 1024 );
			COPY_COLOR( from->color, s->verts[n].modulate );
		}
	}
	VectorCopy( origin, s->origin );
	VectorCopy( velocity, s->velocity );
	VectorSet( s->axis, crandom(), crandom(), crandom() + 0.01f );
	VectorNormalize( s->axis );
	s->angle = 0;
	s->spin = crandom() * 500;
	s->glow = qfalse;
	s->start = s->lastMove = cg.time;
	s->end = cg.time + 2600 + rand() % 2200;
}

// piece "code" is back
static void CG_BreakGlow( int code ) {
	shard_t	*s = &shards[nextShard];
	vec3_t	mid;

	if ( !vis[code >> 8] || !brk.col[code >> 8] ) {
		return;
	}
	CG_BreakMiddle( code, mid );
	CG_BreakShard( code, mid, NULL, vec3_origin );
	s->glow = qtrue;
	s->spin = 0;
	s->end = cg.time + GLOW_TIME;
	if ( cg.time - lastMend > 140 || cg.time < lastMend ) {
		lastMend = cg.time;
		trap_S_StartSound( mid, ENTITYNUM_WORLD, CHAN_AUTO, mendSound );
	}
}

static void CG_BreakRunGlow( shard_t *s ) {
	static polyVert_t	out[SHARD_VERTS];
	float	left = ( s->end - cg.time ) / (float)GLOW_TIME;
	int		i, k, n;

	for ( i = n = 0 ; i < s->numPolys ; i++ ) {
		for ( k = 0 ; k < s->count[i] ; k++, n++ ) {
			VectorMA( s->origin, 1.11f + 0.12f * left, s->verts[n].xyz, out[n].xyz );
			out[n].st[0] = out[n].st[1] = 0;
			out[n].modulate[0] = 50 * left;
			out[n].modulate[1] = 230 * left;
			out[n].modulate[2] = 80 * left;
			out[n].modulate[3] = 255;
		}
		trap_R_AddPolyToScene( glowShader, s->count[i], &out[n - s->count[i]] );
	}
}

static void CG_BreakRunShard( shard_t *s ) {
	static polyVert_t	out[SHARD_VERTS];
	vec3_t		next, m[3];
	trace_t		tr;
	float		dt, dot, scale;
	int			i, k, n;

	dt = ( cg.time - s->lastMove ) * 0.001f;
	s->lastMove = cg.time;
	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	if ( dt > 0 && s->spin ) {
		s->velocity[2] -= DEFAULT_GRAVITY * dt;
		VectorMA( s->origin, dt, s->velocity, next );
		CG_Trace( &tr, s->origin, NULL, NULL, next, -1, CONTENTS_SOLID );
		if ( tr.fraction == 1 || tr.startsolid ) {
			VectorCopy( next, s->origin );
			if ( tr.startsolid && cg.time - s->start > 1200 ) {
				s->end = 0;
				return;
			}
		} else {
			VectorMA( tr.endpos, 0.5f, tr.plane.normal, s->origin );
			dot = DotProduct( s->velocity, tr.plane.normal );
			VectorMA( s->velocity, -1.35f * dot, tr.plane.normal, s->velocity );
			VectorScale( s->velocity, 0.62f, s->velocity );
			s->spin *= 0.6f;
			if ( tr.plane.normal[2] > 0.7f && VectorLength( s->velocity ) < 45 ) {
				s->spin = 0;			// lies still
			}
		}
		s->angle += s->spin * dt;
	}
	scale = ( s->end - cg.time ) / 350.0f;
	if ( scale > 1 ) {
		scale = 1;
	}
	if ( CG_OutOfView( s->origin, 64 ) ) {
		return;
	}
	CG_BreakRotation( s->axis, s->angle, m );
	for ( i = n = 0 ; i < s->numPolys ; i++ ) {
		for ( k = 0 ; k < s->count[i] ; k++, n++ ) {
			out[n] = s->verts[n];
			out[n].xyz[0] = s->origin[0] + scale * DotProduct( s->verts[n].xyz, m[0] );
			out[n].xyz[1] = s->origin[1] + scale * DotProduct( s->verts[n].xyz, m[1] );
			out[n].xyz[2] = s->origin[2] + scale * DotProduct( s->verts[n].xyz, m[2] );
		}
		trap_R_AddPolyToScene( materials[s->material[i]], s->count[i], &out[n - s->count[i]] );
	}
}

// ------------------------------------------------------------ falling parts

// where a point of a falling part is now
static void CG_BreakPose( fall_t *f, vec3_t m[3], vec3_t move ) {
	float	t, angle;

	t = ( cg.time - f->start ) / (float)f->duration;
	if ( t < 0 ) {
		t = 0;
	} else if ( t > 1 ) {
		t = 1;
	}
	VectorCopy( f->pivot, move );
	if ( f->topple ) {
		angle = 88 * t * t * ( 0.4f + 0.6f * t );
		move[2] -= f->dist * t * t;
	} else {
		angle = ( f->dist >= 4096 ? 70 : 9 ) * t;
		t *= f->duration * 0.001f;
		move[2] -= 0.5f * DEFAULT_GRAVITY * t * t;
	}
	CG_BreakRotation( f->axis, angle, m );
}

static void CG_BreakLand( fall_t *f ) {
	vec3_t	m[3], move, d, p, v, mid;
	int		i, k, num;

	CG_BreakPose( f, m, move );
	f->id = 0;
	if ( f->dist >= 4096 || !f->numPieces ) {
		return;
	}
	VectorClear( mid );
	num = f->numPieces < LAND_SHARDS ? f->numPieces : LAND_SHARDS;
	for ( i = 0 ; i < num ; i++ ) {
		k = f->pieces[i * f->numPieces / num];
		if ( !brk.col[k >> 8] ) {
			continue;
		}
		CG_BreakMiddle( k, d );
		VectorSubtract( d, f->pivot, d );
		p[0] = move[0] + DotProduct( d, m[0] );
		p[1] = move[1] + DotProduct( d, m[1] );
		p[2] = move[2] + DotProduct( d, m[2] ) + 4;
		VectorSet( v, crandom() * 190, crandom() * 190, 60 + random() * 210 );
		CG_BreakShard( k, p, m, v );
		VectorCopy( p, mid );
		if ( i % 3 == 0 ) {
			CG_BreakDust( p, 26 + random() * 26, 0.45f, 1100 + rand() % 900 );
		}
	}
	trap_S_StartSound( mid, ENTITYNUM_WORLD, CHAN_AUTO, crashSound );
}

static void CG_BreakRunFall( fall_t *f ) {
	static polyVert_t	out[FALL_VERTS];
	vec3_t		m[3], move, d;
	int			i;

	if ( cg.time >= f->start + f->duration ) {
		CG_BreakLand( f );
		return;
	}
	CG_BreakPose( f, m, move );
	for ( i = 0 ; i < f->numVerts ; i++ ) {
		out[i] = f->verts[i];
		VectorSubtract( f->verts[i].xyz, f->pivot, d );
		out[i].xyz[0] = move[0] + DotProduct( d, m[0] );
		out[i].xyz[1] = move[1] + DotProduct( d, m[1] );
		out[i].xyz[2] = move[2] + DotProduct( d, m[2] );
	}
	for ( i = 0 ; i < f->numRuns ; i++ ) {
		trap_R_AddPolysToScene( materials[f->runs[i].material], f->runs[i].numVerts, out + f->runs[i].first, f->runs[i].count );
	}
}

// these pieces (fallMask) of section c belong to fall "id"
static void CG_BreakAddFall( int c, int id, const char *text ) {
	fall_t	*f;
	int		i, yaw;

	for ( f = falls ; f < falls + MAX_FALLS && f->id != id + 1 ; f++ ) {
	}
	if ( f == falls + MAX_FALLS ) {
		f = falls;
		for ( i = 0 ; i < MAX_FALLS ; i++ ) {
			if ( !falls[i].id ) {
				f = &falls[i];
				break;
			}
			if ( falls[i].start < f->start ) {
				f = &falls[i];
			}
		}
		if ( f->id ) {
			CG_BreakLand( f );
		}
		f->id = id + 1;
		f->numVerts = f->numRuns = f->numPieces = 0;
		text = strchr( text + 1, ' ' );		// skip its number
		f->start = cg.time;					// (the server's time in the text is a moment ago)
		for ( i = 0 ; i < 9 && text ; i++, text = strchr( text + 1, ' ' ) ) {
			yaw = atoi( text + 1 );
			switch ( i ) {
			case 1: f->duration = yaw > 0 ? yaw : 1; break;
			case 2: f->topple = yaw; break;
			case 3: f->pivot[0] = yaw; break;
			case 4: f->pivot[1] = yaw; break;
			case 5: f->pivot[2] = yaw; break;
			case 6: VectorSet( f->axis, -sin( DEG2RAD( yaw ) ), cos( DEG2RAD( yaw ) ), 0 ); break;
			case 7: f->dist = yaw; break;
			}
		}
		trap_S_StartSound( f->pivot, ENTITYNUM_WORLD, CHAN_AUTO, fallSound );
	}
	for ( i = 0 ; i < brk.numChunks ; i++ ) {
		there[i] = noneThere;
	}
	there[c] = fallMask[c];
	CG_BreakGather( c, f->verts, &f->numVerts, FALL_VERTS, f->runs, &f->numRuns, FALL_RUNS );
	for ( i = 0 ; i < brk.chunk[c].numPieces && f->numPieces < FALL_PIECES ; i++ ) {
		if ( fallMask[c][i] ) {
			f->pieces[f->numPieces++] = BRK_CODE( c, i );
		}
	}
}

// ------------------------------------------------------------ changes

// which way can a piece fly? Away from the pieces round it that are still there
static void CG_BreakWayOut( int c, int piece, const vec3_t mid, vec3_t out ) {
	brkPiece_t		*p = BRK_PIECE( brk.col[c] ) + piece;
	unsigned short	*near = BRK_NEAR( brk.col[c] ) + p->firstNear;
	int				i;
	vec3_t			d;

	VectorClear( out );
	for ( i = 0 ; i < p->numNear ; i++ ) {
		if ( near[i] >> 8 == c ) {
			CG_BreakMiddle( near[i], d );
			VectorSubtract( d, mid, d );
			VectorNormalize( d );
			VectorMA( out, newAlive[near[i] & 255] ? -1 : 1, d, out );
		}
	}
	VectorNormalize( out );
}

/*
============
CG_BreakConfig

The server says how section c is now
============
*/
void CG_BreakConfig( int c, const char *text, qboolean effects ) {
	int			i, state, id, lost;
	qboolean	back = qfalse;
	qboolean	opened = !brk.col[c >= 0 && c < BRK_CHUNKS ? c : 0];
	vec3_t		lo, hi, mins, maxs, mid, v, all[2];
	const char	*tail;

	if ( !breakable || c < 0 || c >= brk.numChunks ) {
		return;
	}
	state = BG_BreakParse( c, text, newAlive );
	if ( state == BRK_WHOLE ) {
		BG_BreakClose( c, BRK_WHOLE );
		CG_BreakClose( c );
		CG_BreakRebuild( c, brk.chunk[c].mins, brk.chunk[c].maxs );
		return;
	}
	if ( state == BRK_GONE && brk.state[c] == BRK_GONE ) {
		return;
	}
	if ( brk.col[c] ) {
		brk.state[c] = BRK_BROKEN;
	} else {
		if ( brk.state[c] == BRK_GONE ) {
			back = qtrue;
			brk.state[c] = BRK_WHOLE;
		}
		if ( state == BRK_GONE && !effects ) {
			BG_BreakClose( c, BRK_GONE );
			return;
		}
		if ( !BG_BreakOpen( c ) ) {
			CG_BreakForget();
			BG_BreakOpen( c );
		}
		if ( !brk.col[c] || !CG_BreakOpen( c ) ) {
			BG_BreakClose( c, state == BRK_GONE ? BRK_GONE : BRK_WHOLE );
			CG_BreakClose( c );
			CG_BreakRebuild( c, brk.chunk[c].mins, brk.chunk[c].maxs );
			return;
		}
		if ( back ) {
			memset( brk.alive[c], 0, BRK_PIECES );		// it was gone, and a part of it is repaired
		}
	}

	// what's gone since the last time?
	ClearBounds( mins, maxs );
	ClearBounds( all[0], all[1] );
	if ( opened ) {
		VectorCopy( brk.chunk[c].mins, all[0] );
		VectorCopy( brk.chunk[c].maxs, all[1] );
	}
	lost = 0;
	for ( i = 0 ; i < brk.chunk[c].numPieces ; i++ ) {
		fallMask[c][i] = brk.alive[c][i] && !newAlive[i];
		if ( !brk.alive[c][i] != !newAlive[i] ) {
			BG_BreakBounds( c, i, lo, hi );
			AddPointToBounds( lo, all[0], all[1] );
			AddPointToBounds( hi, all[0], all[1] );
		}
		if ( fallMask[c][i] ) {
			lost++;
			BG_BreakBounds( c, i, lo, hi );
			AddPointToBounds( lo, mins, maxs );
			AddPointToBounds( hi, mins, maxs );
		}
	}
	if ( lost ) {
		CG_BreakMarks( c, fallMask[c], mins, maxs );
	}
	if ( lost && effects ) {
		tail = strchr( text, ' ' );
		id = tail ? atoi( tail + 1 ) : -1;
		if ( tail && id != lastFall[c] ) {
			lastFall[c] = id;
			CG_BreakAddFall( c, id, tail );
		} else {
			for ( i = 0 ; i < brk.chunk[c].numPieces ; i++ ) {
				if ( !fallMask[c][i] ) {
					continue;
				}
				CG_BreakMiddle( BRK_CODE( c, i ), mid );
				CG_BreakWayOut( c, i, mid, v );
				VectorScale( v, 110 + random() * 120, v );
				v[0] += crandom() * 70;
				v[1] += crandom() * 70;
				v[2] += 40 + random() * 100;
				CG_BreakShard( BRK_CODE( c, i ), mid, NULL, v );
				CG_BreakDust( mid, 12 + random() * 10, 0.4f, 600 + rand() % 500 );
				if ( cg.time - lastCrack > 70 || cg.time < lastCrack ) {
					lastCrack = cg.time;
					trap_S_StartSound( mid, ENTITYNUM_WORLD, CHAN_AUTO, crackSound[rand() % 3] );
				}
			}
		}
	}
	for ( i = 0 ; effects && i < brk.chunk[c].numPieces ; i++ ) {
		if ( newAlive[i] && !brk.alive[c][i] ) {
			CG_BreakGlow( BRK_CODE( c, i ) );
		}
	}
	memcpy( brk.alive[c], newAlive, BRK_PIECES );
	if ( state == BRK_GONE ) {
		// (a falling part still needs the shapes of its pieces when it lands)
		brk.state[c] = BRK_GONE;
		drawn[c].count = drawn[c].polys = 0;
	}
	CG_BreakRebuild( c, all[0], all[1] );
}

void CG_BreakInit( void ) {
	int		i;
	char	map[MAX_QPATH];

	memset( vis, 0, sizeof( vis ) );
	memset( drawn, 0, sizeof( drawn ) );
	memset( falls, 0, sizeof( falls ) );
	memset( shards, 0, sizeof( shards ) );
	memset( allThere, 1, sizeof( allThere ) );
	memset( lastFall, -1, sizeof( lastFall ) );
	visUsed = cacheVertsUsed = cacheRunsUsed = 0;

	COM_StripExtension( COM_SkipPath( cgs.mapname ), map, sizeof( map ) );
	breakable = BG_BreakInit( map, NULL );
	if ( !breakable ) {
		return;
	}
	if ( brk.numMarks > MAX_MARK_TRIS
		|| BG_BreakRead( "marks.dat", markTris, sizeof( markTris ) ) != brk.numMarks * sizeof( markTri_t ) ) {
		CG_Printf( "break: no marks.dat\n" );
		brk.numMarks = 0;
	}
	for ( i = 0 ; i < brk.numNames && i < MAX_NAMES ; i++ ) {
		materials[i] = trap_R_RegisterShader( va( "break/%s/%i", map, i ) );
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		crackSound[i] = trap_S_RegisterSound( va( "sound/break/crack%i.wav", i + 1 ), qfalse );
	}
	mendSound = trap_S_RegisterSound( "sound/break/mend.wav", qfalse );
	glowShader = trap_R_RegisterShader( "minimods/mendGlow" );
	CG_SkullRegister( map );
	fallSound = trap_S_RegisterSound( "sound/break/fall.wav", qfalse );
	crashSound = trap_S_RegisterSound( "sound/break/crash.wav", qfalse );
	for ( i = 0 ; i < brk.numChunks ; i++ ) {
		const char	*s = CG_ConfigString( CS_BREAK + i );

		if ( s[0] ) {
			CG_BreakConfig( i, s, qfalse );
		}
	}
	CG_BreakLook();
}

// ------------------------------------------------------------ every frame

void CG_AddBreakable( void ) {
	static short	order[BRK_CHUNKS];
	static float	range[BRK_CHUNKS];
	static int		lastTime, checked;
	int				i, k, n, c, polys;
	vec3_t			mid, d;
	float			r;
	refEntity_t		ent;
	run_t			*run;

	if ( !breakable ) {
		return;
	}
	memset( &ent, 0, sizeof( ent ) );
	AxisCopy( axisDefault, ent.axis );
	ent.reType = RT_MODEL;
	CG_BreakUpdate();
	n = 0;
	for ( c = 0 ; c < brk.numChunks ; c++ ) {
		if ( brk.state[c] != BRK_WHOLE && !drawn[c].count ) {
			continue;
		}
		VectorAdd( brk.chunk[c].mins, brk.chunk[c].maxs, mid );
		VectorScale( mid, 0.5f, mid );
		r = Distance( mid, brk.chunk[c].maxs );
		if ( CG_OutOfView( mid, r + 1 ) ) {
			continue;
		}
		if ( brk.state[c] == BRK_WHOLE ) {
			ent.hModel = cgs.inlineDrawModel[brk.firstModel + c];
			trap_R_AddRefEntityToScene( &ent );
			continue;
		}
		VectorSubtract( mid, cg.refdef.vieworg, d );
		r = VectorLength( d ) - r;
		for ( i = n++ ; i > 0 && range[i - 1] > r ; i-- ) {
			range[i] = range[i - 1];
			order[i] = order[i - 1];
		}
		range[i] = r;
		order[i] = c;
	}
	// the nearest first: the engine stops when it has too many
	polys = 0;
	for ( k = 0 ; k < n ; k++ ) {
		c = order[k];
		polys += drawn[c].polys;
		for ( i = 0, run = cacheRuns + drawn[c].first ; i < drawn[c].count ; i++, run++ ) {
			trap_R_AddPolysToScene( materials[run->material], run->numVerts, cacheVerts + run->first, run->count );
		}
	}
	for ( i = 0 ; i < MAX_FALLS ; i++ ) {
		if ( falls[i].id ) {
			CG_BreakRunFall( &falls[i] );
		}
	}
	for ( i = 0 ; i < MAX_SHARDS ; i++ ) {
		if ( shards[i].end > cg.time && shards[i].start <= cg.time ) {
			if ( shards[i].glow ) {
				CG_BreakRunGlow( &shards[i] );
			} else {
				CG_BreakRunShard( &shards[i] );
			}
		}
	}
	// sections that are gone: forget them once nothing of them is falling
	if ( cg.time > checked + 1000 || cg.time < checked ) {
		checked = cg.time;
		for ( i = 0 ; i < MAX_FALLS && !falls[i].id ; i++ ) {
		}
		if ( i == MAX_FALLS ) {
			CG_BreakForget();
		}
		if ( cg_stats.integer ) {
			CG_Printf( "break: %i broken, %i polygons, cache %i, pool %i KB, %i ms, state %i of 16000\n", brk.numLoaded, polys,
				cacheVertsUsed, visUsed >> 10, cg.time - lastTime, cgs.gameState.dataCount );
		}
	}
	lastTime = cg.time;
}

// ------------------------------------------------------------ collision

// what the engine doesn't find itself in CG_Trace: our sections aren't in the snapshots
void CG_BreakTrace( trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int mask ) {
	int			c, i, n, numNear;
	vec3_t		lo, hi;
	trace_t		t;
	byte		near[BRK_CHUNKS];

	if ( !breakable ) {
		return;
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		lo[i] = ( start[i] < end[i] ? start[i] : end[i] ) + ( mins ? mins[i] : 0 ) - 1;
		hi[i] = ( start[i] > end[i] ? start[i] : end[i] ) + ( maxs ? maxs[i] : 0 ) + 1;
	}
	numNear = BG_BreakNear( lo, hi, near );
	for ( n = 0 ; n < numNear && !tr->allsolid ; n++ ) {
		c = near[n];
		if ( brk.state[c] != BRK_WHOLE ) {
			continue;
		}
		trap_CM_BoxTrace( &t, start, end, mins, maxs, trap_CM_InlineModel( brk.firstModel + c ), mask );
		if ( t.allsolid || t.fraction < tr->fraction ) {
			t.entityNum = ENTITYNUM_WORLD;
			t.startsolid |= tr->startsolid;
			*tr = t;
		} else if ( t.startsolid ) {
			tr->startsolid = qtrue;
		}
	}
	BG_BreakTrace( tr, start, mins, maxs, end, mask, NULL, NULL );
}

int CG_BreakContents( const vec3_t p ) {
	int			c, n, numNear, contents = 0;
	byte		near[BRK_CHUNKS];

	if ( !breakable ) {
		return 0;
	}
	numNear = BG_BreakNear( p, p, near );
	for ( n = 0 ; n < numNear ; n++ ) {
		c = near[n];
		if ( brk.state[c] == BRK_WHOLE ) {
			contents |= trap_CM_PointContents( p, trap_CM_InlineModel( brk.firstModel + c ) );
		}
	}
	return BG_BreakInside( p ) ? contents | CONTENTS_SOLID : contents;
}

// ------------------------------------------------------------ bullet holes and blood

#define MARK_VERTS		32

// keep the part of a polygon in front of a plane
int CG_BreakChop( vec3_t *in, int num, vec3_t *out, const vec3_t normal, float dist ) {
	float	d[MARK_VERTS + 1], f;
	int		i, k, n = 0;

	for ( i = 0 ; i < num ; i++ ) {
		d[i] = DotProduct( in[i], normal ) - dist;
	}
	d[num] = d[0];
	for ( i = 0 ; i < num && n < MARK_VERTS - 2 ; i++ ) {
		if ( d[i] >= -0.05f ) {
			VectorCopy( in[i], out[n] );
			n++;
		}
		if ( ( d[i] > 0.05f && d[i + 1] < -0.05f ) || ( d[i] < -0.05f && d[i + 1] > 0.05f ) ) {
			f = d[i] / ( d[i] - d[i + 1] );
			k = ( i + 1 ) % num;
			out[n][0] = in[i][0] + f * ( in[k][0] - in[i][0] );
			out[n][1] = in[i][1] + f * ( in[k][1] - in[i][1] );
			out[n][2] = in[i][2] + f * ( in[k][2] - in[i][2] );
			n++;
		}
	}
	return n < 3 ? 0 : n;
}

/*
============
CG_MarkFragments

Like trap_CM_MarkFragments, which only knows the part of the map that can't break
============
*/
int CG_MarkFragments( int numPoints, const vec3_t *points, const vec3_t projection, int maxPoints, vec3_t pointBuffer,
		int maxFragments, markFragment_t *fragments ) {
	vec3_t		dir, normals[8], lo, hi, v1, v2, buf[2][MARK_VERTS], *poly, normal;
	float		dists[8];
	int			i, k, c, n, num, which, numPlanes, usedPoints;
	brkChunk_t	*b;
	markTri_t	*t;
	run_t		*run;
	polyVert_t	*v;
	int			r, q, m, numNear;
	byte		near[BRK_CHUNKS];

	if ( !breakable ) {
		return trap_CM_MarkFragments( numPoints, points, projection, maxPoints, pointBuffer, maxFragments, fragments );
	}
	VectorNormalize2( projection, dir );
	ClearBounds( lo, hi );
	for ( i = 0 ; i < numPoints ; i++ ) {
		AddPointToBounds( points[i], lo, hi );
		VectorAdd( points[i], projection, v1 );
		AddPointToBounds( v1, lo, hi );
		VectorMA( points[i], -20, dir, v1 );
		AddPointToBounds( v1, lo, hi );
		VectorSubtract( points[( i + 1 ) % numPoints], points[i], v1 );
		VectorScale( projection, -1, v2 );
		CrossProduct( v1, v2, normals[i] );
		VectorNormalize( normals[i] );
		dists[i] = DotProduct( normals[i], points[i] );
	}
	VectorCopy( dir, normals[numPoints] );
	dists[numPoints] = DotProduct( dir, points[0] ) - 32;
	VectorScale( dir, -1, normals[numPoints + 1] );
	dists[numPoints + 1] = DotProduct( normals[numPoints + 1], points[0] ) - 20;
	numPlanes = numPoints + 2;
	num = usedPoints = 0;

#define CHOP_IT													\
	for ( i = which = 0 ; i < numPlanes && n ; i++ ) {			\
		n = CG_BreakChop( buf[which], n, buf[which ^ 1], normals[i], dists[i] );	\
		which ^= 1;												\
	}															\
	if ( n ) {													\
		if ( num == maxFragments || usedPoints + n > maxPoints ) {	\
			return num;											\
		}														\
		poly = (vec3_t *)pointBuffer + usedPoints;				\
		memcpy( poly, buf[which], n * sizeof( vec3_t ) );		\
		fragments[num].firstPoint = usedPoints;					\
		fragments[num].numPoints = n;							\
		usedPoints += n;										\
		num++;													\
	}

	CG_BreakUpdate();
	numNear = BG_BreakNear( lo, hi, near );
	for ( m = 0 ; m < numNear ; m++ ) {
		c = near[m];
		b = &brk.chunk[c];
		if ( brk.state[c] == BRK_GONE ) {
			continue;
		}
		if ( brk.state[c] == BRK_WHOLE ) {
			t = markTris + b->firstMark;
			for ( k = 0 ; k < b->numMarks && b->firstMark + k < brk.numMarks ; k++, t++ ) {
				if ( DotProduct( t->normal, dir ) > -0.5f
					|| ( t->v[0][0] < lo[0] && t->v[1][0] < lo[0] && t->v[2][0] < lo[0] )
					|| ( t->v[0][0] > hi[0] && t->v[1][0] > hi[0] && t->v[2][0] > hi[0] )
					|| ( t->v[0][1] < lo[1] && t->v[1][1] < lo[1] && t->v[2][1] < lo[1] )
					|| ( t->v[0][1] > hi[1] && t->v[1][1] > hi[1] && t->v[2][1] > hi[1] )
					|| ( t->v[0][2] < lo[2] && t->v[1][2] < lo[2] && t->v[2][2] < lo[2] )
					|| ( t->v[0][2] > hi[2] && t->v[1][2] > hi[2] && t->v[2][2] > hi[2] ) ) {
					continue;
				}
				memcpy( buf[0], t->v, sizeof( t->v ) );
				n = 3;
				CHOP_IT
			}
			continue;
		}
		for ( r = 0, run = cacheRuns + drawn[c].first ; r < drawn[c].count ; r++, run++ ) {
			v = cacheVerts + run->first;
			for ( k = 0 ; k < run->count ; k++, v += run->numVerts ) {
				if ( fabs( v->xyz[0] - points[0][0] ) > 200 || fabs( v->xyz[1] - points[0][1] ) > 200
					|| fabs( v->xyz[2] - points[0][2] ) > 200 ) {
					continue;
				}
				// nearly all of them are completely on one side of it
				n = run->numVerts;
				for ( i = 0 ; i < 3 ; i++ ) {
					if ( v->xyz[i] < lo[i] ) {
						for ( q = 1 ; q < n && v[q].xyz[i] < lo[i] ; q++ ) {
						}
					} else if ( v->xyz[i] > hi[i] ) {
						for ( q = 1 ; q < n && v[q].xyz[i] > hi[i] ; q++ ) {
						}
					} else {
						continue;
					}
					if ( q == n ) {
						break;
					}
				}
				if ( i < 3 ) {
					continue;
				}
				VectorSubtract( v[1].xyz, v[0].xyz, v1 );
				VectorSubtract( v[2].xyz, v[0].xyz, v2 );
				CrossProduct( v2, v1, normal );
				if ( fabs( DotProduct( normal, dir ) ) < 0.5f * VectorNormalize( normal ) ) {
					continue;
				}
				n = run->numVerts;
				for ( q = 0 ; q < n ; q++ ) {
					VectorCopy( v[q].xyz, buf[0][q] );
				}
				CHOP_IT
			}
		}
	}
	return num;
}

// is this point on one of the pieces that just went away?
qboolean CG_BreakOnLost( int c, const byte *lost, const vec3_t p ) {
	int			i, x = p[0] * 8, y = p[1] * 8, z = p[2] * 8;
	brkPiece_t	*piece = BRK_PIECE( brk.col[c] );

	for ( i = 0 ; i < brk.chunk[c].numPieces ; i++, piece++ ) {
		if ( lost[i] && x >= piece->mins[0] - 8 && x <= piece->maxs[0] + 8 && y >= piece->mins[1] - 8
			&& y <= piece->maxs[1] + 8 && z >= piece->mins[2] - 8 && z <= piece->maxs[2] + 8 ) {
			return qtrue;
		}
	}
	return qfalse;
}

void CG_BreakLimits( void ) {
	// for the next time the renderer starts (the menu does this too)
	trap_Cvar_Set( "r_maxpolys", DRAW_POLYS );
	trap_Cvar_Set( "r_maxpolyverts", DRAW_VERTS );
}
