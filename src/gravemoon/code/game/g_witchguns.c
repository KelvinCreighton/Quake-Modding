/*
gravemoon: the guns.
Bone Staff	raises the dead, for you (G_ZombieCall in g_zombie.c)
Toad Hex	makes a toad of somebody for 4 seconds. Being one is in bg_pmove.c (PW_TOAD)
Fly Jar		a swarm that hunts whoever is nearest, but not you, and nobody who stands in water.
			Three swarms on one player carry them off
Strangleroot	roots where the seed lands: they hold everybody there. Being held is in bg_pmove.c (PW_ROOTED)
*/
#include "g_local.h"

#define MAX_SWARMS		8
#define SWARM_SPEED		530
#define SWARM_REACH		52
#define CARRY_SWARMS	3		// so many on one player lift them
#define CARRY_REACH		90
#define CARRY_SPEED		280
#define CARRY_TIME		3000
#define SWARM_BITE		2		// every 305 ms: 6.5 a second
#define HEX_REACH		56		// a hex that lands this near to somebody works too

static gentity_t	*swarms[MAX_SWARMS];
static int			rootRest[MAX_CLIENTS];		// the same for the roots
static int			toadRest[MAX_CLIENTS];		// no new hex before this time

void Weapon_Witch_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*bolt = G_Spawn();
	int			weapon = ent->s.weapon;
	vec3_t		v;

	VectorCopy( dir, v );
	bolt->classname = weapon == WP_STAFF ? "staff" : weapon == WP_TOAD ? "toadhex" : weapon == WP_ROOTS ? "rootseed" : "flyjar";
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = weapon;
	bolt->r.ownerNum = ent->s.number;
	bolt->parent = ent;
	bolt->clipmask = MASK_SHOT;
	bolt->think = G_ExplodeMissile;
	bolt->nextthink = level.time + ( weapon == WP_FLIES ? 2500 : 6000 );
	bolt->damage = ( weapon == WP_STAFF ? 35 : weapon == WP_TOAD ? 10 : weapon == WP_ROOTS ? 25 : 20 ) * quad;
	bolt->methodOfDeath = weapon == WP_STAFF ? MOD_STAFF : weapon == WP_TOAD ? MOD_TOAD : weapon == WP_ROOTS ? MOD_ROOTS : MOD_FLIES;
	bolt->s.pos.trType = weapon == WP_FLIES || weapon == WP_ROOTS ? TR_GRAVITY : TR_LINEAR;
	bolt->s.pos.trTime = level.time - 50;
	if ( weapon == WP_FLIES ) {
		v[2] += 0.18f;
		VectorNormalize( v );
	}
	if ( weapon == WP_ROOTS ) {
		v[2] += 0.06f;
		VectorNormalize( v );
	}
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( v, weapon == WP_STAFF ? STAFF_SPEED : weapon == WP_TOAD ? TOAD_SPEED : weapon == WP_ROOTS ? ROOT_SPEED : FLY_SPEED, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );
	VectorCopy( start, bolt->r.currentOrigin );
}

// ------------------------------------------------------------ toads

static qboolean Hexable( gentity_t *by, gentity_t *ent ) {
	return ent->inuse && ent->client && ent->health > 0 && ent != by && ent->client->sess.sessionTeam != TEAM_SPECTATOR
		&& ent->client->ps.pm_type == PM_NORMAL && !ent->client->ps.powerups[PW_TOAD] && level.time >= toadRest[ent->s.number] && !( ent->flags & FL_GODMODE )
		&& ( !OnSameTeam( ent, by ) || g_friendlyFire.integer );
}

static void Hex( gentity_t *by, gentity_t *ent ) {
	if ( ent->client->hook ) {
		Weapon_HookFree( ent->client->hook );
	}
	ent->client->ps.powerups[PW_TOAD] = level.time + TOAD_TIME;
	toadRest[ent->s.number] = level.time + TOAD_TIME + TOAD_REST;
	// whoever falls to their death as a toad was yours
	ent->client->lasthurt_client = by->s.number;
	G_AddEvent( ent, EV_TOAD, 1 );
}

// pushing towards the toad, and right at it
static qboolean WalksInto( gentity_t *on, gentity_t *toad ) {
	usercmd_t	*cmd = &on->client->pers.cmd;
	vec3_t		d, angles, forward, right, wish;

	VectorSubtract( toad->r.currentOrigin, on->r.currentOrigin, d );
	if ( fabs( d[0] ) > 34 || fabs( d[1] ) > 34 || fabs( d[2] ) > 40 || on->client->ps.pm_type != PM_NORMAL ) {
		return qfalse;
	}
	VectorSet( angles, 0, on->client->ps.viewangles[YAW], 0 );
	AngleVectors( angles, forward, right, NULL );
	VectorScale( forward, cmd->forwardmove, wish );
	VectorMA( wish, cmd->rightmove, right, wish );
	wish[2] = d[2] = 0;
	if ( VectorNormalize( wish ) < 10 || on->client->ps.powerups[PW_ROOTED] ) {
		return qfalse;
	}
	VectorNormalize( d );
	return DotProduct( wish, d ) > 0.5f;
}

static void Toads( void ) {
	int			i, k;
	gentity_t	*ent, *on;
	static int	was[MAX_CLIENTS], croak[MAX_CLIENTS];

	for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
		if ( !ent->inuse || !ent->client || ent->health <= 0 || !ent->client->ps.powerups[PW_TOAD] ) {
			if ( was[i] && ent->inuse && ent->client && ent->health > 0 ) {
				G_AddEvent( ent, EV_TOAD, 0 );
			}
			was[i] = 0;
			continue;
		}
		if ( !was[i] ) {
			was[i] = 1;
			croak[i] = level.time + 700;
		}
		if ( level.time > croak[i] ) {
			croak[i] = level.time + 800 + rand() % 900;
			G_Sound( ent, CHAN_VOICE, G_SoundIndex( va( "sound/gravemoon/croak%i.wav", 1 + rand() % 2 ) ) );
		}
		// don't get stood on, or walked over
		for ( k = 0, on = g_entities ; k < level.maxclients ; k++, on++ ) {
			if ( k != i && on->inuse && on->client && on->health > 0 && ( on->client->ps.groundEntityNum == i || WalksInto( on, ent ) )
				&& !on->client->ps.powerups[PW_TOAD] && !OnSameTeam( on, ent ) ) {
				G_Damage( ent, on, on, NULL, NULL, 1000, DAMAGE_NO_PROTECTION, MOD_SQUASH );
				break;
			}
		}
	}
}

// ------------------------------------------------------------ flies

static void Swarm_Think( gentity_t *swarm ) {
	int			i;
	gentity_t	*ent, *prey = NULL, *owner = swarm->parent;
	float		d, best = 2500, step;
	vec3_t		dir, to, eye;
	trace_t		tr;

	swarm->nextthink = level.time + 1;
	if ( level.time > swarm->s.time2 || level.intermissiontime ) {
		swarms[swarm->count] = NULL;
		G_FreeEntity( swarm );
		return;
	}
	for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
		if ( !ent->inuse || !ent->client || ent->health <= 0 || ent == owner || ent->client->sess.sessionTeam == TEAM_SPECTATOR
			|| ent->client->pers.connected != CON_CONNECTED || ent->client->ps.pm_type != PM_NORMAL || ( owner && OnSameTeam( ent, owner ) )
			|| level.time - ent->client->respawnTime < 1500 || ent->waterlevel > 0 ) {
			continue;
		}
		d = Distance( ent->r.currentOrigin, swarm->r.currentOrigin );
		if ( d < best ) {
			best = d;
			prey = ent;
		}
	}
	if ( !prey ) {
		return;
	}
	if ( best < SWARM_REACH && level.time >= swarm->timestamp ) {
		swarm->timestamp = level.time + 305;
		VectorSubtract( prey->r.currentOrigin, swarm->r.currentOrigin, dir );
		G_Damage( prey, swarm, owner && owner->client ? owner : swarm, dir, prey->r.currentOrigin, swarm->damage, DAMAGE_NO_KNOCKBACK, MOD_FLIES );
	}
	// straight there if they can see them, or round the corners like the zombies
	VectorCopy( prey->r.currentOrigin, eye );
	eye[2] += prey->client->ps.powerups[PW_TOAD] ? -14 : 12;
	trap_Trace( &tr, swarm->r.currentOrigin, swarm->r.mins, swarm->r.maxs, eye, swarm->s.number, MASK_SOLID );
	if ( tr.fraction == 1 ) {
		VectorCopy( eye, to );
	} else {
		if ( level.time >= swarm->wait ) {
			swarm->wait = level.time + 250;
			G_ZombieWay( swarm->count, swarm, prey, swarm->pos1 );
			swarm->pos1[2] += 14;
		}
		VectorCopy( swarm->pos1, to );
	}
	VectorSubtract( to, swarm->r.currentOrigin, dir );
	d = VectorNormalize( dir );
	step = SWARM_SPEED * ( level.time - level.previousTime ) * 0.001f;
	if ( step > d ) {
		step = d;
	}
	VectorMA( swarm->r.currentOrigin, step, dir, to );
	trap_Trace( &tr, swarm->r.currentOrigin, swarm->r.mins, swarm->r.maxs, to, swarm->s.number, MASK_SOLID );
	if ( tr.fraction < 1 ) {
		// along the wall, and up
		VectorMA( tr.endpos, step, tr.plane.normal, to );
		to[2] += step;
		trap_Trace( &tr, tr.endpos, swarm->r.mins, swarm->r.maxs, to, swarm->s.number, MASK_SOLID );
	}
	VectorCopy( tr.endpos, swarm->r.currentOrigin );
	VectorCopy( tr.endpos, swarm->s.pos.trBase );
	trap_LinkEntity( swarm );
}

// enough of them on somebody: they pick them up, and fly about with them for a bit
static void Carried( void ) {
	int			i, k, n;
	gentity_t	*ent;
	vec3_t		want, d;
	gclient_t	*client;
	qboolean	on[MAX_SWARMS];
	static int	until[MAX_CLIENTS], rest[MAX_CLIENTS], turn[MAX_CLIENTS], began[MAX_CLIENTS];
	static float	yaw[MAX_CLIENTS], up[MAX_CLIENTS];

	if ( level.time - level.startTime < 200 ) {
		memset( until, 0, sizeof( until ) );
		memset( rest, 0, sizeof( rest ) );
	}
	for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
		client = ent->client;
		if ( !ent->inuse || !client || ent->health <= 0 || client->ps.pm_type != PM_NORMAL || client->ps.powerups[PW_ROOTED] || ent->waterlevel > 0 ) {
			until[i] = 0;
			continue;
		}
		for ( k = n = 0 ; k < MAX_SWARMS ; k++ ) {
			if ( swarms[k] && swarms[k]->parent != ent ) {
				VectorSubtract( swarms[k]->r.currentOrigin, ent->r.currentOrigin, d );
				if ( VectorLength( d ) < CARRY_REACH ) {
					n++;
					on[k] = qtrue;
					continue;
				}
			}
			on[k] = qfalse;
		}
		if ( until[i] <= level.time ) {
			if ( n < CARRY_SWARMS || level.time < rest[i] ) {
				continue;
			}
			until[i] = level.time + CARRY_TIME;
			rest[i] = until[i] + 2000;
			began[i] = level.time;
			turn[i] = 0;
			for ( k = 0 ; k < MAX_SWARMS ; k++ ) {		// these see it through
				if ( on[k] && swarms[k]->s.time2 < until[i] ) {
					swarms[k]->s.time2 = until[i];
				}
			}
			trap_SendServerCommand( i, "cp \"The flies carry you off!\n\"" );
		} else if ( !n ) {
			until[i] = 0;		// they've had enough: down you go
			continue;
		}
		if ( level.time >= turn[i] ) {
			turn[i] = level.time + 350 + rand() % 300;
			yaw[i] += M_PI * ( 0.35f + random() * 1.3f );		// never straight on
			up[i] = crandom() * 110;
		}
		VectorSet( want, cos( yaw[i] ) * CARRY_SPEED, sin( yaw[i] ) * CARRY_SPEED, level.time - began[i] < 700 ? 260 : up[i] );
		// (they swing round, they don't jerk)
		for ( k = 0 ; k < 3 ; k++ ) {
			client->ps.velocity[k] += ( want[k] - client->ps.velocity[k] ) * 0.35f;
		}
		if ( client->ps.groundEntityNum != ENTITYNUM_NONE && client->ps.velocity[2] < 200 ) {
			client->ps.velocity[2] = 200;
		}
		client->ps.pm_flags |= PMF_TIME_KNOCKBACK;		// you can't steer much
		client->ps.pm_time = 100;
	}
}

static void Swarm( gentity_t *owner, const vec3_t at, int bite ) {
	int			i, k = 0;
	gentity_t	*swarm;

	for ( i = 0 ; i < MAX_SWARMS ; i++ ) {
		if ( !swarms[i] ) {
			k = i;
			break;
		}
		if ( swarms[i]->s.time < swarms[k]->s.time ) {
			k = i;
		}
	}
	if ( swarms[k] ) {
		G_FreeEntity( swarms[k] );
	}
	swarm = G_Spawn();
	swarms[k] = swarm;
	swarm->classname = "swarm";
	swarm->count = k;
	swarm->s.eType = ET_FLIES;
	swarm->s.time = level.time;
	swarm->s.time2 = level.time + FLY_TIME;
	swarm->s.clientNum = owner->s.number;
	swarm->s.loopSound = G_SoundIndex( "sound/gravemoon/buzz.wav" );
	swarm->s.pos.trType = TR_INTERPOLATE;
	swarm->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	swarm->parent = owner;
	swarm->damage = bite;
	swarm->timestamp = level.time + 350;
	VectorSet( swarm->r.mins, -4, -4, -4 );
	VectorSet( swarm->r.maxs, 4, 4, 4 );
	VectorCopy( at, swarm->r.currentOrigin );
	VectorCopy( at, swarm->s.pos.trBase );
	swarm->think = Swarm_Think;
	swarm->nextthink = level.time + 1;
	trap_LinkEntity( swarm );
}

// ------------------------------------------------------------ roots

static void Roots_Think( gentity_t *roots ) {
	int			i;
	gentity_t	*ent, *owner = roots->parent;
	vec3_t		d;
	qboolean	bite = qfalse;

	roots->nextthink = level.time + 50;
	if ( level.time > roots->s.time2 || !owner || !owner->inuse || !owner->client ) {
		G_FreeEntity( roots );
		return;
	}
	if ( level.time >= roots->timestamp ) {
		roots->timestamp = level.time + 400;
		bite = qtrue;
	}
	for ( i = 0, ent = g_entities ; i < level.num_entities ; i++, ent++ ) {
		if ( !ent->inuse || ent == owner || !ent->takedamage || ( ent->s.eType != ET_ZOMBIE && ( i >= level.maxclients || !ent->client
			|| ent->health <= 0 || ent->client->ps.pm_type != PM_NORMAL || OnSameTeam( ent, owner ) ) ) ) {
			continue;
		}
		VectorSubtract( ent->r.currentOrigin, roots->r.currentOrigin, d );
		if ( d[2] < -20 || d[2] > 70 || d[0] * d[0] + d[1] * d[1] > ROOT_REACH * ROOT_REACH || !CanDamage( ent, roots->r.currentOrigin ) ) {
			continue;
		}
		if ( ent->s.eType == ET_ZOMBIE ) {
			// back to where it came from
			if ( bite ) {
				G_Damage( ent, roots, owner, NULL, ent->r.currentOrigin, 1000, 0, MOD_ROOTS );
			}
			continue;
		}
		if ( !ent->client->ps.powerups[PW_ROOTED] && level.time >= rootRest[i] && !( ent->flags & FL_GODMODE ) ) {
			ent->client->ps.powerups[PW_ROOTED] = level.time + ROOT_HOLD;
			rootRest[i] = level.time + ROOT_HOLD + 2000;
			G_AddEvent( ent, EV_ROOTED, 0 );
		}
		if ( bite && ent->client->ps.powerups[PW_ROOTED] ) {
			G_Damage( ent, roots, owner, NULL, ent->r.currentOrigin, roots->damage, DAMAGE_NO_KNOCKBACK, MOD_ROOTS );
		}
	}
}

static void Roots( gentity_t *owner, const vec3_t at, int bite ) {
	gentity_t	*roots;
	vec3_t		to;
	trace_t		tr;

	// they come out of the ground
	VectorCopy( at, to );
	to[2] -= 160;
	trap_Trace( &tr, at, NULL, NULL, to, ENTITYNUM_NONE, MASK_SOLID );
	if ( tr.startsolid || tr.fraction == 1 ) {
		return;
	}
	roots = G_Spawn();
	roots->classname = "roots";
	roots->s.eType = ET_ROOTS;
	roots->s.time = level.time;
	roots->s.time2 = level.time + ROOT_TIME;
	roots->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	roots->parent = owner;
	roots->damage = bite;
	roots->timestamp = level.time + 250;
	VectorSet( roots->r.mins, -40, -40, 0 );
	VectorSet( roots->r.maxs, 40, 40, 40 );
	G_SetOrigin( roots, tr.endpos );
	roots->r.currentOrigin[2] += 2;		// (CanDamage starts there)
	roots->think = Roots_Think;
	roots->nextthink = level.time + 50;
	trap_LinkEntity( roots );
	G_Sound( roots, CHAN_AUTO, G_SoundIndex( "sound/gravemoon/roots.wav" ) );
}

// ------------------------------------------------------------

/*
One of ours hit something (tr), or its time is over (NULL). qfalse = not one of ours
*/
qboolean G_WitchImpact( gentity_t *bolt, trace_t *tr ) {
	gentity_t	*owner = bolt->parent, *other = NULL, *ent;
	vec3_t		at, out, v;
	int			i, weapon = bolt->s.weapon;
	float		d, best = HEX_REACH;

	if ( weapon != WP_STAFF && weapon != WP_TOAD && weapon != WP_FLIES && weapon != WP_ROOTS ) {
		return qfalse;
	}
	VectorSet( out, 0, 0, 1 );
	BG_EvaluateTrajectoryDelta( &bolt->s.pos, level.time, v );
	if ( tr ) {
		VectorCopy( tr->plane.normal, out );
		VectorCopy( tr->endpos, at );
		if ( tr->entityNum < ENTITYNUM_MAX_NORMAL ) {
			other = &g_entities[tr->entityNum];
		}
	} else {
		BG_EvaluateTrajectory( &bolt->s.pos, level.time, at );
	}
	VectorMA( at, 4, out, at );
	SnapVector( at );
	G_SetOrigin( bolt, at );
	bolt->s.eType = ET_GENERAL;
	bolt->freeAfterEvent = qtrue;
	G_AddEvent( bolt, weapon == WP_FLIES ? EV_FLY_BREAK : EV_WITCH_HIT, DirToByte( out ) );
	trap_LinkEntity( bolt );

	if ( !owner || !owner->inuse || !owner->client ) {
		return qtrue;
	}
	if ( other && other->takedamage ) {
		if ( LogAccuracyHit( other, owner ) ) {
			owner->client->accuracy_hits++;
		}
		// (the staff doesn't hurt the dead, and the hex is the end of a zombie)
		if ( weapon != WP_STAFF || !( other->s.eType == ET_ZOMBIE || ( other->s.eFlags & EF_DEAD ) ) ) {
			G_Damage( other, bolt, owner, v, at, other->s.eType == ET_ZOMBIE && weapon == WP_TOAD ? 1000 : bolt->damage, 0, bolt->methodOfDeath );
		}
	}
	if ( weapon == WP_STAFF ) {
		VectorMA( at, 20, out, at );		// (room for it next to a wall)
		G_ZombieCall( owner, at, other );
	} else if ( weapon == WP_ROOTS ) {
		VectorMA( at, 12, out, at );
		Roots( owner, at, bolt->damage / 5 );
	} else if ( weapon == WP_FLIES ) {
		Swarm( owner, at, SWARM_BITE * bolt->damage / 20 );
	} else {
		if ( !other || !Hexable( owner, other ) ) {
			other = NULL;
			for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
				if ( Hexable( owner, ent ) ) {
					d = Distance( ent->r.currentOrigin, at );
					if ( d < best && CanDamage( ent, at ) ) {
						best = d;
						other = ent;
					}
				}
			}
		}
		if ( other ) {
			Hex( owner, other );
		}
	}
	return qtrue;
}

void G_WitchFrame( void ) {
	int		i;

	if ( level.time - level.startTime < 200 ) {
		memset( toadRest, 0, sizeof( toadRest ) );
		memset( rootRest, 0, sizeof( rootRest ) );
		G_SoundIndex( "sound/gravemoon/roots.wav" );
		G_SoundIndex( "sound/gravemoon/croak1.wav" );
		G_SoundIndex( "sound/gravemoon/croak2.wav" );
		G_SoundIndex( "sound/gravemoon/buzz.wav" );
	}
	for ( i = 0 ; i < MAX_SWARMS ; i++ ) {
		if ( swarms[i] && ( !swarms[i]->inuse || swarms[i]->s.eType != ET_FLIES ) ) {
			swarms[i] = NULL;
		}
	}
	Toads();
	Carried();
}
