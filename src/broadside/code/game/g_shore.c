/*
broadside: Wreckers' Shore (maps/lands/shore.py) and its two guns.

The big wreck there is made of pieces that break, by any gun: it's nobody's ship. A big wave rolls over the beach now
and then (bg_ships.c: the players' own moves need to know), and lightning strikes the two highest points. Both go by
the time that's left until the ship sails, so nobody needs to be told, and a new version during a match changes nothing.

The plank gun: its boards stay in walls (to stand on) and on the ground (to hide behind), and nail people to what's
behind them. The kraken whip: hits everybody in front of you; when there's nobody it takes a barrel, and throws it.
What you see: cgame/cg_shore.c
*/
#include "g_local.h"

#define MAX_WRECK		64
#define WRECK_HEALTH	60
#define MAX_PLANKS		24
#define MAX_FALLEN		24

static gentity_t	*wreck[MAX_WRECK];
static int			numWreck, shoreFrames;
static int			stormWas;			// ms until the ship sailed, a frame ago
static int			nailedUntil[MAX_CLIENTS], nailedNext[MAX_CLIENTS];
static struct {
	gentity_t	*item;
	vec3_t		home;
} fallen[MAX_FALLEN];					// what lay on a piece that broke
static int			numFallen;

// ------------------------------------------------------------ the wreck

static void PieceThere( gentity_t *ent, qboolean there ) {
	ent->takedamage = there;
	ent->health = WRECK_HEALTH;
	ent->r.contents = there ? ent->count : 0;
	if ( there ) {
		ent->r.svFlags &= ~SVF_NOCLIENT;	// (linked in G_ShoreFrame)
	} else {
		ent->r.svFlags |= SVF_NOCLIENT;
		trap_UnlinkEntity( ent );
	}
}

// what lies on this piece comes down with it
static void ItemsFall( gentity_t *ent ) {
	int			i;
	gentity_t	*e;
	vec3_t		from, to;
	trace_t		tr;

	for ( i = MAX_CLIENTS, e = g_entities + i ; i < level.num_entities ; i++, e++ ) {
		if ( !e->inuse || e->s.eType != ET_ITEM || e->ship != 3 || e->land != ent->land || ( e->flags & FL_DROPPED_ITEM ) || numFallen >= MAX_FALLEN
			|| e->r.currentOrigin[0] < ent->r.absmin[0] || e->r.currentOrigin[0] > ent->r.absmax[0] || e->r.currentOrigin[1] < ent->r.absmin[1]
			|| e->r.currentOrigin[1] > ent->r.absmax[1] || e->r.currentOrigin[2] < ent->r.absmax[2] - 12 || e->r.currentOrigin[2] > ent->r.absmax[2] + 30 ) {
			continue;
		}
		VectorCopy( e->r.currentOrigin, from );
		VectorCopy( from, to );
		from[2] -= 22;
		to[2] -= 400;
		trap_Trace( &tr, from, NULL, NULL, to, ent->s.number, CONTENTS_SOLID );
		if ( tr.fraction == 1 || tr.startsolid ) {
			continue;
		}
		fallen[numFallen].item = e;
		VectorCopy( e->shipOffset, fallen[numFallen].home );
		numFallen++;
		e->shipOffset[2] += tr.endpos[2] + 16 - e->r.currentOrigin[2];
	}
}

static void Wreck_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	gentity_t	*te;
	vec3_t		mid;

	VectorAdd( ent->r.absmin, ent->r.absmax, mid );
	VectorScale( mid, 0.5f, mid );
	te = G_TempEntity( mid, EV_WRECK );
	te->s.modelindex = ent->s.modelindex;
	ItemsFall( ent );
	PieceThere( ent, qfalse );
}

/*QUAKED func_wreck (0 .5 .8) ?
"count"	which one, "land" on which of the places where a ship puts in
*/
void SP_func_wreck( gentity_t *ent ) {
	int		k;

	G_SpawnInt( "count", "0", &k );
	G_SpawnInt( "land", "2", &ent->land );
	trap_SetBrushModel( ent, ent->model );
	if ( k >= 0 && k < MAX_WRECK ) {
		wreck[k] = ent;
		numWreck = k >= numWreck ? k + 1 : numWreck;
	}
	ent->classname = "func_wreck";
	ent->s.eType = ET_MOVER;
	ent->s.generic1 = PART_WRECK + 16 * ent->land;
	ent->moverState = MOVER_1TO2;
	ent->ship = 3;
	ent->shipBit = 1;						// (whoever stands on it stands on the land: G_ShipTrace)
	G_SetOrigin( ent, ent->s.origin );
	VectorCopy( ent->s.origin, ent->shipOffset );
	ent->shipOffset[1] -= ent->land * LAND_APART;
	ent->count = ent->r.contents;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->die = Wreck_Die;
	PieceThere( ent, qtrue );
	trap_UnlinkEntity( ent );				// (not in the first frames, see LinkBit in g_ships.c)
}

// the bots look where they can walk, before the first frame
void G_ShoreForBots( qboolean there ) {
	int		i;

	for ( i = 0 ; i < numWreck ; i++ ) {
		if ( wreck[i] ) {
			if ( there ) {
				trap_LinkEntity( wreck[i] );
			} else {
				trap_UnlinkEntity( wreck[i] );
			}
		}
	}
}

// (from HideThings) the shore is gone, or there again: whole
void G_WreckHide( gentity_t *ent, qboolean hide ) {
	int		i;

	for ( i = 0 ; i < numFallen ; i++ ) {
		VectorCopy( fallen[i].home, fallen[i].item->shipOffset );
	}
	numFallen = 0;
	PieceThere( ent, !hide );
}

// ------------------------------------------------------------ the plank gun

static void Plank_Gone( gentity_t *ent ) {
	gentity_t	*te;

	if ( !ent->s.frame ) {
		te = G_TempEntity( ent->r.currentOrigin, EV_PLANK );
		te->s.generic1 = PLANK_BREAKS;
	}
	G_FreeEntity( ent );
}

static void Plank_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	ent->takedamage = qfalse;
	ent->think = Plank_Gone;
	ent->nextthink = level.time + 1;
}

static void Plank_Think( gentity_t *ent ) {
	int			i;
	gentity_t	*e;

	ent->nextthink = level.time + 100;
	if ( level.time >= ent->s.time2 ) {
		Plank_Gone( ent );
		return;
	}
	if ( ent->r.contents ) {
		return;
	}
	// solid as soon as nobody is in it
	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( e->inuse && e->client && e->r.linked && e->health > 0 && e->r.absmin[0] < ent->r.absmax[0] && e->r.absmax[0] > ent->r.absmin[0] && e->r.absmin[1] < ent->r.absmax[1]
			&& e->r.absmax[1] > ent->r.absmin[1] && e->r.absmin[2] < ent->r.absmax[2] && e->r.absmax[2] > ent->r.absmin[2] ) {
			return;
		}
	}
	ent->r.contents = CONTENTS_SOLID;
	trap_LinkEntity( ent );
}

// half = half its size
static gentity_t *PlankAt( const vec3_t at, const vec3_t half, int msec ) {
	gentity_t	*p, *e, *old = NULL;
	int			i, n = 0;

	for ( i = MAX_CLIENTS, e = g_entities + i ; i < level.num_entities ; i++, e++ ) {
		if ( e->inuse && e->s.eType == ET_PLANK && !e->s.frame ) {
			n++;
			if ( !old || e->s.time < old->s.time ) {
				old = e;
			}
		}
	}
	if ( n >= MAX_PLANKS ) {
		Plank_Gone( old );
	}
	p = G_ShipSpawnOn( at, -1, "plank", ET_PLANK );
	VectorCopy( half, p->s.origin2 );
	VectorCopy( half, p->r.maxs );
	VectorNegate( half, p->r.mins );
	p->s.time = level.time;
	p->s.time2 = level.time + msec;
	p->s.otherEntityNum = ENTITYNUM_NONE;
	p->s.otherEntityNum2 = p->s.number;
	if ( p->ship ) {
		p->shipBit = 1;
		p->s.otherEntityNum2 = G_ShipHull( p->ship - 1 )->s.number;
	}
	p->r.contents = 0;
	p->takedamage = qtrue;
	p->health = PLANK_HEALTH;
	p->die = Plank_Die;
	p->think = Plank_Think;
	Plank_Think( p );
	trap_LinkEntity( p );
	return p;
}

static void Nail( gentity_t *who, const vec3_t dir ) {
	vec3_t		from, to, d;
	trace_t		tr;
	gentity_t	*p;
	int			n = who->s.number;

	G_Printf( "NAIL %i next %i t %i dir %f %f\n", n, nailedNext[n], level.time, dir[0], dir[1] );
	if ( level.time < nailedNext[n] || who->client->cannon || who->client->tentacle || who->client->ps.stats[STAT_ROPE] > 0 ) {
		return;
	}
	VectorSet( d, dir[0], dir[1], 0 );
	if ( VectorNormalize( d ) < 0.2f ) {
		return;
	}
	VectorCopy( who->client->ps.origin, from );
	from[2] += 12;							// (the ground isn't flat)
	VectorMA( from, PLANK_NAILS_FAR, d, to );
	trap_Trace( &tr, from, who->r.mins, who->r.maxs, to, n, CONTENTS_SOLID );
	G_Printf( "NAIL %f %i n %f %f ent %i\n", tr.fraction, tr.startsolid, tr.plane.normal[0], tr.plane.normal[2], tr.entityNum );
	if ( tr.fraction == 1 || tr.startsolid || fabs( tr.plane.normal[2] ) > 0.7f ) {
		return;
	}
	VectorCopy( tr.endpos, who->client->ps.origin );
	VectorCopy( tr.endpos, who->r.currentOrigin );
	VectorClear( who->client->ps.velocity );
	trap_LinkEntity( who );
	nailedUntil[n] = level.time + PLANK_NAILS;
	nailedNext[n] = level.time + PLANK_NAILS + 2500;
	who->client->ps.stats[STAT_HELD] |= HELD_NAILED;
	// (one you only see)
	p = G_ShipSpawnOn( tr.endpos, -1, "plank", ET_PLANK );
	p->s.frame = 1;
	p->s.otherEntityNum = n;
	p->s.otherEntityNum2 = p->s.number;
	p->s.time = level.time;
	vectoangles( d, p->s.angles );
	VectorCopy( p->s.angles, p->s.apos.trBase );
	p->think = Plank_Gone;
	p->nextthink = level.time + PLANK_NAILS;
	trap_LinkEntity( p );
}

// (from ClientThink) nailed to something: you can still shoot
qboolean G_Nailed( gentity_t *ent ) {
	int		n = ent->s.number;

	if ( !( ent->client->ps.stats[STAT_HELD] & HELD_NAILED ) ) {
		return qfalse;
	}
	if ( level.time >= nailedUntil[n] || nailedUntil[n] > level.time + PLANK_NAILS || ent->health <= 0 ) {
		ent->client->ps.stats[STAT_HELD] &= ~HELD_NAILED;
		return qfalse;
	}
	return qtrue;
}

static void PlankHit( gentity_t *shot, trace_t *tr ) {
	gentity_t	*hit = &g_entities[tr->entityNum], *te;
	vec3_t		dir, at, half, to, mins, maxs;
	trace_t		room;
	int			k;
	float		s, len;

	BG_EvaluateTrajectoryDelta( &shot->s.pos, level.time, dir );
	VectorNormalize( dir );
	te = G_TempEntity( tr->endpos, EV_PLANK );
	te->s.generic1 = hit->client ? PLANK_NAILS_IT : PLANK_STICKS;
	if ( hit->takedamage ) {
		k = hit->health;
		G_Damage( hit, shot, shot->parent, dir, tr->endpos, shot->damage, 0, MOD_PLANK );
		if ( hit->client ) {
			if ( hit->health > 0 && hit->health < k ) {
				Nail( hit, dir );
			}
			return;
		}
		if ( hit->s.eType != ET_MOVER || !hit->takedamage ) {
			te->s.generic1 = PLANK_BREAKS;
			return;				// (nothing left to stick in)
		}
	}
	if ( tr->surfaceFlags & SURF_NOIMPACT || BG_ShipContents( tr->endpos, trap_PointContents( tr->endpos, -1 ) ) & CONTENTS_WATER ) {
		return;
	}
	if ( fabs( tr->plane.normal[2] ) > 0.7f ) {
		// upright: a wall across your way
		s = tr->plane.normal[2] > 0 ? 1 : -1;
		VectorSet( half, 24, 24, 35 );
		half[fabs( dir[0] ) > fabs( dir[1] ) ? 0 : 1] = 3.5f;
		VectorCopy( tr->endpos, at );
		at[2] += s * 33;
	} else {
		// out of a wall. (Boxes know only the four winds)
		k = fabs( tr->plane.normal[0] ) > fabs( tr->plane.normal[1] ) ? 0 : 1;
		s = tr->plane.normal[k] > 0 ? 1 : -1;
		VectorSet( mins, -3, -3, -3 );
		VectorSet( maxs, 3, 3, 3 );
		VectorMA( tr->endpos, 5, tr->plane.normal, at );
		VectorCopy( at, to );
		to[k] += s * 2 * PLANK_HALF;
		trap_Trace( &room, at, mins, maxs, to, shot->r.ownerNum, CONTENTS_SOLID );
		len = room.startsolid ? 0 : room.fraction * 2 * PLANK_HALF + 5;
		if ( len < 40 ) {
			te->s.generic1 = PLANK_BREAKS;
			return;
		}
		len = len > 2 * PLANK_HALF ? 2 * PLANK_HALF : len;
		VectorSet( half, 16, 16, 3.5f );
		half[k] = len / 2;
		VectorCopy( tr->endpos, at );
		at[k] += s * ( len / 2 - 5 );
	}
	SnapVector( at );
	PlankAt( at, half, PLANK_STAYS );
}

void Weapon_Plank_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*g = G_Spawn();

	g->classname = "plankshot";
	g->s.eType = ET_MISSILE;
	g->s.weapon = WP_PLANK;
	g->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	g->r.ownerNum = ent->s.number;
	g->parent = ent;
	g->damage = PLANK_DAMAGE * quad;
	g->methodOfDeath = MOD_PLANK;
	g->clipmask = MASK_SHOT;
	g->nextthink = level.time + 5000;
	g->think = G_FreeEntity;
	g->s.pos.trType = TR_GRAVITY;
	g->s.pos.trDuration = PLANK_GRAVITY;
	g->s.pos.trTime = level.time - 40;
	VectorCopy( start, g->s.pos.trBase );
	VectorScale( dir, PLANK_SPEED, g->s.pos.trDelta );
	SnapVector( g->s.pos.trDelta );
	VectorCopy( start, g->r.currentOrigin );
}

// ------------------------------------------------------------ the kraken whip

// how far from here to the box of it
static float ToBox( const vec3_t from, const gentity_t *e, vec3_t at ) {
	int		k;

	for ( k = 0 ; k < 3 ; k++ ) {
		at[k] = from[k] < e->r.absmin[k] ? e->r.absmin[k] : from[k] > e->r.absmax[k] ? e->r.absmax[k] : from[k];
	}
	return Distance( from, at );
}

static void Fling( gentity_t *ent, const vec3_t start, const vec3_t dir, float quad ) {
	gentity_t	*g = G_Spawn();

	g->classname = "flung";
	g->s.eType = ET_MISSILE;
	g->s.weapon = WP_WHIP;
	g->s.generic1 = ent->client->ps.generic1;		// what it is, + 1
	g->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	g->r.ownerNum = ent->s.number;
	g->parent = ent;
	g->damage = WHIP_FLUNG * quad;
	g->splashDamage = 120 * quad;
	g->methodOfDeath = MOD_FLUNG;
	g->clipmask = MASK_SHOT;
	g->nextthink = level.time + 5000;
	g->think = G_FreeEntity;
	g->s.pos.trType = TR_GRAVITY;
	g->s.pos.trDuration = WHIP_GRAVITY;
	g->s.pos.trTime = level.time - 40;
	VectorCopy( start, g->s.pos.trBase );
	VectorScale( dir, WHIP_SPEED, g->s.pos.trDelta );
	g->s.pos.trDelta[2] += 90;
	SnapVector( g->s.pos.trDelta );
	VectorCopy( start, g->r.currentOrigin );
	ent->client->ps.generic1 = 0;
}

static void FlungHit( gentity_t *shot, trace_t *tr ) {
	gentity_t	*hit = &g_entities[tr->entityNum], *te;
	vec3_t		dir;
	int			kind = shot->s.generic1 - 1;

	BG_EvaluateTrajectoryDelta( &shot->s.pos, level.time, dir );
	VectorNormalize( dir );
	te = G_TempEntity( tr->endpos, kind == WHIP_PLANK ? EV_PLANK : EV_BREAK );
	te->s.generic1 = kind == WHIP_PLANK ? PLANK_BREAKS : kind;
	if ( hit->takedamage ) {
		G_Damage( hit, shot, shot->parent, dir, tr->endpos, shot->damage, 0, MOD_FLUNG );
	}
	if ( kind == BREAK_RED ) {
		G_RadiusDamage( tr->endpos, shot->parent, shot->splashDamage, 185, hit, MOD_FLUNG );
	}
}

void Weapon_Whip_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	int			list[MAX_GENTITIES], num, i, hits = 0;
	vec3_t		mins, maxs, at, d, flat, look, end;
	gentity_t	*e, *grab = NULL, *te;
	float		dist, near = WHIP_REACH;
	trace_t		tr;

	if ( ent->client->ps.generic1 > 0 && ent->client->ps.generic1 <= WHIP_PLANK + 1 ) {
		Fling( ent, start, dir, quad );
		return;
	}
	VectorSet( look, dir[0], dir[1], 0 );
	VectorNormalize( look );
	for ( i = 0 ; i < 3 ; i++ ) {
		mins[i] = start[i] - WHIP_REACH;
		maxs[i] = start[i] + WHIP_REACH;
	}
	num = trap_EntitiesInBox( mins, maxs, list, MAX_GENTITIES );
	for ( i = 0 ; i < num ; i++ ) {
		e = &g_entities[list[i]];
		if ( e == ent || !e->inuse || !e->takedamage || e->s.eType == ET_MOVER || ( e->client && e->health <= 0 ) ) {
			continue;
		}
		dist = ToBox( start, e, at );
		VectorSubtract( at, start, d );
		VectorSet( flat, d[0], d[1], 0 );
		if ( dist > WHIP_REACH || fabs( d[2] - dir[2] * dist ) > 80 || ( VectorNormalize( flat ) > 30 && DotProduct( flat, look ) < WHIP_WIDE ) ) {
			continue;
		}
		VectorAdd( e->r.absmin, e->r.absmax, end );
		VectorScale( end, 0.5f, end );
		if ( e->s.eType == ET_TENTACLE ) {
			VectorCopy( at, end );
		}
		trap_Trace( &tr, start, NULL, NULL, end, ent->s.number, CONTENTS_SOLID );
		if ( tr.fraction < 1 && tr.entityNum != e->s.number ) {
			continue;
		}
		if ( ( e->s.eType == ET_BREAKABLE && e->s.generic1 <= BREAK_RED ) || ( e->s.eType == ET_PLANK && e->r.contents ) ) {
			// what's right in front of you, and nearest
			VectorSubtract( end, start, d );
			VectorNormalize( d );
			if ( DotProduct( d, dir ) > 0.8f && dist < near ) {
				near = dist;
				grab = e;
			}
			continue;
		}
		hits++;
		VectorSet( d, -look[1] * 0.75f - look[0] * 0.3f, look[0] * 0.75f - look[1] * 0.3f, 0.45f );		// round with it, and a bit towards you
		G_Damage( e, ent, ent, d, at, WHIP_DAMAGE * quad, 0, MOD_WHIP );
		te = G_TempEntity( at, EV_WHIP );
		te->s.generic1 = 0;
	}
	if ( hits ) {
		return;
	}
	if ( grab ) {
		ent->client->ps.generic1 = ( grab->s.eType == ET_PLANK ? WHIP_PLANK : grab->s.generic1 ) + 1;
		te = G_TempEntity( grab->r.currentOrigin, EV_WHIP );
		te->s.generic1 = ent->client->ps.generic1;
		te->s.otherEntityNum = ent->s.number;
		if ( grab->s.eType == ET_PLANK ) {
			G_FreeEntity( grab );
		} else {
			G_DeckTake( grab );
		}
		return;
	}
	// a piece of the wreck, then
	VectorMA( start, WHIP_REACH, dir, end );
	trap_Trace( &tr, start, NULL, NULL, end, ent->s.number, MASK_SHOT );
	e = &g_entities[tr.entityNum];
	if ( tr.fraction < 1 && e->takedamage ) {
		G_Damage( e, ent, ent, dir, tr.endpos, WHIP_DAMAGE * quad, 0, MOD_WHIP );
	}
}

// (from G_PirateImpact)
qboolean G_ShoreImpact( gentity_t *shot, trace_t *tr ) {
	if ( shot->s.weapon == WP_PLANK ) {
		PlankHit( shot, tr );
	} else if ( shot->s.weapon == WP_WHIP ) {
		FlungHit( shot, tr );
	} else {
		return qfalse;
	}
	G_FreeEntity( shot );
	return qtrue;
}

// ------------------------------------------------------------ the storm

static void Strike( int tip ) {
	static const vec3_t	where[2] = { SHORE_TOWER, SHORE_BOW };		// where people stand below it
	int			i;
	gentity_t	*e;
	vec3_t		at;

	VectorAdd( where[tip], bg_ships[2].org, at );
	at[1] += ISLE_Y;
	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( e->inuse && e->client && e->health > 0 && e->client->ps.pm_type != PM_SPECTATOR && fabs( e->r.currentOrigin[2] - 24 - at[2] ) < 100
			&& fabs( e->r.currentOrigin[0] - at[0] ) < BOLT_WIDE && fabs( e->r.currentOrigin[1] - at[1] ) < BOLT_WIDE ) {
			G_Damage( e, NULL, NULL, NULL, NULL, BOLT_DAMAGE, 0, MOD_STORM );
		}
	}
}

void G_ShoreFrame( void ) {
	int			i, left;
	gentity_t	*hull = G_ShipHull( 2 );
	gclient_t	*cl;

	shoreFrames++;
	if ( shoreFrames >= 9 ) {
		for ( i = 0 ; i < numWreck ; i++ ) {
			if ( wreck[i] && wreck[i]->takedamage && !wreck[i]->r.linked ) {
				trap_LinkEntity( wreck[i] );
			}
		}
	}
	bg_stormEnd = hull && bg_land == LAND_SHORE && G_IslePhase() == ISLE_HERE ? hull->s.time2 : 0;
	left = bg_stormEnd ? bg_stormEnd - level.time : 0;
	if ( left > 0 && stormWas > left && stormWas / BOLT_EVERY != left / BOLT_EVERY ) {
		Strike( ( stormWas / BOLT_EVERY ) & 1 );
	}
	stormWas = left;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		cl = &level.clients[i];
		if ( cl->pers.connected == CON_CONNECTED && g_entities[i].health > 0 && cl->ps.generic1 && cl->ps.weapon != WP_WHIP ) {
			cl->ps.generic1 = 0;			// they let go of it
		}
	}
}

void G_ShoreClear( void ) {
	memset( wreck, 0, sizeof( wreck ) );
	memset( nailedUntil, 0, sizeof( nailedUntil ) );
	memset( nailedNext, 0, sizeof( nailedNext ) );
	numWreck = numFallen = shoreFrames = stormWas = 0;
	bg_stormEnd = 0;
}

// ------------------------------------------------------------ a new version during a match

void G_ShoreSave( livePut_t put ) {
	int			i, gone[2];
	gentity_t	*e;

	gone[0] = gone[1] = 0;
	if ( G_IslePhase() != ISLE_NONE && bg_land == LAND_SHORE ) {
		for ( i = 0 ; i < numWreck ; i++ ) {
			if ( wreck[i] && !wreck[i]->takedamage ) {
				gone[i >> 5] |= 1 << ( i & 31 );
			}
		}
		put( va( "wreck %i %i\n", gone[0], gone[1] ) );
	}
	for ( i = MAX_CLIENTS, e = g_entities + i ; i < level.num_entities ; i++, e++ ) {
		if ( e->inuse && e->s.eType == ET_PLANK && !e->s.frame && e->takedamage ) {
			put( va( "board %i %i %f %f %f %f %f %f\n", e->s.time2 - level.time, e->health, e->r.currentOrigin[0], e->r.currentOrigin[1], e->r.currentOrigin[2],
				e->s.origin2[0], e->s.origin2[1], e->s.origin2[2] ) );
		}
	}
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( level.clients[i].pers.connected == CON_CONNECTED && g_entities[i].health > 0 && level.clients[i].ps.generic1 ) {
			put( va( "whipped %i %i\n", i, level.clients[i].ps.generic1 ) );
		}
	}
}

static int	whipped[MAX_CLIENTS];

// (from ClientSpawn, when somebody comes back) what their whip held
void G_ShoreBack( gentity_t *ent ) {
	ent->client->ps.generic1 = whipped[ent->s.number];
	whipped[ent->s.number] = 0;
}

qboolean G_ShoreLine( const char *token, char **p ) {
	int			i, k, gone[2];
	vec3_t		at, half;
	gentity_t	*e;

	if ( !strcmp( token, "wreck" ) ) {
		gone[0] = G_StateInt( p );
		gone[1] = G_StateInt( p );
		for ( i = 0 ; i < numWreck ; i++ ) {
			if ( wreck[i] && ( ( gone[i >> 5] >> ( i & 31 ) ) & 1 ) ) {
				trap_LinkEntity( wreck[i] );		// (so that it knows how big it is)
				ItemsFall( wreck[i] );
				PieceThere( wreck[i], qfalse );
			}
		}
	} else if ( !strcmp( token, "board" ) ) {
		i = G_StateInt( p );
		k = G_StateInt( p );
		G_StateVec( p, at );
		G_StateVec( p, half );
		e = PlankAt( at, half, i );
		e->health = k;
	} else if ( !strcmp( token, "whipped" ) ) {
		i = G_StateInt( p ) & ( MAX_CLIENTS - 1 );
		k = G_StateInt( p );
		whipped[i] = k < 0 || k > WHIP_PLANK + 1 ? 0 : k;
	} else {
		return qfalse;
	}
	return qtrue;
}

// where an item belongs, wherever it lies now
void G_ShoreHome( const gentity_t *ent, vec3_t out ) {
	int		i;

	for ( i = 0 ; i < numFallen ; i++ ) {
		if ( fallen[i].item == ent ) {
			VectorCopy( fallen[i].home, out );
		}
	}
}

// for the tests: shipwreck n = break it, -1 = all of them. shipwave = how long until the next one
qboolean G_ShoreCommand( const char *cmd ) {
	char	s[32];
	int		i, k, n = 0;
	float	y;

	if ( !Q_stricmp( cmd, "shipwreck" ) ) {
		trap_Argv( 1, s, sizeof( s ) );
		k = atoi( s );
		for ( i = 0 ; i < numWreck ; i++ ) {
			if ( wreck[i] && wreck[i]->takedamage ) {
				if ( k == i || k == -1 ) {
					Wreck_Die( wreck[i], NULL, NULL, 0, 0 );
				} else {
					n++;
				}
			}
		}
		G_Printf( "WRECK %i of %i left, %i things fell\n", n, numWreck, numFallen );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipwave" ) ) {
		k = BG_WaveAt( level.time, &y );
		G_Printf( "WAVE %i at %i, storm %i\n", k, k ? (int)y : 0, bg_stormEnd ? bg_stormEnd - level.time : 0 );
		return qtrue;
	}
	return qfalse;
}
