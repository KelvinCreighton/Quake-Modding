// cg_spider.c -- minimods (mm_spiders): draws the mechanical spiders of g_spider.c

#include "cg_local.h"

#define SPIDER_FRAMES	8		// of walking; the one after is the leap
#define SPIDER_STRIDE	( 4.0f * SPIDER_SCALE )		// units it moves per frame

static qhandle_t	spiderModel, legModel, mineModel;

// how each one is turned now; follows what the server says smoothly, so it
// doesn't flip over at a corner in one frame
static struct {
	int		start, time;
	vec3_t	up, forward;
} turned[MAX_GENTITIES];

void CG_SpiderRegister( void ) {
	spiderModel = trap_R_RegisterModel( "models/spider/spider.md3" );
	legModel = trap_R_RegisterModel( "models/spider/leg.md3" );
	mineModel = trap_R_RegisterModel( "models/ammo/grenade1.md3" );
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

void CG_Spider( centity_t *cent ) {
	entityState_t	*es;
	refEntity_t		re;
	vec3_t			up, forward, org;
	float			f, step, size;
	int				frame, n;

	es = &cent->currentState;
	if ( es->generic1 == SPIDER_GONE ) {
		return;
	}
	n = es->number;
	if ( turned[n].start != es->time || cg.time - turned[n].time > 200 || cg.time < turned[n].time ) {
		VectorCopy( es->angles2, turned[n].up );
		VectorCopy( es->origin2, turned[n].forward );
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
	VectorMA( cent->lerpOrigin, 10, up, re.lightingOrigin );
	re.renderfx = RF_LIGHTING_ORIGIN | RF_MINLIGHT;
	VectorMA( re.origin, -SPIDER_FEET, up, re.origin );
	VectorCopy( re.origin, re.oldorigin );
	VectorCopy( forward, re.axis[0] );
	CrossProduct( up, forward, re.axis[1] );
	VectorCopy( up, re.axis[2] );

	size = 1;
	step = cg.time * 0.001f * SPIDER_SPEED / SPIDER_STRIDE + n * 3;
	if ( es->generic1 == SPIDER_HATCHING ) {
		// the mine shivers and shrinks while the legs unfold out of it
		size = (float)( cg.time - es->time ) / SPIDER_UNFOLD_TIME;
		if ( size < 0.05f ) {
			size = 0.05f;
		} else if ( size > 1 ) {
			size = 1;
		}
		if ( size < 0.7f ) {
			refEntity_t	mine;

			memset( &mine, 0, sizeof( mine ) );
			mine.hModel = mineModel;
			VectorCopy( cent->lerpOrigin, mine.origin );
			mine.origin[0] += crandom() * 0.7f;
			mine.origin[1] += crandom() * 0.7f;
			VectorCopy( mine.origin, mine.oldorigin );
			AxisCopy( axisDefault, mine.axis );
			mine.renderfx = RF_NOSHADOW;
			CG_SpiderScale( &mine, 1 - size * 0.8f );
			trap_R_AddRefEntityToScene( &mine );
		}
		step *= 0.5f;
	}
	CG_SpiderScale( &re, SPIDER_SCALE * size );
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
		VectorMA( cent->lerpOrigin, 10, up, org );
		trap_R_AddLightToScene( org, es->generic1 == SPIDER_LEAPING ? 120 : 70, 1, 0.1f, 0.05f );
	}
}
