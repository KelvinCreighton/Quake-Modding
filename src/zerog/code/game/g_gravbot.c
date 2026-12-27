/*
zerog: how the bots get around.

Quake 3's bots find their way with a file (.aas) that only knows floors that face up. Here every
wall is one, so they get a net of places from the map (info_nodes, made by zero_g.py) and walk
that. Where to go, who to shoot at and where to aim is decided here too; the choice of gun, the
turning speed and what they say is still Quake's.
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

#define MAX_NODES		900
#define MAX_NODE_LINKS	8
#define PATH_LENGTH		96

#define NODE_FLY		1		// a pad or a hole: "to" is where you come down
#define NODE_CANNON		2		// through the middle of the core

typedef struct {
	vec3_t	p;
	int		down, flags;
	float	reach;
	vec3_t	land;
	int		to;
	int		num;
	short	link[MAX_NODE_LINKS];
} node_t;

typedef struct {
	int			path[PATH_LENGTH], length, at;
	int			goalNode, goalEnt;		// goalEnt 0 = just a place, -1 = the reactor
	int			nextPlan, giveUp;
	int			airSince, enemy, enemySeen, enemyLost, nextJump, nextErr;
	int			strafeNode, strafeUntil;
	vec3_t		err, lastPos;
	int			stuckCheck, stuck;
} gravBot_t;

static node_t		nodes[MAX_NODES];
static int			numNodes;
static qboolean		linked;
static gravBot_t	bots[MAX_CLIENTS];
static int			from[MAX_NODES], hops[MAX_NODES], queue[MAX_NODES];

/*QUAKED info_nodes (.3 .3 1) (-8 -8 -8) (8 8 8)
"nodes"	places for the bots: x y z down reach flags, and for those with flag 1 also the x y z where
		it throws you
*/
void SP_info_nodes( gentity_t *ent ) {
	char	*s;
	node_t	*n;

	G_SpawnString( "nodes", "", &s );
	while ( numNodes < MAX_NODES ) {
		n = &nodes[numNodes];
		n->p[0] = atof( COM_Parse( &s ) );
		if ( !s ) {
			break;
		}
		n->p[1] = atof( COM_Parse( &s ) );
		n->p[2] = atof( COM_Parse( &s ) );
		n->down = atoi( COM_Parse( &s ) );
		n->reach = atof( COM_Parse( &s ) );
		n->flags = atoi( COM_Parse( &s ) );
		if ( n->flags & NODE_FLY ) {
			n->land[0] = atof( COM_Parse( &s ) );
			n->land[1] = atof( COM_Parse( &s ) );
			n->land[2] = atof( COM_Parse( &s ) );
		}
		n->num = 0;
		n->to = -1;
		numNodes++;
	}
	G_FreeEntity( ent );
}

void G_GravBotInit( void ) {
	numNodes = 0;
	linked = qfalse;
	memset( bots, 0, sizeof( bots ) );
}

// ------------------------------------------------------------ the net

static qboolean InPad( const vec3_t p ) {
	int			i;
	gentity_t	*e;

	for ( i = MAX_CLIENTS, e = g_entities + i ; i < level.num_entities ; i++, e++ ) {
		if ( e->inuse && e->s.eType == ET_PUSH_TRIGGER && p[0] > e->r.absmin[0] - 18 && p[0] < e->r.absmax[0] + 18
			&& p[1] > e->r.absmin[1] - 18 && p[1] < e->r.absmax[1] + 18 && p[2] > e->r.absmin[2] - 26 && p[2] < e->r.absmax[2] + 26 ) {
			return qtrue;
		}
	}
	return qfalse;
}

static qboolean Walkable( const node_t *a, const node_t *b ) {
	vec3_t		d, mins, maxs, lo, hi, p, end;
	trace_t		tr;
	const float	*up = bg_gravAxis[a->down][2], *up2 = bg_gravAxis[b->down][2];
	float		f, reach = a->reach > b->reach ? a->reach : b->reach;
	int			i;

	VectorSubtract( b->p, a->p, d );
	if ( fabs( d[0] ) > reach || fabs( d[1] ) > reach || fabs( d[2] ) > reach || VectorLength( d ) > reach ) {
		return qfalse;
	}
	if ( a->down != b->down ) {
		// round an edge: straight across it
		if ( a->down == BG_Opposite( b->down ) || ( ( a->flags | b->flags ) & NODE_FLY ) ) {
			return qfalse;
		}
		CrossProduct( up, up2, p );
		return fabs( DotProduct( p, d ) ) < 14;
	}
	if ( fabs( DotProduct( d, up ) ) > 40 ) {
		return qfalse;
	}
	VectorSet( mins, -15, -15, -6 );
	VectorSet( maxs, 15, 15, 30 );
	BG_BoxToWorld( a->down, mins, maxs, lo, hi );
	trap_Trace( &tr, a->p, lo, hi, b->p, ENTITYNUM_NONE, MASK_SOLID );
	if ( tr.fraction < 1 || tr.startsolid ) {
		return qfalse;
	}
	for ( i = 1 ; i < 8 ; i++ ) {
		f = i / 8.0f;
		VectorMA( a->p, f, d, p );
		if ( ( a->flags | b->flags ) & NODE_FLY ) {
			continue;		// (that's what we want there)
		}
		VectorMA( p, -50, up, end );
		trap_Trace( &tr, p, NULL, NULL, end, ENTITYNUM_NONE, MASK_SOLID );
		if ( tr.fraction == 1 || InPad( p ) ) {
			return qfalse;
		}
	}
	return qtrue;
}

// nearest place. down < 0 = any; see = nothing in between
static int NearNode( const vec3_t p, int down, float range, qboolean see ) {
	int		i, best = -1;
	float	d;
	vec3_t	v;
	trace_t	tr;

	for ( i = 0 ; i < numNodes ; i++ ) {
		if ( down >= 0 && nodes[i].down != down ) {
			continue;
		}
		VectorSubtract( nodes[i].p, p, v );
		d = VectorLength( v );
		if ( d >= range || ( see && ( nodes[i].flags & NODE_FLY ) ) ) {
			continue;
		}
		if ( see ) {
			trap_Trace( &tr, p, NULL, NULL, nodes[i].p, ENTITYNUM_NONE, CONTENTS_SOLID );
			if ( tr.fraction < 1 ) {
				continue;
			}
		}
		range = d;
		best = i;
	}
	return best;
}

static void LinkNodes( void ) {
	int			i, j, k, dropped = 0, links = 0, lonely = 0;
	node_t		*a;
	vec3_t		mins, maxs, lo, hi;
	trace_t		tr;

	linked = qtrue;
	VectorSet( mins, -15, -15, -20 );
	VectorSet( maxs, 15, 15, 30 );
	for ( i = j = 0 ; i < numNodes ; i++ ) {
		BG_BoxToWorld( nodes[i].down, mins, maxs, lo, hi );
		trap_Trace( &tr, nodes[i].p, lo, hi, nodes[i].p, ENTITYNUM_NONE, MASK_SOLID );
		if ( tr.startsolid || ( !( nodes[i].flags & NODE_FLY ) && InPad( nodes[i].p ) ) ) {
			dropped++;
			continue;
		}
		nodes[j++] = nodes[i];
	}
	numNodes = j;
	for ( i = 0, a = nodes ; i < numNodes ; i++, a++ ) {
		if ( a->flags & NODE_FLY ) {
			a->to = NearNode( a->land, -1, 500, qfalse );
			continue;		// no way back
		}
		for ( j = 0 ; j < numNodes && a->num < MAX_NODE_LINKS ; j++ ) {
			if ( j != i && Walkable( a, &nodes[j] ) ) {
				a->link[a->num++] = j;
				links++;
			}
		}
		if ( !a->num ) {
			lonely++;
		}
	}
	// can you get everywhere from the first one?
	for ( i = k = 0 ; i < numNodes ; i++ ) {
		hops[i] = -1;
	}
	queue[0] = 0;
	hops[0] = 0;
	for ( i = 0, k = 1 ; i < k ; i++ ) {
		a = &nodes[queue[i]];
		for ( j = 0 ; j < a->num + 1 ; j++ ) {
			int		n = j < a->num ? a->link[j] : a->to;

			if ( n >= 0 && hops[n] < 0 ) {
				hops[n] = hops[queue[i]] + 1;
				queue[k++] = n;
			}
		}
	}
	G_Printf( "bots: %i places, %i ways, %i in walls, %i alone, %i of them within reach\n", numNodes, links, dropped, lonely, k );
}

static void Flood( int start ) {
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
			int		to = j < n ? a->link[( j + start ) % n] : a->to;

			if ( to >= 0 && hops[to] < 0 ) {
				hops[to] = hops[queue[i]] + 1;
				from[to] = queue[i];
				queue[k++] = to;
			}
		}
	}
}

// ------------------------------------------------------------ where to

static float Worth( gentity_t *self, gentity_t *it ) {
	gclient_t	*cl = self->client;
	gitem_t		*item = it->item;
	int			w;

	if ( !item || !it->inuse || it->s.eType != ET_ITEM || ( it->r.svFlags & SVF_NOCLIENT ) || !it->r.contents ) {
		return 0;
	}
	if ( !BG_CanItemBeGrabbed( g_gametype.integer, &it->s, &cl->ps ) ) {
		return 0;
	}
	w = item->giTag;
	switch ( item->giType ) {
	case IT_WEAPON:
		if ( cl->ps.stats[STAT_WEAPONS] & ( 1 << w ) ) {
			return cl->ps.ammo[w] < 5 ? 35 : 4;
		}
		return ( w == WP_ROCKET_LAUNCHER || w == WP_LIGHTNING || w == WP_PLASMAGUN || w == WP_RAILGUN ? 95 : 75 )
			* ( cl->ps.stats[STAT_WEAPONS] >> WP_SHOTGUN ? 1 : 2.5f );
	case IT_AMMO:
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

static int ItemNode( gentity_t *it ) {
	int		i, best = -1;

	if ( it->item && it->item->giType == IT_POWERUP && VectorLength( it->r.currentOrigin ) < 100 ) {
		// it hangs in the middle: any cannon goes there
		for ( i = 0 ; i < numNodes ; i++ ) {
			if ( ( nodes[i].flags & NODE_CANNON ) && hops[i] >= 0 && ( best < 0 || hops[i] < hops[best] ) ) {
				best = i;
			}
		}
		return best;
	}
	return NearNode( it->r.currentOrigin, it->s.time2, 150, qfalse );
}

static void PathTo( gravBot_t *b, int node ) {
	int		n, i;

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
	i = b->length > 1 ? 1 : 0;
	b->at = ( b->length > 1 && !( nodes[b->path[0]].flags & NODE_FLY ) ) ? i : 0;
}

static void Plan( gentity_t *self, gravBot_t *b, gentity_t *enemy ) {
	int			i, n, start, best = -1, bestEnt = 0;
	float		w, bestWorth = 0;
	gentity_t	*it;
	gclient_t	*cl = self->client;

	b->nextPlan = level.time + 2500 + rand() % 1500;
	b->length = 0;
	start = NearNode( self->client->ps.origin, self->client->ps.stats[STAT_DOWN], 400, qtrue );
	if ( start < 0 ) {
		start = NearNode( self->client->ps.origin, self->client->ps.stats[STAT_DOWN], 400, qfalse );
	}
	if ( start < 0 ) {
		// on some ledge: down from there, to wherever there's a way again
		start = NearNode( self->client->ps.origin, self->client->ps.stats[STAT_DOWN], 2500, qfalse );
		if ( start >= 0 ) {
			Flood( start );
			PathTo( b, start );
			b->goalEnt = 0;
			b->giveUp = level.time + 2500;
		}
		return;
	}
	Flood( start );
	for ( i = MAX_CLIENTS, it = g_entities + i ; i < level.num_entities ; i++, it++ ) {
		w = Worth( self, it );
		if ( w <= 0 ) {
			if ( it->inuse && it->s.eType == ET_REACTOR && level.time >= it->s.time && rand() % 3 == 0 && level.numPlayingClients > 1 ) {
				w = 120;		// something to play with
			} else {
				continue;
			}
		}
		n = it->s.eType == ET_REACTOR ? NearNode( it->r.currentOrigin, -1, 400, qfalse ) : ItemNode( it );
		if ( n < 0 || hops[n] < 0 ) {
			continue;
		}
		w *= ( 0.6f + 0.8f * random() ) / ( hops[n] + 4 );
		if ( w > bestWorth ) {
			bestWorth = w;
			best = n;
			bestEnt = it->s.eType == ET_REACTOR ? -1 : i;
		}
	}
	// somebody to go after?
	if ( enemy && ( cl->ps.stats[STAT_WEAPONS] >> WP_SHOTGUN ) && ( bestWorth < 6 || self->health > 70 ) ) {
		n = NearNode( enemy->client->ps.origin, enemy->client->ps.stats[STAT_DOWN], 400, qfalse );
		if ( n >= 0 && hops[n] >= 0 && bestWorth < 12 ) {
			best = n;
			bestEnt = 0;
			b->nextPlan = level.time + 1200;
		}
	}
	if ( best < 0 ) {
		best = rand() % numNodes;
		bestEnt = 0;
	}
	b->goalEnt = bestEnt;
	b->giveUp = level.time + 25000;
	PathTo( b, best );
}

// ------------------------------------------------------------ fighting

static gentity_t *FindEnemy( gentity_t *self, gravBot_t *b, float skill ) {
	int			i;
	gentity_t	*e, *best = NULL;
	vec3_t		eye, d, view;
	trace_t		tr;
	float		dist, bestDist = 99999;
	gclient_t	*cl = self->client;
	vec3_t		frame[3];

	VectorCopy( cl->ps.origin, eye );
	BG_PlayerFrame( &cl->ps, frame );
	VectorMA( eye, BG_ViewHeight( &cl->ps ), frame[2], eye );
	BG_FrameVectors( frame, cl->ps.viewangles, view, NULL, NULL );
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
	case WP_ROCKET_LAUNCHER:	return 900;
	case WP_PLASMAGUN:			return 2000;
	case WP_BFG:				return 2000;
	case WP_GRENADE_LAUNCHER:	return 700;
	case WP_FLIP:				return FLIP_SPEED;
	case WP_WELL:				return WELL_SPEED;
	default:					return 0;
	}
}

// aims at a point of the world: the view angles are in the frame of the bot
static void AimAt( bot_state_t *bs, const vec3_t eye, const vec3_t at ) {
	vec3_t	d, frame[3];

	VectorSubtract( at, eye, d );
	BG_PlayerFrame( &bs->cur_ps, frame );
	BG_FrameToLocal( frame, d, d );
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
		{ WP_GAUNTLET, 0, 60, 12 },
		{ WP_MACHINEGUN, 0, 4000, 20 },
		{ WP_SHOTGUN, 0, 420, 60 },
		{ WP_GRENADE_LAUNCHER, 180, 550, 35 },
		{ WP_ROCKET_LAUNCHER, 130, 1000, 80 },
		{ WP_LIGHTNING, 0, 700, 78 },
		{ WP_RAILGUN, 250, 8000, 82 },
		{ WP_PLASMAGUN, 60, 900, 68 },
		{ WP_FLIP, 100, 800, 62 },
		{ WP_WELL, 220, 700, 64 },
		{ WP_ANCHOR, 150, 8000, 66 } };
	int		i, w, worth, best = WP_MACHINEGUN, bestWorth = 0;

	for ( i = 0 ; i < ARRAY_LEN( guns ) ; i++ ) {
		w = guns[i].gun;
		if ( !( bs->cur_ps.stats[STAT_WEAPONS] & ( 1 << w ) ) || dist > guns[i].far || dist < guns[i].near
			|| ( w != WP_GAUNTLET && !bs->cur_ps.ammo[w] ) ) {
			continue;
		}
		worth = guns[i].worth;
		if ( worth > 20 ) {
			worth += ( ( level.time / 5000 + bs->client * 3 ) * 7 + w * 11 ) % 30;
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

static void Fight( bot_state_t *bs, gentity_t *self, gravBot_t *b, gentity_t *enemy, const vec3_t eye, float skill ) {
	vec3_t		at, d, view, frame[3];
	float		dist, speed, wide;
	int			i, weapon;
	trace_t		tr;
	const float	*up = bg_gravAxis[enemy->client->ps.stats[STAT_DOWN]][2];

	bs->enemy = enemy->s.number;
	BotUpdateBattleInventory( bs, bs->enemy );
	VectorSubtract( enemy->client->ps.origin, eye, d );
	bs->inventory[ENEMY_HEIGHT] = 0;		// (it means +Z)
	bs->inventory[ENEMY_HORIZONTAL_DIST] = VectorLength( d );
	bs->weaponnum = BestGun( bs, VectorLength( d ) );
	trap_EA_SelectWeapon( bs->client, bs->weaponnum );
	weapon = bs->cur_ps.weapon;
	speed = ShotSpeed( weapon );
	VectorCopy( enemy->client->ps.origin, at );
	dist = VectorLength( d );
	if ( speed ) {
		VectorMA( at, dist / speed * ( 0.3f + 0.7f * skill ), enemy->client->ps.velocity, at );
		if ( ( weapon == WP_ROCKET_LAUNCHER || weapon == WP_WELL ) && enemy->client->ps.groundEntityNum != ENTITYNUM_NONE && skill > 0.4f ) {
			VectorMA( at, -18, up, at );
		}
		if ( weapon == WP_GRENADE_LAUNCHER || weapon == WP_WELL ) {
			BG_Rise( bs->cur_ps.stats[STAT_DOWN], at, 0.5f * 800 * ( dist / speed ) * ( dist / speed ) * 0.7f );
		}
	} else {
		VectorMA( at, 8, up, at );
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

	if ( level.time - b->enemySeen < 150 + 650 * ( 1 - skill ) || self->client->ps.weaponstate == WEAPON_RAISING ) {
		return;
	}
	if ( ( weapon == WP_ROCKET_LAUNCHER || weapon == WP_WELL || weapon == WP_GRENADE_LAUNCHER ) && dist < 110 ) {
		return;
	}
	if ( weapon == WP_GAUNTLET && dist > 70 ) {
		return;
	}
	VectorSubtract( at, eye, d );
	VectorNormalize( d );
	BG_PlayerFrame( &self->client->ps, frame );
	BG_FrameVectors( frame, self->client->ps.viewangles, view, NULL, NULL );
	if ( DotProduct( d, view ) < ( weapon == WP_RAILGUN || weapon == WP_ANCHOR ? 0.996f : 0.975f ) ) {
		return;
	}
	VectorMA( eye, 8192, view, at );
	trap_Trace( &tr, eye, NULL, NULL, at, self->s.number, MASK_SHOT );
	if ( speed && tr.fraction * 8192 < 100 ) {
		return;		// not into the wall in front of us
	}
	trap_EA_Attack( bs->client );
}

// for the tests ("gravwatch")
char *G_GravBotSays( int client ) {
	gravBot_t	*b = &bots[client];

	return va( "enemy %i goal %i to %i step %i/%i", b->enemy - 1, b->goalEnt, b->goalNode, b->at, b->length );
}

// ------------------------------------------------------------ every 100 ms

// qtrue = this one thinks for itself, nothing left to do for Quake's
qboolean G_GravBot( bot_state_t *bs, float thinktime ) {
	gravBot_t	*b = &bots[bs->client];
	gentity_t	*self = &g_entities[bs->client], *enemy, *it;
	gclient_t	*cl = self->client;
	vec3_t		eye, d, dir, frame[3];
	node_t		*n;
	float		dist, skill;
	int			down, i;
	qboolean	flying, moving = qfalse;

	if ( !numNodes ) {
		return qfalse;
	}
	if ( !linked ) {
		LinkNodes();
	}
	if ( !cl || self->health <= 0 || cl->ps.pm_type != PM_NORMAL ) {
		memset( b, 0, sizeof( *b ) );
		return qfalse;
	}
	bs->ainode = NULL;		// (for when they die)
	skill = trap_Characteristic_BFloat( bs->character, CHARACTERISTIC_AIM_ACCURACY, 0, 1 );
	skill = ( skill + ( bs->settings.skill - 1 ) * 0.25f ) * 0.5f;
	down = cl->ps.stats[STAT_DOWN];
	VectorCopy( cl->ps.origin, eye );
	BG_PlayerFrame( &cl->ps, frame );
	VectorMA( eye, BG_ViewHeight( &cl->ps ), frame[2], eye );

	enemy = FindEnemy( self, b, skill );
	if ( enemy && level.intermissiontime ) {
		enemy = NULL;
	}

	flying = cl->ps.groundEntityNum == ENTITYNUM_NONE;
	if ( !flying ) {
		if ( b->airSince && level.time - b->airSince > 450 ) {
			b->nextPlan = 0;		// came down somewhere
		}
		b->airSince = 0;
	} else if ( !b->airSince ) {
		b->airSince = level.time;
	}

	if ( cl->ps.stats[STAT_ADRIFT] || ( flying && level.time - b->airSince > 2500 ) ) {
		// home, or just out of here
		if ( cl->ps.stats[STAT_ADRIFT] ) {
			VectorNegate( cl->ps.origin, d );
		} else {
			i = NearNode( cl->ps.origin, -1, 900, qtrue );
			VectorSubtract( i >= 0 ? nodes[i].p : vec3_origin, cl->ps.origin, d );
		}
		VectorAdd( cl->ps.origin, d, dir );
		AimAt( bs, eye, dir );
		BG_ToLocal( down, d, d );
		VectorNormalize( d );
		trap_EA_Move( bs->client, d, 400 );
		moving = qtrue;
	}

	// ------ the way
	if ( !flying && ( level.time >= b->giveUp || !b->length || ( level.time >= b->nextPlan && ( enemy || !b->goalEnt ) ) || !b->nextPlan ) ) {
		Plan( self, b, enemy ? enemy : b->enemy ? &g_entities[b->enemy - 1] : NULL );
	}
	if ( b->goalEnt > 0 ) {
		it = &g_entities[b->goalEnt];
		if ( !it->inuse || ( it->r.svFlags & SVF_NOCLIENT ) || !it->item ) {
			b->length = 0;		// too late, or we have it
		}
	} else if ( b->goalEnt < 0 && !enemy ) {
		// the reactor: shoot it once it's in sight
		for ( i = MAX_CLIENTS, it = g_entities + i ; i < level.num_entities ; i++, it++ ) {
			if ( it->inuse && it->s.eType == ET_REACTOR ) {
				trace_t	tr;

				if ( level.time < it->s.time ) {
					b->goalEnt = 0;
					b->length = 0;
					break;
				}
				trap_Trace( &tr, eye, NULL, NULL, it->r.currentOrigin, self->s.number, MASK_SHOT );
				if ( tr.entityNum == i ) {
					bs->weaponnum = cl->ps.ammo[WP_MACHINEGUN] ? WP_MACHINEGUN : WP_SHOTGUN;
					if ( !cl->ps.ammo[bs->weaponnum] || !( cl->ps.stats[STAT_WEAPONS] & ( 1 << bs->weaponnum ) ) ) {
						b->goalEnt = 0;
						b->length = 0;
						break;
					}
					AimAt( bs, eye, it->r.currentOrigin );
					BG_FrameVectors( frame, cl->ps.viewangles, dir, NULL, NULL );
					VectorSubtract( it->r.currentOrigin, eye, d );
					VectorNormalize( d );
					if ( DotProduct( d, dir ) > 0.98f ) {
						trap_EA_Attack( bs->client );
					}
					moving = qtrue;
				}
				break;
			}
		}
	}
	if ( !moving && b->length && !flying ) {
		n = &nodes[b->path[b->at]];
		if ( enemy && !( n->flags & NODE_FLY ) && VectorLength( cl->ps.velocity ) > 0 ) {
			// a fight: from place to place round here
			VectorSubtract( enemy->client->ps.origin, cl->ps.origin, d );
			if ( VectorLength( d ) < 520 && !b->goalEnt ) {
				if ( level.time >= b->strafeUntil || b->strafeNode < 0 ) {
					b->strafeUntil = level.time + 500 + rand() % 700;
					i = NearNode( cl->ps.origin, down, 200, qfalse );
					b->strafeNode = i >= 0 && nodes[i].num ? nodes[i].link[rand() % nodes[i].num] : -1;
					if ( b->strafeNode >= 0 && ( nodes[b->strafeNode].flags & NODE_FLY ) ) {
						b->strafeNode = i;
					}
				}
				if ( b->strafeNode >= 0 ) {
					n = &nodes[b->strafeNode];
				}
			}
		}
		VectorSubtract( n->p, cl->ps.origin, d );
		if ( n->down != down && n->reach >= 300 ) {
			// off an edge of the hull: well past it, or you'd hover there
			VectorMA( d, 90, bg_gravAxis[n->down][2], d );
		}
		BG_ToLocal( down, d, d );
		d[2] = 0;
		dist = VectorNormalize( d );
		if ( dist < ( n->flags & NODE_FLY ? 6 : 44 ) && n->down == down && n == &nodes[b->path[b->at]] ) {
			if ( b->at < b->length - 1 && !( n->flags & NODE_FLY ) ) {
				b->at++;
			} else if ( b->goalEnt > 0 && !( n->flags & NODE_FLY ) ) {
				// the last steps to the thing itself
				VectorSubtract( g_entities[b->goalEnt].r.currentOrigin, cl->ps.origin, d );
				BG_ToLocal( down, d, d );
				d[2] = 0;
				if ( VectorNormalize( d ) < 8 ) {
					b->length = 0;
				}
			} else if ( !( n->flags & NODE_FLY ) ) {
				b->length = 0;
			}
		}
		trap_EA_Move( bs->client, d, 400 );
		if ( !enemy ) {
			vectoangles( d, bs->ideal_viewangles );
			// look a bit up a wall when walking onto it
			bs->ideal_viewangles[0] = n->down != down ? -20 : 0;
			bs->ideal_viewangles[2] = 0;
		} else if ( level.time >= b->nextJump && !cl->ps.stats[STAT_HEAVY] ) {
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
					b->goalEnt = 0;
					i = NearNode( cl->ps.origin, down, 250, qfalse );
					if ( i >= 0 && nodes[i].num ) {
						Flood( i );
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
	if ( enemy ) {
		Fight( bs, self, b, enemy, eye, skill );
	}
	return qtrue;
}
