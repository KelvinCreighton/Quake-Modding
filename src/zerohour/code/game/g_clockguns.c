// zerohour: the guns of the clock.
//
// WP_REWIND	who it hits goes back to where they were three seconds ago. If a machine is in
//				that place now, or takes them soon after, it's your kill (G_SentBy).
// WP_COG		a cog with sharp teeth that rolls along the floor and up the walls. Between
//				two gears it gets stuck, and stops them for a moment (G_ClockJam).
// WP_BUBBLE	leaves a bubble (ET_BUBBLE) in which time goes slowly: players, rockets, all.
//				The players' part of that is in PmoveSingle, so it's predicted.

#include "g_local.h"

#define REWIND_STEP			100			// ms between two places we remember
#define REWIND_KEEP			36
#define REWIND_DAMAGE		20
#define REWIND_CREDIT		4000

#define COG_DAMAGE			75
#define COG_LIFE			4200
#define COG_SIZE			7
#define COG_JAM				6000

#define SLOW_FLAG			0x40000000	// (in gentity_t.flags) a missile inside a bubble

typedef struct {
	vec3_t	origin;
	float	yaw;
	int		time;
} place_t;

static place_t		places[MAX_CLIENTS][REWIND_KEEP];
static int			placeNum[MAX_CLIENTS];
static gentity_t	*bubbles[MAX_BUBBLES];

void G_ClockGunsInit( void ) {
	memset( places, 0, sizeof( places ) );
	memset( placeNum, 0, sizeof( placeNum ) );
	memset( bubbles, 0, sizeof( bubbles ) );
}

// ------------------------------------------------------------ rewind

void G_ForgetPlaces( int clientNum ) {
	memset( places[clientNum], 0, sizeof( places[clientNum] ) );
}

// from ClientEndFrame
void G_RememberPlace( gentity_t *ent ) {
	int		n = ent->s.number;
	place_t	*p;

	if ( ent->health <= 0 ) {
		return;
	}
	p = &places[n][placeNum[n] % REWIND_KEEP];
	if ( p->time && level.time - p->time < REWIND_STEP ) {
		return;
	}
	placeNum[n]++;
	p = &places[n][placeNum[n] % REWIND_KEEP];
	VectorCopy( ent->client->ps.origin, p->origin );
	p->yaw = ent->client->ps.viewangles[YAW];
	p->time = level.time;
}

// did somebody send them there? (from G_Damage, for what the map does to you). NULL = no
gentity_t *G_SentBy( gentity_t *targ ) {
	gentity_t	*by;

	if ( !targ->client || !targ->client->sentTime || level.time - targ->client->sentTime > REWIND_CREDIT ) {
		return NULL;
	}
	by = &g_entities[targ->client->sentBy];
	return by->inuse && by->client && by != targ && !OnSameTeam( targ, by ) ? by : NULL;
}

static void G_Rewind( gentity_t *victim, gentity_t *by ) {
	int			i, n = victim->s.number, num, list[MAX_GENTITIES], k;
	place_t		*p, *best = NULL;
	gentity_t	*te;
	trace_t		tr;
	vec3_t		mins, maxs, from, angles;
	qboolean	taken;

	// the oldest one that isn't older than three seconds, and where nobody stands now
	for ( i = 0 ; i < REWIND_KEEP ; i++ ) {
		p = &places[n][( placeNum[n] + 1 + i ) % REWIND_KEEP];
		if ( !p->time || level.time - p->time > REWIND_TIME ) {
			continue;
		}
		VectorAdd( p->origin, victim->r.mins, mins );
		VectorAdd( p->origin, victim->r.maxs, maxs );
		num = trap_EntitiesInBox( mins, maxs, list, MAX_GENTITIES );
		taken = qfalse;
		for ( k = 0 ; k < num ; k++ ) {
			if ( list[k] != n && g_entities[list[k]].client && g_entities[list[k]].health > 0 ) {
				taken = qtrue;
			}
		}
		if ( !taken ) {
			best = p;
			break;
		}
	}
	if ( !best ) {
		return;
	}
	VectorCopy( victim->client->ps.origin, from );
	te = G_TempEntity( from, EV_REWIND );
	VectorCopy( best->origin, te->s.origin2 );
	te->s.otherEntityNum = n;
	te->r.svFlags |= SVF_BROADCAST;

	trap_UnlinkEntity( victim );
	VectorCopy( best->origin, victim->client->ps.origin );
	victim->client->ps.origin[2] += 1;
	VectorClear( victim->client->ps.velocity );
	victim->client->ps.eFlags ^= EF_TELEPORT_BIT;
	victim->client->ps.groundEntityNum = ENTITYNUM_NONE;
	VectorSet( angles, 0, best->yaw, 0 );
	SetClientViewAngle( victim, angles );
	BG_PlayerStateToEntityState( &victim->client->ps, &victim->s, qtrue );
	VectorCopy( victim->client->ps.origin, victim->r.currentOrigin );
	trap_LinkEntity( victim );
	victim->client->sentBy = by->s.number;
	victim->client->sentTime = level.time;
	G_ForgetPlaces( n );

	// is there something else now?
	trap_Trace( &tr, victim->client->ps.origin, victim->r.mins, victim->r.maxs, victim->client->ps.origin, n, MASK_SOLID );
	if ( tr.startsolid ) {
		G_Damage( victim, by, by, NULL, NULL, 1000, DAMAGE_NO_PROTECTION, MOD_CRUSH );
	}
}

void Weapon_Rewind_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	trace_t		tr;
	vec3_t		end;
	gentity_t	*te, *hit;

	VectorMA( start, 8192, dir, end );
	trap_Trace( &tr, start, NULL, NULL, end, ent->s.number, MASK_SHOT );
	te = G_TempEntity( tr.endpos, EV_REWIND_BEAM );
	VectorCopy( start, te->s.origin2 );
	te->s.clientNum = ent->s.clientNum;
	te->s.eventParm = DirToByte( tr.plane.normal );
	SnapVector( te->s.origin2 );
	if ( tr.surfaceFlags & SURF_NOIMPACT ) {
		te->s.eventParm = 255;
	}
	hit = &g_entities[tr.entityNum];
	if ( !hit->takedamage ) {
		return;
	}
	if ( LogAccuracyHit( hit, ent ) ) {
		ent->client->accuracy_hits++;
	}
	G_Damage( hit, ent, ent, dir, tr.endpos, REWIND_DAMAGE * quad, DAMAGE_NO_KNOCKBACK, MOD_REWIND );
	if ( hit->client && hit->health > 0 && !OnSameTeam( hit, ent ) ) {
		G_Rewind( hit, ent );
	}
}

// ------------------------------------------------------------ the cog

static void Cog_Gone( gentity_t *cog ) {
	G_TempEntity( cog->r.currentOrigin, EV_COG_GONE );
	G_FreeEntity( cog );
}

void Weapon_Cog_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*cog = G_Spawn();

	cog->classname = "cog";
	cog->s.eType = ET_MISSILE;
	cog->s.weapon = WP_COG;
	cog->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	cog->r.ownerNum = ent->s.number;
	cog->parent = ent;
	cog->damage = COG_DAMAGE * quad;
	cog->methodOfDeath = MOD_COG;
	cog->clipmask = MASK_SHOT;
	cog->timestamp = level.time;
	cog->count = -1;					// who it hit last
	cog->s.pos.trType = TR_GRAVITY;
	cog->s.pos.trTime = level.time;
	VectorCopy( start, cog->s.pos.trBase );
	VectorScale( dir, COG_SPEED, cog->s.pos.trDelta );
	VectorCopy( cog->s.pos.trDelta, cog->movedir );
	cog->movedir[2] += 60;
	VectorCopy( cog->movedir, cog->s.pos.trDelta );
	VectorCopy( start, cog->r.currentOrigin );
	VectorClear( cog->s.origin2 );		// the surface it rolls on. 0 = it flies
	trap_LinkEntity( cog );
}

static float Bubble_Time( const vec3_t org );

/*
From G_RunMissile, every frame
*/
void G_RunCog( gentity_t *cog ) {
	vec3_t		mins, maxs, end, dir, n, down;
	trace_t		tr;
	gentity_t	*hit, *stuck;
	float		dt = ( level.time - level.previousTime ) * 0.001f, left, k;
	int			i, pass;
	qboolean	rolls = VectorLengthSquared( cog->s.origin2 ) > 0.5f;

	if ( level.time - cog->timestamp > COG_LIFE ) {
		Cog_Gone( cog );
		return;
	}
	if ( cog->s.generic1 ) {
		return;		// stuck between two gears
	}
	dt *= Bubble_Time( cog->r.currentOrigin );
	VectorSet( mins, -COG_SIZE, -COG_SIZE, -COG_SIZE );
	VectorSet( maxs, COG_SIZE, COG_SIZE, COG_SIZE );
	pass = cog->count >= 0 ? cog->count : cog->r.ownerNum;
	if ( !rolls ) {
		cog->movedir[2] -= DEFAULT_GRAVITY * dt;
	}
	left = dt;
	for ( i = 0 ; i < 4 && left > 0.001f ; i++ ) {
		VectorMA( cog->r.currentOrigin, left, cog->movedir, end );
		trap_Trace( &tr, cog->r.currentOrigin, mins, maxs, end, pass, MASK_SHOT );
		if ( tr.startsolid ) {
			// something moved over it
			Cog_Gone( cog );
			return;
		}
		VectorCopy( tr.endpos, cog->r.currentOrigin );
		left *= 1 - tr.fraction;
		if ( tr.fraction == 1 ) {
			break;
		}
		if ( tr.surfaceFlags & SURF_NOIMPACT ) {
			G_FreeEntity( cog );
			return;
		}
		hit = &g_entities[tr.entityNum];
		if ( hit->takedamage ) {
			VectorNormalize2( cog->movedir, dir );
			if ( LogAccuracyHit( hit, cog->parent ) ) {
				cog->parent->client->accuracy_hits++;
			}
			G_Damage( hit, cog, cog->parent, dir, cog->r.currentOrigin, cog->damage, 0, MOD_COG );
			G_AddEvent( cog, EV_COG_CUT, 0 );
			if ( !hit->client ) {
				Cog_Gone( cog );
				return;
			}
			cog->count = pass = tr.entityNum;		// it goes right through
			continue;
		}
		// a floor or a wall: on along that
		VectorCopy( tr.plane.normal, n );
		VectorMA( cog->movedir, -DotProduct( cog->movedir, n ), n, dir );
		if ( rolls ) {
			// into a corner: it climbs, away from what it was rolling on
			k = -DotProduct( cog->movedir, n ) / COG_SPEED;
			VectorMA( dir, COG_SPEED * k, cog->s.origin2, dir );
			VectorMA( dir, -DotProduct( dir, n ), n, dir );
		}
		if ( VectorNormalize( dir ) < 1 ) {
			Cog_Gone( cog );
			return;
		}
		VectorScale( dir, COG_SPEED, cog->movedir );
		VectorCopy( n, cog->s.origin2 );
		rolls = qtrue;
		VectorMA( cog->r.currentOrigin, 0.2f, n, cog->r.currentOrigin );
	}

	if ( rolls ) {
		// still something below it?
		VectorMA( cog->r.currentOrigin, -14, cog->s.origin2, down );
		trap_Trace( &tr, cog->r.currentOrigin, mins, maxs, down, pass, MASK_SOLID );
		if ( tr.fraction == 1 && !tr.startsolid ) {
			VectorClear( cog->s.origin2 );
			rolls = qfalse;
		} else if ( !tr.startsolid ) {
			VectorMA( tr.endpos, 0.2f, tr.plane.normal, cog->r.currentOrigin );
			VectorCopy( tr.plane.normal, cog->s.origin2 );
			VectorMA( cog->movedir, -DotProduct( cog->movedir, cog->s.origin2 ), cog->s.origin2, dir );
			if ( VectorNormalize( dir ) > 1 ) {
				VectorScale( dir, COG_SPEED, cog->movedir );
			}
		}
		stuck = rolls ? G_ClockJam( cog->r.currentOrigin, cog->parent, COG_JAM ) : NULL;
		if ( stuck ) {
			VectorCopy( stuck->s.origin, cog->r.currentOrigin );
			cog->r.currentOrigin[2] += COG_SIZE;
			G_SetOrigin( cog, cog->r.currentOrigin );
			cog->s.generic1 = 1;
			cog->timestamp = level.time + COG_JAM - COG_LIFE;
			trap_LinkEntity( cog );
			return;
		}
	}
	k = Bubble_Time( cog->r.currentOrigin );
	cog->s.pos.trType = TR_LINEAR;
	cog->s.pos.trTime = level.time;
	VectorCopy( cog->r.currentOrigin, cog->s.pos.trBase );
	VectorScale( cog->movedir, k, cog->s.pos.trDelta );
	trap_LinkEntity( cog );
}

// ------------------------------------------------------------ the time bubble

void Weapon_Bubble_Fire( gentity_t *ent, vec3_t start, vec3_t dir ) {
	gentity_t	*m;

	dir[2] += 0.15f;
	VectorNormalize( dir );
	m = fire_grenade( ent, start, dir );
	m->classname = "time bubble";
	m->s.weapon = WP_BUBBLE;
	m->s.eFlags = 0;				// goes off at the first thing it hits
	m->damage = m->splashDamage = 0;
	VectorScale( dir, BUBBLE_SPEED, m->s.pos.trDelta );
	SnapVector( m->s.pos.trDelta );
}

static void Bubble_End( gentity_t *b ) {
	int		i;

	for ( i = 0 ; i < MAX_BUBBLES ; i++ ) {
		if ( bubbles[i] == b ) {
			bubbles[i] = NULL;
		}
	}
	G_FreeEntity( b );
}

void G_SpawnBubble( const vec3_t origin ) {
	gentity_t	*b;
	int			i, oldest = 0;

	for ( i = 0 ; i < MAX_BUBBLES ; i++ ) {
		if ( !bubbles[i] ) {
			oldest = i;
			break;
		}
		if ( bubbles[i]->s.time < bubbles[oldest]->s.time ) {
			oldest = i;
		}
	}
	if ( bubbles[oldest] ) {
		G_FreeEntity( bubbles[oldest] );
	}
	b = bubbles[oldest] = G_Spawn();
	b->classname = "bubble";
	b->s.eType = ET_BUBBLE;
	b->s.time = level.time;
	b->s.time2 = level.time + BUBBLE_TIME;
	VectorCopy( origin, b->s.origin );
	G_SetOrigin( b, b->s.origin );
	VectorSet( b->r.mins, -BUBBLE_RADIUS, -BUBBLE_RADIUS, -BUBBLE_RADIUS );
	VectorSet( b->r.maxs, BUBBLE_RADIUS, BUBBLE_RADIUS, BUBBLE_RADIUS );
	b->think = Bubble_End;
	b->nextthink = b->s.time2;
	b->s.loopSound = G_SoundIndex( "sound/zerohour/bubble.wav" );
	trap_LinkEntity( b );
}

// how fast does time go here? 1 = normal
static float Bubble_Time( const vec3_t org ) {
	int		i;

	if ( G_ClockStill() ) {
		return STILL_SLOW;
	}
	for ( i = 0 ; i < MAX_BUBBLES ; i++ ) {
		if ( bubbles[i] && Distance( org, bubbles[i]->s.origin ) < BUBBLE_RADIUS ) {
			return BUBBLE_SLOW;
		}
	}
	return 1;
}

// a missile goes into or out of a bubble: "k" = how much its time changes
static void Missile_Time( gentity_t *m, float k ) {
	vec3_t	v;
	int		g;

	BG_EvaluateTrajectoryDelta( &m->s.pos, level.time, v );
	VectorCopy( m->r.currentOrigin, m->s.pos.trBase );
	VectorScale( v, k, m->s.pos.trDelta );
	m->s.pos.trTime = level.time;
	if ( m->s.pos.trType == TR_GRAVITY ) {
		g = m->s.pos.trDuration ? m->s.pos.trDuration : DEFAULT_GRAVITY;
		g = g * k * k + 0.5f;
		m->s.pos.trDuration = g < 1 ? 1 : g;
	}
}

// from G_ClockFrame's place in G_RunFrame
void G_BubbleFrame( void ) {
	int			i, dt = level.time - level.previousTime;
	gentity_t	*ent;
	qboolean	in;

	for ( i = 0, ent = g_entities ; i < level.num_entities ; i++, ent++ ) {
		if ( !ent->inuse ) {
			continue;
		}
		if ( i < level.maxclients ) {
			// 2 = the whole clock holds its breath
			ent->client->ps.stats[STAT_SLOW] = G_ClockStill() ? 2 : Bubble_Time( ent->client->ps.origin ) < 1;
			continue;
		}
		if ( ent->s.eType != ET_MISSILE || ent->s.weapon == WP_COG || ent->freeAfterEvent ) {
			continue;
		}
		in = Bubble_Time( ent->r.currentOrigin ) < 1;
		if ( in && !( ent->flags & SLOW_FLAG ) ) {
			ent->flags |= SLOW_FLAG;
			Missile_Time( ent, BUBBLE_SLOW * 0.5f );		// (a rocket is so fast: slower than you)
		} else if ( !in && ( ent->flags & SLOW_FLAG ) ) {
			ent->flags &= ~SLOW_FLAG;
			Missile_Time( ent, 1 / ( BUBBLE_SLOW * 0.5f ) );
			if ( ent->s.pos.trType == TR_GRAVITY ) {
				ent->s.pos.trDuration = 0;
			}
		}
		if ( in && ent->nextthink ) {
			ent->nextthink += dt * ( 1 - BUBBLE_SLOW * 0.5f );
		}
	}
}
