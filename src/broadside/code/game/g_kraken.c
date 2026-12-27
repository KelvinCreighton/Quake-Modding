/*
broadside: the kraken.

When both ships have fought for a minute or so it comes for one of the ships. First the water next to it goes dark, then six
tentacles come over the rails. They slam the deck, and pick people up and throw them. Cut off four of
them (any gun) and it lets go. If nobody does, the mouth comes up under the ship and
pulls it down, with everybody who's still on it. What you see: cgame/cg_kraken.c
*/
#include "g_local.h"

#define GRIP_TIME		42000	// so long to beat it
#define MOUTH_TIME		3600	// from when the mouth shows until the ship goes
#define NEED			4		// of KRAKEN_TENTACLES
#define REACH			560
#define SLAM_DAMAGE		34
#define SLAM_RADIUS		125
#define HOLD_TIME		2600
#define FIRST_PART		4		// the pieces of an arm below this one are behind the hull
#define PARTS			( TENT_PIECES - FIRST_PART )
#define PART_WIDE		32		// it's 26 at the root and 4 at the end: near is good enough

enum { K_SLEEPS, K_WARNS, K_GRIPS, K_MOUTH, K_LEAVES };

static struct {
	int			state, since, next, ship, cut;
	gentity_t	*arm[KRAKEN_TENTACLES], *mouth;
	gentity_t	*part[KRAKEN_TENTACLES][PARTS];		// boxes along each arm, that can be shot. Nobody sees them
	int			blastTime[KRAKEN_TENTACLES], blastBy[KRAKEN_TENTACLES], blast[KRAKEN_TENTACLES], bled[KRAKEN_TENTACLES];
	float		by[MAX_CLIENTS];
	qboolean	undead;			// the next visit is theirs (g_boarders.c)
} kr;

static const float	armY[KRAKEN_TENTACLES] = { -540, 45, 645, -480, 120, 525 };		// the first three between the ships

static void Tell( int what ) {
	gentity_t	*te;
	vec3_t		at;

	VectorSet( at, kr.ship ? SHIP_GAP : -SHIP_GAP, 0, 0 );
	te = G_TempEntity( at, EV_KRAKEN );
	te->s.generic1 = what;
	te->s.otherEntityNum = kr.ship;
	te->r.svFlags |= SVF_BROADCAST;
}

static void ArmEvent( gentity_t *arm, const vec3_t at, int what ) {
	gentity_t	*te = G_TempEntity( (float *)at, EV_TENTACLE );

	te->s.generic1 = what;
	te->s.otherEntityNum = arm->s.number;
	te->r.svFlags |= SVF_BROADCAST;
}

static void ArmLetGo( gentity_t *arm, const vec3_t vel ) {
	gentity_t	*who = arm->enemy;

	arm->enemy = NULL;
	arm->s.otherEntityNum = ENTITYNUM_NONE;
	if ( !who || !who->client || who->client->tentacle != arm ) {
		return;
	}
	who->client->tentacle = NULL;
	who->client->ps.stats[STAT_HELD] &= ~HELD_TENTACLE;
	VectorCopy( vel, who->client->ps.velocity );
	who->client->ps.groundEntityNum = ENTITYNUM_NONE;
	who->client->ps.pm_flags |= PMF_TIME_KNOCKBACK;
	who->client->ps.pm_time = 200;
}

static void ArmState( gentity_t *arm, int state ) {
	arm->s.frame = state;
	arm->s.time = level.time;
}

static void FreeParts( int arm ) {
	int		i;

	for ( i = 0 ; i < PARTS ; i++ ) {
		if ( kr.part[arm][i] ) {
			G_FreeEntity( kr.part[arm][i] );
			kr.part[arm][i] = NULL;
		}
	}
}

// the boxes go where the arm is now
static void MoveParts( int num ) {
	gentity_t	*arm = kr.arm[num], *part, *e;
	vec3_t		at[TENT_PIECES + 1];
	int			i, k, n;
	qboolean	in;

	BG_Tentacle( &arm->s, arm->r.currentOrigin, arm->s.origin2, level.time, at );
	for ( i = 0 ; i < PARTS ; i++ ) {
		part = kr.part[num][i];
		if ( !part ) {
			part = kr.part[num][i] = G_ShipSpawnOn( at[0], -2, "tentacle_part", ET_TENTACLE );
			part->s.groundEntityNum = ENTITYNUM_NONE;
			part->r.svFlags |= SVF_NOCLIENT;
			part->flags |= FL_NO_KNOCKBACK;
			part->takedamage = qtrue;
			part->health = 1;
			part->parent = arm;
			part->count = num;
		}
		n = FIRST_PART + i;
		VectorCopy( at[n], part->r.currentOrigin );
		for ( k = 0 ; k < 3 ; k++ ) {
			part->r.mins[k] = ( at[n + 1][k] < at[n][k] ? at[n + 1][k] - at[n][k] : 0 ) - PART_WIDE;
			part->r.maxs[k] = ( at[n + 1][k] > at[n][k] ? at[n + 1][k] - at[n][k] : 0 ) + PART_WIDE;
		}
		// not around somebody's gun: their own rocket would blow up in their face
		in = qfalse;
		for ( k = 0, e = g_entities ; k < level.maxclients && !in ; k++, e++ ) {
			if ( e->inuse && e->client && e->health > 0 && e->client->ps.pm_type == PM_NORMAL ) {
				in = fabs( e->client->ps.origin[0] - at[n][0] - ( part->r.mins[0] + part->r.maxs[0] ) * 0.5f ) < ( part->r.maxs[0] - part->r.mins[0] ) * 0.5f + 16
					&& fabs( e->client->ps.origin[1] - at[n][1] - ( part->r.mins[1] + part->r.maxs[1] ) * 0.5f ) < ( part->r.maxs[1] - part->r.mins[1] ) * 0.5f + 16
					&& fabs( e->client->ps.origin[2] + e->client->ps.viewheight - at[n][2] - ( part->r.mins[2] + part->r.maxs[2] ) * 0.5f ) < ( part->r.maxs[2] - part->r.mins[2] ) * 0.5f + 16;
			}
		}
		part->r.contents = in ? 0 : CONTENTS_CORPSE;
		trap_LinkEntity( part );
	}
}

// (from G_Damage) one of the boxes was hit, or the arm itself: which arm gets it, and how much. NULL = nothing
gentity_t *G_KrakenHit( gentity_t *part, gentity_t *inflictor, gentity_t *attacker, const vec3_t point, int *damage, int dflags ) {
	gentity_t	*arm = part, *te;
	int			num, by = attacker ? attacker->s.number : ENTITYNUM_WORLD, was;
	vec3_t		at;

	if ( part->parent ) {
		arm = part->parent;
		if ( !arm->inuse || !arm->takedamage || arm->s.eType != ET_TENTACLE ) {
			return NULL;
		}
	}
	for ( num = 0 ; num < KRAKEN_TENTACLES && kr.arm[num] != arm ; num++ ) {
	}
	if ( num == KRAKEN_TENTACLES ) {
		return arm;
	}
	// one explosion reaches many boxes: only the strongest counts, and none after a direct hit
	if ( ( dflags & DAMAGE_RADIUS ) || ( inflictor && inflictor->s.eType != ET_PLAYER && inflictor != attacker ) ) {
		was = kr.blastTime[num] == level.time && kr.blastBy[num] == by ? kr.blast[num] : 0;
		if ( dflags & DAMAGE_RADIUS ) {
			if ( *damage <= was ) {
				return NULL;
			}
			kr.blast[num] = *damage;
			*damage -= was;
		} else {
			kr.blast[num] = 99999;
		}
		kr.blastTime[num] = level.time;
		kr.blastBy[num] = by;
	}
	if ( attacker && attacker->client ) {
		attacker->client->ps.persistant[PERS_HITS]++;		// (the sound of a hit)
	}
	if ( level.time - kr.bled[num] >= 100 ) {
		kr.bled[num] = level.time;
		if ( point && !( dflags & DAMAGE_RADIUS ) ) {
			VectorCopy( point, at );
		} else {
			VectorAdd( part->r.absmin, part->r.absmax, at );
			VectorScale( at, 0.5f, at );
		}
		te = G_TempEntity( at, EV_TENTACLE );
		te->s.generic1 = 4;
	}
	return arm;
}

static void Arm_Die( gentity_t *arm, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	vec3_t	at;

	VectorCopy( arm->r.currentOrigin, at );
	at[2] += SHIP_MAIN + 70;
	ArmLetGo( arm, vec3_origin );
	arm->takedamage = qfalse;
	arm->r.contents = 0;
	arm->s.time2 = 0;
	trap_LinkEntity( arm );
	ArmEvent( arm, at, 3 );
	ArmState( arm, TENT_LEAVES );
	arm->think = G_FreeEntity;
	arm->nextthink = level.time + 2500;
	{
		int		i;

		for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
			if ( kr.arm[i] == arm ) {
				FreeParts( i );
			}
		}
	}
	kr.cut++;
	if ( attacker && attacker->client ) {
		kr.by[attacker->s.number] += 1;
		AddScore( attacker, at, 1 );
		if ( kr.cut < NEED ) {
			trap_SendServerCommand( -1, va( "print \"%s" S_COLOR_WHITE " cut off a tentacle! %i to go.\n\"", attacker->client->pers.netname, NEED - kr.cut ) );
		}
	}
}

static void Arm_Pain( gentity_t *arm, gentity_t *attacker, int damage ) {
	if ( attacker && attacker->client ) {
		kr.by[attacker->s.number] += damage * 0.004f;
	}
	arm->s.time2 = 1 + arm->health * 99 / arm->count;
}

static gentity_t *Prey( gentity_t *arm, float range ) {
	int			i;
	gentity_t	*e, *best = NULL;
	float		d, bestDist = range;
	vec3_t		v;

	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( !e->inuse || !e->client || e->health <= 0 || e->client->ps.pm_type != PM_NORMAL || ( e->flags & FL_NOTARGET ) ) {
			continue;
		}
		BG_ToShip( kr.ship, e->client->ps.origin, v );
		if ( v[2] < SHIP_MAIN - 4 || v[2] > SHIP_QUARTER + 120 || BG_ShipAt( e->client->ps.origin, 0 ) != kr.ship ) {
			continue;		// below deck it can't get you
		}
		VectorSubtract( e->client->ps.origin, arm->r.currentOrigin, v );
		v[2] = 0;
		d = VectorLength( v ) * ( 0.7f + 0.6f * random() );
		if ( d < bestDist ) {
			bestDist = d;
			best = e;
		}
	}
	return best;
}

static void RunArm( gentity_t *arm ) {
	int			age = level.time - arm->s.time, i;
	gentity_t	*who = arm->enemy;
	vec3_t		v, at;
	float		f, side = arm->r.currentOrigin[0] > ( kr.ship ? SHIP_GAP : -SHIP_GAP ) ? 1 : -1;
	trace_t		tr;

	switch ( arm->s.frame ) {
	case TENT_RISES:
		if ( age > 1500 ) {
			ArmState( arm, TENT_SWAYS );
			arm->wait = level.time + 400 + rand() % 2200;
		}
		return;
	case TENT_SWAYS:
		if ( level.time < arm->wait ) {
			return;
		}
		who = Prey( arm, REACH );
		if ( !who ) {
			arm->wait = level.time + 700;
			return;
		}
		if ( rand() % 5 < 2 && Distance( who->client->ps.origin, arm->r.currentOrigin ) < REACH ) {
			arm->random = 1;		// it wants to grab
		} else {
			arm->random = 0;
		}
		VectorCopy( who->client->ps.origin, at );
		VectorMA( at, 0.25f, who->client->ps.velocity, at );
		at[2] = who->client->ps.origin[2] - 24;
		VectorCopy( at, arm->s.origin2 );
		ArmState( arm, TENT_AIMS );
		return;
	case TENT_AIMS:
		if ( age < TENT_AIM_TIME ) {
			return;
		}
		ArmState( arm, TENT_HITS );
		if ( arm->random ) {
			// whoever is there now
			for ( i = 0, who = g_entities ; i < level.maxclients ; i++, who++ ) {
				if ( who->inuse && who->client && who->health > 0 && who->client->ps.pm_type == PM_NORMAL && !who->client->rope
					&& Distance( who->client->ps.origin, arm->s.origin2 ) < 85 ) {
					G_HarpoonFree( who );
					who->client->tentacle = arm;
					who->client->flyUntil = 0;
					arm->enemy = who;
					arm->s.otherEntityNum = who->s.number;
					VectorCopy( who->client->ps.origin, arm->s.origin2 );
					VectorCopy( who->client->ps.origin, arm->movedir );
					ArmState( arm, TENT_HOLDS );
					ArmEvent( arm, who->client->ps.origin, 2 );
					arm->pain_debounce_time = level.time + 500;
					return;
				}
			}
		}
		VectorCopy( arm->s.origin2, at );
		at[2] += 16;
		ArmEvent( arm, arm->s.origin2, 1 );
		G_ShipBreak( kr.ship, arm->s.origin2, 380, ENTITYNUM_NONE );
		if ( rand() & 1 ) {
			G_ShipBreak( kr.ship, arm->s.origin2, 380, ENTITYNUM_NONE );
		}
		for ( i = 0 ; i < level.num_entities ; i++ ) {
			who = &g_entities[i];
			if ( !who->inuse || !who->takedamage || who->s.eType == ET_TENTACLE || who->s.eType == ET_MISSILE ) {
				continue;
			}
			VectorSubtract( who->r.currentOrigin, at, v );
			if ( fabs( v[2] ) > 90 ) {
				continue;
			}
			v[2] = 0;
			f = VectorNormalize( v );
			if ( f > SLAM_RADIUS ) {
				continue;
			}
			G_Damage( who, arm, arm, NULL, NULL, SLAM_DAMAGE * ( 1.15f - f / SLAM_RADIUS * 0.7f ), DAMAGE_NO_KNOCKBACK, MOD_KRAKEN );
			if ( who->client && who->health > 0 ) {
				VectorScale( v, 260, v );
				v[2] = 270;
				VectorAdd( who->client->ps.velocity, v, who->client->ps.velocity );
				who->client->ps.groundEntityNum = ENTITYNUM_NONE;
				who->client->ps.pm_flags |= PMF_TIME_KNOCKBACK;
				who->client->ps.pm_time = 150;
			}
		}
		return;
	case TENT_HITS:
		if ( age > 900 ) {
			ArmState( arm, TENT_SWAYS );
			arm->wait = level.time + 1300 + rand() % 2600;
		}
		return;
	case TENT_HOLDS:
		if ( !who || !who->inuse || !who->client || who->health <= 0 || who->client->tentacle != arm ) {
			ArmLetGo( arm, vec3_origin );
			ArmState( arm, TENT_SWAYS );
			arm->wait = level.time + 1500;
			return;
		}
		if ( age > HOLD_TIME ) {
			// over the side
			VectorSet( v, side * 420, crandom() * 200, 330 );
			ArmEvent( arm, who->client->ps.origin, 2 );
			who->client->softUntil = level.time + 3000;
			ArmLetGo( arm, v );
			ArmState( arm, TENT_SWAYS );
			arm->wait = level.time + 2500;
			return;
		}
		// up in the air, round and round
		f = age / 700.0f;
		if ( f > 1 ) {
			f = 1;
		}
		f = f * f * ( 3 - 2 * f );
		VectorSet( at, arm->r.currentOrigin[0] - side * ( 130 + 60 * sin( age * 0.0043f ) ), arm->r.currentOrigin[1] + 120 * sin( age * 0.0031f ), arm->r.currentOrigin[2] + SHIP_MAIN + 235 + 45 * sin( age * 0.006f ) );
		for ( i = 0 ; i < 3 ; i++ ) {
			at[i] = arm->movedir[i] + ( at[i] - arm->movedir[i] ) * f;
		}
		trap_Trace( &tr, who->client->ps.origin, who->r.mins, who->r.maxs, at, who->s.number, CONTENTS_SOLID );
		if ( !tr.startsolid ) {
			VectorCopy( tr.endpos, at );
		}
		VectorCopy( at, who->client->ps.origin );
		VectorCopy( at, who->r.currentOrigin );
		VectorClear( who->client->ps.velocity );
		who->client->ps.stats[STAT_HELD] |= HELD_TENTACLE;
		VectorCopy( at, arm->s.origin2 );
		trap_LinkEntity( who );
		if ( level.time > arm->pain_debounce_time ) {
			arm->pain_debounce_time = level.time + 500;
			G_Damage( who, arm, arm, NULL, NULL, 6, DAMAGE_NO_KNOCKBACK, MOD_KRAKEN );
		}
		return;
	}
}

static void Grip( void ) {
	int			i, side;
	gentity_t	*arm;
	vec3_t		v, at;

	for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
		side = i < 3 ? 1 : -1;
		VectorSet( v, side * ( BG_ShipWidth( armY[i] ) + SHIP_WALL + 48 ), armY[i], 0 );
		BG_FromShip( kr.ship, v, at );
		arm = kr.arm[i] = G_ShipSpawnOn( at, kr.ship, "tentacle", ET_TENTACLE );
		arm->s.generic1 = kr.ship + 2 * i;
		arm->s.otherEntityNum = ENTITYNUM_NONE;
		arm->r.svFlags |= SVF_BROADCAST;
		arm->r.contents = CONTENTS_CORPSE;		// shots hit it, nobody bumps into it
		// over the rail, on the side of the ship
		VectorSet( arm->r.mins, -34, -34, 0 );
		VectorSet( arm->r.maxs, 34, 34, SHIP_MAIN + 230 );
		if ( ( at[0] > ( kr.ship ? SHIP_GAP : -SHIP_GAP ) ) ) {
			arm->r.mins[0] = -78;
		} else {
			arm->r.maxs[0] = 78;
		}
		arm->takedamage = qtrue;
		arm->health = 110 + 40 * level.numPlayingClients;
		if ( arm->health > 420 ) {
			arm->health = 420;
		}
		arm->count = arm->health;
		arm->s.time2 = 100;
		arm->die = Arm_Die;
		arm->pain = Arm_Pain;
		arm->flags |= FL_NO_KNOCKBACK;
		ArmState( arm, TENT_RISES );
		ArmEvent( arm, at, 0 );
		trap_LinkEntity( arm );
	}
}

static void Release( void ) {
	int		i;

	for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
		if ( kr.arm[i] && kr.arm[i]->inuse && kr.arm[i]->s.eType == ET_TENTACLE && kr.arm[i]->s.frame != TENT_LEAVES ) {
			ArmLetGo( kr.arm[i], vec3_origin );
			kr.arm[i]->takedamage = qfalse;
			kr.arm[i]->r.contents = 0;
			trap_LinkEntity( kr.arm[i] );
			ArmState( kr.arm[i], TENT_LEAVES );
			kr.arm[i]->think = G_FreeEntity;
			kr.arm[i]->nextthink = level.time + 2500;
		}
		kr.arm[i] = NULL;
		FreeParts( i );
	}
}

static void Sleep( void ) {
	Release();
	if ( kr.mouth ) {
		G_FreeEntity( kr.mouth );
		kr.mouth = NULL;
	}
	kr.state = K_SLEEPS;
	kr.next = level.time + ( g_kraken.integer < 30 ? 30 : g_kraken.integer ) * ( 800 + rand() % 401 );
}

static void KrakenState( int state ) {
	kr.state = state;
	kr.since = level.time;
}

void G_KrakenClear( void ) {
	memset( &kr, 0, sizeof( kr ) );
	kr.next = level.time + 60000 + rand() % 30001;
	kr.undead = rand() & 1;
}

static void Come( int ship ) {
	kr.ship = ship;
	kr.cut = 0;
	memset( kr.by, 0, sizeof( kr.by ) );
	KrakenState( K_WARNS );
	Tell( KRAKEN_COMES );
	G_LogPrintf( "Kraken: comes for %i\n", ship );
}

static void MouthOpens( int since ) {
	vec3_t	at;

	VectorSet( at, kr.ship ? SHIP_GAP : -SHIP_GAP, 0, 0 );
	kr.mouth = G_ShipSpawnOn( at, -2, "kraken_mouth", ET_MOUTH );
	kr.mouth->ship = 0;
	kr.mouth->s.generic1 = kr.ship;
	kr.mouth->s.time = since;
	kr.mouth->r.svFlags |= SVF_BROADCAST;
	trap_LinkEntity( kr.mouth );
}

// it has the ship in its mouth: 0 = that's still open, 1 = it shuts, 2 = shut
int G_KrakenJaws( int ship ) {
	int		i;

	if ( !kr.mouth || kr.state != K_MOUTH || kr.ship != ship ) {
		return 0;
	}
	if ( !kr.mouth->s.time2 ) {
		if ( bg_ships[ship].org[2] > -JAWS_DEPTH ) {
			return 0;
		}
		kr.mouth->s.time2 = level.time;
		Tell( KRAKEN_SNAPS );
		for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
			if ( kr.arm[i] ) {
				ArmState( kr.arm[i], TENT_LEAVES );		// (out of the way)
				kr.arm[i]->think = G_FreeEntity;
				kr.arm[i]->nextthink = level.time + 2500;
				kr.arm[i] = NULL;
			}
		}
	}
	return level.time - kr.mouth->s.time2 < JAWS_SHUT ? 1 : 2;
}

void G_KrakenFrame( void ) {
	int		i, age = level.time - kr.since;

	if ( level.intermissiontime ) {
		return;
	}
	if ( G_BoardersFrame() && kr.state == K_SLEEPS ) {
		Sleep();		// the undead have their turn: it waits from the beginning
		return;
	}
	if ( kr.state != K_SLEEPS && kr.state != K_LEAVES && ( bg_ships[kr.ship].state == SHIP_LOST || ( kr.state != K_MOUTH && bg_ships[kr.ship].state != SHIP_AFLOAT ) ) ) {
		// it's going down anyway
		if ( kr.state == K_MOUTH ) {
			KrakenState( K_LEAVES );
		} else {
			Tell( KRAKEN_LEAVES );
			Sleep();
		}
		return;
	}
	switch ( kr.state ) {
	case K_SLEEPS:
		if ( bg_ships[0].state != SHIP_AFLOAT || bg_ships[1].state != SHIP_AFLOAT ) {
			Sleep();		// one went down without it: it waits for the next fight, from the beginning
			return;
		}
		if ( !g_kraken.integer || !level.numPlayingClients ) {
			if ( kr.next < level.time + 60000 && !G_LiveWaits() ) {
				kr.next = level.time + 60000;
			}
			return;
		}
		if ( level.time >= kr.next && bg_ships[0].state == SHIP_AFLOAT && bg_ships[1].state == SHIP_AFLOAT ) {
			// where most of them are
			int		on[2] = { 0, 0 };

			for ( i = 0 ; i < level.maxclients ; i++ ) {
				if ( level.clients[i].pers.connected == CON_CONNECTED && level.clients[i].sess.sessionTeam != TEAM_SPECTATOR ) {
					on[level.clients[i].ps.origin[0] > 0]++;
				}
			}
			i = on[0] == on[1] ? rand() & 1 : on[1] > on[0];
			if ( kr.undead ) {
				G_BoardersCome( i );
			} else {
				Come( i );
			}
			kr.undead = !kr.undead;		// they take turns
		}
		return;
	case K_WARNS:
		if ( age > KRAKEN_WARNS ) {
			KrakenState( K_GRIPS );
			Tell( KRAKEN_GRIPS );
			Grip();
		}
		return;
	case K_GRIPS:
		for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
			if ( kr.arm[i] && ( !kr.arm[i]->inuse || kr.arm[i]->s.eType != ET_TENTACLE || kr.arm[i]->s.frame == TENT_LEAVES ) ) {
				kr.arm[i] = NULL;
			}
			if ( kr.arm[i] ) {
				RunArm( kr.arm[i] );
				MoveParts( i );
			}
		}
		if ( kr.cut >= NEED ) {
			gentity_t	*best = NULL;
			float		most = 0.3f;

			for ( i = 0 ; i < level.maxclients ; i++ ) {
				if ( kr.by[i] > 0.4f && g_entities[i].inuse && level.clients[i].pers.connected == CON_CONNECTED ) {
					AddScore( &g_entities[i], level.clients[i].ps.origin, 1 );
				}
				if ( kr.by[i] > most ) {
					most = kr.by[i];
					best = &g_entities[i];
				}
			}
			Tell( KRAKEN_LEAVES );
			G_ShipSay( best && best->client ? va( "The kraken lets go! %s" S_COLOR_WHITE " did the most", best->client->pers.netname ) : "The kraken lets go!" );
			G_LogPrintf( "Kraken: beaten after %i\n", age );
			Sleep();
			return;
		}
		if ( age > GRIP_TIME ) {
			if ( bg_ships[!kr.ship].state != SHIP_AFLOAT ) {
				Tell( KRAKEN_LEAVES );		// (one of them has to stay)
				Sleep();
				return;
			}
			MouthOpens( level.time );
			Tell( KRAKEN_EATS );
			for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
				if ( kr.arm[i] ) {
					ArmLetGo( kr.arm[i], vec3_origin );
					kr.arm[i]->takedamage = qfalse;
					FreeParts( i );
					ArmState( kr.arm[i], TENT_SWAYS );
				}
			}
			KrakenState( K_MOUTH );
		}
		return;
	case K_MOUTH:
		if ( age > MOUTH_TIME && bg_ships[kr.ship].state == SHIP_AFLOAT ) {
			if ( bg_ships[!kr.ship].state != SHIP_AFLOAT ) {
				Tell( KRAKEN_LEAVES );
				Sleep();
				return;
			}
			G_ShipEaten( kr.ship );
		}
		return;
	case K_LEAVES:
		if ( kr.arm[0] || kr.arm[1] || kr.arm[2] || kr.arm[3] || kr.arm[4] || kr.arm[5] ) {
			Release();
		}
		if ( age > 5000 ) {
			Sleep();
		}
		return;
	}
}

// ------------------------------------------------------------ a new version during a match (g_ships.c)

void G_KrakenSave( livePut_t put ) {
	int			i;
	gentity_t	*arm;

	put( va( "kraken %i %i %i %i %i %i\n", kr.state, level.time - kr.since, kr.next - level.time, kr.ship, kr.cut, kr.undead ) );
	for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
		arm = kr.arm[i];
		if ( arm && arm->inuse && arm->s.eType == ET_TENTACLE && arm->s.frame != TENT_LEAVES ) {
			put( va( "arm %i %i %i\n", i, arm->health, arm->count ) );
		}
	}
	if ( kr.mouth && kr.mouth->s.time2 ) {
		put( va( "jaws %i\n", level.time - kr.mouth->s.time2 ) );
	}
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( kr.by[i] && kr.state != K_SLEEPS ) {
			put( va( "armby %i %f\n", i, kr.by[i] ) );
		}
	}
}

qboolean G_KrakenLine( const char *token, char **p ) {
	int			i, state;
	gentity_t	*arm;

	if ( !strcmp( token, "kraken" ) ) {
		state = G_StateInt( p );
		kr.since = level.time - G_StateInt( p );
		kr.next = level.time + G_StateInt( p );
		kr.ship = G_StateInt( p ) & 1;
		kr.cut = G_StateInt( p );
		kr.undead = G_StateInt( p );
		if ( state == K_WARNS ) {
			// nobody has seen much of it yet: it starts again when they're back
			state = K_SLEEPS;
			kr.undead = qfalse;
			kr.next = level.time + 3000;
		}
		kr.state = state < K_SLEEPS || state > K_LEAVES ? K_SLEEPS : state;
		if ( kr.state == K_GRIPS || kr.state == K_MOUTH ) {
			Grip();
			for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
				kr.arm[i]->health = 0;		// (those that are still there have a line of their own)
			}
		}
		if ( kr.state == K_MOUTH || kr.state == K_LEAVES ) {
			MouthOpens( kr.since );
		}
		return qtrue;
	}
	if ( !strcmp( token, "arm" ) ) {
		i = G_StateInt( p );
		state = G_StateInt( p );
		arm = i >= 0 && i < KRAKEN_TENTACLES ? kr.arm[i] : NULL;
		i = G_StateInt( p );
		if ( arm && i > 0 && state > 0 ) {
			arm->health = state;
			arm->count = i;
			arm->s.time2 = 1 + arm->health * 99 / arm->count;
			ArmState( arm, TENT_SWAYS );
			arm->wait = level.time + 2500 + rand() % 2200;
			if ( kr.state == K_MOUTH ) {
				arm->takedamage = qfalse;
			}
		}
		return qtrue;
	}
	if ( !strcmp( token, "jaws" ) ) {
		i = G_StateInt( p );
		if ( kr.mouth ) {
			kr.mouth->s.time2 = level.time - i;
		}
		return qtrue;
	}
	if ( !strcmp( token, "armby" ) ) {
		i = G_StateInt( p ) & ( MAX_CLIENTS - 1 );
		kr.by[i] = atof( COM_Parse( p ) );
		return qtrue;
	}
	return qfalse;
}

void G_KrakenLoaded( void ) {
	int		i;

	for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
		if ( kr.arm[i] && kr.arm[i]->health <= 0 ) {
			G_FreeEntity( kr.arm[i] );
			kr.arm[i] = NULL;
		}
	}
}

// for the bots: something to shoot at
gentity_t *G_KrakenNear( const vec3_t at, float range, vec3_t aim ) {
	int			i;
	gentity_t	*best = NULL;
	vec3_t		v;
	float		d;

	if ( kr.state != K_GRIPS ) {
		return NULL;
	}
	for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
		if ( !kr.arm[i] || !kr.arm[i]->takedamage ) {
			continue;
		}
		VectorAdd( kr.arm[i]->r.absmin, kr.arm[i]->r.absmax, v );
		VectorScale( v, 0.5f, v );
		v[2] = kr.arm[i]->r.currentOrigin[2] + SHIP_MAIN + 120;
		d = Distance( at, v );
		if ( d < range ) {
			range = d;
			best = kr.arm[i];
			VectorCopy( v, aim );
		}
	}
	return best;
}

qboolean G_KrakenCommand( const char *cmd ) {
	char	s[32];
	int		i;

	if ( !Q_stricmp( cmd, "kraken" ) ) {		// ship, or "win"
		trap_Argv( 1, s, sizeof( s ) );
		if ( !Q_stricmp( s, "win" ) ) {
			kr.since = level.time - GRIP_TIME;
		} else if ( s[0] && kr.state == K_SLEEPS ) {
			Come( atoi( s ) & 1 );
		}
		G_Printf( "KRAKEN state %i since %i next %i ship %i cut %i undead %i arms", kr.state, level.time - kr.since, kr.next - level.time, kr.ship, kr.cut, kr.undead );
		for ( i = 0 ; i < KRAKEN_TENTACLES ; i++ ) {
			G_Printf( " %i", kr.arm[i] ? kr.arm[i]->health : 0 );
		}
		G_Printf( "\n" );
		return qtrue;
	}
	return qfalse;
}
