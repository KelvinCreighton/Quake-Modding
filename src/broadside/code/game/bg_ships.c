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
