// zerog: which way is down. Used by the game and the cgame, so that everything is predicted.
//
// There are six ways to fall, GRAV_* (what they are called is in bg_public.h). Each has a frame:
// three axes, the last of them is "up". The rest of Quake 3 goes on thinking that up is +Z: all
// of PmoveSingle (and the view, and the players' animations) happens in the frame of the player,
// and only traces and results are turned into the world and back (PM_TraceTurned in bg_pmove.c).
// A player's viewangles are in their own frame too.
//
// What gravity is where: a list of zones, "info_gravity" in the map, sent to the clients in
// CS_GRAVITY. The first one with the point in it counts.

#include "../qcommon/q_shared.h"
#include "bg_public.h"

typedef struct {
	int		kind;			// GZ_*
	vec3_t	mins, maxs;		// where
	int		arg;			// GZ_FIXED: GRAV_*, GZ_WALLS: 1 << GRAV_* of the walls that pull, GZ_SHAFT: GRAV_*
	vec3_t	wmins, wmaxs;	// GZ_WALLS: the walls. GZ_HULL: the hull
	int		power;			// units per second^2
	int		flags;			// GZF_*
} gravZone_t;

static gravZone_t	zones[MAX_GRAV_ZONES];
static int			numZones;
static int			turnStart, turnEnd, turnTo;		// CS_GRAVTURN: the core goes one way

static gravZone_t	*hereZone;							// where the last BG_GravityAt was, NULL = the core that turns, or none

bg_well_t	bg_wells[MAX_WELLS];

void BG_ToWorld( int g, const vec3_t in, vec3_t out ) {
	vec3_t	v;

	VectorScale( bg_gravAxis[g][0], in[0], v );
	VectorMA( v, in[1], bg_gravAxis[g][1], v );
	VectorMA( v, in[2], bg_gravAxis[g][2], out );
}

void BG_ToLocal( int g, const vec3_t in, vec3_t out ) {
	vec3_t	v;

	v[0] = DotProduct( in, bg_gravAxis[g][0] );
	v[1] = DotProduct( in, bg_gravAxis[g][1] );
	v[2] = DotProduct( in, bg_gravAxis[g][2] );
	VectorCopy( v, out );
}

// a box round an origin
void BG_BoxToWorld( int g, const vec3_t mins, const vec3_t maxs, vec3_t outMins, vec3_t outMaxs ) {
	vec3_t	a, b;
	int		i;

	BG_ToWorld( g, mins, a );
	BG_ToWorld( g, maxs, b );
	for ( i = 0 ; i < 3 ; i++ ) {
		outMins[i] = a[i] < b[i] ? a[i] : b[i];
		outMaxs[i] = a[i] < b[i] ? b[i] : a[i];
	}
}

void BG_AxisToWorld( int g, vec3_t axis[3] ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		BG_ToWorld( g, axis[i], axis[i] );
	}
}

// AngleVectors for angles in a frame
void BG_AngleVectors( int g, const vec3_t angles, vec3_t forward, vec3_t right, vec3_t up ) {
	vec3_t	f, r, u;

	AngleVectors( angles, f, r, u );
	if ( forward ) {
		BG_ToWorld( g, f, forward );
	}
	if ( right ) {
		BG_ToWorld( g, r, right );
	}
	if ( up ) {
		BG_ToWorld( g, u, up );
	}
}

// add height
void BG_Rise( int g, vec3_t p, float height ) {
	VectorMA( p, height, bg_gravAxis[g][2], p );
}

int BG_Opposite( int g ) {
	return g ^ 1;
}

// ------------------------------------------------------------ zones

void BG_GravityParse( const char *text ) {
	char		*p, *token;
	gravZone_t	*z;
	int			i;
	float		v[16];

	numZones = 0;
	p = (char *)text;
	while ( numZones < MAX_GRAV_ZONES ) {
		for ( i = 0 ; i < 16 ; i++ ) {
			token = COM_Parse( &p );
			if ( !token[0] ) {
				return;
			}
			v[i] = atof( token );
		}
		z = &zones[numZones++];
		z->kind = v[0];
		VectorCopy( (&v[1]), z->mins );
		VectorCopy( (&v[4]), z->maxs );
		z->arg = v[7];
		VectorCopy( (&v[8]), z->wmins );
		VectorCopy( (&v[11]), z->wmaxs );
		z->power = v[14];
		z->flags = v[15];
	}
}

void BG_GravityTurnParse( const char *text ) {
	char	*p = (char *)text;

	turnStart = atoi( COM_Parse( &p ) );
	turnEnd = atoi( COM_Parse( &p ) );
	turnTo = atoi( COM_Parse( &p ) );
	if ( turnTo < 0 || turnTo >= GRAV_NUM ) {
		turnTo = 0;
	}
}

int BG_ShaftDown( int time ) {
	return ( time / SHAFT_TIME ) & 1;
}

// how far to the wall on that side
static float WallDistance( const gravZone_t *z, int g, const vec3_t p ) {
	return g == GRAV_DOWN ? p[2] - z->wmins[2] : g == GRAV_UP ? z->wmaxs[2] - p[2] : g == GRAV_EAST ? z->wmaxs[0] - p[0]
		: g == GRAV_WEST ? p[0] - z->wmins[0] : g == GRAV_NORTH ? z->wmaxs[1] - p[1] : p[1] - z->wmins[1];
}

// how far outside; it pulls back
static float HullDistance( const gravZone_t *z, int g, const vec3_t p ) {
	return g == GRAV_DOWN ? p[2] - z->wmaxs[2] : g == GRAV_UP ? z->wmins[2] - p[2] : g == GRAV_EAST ? z->wmins[0] - p[0]
		: g == GRAV_WEST ? p[0] - z->wmaxs[0] : g == GRAV_NORTH ? z->wmins[1] - p[1] : p[1] - z->wmaxs[1];
}

/*
current: the way it was until now. That's still down where there's no gravity, and it gets a bit
extra on the line between two walls so that nobody flickers there.
*/
void BG_GravityAt( const vec3_t p, int time, int current, gravity_t *out ) {
	gravZone_t	*z;
	int			i, g, best;
	float		d, bestDist;

	out->down = current;
	out->power = 0;
	out->flags = GZF_THRUST;
	out->kind = GZ_FLOAT;
	hereZone = NULL;
	for ( i = 0, z = zones ; i < numZones ; i++, z++ ) {
		if ( p[0] < z->mins[0] || p[0] > z->maxs[0] || p[1] < z->mins[1] || p[1] > z->maxs[1] || p[2] < z->mins[2] || p[2] > z->maxs[2] ) {
			continue;
		}
		out->kind = z->kind;
		out->flags = z->flags;
		out->power = z->power;
		if ( ( z->flags & GZF_TURNS ) && time >= turnStart && time < turnEnd ) {
			out->down = turnTo;
			out->power = DEFAULT_GRAVITY;
			out->flags &= ~GZF_THRUST;
			out->kind = GZ_FIXED;
			return;
		}
		hereZone = z;
		switch ( z->kind ) {
		case GZ_FIXED:
			out->down = z->arg;
			return;
		case GZ_SHAFT:
			out->down = BG_ShaftDown( time ) ? BG_Opposite( z->arg ) : z->arg;
			return;
		case GZ_FLOAT:
			out->power = 0;
			return;
		case GZ_WALLS:
			bestDist = 99999;
			for ( g = 0 ; g < GRAV_NUM ; g++ ) {
				if ( !( z->arg & ( 1 << g ) ) ) {
					continue;
				}
				d = WallDistance( z, g, p );
				if ( g == current ) {
					d -= WALL_KEEP;
				}
				if ( d < bestDist ) {
					bestDist = d;
					out->down = g;
				}
			}
			return;
		case GZ_HULL:
			bestDist = -99999;
			best = 0;
			for ( g = 0 ; g < GRAV_NUM ; g++ ) {
				d = HullDistance( z, g, p );
				if ( g == current ) {
					d += 2;
				}
				if ( d > bestDist ) {
					bestDist = d;
					best = g;
				}
			}
			out->down = best;
			if ( bestDist > z->arg ) {
				out->power = 0;
				out->flags |= GZF_SPACE | GZF_THRUST;
				out->kind = GZ_FLOAT;
				return;
			}
			return;
		}
	}
}

// ------------------------------------------------------------ upright
/*
Down is one of six, but what you see as up isn't: on the curve between two floors, and close to an edge
of the hull, it leans over from the one to the other along with where you are. So when down changes
there, nothing happens on your screen, and going back and forth over the line does nothing either.

A player's viewangles are in this frame (BG_Frame), for aiming, looking and drawing alike. PmoveSingle
keeps them right while they move (BG_FollowFrame). Only their box and their steps stay in the
frame of down itself.
*/
static void BG_Upright( const vec3_t p, int time, int down, vec3_t up ) {
	gravity_t	grav;
	vec3_t		sum;
	int			g;
	float		k, len;

	VectorCopy( bg_gravAxis[down][2], up );
	BG_GravityAt( p, time, down, &grav );
	if ( !hereZone || ( hereZone->kind != GZ_WALLS && hereZone->kind != GZ_HULL ) ) {
		return;
	}
	VectorClear( sum );
	for ( g = 0 ; g < GRAV_NUM ; g++ ) {
		if ( hereZone->kind == GZ_HULL ) {
			k = HullDistance( hereZone, g, p ) + HULL_LEAN;
		} else if ( hereZone->arg & ( 1 << g ) ) {
			k = CURVE_RADIUS - WallDistance( hereZone, g, p );
		} else {
			continue;
		}
		if ( k > 0 ) {
			VectorMA( sum, k, bg_gravAxis[g][2], sum );
		}
	}
	len = VectorLength( sum );
	if ( len < 40 ) {
		// right in the middle of the curve's circle: it has no say there
		VectorMA( sum, 40 - len, up, sum );
		len = VectorLength( sum );
	}
	// on your head (the flip gun): then the floor over there isn't yours
	if ( len < 1 || DotProduct( sum, up ) < len * 0.3f ) {
		return;
	}
	VectorScale( sum, 1 / len, up );
}

// turns v the way that takes the direction a to b
void BG_TurnAlong( const vec3_t a, const vec3_t b, vec3_t v ) {
	float	c = 1 + DotProduct( a, b ), d, e;

	if ( c < 0.01f ) {
		return;
	}
	d = DotProduct( v, a );
	e = ( d + DotProduct( v, b ) ) / c;
	VectorMA( v, -e, a, v );
	VectorMA( v, 2 * d - e, b, v );
}

void BG_Frame( const vec3_t p, int time, int down, vec3_t axis[3] ) {
	vec3_t	up;
	int		i;

	BG_Upright( p, time, down, up );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorCopy( bg_gravAxis[down][i], axis[i] );
		if ( !VectorCompare( up, bg_gravAxis[down][2] ) ) {
			BG_TurnAlong( bg_gravAxis[down][2], up, axis[i] );
		}
	}
}

void BG_PlayerFrame( const playerState_t *ps, vec3_t axis[3] ) {
	int		down = ps->stats[STAT_DOWN] % GRAV_NUM;

	if ( ps->pm_type == PM_NORMAL || ps->pm_type == PM_DEAD ) {
		BG_Frame( ps->origin, ps->commandTime, down, axis );
	} else {
		VectorCopy( bg_gravAxis[down][0], axis[0] );
		VectorCopy( bg_gravAxis[down][1], axis[1] );
		VectorCopy( bg_gravAxis[down][2], axis[2] );
	}
}

void BG_FrameToWorld( vec3_t axis[3], const vec3_t in, vec3_t out ) {
	vec3_t	v;

	VectorScale( axis[0], in[0], v );
	VectorMA( v, in[1], axis[1], v );
	VectorMA( v, in[2], axis[2], out );
}

void BG_FrameAxis( vec3_t axis[3], vec3_t v[3] ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		BG_FrameToWorld( axis, v[i], v[i] );
	}
}

void BG_FrameToLocal( vec3_t axis[3], const vec3_t in, vec3_t out ) {
	vec3_t	v;

	v[0] = DotProduct( in, axis[0] );
	v[1] = DotProduct( in, axis[1] );
	v[2] = DotProduct( in, axis[2] );
	VectorCopy( v, out );
}

// AngleVectors for angles in a frame
void BG_FrameVectors( vec3_t axis[3], const vec3_t angles, vec3_t forward, vec3_t right, vec3_t up ) {
	vec3_t	f, r, u;

	AngleVectors( angles, f, r, u );
	if ( forward ) {
		BG_FrameToWorld( axis, f, forward );
	}
	if ( right ) {
		BG_FrameToWorld( axis, r, right );
	}
	if ( up ) {
		BG_FrameToWorld( axis, u, up );
	}
}

/*
Their frame turned: what are their angles now? Two ways:
leaning over, on a curve: you go on walking the way you walked, so your heading follows the floor.
	Looking up or down is left to you: you keep looking where you looked, as far as that goes with that
	heading. So walking up a wall you look at the wall, your new floor, until you move the mouse up
all at once, falling into another zone: you keep looking at the same thing, and only roll. (The client
	smooths that, CG_GravView)
*/
#define TURN_PITCH	87.8f		// as far as PM_UpdateViewAngles lets you look up and down, almost

void BG_FollowFrame( vec3_t from[3], vec3_t to[3], vec3_t angles ) {
	vec3_t	look, head, v;
	float	k;

	if ( VectorCompare( from[0], to[0] ) && VectorCompare( from[2], to[2] ) ) {
		return;
	}
	BG_FrameVectors( from, angles, look, NULL, NULL );
	k = DotProduct( look, to[2] );
	if ( DotProduct( from[2], to[2] ) > 0.86f ) {
		VectorSet( v, 0, angles[YAW], 0 );
		BG_FrameVectors( from, v, head, NULL, NULL );
		BG_TurnAlong( from[2], to[2], head );
		angles[PITCH] = -atan2( k, DotProduct( look, head ) ) * 180 / M_PI;
	} else {
		VectorMA( look, -k, to[2], head );
		if ( VectorLength( head ) < 0.05f ) {
			BG_FrameVectors( from, angles, NULL, NULL, head );
			VectorScale( head, k < 0 ? 1 : -1, head );
		}
		k = k > 1 ? 1 : k < -1 ? -1 : k;
		angles[PITCH] = -atan2( k, sqrt( 1 - k * k ) ) * 180 / M_PI;
	}
	angles[YAW] = atan2( DotProduct( head, to[1] ), DotProduct( head, to[0] ) ) * 180 / M_PI;
	if ( angles[PITCH] > TURN_PITCH ) {
		angles[PITCH] = TURN_PITCH;
	} else if ( angles[PITCH] < -TURN_PITCH ) {
		angles[PITCH] = -TURN_PITCH;
	}
}

/*
How high the eyes are above the origin, in the frame of the player. ps->viewheight only says so
where down is -Z, and is 0 elsewhere: the server looks from that far up +Z to see what a player can
see, and on a ceiling that would be inside the ceiling.
*/
int BG_ViewHeight( const playerState_t *ps ) {
	if ( !ps->stats[STAT_DOWN] ) {
		return ps->viewheight;
	}
	return ps->pm_type == PM_DEAD || ps->stats[STAT_HEALTH] <= 0 ? DEAD_VIEWHEIGHT
		: ( ps->pm_flags & PMF_DUCKED ) ? CROUCH_VIEWHEIGHT : DEFAULT_VIEWHEIGHT;
}

// for things that aren't players: up is...
int BG_DownAt( const vec3_t p, int time ) {
	gravity_t	g;

	BG_GravityAt( p, time, GRAV_DOWN, &g );
	return g.down;
}

// ------------------------------------------------------------ things that fall

/*
trDuration of a TR_GRAVITY says how: ( GRAV_* + 1 ) * 10000 + power, 0 = as in Quake 3.
From here on it falls the way things fall where it is now.
*/
void BG_Fall( trajectory_t *tr, const vec3_t from, const vec3_t velocity, int time ) {
	gravity_t	g;

	BG_GravityAt( from, time, GRAV_DOWN, &g );
	tr->trType = TR_GRAVITY;
	tr->trTime = time;
	tr->trDuration = ( g.down + 1 ) * 10000 + g.power;
	VectorCopy( from, tr->trBase );
	VectorCopy( velocity, tr->trDelta );
}

// call it now and then with where it is. qtrue = it came into another zone, and turned
qboolean BG_FallTurn( trajectory_t *tr, const vec3_t at, int time ) {
	gravity_t	g;
	vec3_t		v;

	if ( tr->trType != TR_GRAVITY ) {
		return qfalse;
	}
	BG_GravityAt( at, time, tr->trDuration ? tr->trDuration / 10000 - 1 : GRAV_DOWN, &g );
	if ( tr->trDuration == ( g.down + 1 ) * 10000 + g.power ) {
		return qfalse;
	}
	BG_EvaluateTrajectoryDelta( tr, time, v );
	tr->trTime = time;
	tr->trDuration = ( g.down + 1 ) * 10000 + g.power;
	VectorCopy( at, tr->trBase );
	VectorCopy( v, tr->trDelta );
	return qtrue;
}

// how strong the wells pull at a place, units/s^2
qboolean BG_WellPull( const vec3_t p, int time, vec3_t pull ) {
	int			i;
	bg_well_t	*w;
	vec3_t		d;
	float		dist;
	qboolean	any = qfalse;

	VectorClear( pull );
	for ( i = 0, w = bg_wells ; i < MAX_WELLS ; i++, w++ ) {
		if ( !w->end || time < w->start || time >= w->end ) {
			continue;
		}
		VectorSubtract( w->origin, p, d );
		dist = VectorNormalize( d );
		if ( dist > WELL_RADIUS || dist < 1 ) {
			continue;
		}
		VectorMA( pull, dist < 40 ? WELL_PULL * dist / 40 : WELL_PULL * ( 1.25f - dist / WELL_RADIUS ), d, pull );
		any = qtrue;
	}
	return any;
}
