/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
// g_weapon.c 
// perform the server side effects of a weapon firing

#include "g_local.h"
#include "bg_ice.h"

static	float	s_quadFactor;
static	vec3_t	forward, right, up;
static	vec3_t	muzzle;

#define NUM_NAILSHOTS 15

/*
================
G_BounceProjectile
================
*/
void G_BounceProjectile( vec3_t start, vec3_t impact, vec3_t dir, vec3_t endout ) {
	vec3_t v, newv;
	float dot;

	VectorSubtract( impact, start, v );
	dot = DotProduct( v, dir );
	VectorMA( v, -2*dot, dir, newv );

	VectorNormalize(newv);
	VectorMA(impact, 8192, newv, endout);
}


/*
======================================================================

GAUNTLET

======================================================================
*/

void Weapon_Gauntlet( gentity_t *ent ) {

}

/*
===============
CheckGauntletAttack
===============
*/
qboolean CheckGauntletAttack( gentity_t *ent ) {
	trace_t		tr;
	vec3_t		end;
	gentity_t	*tent;
	gentity_t	*traceEnt;
	int			damage;

	// set aiming directions
	AngleVectors (ent->client->ps.viewangles, forward, right, up);

	CalcMuzzlePoint ( ent, forward, right, up, muzzle );

	VectorMA (muzzle, 32, forward, end);

	trap_Trace (&tr, muzzle, NULL, NULL, end, ent->s.number, MASK_SHOT);
	if ( tr.surfaceFlags & SURF_NOIMPACT ) {
		return qfalse;
	}

	if ( ent->client->noclip ) {
		return qfalse;
	}

	traceEnt = &g_entities[ tr.entityNum ];

	// send blood impact
	if ( traceEnt->takedamage && traceEnt->client ) {
		tent = G_TempEntity( tr.endpos, EV_MISSILE_HIT );
		tent->s.otherEntityNum = traceEnt->s.number;
		tent->s.eventParm = DirToByte( tr.plane.normal );
		tent->s.weapon = ent->s.weapon;
	}

	if ( !traceEnt->takedamage) {
		return qfalse;
	}

	if (ent->client->ps.powerups[PW_QUAD] ) {
		G_AddEvent( ent, EV_POWERUP_QUAD, 0 );
		s_quadFactor = g_quadfactor.value;
	} else {
		s_quadFactor = 1;
	}
#ifdef MISSIONPACK
	if( ent->client->persistantPowerup && ent->client->persistantPowerup->item && ent->client->persistantPowerup->item->giTag == PW_DOUBLER ) {
		s_quadFactor *= 2;
	}
#endif

	damage = 50 * s_quadFactor;
	G_Damage( traceEnt, ent, ent, forward, tr.endpos,
		damage, 0, MOD_GAUNTLET );

	return qtrue;
}


/*
======================================================================

MACHINEGUN

======================================================================
*/

/*
======================
SnapVectorTowards

Round a vector to integers for more efficient network
transmission, but make sure that it rounds towards a given point
rather than blindly truncating.  This prevents it from truncating 
into a wall.
======================
*/
void SnapVectorTowards( vec3_t v, vec3_t to ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		if ( to[i] <= v[i] ) {
			v[i] = floor(v[i]);
		} else {
			v[i] = ceil(v[i]);
		}
	}
}

#ifdef MISSIONPACK
#define CHAINGUN_SPREAD		600
#define CHAINGUN_DAMAGE		7
#endif
#define MACHINEGUN_SPREAD	200
#define	MACHINEGUN_DAMAGE	7
#define	MACHINEGUN_TEAM_DAMAGE	5		// wimpier MG in teamplay

void Bullet_Fire (gentity_t *ent, float spread, int damage, int mod ) {
	trace_t		tr;
	vec3_t		end;
#ifdef MISSIONPACK
	vec3_t		impactpoint, bouncedir;
#endif
	float		r;
	float		u;
	gentity_t	*tent;
	gentity_t	*traceEnt;
	int			i, passent;

	damage *= s_quadFactor;

	r = random() * M_PI * 2.0f;
	u = sin(r) * crandom() * spread * 16;
	r = cos(r) * crandom() * spread * 16;
	VectorMA (muzzle, 8192*16, forward, end);
	VectorMA (end, r, right, end);
	VectorMA (end, u, up, end);

	passent = ent->s.number;
	for (i = 0; i < 10; i++) {

		trap_Trace (&tr, muzzle, NULL, NULL, end, passent, MASK_SHOT);
		if ( tr.surfaceFlags & SURF_NOIMPACT ) {
			return;
		}

		traceEnt = &g_entities[ tr.entityNum ];

		// snap the endpos to integers, but nudged towards the line
		SnapVectorTowards( tr.endpos, muzzle );

		// send bullet impact
		if ( traceEnt->takedamage && traceEnt->client ) {
			tent = G_TempEntity( tr.endpos, EV_BULLET_HIT_FLESH );
			tent->s.eventParm = traceEnt->s.number;
			if( LogAccuracyHit( traceEnt, ent ) ) {
				ent->client->accuracy_hits++;
			}
		} else {
			tent = G_TempEntity( tr.endpos, EV_BULLET_HIT_WALL );
			tent->s.eventParm = DirToByte( tr.plane.normal );
		}
		tent->s.otherEntityNum = ent->s.number;

		if ( traceEnt->takedamage) {
#ifdef MISSIONPACK
			if ( traceEnt->client && traceEnt->client->invulnerabilityTime > level.time ) {
				if (G_InvulnerabilityEffect( traceEnt, forward, tr.endpos, impactpoint, bouncedir )) {
					G_BounceProjectile( muzzle, impactpoint, bouncedir, end );
					VectorCopy( impactpoint, muzzle );
					// the player can hit him/herself with the bounced rail
					passent = ENTITYNUM_NONE;
				}
				else {
					VectorCopy( tr.endpos, muzzle );
					passent = traceEnt->s.number;
				}
				continue;
			}
			else {
#endif
				G_Damage( traceEnt, ent, ent, forward, tr.endpos,
					damage, 0, mod);
#ifdef MISSIONPACK
			}
#endif
		}
		break;
	}
}


/*
======================================================================

BFG

======================================================================
*/

void BFG_Fire ( gentity_t *ent ) {
	gentity_t	*m;
	float		push;

	m = fire_bfg (ent, muzzle, forward);
	m->damage *= s_quadFactor;
	m->splashDamage *= s_quadFactor;

	// minimods: recoil
	push = -BFG_RECOIL * forward[2];
	if ( push > 0 ) {
		push *= BFG_RECOIL_UP;
	}
	ent->client->ps.velocity[0] -= BFG_RECOIL * forward[0];
	ent->client->ps.velocity[1] -= BFG_RECOIL * forward[1];
	ent->client->ps.velocity[2] += push;

//	VectorAdd( m->s.pos.trDelta, ent->client->ps.velocity, m->s.pos.trDelta );	// "real" physics
}


/*
======================================================================

SHOTGUN

======================================================================
*/

// DEFAULT_SHOTGUN_SPREAD and DEFAULT_SHOTGUN_COUNT	are in bg_public.h, because
// client predicts same spreads
#define	DEFAULT_SHOTGUN_DAMAGE	10

qboolean ShotgunPellet( vec3_t start, vec3_t end, gentity_t *ent ) {
	trace_t		tr;
	int			damage, i, passent;
	gentity_t	*traceEnt;
#ifdef MISSIONPACK
	vec3_t		impactpoint, bouncedir;
#endif
	vec3_t		tr_start, tr_end;
	qboolean	hitClient = qfalse;

	passent = ent->s.number;
	VectorCopy( start, tr_start );
	VectorCopy( end, tr_end );
	for (i = 0; i < 10; i++) {
		trap_Trace (&tr, tr_start, NULL, NULL, tr_end, passent, MASK_SHOT);
		traceEnt = &g_entities[ tr.entityNum ];

		// send bullet impact
		if (  tr.surfaceFlags & SURF_NOIMPACT ) {
			return qfalse;
		}

		if ( traceEnt->takedamage) {
			damage = DEFAULT_SHOTGUN_DAMAGE * s_quadFactor;
#ifdef MISSIONPACK
			if ( traceEnt->client && traceEnt->client->invulnerabilityTime > level.time ) {
				if (G_InvulnerabilityEffect( traceEnt, forward, tr.endpos, impactpoint, bouncedir )) {
					G_BounceProjectile( tr_start, impactpoint, bouncedir, tr_end );
					VectorCopy( impactpoint, tr_start );
					// the player can hit him/herself with the bounced rail
					passent = ENTITYNUM_NONE;
				}
				else {
					VectorCopy( tr.endpos, tr_start );
					passent = traceEnt->s.number;
				}
				continue;
			}
#endif
			if( LogAccuracyHit( traceEnt, ent ) ) {
				hitClient = qtrue;
			}
			G_Damage( traceEnt, ent, ent, forward, tr.endpos, damage, 0, MOD_SHOTGUN);
			return hitClient;
		}
		return qfalse;
	}
	return qfalse;
}

// this should match CG_ShotgunPattern
void ShotgunPattern( vec3_t origin, vec3_t origin2, int seed, gentity_t *ent ) {
	int			i;
	float		r, u;
	vec3_t		end;
	vec3_t		forward, right, up;
	qboolean	hitClient = qfalse;

	// derive the right and up vectors from the forward vector, because
	// the client won't have any other information
	VectorNormalize2( origin2, forward );
	PerpendicularVector( right, forward );
	CrossProduct( forward, right, up );

	// generate the "random" spread pattern
	for ( i = 0 ; i < DEFAULT_SHOTGUN_COUNT ; i++ ) {
		r = Q_crandom( &seed ) * DEFAULT_SHOTGUN_SPREAD * 16;
		u = Q_crandom( &seed ) * DEFAULT_SHOTGUN_SPREAD * 16;
		VectorMA( origin, 8192 * 16, forward, end);
		VectorMA (end, r, right, end);
		VectorMA (end, u, up, end);
		if( ShotgunPellet( origin, end, ent ) && !hitClient ) {
			hitClient = qtrue;
			ent->client->accuracy_hits++;
		}
	}
}


void weapon_supershotgun_fire (gentity_t *ent) {
	gentity_t		*tent;

	// send shotgun blast
	tent = G_TempEntity( muzzle, EV_SHOTGUN );
	VectorScale( forward, 4096, tent->s.origin2 );
	SnapVector( tent->s.origin2 );
	tent->s.eventParm = rand() & 255;		// seed for spread pattern
	tent->s.otherEntityNum = ent->s.number;

	ShotgunPattern( tent->s.pos.trBase, tent->s.origin2, tent->s.eventParm, ent );
}


/*
======================================================================

FREEZE GUN (minimods)

A shotgun blast that does no damage: every player a pellet hits is frozen
in ice for FREEZE_TIME (see PW_FROZEN in bg_pmove.c and G_Damage).

======================================================================
*/

static void G_Freeze( gentity_t *targ, gentity_t *attacker ) {
	if ( !targ->client || targ == attacker || targ->health <= 0 ) {
		return;
	}
	if ( targ->client->ps.powerups[PW_FROZEN] > level.time ) {
		return;		// already frozen: can't be hit, so can't be kept frozen either
	}
	if ( OnSameTeam( targ, attacker ) && !g_friendlyFire.integer ) {
		return;
	}
	targ->client->ps.powerups[PW_FROZEN] = level.time + FREEZE_TIME;
	G_Sound( targ, CHAN_AUTO, G_SoundIndex( "sound/items/protect3.wav" ) );
}

/*
============
G_IceEntity

What ice is on: the number of something that moves, ENTITYNUM_WORLD for the rest of the
map (also the parts that can break), or -1: nothing that ice stays on
============
*/
static int G_IceEntity( int num ) {
	if ( num == ENTITYNUM_WORLD || !strcmp( g_entities[num].classname, "func_breakchunk" ) ) {
		return ENTITYNUM_WORLD;
	}
	return g_entities[num].s.eType == ET_MOVER ? num : -1;
}

// a pellet hit the map: CG_IceHit does the same in everyone's game
static void G_IceHit( const trace_t *tr ) {
	vec3_t	origin;
	int		on;

	if ( tr->startsolid || tr->fraction == 1 || ( tr->surfaceFlags & SURF_NOIMPACT ) || tr->entityNum == ENTITYNUM_NONE ) {
		return;
	}
	on = G_IceEntity( tr->entityNum );
	if ( on < 0 ) {
		return;
	}
	VectorCopy( tr->endpos, origin );
	if ( on != ENTITYNUM_WORLD ) {
		VectorSubtract( origin, g_entities[on].r.currentOrigin, origin );
	}
	BG_IceHit( origin, tr->plane.normal, on, level.time );
}

// before every move: is this player on ice?
void G_IceCheck( gentity_t *ent ) {
	playerState_t	*ps = &ent->client->ps;
	vec3_t			feet;
	int				on = ENTITYNUM_WORLD;

	ps->pm_flags &= ~PMF_ICE;
	if ( ps->groundEntityNum != ENTITYNUM_NONE ) {
		on = G_IceEntity( ps->groundEntityNum );
	}
	VectorCopy( ps->origin, feet );
	feet[2] += MINS_Z;
	if ( on >= 0 && on != ENTITYNUM_WORLD ) {
		VectorSubtract( feet, g_entities[on].r.currentOrigin, feet );
	}
	if ( on >= 0 && BG_IceUnder( feet, on, level.time ) ) {
		ps->pm_flags |= PMF_ICE;
	}
}

// same spread as ShotgunPattern (the client draws the pellets with it)
static void FreezePattern( vec3_t origin, vec3_t origin2, int seed, gentity_t *ent ) {
	int			i;
	float		r, u;
	vec3_t		end;
	vec3_t		forward, right, up;
	trace_t		tr;

	VectorNormalize2( origin2, forward );
	PerpendicularVector( right, forward );
	CrossProduct( forward, right, up );

	for ( i = 0 ; i < DEFAULT_SHOTGUN_COUNT ; i++ ) {
		r = Q_crandom( &seed ) * DEFAULT_SHOTGUN_SPREAD * 16;
		u = Q_crandom( &seed ) * DEFAULT_SHOTGUN_SPREAD * 16;
		VectorMA( origin, 8192 * 16, forward, end );
		VectorMA( end, r, right, end );
		VectorMA( end, u, up, end );
		trap_Trace( &tr, origin, NULL, NULL, end, ent->s.number, MASK_SHOT );
		if ( tr.entityNum < MAX_CLIENTS ) {
			G_Freeze( &g_entities[tr.entityNum], ent );
		} else {
			G_IceHit( &tr );
		}
	}
}

void Weapon_Freeze_Fire( gentity_t *ent ) {
	gentity_t	*tent;

	tent = G_TempEntity( muzzle, EV_SHOTGUN );
	VectorScale( forward, 4096, tent->s.origin2 );
	SnapVector( tent->s.origin2 );
	tent->s.eventParm = rand() & 255;		// seed for spread pattern
	tent->s.otherEntityNum = ent->s.number;
	tent->s.weapon = WP_FREEZE;				// the client draws icy pellets
	tent->r.svFlags |= SVF_BROADCAST;		// and has to know where the ice is

	FreezePattern( tent->s.pos.trBase, tent->s.origin2, tent->s.eventParm, ent );
}

/*
======================================================================

GRENADE LAUNCHER

======================================================================
*/

void weapon_grenadelauncher_fire (gentity_t *ent) {
	gentity_t	*m;

	// extra vertical velocity
	forward[2] += 0.2f;
	VectorNormalize( forward );

	m = fire_grenade (ent, muzzle, forward);
	m->damage *= s_quadFactor;
	m->splashDamage *= s_quadFactor;

//	VectorAdd( m->s.pos.trDelta, ent->client->ps.velocity, m->s.pos.trDelta );	// "real" physics
}

/*
======================================================================

ROCKET

======================================================================
*/

void Weapon_RocketLauncher_Fire (gentity_t *ent) {
	gentity_t	*m;

	m = fire_rocket (ent, muzzle, forward);
	m->damage *= s_quadFactor;
	m->splashDamage *= s_quadFactor;

//	VectorAdd( m->s.pos.trDelta, ent->client->ps.velocity, m->s.pos.trDelta );	// "real" physics
}


/*
======================================================================

PLASMA GUN

======================================================================
*/

void Weapon_Plasmagun_Fire (gentity_t *ent) {
	gentity_t	*m;

	m = fire_plasma (ent, muzzle, forward);
	m->damage *= s_quadFactor;
	m->splashDamage *= s_quadFactor;

//	VectorAdd( m->s.pos.trDelta, ent->client->ps.velocity, m->s.pos.trDelta );	// "real" physics
}

/*
======================================================================

RAILGUN

======================================================================
*/


/*
=================
weapon_railgun_fire
=================
*/
#define	MAX_RAIL_HITS	4
/*
=================
G_SwapInventory

minimods: everything they carry: guns, ammo, personal teleporters (or medkit),
armor and power-ups. Not health, being frozen, or the flag.
=================
*/
static void G_SwapInt( int *a, int *b ) {
	int		t = *a;

	*a = *b;
	*b = t;
}

static void G_SwapInventory( playerState_t *a, playerState_t *b ) {
	playerState_t	*ps[2];
	int				i;

	G_SwapInt( &a->stats[STAT_WEAPONS], &b->stats[STAT_WEAPONS] );
	G_SwapInt( &a->stats[STAT_HOLDABLE_ITEM], &b->stats[STAT_HOLDABLE_ITEM] );
	G_SwapInt( &a->stats[STAT_TELEPORTS], &b->stats[STAT_TELEPORTS] );
	G_SwapInt( &a->stats[STAT_ARMOR], &b->stats[STAT_ARMOR] );
	G_SwapInt( &a->weapon, &b->weapon );
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
		G_SwapInt( &a->ammo[i], &b->ammo[i] );
	}
	for ( i = PW_QUAD ; i <= PW_FLIGHT ; i++ ) {
		G_SwapInt( &a->powerups[i], &b->powerups[i] );
	}

	ps[0] = a;
	ps[1] = b;
	for ( i = 0 ; i < 2 ; i++ ) {
		ps[i]->weaponstate = WEAPON_FIRING;		// no changing guns until weaponTime is over
		if ( ps[i]->weaponTime < SWAP_WEAPON_WAIT ) {
			ps[i]->weaponTime = SWAP_WEAPON_WAIT;
		}
		ps[i]->stats[STAT_SWAPS] = ( ps[i]->stats[STAT_SWAPS] + 1 ) & 255;	// tell the client
	}
}

/*
=================
G_SwapPlaces

minimods: swap gun hit. The shooter and the target trade places, like a
teleport for both (no telefrag). A complete swap: each takes the other's
spot, view direction, speed and crouch (so nobody ends up stuck), and
everything the other carries.
=================
*/
static void G_SwapPlaces( gentity_t *a, gentity_t *b ) {
	gentity_t	*ents[2];
	vec3_t		origins[2];
	vec3_t		angles[2];
	vec3_t		velocities[2];
	int			ducked[2];
	int			i;
	gentity_t	*tent;

	if ( !a->client || !b->client || a == b ||
		a->client->ps.stats[STAT_HEALTH] <= 0 || b->client->ps.stats[STAT_HEALTH] <= 0 ) {
		return;
	}
	ents[0] = a;
	ents[1] = b;
	for ( i = 0 ; i < 2 ; i++ ) {
		VectorCopy( ents[i]->client->ps.origin, origins[i] );
		VectorCopy( ents[i]->client->ps.viewangles, angles[i] );
		VectorCopy( ents[i]->client->ps.velocity, velocities[i] );
		ducked[i] = ents[i]->client->ps.pm_flags & PMF_DUCKED;
		tent = G_TempEntity( origins[i], EV_PLAYER_TELEPORT_OUT );
		tent->s.clientNum = ents[i]->s.clientNum;
	}
	G_SwapInventory( &a->client->ps, &b->client->ps );
	for ( i = 0 ; i < 2 ; i++ ) {
		gclient_t *c = ents[i]->client;

		if ( c->hook ) {
			Weapon_HookFree( c->hook );
		}

		VectorCopy( origins[1 - i], c->ps.origin );
		c->ps.pm_flags = ( c->ps.pm_flags & ~PMF_DUCKED ) | ducked[1 - i];
		VectorCopy( velocities[1 - i], c->ps.velocity );
		SetClientViewAngle( ents[i], angles[1 - i] );
		c->ps.groundEntityNum = ENTITYNUM_NONE;
		c->ps.eFlags ^= EF_TELEPORT_BIT;	// tell clients not to slide between spots
		BG_PlayerStateToEntityState( &c->ps, &ents[i]->s, qtrue );
		VectorCopy( c->ps.origin, ents[i]->r.currentOrigin );
		trap_LinkEntity( ents[i] );
		tent = G_TempEntity( c->ps.origin, EV_PLAYER_TELEPORT_IN );
		tent->s.clientNum = ents[i]->s.clientNum;
	}
}

/*
=================
G_SwapThroughWall

minimods: the swap gun's beam goes through walls, floors, doors, everything. tr
is where it hit one; start becomes the place where it comes out on the other side.
=================
*/
#define MAX_SWAP_WALLS		64		// for one shot
#define MAX_SWAP_HITS		32		// corpses, mines, ... in the way

static qboolean G_SwapThroughWall( const trace_t *tr, const vec3_t dir, vec3_t start ) {
	int		depth;
	vec3_t	p;

	for ( depth = 2 ; depth < SWAP_WALL_DEPTH ; depth += 4 ) {
		VectorMA( tr->endpos, depth, dir, p );
		if ( !( trap_PointContents( p, -1 ) & CONTENTS_SOLID ) ) {
			VectorCopy( p, start );
			return qtrue;
		}
	}
	return qfalse;
}

// is there too much wall between the gun and this place?
static qboolean G_SwapBlocked( const vec3_t from, const vec3_t to, int passent ) {
	trace_t	tr;
	vec3_t	start, dir, left;
	int		i;

	VectorCopy( from, start );
	VectorSubtract( to, from, dir );
	VectorNormalize( dir );
	for ( i = 0 ; i <= MAX_SWAP_WALLS ; i++ ) {
		trap_Trace( &tr, start, NULL, NULL, to, passent, CONTENTS_SOLID );
		if ( tr.fraction == 1.0f && !tr.startsolid ) {
			return qfalse;
		}
		if ( !G_SwapThroughWall( &tr, dir, start ) ) {
			return qtrue;
		}
		VectorSubtract( to, start, left );
		if ( DotProduct( left, dir ) <= 0 ) {
			return qtrue;		// it's inside the wall
		}
	}
	return qtrue;
}

/*
=================
G_SwapNearMiss

minimods: the swap gun is a bit forgiving. When the beam hit nobody, find the
nearest player it passed within SWAP_HIT_MARGIN units of (their hit box made
that much bigger on every side). Not through walls: the beam has to get that
far, and the player has to be in sight.
=================
*/
static gentity_t *G_SwapNearMiss( gentity_t *ent, vec3_t beamEnd ) {
	gentity_t	*best = NULL;
	float		bestFrac = 1.0f;	// how far along the beam
	vec3_t		beam;
	int			i, j;

	VectorSubtract( beamEnd, muzzle, beam );
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		gentity_t	*p = &g_entities[i];
		float		enter = 0, leave = 1;
		vec3_t		spot;
		trace_t		tr;

		if ( p == ent || !p->inuse || !p->r.linked || !p->takedamage || !p->client
			|| p->client->ps.stats[STAT_HEALTH] <= 0
			|| p->client->ps.powerups[PW_FROZEN] > level.time ) {
			continue;
		}
		// where does the beam go into and out of the bigger box?
		for ( j = 0 ; j < 3 ; j++ ) {
			float	lo = p->r.currentOrigin[j] + p->r.mins[j] - SWAP_HIT_MARGIN - muzzle[j];
			float	hi = p->r.currentOrigin[j] + p->r.maxs[j] + SWAP_HIT_MARGIN - muzzle[j];
			float	a, b;

			if ( beam[j] > -0.001f && beam[j] < 0.001f ) {
				if ( lo > 0 || hi < 0 ) {
					break;		// runs alongside the box
				}
				continue;
			}
			a = lo / beam[j];
			b = hi / beam[j];
			if ( a > b ) {
				float	t = a;
				a = b;
				b = t;
			}
			if ( a > enter ) {
				enter = a;
			}
			if ( b < leave ) {
				leave = b;
			}
		}
		if ( j < 3 || enter > leave || enter >= bestFrac ) {
			continue;
		}
		// can the beam get to the nearest part of the player?
		VectorMA( muzzle, enter, beam, spot );
		for ( j = 0 ; j < 3 ; j++ ) {
			float	lo = p->r.currentOrigin[j] + p->r.mins[j] + 1;
			float	hi = p->r.currentOrigin[j] + p->r.maxs[j] - 1;

			if ( spot[j] < lo ) {
				spot[j] = lo;
			} else if ( spot[j] > hi ) {
				spot[j] = hi;
			}
		}
		if ( G_SwapBlocked( muzzle, spot, ent->s.number ) ) {
			continue;
		}
		best = p;
		bestFrac = enter;
	}
	return best;
}

/*
=================
Rail_Fire

Railgun shot. minimods: the swap gun (WP_SWAP) fires the same shot, but
instead of doing damage swaps places with the first player it hits, and goes
through walls.
=================
*/
static void Rail_Fire (gentity_t *ent, int weapon) {
	vec3_t		end;
#ifdef MISSIONPACK
	vec3_t impactpoint, bouncedir;
#endif
	trace_t		trace;
	gentity_t	*tent;
	gentity_t	*traceEnt;
	int			damage;
	int			i;
	int			hits;
	int			unlinked;
	int			passent;
	gentity_t	*unlinkedEntities[MAX_SWAP_HITS];
	gentity_t	*swapWith = NULL;	// minimods: swap gun target
	trace_t		wall;				// the last wall it went through
	vec3_t		start;
	int			walls = 0;
	int			maxHits = ( weapon == WP_SWAP ) ? MAX_SWAP_HITS : MAX_RAIL_HITS;

	damage = 100 * s_quadFactor;

	VectorMA (muzzle, 8192, forward, end);

	// trace only against the solids, so the railgun will go through people
	unlinked = 0;
	hits = 0;
	passent = ent->s.number;
	VectorCopy( muzzle, start );
	do {
		trap_Trace (&trace, start, NULL, NULL, end, passent, MASK_SHOT );
		if ( weapon == WP_SWAP && walls < MAX_SWAP_WALLS && trace.fraction < 1.0f
			&& ( trace.contents & CONTENTS_SOLID ) && G_SwapThroughWall( &trace, forward, start ) ) {
			wall = trace;
			walls++;
			continue;
		}
		if ( trace.entityNum >= ENTITYNUM_MAX_NORMAL ) {
			break;
		}
		traceEnt = &g_entities[ trace.entityNum ];
		if ( traceEnt->takedamage ) {
#ifdef MISSIONPACK
			if ( traceEnt->client && traceEnt->client->invulnerabilityTime > level.time ) {
				if ( G_InvulnerabilityEffect( traceEnt, forward, trace.endpos, impactpoint, bouncedir ) ) {
					G_BounceProjectile( muzzle, impactpoint, bouncedir, end );
					// snap the endpos to integers to save net bandwidth, but nudged towards the line
					SnapVectorTowards( trace.endpos, muzzle );
					// send railgun beam effect
					tent = G_TempEntity( trace.endpos, EV_RAILTRAIL );
					// set player number for custom colors on the railtrail
					tent->s.clientNum = ent->s.clientNum;
					VectorCopy( muzzle, tent->s.origin2 );
					// move origin a bit to come closer to the drawn gun muzzle
					VectorMA( tent->s.origin2, 4, right, tent->s.origin2 );
					VectorMA( tent->s.origin2, -1, up, tent->s.origin2 );
					tent->s.eventParm = 255;	// don't make the explosion at the end
					//
					VectorCopy( impactpoint, muzzle );
					// the player can hit him/herself with the bounced rail
					passent = ENTITYNUM_NONE;
				}
			}
			else {
				if( LogAccuracyHit( traceEnt, ent ) ) {
					hits++;
				}
				if ( weapon == WP_SWAP ) {
					if ( !swapWith && traceEnt->client && traceEnt->client->ps.stats[STAT_HEALTH] > 0
						&& traceEnt->client->ps.powerups[PW_FROZEN] <= level.time ) {	// frozen: can't be swapped
						swapWith = traceEnt;	// first player hit; swapped below
					}
				} else {
					G_Damage (traceEnt, ent, ent, forward, trace.endpos, damage, 0, MOD_RAILGUN);
				}
			}
#else
				if( LogAccuracyHit( traceEnt, ent ) ) {
					hits++;
				}
				if ( weapon == WP_SWAP ) {
					if ( !swapWith && traceEnt->client && traceEnt->client->ps.stats[STAT_HEALTH] > 0
						&& traceEnt->client->ps.powerups[PW_FROZEN] <= level.time ) {	// frozen: can't be swapped
						swapWith = traceEnt;	// first player hit; swapped below
					}
				} else {
					G_Damage (traceEnt, ent, ent, forward, trace.endpos, damage, 0, MOD_RAILGUN);
				}
#endif
		}
		if ( trace.contents & CONTENTS_SOLID ) {
			break;		// we hit something solid enough to stop the beam
		}
		// unlink this entity, so the next trace will go past it
		trap_UnlinkEntity( traceEnt );
		unlinkedEntities[unlinked] = traceEnt;
		unlinked++;
	} while ( unlinked < maxHits );

	// link back in any entities we unlinked
	for ( i = 0 ; i < unlinked ; i++ ) {
		trap_LinkEntity( unlinkedEntities[i] );
	}

	// minimods: swap gun, now that everyone is linked back in
	if ( weapon == WP_SWAP && !swapWith ) {
		swapWith = G_SwapNearMiss( ent, trace.endpos );
		if ( swapWith && LogAccuracyHit( swapWith, ent ) ) {
			hits++;
		}
	}
	if ( swapWith ) {
		G_SwapPlaces( ent, swapWith );
	}
	if ( walls && trace.fraction == 1.0f ) {
		trace = wall;		// nothing behind that wall: the beam ends on it
	}

	// the final trace endpos will be the terminal point of the rail trail

	// snap the endpos to integers to save net bandwidth, but nudged towards the line
	SnapVectorTowards( trace.endpos, muzzle );

	// send railgun beam effect
	tent = G_TempEntity( trace.endpos, EV_RAILTRAIL );

	// set player number for custom colors on the railtrail
	tent->s.clientNum = ent->s.clientNum;
	tent->s.weapon = weapon;	// minimods: purple trail for the swap gun
	if ( walls ) {
		tent->r.svFlags |= SVF_BROADCAST;	// it ends in another room: still show the shooter
	}

	VectorCopy( muzzle, tent->s.origin2 );
	// move origin a bit to come closer to the drawn gun muzzle
	VectorMA( tent->s.origin2, 4, right, tent->s.origin2 );
	VectorMA( tent->s.origin2, -1, up, tent->s.origin2 );

	// no explosion at end if SURF_NOIMPACT, but still make the trail
	if ( trace.surfaceFlags & SURF_NOIMPACT ) {
		tent->s.eventParm = 255;	// don't make the explosion at the end
	} else {
		tent->s.eventParm = DirToByte( trace.plane.normal );
	}
	tent->s.clientNum = ent->s.clientNum;

	// give the shooter a reward sound if they have made two railgun hits in a row
	if ( hits == 0 ) {
		// complete miss
		ent->client->accurateCount = 0;
	} else {
		// check for "impressive" reward sound
		ent->client->accurateCount += hits;
		if ( ent->client->accurateCount >= 2 ) {
			ent->client->accurateCount -= 2;
			ent->client->ps.persistant[PERS_IMPRESSIVE_COUNT]++;
			// add the sprite over the player's head
			ent->client->ps.eFlags &= ~(EF_AWARD_IMPRESSIVE | EF_AWARD_EXCELLENT | EF_AWARD_GAUNTLET | EF_AWARD_ASSIST | EF_AWARD_DEFEND | EF_AWARD_CAP );
			ent->client->ps.eFlags |= EF_AWARD_IMPRESSIVE;
			ent->client->rewardTime = level.time + REWARD_SPRITE_TIME;
		}
		ent->client->accuracy_hits++;
	}

}

void weapon_railgun_fire (gentity_t *ent) {
	Rail_Fire( ent, WP_RAILGUN );
}

/*
======================================================================

MINE LAUNCHER (minimods)

======================================================================
*/

void Weapon_Mines_Fire (gentity_t *ent) {
	gentity_t	*m;

	// extra vertical velocity, like the grenade launcher
	forward[2] += 0.2f;
	VectorNormalize( forward );

	m = fire_mine( ent, muzzle, forward );
	m->splashDamage *= s_quadFactor;
}

// minimods: smoke launcher: a harmless grenade that goes off on the first thing it
// touches and leaves smoke (G_SpawnSmoke in g_missile.c)
void Weapon_Smoke_Fire (gentity_t *ent) {
	gentity_t	*m;

	// extra vertical velocity, like the grenade launcher
	forward[2] += 0.2f;
	VectorNormalize( forward );

	m = fire_grenade( ent, muzzle, forward );
	m->s.weapon = WP_SMOKE;
	m->s.eFlags &= ~EF_BOUNCE_HALF;		// explodes instead of bouncing
	m->nextthink = level.time + SMOKE_FLY_TIME;
	m->damage = SMOKE_DAMAGE * s_quadFactor;
	m->splashDamage = SMOKE_DAMAGE * s_quadFactor;
}

void Weapon_Swap_Fire (gentity_t *ent) {
	Rail_Fire( ent, WP_SWAP );
}

/*
======================================================================

MIRV LAUNCHER (minimods)

======================================================================
*/

void Weapon_Mirv_Fire (gentity_t *ent) {
	gentity_t	*m;

	m = fire_mirv (ent, muzzle, forward);
	m->damage *= s_quadFactor;
	m->splashDamage *= s_quadFactor;
}


/*
======================================================================

GRAPPLING HOOK

======================================================================
*/

void Weapon_GrapplingHook_Fire (gentity_t *ent)
{
	if (!ent->client->fireHeld && !ent->client->hook)
		fire_grapple (ent, muzzle, forward);

	ent->client->fireHeld = qtrue;
}

void Weapon_HookFree (gentity_t *ent)
{
	ent->parent->client->hook = NULL;
	ent->parent->client->ps.pm_flags &= ~PMF_GRAPPLE_PULL;
	ent->parent->client->ps.stats[STAT_ROPE] = 0;
	G_FreeEntity( ent );
}

/*
===============
G_HookPullPlayer

minimods: the hook holds a player: they are reeled in to whoever threw it, who
can walk and shoot as usual. Returns qfalse if the rope has to go.
===============
*/
static qboolean G_HookPullPlayer( gentity_t *hook ) {
	gentity_t	*caught = hook->enemy;
	gclient_t	*client = caught->client;
	vec3_t		point, dir;
	float		over, in, want, keep;

	if ( !caught->inuse || !caught->r.linked || caught->health <= 0 || client->ps.pm_type != PM_NORMAL ) {
		return qfalse;
	}
	VectorAdd( client->ps.origin, hook->movedir, point );
	if ( Distance( point, hook->r.currentOrigin ) > SWING_TELEPORTED ) {
		return qfalse;		// teleported or swapped away
	}
	G_SetOrigin( hook, point );

	VectorSubtract( hook->parent->client->ps.origin, point, dir );
	over = VectorNormalize( dir ) - SWING_REEL_NEAR;
	if ( over > 0 ) {
		// straight to you: what they do sideways fades away
		in = DotProduct( client->ps.velocity, dir );
		keep = 1 - 4 * ( level.time - level.previousTime ) * 0.001f;
		VectorMA( client->ps.velocity, -in, dir, client->ps.velocity );
		VectorScale( client->ps.velocity, keep > 0 ? keep : 0, client->ps.velocity );
		want = over * 10;		// softly at the end
		if ( want > SWING_REEL ) {
			want = SWING_REEL;
		}
		VectorMA( client->ps.velocity, in > want ? in : want, dir, client->ps.velocity );
		if ( client->ps.groundEntityNum != ENTITYNUM_NONE && over > 60 && client->ps.velocity[2] < SWING_REEL_LIFT ) {
			client->ps.velocity[2] = SWING_REEL_LIFT;		// over steps, and no running away
		}
		if ( client->ps.pm_time < 100 || !( client->ps.pm_flags & PMF_TIME_KNOCKBACK ) ) {	// no floor friction for a moment
			client->ps.pm_time = 100;
			client->ps.pm_flags |= PMF_TIME_KNOCKBACK;
		}
	}
	return qtrue;
}

// minimods: every frame while it holds on
void Weapon_HookThink (gentity_t *ent)
{
	if ( ent->enemy && ent->enemy->client ) {
		if ( !G_HookPullPlayer( ent ) ) {
			Weapon_HookFree( ent );
			return;
		}
		trap_LinkEntity( ent );
	} else if ( ent->enemy ) {		// on something that moves
		vec3_t	v;

		if ( !ent->enemy->inuse || !ent->enemy->r.linked ) {
			Weapon_HookFree( ent );
			return;
		}
		VectorAdd( ent->enemy->r.currentOrigin, ent->movedir, v );
		G_SetOrigin( ent, v );
		trap_LinkEntity( ent );
	}
	VectorCopy( ent->r.currentOrigin, ent->parent->client->ps.grapplePoint );
	ent->nextthink = level.time + 1;
}

/*
======================================================================

LIGHTNING GUN

======================================================================
*/

void Weapon_LightningFire( gentity_t *ent ) {
	trace_t		tr;
	vec3_t		end;
#ifdef MISSIONPACK
	vec3_t impactpoint, bouncedir;
#endif
	gentity_t	*traceEnt, *tent;
	int			damage, i, passent;

	damage = 8 * s_quadFactor;

	passent = ent->s.number;
	for (i = 0; i < 10; i++) {
		VectorMA( muzzle, LIGHTNING_RANGE, forward, end );

		trap_Trace( &tr, muzzle, NULL, NULL, end, passent, MASK_SHOT );

#ifdef MISSIONPACK
		// if not the first trace (the lightning bounced of an invulnerability sphere)
		if (i) {
			// add bounced off lightning bolt temp entity
			// the first lightning bolt is a cgame only visual
			//
			tent = G_TempEntity( muzzle, EV_LIGHTNINGBOLT );
			VectorCopy( tr.endpos, end );
			SnapVector( end );
			VectorCopy( end, tent->s.origin2 );
		}
#endif
		if ( tr.entityNum == ENTITYNUM_NONE ) {
			return;
		}

		traceEnt = &g_entities[ tr.entityNum ];

		if ( tr.entityNum == ENTITYNUM_WORLD ) {
			G_BreakShot( tr.endpos, forward, ent, s_quadFactor > 1 ? BREAK_QUAD : 1 );	// minimods: the map breaks
		}

		if ( traceEnt->takedamage) {
#ifdef MISSIONPACK
			if ( traceEnt->client && traceEnt->client->invulnerabilityTime > level.time ) {
				if (G_InvulnerabilityEffect( traceEnt, forward, tr.endpos, impactpoint, bouncedir )) {
					G_BounceProjectile( muzzle, impactpoint, bouncedir, end );
					VectorCopy( impactpoint, muzzle );
					VectorSubtract( end, impactpoint, forward );
					VectorNormalize(forward);
					// the player can hit him/herself with the bounced lightning
					passent = ENTITYNUM_NONE;
				}
				else {
					VectorCopy( tr.endpos, muzzle );
					passent = traceEnt->s.number;
				}
				continue;
			}
#endif
			if( LogAccuracyHit( traceEnt, ent ) ) {
				ent->client->accuracy_hits++;
			}
			G_Damage( traceEnt, ent, ent, forward, tr.endpos, damage, 0, MOD_LIGHTNING);
		}

		if ( traceEnt->takedamage && traceEnt->client ) {
			tent = G_TempEntity( tr.endpos, EV_MISSILE_HIT );
			tent->s.otherEntityNum = traceEnt->s.number;
			tent->s.eventParm = DirToByte( tr.plane.normal );
			tent->s.weapon = ent->s.weapon;
		} else if ( !( tr.surfaceFlags & SURF_NOIMPACT ) ) {
			tent = G_TempEntity( tr.endpos, EV_MISSILE_MISS );
			tent->s.eventParm = DirToByte( tr.plane.normal );
		}

		break;
	}
}

#ifdef MISSIONPACK
/*
======================================================================

NAILGUN

======================================================================
*/

void Weapon_Nailgun_Fire (gentity_t *ent) {
	gentity_t	*m;
	int			count;

	for( count = 0; count < NUM_NAILSHOTS; count++ ) {
		m = fire_nail (ent, muzzle, forward, right, up );
		m->damage *= s_quadFactor;
		m->splashDamage *= s_quadFactor;
	}

//	VectorAdd( m->s.pos.trDelta, ent->client->ps.velocity, m->s.pos.trDelta );	// "real" physics
}


/*
======================================================================

PROXIMITY MINE LAUNCHER

======================================================================
*/

void weapon_proxlauncher_fire (gentity_t *ent) {
	gentity_t	*m;

	// extra vertical velocity
	forward[2] += 0.2f;
	VectorNormalize( forward );

	m = fire_prox (ent, muzzle, forward);
	m->damage *= s_quadFactor;
	m->splashDamage *= s_quadFactor;

//	VectorAdd( m->s.pos.trDelta, ent->client->ps.velocity, m->s.pos.trDelta );	// "real" physics
}

#endif

//======================================================================


/*
===============
LogAccuracyHit
===============
*/
qboolean LogAccuracyHit( gentity_t *target, gentity_t *attacker ) {
	if( !target->takedamage ) {
		return qfalse;
	}

	if ( target == attacker ) {
		return qfalse;
	}

	if( !target->client ) {
		return qfalse;
	}

	if( !attacker->client ) {
		return qfalse;
	}

	if( target->client->ps.stats[STAT_HEALTH] <= 0 ) {
		return qfalse;
	}

	if ( OnSameTeam( target, attacker ) ) {
		return qfalse;
	}

	return qtrue;
}


/*
===============
CalcMuzzlePoint

set muzzle location relative to pivoting eye
===============
*/
void CalcMuzzlePoint ( gentity_t *ent, vec3_t forward, vec3_t right, vec3_t up, vec3_t muzzlePoint ) {
	VectorCopy( ent->s.pos.trBase, muzzlePoint );
	muzzlePoint[2] += ent->client->ps.viewheight;
	VectorMA( muzzlePoint, 14, forward, muzzlePoint );
	// snap to integer coordinates for more efficient network bandwidth usage
	SnapVector( muzzlePoint );
}

/*
===============
CalcMuzzlePointOrigin

set muzzle location relative to pivoting eye
===============
*/
void CalcMuzzlePointOrigin ( gentity_t *ent, vec3_t origin, vec3_t forward, vec3_t right, vec3_t up, vec3_t muzzlePoint ) {
	VectorCopy( ent->s.pos.trBase, muzzlePoint );
	muzzlePoint[2] += ent->client->ps.viewheight;
	VectorMA( muzzlePoint, 14, forward, muzzlePoint );
	// snap to integer coordinates for more efficient network bandwidth usage
	SnapVector( muzzlePoint );
}



/*
===============
FireWeapon
===============
*/
void FireWeapon( gentity_t *ent ) {
	if (ent->client->ps.powerups[PW_QUAD] ) {
		s_quadFactor = g_quadfactor.value;
	} else {
		s_quadFactor = 1;
	}
#ifdef MISSIONPACK
	if( ent->client->persistantPowerup && ent->client->persistantPowerup->item && ent->client->persistantPowerup->item->giTag == PW_DOUBLER ) {
		s_quadFactor *= 2;
	}
#endif

	// track shots taken for accuracy tracking.  Grapple is not a weapon and gauntet is just not tracked
	if( ent->s.weapon != WP_GRAPPLING_HOOK && ent->s.weapon != WP_GAUNTLET ) {
#ifdef MISSIONPACK
		if( ent->s.weapon == WP_NAILGUN ) {
			ent->client->accuracy_shots += NUM_NAILSHOTS;
		} else {
			ent->client->accuracy_shots++;
		}
#else
		ent->client->accuracy_shots++;
#endif
	}

	// set aiming directions
	AngleVectors (ent->client->ps.viewangles, forward, right, up);

	CalcMuzzlePointOrigin ( ent, ent->client->oldOrigin, forward, right, up, muzzle );

	// fire the specific weapon
	switch( ent->s.weapon ) {
	case WP_GAUNTLET:
		Weapon_Gauntlet( ent );
		break;
	case WP_LIGHTNING:
		Weapon_LightningFire( ent );
		break;
	case WP_SHOTGUN:
		weapon_supershotgun_fire( ent );
		break;
	case WP_MACHINEGUN:
		if ( g_gametype.integer != GT_TEAM ) {
			Bullet_Fire( ent, MACHINEGUN_SPREAD, MACHINEGUN_DAMAGE, MOD_MACHINEGUN );
		} else {
			Bullet_Fire( ent, MACHINEGUN_SPREAD, MACHINEGUN_TEAM_DAMAGE, MOD_MACHINEGUN );
		}
		break;
	case WP_GRENADE_LAUNCHER:
		weapon_grenadelauncher_fire( ent );
		break;
	case WP_ROCKET_LAUNCHER:
		Weapon_RocketLauncher_Fire( ent );
		break;
	case WP_PLASMAGUN:
		Weapon_Plasmagun_Fire( ent );
		break;
	case WP_RAILGUN:
		weapon_railgun_fire( ent );
		break;
	case WP_BFG:
		BFG_Fire( ent );
		break;
	case WP_GRAPPLING_HOOK:
		Weapon_GrapplingHook_Fire( ent );
		break;
	case WP_MINES:
		Weapon_Mines_Fire( ent );
		break;
	case WP_SMOKE:
		Weapon_Smoke_Fire( ent );
		break;
	case WP_FREEZE:
		Weapon_Freeze_Fire( ent );
		break;
	case WP_SWAP:
		Weapon_Swap_Fire( ent );
		break;
	case WP_MIRV:
		Weapon_Mirv_Fire( ent );
		break;
#ifdef MISSIONPACK
	case WP_NAILGUN:
		Weapon_Nailgun_Fire( ent );
		break;
	case WP_PROX_LAUNCHER:
		weapon_proxlauncher_fire( ent );
		break;
	case WP_CHAINGUN:
		Bullet_Fire( ent, CHAINGUN_SPREAD, CHAINGUN_DAMAGE, MOD_CHAINGUN );
		break;
#endif
	default:
// FIXME		G_Error( "Bad ent->s.weapon" );
		break;
	}
}


#ifdef MISSIONPACK

/*
===============
KamikazeRadiusDamage
===============
*/
static void KamikazeRadiusDamage( vec3_t origin, gentity_t *attacker, float damage, float radius ) {
	float		dist;
	gentity_t	*ent;
	int			entityList[MAX_GENTITIES];
	int			numListedEntities;
	vec3_t		mins, maxs;
	vec3_t		v;
	vec3_t		dir;
	int			i, e;

	if ( radius < 1 ) {
		radius = 1;
	}

	for ( i = 0 ; i < 3 ; i++ ) {
		mins[i] = origin[i] - radius;
		maxs[i] = origin[i] + radius;
	}

	numListedEntities = trap_EntitiesInBox( mins, maxs, entityList, MAX_GENTITIES );

	for ( e = 0 ; e < numListedEntities ; e++ ) {
		ent = &g_entities[entityList[ e ]];

		if (!ent->takedamage) {
			continue;
		}

		// don't hit things we have already hit
		if( ent->kamikazeTime > level.time ) {
			continue;
		}

		// find the distance from the edge of the bounding box
		for ( i = 0 ; i < 3 ; i++ ) {
			if ( origin[i] < ent->r.absmin[i] ) {
				v[i] = ent->r.absmin[i] - origin[i];
			} else if ( origin[i] > ent->r.absmax[i] ) {
				v[i] = origin[i] - ent->r.absmax[i];
			} else {
				v[i] = 0;
			}
		}

		dist = VectorLength( v );
		if ( dist >= radius ) {
			continue;
		}

//		if( CanDamage (ent, origin) ) {
			VectorSubtract (ent->r.currentOrigin, origin, dir);
			// push the center of mass higher than the origin so players
			// get knocked into the air more
			dir[2] += 24;
			G_Damage( ent, NULL, attacker, dir, origin, damage, DAMAGE_RADIUS|DAMAGE_NO_TEAM_PROTECTION, MOD_KAMIKAZE );
			ent->kamikazeTime = level.time + 3000;
//		}
	}
}

/*
===============
KamikazeShockWave
===============
*/
static void KamikazeShockWave( vec3_t origin, gentity_t *attacker, float damage, float push, float radius ) {
	float		dist;
	gentity_t	*ent;
	int			entityList[MAX_GENTITIES];
	int			numListedEntities;
	vec3_t		mins, maxs;
	vec3_t		v;
	vec3_t		dir;
	int			i, e;

	if ( radius < 1 )
		radius = 1;

	for ( i = 0 ; i < 3 ; i++ ) {
		mins[i] = origin[i] - radius;
		maxs[i] = origin[i] + radius;
	}

	numListedEntities = trap_EntitiesInBox( mins, maxs, entityList, MAX_GENTITIES );

	for ( e = 0 ; e < numListedEntities ; e++ ) {
		ent = &g_entities[entityList[ e ]];

		// don't hit things we have already hit
		if( ent->kamikazeShockTime > level.time ) {
			continue;
		}

		// find the distance from the edge of the bounding box
		for ( i = 0 ; i < 3 ; i++ ) {
			if ( origin[i] < ent->r.absmin[i] ) {
				v[i] = ent->r.absmin[i] - origin[i];
			} else if ( origin[i] > ent->r.absmax[i] ) {
				v[i] = origin[i] - ent->r.absmax[i];
			} else {
				v[i] = 0;
			}
		}

		dist = VectorLength( v );
		if ( dist >= radius ) {
			continue;
		}

//		if( CanDamage (ent, origin) ) {
			VectorSubtract (ent->r.currentOrigin, origin, dir);
			dir[2] += 24;
			G_Damage( ent, NULL, attacker, dir, origin, damage, DAMAGE_RADIUS|DAMAGE_NO_TEAM_PROTECTION, MOD_KAMIKAZE );
			//
			dir[2] = 0;
			VectorNormalize(dir);
			if ( ent->client ) {
				ent->client->ps.velocity[0] = dir[0] * push;
				ent->client->ps.velocity[1] = dir[1] * push;
				ent->client->ps.velocity[2] = 100;
			}
			ent->kamikazeShockTime = level.time + 3000;
//		}
	}
}

/*
===============
KamikazeDamage
===============
*/
static void KamikazeDamage( gentity_t *self ) {
	int i;
	float t;
	gentity_t *ent;
	vec3_t newangles;

	self->count += 100;

	if (self->count >= KAMI_SHOCKWAVE_STARTTIME) {
		// shockwave push back
		t = self->count - KAMI_SHOCKWAVE_STARTTIME;
		KamikazeShockWave(self->s.pos.trBase, self->activator, 25, 400,	(int) (float) t * KAMI_SHOCKWAVE_MAXRADIUS / (KAMI_SHOCKWAVE_ENDTIME - KAMI_SHOCKWAVE_STARTTIME) );
	}
	//
	if (self->count >= KAMI_EXPLODE_STARTTIME) {
		// do our damage
		t = self->count - KAMI_EXPLODE_STARTTIME;
		KamikazeRadiusDamage( self->s.pos.trBase, self->activator, 400,	(int) (float) t * KAMI_BOOMSPHERE_MAXRADIUS / (KAMI_IMPLODE_STARTTIME - KAMI_EXPLODE_STARTTIME) );
	}

	// either cycle or kill self
	if( self->count >= KAMI_SHOCKWAVE_ENDTIME ) {
		G_FreeEntity( self );
		return;
	}
	self->nextthink = level.time + 100;

	// add earth quake effect
	newangles[0] = crandom() * 2;
	newangles[1] = crandom() * 2;
	newangles[2] = 0;
	for (i = 0; i < MAX_CLIENTS; i++)
	{
		ent = &g_entities[i];
		if (!ent->inuse)
			continue;
		if (!ent->client)
			continue;

		if (ent->client->ps.groundEntityNum != ENTITYNUM_NONE) {
			ent->client->ps.velocity[0] += crandom() * 120;
			ent->client->ps.velocity[1] += crandom() * 120;
			ent->client->ps.velocity[2] = 30 + random() * 25;
		}

		ent->client->ps.delta_angles[0] += ANGLE2SHORT(newangles[0] - self->movedir[0]);
		ent->client->ps.delta_angles[1] += ANGLE2SHORT(newangles[1] - self->movedir[1]);
		ent->client->ps.delta_angles[2] += ANGLE2SHORT(newangles[2] - self->movedir[2]);
	}
	VectorCopy(newangles, self->movedir);
}

/*
===============
G_StartKamikaze
===============
*/
void G_StartKamikaze( gentity_t *ent ) {
	gentity_t	*explosion;
	gentity_t	*te;
	vec3_t		snapped;

	// start up the explosion logic
	explosion = G_Spawn();

	explosion->s.eType = ET_EVENTS + EV_KAMIKAZE;
	explosion->eventTime = level.time;

	if ( ent->client ) {
		VectorCopy( ent->s.pos.trBase, snapped );
	}
	else {
		VectorCopy( ent->activator->s.pos.trBase, snapped );
	}
	SnapVector( snapped );		// save network bandwidth
	G_SetOrigin( explosion, snapped );

	explosion->classname = "kamikaze";
	explosion->s.pos.trType = TR_STATIONARY;

	explosion->kamikazeTime = level.time;

	explosion->think = KamikazeDamage;
	explosion->nextthink = level.time + 100;
	explosion->count = 0;
	VectorClear(explosion->movedir);

	trap_LinkEntity( explosion );

	if (ent->client) {
		//
		explosion->activator = ent;
		//
		ent->s.eFlags &= ~EF_KAMIKAZE;
		// nuke the guy that used it
		G_Damage( ent, ent, ent, NULL, NULL, 100000, DAMAGE_NO_PROTECTION, MOD_KAMIKAZE );
	}
	else {
		if ( !strcmp(ent->activator->classname, "bodyque") ) {
			explosion->activator = &g_entities[ent->activator->r.ownerNum];
		}
		else {
			explosion->activator = ent->activator;
		}
	}

	// play global sound at all clients
	te = G_TempEntity(snapped, EV_GLOBAL_TEAM_SOUND );
	te->r.svFlags |= SVF_BROADCAST;
	te->s.eventParm = GTS_KAMIKAZE;
}
#endif
