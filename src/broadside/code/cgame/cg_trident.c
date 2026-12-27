/*
broadside: the lightning of Neptune's trident. Who it hits: Weapon_Trident_Fire in game/g_pirateguns.c
*/
#include "cg_ships.h"

#define MAX_BOLTS		32
#define BOLT_TIME		260

typedef struct {
	vec3_t	from, to;
	int		start, seed, kind;
} bolt_t;

static bolt_t	bolts[MAX_BOLTS];
static int		nextBolt;

static struct {
	qhandle_t	bolt, glow, puff;
	sfxHandle_t	zap;
} td;

void CG_TridentRegister( void ) {
	td.bolt = SHADER( "bolt" );
	td.glow = SHADER( "glow" );
	td.puff = SHADER( "puff" );
	td.zap = SOUND( "zap" );
	memset( bolts, 0, sizeof( bolts ) );
	nextBolt = 0;
}

qboolean CG_TridentEvent( centity_t *cent, int event, vec3_t position ) {
	entityState_t	*es = &cent->currentState;
	bolt_t			*b;
	vec3_t			v;
	int				i;

	if ( event != EV_BOLT ) {
		return qfalse;
	}
	b = &bolts[nextBolt++ % MAX_BOLTS];
	VectorCopy( position, b->from );
	VectorCopy( es->origin2, b->to );
	b->start = cg.time;
	b->seed = rand() & 0x7fff;
	b->kind = es->generic1;
	if ( b->kind != 2 ) {
		// out of the prongs, not out of the eyes
		if ( es->otherEntityNum == cg.snap->ps.clientNum && !cg.renderingThirdPerson ) {
			VectorMA( cg.refdef.vieworg, 30, cg.refdef.viewaxis[0], b->from );
			VectorMA( b->from, -5, cg.refdef.viewaxis[1], b->from );
			VectorMA( b->from, -10, cg.refdef.viewaxis[2], b->from );
		} else {
			VectorSubtract( b->to, b->from, v );
			VectorNormalize( v );
			VectorMA( b->from, 18, v, b->from );
			b->from[2] -= 8;
		}
	}
	if ( b->kind == 3 ) {
		return qtrue;
	}
	if ( b->kind ) {
		trap_S_StartSound( b->to, ENTITYNUM_WORLD, CHAN_AUTO, td.zap );
	}
	for ( i = 0 ; i < 5 ; i++ ) {
		VectorSet( v, crandom() * 90, crandom() * 90, 30 + random() * 80 );
		Puff( td.glow, b->to, v, 7 + rand() % 7, 0.45f, 0.75f, 1, 1, 260 + rand() % 260 );
	}
	if ( !b->kind ) {
		VectorSet( v, 0, 0, 30 );
		Puff( td.puff, b->to, v, 20, 0.5f, 0.55f, 0.6f, 0.6f, 700 );
	}
	return qtrue;
}

// a crooked way from a to b
static void Crooked( const vec3_t a, const vec3_t b, float wide, float f, int *seed, int forks ) {
	vec3_t	d, right, up, at, next, end;
	byte	blue[4], white[4];
	float	len, off, r, k1, w;
	int		i, k, n;

	VectorSubtract( b, a, d );
	len = VectorNormalize( d );
	PerpendicularVector( right, d );
	CrossProduct( d, right, up );
	n = len / 50 + 3;
	n = n > 26 ? 26 : n;
	off = 5 + len / n * 0.2f;
	Colour( blue, 0.12f * f, 0.3f * f, 0.75f * f, 1 );
	Colour( white, 0.85f * f, 0.95f * f, 1.0f * f, 1 );
	VectorCopy( a, at );
	for ( i = 1 ; i <= n ; i++ ) {
		VectorMA( a, len * i / n, d, next );
		k1 = len * i / n / 260;			// thin and straight at your eyes, wild further away
		k1 = k1 > 1 ? 1 : k1 < 0.15f ? 0.15f : k1;
		w = wide * ( 0.3f + 0.7f * k1 );
		if ( i < n ) {
			r = Q_crandom( seed ) * off * k1;
			VectorMA( next, r, right, next );
			r = Q_crandom( seed ) * off * k1;
			VectorMA( next, r, up, next );
		}
		Line( td.bolt, at, next, w * 3.4f, 0, 1, blue, blue );
		Line( td.bolt, at, next, w, 0, 1, white, white );
		if ( forks && k1 > 0.6f && i < n && Q_random( seed ) < 0.22f ) {
			for ( k = 0 ; k < 3 ; k++ ) {
				end[k] = next[k] + d[k] * 70 + Q_crandom( seed ) * 60;
			}
			Crooked( next, end, wide * 0.5f, f * 0.7f, seed, 0 );
		}
		VectorCopy( next, at );
	}
}

void CG_AddBolts( void ) {
	bolt_t	*b;
	float	f;
	int		i, age, seed;

	for ( i = 0, b = bolts ; i < MAX_BOLTS ; i++, b++ ) {
		age = cg.time - b->start;
		if ( !b->start || age < 0 || age > BOLT_TIME ) {
			continue;
		}
		f = 1 - (float)age / BOLT_TIME;
		seed = b->seed + age / 45 * 977;		// another way every few pictures
		Crooked( b->from, b->to, b->kind == 2 ? 3.2f : 3.8f, f, &seed, 1 );
		if ( b->kind != 2 ) {
			Sprite( td.glow, b->from, 9 * f + 2, seed % 360, 0.35f * f, 0.65f * f, f, 1 );
		}
		if ( b->kind != 3 ) {
			Sprite( td.glow, b->to, 36 * f + 6, seed % 360, 0.35f * f, 0.65f * f, f, 1 );
			trap_R_AddLightToScene( b->to, 260 * f, 0.4f, 0.7f, 1 );
		}
	}
}

// (for the storm, cg_shore.c)
void CG_BigBolt( const vec3_t from, const vec3_t to, float wide, float f, int seed ) {
	Crooked( from, to, wide, f, &seed, 1 );
}
