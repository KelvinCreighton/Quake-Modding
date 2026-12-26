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
#include "g_local.h"

#define	MISSILE_PRESTEP_TIME	50

static void G_MirvRelease( gentity_t *ent, vec3_t origin, vec3_t normal );	// minimods
static void G_MineLand( gentity_t *ent );	// minimods

/*
================
G_BounceMissile

================
*/
void G_BounceMissile( gentity_t *ent, trace_t *trace ) {
	vec3_t	velocity;
	float	dot;
	int		hitTime;

	// reflect the velocity on the trace plane
	hitTime = level.previousTime + ( level.time - level.previousTime ) * trace->fraction;
	BG_EvaluateTrajectoryDelta( &ent->s.pos, hitTime, velocity );
	dot = DotProduct( velocity, trace->plane.normal );
	VectorMA( velocity, -2*dot, trace->plane.normal, ent->s.pos.trDelta );

	if ( ent->s.eFlags & EF_BOUNCE_HALF ) {
		VectorScale( ent->s.pos.trDelta, 0.65, ent->s.pos.trDelta );
		// check for stop
		if ( trace->plane.normal[2] > 0.2 && VectorLength( ent->s.pos.trDelta ) < 40 ) {
			G_SetOrigin( ent, trace->endpos );
			ent->s.time = level.time / 4;
			return;
		}
	}

	VectorAdd( ent->r.currentOrigin, trace->plane.normal, ent->r.currentOrigin);
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trTime = level.time;
}


/*
================
G_SpawnSmoke

minimods: a cloud of smoke for SMOKE_TIME. It's only something to look at (and
to hide in): the clients draw it, see cg_smoke.c. Bots can't see through it.
================
*/
static void G_SpawnSmoke( vec3_t origin ) {
	gentity_t	*smoke;

	smoke = G_Spawn();
	smoke->classname = "smoke";
	smoke->s.eType = ET_SMOKE;
	smoke->s.time = level.time;
	smoke->think = G_FreeEntity;
	smoke->nextthink = level.time + SMOKE_TIME;
	// as big as the cloud, so it's sent to everyone who can see any part of it
	VectorSet( smoke->r.mins, -SMOKE_RADIUS, -SMOKE_RADIUS, -SMOKE_RADIUS );
	VectorSet( smoke->r.maxs, SMOKE_RADIUS, SMOKE_RADIUS, SMOKE_RADIUS );
	G_SetOrigin( smoke, origin );
	trap_LinkEntity( smoke );
	level.smokeUntil = level.time + SMOKE_TIME;
}

/*
================
G_SmokeBetween

minimods: is there enough smoke between two points to hide one from the other?
================
*/
qboolean G_SmokeBetween( const vec3_t a, const vec3_t b ) {
	int		i;

	if ( level.time >= level.smokeUntil ) {
		return qfalse;
	}
	if ( Distance( a, b ) < 100 ) {
		return qfalse;		// close enough to see each other in it
	}
	for ( i = MAX_CLIENTS ; i < level.num_entities ; i++ ) {
		gentity_t	*e = &g_entities[i];
		vec3_t		ab, ac, nearest;
		float		len2, f;

		if ( !e->inuse || e->s.eType != ET_SMOKE || level.time < e->s.time + SMOKE_GROW_TIME
			|| level.time > e->s.time + SMOKE_TIME - SMOKE_FADE_TIME ) {
			continue;		// not thick enough yet, or any more
		}
		// how close does the line get to the middle of the cloud?
		VectorSubtract( b, a, ab );
		VectorSubtract( e->r.currentOrigin, a, ac );
		len2 = DotProduct( ab, ab );
		f = DotProduct( ac, ab ) / len2;
		if ( f < 0 ) {
			f = 0;
		} else if ( f > 1 ) {
			f = 1;
		}
		VectorMA( a, f, ab, nearest );
		if ( Distance( nearest, e->r.currentOrigin ) < SMOKE_RADIUS * 0.75f ) {
			return qtrue;
		}
	}
	return qfalse;
}

// minimods: a missile exploded, the map breaks
static void G_MissileBreak( gentity_t *ent ) {
	float	percent;

	switch ( ent->s.weapon ) {
	case WP_ROCKET_LAUNCHER:	percent = ROCKET_BREAK; break;
	case WP_MINES:				percent = MINE_BREAK; break;
	case WP_BFG:				percent = BFG_BREAK; break;
	case WP_MIRV:				percent = ent->s.generic1 ? MIRV_MINI_BREAK : MIRV_BREAK; break;
	default:					return;
	}
	G_BreakBlast( ent->r.currentOrigin, ent->parent, percent );
}

/*
================
G_ExplodeMissile

Explode a missile without an impact
================
*/
void G_ExplodeMissile( gentity_t *ent ) {
	vec3_t		dir;
	vec3_t		origin;

	BG_EvaluateTrajectory( &ent->s.pos, level.time, origin );
	SnapVector( origin );
	G_SetOrigin( ent, origin );

	// we don't have a valid direction, so just point straight up
	dir[0] = dir[1] = 0;
	dir[2] = 1;

	ent->s.eType = ET_GENERAL;
	G_AddEvent( ent, EV_MISSILE_MISS, DirToByte( dir ) );

	ent->freeAfterEvent = qtrue;

	if ( ent->s.weapon == WP_SMOKE ) {
		G_SpawnSmoke( ent->r.currentOrigin );	// minimods
	}

	// splash damage
	if ( ent->splashDamage ) {
		if( G_RadiusDamage( ent->r.currentOrigin, ent->parent, ent->splashDamage, ent->splashRadius, ent
			, ent->splashMethodOfDeath ) ) {
			if ( ent->r.ownerNum < MAX_CLIENTS && g_entities[ent->r.ownerNum].client ) {	// minimods: guard
				g_entities[ent->r.ownerNum].client->accuracy_hits++;
			}
		}
	}

	G_MissileBreak( ent );
	trap_LinkEntity( ent );
}


#ifdef MISSIONPACK
/*
================
ProximityMine_Explode
================
*/
static void ProximityMine_Explode( gentity_t *mine ) {
	G_ExplodeMissile( mine );
	// if the prox mine has a trigger free it
	if (mine->activator) {
		G_FreeEntity(mine->activator);
		mine->activator = NULL;
	}
}

/*
================
ProximityMine_Die
================
*/
static void ProximityMine_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	ent->think = ProximityMine_Explode;
	ent->nextthink = level.time + 1;
}

/*
================
ProximityMine_Trigger
================
*/
void ProximityMine_Trigger( gentity_t *trigger, gentity_t *other, trace_t *trace ) {
	vec3_t		v;
	gentity_t	*mine;

	if( !other->client ) {
		return;
	}

	// trigger is a cube, do a distance test now to act as if it's a sphere
	VectorSubtract( trigger->s.pos.trBase, other->s.pos.trBase, v );
	if( VectorLength( v ) > trigger->parent->splashRadius ) {
		return;
	}


	if ( g_gametype.integer >= GT_TEAM ) {
		// don't trigger same team mines
		if (trigger->parent->s.generic1 == other->client->sess.sessionTeam) {
			return;
		}
	}

	// ok, now check for ability to damage so we don't get triggered through walls, closed doors, etc...
	if( !CanDamage( other, trigger->s.pos.trBase ) ) {
		return;
	}

	// trigger the mine!
	mine = trigger->parent;
	mine->s.loopSound = 0;
	G_AddEvent( mine, EV_PROXIMITY_MINE_TRIGGER, 0 );
	mine->nextthink = level.time + 500;

	G_FreeEntity( trigger );
}

/*
================
ProximityMine_Activate
================
*/
static void ProximityMine_Activate( gentity_t *ent ) {
	gentity_t	*trigger;
	float		r;

	ent->think = ProximityMine_Explode;
	ent->nextthink = level.time + g_proxMineTimeout.integer;

	ent->takedamage = qtrue;
	ent->health = 1;
	ent->die = ProximityMine_Die;

	ent->s.loopSound = G_SoundIndex( "sound/weapons/proxmine/wstbtick.wav" );

	// build the proximity trigger
	trigger = G_Spawn ();

	trigger->classname = "proxmine_trigger";

	r = ent->splashRadius;
	VectorSet( trigger->r.mins, -r, -r, -r );
	VectorSet( trigger->r.maxs, r, r, r );

	G_SetOrigin( trigger, ent->s.pos.trBase );

	trigger->parent = ent;
	trigger->r.contents = CONTENTS_TRIGGER;
	trigger->touch = ProximityMine_Trigger;

	trap_LinkEntity (trigger);

	// set pointer to trigger so the entity can be freed when the mine explodes
	ent->activator = trigger;
}

/*
================
ProximityMine_ExplodeOnPlayer
================
*/
static void ProximityMine_ExplodeOnPlayer( gentity_t *mine ) {
	gentity_t	*player;

	player = mine->enemy;
	player->client->ps.eFlags &= ~EF_TICKING;

	if ( player->client->invulnerabilityTime > level.time ) {
		G_Damage( player, mine->parent, mine->parent, vec3_origin, mine->s.origin, 1000, DAMAGE_NO_KNOCKBACK, MOD_JUICED );
		player->client->invulnerabilityTime = 0;
		G_TempEntity( player->client->ps.origin, EV_JUICED );
	}
	else {
		G_SetOrigin( mine, player->s.pos.trBase );
		// make sure the explosion gets to the client
		mine->r.svFlags &= ~SVF_NOCLIENT;
		mine->splashMethodOfDeath = MOD_PROXIMITY_MINE;
		G_ExplodeMissile( mine );
	}
}

/*
================
ProximityMine_Player
================
*/
static void ProximityMine_Player( gentity_t *mine, gentity_t *player ) {
	if( mine->s.eFlags & EF_NODRAW ) {
		return;
	}

	G_AddEvent( mine, EV_PROXIMITY_MINE_STICK, 0 );

	if( player->s.eFlags & EF_TICKING ) {
		player->activator->splashDamage += mine->splashDamage;
		player->activator->splashRadius *= 1.50;
		mine->think = G_FreeEntity;
		mine->nextthink = level.time;
		return;
	}

	player->client->ps.eFlags |= EF_TICKING;
	player->activator = mine;

	mine->s.eFlags |= EF_NODRAW;
	mine->r.svFlags |= SVF_NOCLIENT;
	mine->s.pos.trType = TR_LINEAR;
	VectorClear( mine->s.pos.trDelta );

	mine->enemy = player;
	mine->think = ProximityMine_ExplodeOnPlayer;
	if ( player->client->invulnerabilityTime > level.time ) {
		mine->nextthink = level.time + 2 * 1000;
	}
	else {
		mine->nextthink = level.time + 10 * 1000;
	}
}
#endif

/*
================
G_RopeLength

minimods: a bit shorter than the distance to the hook, and if that hangs
overhead, short enough to swing under it without touching the floor
================
*/
static int G_RopeLength( gentity_t *player, const vec3_t hook ) {
	vec3_t	down;
	trace_t	tr;
	float	dist, len, clear;

	dist = Distance( hook, player->client->ps.origin );
	len = dist * SWING_SHORTEN;

	VectorCopy( player->client->ps.origin, down );
	down[2] -= 1000;
	trap_Trace( &tr, player->client->ps.origin, player->r.mins, player->r.maxs, down, player->s.number, MASK_PLAYERSOLID );
	clear = hook[2] - tr.endpos[2] - SWING_CLEAR;
	if ( tr.fraction < 1.0f && clear < len && clear > dist * 0.5f ) {
		len = clear;
	}
	return len;
}

/*
================
G_MissileImpact
================
*/
void G_MissileImpact( gentity_t *ent, trace_t *trace ) {
	gentity_t		*other;
	qboolean		hitClient = qfalse;
#ifdef MISSIONPACK
	vec3_t			forward, impactpoint, bouncedir;
	int				eFlags;
#endif
	other = &g_entities[trace->entityNum];

	// minimods: a mine sticks where it first hits the world (floor, wall or
	// ceiling) and becomes a land mine there
	if ( ent->s.weapon == WP_MINES && !ent->takedamage && !other->takedamage ) {
		vec3_t	spot;

		VectorMA( trace->endpos, 5, trace->plane.normal, spot );	// just off the surface (clear of its hitbox)
		G_SetOrigin( ent, spot );
		VectorCopy( trace->plane.normal, ent->pos1 );	// for G_MineHatch
		ent->s.eFlags &= ~( EF_BOUNCE | EF_BOUNCE_HALF );
		G_AddEvent( ent, EV_GRENADE_BOUNCE, 0 );
		G_MineLand( ent );
		trap_LinkEntity( ent );
		return;
	}

	// check for bounce
	// minimods: mines in flight bounce off players instead of going off
	if ( ( !other->takedamage || ent->s.weapon == WP_MINES ) &&
		( ent->s.eFlags & ( EF_BOUNCE | EF_BOUNCE_HALF ) ) ) {
		G_BounceMissile( ent, trace );
		G_AddEvent( ent, EV_GRENADE_BOUNCE, 0 );
		return;
	}

#ifdef MISSIONPACK
	if ( other->takedamage ) {
		if ( ent->s.weapon != WP_PROX_LAUNCHER ) {
			if ( other->client && other->client->invulnerabilityTime > level.time ) {
				//
				VectorCopy( ent->s.pos.trDelta, forward );
				VectorNormalize( forward );
				if (G_InvulnerabilityEffect( other, forward, ent->s.pos.trBase, impactpoint, bouncedir )) {
					VectorCopy( bouncedir, trace->plane.normal );
					eFlags = ent->s.eFlags & EF_BOUNCE_HALF;
					ent->s.eFlags &= ~EF_BOUNCE_HALF;
					G_BounceMissile( ent, trace );
					ent->s.eFlags |= eFlags;
				}
				ent->target_ent = other;
				return;
			}
		}
	}
#endif
	// impact damage
	if (other->takedamage) {
		// FIXME: wrong damage direction?
		if ( ent->damage ) {
			vec3_t	velocity;

			if( LogAccuracyHit( other, &g_entities[ent->r.ownerNum] ) ) {
				g_entities[ent->r.ownerNum].client->accuracy_hits++;
				hitClient = qtrue;
			}
			BG_EvaluateTrajectoryDelta( &ent->s.pos, level.time, velocity );
			if ( VectorLength( velocity ) == 0 ) {
				velocity[2] = 1;	// stepped on a grenade
			}
			G_Damage (other, ent, &g_entities[ent->r.ownerNum], velocity,
				ent->s.origin, ent->damage, 
				0, ent->methodOfDeath);
		}
	}

#ifdef MISSIONPACK
	if( ent->s.weapon == WP_PROX_LAUNCHER ) {
		if( ent->s.pos.trType != TR_GRAVITY ) {
			return;
		}

		// if it's a player, stick it on to them (flag them and remove this entity)
		if( other->s.eType == ET_PLAYER && other->health > 0 ) {
			ProximityMine_Player( ent, other );
			return;
		}

		SnapVectorTowards( trace->endpos, ent->s.pos.trBase );
		G_SetOrigin( ent, trace->endpos );
		ent->s.pos.trType = TR_STATIONARY;
		VectorClear( ent->s.pos.trDelta );

		G_AddEvent( ent, EV_PROXIMITY_MINE_STICK, trace->surfaceFlags );

		ent->think = ProximityMine_Activate;
		ent->nextthink = level.time + 2000;

		vectoangles( trace->plane.normal, ent->s.angles );
		ent->s.angles[0] += 90;

		// link the prox mine to the other entity
		ent->enemy = other;
		ent->die = ProximityMine_Die;
		VectorCopy(trace->plane.normal, ent->movedir);
		VectorSet(ent->r.mins, -4, -4, -4);
		VectorSet(ent->r.maxs, 4, 4, 4);
		trap_LinkEntity(ent);

		return;
	}
#endif

	// minimods: the swing grapple holds on here
	if (!strcmp(ent->classname, "hook")) {
		gclient_t	*client = ent->parent->client;
		vec3_t		v;

		VectorCopy( trace->endpos, v );
		SnapVectorTowards( v, ent->s.pos.trBase );	// save net bandwidth
		ent->s.eType = ET_GRAPPLE;
		VectorCopy( trace->plane.normal, ent->s.angles2 );	// for the web on the wall
		G_SetOrigin( ent, v );

		// on something that moves: go along with it
		ent->enemy = NULL;
		if ( other->s.eType == ET_MOVER ) {
			ent->enemy = other;
			VectorSubtract( v, other->r.currentOrigin, ent->movedir );
		} else if ( other->client ) {
			// on a player: the rope ties the two of you together
			ent->enemy = other;
			VectorSet( ent->movedir, 0, 0, SWING_PLAYER_HEIGHT );
			VectorAdd( other->client->ps.origin, ent->movedir, v );
			G_SetOrigin( ent, v );
			VectorClear( ent->s.angles2 );				// no web
			ent->s.generic1 = other->s.number + 1;		// so clients draw the rope right up to them
		}
		ent->think = Weapon_HookThink;
		ent->nextthink = level.time + 1;

		VectorCopy( v, client->ps.grapplePoint );
		if ( !ent->s.generic1 ) {		// a caught player comes to you instead (G_HookPullPlayer)
			client->ps.pm_flags |= PMF_GRAPPLE_PULL;
			client->ps.stats[STAT_ROPE] = G_RopeLength( ent->parent, v );
		}

		trap_LinkEntity( ent );
		return;
	}

	if ( ent->s.weapon == WP_MIRV && !ent->s.generic1 ) {
		G_MirvRelease( ent, trace->endpos, trace->plane.normal );	// minimods: hit something
	}

	// is it cheaper in bandwidth to just remove this ent and create a new
	// one, rather than changing the missile into the explosion?

	if ( other->takedamage && other->client ) {
		G_AddEvent( ent, EV_MISSILE_HIT, DirToByte( trace->plane.normal ) );
		ent->s.otherEntityNum = other->s.number;
	} else if( trace->surfaceFlags & SURF_METALSTEPS ) {
		G_AddEvent( ent, EV_MISSILE_MISS_METAL, DirToByte( trace->plane.normal ) );
	} else {
		G_AddEvent( ent, EV_MISSILE_MISS, DirToByte( trace->plane.normal ) );
	}

	ent->freeAfterEvent = qtrue;

	// change over to a normal entity right at the point of impact
	ent->s.eType = ET_GENERAL;

	SnapVectorTowards( trace->endpos, ent->s.pos.trBase );	// save net bandwidth

	G_SetOrigin( ent, trace->endpos );

	if ( ent->s.weapon == WP_SMOKE ) {
		G_SpawnSmoke( trace->endpos );	// minimods
	}

	// splash damage (doesn't apply to person directly hit)
	if ( ent->splashDamage ) {
		if( G_RadiusDamage( trace->endpos, ent->parent, ent->splashDamage, ent->splashRadius, 
			other, ent->splashMethodOfDeath ) ) {
			if( !hitClient ) {
				g_entities[ent->r.ownerNum].client->accuracy_hits++;
			}
		}
	}

	G_MissileBreak( ent );
	trap_LinkEntity( ent );
}

/*
================
G_RunMissile
================
*/
/*
================
G_BlackHolePull

minimods (mm_blackhole): a BFG ball in flight pulls every living player
towards it, harder the closer they are (inverse square law).
================
*/
static void G_BlackHolePull( gentity_t *hole, vec3_t center ) {
	int		i;
	float	dt = ( level.time - level.previousTime ) * 0.001f;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		gentity_t	*p = &g_entities[i];
		gclient_t	*c = p->client;
		vec3_t		dir;
		float		dist, pull;

		if ( !p->inuse || !c || c->ps.pm_type != PM_NORMAL || p->health <= 0
			|| c->ps.powerups[PW_FROZEN] > level.time ) {	// frozen: keeps its momentum
			continue;
		}
		if ( p->s.number == hole->r.ownerNum && level.time - hole->s.pos.trTime < BLACKHOLE_OWNER_DELAY ) {
			continue;	// don't yank the shooter forward the moment they fire
		}
		VectorSubtract( center, c->ps.origin, dir );
		dist = VectorNormalize( dir );
		if ( dist > BLACKHOLE_RANGE ) {
			continue;
		}
		if ( dist < BLACKHOLE_MIN_DIST ) {
			dist = BLACKHOLE_MIN_DIST;
		}
		pull = BLACKHOLE_STRENGTH / ( dist * dist );
		if ( pull > BLACKHOLE_MAX_PULL ) {
			pull = BLACKHOLE_MAX_PULL;
		}
		VectorMA( c->ps.velocity, pull * ( G_Bracing( p ) ? BRACE_PULL : 1 ) * dt, dir, c->ps.velocity );
		// stop floor friction cancelling the pull (like being knocked back)
		if ( pull > 150 ) {
			c->ps.pm_flags |= PMF_TIME_KNOCKBACK;
			if ( c->ps.pm_time < 100 ) {
				c->ps.pm_time = 100;
			}
		}
	}
}

/*
================
G_GuideRocket

minimods (mm_guided): a rocket steers towards the line its shooter is pointing
along and then follows it. The turn rate is limited, so it lags behind the
mouse. It flies straight on while the shooter is dead or frozen.
================
*/
static void G_GuideRocket( gentity_t *ent ) {
	gentity_t	*owner = ent->parent;
	float		dot, along, maxTurn;
	vec3_t		dir, aim, eye, want, side;

	if ( !owner || !owner->inuse || !owner->client || owner->health <= 0
		|| owner->client->ps.pm_type != PM_NORMAL
		|| owner->client->ps.powerups[PW_FROZEN] > level.time ) {
		return;
	}

	VectorCopy( ent->s.pos.trDelta, dir );
	VectorNormalize( dir );

	// the spot on the aim line a bit further along than the rocket is
	AngleVectors( owner->client->ps.viewangles, aim, NULL, NULL );
	VectorCopy( owner->client->ps.origin, eye );
	eye[2] += owner->client->ps.viewheight;
	VectorSubtract( ent->r.currentOrigin, eye, want );
	along = DotProduct( want, aim );
	if ( along < 0 ) {
		along = 0;
	}
	VectorMA( eye, along + GUIDED_LOOKAHEAD, aim, want );
	VectorSubtract( want, ent->r.currentOrigin, want );
	VectorNormalize( want );

	maxTurn = DEG2RAD( GUIDED_TURN_RATE ) * ( level.time - level.previousTime ) * 0.001f;
	dot = DotProduct( dir, want );
	if ( dot < cos( maxTurn ) ) {
		// too far round for one frame: turn as much as allowed
		if ( dot < -0.8f && fabs( dir[2] ) < 0.9f ) {
			// turning right around: swing round sideways, not over the top or
			// down into the floor
			VectorSet( side, dir[1], -dir[0], 0 );
			if ( DotProduct( side, want ) < 0 ) {
				VectorNegate( side, side );
			}
		} else {
			VectorMA( want, -dot, dir, side );
		}
		if ( VectorNormalize( side ) < 0.001f ) {
			PerpendicularVector( side, dir );
		}
		VectorScale( dir, cos( maxTurn ), want );
		VectorMA( want, sin( maxTurn ), side, want );
	}

	// carry on from here in the new direction
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trTime = level.time;
	VectorScale( want, GUIDED_SPEED, ent->s.pos.trDelta );
	SnapVector( ent->s.pos.trDelta );
}

void G_RunMissile( gentity_t *ent ) {
	vec3_t		origin;
	trace_t		tr;
	int			passent;

	// minimods: a mine that has landed doesn't move; it only thinks
	if ( ent->s.weapon == WP_MINES && ent->takedamage ) {
		G_RunThink( ent );
		return;
	}

	// get current position
	BG_EvaluateTrajectory( &ent->s.pos, level.time, origin );

	if ( mm_blackhole.integer && ent->s.weapon == WP_BFG ) {
		G_BlackHolePull( ent, origin );	// minimods
	}

	// if this missile bounced off an invulnerability sphere
	if ( ent->target_ent ) {
		passent = ent->target_ent->s.number;
	}
#ifdef MISSIONPACK
	// prox mines that left the owner bbox will attach to anything, even the owner
	else if (ent->s.weapon == WP_PROX_LAUNCHER && ent->count) {
		passent = ENTITYNUM_NONE;
	}
#endif
	else {
		// ignore interactions with the missile owner
		passent = ent->r.ownerNum;
	}
	// trace a line from the previous position to the current position
	trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, origin, passent, ent->clipmask );

	// minimods: the hook also catches players it only just misses
	if ( ent->s.weapon == WP_GRAPPLING_HOOK && SWING_CATCH > 0
		&& !( tr.entityNum < MAX_CLIENTS && tr.fraction < 1 ) && !tr.startsolid ) {
		trace_t	near, clear;
		vec3_t	mins, maxs;

		VectorSet( maxs, SWING_CATCH, SWING_CATCH, SWING_CATCH );
		VectorNegate( maxs, mins );
		trap_Trace( &near, ent->r.currentOrigin, mins, maxs, tr.endpos, passent, CONTENTS_BODY );
		if ( ( near.fraction < 1 || near.startsolid ) && near.entityNum < MAX_CLIENTS
			&& g_entities[near.entityNum].client && g_entities[near.entityNum].health > 0 ) {
			// not through a wall
			trap_Trace( &clear, near.endpos, NULL, NULL, g_entities[near.entityNum].r.currentOrigin, passent, MASK_SOLID );
			if ( clear.fraction == 1 ) {
				tr = near;
				tr.surfaceFlags = 0;
				tr.startsolid = tr.allsolid = qfalse;
				if ( tr.fraction == 1 ) {
					tr.fraction = 0;
				}
			}
		}
	}

	if ( tr.startsolid || tr.allsolid ) {
		// make sure the tr.entityNum is set to the entity we're stuck in
		trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, ent->r.currentOrigin, passent, ent->clipmask );
		tr.fraction = 0;
	}
	else {
		VectorCopy( tr.endpos, ent->r.currentOrigin );
	}

	trap_LinkEntity( ent );

	if ( tr.fraction != 1 ) {
		// never explode or bounce on sky
		if ( tr.surfaceFlags & SURF_NOIMPACT ) {
			// If grapple, reset owner
			if (ent->parent && ent->parent->client && ent->parent->client->hook == ent) {
				ent->parent->client->hook = NULL;
			}
			G_FreeEntity( ent );
			return;
		}
		G_MissileImpact( ent, &tr );
		if ( ent->s.eType != ET_MISSILE ) {
			return;		// exploded
		}
	}
#ifdef MISSIONPACK
	// if the prox mine wasn't yet outside the player body
	if (ent->s.weapon == WP_PROX_LAUNCHER && !ent->count) {
		// check if the prox mine is outside the owner bbox
		trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, ent->r.currentOrigin, ENTITYNUM_NONE, ent->clipmask );
		if (!tr.startsolid || tr.entityNum != ent->r.ownerNum) {
			ent->count = 1;
		}
	}
#endif
	if ( mm_guided.integer && ent->s.weapon == WP_ROCKET_LAUNCHER ) {
		G_GuideRocket( ent );	// minimods
	}

	// check think function after bouncing
	G_RunThink( ent );
}


//=============================================================================

/*
=================
fire_plasma

=================
*/
gentity_t *fire_plasma (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "plasma";
	bolt->nextthink = level.time + 10000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_PLASMAGUN;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 20;
	bolt->splashDamage = 15;
	bolt->splashRadius = 20;
	bolt->methodOfDeath = MOD_PLASMA;
	bolt->splashMethodOfDeath = MOD_PLASMA_SPLASH;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 2000, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth

	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}	

//=============================================================================


/*
=================
fire_grenade
=================
*/
gentity_t *fire_grenade (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "grenade";
	bolt->nextthink = level.time + 2500;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_GRENADE_LAUNCHER;
	bolt->s.eFlags = EF_BOUNCE_HALF;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 100;
	bolt->splashDamage = 100;
	bolt->splashRadius = 150;
	bolt->methodOfDeath = MOD_GRENADE;
	bolt->splashMethodOfDeath = MOD_GRENADE_SPLASH;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_GRAVITY;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 700, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth

	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}

//=============================================================================


/*
=================
fire_bfg
=================
*/
gentity_t *fire_bfg (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "bfg";
	bolt->nextthink = level.time + 10000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_BFG;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 100;
	bolt->splashDamage = 100;
	bolt->splashRadius = 120;
	bolt->methodOfDeath = MOD_BFG;
	bolt->splashMethodOfDeath = MOD_BFG_SPLASH;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	// minimods: half speed when it's a black hole
	VectorScale( dir, mm_blackhole.integer ? BLACKHOLE_SPEED : 2000, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth
	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}

//=============================================================================


/*
=================
Mines (minimods)

The mine launcher fires grenades that don't go off in flight or on a timer.
It sticks where it first hits the world, floor, wall or ceiling
(G_MissileImpact), and becomes a land mine there: after
MINE_ARM_TIME it goes off when any player is within MINE_TRIGGER_RADIUS and
in sight. Shooting it, or an explosion nearby, sets it off too. s.generic1 = 1 once armed
(the client blinks a red light).
=================
*/
static void G_MineExplode( gentity_t *ent ) {
	if ( ent->parent && ent->parent->client ) {
		ent->r.ownerNum = ent->parent->s.number;	// owner back, for the hit counter
	}
	ent->r.contents = 0;
	ent->takedamage = qfalse;
	ent->die = NULL;
	G_ExplodeMissile( ent );
}

static void G_MineDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	// shot, or set off by another explosion: go off a moment later (not inside G_Damage)
	self->r.contents = 0;
	self->takedamage = qfalse;
	self->die = NULL;
	self->think = G_MineExplode;
	self->nextthink = level.time + 100;
}

static void G_MineThink( gentity_t *ent ) {
	int		i;
	trace_t	tr;

	if ( level.time >= ent->wait ) {
		G_FreeEntity( ent );		// too old: just disappears
		return;
	}
	ent->s.generic1 = 1;			// armed
	if ( mm_spiders.integer && level.time >= ent->timestamp && G_MineHatch( ent ) ) {
		return;
	}
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		gentity_t	*p = &g_entities[i];

		if ( !p->inuse || !p->client || p->health <= 0 || p->client->ps.pm_type != PM_NORMAL
			|| p->client->ps.powerups[PW_FROZEN] > level.time ) {	// frozen players can't set it off
			continue;
		}
		if ( Distance( p->r.currentOrigin, ent->r.currentOrigin ) > MINE_TRIGGER_RADIUS ) {
			continue;
		}
		trap_Trace( &tr, ent->r.currentOrigin, NULL, NULL, p->r.currentOrigin, ent->s.number, MASK_SOLID );
		if ( tr.fraction == 1.0f ) {
			G_MineExplode( ent );
			return;
		}
	}
	ent->nextthink = level.time + 100;
}

static void G_MineLand( gentity_t *ent ) {
	ent->takedamage = qtrue;		// shooting it or other explosions set it off
	ent->health = 1;
	ent->r.contents = CONTENTS_CORPSE;	// bullets, rails and rockets hit it; players walk through
	VectorSet( ent->r.mins, -3, -3, -3 );
	VectorSet( ent->r.maxs, 3, 3, 3 );
	ent->r.ownerNum = ENTITYNUM_NONE;	// so its owner can shoot it too (ent->parent still gets the kills)
	ent->die = G_MineDie;
	ent->think = G_MineThink;
	ent->timestamp = level.time + SPIDER_HATCH_TIME;
	ent->nextthink = level.time + MINE_ARM_TIME;
}

/*
=================
fire_mine
=================
*/
gentity_t *fire_mine (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt, *oldest = NULL;
	int			i, count = 0;

	// too many out: the oldest one goes
	for ( i = MAX_CLIENTS ; i < level.num_entities ; i++ ) {
		gentity_t *m = &g_entities[i];

		if ( m->inuse && m->s.eType == ET_MISSILE && m->s.weapon == WP_MINES && !m->freeAfterEvent
			&& m->parent == self ) {
			count++;
			if ( !oldest || m->wait < oldest->wait ) {
				oldest = m;
			}
		}
	}
	if ( count >= MINE_MAX && oldest ) {
		G_FreeEntity( oldest );
	}

	bolt = fire_grenade( self, start, dir );
	bolt->classname = "mine";
	bolt->s.weapon = WP_MINES;
	bolt->splashDamage = MINE_DAMAGE;
	bolt->splashRadius = MINE_RADIUS;
	bolt->wait = level.time + MINE_LIFETIME;
	bolt->think = G_FreeEntity;			// never landed: gone after MINE_LIFETIME
	bolt->nextthink = bolt->wait;
	return bolt;
}

/*
=================
fire_mirv

minimods: a rocket on a shallow arc that splits into small rockets after
MIRV_SPLIT_TIME, when it hits something, or when its owner presses the zoom
key (oldest first, see ClientThink_real). Any number can be in the air.
=================
*/
gentity_t *fire_mirv (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt;

	bolt = fire_rocket( self, start, dir );
	bolt->classname = "mirv";
	bolt->s.weapon = WP_MIRV;
	bolt->damage = MIRV_DAMAGE;
	bolt->splashDamage = MIRV_SPLASH;
	bolt->splashRadius = MIRV_RADIUS;
	bolt->nextthink = level.time + MIRV_SPLIT_TIME;
	bolt->think = G_MirvSplit;

	bolt->s.pos.trType = TR_GRAVITY;
	bolt->s.pos.trDuration = MIRV_GRAVITY;		// custom gravity, see BG_EvaluateTrajectory
	VectorNormalize( dir );
	VectorScale( dir, MIRV_SPEED, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );

	return bolt;
}

/*
=================
G_MirvRelease

minimods: launch the small rockets from where the MIRV split. "normal"
points away from the surface it hit (straight up when it split in the air).
=================
*/
static void G_MirvRelease( gentity_t *ent, vec3_t origin, vec3_t normal ) {
	gentity_t	*mini;
	vec3_t		start, vel, carry, dir;
	int			i;

	// start a little off the surface so they don't start inside it
	VectorMA( origin, 8, normal, start );

	// keep part of the main rocket's sideways speed so the rain moves forward
	BG_EvaluateTrajectoryDelta( &ent->s.pos, level.time, carry );
	carry[2] = 0;
	VectorScale( carry, MIRV_MINI_KEEP, carry );

	for ( i = 0 ; i < MIRV_MINIS ; i++ ) {
		vel[0] = carry[0] + crandom() * MIRV_MINI_SPREAD;
		vel[1] = carry[1] + crandom() * MIRV_MINI_SPREAD;
		vel[2] = MIRV_MINI_POP * ( 1.0f + 0.5f * random() );
		VectorMA( vel, 150, normal, vel );		// away from a wall it hit

		VectorCopy( vel, dir );		// fire_rocket normalizes the vector it's given
		mini = fire_rocket( ent->parent, start, dir );
		mini->classname = "mirv_mini";
		mini->s.weapon = WP_MIRV;
		mini->s.generic1 = 1;		// small rocket (cgame draws it smaller)
		mini->damage = MIRV_MINI_DAMAGE;
		mini->splashDamage = MIRV_MINI_DAMAGE;
		mini->splashRadius = MIRV_MINI_RADIUS;
		mini->s.pos.trType = TR_GRAVITY;
		mini->s.pos.trDuration = MIRV_MINI_GRAVITY;
		mini->s.pos.trTime = level.time;
		VectorCopy( vel, mini->s.pos.trDelta );
		SnapVector( mini->s.pos.trDelta );
	}
}

/*
=================
G_MirvSplit

minimods: split a MIRV rocket in the air (timer ran out, or its owner pressed zoom)
=================
*/
void G_MirvSplit( gentity_t *ent ) {
	vec3_t	origin, up = { 0, 0, 1 };

	BG_EvaluateTrajectory( &ent->s.pos, level.time, origin );
	G_MirvRelease( ent, origin, up );

	ent->think = NULL;
	G_ExplodeMissile( ent );	// the main rocket's own small blast
}

/*
=================
fire_rocket
=================
*/
gentity_t *fire_rocket (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "rocket";
	bolt->nextthink = level.time + 15000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_ROCKET_LAUNCHER;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 100;
	bolt->splashDamage = 100;
	bolt->splashRadius = 120;
	bolt->methodOfDeath = MOD_ROCKET;
	bolt->splashMethodOfDeath = MOD_ROCKET_SPLASH;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 900, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth
	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}

/*
=================
fire_grapple
=================
*/
gentity_t *fire_grapple (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*hook;

	VectorNormalize (dir);

	hook = G_Spawn();
	hook->classname = "hook";
	hook->nextthink = level.time + SWING_RANGE * 1000 / SWING_HOOK_SPEED;	// minimods: missed
	hook->think = Weapon_HookFree;
	hook->s.eType = ET_MISSILE;
	hook->r.svFlags = SVF_USE_CURRENT_ORIGIN | SVF_BROADCAST;	// the rope shows even if the hook is out of sight
	hook->s.weapon = WP_GRAPPLING_HOOK;
	hook->r.ownerNum = self->s.number;
	hook->methodOfDeath = MOD_GRAPPLE;
	hook->clipmask = MASK_SOLID | CONTENTS_BODY;	// minimods: sticks to players too
	hook->parent = self;
	hook->target_ent = NULL;

	hook->s.pos.trType = TR_LINEAR;
	hook->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	hook->s.otherEntityNum = self->s.number; // use to match beam in client
	VectorCopy( start, hook->s.pos.trBase );
	VectorScale( dir, SWING_HOOK_SPEED, hook->s.pos.trDelta );
	SnapVector( hook->s.pos.trDelta );			// save net bandwidth
	VectorCopy (start, hook->r.currentOrigin);

	self->client->hook = hook;

	return hook;
}


#ifdef MISSIONPACK
/*
=================
fire_nail
=================
*/
#define NAILGUN_SPREAD	500

gentity_t *fire_nail( gentity_t *self, vec3_t start, vec3_t forward, vec3_t right, vec3_t up ) {
	gentity_t	*bolt;
	vec3_t		dir;
	vec3_t		end;
	float		r, u, scale;

	bolt = G_Spawn();
	bolt->classname = "nail";
	bolt->nextthink = level.time + 10000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_NAILGUN;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 20;
	bolt->methodOfDeath = MOD_NAIL;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time;
	VectorCopy( start, bolt->s.pos.trBase );

	r = random() * M_PI * 2.0f;
	u = sin(r) * crandom() * NAILGUN_SPREAD * 16;
	r = cos(r) * crandom() * NAILGUN_SPREAD * 16;
	VectorMA( start, 8192 * 16, forward, end);
	VectorMA (end, r, right, end);
	VectorMA (end, u, up, end);
	VectorSubtract( end, start, dir );
	VectorNormalize( dir );

	scale = 555 + random() * 1800;
	VectorScale( dir, scale, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );

	VectorCopy( start, bolt->r.currentOrigin );

	return bolt;
}	


/*
=================
fire_prox
=================
*/
gentity_t *fire_prox( gentity_t *self, vec3_t start, vec3_t dir ) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "prox mine";
	bolt->nextthink = level.time + 3000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_PROX_LAUNCHER;
	bolt->s.eFlags = 0;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 0;
	bolt->splashDamage = 100;
	bolt->splashRadius = 150;
	bolt->methodOfDeath = MOD_PROXIMITY_MINE;
	bolt->splashMethodOfDeath = MOD_PROXIMITY_MINE;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;
	// count is used to check if the prox mine left the player bbox
	// if count == 1 then the prox mine left the player bbox and can attack to it
	bolt->count = 0;

	//FIXME: we prolly wanna abuse another field
	bolt->s.generic1 = self->client->sess.sessionTeam;

	bolt->s.pos.trType = TR_GRAVITY;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 700, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth

	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}
#endif
