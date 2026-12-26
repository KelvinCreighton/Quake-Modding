// bg_ice.c -- minimods: where there is ice on the map, see bg_ice.h

#include "../qcommon/q_shared.h"
#include "bg_public.h"
#include "bg_ice.h"

iceSpot_t		bg_ice[ICE_SPOTS];
static int		iceIds;

void BG_IceClear( void ) {
	memset( bg_ice, 0, sizeof( bg_ice ) );
}

// 0 = melted
float BG_IceRadius( iceSpot_t *s, int time ) {
	float	f, r;
	int		left;

	left = s->hit + ICE_TIME - time;
	if ( !s->hit || left <= 0 ) {
		s->hit = 0;
		return 0;
	}
	r = s->to;
	if ( time < s->change + ICE_CREEP ) {
		f = 1 - (float)( time - s->change ) / ICE_CREEP;
		if ( f > 1 ) {
			f = 1;
		}
		r -= ( s->to - s->from ) * f * f;		// quick at first
	}
	if ( left < ICE_MELT ) {
		f = 1 - (float)left / ICE_MELT;
		r *= 1 - 0.7f * f * f;
	}
	return r;
}

// a pellet hit here (origin: from the origin of the entity). Returns the patch: a new
// one, or the one that was there and grows
int BG_IceHit( const vec3_t origin, const vec3_t normal, int entity, int time ) {
	iceSpot_t	*s;
	vec3_t		d;
	float		r, high;
	int			i, oldest;

	oldest = 0;
	for ( i = 0, s = bg_ice ; i < ICE_SPOTS ; i++, s++ ) {
		r = BG_IceRadius( s, time );
		if ( s->hit < bg_ice[oldest].hit ) {
			oldest = i;
		}
		if ( r <= 0 || s->entity != entity || DotProduct( s->normal, normal ) < 0.95f ) {
			continue;
		}
		VectorSubtract( origin, s->origin, d );
		high = DotProduct( d, normal );
		if ( high > 3 || high < -3 || VectorLength( d ) > ICE_SAME ) {
			continue;
		}
		s->from = r;
		s->change = s->hit = time;
		s->to += ICE_MORE;
		if ( s->to > ICE_MAX ) {
			s->to = ICE_MAX;
		}
		return i;
	}
	s = &bg_ice[oldest];
	s->hit = s->change = time;
	s->id = ++iceIds;
	s->entity = entity;
	s->from = ICE_FIRST;
	s->to = ICE_RADIUS;
	VectorCopy( origin, s->origin );
	VectorCopy( normal, s->normal );
	return oldest;
}

// would somebody with their feet here (from the origin of the entity) slip?
qboolean BG_IceUnder( const vec3_t feet, int entity, int time ) {
	iceSpot_t	*s;
	vec3_t		d;
	float		r, high;
	int			i;

	for ( i = 0, s = bg_ice ; i < ICE_SPOTS ; i++, s++ ) {
		if ( !s->hit || s->entity != entity || s->normal[2] < 0.7f ) {
			continue;
		}
		VectorSubtract( feet, s->origin, d );
		high = DotProduct( d, s->normal );
		if ( high > 20 || high < -20 ) {
			continue;
		}
		r = BG_IceRadius( s, time ) * ICE_SLIP;
		if ( DotProduct( d, d ) - high * high < r * r ) {
			return qtrue;
		}
	}
	return qfalse;
}
