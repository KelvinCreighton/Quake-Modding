// cg_spider.c -- minimods (mm_spiders): draws the mechanical spiders of g_spider.c

#include "cg_local.h"

#define SPIDER_FRAMES	8		// of walking; the one after is the leap
#define SPIDER_STRIDE	( 4.0f * SPIDER_SCALE )		// units it moves per frame

static qhandle_t	spiderModel, legModel;

// how each one is turned now; follows what the server says smoothly, so it
// doesn't flip over at a corner in one frame
static struct {
	int		start, time, heaves;
	vec3_t	up, forward;
} turned[MAX_GENTITIES];

void CG_SpiderRegister( void ) {
	spiderModel = trap_R_RegisterModel( "models/spider/spider.md3" );
	legModel = trap_R_RegisterModel( "models/spider/leg.md3" );
	trap_S_RegisterSound( "sound/spider/hatch.wav", qfalse );
	trap_S_RegisterSound( "sound/spider/skitter.wav", qfalse );
	trap_S_RegisterSound( "sound/spider/leap.wav", qfalse );
}

// it exploded: its legs fly away
void CG_SpiderBits( const vec3_t origin ) {
	localEntity_t	*le;
	int				i, k;

	for ( i = 0 ; i < 8 ; i++ ) {
		le = CG_AllocLocalEntity();
		le->leType = LE_FRAGMENT;
		le->leFlags = LEF_TUMBLE;
		le->startTime = cg.time;
		le->endTime = cg.time + 4000 + rand() % 1500;
		le->refEntity.hModel = legModel;
		VectorCopy( origin, le->refEntity.origin );
		AxisCopy( axisDefault, le->refEntity.axis );
		le->pos.trType = TR_GRAVITY;
		le->pos.trTime = cg.time;
		VectorCopy( origin, le->pos.trBase );
		VectorSet( le->pos.trDelta, crandom() * 260, crandom() * 260, 60 + random() * 280 );
		le->angles.trType = TR_LINEAR;
		le->angles.trTime = cg.time;
		for ( k = 0 ; k < 3 ; k++ ) {
			le->angles.trBase[k] = random() * 360;
			le->angles.trDelta[k] = crandom() * 700;
		}
		le->bounceFactor = 0.45f;
		le->leMarkType = LEMT_NONE;
		le->leBounceSoundType = LEBS_NONE;
	}
}

static void CG_SpiderScale( refEntity_t *re, float scale ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		VectorScale( re->axis[i], scale, re->axis[i] );
	}
	re->nonNormalizedAxes = qtrue;
}

#define HEAVES		3
#define HEAVE_LONG	0.13f
static const float	heaveAt[HEAVES] = { 0.18f, 0.40f, 0.62f };	// in parts of SPIDER_UNFOLD_TIME; make_spider.py has them too
#define FOLD_AT		0.80f										// lies down on the surface from then on

/*
It pushes itself out of the hole: first just its eyes, then head first in a few heaves,
then it folds down onto the surface. "up" is away from that. Changes where it is and
how it's turned; returns the step of its walk.
*/
static float CG_SpiderOut( refEntity_t *re, const vec3_t up, const vec3_t forward, int n, int age ) {
	float	t, a, out, step, side, tall;
	int		i, k;
	vec3_t	right, p, v;

	t = (float)age / SPIDER_UNFOLD_TIME;
	if ( t < 0 ) {
		t = 0;
	} else if ( t > 1 ) {
		t = 1;
	}
	out = 0;
	step = age * 0.004f;
	side = 0.15f;
	for ( i = 0 ; i < HEAVES ; i++ ) {
		a = ( t - heaveAt[i] ) / HEAVE_LONG;
		if ( a <= 0 ) {
			break;
		}
		if ( turned[n].heaves <= i ) {
			// dust and grit
			turned[n].heaves = i + 1;
			for ( k = 0 ; k < 4 ; k++ ) {
				VectorSet( p, re->origin[0] + crandom() * 12, re->origin[1] + crandom() * 12, re->origin[2] + crandom() * 12 );
				VectorScale( up, 20 + random() * 40, v );
				v[2] -= 15;
				CG_SmokePuff( p, v, 10 + random() * 12, 0.62f, 0.58f, 0.52f, 0.5f, 900 + rand() % 700, cg.time, 0, 0,
					cgs.media.smokePuffShader );
			}
		}
		if ( a < 1 ) {
			out += a * a * ( 3 - 2 * a );
			step += a * 9;				// scrabbles
			side = 0.9f;
		} else {
			out += 1 - 0.18f * ( a < 1.5f ? ( a - 1 ) * 2 : 1 ) * ( i < HEAVES - 1 );	// slips back a bit
			step += 9;
		}
	}
	out /= HEAVES;

	// from pointing straight out to lying flat
	a = t < FOLD_AT ? 0 : ( t - FOLD_AT ) / ( 1 - FOLD_AT );
	a = ( 1 - a * a * ( 3 - 2 * a ) ) * M_PI / 2;
	tall = sin( a );
	CrossProduct( up, forward, right );
	for ( k = 0 ; k < 3 ; k++ ) {
		re->axis[0][k] = cos( a ) * forward[k] + tall * up[k];
		re->axis[2][k] = cos( a ) * up[k] - tall * forward[k];
	}
	VectorCopy( right, re->axis[1] );
	VectorMA( re->origin, tall * SPIDER_SCALE * ( -12 + 26 * out ), up, re->origin );
	VectorMA( re->origin, tall * SPIDER_SCALE * 5, forward, re->origin );	// its belly isn't in the middle
	if ( a > 0.1f ) {
		VectorMA( re->origin, crandom() * side, right, re->origin );
		VectorMA( re->origin, crandom() * side, forward, re->origin );
	}
	return step;
}

void CG_Spider( centity_t *cent ) {
	entityState_t	*es;
	refEntity_t		re;
	vec3_t			up, forward, org;
	float			f, step;
	int				frame, n;

	es = &cent->currentState;
	if ( es->generic1 == SPIDER_GONE ) {
		return;
	}
	n = es->number;
	if ( turned[n].start != es->time || cg.time - turned[n].time > 200 || cg.time < turned[n].time ) {
		VectorCopy( es->angles2, turned[n].up );
		VectorCopy( es->origin2, turned[n].forward );
		if ( turned[n].start != es->time ) {
			turned[n].heaves = 0;
		}
	}
	f = ( cg.time - turned[n].time ) * 0.016f;
	if ( f > 1 ) {
		f = 1;
	}
	VectorSubtract( es->angles2, turned[n].up, up );
	VectorMA( turned[n].up, f, up, up );
	VectorSubtract( es->origin2, turned[n].forward, forward );
	VectorMA( turned[n].forward, f, forward, forward );
	if ( VectorNormalize( up ) < 0.05f ) {
		VectorCopy( es->angles2, up );
	}
	VectorMA( forward, -DotProduct( forward, up ), up, forward );
	if ( VectorNormalize( forward ) < 0.05f ) {
		VectorCopy( es->origin2, forward );
		VectorMA( forward, -DotProduct( forward, up ), up, forward );
		if ( VectorNormalize( forward ) < 0.05f ) {
			PerpendicularVector( forward, up );
		}
	}
	VectorCopy( up, turned[n].up );
	VectorCopy( forward, turned[n].forward );
	turned[n].start = es->time;
	turned[n].time = cg.time;

	memset( &re, 0, sizeof( re ) );
	re.hModel = spiderModel;
	VectorCopy( cent->lerpOrigin, re.origin );
	VectorMA( cent->lerpOrigin, 20, up, re.lightingOrigin );
	re.renderfx = RF_LIGHTING_ORIGIN | RF_MINLIGHT;
	VectorMA( re.origin, -SPIDER_FEET, up, re.origin );
	VectorCopy( re.origin, re.oldorigin );
	VectorCopy( forward, re.axis[0] );
	CrossProduct( up, forward, re.axis[1] );
	VectorCopy( up, re.axis[2] );

	step = cg.time * 0.001f * SPIDER_SPEED / SPIDER_STRIDE + n * 3;
	if ( es->generic1 == SPIDER_HATCHING ) {
		step = CG_SpiderOut( &re, up, forward, n, cg.time - es->time );
		VectorCopy( re.origin, re.oldorigin );
	}
	CG_SpiderScale( &re, SPIDER_SCALE );
	if ( es->generic1 == SPIDER_LEAPING ) {
		re.frame = re.oldframe = SPIDER_FRAMES;
	} else {
		frame = (int)step;
		re.oldframe = frame % SPIDER_FRAMES;
		re.frame = ( frame + 1 ) % SPIDER_FRAMES;
		re.backlerp = 1 - ( step - frame );
	}
	trap_R_AddRefEntityToScene( &re );

	// blinks like its lamp
	if ( ( cg.time / 100 ) & 1 ) {
		VectorMA( cent->lerpOrigin, 16, up, org );
		trap_R_AddLightToScene( org, es->generic1 == SPIDER_LEAPING ? 160 : 110, 1, 0.1f, 0.05f );
	}
}
