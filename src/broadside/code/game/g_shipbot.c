/*
broadside: how the bots get around.

Quake 3's own way (.aas) doesn't know floors that go up and down, and ropes even less. So the bots
get a net of places from the map (info_nodes, made by broadside.py), that goes with the ships.
Where to go, who to shoot at and where to aim is decided here too. They climb, swing across,
fire the ship's guns, follow a treasure map, fight the kraken, and leave a ship that sinks. (From zerog/code/game/g_gravbot.c)
*/
#include "g_local.h"
#include "../botlib/botlib.h"
#include "../botlib/be_aas.h"
#include "../botlib/be_ea.h"
#include "../botlib/be_ai_char.h"
#include "../botlib/be_ai_chat.h"
#include "../botlib/be_ai_gen.h"
#include "../botlib/be_ai_goal.h"
#include "../botlib/be_ai_move.h"
#include "../botlib/be_ai_weap.h"
#include "ai_main.h"
#include "ai_dmq3.h"
#include "chars.h"
#include "inv.h"

#define MAX_NODES		5000
#define MAX_NODE_LINKS	10
#define PATH_LENGTH		128
#define NODE_REACH		170

#define NODE_CLIMB		1		// "to" is on top
#define NODE_DROP		2		// step off, "to" is below
#define NODE_ROPE		3		// "to" is on the other ship
#define NODE_GUN		5		// (walk as well)
#define NODE_WATER		6		// in the sea, below a net

#define GOAL_PLACE		0
#define GOAL_GUN		-1
#define GOAL_TREASURE	-2

typedef struct {
	vec3_t	p;				// when the ship is where it belongs
	int		ship, kind, place;	// place: which of LANDS (ship 2)
	qboolean	alone, seen;	// no way leads there
	vec3_t	land;
	int		to;
	int		num;
	short	link[MAX_NODE_LINKS];
} node_t;

typedef struct {
	int			path[PATH_LENGTH], length, at;
	int			goalNode, goalEnt;		// an item, or GOAL_*
	int			nextPlan, giveUp;
	int			ride, rideUntil;		// on the way from this node (+ 1) to its "to"
	int			gunUntil, nextGun;		// at a ship's gun until then
	vec3_t		gunAim;
	int			enemy, enemySeen, enemyLost, nextJump, nextErr;
	int			strafeNode, strafeUntil, noStrafe;
	vec3_t		err, lastPos;
	int			stuckCheck, stuck;
	vec3_t		hangPos, outDir;		// hasn't moved from there since; then this way for a moment
	int			hangSince, outUntil;
	int			shots, ropes, climbs;		// for the tests
} shipBot_t;

static node_t		nodes[MAX_NODES];
static int			numNodes;
static shipBot_t	bots[MAX_CLIENTS];
static int			from[MAX_NODES], hops[MAX_NODES], queue[MAX_NODES];
static float		nearDist[MAX_NODES];
static qboolean		tried[MAX_NODES];
static int			pier[LANDS][2][2][2];	// where, ship, number: the place on the ship, and the one on the island

/*QUAKED info_nodes (.3 .3 1) (-8 -8 -8) (8 8 8)
"nodes"	places for the bots: x y z ship kind, and for kind 1, 2, 3 and 6 also the x y z where it takes you
*/
void SP_info_nodes( gentity_t *ent ) {
	char	*s;
	node_t	*n;
	int		i;

	G_SpawnString( "nodes", "", &s );
	while ( numNodes < MAX_NODES ) {
		n = &nodes[numNodes];
		n->p[0] = atof( COM_Parse( &s ) );
		if ( !s ) {
			break;
		}
		n->p[1] = atof( COM_Parse( &s ) );
		n->p[2] = atof( COM_Parse( &s ) );
		i = atoi( COM_Parse( &s ) );	// (2, 3 ... = the places where a ship puts in)
		n->ship = i < 0 ? 0 : i > 2 ? 2 : i;
		n->place = i > 2 ? i - 2 : 0;
		n->kind = atoi( COM_Parse( &s ) );
		if ( n->kind && n->kind != NODE_GUN ) {
			for ( i = 0 ; i < 3 ; i++ ) {
				n->land[i] = atof( COM_Parse( &s ) );
			}
		}
		n->num = 0;
		n->alone = n->seen = qfalse;
		n->to = -1;
		numNodes++;
	}
	G_FreeEntity( ent );
}

// ------------------------------------------------------------ the net

static qboolean Special( const node_t *n ) {
	return n->kind && n->kind != NODE_GUN;
}

static void NodePos( int i, vec3_t out ) {
	VectorAdd( nodes[i].p, bg_ships[nodes[i].ship].org, out );
}

static void LandPos( const node_t *n, vec3_t out ) {
	VectorAdd( n->land, bg_ships[n->to >= 0 ? nodes[n->to].ship : n->ship].org, out );
}

static qboolean Walkable( const node_t *a, const node_t *b, float wide ) {
	vec3_t		d, mins, maxs, p, end;
	trace_t		tr;
	int			i;

	VectorSubtract( b->p, a->p, d );
	if ( fabs( d[0] ) > NODE_REACH || fabs( d[1] ) > NODE_REACH || fabs( d[2] ) > 84 || VectorLength( d ) > NODE_REACH
		|| a->kind == NODE_WATER || b->kind == NODE_WATER ) {
		return qfalse;
	}
	// (not along something with their shoulder: they'd get caught there. Only where it's narrow)
	VectorSet( mins, -wide, -wide, -5 );
	VectorSet( maxs, wide, wide, 32 );
	trap_Trace( &tr, a->p, mins, maxs, b->p, ENTITYNUM_NONE, MASK_PLAYERSOLID );
	if ( tr.fraction < 1 || tr.startsolid ) {
		return qfalse;
	}
	for ( i = 1 ; i < 5 ; i++ ) {
		VectorMA( a->p, i / 5.0f, d, p );
		VectorCopy( p, end );
		end[2] -= 62;
		trap_Trace( &tr, p, NULL, NULL, end, ENTITYNUM_NONE, MASK_PLAYERSOLID );
		if ( tr.fraction == 1 ) {
			return qfalse;
		}
	}
	return qtrue;
}

// is it any use now?
static qboolean NodeOk( const node_t *n ) {
	if ( n->ship == 2 && n->place != bg_land ) {
		return qfalse;
	}
	return bg_ships[n->ship].state == SHIP_AFLOAT || bg_ships[n->ship].state == SHIP_GOING;
}

// nearest place. see = nothing in between
static int NearNode( const vec3_t p, float range, qboolean see, int kind ) {
	int		i, best = -1;
	float	d;
	vec3_t	v, at;
	trace_t	tr;

	for ( i = 0 ; i < numNodes ; i++ ) {
		if ( ( kind ? nodes[i].kind != kind : Special( &nodes[i] ) ) || nodes[i].alone || !NodeOk( &nodes[i] ) ) {
			continue;
		}
		NodePos( i, at );
		VectorSubtract( at, p, v );
		v[2] *= 1.6f;		// (the deck above isn't close)
		d = VectorLength( v );
		if ( d >= range ) {
			continue;
		}
		if ( see ) {
			trap_Trace( &tr, p, NULL, NULL, at, ENTITYNUM_NONE, CONTENTS_SOLID );
			if ( tr.fraction < 1 ) {
				continue;
			}
		}
		range = d;
		best = i;
	}
	return best;
}

static qboolean CanUse( const node_t *n, int client ) {
	if ( n->to < 0 || !NodeOk( &nodes[n->to] ) || !NodeOk( n ) ) {
		return qfalse;
	}
	return n->kind != NODE_ROPE || G_ShipRopeFree( n->p );
}

// over to the island, or back? (-1 = no)
static int Ashore( int node ) {
	int		ship, i;

	if ( bg_ships[2].state != SHIP_AFLOAT && bg_ships[2].state != SHIP_GOING ) {
		return -1;
	}
	ship = bg_ships[2].org[0] < 0;
	for ( i = 0 ; i < 2 ; i++ ) {
		if ( pier[bg_land][ship][i][0] < 0 || pier[bg_land][ship][i][1] < 0 ) {
			continue;
		}
		if ( pier[bg_land][ship][i][0] == node ) {
			return pier[bg_land][ship][i][1];
		}
		if ( pier[bg_land][ship][i][1] == node ) {
			return pier[bg_land][ship][i][0];
		}
	}
	return -1;
}

static void Flood( int start, int client ) {
	int		i, j, k, n;
	node_t	*a;

	for ( i = 0 ; i < numNodes ; i++ ) {
		hops[i] = -1;
	}
	queue[0] = start;
	hops[start] = 0;
	from[start] = -1;
	for ( i = 0, k = 1 ; i < k ; i++ ) {
		a = &nodes[queue[i]];
		n = a->num;
		for ( j = 0 ; j <= n ; j++ ) {
			int		to = j < n ? a->link[( j + start ) % n] : Special( a ) ? ( CanUse( a, client ) ? a->to : -1 ) : Ashore( queue[i] );

			if ( to >= 0 && hops[to] < 0 ) {
				hops[to] = hops[queue[i]] + 1;
				from[to] = queue[i];
				queue[k++] = to;
			}
		}
	}
}

// (the ships are where they belong now, and the gates of the brigs open)
void G_ShipBotInit( void ) {
	int			i, j, k, dropped = 0, links = 0, lonely = 0, lost = 0;
	node_t		*a;
	vec3_t		mins, maxs;
	trace_t		tr;

	memset( tried, 0, sizeof( tried ) );
	VectorSet( mins, -15, -15, -20 );
	VectorSet( maxs, 15, 15, 32 );
	for ( i = j = 0 ; i < numNodes ; i++ ) {
		trap_Trace( &tr, nodes[i].p, mins, maxs, nodes[i].p, ENTITYNUM_NONE, MASK_PLAYERSOLID );
		for ( k = 0 ; k < 16 && tr.startsolid && !nodes[i].kind ; k++ ) {
			// something stands there: next to it, then
			vec3_t	p, end;

			VectorCopy( nodes[i].p, p );
			p[0] += ( k < 8 ? 16 : 29 ) * cos( k * M_PI / 4 );
			p[1] += ( k < 8 ? 16 : 29 ) * sin( k * M_PI / 4 );
			trap_Trace( &tr, p, mins, maxs, p, ENTITYNUM_NONE, MASK_PLAYERSOLID );
			if ( !tr.startsolid ) {
				VectorCopy( p, end );
				end[2] -= 40;
				trap_Trace( &tr, p, NULL, NULL, end, ENTITYNUM_NONE, MASK_PLAYERSOLID );
				tr.startsolid = tr.fraction == 1;
				if ( !tr.startsolid ) {
					VectorCopy( p, nodes[i].p );
				}
			}
		}
		if ( tr.startsolid ) {
			if ( nodes[i].kind ) {
				G_Printf( "bots: place of kind %i in a wall: %i %i %i\n", nodes[i].kind, (int)nodes[i].p[0], (int)nodes[i].p[1], (int)nodes[i].p[2] );
			}
			if ( trap_Cvar_VariableIntegerValue( "bot_nodes" ) ) {
				G_Printf( "DROP %i %i %i %i\n", nodes[i].ship, (int)nodes[i].p[0], (int)nodes[i].p[1], (int)nodes[i].p[2] );
			}
			dropped++;
			continue;
		}
		nodes[j++] = nodes[i];
	}
	numNodes = j;
	for ( i = 0, a = nodes ; i < numNodes ; i++, a++ ) {
		if ( Special( a ) ) {
			a->to = NearNode( a->land, 160, qfalse, 0 );
			if ( a->to < 0 ) {
				G_Printf( "bots: nowhere to land from %i %i %i, kind %i\n", (int)a->p[0], (int)a->p[1], (int)a->p[2], a->kind );
			}
			continue;		// no way back
		}
		// the nearest ones, and the special ones always: they mustn't be left out. (Nearest first: then the
		// rest needn't be tried. That's what takes the time when a map begins)
		for ( j = k = 0 ; j < numNodes ; j++ ) {
			float	d;
			int		m;

			if ( j == i || fabs( nodes[j].p[0] - a->p[0] ) > NODE_REACH || fabs( nodes[j].p[1] - a->p[1] ) > NODE_REACH ) {
				continue;
			}
			d = Special( &nodes[j] ) ? 0 : Distance( a->p, nodes[j].p );
			if ( d > NODE_REACH ) {
				continue;
			}
			for ( m = k++ ; m > 0 && nearDist[m - 1] > d ; m-- ) {
				nearDist[m] = nearDist[m - 1];
				queue[m] = queue[m - 1];
			}
			nearDist[m] = d;
			queue[m] = j;
		}
		for ( j = 0 ; j < k && a->num < MAX_NODE_LINKS ; j++ ) {
			node_t	*b = &nodes[queue[j]];
			int		m;

			if ( tried[queue[j]] && b->num < MAX_NODE_LINKS ) {
				// from there it was tried already, and it's the same way
				for ( m = 0 ; m < b->num && b->link[m] != i ; m++ ) {
				}
				if ( m < b->num ) {
					links++;
					a->link[a->num++] = queue[j];
				}
				continue;
			}
			if ( Walkable( a, b, 20 ) || ( Distance( a->p, b->p ) <= 90 && Walkable( a, b, 15 ) ) ) {
				links++;
				a->link[a->num++] = queue[j];
			}
		}
		tried[i] = qtrue;
		if ( !a->num ) {
			lonely++;
		}
	}
	// (all of them count now, and each where it was made)
	for ( k = 0 ; k < LANDS ; k++ ) {
		bg_land = k;
		for ( i = 0 ; i < 4 ; i++ ) {
			vec3_t	at;
			int		*p = pier[k][i & 1][i >> 1];

			VectorSet( at, i & 1 ? 251 : -251, i & 2 ? 375 : -105, SHIP_MAIN + 24 );
			p[0] = NearNode( at, 60, qfalse, 0 );
			VectorSet( at, i & 1 ? 1195 : -1195, ISLE_Y + k * LAND_APART + ( i & 2 ? 375 : -105 ), 272 );
			p[1] = NearNode( at, 60, qfalse, 0 );
			if ( p[0] < 0 || p[1] < 0 ) {
				G_Printf( "bots: no pier %i at %i: %i %i\n", i, k, p[0], p[1] );
			}
		}
	}
	// can you get everywhere, from the main deck?
	{
		vec3_t	mid;

		VectorSet( mid, -SHIP_GAP, 60, SHIP_MAIN + 24 );
		i = NearNode( mid, 200, qfalse, 0 );
	}
	if ( i >= 0 ) {
		for ( k = 0 ; k < LANDS ; k++ ) {
			bg_land = k;
			Flood( i, 0 );
			for ( j = 0 ; j < numNodes ; j++ ) {
				if ( hops[j] >= 0 ) {
					nodes[j].seen = qtrue;
				}
			}
		}
		for ( j = k = 0 ; j < numNodes ; j++ ) {
			if ( nodes[j].seen ) {
				k++;
			} else if ( nodes[j].kind != NODE_WATER && ( nodes[j].alone = qtrue ) != qfalse && ( lost++ < 12 || trap_Cvar_VariableIntegerValue( "bot_nodes" ) ) ) {
				G_Printf( "bots: no way to %i %i %i (kind %i)\n", (int)nodes[j].p[0], (int)nodes[j].p[1], (int)nodes[j].p[2], nodes[j].kind );
			}
		}
		G_Printf( "bots: %i places, %i ways, %i in walls, %i alone, %i within reach, %i not\n", numNodes, links, dropped, lonely, k, lost );
	}
	bg_land = 0;
	for ( j = 0 ; j < numNodes ; j++ ) {
		nodes[j].p[1] -= nodes[j].place * LAND_APART;		// (as if they were all made where the island is)
	}
}

// ------------------------------------------------------------ where to

static float Worth( gentity_t *self, gentity_t *it ) {
	gclient_t	*cl = self->client;
	gitem_t		*item = it->item;
	int			w, i;

	if ( !item || !it->inuse || it->s.eType != ET_ITEM || ( it->r.svFlags & SVF_NOCLIENT ) || !it->r.contents ) {
		return 0;
	}
	if ( !BG_CanItemBeGrabbed( g_gametype.integer, &it->s, &cl->ps ) ) {
		return 0;
	}
	w = item->giTag;
	switch ( item->giType ) {
	case IT_WEAPON:
		if ( ( cl->ps.stats[STAT_WEAPONS] & ( 1 << G_GunSlot( w ) ) ) && G_GunIn( self, G_GunSlot( w ) ) == w ) {
			w = G_GunSlot( w );
			return cl->ps.ammo[w] >= 0 && cl->ps.ammo[w] < 5 ? 35 : 4;
		}
		i = G_OtherBigGun( self, w );
		if ( i && cl->ps.ammo[i] > 2 ) {
			return 0;		// (only one of them)
		}
		return ( w == WP_MAP ? 150 : G_BigGun( w ) ? 140 : w == WP_ROCKET_LAUNCHER || w == WP_RAILGUN ? 95 : 80 )
			* ( cl->ps.stats[STAT_WEAPONS] >> WP_SHOTGUN ? 1 : 2.5f );
	case IT_AMMO:
		if ( G_GunSlot( w ) == WP_DOLL ) {
			return ( cl->ps.stats[STAT_WEAPONS] & ( 1 << WP_DOLL ) ) && G_GunIn( self, WP_DOLL ) == w && cl->ps.ammo[WP_DOLL] < 12 ? 32 : 0;
		}
		return ( cl->ps.stats[STAT_WEAPONS] & ( 1 << w ) ) && cl->ps.ammo[w] < 12 ? 32 : 2;
	case IT_HEALTH:
		return item->quantity == 100 ? 150 : ( 110 - self->health ) * ( item->quantity > 25 ? 1.5f : 1 );
	case IT_ARMOR:
		return item->quantity > 60 ? 100 : item->quantity > 20 ? 70 : 11;
	case IT_POWERUP:
		return 260;
	default:
		return 20;
	}
}

static void PathTo( shipBot_t *b, int node ) {
	int		n;

	b->length = 0;
	b->at = 0;
	if ( node < 0 || hops[node] < 0 ) {
		return;
	}
	for ( n = node ; n >= 0 ; n = from[n] ) {
		if ( hops[n] < PATH_LENGTH ) {
			b->path[hops[n]] = n;
			if ( hops[n] + 1 > b->length ) {
				b->length = hops[n] + 1;
			}
		}
	}
	b->goalNode = node;
	// (if we're past the first one already, don't go back to it)
	b->at = b->length > 1 && !Special( &nodes[b->path[0]] ) ? 1 : 0;
}

static void Plan( gentity_t *self, shipBot_t *b, gentity_t *enemy ) {
	int			i, n, start, best = -1, bestEnt = GOAL_PLACE;
	float		w, bestWorth = 0;
	gentity_t	*it;
	gclient_t	*cl = self->client;
	qboolean	sea = self->waterlevel > 1 && BG_ShipAt( cl->ps.origin, 0 ) < 0;
	vec3_t		at;

	b->nextPlan = level.time + 2500 + rand() % 1500;
	b->length = 0;
	if ( sea ) {
		start = NearNode( cl->ps.origin, 9000, qfalse, NODE_WATER );
	} else {
		start = NearNode( cl->ps.origin, 260, qtrue, 0 );
		if ( start < 0 ) {
			start = NearNode( cl->ps.origin, 500, qfalse, 0 );
		}
	}
	if ( start < 0 ) {
		return;
	}
	Flood( start, self->s.number );
	for ( i = MAX_CLIENTS, it = g_entities + i ; i < level.num_entities ; i++, it++ ) {
		w = Worth( self, it );
		if ( w <= 0 ) {
			continue;
		}
		n = NearNode( it->r.currentOrigin, 170, qfalse, 0 );
		if ( n < 0 || hops[n] < 0 || bg_ships[nodes[n].ship].state != SHIP_AFLOAT ) {
			continue;
		}
		if ( it->r.currentOrigin[2] < bg_ships[nodes[n].ship].flood ) {
			w *= 0.2f;		// all wet
		}
		w *= ( 0.6f + 0.8f * random() ) / ( hops[n] + 4 );
		if ( w > bestWorth ) {
			bestWorth = w;
			best = n;
			bestEnt = i;
		}
	}
	// where the treasure is
	if ( ( cl->ps.stats[STAT_WEAPONS] & ( 1 << WP_MAP ) ) && G_TreasureSpot( self, at ) ) {
		at[2] += 24;
		n = NearNode( at, 220, qfalse, 0 );
		if ( n >= 0 && hops[n] >= 0 ) {
			w = 420.0f / ( hops[n] + 4 );
			if ( w > bestWorth ) {
				bestWorth = w;
				best = n;
				bestEnt = GOAL_TREASURE;
			}
		}
	}
	// the undead: to where they are
	if ( G_BoarderNear( cl->ps.origin, 3000, qfalse, self->s.number, at ) ) {
		n = NearNode( at, 260, qfalse, 0 );
		if ( n >= 0 && hops[n] >= 0 && 150.0f / ( hops[n] + 4 ) > bestWorth ) {
			bestWorth = 150.0f / ( hops[n] + 4 );
			best = n;
			bestEnt = GOAL_PLACE;
			b->nextPlan = level.time + 2000;
		}
	}
	// the kraken: up on deck, near a tentacle
	if ( G_KrakenNear( cl->ps.origin, 3000, at ) ) {
		at[0] += ( at[0] > ( at[0] > 0 ? SHIP_GAP : -SHIP_GAP ) ) ? -170 : 170;
		at[2] -= 96;
		n = NearNode( at, 260, qfalse, 0 );
		if ( n >= 0 && hops[n] >= 0 && 150.0f / ( hops[n] + 4 ) > bestWorth ) {
			bestWorth = 150.0f / ( hops[n] + 4 );
			best = n;
			bestEnt = GOAL_PLACE;
			b->nextPlan = level.time + 2000;
		}
	}
	// one of the ship's guns?
	if ( level.time > b->nextGun && ( cl->ps.stats[STAT_WEAPONS] >> WP_SHOTGUN ) && level.numPlayingClients > 1 ) {
		for ( i = 0 ; i < numNodes ; i++ ) {
			if ( nodes[i].kind != NODE_GUN || hops[i] < 0 || bg_ships[nodes[i].ship].state != SHIP_AFLOAT || bg_ships[!nodes[i].ship].state != SHIP_AFLOAT ) {
				continue;
			}
			NodePos( i, at );
			if ( at[2] < bg_ships[nodes[i].ship].flood || G_ShipGunTaken( at )
				|| ( g_gametype.integer >= GT_TEAM && nodes[i].ship != ( cl->sess.sessionTeam == TEAM_BLUE ) ) ) {
				continue;
			}
			w = 90 * ( 0.4f + 0.9f * random() ) / ( hops[i] + 4 );
			if ( w > bestWorth ) {
				bestWorth = w;
				best = i;
				bestEnt = GOAL_GUN;
			}
		}
	}
	// somebody to go after?
	if ( enemy && ( cl->ps.stats[STAT_WEAPONS] >> WP_SHOTGUN ) && ( bestWorth < 6 || self->health > 70 ) ) {
		n = NearNode( enemy->client->ps.origin, 400, qfalse, 0 );
		if ( n >= 0 && hops[n] >= 0 && bestWorth < 12 && bg_ships[nodes[n].ship].state == SHIP_AFLOAT ) {
			best = n;
			bestEnt = GOAL_PLACE;
			b->nextPlan = level.time + 1200;
		}
	}
	for ( i = 0 ; i < 30 && best < 0 ; i++ ) {
		n = rand() % numNodes;
		if ( !Special( &nodes[n] ) && hops[n] >= 0 && bg_ships[nodes[n].ship].state == SHIP_AFLOAT ) {
			best = n;
		}
	}
	b->goalEnt = bestEnt;
	b->giveUp = level.time + 25000;
	PathTo( b, best );
}

// ------------------------------------------------------------ fighting

// ------------------------------------------------------------ for the undead crew (g_boarders.c)

static int			boardFrom[MAX_NODES], boardShip;

// from every place on a ship the next step to the nearest of these players
void G_BoardField( int ship, const int *prey, int num ) {
	int		i, j, k, n, to, l;

	boardShip = ship;
	for ( i = 0 ; i < numNodes ; i++ ) {
		boardFrom[i] = -1;
	}
	for ( i = k = 0 ; i < num ; i++ ) {
		n = NearNode( g_entities[prey[i]].client->ps.origin, 200, qtrue, 0 );
		if ( n >= 0 && nodes[n].ship == ship && boardFrom[n] < 0 ) {
			boardFrom[n] = n;
			queue[k++] = n;
		}
	}
	for ( i = 0 ; i < k ; i++ ) {
		n = queue[i];
		for ( j = 0 ; j < nodes[n].num ; j++ ) {
			to = nodes[n].link[j];
			if ( boardFrom[to] < 0 && !Special( &nodes[to] ) ) {
				boardFrom[to] = n;
				queue[k++] = to;
			}
		}
		// hatches and nets that take you here, and the places next to those
		for ( j = 0 ; j < numNodes ; j++ ) {
			if ( nodes[j].to != n || boardFrom[j] >= 0 || nodes[j].ship != ship || ( nodes[j].kind != NODE_DROP && nodes[j].kind != NODE_CLIMB ) ) {
				continue;
			}
			boardFrom[j] = n;
			for ( to = 0 ; to < numNodes ; to++ ) {
				for ( l = 0 ; l < nodes[to].num && nodes[to].link[l] != j ; l++ ) {
				}
				if ( l < nodes[to].num && boardFrom[to] < 0 ) {
					boardFrom[to] = j;
					queue[k++] = to;
				}
			}
		}
	}
	if ( trap_Cvar_VariableIntegerValue( "bot_nodes" ) ) {
		G_Printf( "FIELD ship %i players %i places %i\n", ship, num, k );
	}
}

// 0 = there's no way, 1 = walk to out, 2 = at a hatch or a net: from out over to land
int G_BoardWay( const vec3_t at, vec3_t out, vec3_t land ) {
	int		n = NearNode( at, 200, qtrue, 0 );
	vec3_t	d;

	if ( n < 0 || nodes[n].ship != boardShip || boardFrom[n] < 0 ) {
		return 0;
	}
	n = boardFrom[n];
	NodePos( n, out );
	if ( Special( &nodes[n] ) ) {
		VectorSubtract( out, at, d );
		if ( d[0] * d[0] + d[1] * d[1] < 30 * 30 && fabs( d[2] ) < 60 ) {
			NodePos( nodes[n].to, land );
			return 2;
		}
	}
	return 1;
}

// a place at the rail where they can climb on board, and the one in the sea below it. Without the ship's own place
// anywhere on the open decks of a ship, for a treasure map
qboolean G_ShipTopPlace( int ship, vec3_t out ) {
	int		i;
	node_t	*n;
	vec3_t	mins, maxs, from, to;
	trace_t	tr;

	VectorSet( mins, -12, -12, -4 );
	VectorSet( maxs, 12, 12, 12 );
	for ( i = 0 ; i < 200 && numNodes ; i++ ) {
		n = &nodes[( rand() * 7 + rand() ) % numNodes];
		if ( n->ship != ship || Special( n ) || !n->num || n->p[2] < SHIP_MAIN || n->p[2] > SHIP_QUARTER + 40 ) {
			continue;
		}
		VectorAdd( n->p, bg_ships[ship].org, from );
		from[0] += crandom() * 100;
		from[1] += crandom() * 100;
		// no deck above it...
		VectorCopy( from, to );
		to[2] += 200;
		trap_Trace( &tr, from, mins, maxs, to, ENTITYNUM_NONE, MASK_PLAYERSOLID );
		if ( tr.startsolid || tr.fraction < 1 ) {
			continue;
		}
		// ... and a floor below it that isn't slanted or a stair
		to[2] = from[2] - 60;
		trap_Trace( &tr, from, mins, maxs, to, ENTITYNUM_NONE, MASK_PLAYERSOLID );
		if ( tr.fraction == 1 || tr.plane.normal[2] < 0.9f || tr.endpos[2] < bg_ships[ship].flood + 4
			|| from[2] - tr.endpos[2] < 14 ) {		// (on the deck, not on a rail)
			continue;
		}
		VectorCopy( tr.endpos, out );
		return qtrue;
	}
	return qfalse;
}

qboolean G_BoardLanding( int ship, vec3_t in, vec3_t out ) {
	int		i;
	node_t	*n;
	vec3_t	v;
	float	w;

	for ( i = 0 ; i < 400 && numNodes ; i++ ) {
		n = &nodes[( rand() * 7 + rand() ) % numNodes];
		if ( n->ship != ship || Special( n ) || !n->num ) {
			continue;
		}
		VectorCopy( n->p, v );
		v[0] = ship ? SHIP_GAP - v[0] : v[0] + SHIP_GAP;
		w = BG_ShipWidth( v[1] );
		if ( v[1] < -900 || v[1] > 900 || v[2] < SHIP_MAIN + 10 || v[2] > SHIP_QUARTER + 50 || fabs( v[0] ) < w - 95 ) {
			continue;
		}
		VectorCopy( n->p, in );
		VectorCopy( n->p, out );
		w = ( n->p[0] > ( ship ? SHIP_GAP : -SHIP_GAP ) ? 1 : -1 ) * ( w + SHIP_WALL + 24 );
		out[0] = ( ship ? SHIP_GAP : -SHIP_GAP ) + w;
		return qtrue;
	}
	return qfalse;
}

static gentity_t *FindEnemy( gentity_t *self, shipBot_t *b ) {
	int			i;
	gentity_t	*e, *best = NULL;
	vec3_t		eye, d, view;
	trace_t		tr;
	float		dist, bestDist = 99999;
	gclient_t	*cl = self->client;

	VectorCopy( cl->ps.origin, eye );
	eye[2] += cl->ps.viewheight;
	AngleVectors( cl->ps.viewangles, view, NULL, NULL );
	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( e == self || !e->inuse || !e->client || e->client->pers.connected != CON_CONNECTED || e->health <= 0
			|| e->client->sess.sessionTeam == TEAM_SPECTATOR || OnSameTeam( self, e ) || ( e->flags & FL_NOTARGET )
			|| ( e->client->ps.powerups[PW_INVIS] && rand() % 8 ) ) {
			continue;
		}
		VectorSubtract( e->client->ps.origin, eye, d );
		dist = VectorNormalize( d );
		// somebody in sight is somebody ahead, or close, or who just hurt us
		if ( b->enemy != i + 1 && dist > 260 && DotProduct( d, view ) < 0.35f
			&& !( cl->lasthurt_client == i && level.time - self->pain_debounce_time < 1500 ) ) {
			continue;
		}
		if ( b->enemy == i + 1 ) {
			dist *= 0.6f;		// stay with them
		}
		if ( dist >= bestDist ) {
			continue;
		}
		trap_Trace( &tr, eye, NULL, NULL, e->client->ps.origin, self->s.number, MASK_SHOT );
		if ( tr.fraction < 1 && tr.entityNum != i ) {
			continue;
		}
		best = e;
		bestDist = dist;
	}
	if ( best ) {
		if ( b->enemy != best->s.number + 1 ) {
			b->enemySeen = level.time;
		}
		b->enemy = best->s.number + 1;
		b->enemyLost = level.time;
	} else if ( b->enemy && level.time - b->enemyLost > 2500 ) {
		b->enemy = 0;
	}
	return best;
}

static float ShotSpeed( int weapon ) {
	switch ( weapon ) {
	case WP_ROCKET_LAUNCHER:	return CANNON_SPEED;
	case WP_BFG:				return 2000;
	case WP_HARPOON:			return HARPOON_SPEED;
	case WP_KEG:				return KEG_SPEED;
	case WP_CONCH:				return CONCH_SPEED;
	case WP_GEODE:				return GEODE_SPEED;
	case WP_PLANK:				return PLANK_SPEED;
	case WP_DOLL:				return DOLL_PIN_SPEED;
	default:					return 0;
	}
}

static void AimAt( bot_state_t *bs, const vec3_t eye, const vec3_t at ) {
	vec3_t	d;

	VectorSubtract( at, eye, d );
	vectoangles( d, bs->ideal_viewangles );
	bs->ideal_viewangles[2] = 0;
}

/*
Which gun? Quake's own files about that don't know ours, and like the machine gun too much. Each gun
is worth something at each distance; now and then the taste changes, so that all of them get used.
*/
static int BestGun( bot_state_t *bs, float dist ) {
	static const struct {
		int		gun, near, far, worth;
	} guns[] = {
		{ WP_GAUNTLET, 0, 95, 12 },
		{ WP_MACHINEGUN, 0, 4000, 20 },
		{ WP_ROCKET_LAUNCHER, 230, 1000, 80 },
		{ WP_RAILGUN, 250, 8000, 82 },
		{ WP_BLUNDER, 0, 380, 80 },
		{ WP_HARPOON, 180, 1700, 66 },
		{ WP_KEG, 220, 560, 45 },
		{ WP_BFG, 190, 4000, 100 },
		{ WP_TRIDENT, 0, TRIDENT_RANGE - 100, 100 },
		{ WP_CONCH, 0, 1300, 100 },
		{ WP_GEODE, 190, 1100, 100 },
		{ WP_PLANK, 90, 1500, 100 },
		{ WP_WHIP, 0, WHIP_REACH - 20, 115 },
		{ WP_DOLL, 0, 1500, 104 } };
	int		i, w, worth, best = WP_MACHINEGUN, bestWorth = 0;

	for ( i = 0 ; i < ARRAY_LEN( guns ) ; i++ ) {
		w = guns[i].gun;
		if ( !( bs->cur_ps.stats[STAT_WEAPONS] & ( 1 << w ) ) || dist > ( w == WP_WHIP && bs->cur_ps.generic1 && bs->cur_ps.weapon == w ? 900 : guns[i].far ) || dist < guns[i].near
			|| ( w != WP_GAUNTLET && !bs->cur_ps.ammo[w] && !( w == WP_DOLL && BG_HasDoll( &bs->cur_ps ) ) ) ) {
			continue;
		}
		worth = guns[i].worth;
		if ( worth > 20 ) {
			worth += ( ( level.time / 5000 + bs->client * 3 ) * 7 + w * 11 ) % 30;
		}
		if ( w == WP_WHIP && bs->cur_ps.generic1 && bs->cur_ps.weapon == w ) {
			worth += 40;	// (something to throw)
		}
		if ( w == WP_DOLL && BG_HasDoll( &bs->cur_ps ) ) {
			worth += 200;	// (not while it's in your hand)
		} else if ( w == WP_DOLL && ( bs->cur_ps.stats[STAT_HELD] & HELD_MIRROR ) ) {
			worth = level.time / 1500 % 7 == bs->client % 7 ? 200 : 1;		// (a copy now and then, and on with another gun)
		}
		if ( w == bs->cur_ps.weapon ) {
			worth += 8;		// (changing takes time)
		}
		if ( worth > bestWorth ) {
			bestWorth = worth;
			best = w;
		}
	}
	return best;
}

static void Fight( bot_state_t *bs, gentity_t *self, shipBot_t *b, gentity_t *enemy, const vec3_t eye, float skill ) {
	vec3_t		at, d, view;
	float		dist, speed, wide;
	int			i, weapon;
	trace_t		tr;

	bs->enemy = enemy->s.number;
	BotUpdateBattleInventory( bs, bs->enemy );
	VectorSubtract( enemy->client->ps.origin, eye, d );
	dist = VectorLength( d );
	bs->weaponnum = BestGun( bs, dist );
	if ( bs->cur_ps.stats[STAT_LINE] ) {
		bs->weaponnum = WP_HARPOON;		// not while it's in somebody
	}
	trap_EA_SelectWeapon( bs->client, bs->weaponnum );
	weapon = bs->cur_ps.weapon;
	speed = ShotSpeed( weapon );
	VectorCopy( enemy->client->ps.origin, at );
	if ( G_MirrorFools( self->s.number, enemy->s.number, eye, at ) ) {
		speed = 0;		// (that's not them)
	}
	if ( speed ) {
		VectorMA( at, dist / speed * ( 0.3f + 0.7f * skill ), enemy->client->ps.velocity, at );
		if ( weapon == WP_ROCKET_LAUNCHER && enemy->client->ps.groundEntityNum != ENTITYNUM_NONE && skill > 0.4f ) {
			at[2] -= 18;
		}
		if ( weapon == WP_ROCKET_LAUNCHER ) {
			at[2] += 0.5f * CANNON_GRAVITY * ( dist / speed ) * ( dist / speed );
		}
		if ( weapon == WP_GEODE ) {
			at[2] += 0.5f * GEODE_GRAVITY * ( dist / speed ) * ( dist / speed ) - 50 * dist / speed;
		}
		if ( weapon == WP_PLANK ) {
			at[2] += 0.5f * PLANK_GRAVITY * ( dist / speed ) * ( dist / speed );
		}
		if ( weapon == WP_KEG ) {
			at[2] += 0.5f * 280 * ( dist / speed ) * ( dist / speed );
		}
	} else {
		at[2] += 8;
	}
	// nobody is perfect
	if ( level.time >= b->nextErr ) {
		b->nextErr = level.time + 250 + rand() % 350;
		wide = ( 1.15f - skill ) * ( 26 + dist * 0.09f );
		for ( i = 0 ; i < 3 ; i++ ) {
			b->err[i] = crandom() * wide;
		}
	}
	VectorAdd( at, b->err, at );
	AimAt( bs, eye, at );

	if ( level.time - b->enemySeen < 150 + 650 * ( 1 - skill ) || self->client->ps.weaponstate == WEAPON_RAISING || self->client->ps.stats[STAT_LINE] ) {
		return;
	}
	if ( ( weapon == WP_ROCKET_LAUNCHER && dist < 210 ) || ( weapon == WP_KEG && dist < 130 ) || ( weapon == WP_GEODE && dist < 150 ) ) {
		return;
	}
	if ( ( weapon == WP_GAUNTLET && dist > 110 ) || ( weapon == WP_WHIP && dist > WHIP_REACH && !bs->cur_ps.generic1 ) || weapon == WP_MAP ) {
		return;
	}
	VectorSubtract( at, eye, d );
	VectorNormalize( d );
	AngleVectors( self->client->ps.viewangles, view, NULL, NULL );
	if ( DotProduct( d, view ) < ( weapon == WP_RAILGUN || weapon == WP_HARPOON ? 0.996f : 0.975f ) ) {
		return;
	}
	VectorMA( eye, 8192, view, at );
	trap_Trace( &tr, eye, NULL, NULL, at, self->s.number, MASK_SHOT );
	if ( speed && tr.fraction * 8192 < 100 ) {
		return;		// not into the wall in front of us
	}
	trap_EA_Attack( bs->client );
}

// for the tests ("ships")
char *G_ShipBotSays( int client ) {
	shipBot_t	*b = &bots[client];

	return va( "BOT enemy %i goal %i to %i step %i/%i ride %i shots %i ropes %i climbs %i", b->enemy - 1, b->goalEnt, b->goalNode, b->at, b->length,
		b->ride ? nodes[b->ride - 1].kind : 0, b->shots, b->ropes, b->climbs );
}

// ------------------------------------------------------------ on the way

// so close to the edge that a jump ends in the sea?
static qboolean AtRail( const vec3_t at ) {
	int		ship = BG_ShipAt( at, 0 );
	vec3_t	v;

	if ( ship < 0 ) {
		return qtrue;
	}
	BG_ToShip( ship, at, v );
	return v[2] > SHIP_MAIN && fabs( v[0] ) > BG_ShipWidth( v[1] ) - 80;
}

// on a ledge on the outside of a hull? out = the way off it
static qboolean Outside( const vec3_t at, vec3_t out ) {
	int		ship = BG_ShipAt( at, 40 );
	vec3_t	v;

	if ( ship < 0 ) {
		return qfalse;
	}
	BG_ToShip( ship, at, v );
	if ( v[2] > SHIP_MAIN || v[1] > 1050 || v[1] < -1050 || fabs( v[0] ) < BG_ShipWidth( v[1] ) + 30 ) {
		return qfalse;
	}
	VectorSet( out, at[0] > ( ship ? SHIP_GAP : -SHIP_GAP ) ? 1 : -1, 0, 0 );
	return qtrue;
}

// up a net, off an edge, along a rope: qfalse = not any more
static qboolean Ride( bot_state_t *bs, gentity_t *self, shipBot_t *b, gentity_t *enemy ) {
	gclient_t	*cl = self->client;
	node_t		*n;
	vec3_t		land, d;
	float		up, dist;

	if ( cl->ps.stats[STAT_ROPE] > 0 ) {
		// on a rope, whether it was meant or not
		VectorSet( d, cl->ropeSide, 0, 0 );
		trap_EA_Move( bs->client, d, 400 );
		if ( !enemy ) {
			vectoangles( d, bs->ideal_viewangles );
		}
		b->length = 0;
		b->ride = 0;
		return qtrue;
	}
	if ( !b->ride ) {
		return qfalse;
	}
	n = &nodes[b->ride - 1];
	LandPos( n, land );
	VectorSubtract( land, cl->ps.origin, d );
	up = d[2];
	d[2] = 0;
	dist = VectorNormalize( d );
	if ( level.time > b->rideUntil || !NodeOk( n ) || ( n->kind == NODE_CLIMB && cl->ps.origin[2] < bg_ships[n->ship].org[2] + n->p[2] - 70 ) || ( dist < 50 && up < 30 && up > -60 && cl->ps.groundEntityNum != ENTITYNUM_NONE ) ) {
		b->ride = 0;
		b->length = 0;
		return qfalse;
	}
	switch ( n->kind ) {
	case NODE_CLIMB:
	case NODE_WATER:
		if ( n->kind == NODE_WATER && cl->ps.origin[2] < bg_ships[n->ship].org[2] + SHIP_KEEL + 26 ) {
			// under the ship: out from there first
			NodePos( n - nodes, land );
			VectorSubtract( land, cl->ps.origin, d );
			d[2] = 0;
			if ( VectorNormalize( d ) > 16 ) {
				trap_EA_Move( bs->client, d, 400 );
			} else {
				trap_EA_MoveUp( bs->client );
			}
			return qtrue;
		}
		VectorSet( d, n->ship ? SHIP_GAP - cl->ps.origin[0] : -SHIP_GAP - cl->ps.origin[0], land[1] - cl->ps.origin[1], 0 );
		if ( fabs( d[1] ) < 24 ) {
			d[1] = 0;
		} else if ( up > 0 && ( n->kind == NODE_WATER || fabs( d[0] ) < 14 ) ) {
			d[0] *= 0.3f;		// next to the net
		}
		VectorNormalize( d );
		vectoangles( d, bs->ideal_viewangles );
		bs->ideal_viewangles[0] = -15;
		trap_EA_Move( bs->client, d, 400 );
		if ( n->kind == NODE_WATER && self->waterlevel > 1 ) {
			trap_EA_MoveUp( bs->client );
		}
		return qtrue;
	case NODE_ROPE:
		trap_EA_Move( bs->client, d, 200 );
		trap_EA_Jump( bs->client );
		if ( !enemy ) {
			vectoangles( d, bs->ideal_viewangles );
		}
		return qtrue;
	default:
		trap_EA_Move( bs->client, d, 400 );
		if ( !enemy ) {
			vectoangles( d, bs->ideal_viewangles );
		}
		return qtrue;
	}
}

// at one of the ship's guns. qfalse = had enough
static qboolean Gunner( bot_state_t *bs, gentity_t *self, shipBot_t *b, gentity_t *enemy, const vec3_t eye, float skill ) {
	gclient_t	*cl = self->client;
	gentity_t	*gun;
	vec3_t		stand, d, view;
	float		dist;

	if ( level.time > b->gunUntil ) {
		return qfalse;
	}
	gun = G_ShipGunFor( self, stand );
	if ( !gun || bg_ships[gun->ship - 1].state != SHIP_AFLOAT || bg_ships[!( gun->ship - 1 )].state != SHIP_AFLOAT || self->waterlevel > 1
		|| Distance( stand, cl->ps.origin ) > 200
		|| ( enemy && Distance( enemy->client->ps.origin, cl->ps.origin ) < 330 ) || ( cl->lasthurt_client < level.maxclients && self->health < 45 ) ) {
		b->gunUntil = 0;
		b->length = 0;
		return qfalse;
	}
	VectorSubtract( stand, cl->ps.origin, d );
	d[2] = 0;
	dist = VectorNormalize( d );
	if ( dist > 10 ) {
		trap_EA_Move( bs->client, d, dist > 40 ? 400 : 160 );
	}
	// somewhere in the side of the other one. Or at whoever stands there
	if ( level.time - gun->s.time > SHIPGUN_RELOAD - 1000 && b->shots % 3 && enemy ) {
		VectorSubtract( enemy->client->ps.origin, eye, d );
		vectoangles( d, view );
		if ( fabs( AngleSubtract( view[YAW], gun->s.angles[YAW] ) ) < SHIPGUN_YAW ) {
			VectorCopy( enemy->client->ps.origin, b->gunAim );
		}
	}
	AimAt( bs, eye, b->gunAim );
	if ( cl->ps.stats[STAT_SHIPGUN] == gun->s.number + 1 && level.time - gun->s.time > SHIPGUN_RELOAD ) {
		VectorSubtract( b->gunAim, eye, d );
		VectorNormalize( d );
		AngleVectors( cl->ps.viewangles, view, NULL, NULL );
		if ( DotProduct( d, view ) > 0.99f ) {
			trap_EA_Attack( bs->client );
			b->shots++;
			BG_FromShip( !( gun->ship - 1 ), vec3_origin, b->gunAim );
			b->gunAim[0] += gun->ship == 1 ? -390 : 390;
			b->gunAim[1] = gun->r.currentOrigin[1] + crandom() * 260;
			b->gunAim[2] += 30 + random() * 260;
			if ( b->gunAim[2] < 12 ) {
				b->gunAim[2] = 12;
			}
		}
	}
	return qtrue;
}

// ------------------------------------------------------------ every 100 ms

// qtrue = this one thinks for itself, nothing left to do for Quake's
qboolean G_ShipBot( bot_state_t *bs, float thinktime ) {
	shipBot_t	*b = &bots[bs->client];
	gentity_t	*self = &g_entities[bs->client], *enemy, *it;
	gclient_t	*cl = self->client;
	vec3_t		eye, d, at;
	node_t		*n;
	float		dist, skill;
	int			i;
	qboolean	air;

	if ( !numNodes ) {
		return qfalse;
	}
	if ( cl && self->health > 0 && cl->tentacle ) {
		// up in the air: at whatever holds us
		VectorCopy( cl->ps.origin, eye );
		eye[2] += cl->ps.viewheight;
		if ( G_KrakenNear( eye, 900, at ) ) {
			bs->weaponnum = BestGun( bs, 150 );
			AimAt( bs, eye, at );
			trap_EA_SelectWeapon( bs->client, bs->weaponnum );
			trap_EA_Attack( bs->client );
		}
		return qtrue;
	}
	if ( !cl || self->health <= 0 || cl->ps.pm_type != PM_NORMAL ) {
		b->length = b->ride = b->gunUntil = b->enemy = b->nextPlan = b->giveUp = 0;
		return qfalse;
	}
	bs->ainode = NULL;		// (for when they die)
	skill = trap_Characteristic_BFloat( bs->character, CHARACTERISTIC_AIM_ACCURACY, 0, 1 );
	skill = ( skill + ( bs->settings.skill - 1 ) * 0.25f ) * 0.5f;
	VectorCopy( cl->ps.origin, eye );
	eye[2] += cl->ps.viewheight;

	enemy = level.intermissiontime ? NULL : FindEnemy( self, b );
	if ( enemy && ( level.time / 4000 + bs->client ) % 3 && ( G_KrakenNear( eye, 520, at ) || G_BoarderNear( eye, 260, qtrue, self->s.number, at ) ) ) {
		enemy = NULL;		// that thing first
	}
	air = cl->ps.groundEntityNum == ENTITYNUM_NONE && self->waterlevel < 2;

	if ( Ride( bs, self, b, enemy ) ) {
		if ( enemy && ( !b->ride || ( nodes[b->ride - 1].kind != NODE_CLIMB && nodes[b->ride - 1].kind != NODE_WATER ) ) ) {
			Fight( bs, self, b, enemy, eye, skill );
		}
		return qtrue;
	}
	if ( b->gunUntil && Gunner( bs, self, b, enemy, eye, skill ) ) {
		return qtrue;
	}

	if ( self->waterlevel < 2 && Outside( cl->ps.origin, d ) ) {
		trap_EA_Move( bs->client, d, 400 );
		b->length = 0;
		if ( enemy ) {
			Fight( bs, self, b, enemy, eye, skill );
		}
		return qtrue;
	}

	// ------ the way
	if ( !air && ( level.time >= b->giveUp || !b->length || ( level.time >= b->nextPlan && ( enemy || !b->goalEnt ) ) || !b->nextPlan ) ) {
		Plan( self, b, enemy ? enemy : b->enemy ? &g_entities[b->enemy - 1] : NULL );
	}
	if ( b->goalEnt > 0 ) {
		it = &g_entities[b->goalEnt];
		if ( !it->inuse || ( it->r.svFlags & SVF_NOCLIENT ) || !it->item || !it->r.contents ) {
			b->length = 0;		// too late, or we have it
		}
	}
	if ( b->length && !NodeOk( &nodes[b->path[b->at]] ) ) {
		b->length = 0;
	}
	if ( b->length && !air ) {
		i = b->path[b->at];
		n = &nodes[i];
		if ( enemy && !Special( n ) && b->goalEnt == GOAL_PLACE && self->waterlevel < 2 && level.time > b->noStrafe ) {
			// a fight: from place to place round here
			if ( Distance( enemy->client->ps.origin, cl->ps.origin ) < 520 ) {
				if ( level.time >= b->strafeUntil || b->strafeNode < 0 ) {
					b->strafeUntil = level.time + 500 + rand() % 700;
					i = NearNode( cl->ps.origin, 200, qfalse, 0 );
					b->strafeNode = i >= 0 && nodes[i].num ? nodes[i].link[rand() % nodes[i].num] : -1;
					if ( b->strafeNode >= 0 && Special( &nodes[b->strafeNode] ) ) {
						b->strafeNode = i;
					}
				}
				if ( b->strafeNode >= 0 && NodeOk( &nodes[b->strafeNode] ) ) {
					n = &nodes[b->strafeNode];
				}
			}
		}
		NodePos( n - nodes, at );
		VectorSubtract( at, cl->ps.origin, d );
		if ( self->waterlevel > 1 ) {
			if ( d[2] > 20 ) {
				trap_EA_MoveUp( bs->client );		// swim
			}
		}
		d[2] = 0;
		dist = VectorNormalize( d );
		if ( dist < ( Special( n ) ? n->kind == NODE_WATER ? 40 : 16 : 40 ) && n == &nodes[b->path[b->at]] ) {
			if ( Special( n ) ) {
				if ( CanUse( n, bs->client ) ) {
					b->ride = n - nodes + 1;
					b->rideUntil = level.time + ( n->kind == NODE_CLIMB || n->kind == NODE_WATER ? 9000 : n->kind == NODE_ROPE ? 1200 : 4000 );
					if ( n->kind == NODE_CLIMB ) {
						b->climbs++;
					} else if ( n->kind == NODE_ROPE ) {
						b->ropes++;
					}
				}
				b->length = 0;
			} else if ( b->at < b->length - 1 ) {
				b->at++;
			} else if ( b->goalEnt > 0 ) {
				// the last steps to the thing itself
				VectorSubtract( g_entities[b->goalEnt].r.currentOrigin, cl->ps.origin, d );
				d[2] = 0;
				if ( VectorNormalize( d ) < 8 ) {
					b->length = 0;
				}
			} else if ( b->goalEnt == GOAL_GUN ) {
				b->gunUntil = level.time + 9000 + rand() % 8000;
				b->nextGun = b->gunUntil + 12000;
				b->length = 0;
				VectorSet( b->gunAim, nodes[b->goalNode].ship ? -200 : 200, cl->ps.origin[1] + crandom() * 200, 130 );
			} else {
				b->length = 0;
			}
		}
		// a ladder in the way: along it, not up it
		if ( !Special( n ) && self->waterlevel < 2 ) {
			trace_t	tr;
			vec3_t	side;

			VectorMA( cl->ps.origin, 14, d, side );
			trap_Trace( &tr, cl->ps.origin, self->r.mins, self->r.maxs, side, self->s.number, MASK_PLAYERSOLID );
			if ( tr.fraction < 1 && ( tr.surfaceFlags & SURF_LADDER ) ) {
				VectorSet( side, -tr.plane.normal[1], tr.plane.normal[0], 0 );
				VectorScale( side, DotProduct( side, d ) < 0 ? -1 : 1, d );
			}
		}
		trap_EA_Move( bs->client, d, 400 );
		if ( !enemy ) {
			vectoangles( d, bs->ideal_viewangles );
			bs->ideal_viewangles[2] = 0;
		} else if ( level.time >= b->nextJump && !AtRail( cl->ps.origin ) ) {
			b->nextJump = level.time + 900 + rand() % 2500;
			trap_EA_Jump( bs->client );
		}
		// getting anywhere?
		if ( level.time >= b->stuckCheck ) {
			b->stuckCheck = level.time + 700;
			if ( Distance( b->lastPos, cl->ps.origin ) < 25 ) {
				b->stuck++;
				trap_EA_Jump( bs->client );
				if ( b->stuck > 1 ) {
					b->stuck = 0;
					b->length = 0;
					b->goalEnt = GOAL_PLACE;
					b->noStrafe = level.time + 2500;
					i = NearNode( cl->ps.origin, 250, qfalse, 0 );
					if ( i >= 0 && nodes[i].num ) {
						Flood( i, bs->client );
						PathTo( b, nodes[i].link[rand() % nodes[i].num] );
						b->giveUp = level.time + 1500;
						b->nextPlan = level.time + 1500;
					}
				}
			} else {
				b->stuck = 0;
			}
			VectorCopy( cl->ps.origin, b->lastPos );
		}
	}
	// nowhere for a while (behind a ladder...): off to where there's most room
	if ( Distance( b->hangPos, cl->ps.origin ) > 40 || cl->ps.stats[STAT_SHIPGUN] || b->ride ) {
		VectorCopy( cl->ps.origin, b->hangPos );
		b->hangSince = level.time;
	} else if ( level.time - b->hangSince > 3500 && level.time >= b->outUntil ) {
		trace_t	tr;
		vec3_t	to;
		float	most = 0;

		for ( i = 0 ; i < 8 ; i++ ) {
			VectorSet( to, cos( i * M_PI / 4 ), sin( i * M_PI / 4 ), 0 );
			VectorMA( cl->ps.origin, 200, to, at );
			trap_Trace( &tr, cl->ps.origin, self->r.mins, self->r.maxs, at, self->s.number, MASK_PLAYERSOLID );
			if ( tr.fraction + random() * 0.2f > most ) {
				most = tr.fraction + random() * 0.2f;
				VectorCopy( to, b->outDir );
			}
		}
		b->outUntil = level.time + 700;
		b->hangSince = level.time;
		b->length = 0;
	}
	if ( level.time < b->outUntil && !cl->ps.stats[STAT_SHIPGUN] ) {
		trap_EA_Move( bs->client, b->outDir, 400 );
	}
	if ( enemy ) {
		Fight( bs, self, b, enemy, eye, skill );
	} else if ( ( it = G_KrakenNear( eye, 900, at ) ) != NULL || ( it = G_BoarderNear( eye, 1100, qtrue, self->s.number, at ) ) != NULL ) {
		trace_t	tr;
		vec3_t	view;

		dist = Distance( eye, at );
		bs->weaponnum = BestGun( bs, dist < 130 ? 80 : dist );
		if ( bs->weaponnum == WP_HARPOON ) {
			bs->weaponnum = WP_MACHINEGUN;
		}
		AimAt( bs, eye, at );
		AngleVectors( cl->ps.viewangles, view, NULL, NULL );
		VectorMA( eye, dist, view, d );
		trap_Trace( &tr, eye, NULL, NULL, d, self->s.number, MASK_SHOT );
		if ( tr.entityNum == it->s.number ) {
			trap_EA_Attack( bs->client );
		}
	}
	// the map in their hands, where it says so
	if ( ( cl->ps.stats[STAT_WEAPONS] & ( 1 << WP_MAP ) ) && G_TreasureSpot( self, at ) && Distance( at, cl->ps.origin ) < 220 && fabs( at[2] - cl->ps.origin[2] ) < 70 ) {
		bs->weaponnum = WP_MAP;
		if ( !enemy ) {
			VectorSubtract( at, cl->ps.origin, d );
			d[2] = 0;
			VectorNormalize( d );
			trap_EA_Move( bs->client, d, 400 );
		}
	}
	trap_EA_SelectWeapon( bs->client, bs->weaponnum );
	return qtrue;
}
