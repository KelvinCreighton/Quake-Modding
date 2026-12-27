/*
broadside: where the ships are, and where it is wet. The same for the server and for the clients
(which predict their own moves with it).

The sea is one big block of water, that goes right through the ships. Inside a hull there's only
water below the flood line of that ship. (What you see: the sea has holes where the ships are,
and a piece of sea that fits in goes up and down inside each of them: "flood" in the map.)
*/
#include "../qcommon/q_shared.h"
#include "bg_public.h"

bgShip_t	bg_ships[3];
float		bg_sailing = 1;
int			bg_land;
int			bg_stormEnd;
int			bg_sails;

// y, half the width inside: RIB in maps/broadside.py
static const float	rib[8][2] = { { -1050, 192 }, { -840, 255 }, { -600, 270 }, { 570, 270 }, { 780, 237 }, { 930, 177 }, { 1035, 96 }, { 1080, 24 } };

float BG_ShipWidth( float y ) {
	int		i;

	if ( y <= rib[0][0] ) {
		return rib[0][1];
	}
	for ( i = 0 ; i < 7 ; i++ ) {
		if ( y < rib[i + 1][0] ) {
			return rib[i][1] + ( rib[i + 1][1] - rib[i][1] ) * ( y - rib[i][0] ) / ( rib[i + 1][0] - rib[i][0] );
		}
	}
	return rib[7][1];
}

/*
From the world to the numbers of a ship (maps/broadside.py: x = towards the other one, y = to the
bow, z = 0 at the sea when it's whole), and back
*/
void BG_ToShip( int ship, const vec3_t p, vec3_t out ) {
	out[0] = ship ? SHIP_GAP - p[0] : p[0] + SHIP_GAP;
	out[1] = p[1] - bg_ships[ship].org[1];
	out[2] = p[2] - bg_ships[ship].org[2];
}

void BG_FromShip( int ship, const vec3_t p, vec3_t out ) {
	out[0] = ship ? SHIP_GAP - p[0] : p[0] - SHIP_GAP;
	out[1] = p[1] + bg_ships[ship].org[1];
	out[2] = p[2] + bg_ships[ship].org[2];
}

// on the island, or over it?
qboolean BG_OnIsle( const vec3_t p ) {
	return bg_ships[2].state != SHIP_LOST && fabs( p[0] - bg_ships[2].org[0] ) < ISLE_WIDE && fabs( p[1] - ISLE_Y - bg_ships[2].org[1] ) < ISLE_LONG && p[2] > -60;
}

// Is a big wave rolling over the shore now? y = where its crest is, in the numbers of the place
qboolean BG_WaveAt( int time, float *y ) {
	int		left = bg_stormEnd - time, t;

	if ( !bg_stormEnd || left < 0 ) {
		return qfalse;
	}
	t = WAVE_EVERY - 1 - left % WAVE_EVERY;
	if ( t > WAVE_RUNS ) {
		return qfalse;
	}
	*y = WAVE_FROM - t * 0.001f * WAVE_SPEED;
	return qtrue;
}

/*
What the hut of the mire does now, and from where to where (so far from where it was made). It began that at start, and
needs msec for it. It goes by how long it is until the ship sails: nobody has to be told
*/
int BG_HutAt( int time, vec3_t from, vec3_t to, int *start, int *msec ) {
	static const float	site[3][2] = HUT_SITES;
	static const int	order[3] = { 0, 2, 1 };
	int		left = bg_sails - time, k, a, b, t, walk;
	float	dx, dy;

	VectorClear( from );
	VectorClear( to );
	*start = 0;
	*msec = 1;
	if ( !bg_sails || left < 0 ) {
		return HUT_SITS;
	}
	k = left / HUT_EVERY;						// (it left the last one when this began)
	a = order[( k + 1 ) % 3];
	b = order[k % 3];
	from[0] = site[a][0] - site[0][0];
	from[1] = site[a][1] - site[0][1];
	to[0] = site[b][0] - site[0][0];
	to[1] = site[b][1] - site[0][1];
	t = HUT_EVERY - 1 - left % HUT_EVERY;		// ms since then
	dx = to[0] - from[0];
	dy = to[1] - from[1];
	walk = sqrt( dx * dx + dy * dy ) * 1000 / HUT_SPEED;
	if ( t >= HUT_RISE_TIME + walk + HUT_SINK_TIME ) {
		VectorCopy( to, from );
		return HUT_SITS;
	}
	*start = time - t;
	if ( t < HUT_RISE_TIME ) {
		VectorCopy( from, to );
		to[2] = HUT_LIFT;
		*msec = HUT_RISE_TIME;
		return HUT_RISES;
	}
	*start += HUT_RISE_TIME;
	if ( t < HUT_RISE_TIME + walk ) {
		from[2] = to[2] = HUT_LIFT;
		*msec = walk;
		return HUT_WALKS;
	}
	*start += walk;
	VectorCopy( to, from );
	from[2] = HUT_LIFT;
	*msec = HUT_SINK_TIME;
	return HUT_SINKS;
}

// how high the water is so far behind the crest (tools/make_assets.py: wave_)
float BG_WaveHigh( float behind ) {
	if ( behind < -60 || behind > 420 ) {
		return 0;
	}
	if ( behind < 0 ) {
		return WAVE_HIGH * ( behind + 60 ) / 60;
	}
	behind = 1 - behind / 420;
	return WAVE_HIGH * behind * behind;
}

// which ship is this in, on or over? -1 = none. (more = how far outside still counts)
int BG_ShipAt( const vec3_t p, float more ) {
	vec3_t	v;

	int		ship = p[0] > 0;

	if ( bg_ships[ship].state == SHIP_LOST ) {
		return -1;
	}
	BG_ToShip( ship, p, v );
	if ( v[1] < SHIP_STERN - 40 - more || v[1] > SHIP_BOW + more || v[2] < SHIP_KEEL - more || fabs( v[0] ) > BG_ShipWidth( v[1] ) + SHIP_WALL + more ) {
		return -1;
	}
	return ship;
}

// the water in a hull isn't as high as the sea outside
int BG_ShipContents( const vec3_t p, int contents ) {
	vec3_t	v;
	int		ship;

	if ( !( contents & CONTENTS_WATER ) ) {
		return contents;
	}
	ship = p[0] > 0;
	if ( bg_ships[ship].state == SHIP_LOST ) {
		return contents;
	}
	BG_ToShip( ship, p, v );
	if ( v[1] < SHIP_STERN - 18 || v[1] > SHIP_BOW - 51 || v[2] < SHIP_GUN - 24 || v[2] > SHIP_MAIN || fabs( v[0] ) > BG_ShipWidth( v[1] ) + 12 ) {
		return contents;
	}
	return p[2] < bg_ships[ship].flood ? contents : contents & ~CONTENTS_WATER;
}

// ------------------------------------------------------------ the kraken's arms

static float ArmEase( float f ) {
	f = f < 0 ? 0 : f > 1 ? 1 : f;
	return f * f * ( 3 - 2 * f );
}

static void ArmMix( const vec3_t a, const vec3_t b, float f, vec3_t out ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		out[i] = a[i] + ( b[i] - a[i] ) * f;
	}
}

// where every piece of a tentacle is, from the water (0) to its end. held = whoever it has, or origin2
void BG_Tentacle( const entityState_t *es, const vec3_t org, const vec3_t held, int time, vec3_t *at ) {
	int		state = es->frame, age = time - es->time, i, k;
	float	side, t, f, up, wave = time * 0.0017f + es->number * 2.1f;
	vec3_t	root, a, b, c, reach, rest[2], hit[2];

	side = org[0] > ( es->generic1 & 1 ? SHIP_GAP : -SHIP_GAP ) ? 1 : -1;		// it bends to -side
	VectorCopy( org, root );
	root[2] -= 60;
	up = 1;
	if ( state == TENT_RISES ) {
		up = ArmEase( age / 1300.0f );
	} else if ( state == TENT_LEAVES ) {
		up = 1 - ArmEase( ( age - ( es->time2 ? 0 : 500 ) ) / 1600.0f );
	}
	// at rest: up along the hull, and the end sways over the deck
	VectorSet( rest[0], root[0] + side * 46, root[1] + sin( wave * 0.7f ) * 40, root[2] + 330 );
	VectorSet( rest[1], root[0] - side * 30 + sin( wave ) * 60, root[1] + cos( wave * 0.8f ) * 90, root[2] + SHIP_MAIN + 470 );
	VectorSet( reach, root[0] - side * ( 190 + 60 * sin( wave * 1.1f ) ), root[1] + sin( wave * 0.9f ) * 150, root[2] + SHIP_MAIN + 340 + 60 * cos( wave * 1.3f ) );
	// reaching out: flat over the deck
	ArmMix( root, es->origin2, 0.35f, hit[0] );
	hit[0][2] = root[2] + SHIP_MAIN + 330;
	ArmMix( root, es->origin2, 0.72f, hit[1] );
	hit[1][2] = es->origin2[2] + 110;
	f = 0;
	VectorCopy( es->origin2, c );
	switch ( state ) {
	case TENT_AIMS:			// high up over it
		f = ArmEase( age / 550.0f );
		hit[1][2] += 330;
		c[2] += 300 + 14 * sin( time * 0.02f );
		break;
	case TENT_HITS:
		f = 1;
		t = ArmEase( age / 130.0f );
		hit[1][2] += 330 * ( 1 - t );
		c[2] += 300 * ( 1 - t ) + 8;
		if ( age > 450 ) {
			f = 1 - ArmEase( ( age - 450 ) / 450.0f );
		}
		break;
	case TENT_HOLDS:
		f = 1;
		VectorCopy( held, c );
		c[2] -= 8;
		hit[1][2] = c[2] + 60;
		break;
	}
	ArmMix( rest[0], hit[0], f, a );
	ArmMix( rest[1], hit[1], f, b );
	ArmMix( reach, c, f, c );
	root[2] -= ( 1 - up ) * 700;
	a[2] -= ( 1 - up ) * 700;
	b[2] -= ( 1 - up ) * 760;
	c[2] -= ( 1 - up ) * 800;
	for ( i = 0 ; i <= TENT_PIECES ; i++ ) {
		t = i / (float)TENT_PIECES;
		for ( k = 0 ; k < 3 ; k++ ) {
			at[i][k] = root[k] * ( 1 - t ) * ( 1 - t ) * ( 1 - t ) + a[k] * 3 * t * ( 1 - t ) * ( 1 - t ) + b[k] * 3 * t * t * ( 1 - t ) + c[k] * t * t * t;
		}
		// it's never still
		at[i][1] += sin( wave * 2 + i * 0.6f ) * 9 * t;
	}
}
