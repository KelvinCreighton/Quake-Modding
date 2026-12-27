/*
broadside: the undead crew. They take turns with the kraken (g_kraken.c decides when, and which ship).

Skeletons and drowned sailors climb out of the sea up the sides of a ship, over the rail, and go for
everybody on it with their cutlasses. Unlike the ghosts of the island (g_ghosts.c) they are flesh and bone:
every gun hurts them. Every fourth one is there for the ship itself and chops holes in it, and so do all
the others when there's nobody to kill: leave them alone and the ship goes down.

s.frame = BOARD_* since s.time, s.generic1 = what it looks like. The way through the ship: G_BoardWay in
g_shipbot.c. What you see: cgame/cg_ghosts.c
*/
#include "g_local.h"

#define MAX_BOARDERS	14		// at once
#define AT_ONCE			6		// for nobody, and more for each player:
#define AT_ONCE_EACH	2
#define IN_ALL			10
#define IN_ALL_EACH		3
#define IN_ALL_MOST		28
#define BOARD_HEALTH	60
#define BOARD_SPEED		235
#define BOARD_DAMAGE	12
#define BOARD_REACH		56
#define SWING_HITS		360		// ms after it starts...
#define SWING_TIME		850		// ...and so long it takes
#define CHOP_HURTS		2		// the ship (it has 1300)
#define BOARD_CLIMB		170
#define BOARD_WARNS		5000	// ms from the first bubbles to the first of them
#define BOARD_STAYS		80000	// then the sea takes the rest back
#define CLIMB_DOWN		260
#define KILLS_A_POINT	3
#define BOARD_CLIP		MASK_PLAYERSOLID

typedef struct {
	gentity_t	*ent, *prey;
	vec3_t		in, out;		// climbs from out to in (without the ship's place)
	vec3_t		way, checkPos;
	int			inWall, nextLook, nextWay, nextCheck, stuck, chopUntil, asideUntil, inwards;
	float		aside, fall, speed, lift;
	qboolean	hit, chops;
} boarder_t;

static boarder_t	boarders[MAX_BOARDERS];
static struct {
	qboolean	on;
	int			ship, since, next, field;
	int			come, all, dead;
	int			by[MAX_CLIENTS];
	vec3_t		org;			// where the ship was
} bd;

void G_BoardersClear( void ) {
	memset( boarders, 0, sizeof( boarders ) );
	memset( &bd, 0, sizeof( bd ) );
}

static gentity_t *BoardEvent( const vec3_t at, int what, int num ) {
	gentity_t	*te = G_TempEntity( (float *)at, EV_BOARD );

	te->s.generic1 = what;
	te->s.otherEntityNum = num;
	te->s.otherEntityNum2 = bd.ship;
	te->s.eventParm = bd.all - bd.dead;		// so many to go
	return te;
}

static void BoardState( boarder_t *b, int state ) {
	b->ent->s.frame = state;
	b->ent->s.time = level.time;
	b->hit = qfalse;
}

static void BoardPlace( gentity_t *ent, const vec3_t org ) {
	VectorCopy( org, ent->r.currentOrigin );
	VectorCopy( org, ent->s.pos.trBase );
	trap_LinkEntity( ent );
}

static void BoardTurn( gentity_t *ent, float yaw, float dt ) {
	float	d = AngleSubtract( yaw, ent->s.apos.trBase[YAW] ), most = 380 * dt;

	ent->s.apos.trBase[YAW] = AngleMod( ent->s.apos.trBase[YAW] + ( d > most ? most : d < -most ? -most : d ) );
	ent->r.currentAngles[YAW] = ent->s.apos.trBase[YAW];
}

// it's no more: the rest is only for the eyes
static void BoardFalls( boarder_t *b, int state ) {
	gentity_t	*ent = b->ent;

	ent->takedamage = qfalse;
	ent->r.contents = 0;
	b->fall = 0;
	BoardState( b, state );
	trap_LinkEntity( ent );
}

static qboolean Blasted( const gentity_t *self, int mod ) {
	return self->health < -45 || mod == MOD_KEG || mod == MOD_CANNON || mod == MOD_ROCKET || mod == MOD_ROCKET_SPLASH || mod == MOD_FLYING || mod == MOD_BLUNDER;
}

static void Board_Die( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	boarder_t	*b = &boarders[self->count];
	gentity_t	*te;
	qboolean	burst = Blasted( self, mod );

	if ( b->ent != self || self->s.frame >= BOARD_FALLS ) {
		return;
	}
	bd.dead++;
	te = BoardEvent( self->r.currentOrigin, burst ? BOARD_BURST : BOARD_KILLED, self->s.number );
	te->r.svFlags |= SVF_BROADCAST;
	BoardFalls( b, burst ? BOARD_GONE : BOARD_FALLS );
	if ( attacker && attacker->client ) {
		if ( ++bd.by[attacker->s.number] % KILLS_A_POINT == 0 ) {
			AddScore( attacker, self->r.currentOrigin, 1 );
		}
	}
}

// (from G_Damage) somebody hit one
void G_BoarderHit( gentity_t *ent, const vec3_t point, int dflags ) {
	vec3_t	at;

	if ( level.time - ent->pain_debounce_time < 80 ) {
		return;
	}
	ent->pain_debounce_time = level.time;
	VectorCopy( ent->r.currentOrigin, at );
	if ( point && !( dflags & DAMAGE_RADIUS ) ) {
		VectorCopy( point, at );
	}
	BoardEvent( at, BOARD_HURT, ent->s.number );
}

static qboolean BoardPrey( const gentity_t *e ) {
	return e->inuse && e->client && e->client->pers.connected == CON_CONNECTED && e->health > 0 && e->client->sess.sessionTeam != TEAM_SPECTATOR
		&& e->client->ps.pm_type == PM_NORMAL && !( e->flags & FL_NOTARGET ) && BG_ShipAt( e->client->ps.origin, 0 ) == bd.ship;
}

// ------------------------------------------------------------ legs

static qboolean BoardStraight( gentity_t *ent, const vec3_t to ) {
	vec3_t	p, end, mins, maxs;
	trace_t	tr;
	int		i, k;

	VectorSet( mins, -14, -14, 0 );
	VectorSet( maxs, 14, 14, 24 );
	trap_Trace( &tr, ent->r.currentOrigin, mins, maxs, to, ent->s.number, MASK_SOLID | CONTENTS_PLAYERCLIP );
	if ( tr.fraction < 1 || tr.startsolid ) {
		return qfalse;
	}
	for ( i = 1 ; i < 6 ; i++ ) {
		for ( k = 0 ; k < 3 ; k++ ) {
			p[k] = ent->r.currentOrigin[k] + ( to[k] - ent->r.currentOrigin[k] ) * i / 6;
		}
		VectorCopy( p, end );
		end[2] -= 70;
		trap_Trace( &tr, p, NULL, NULL, end, ent->s.number, MASK_SOLID );
		if ( tr.fraction == 1 ) {
			return qfalse;
		}
	}
	return qtrue;
}

static qboolean BoardClimbStart( boarder_t *b );

// one step in the direction dir (flat), over stairs, or down. qfalse = something's in the way
static qboolean BoardMove( boarder_t *b, const vec3_t dir, float speed, float dt ) {
	gentity_t	*ent = b->ent;
	vec3_t		org, up, to, down;
	trace_t		tr;
	qboolean	went = qtrue;
	float		step = speed * dt;

	VectorCopy( ent->r.currentOrigin, org );
	VectorCopy( org, to );
	to[2] -= 1.5f;
	trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, BOARD_CLIP );
	if ( tr.startsolid ) {
		if ( tr.entityNum < level.maxclients || ( tr.entityNum < ENTITYNUM_MAX_NORMAL && g_entities[tr.entityNum].s.eType == ET_BOARDER ) ) {
			// in somebody: out of them
			VectorSubtract( org, g_entities[tr.entityNum].r.currentOrigin, down );
			down[0] += crandom();
			down[1] += crandom();
			down[2] = 0;
			VectorNormalize( down );
			VectorMA( org, 120 * dt, down, to );
			trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, MASK_SOLID | CONTENTS_PLAYERCLIP );
			if ( !tr.startsolid ) {
				BoardPlace( ent, tr.endpos );
			}
		} else {
			if ( ++b->inWall > 10 ) {
				b->inWall = 0;		// in a gun or something: out and up again somewhere else
				BoardClimbStart( b );
				return qtrue;
			}
			org[2] += 1;		// (the deck came up)
			BoardPlace( ent, org );
		}
		return qtrue;
	}
	b->inWall = 0;
	if ( tr.fraction == 1 ) {
		b->fall += 800 * dt;
		VectorMA( org, step * 0.8f, dir, to );
		to[2] -= b->fall * dt;
		trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, BOARD_CLIP );
		if ( tr.fraction < 1 && tr.plane.normal[2] < 0.7f ) {
			VectorCopy( tr.endpos, org );
			VectorCopy( org, to );
			to[2] -= b->fall * dt;
			trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, BOARD_CLIP );
		}
		if ( tr.fraction < 1 && tr.plane.normal[2] >= 0.7f ) {
			b->fall = 0;
		}
		BoardPlace( ent, tr.endpos );
		return qtrue;
	}
	b->fall = 0;
	if ( step <= 0 ) {
		return qtrue;
	}

	// up a stair, forward, down again
	VectorCopy( org, up );
	up[2] += 18;
	trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, up, ent->s.number, BOARD_CLIP );
	VectorCopy( tr.endpos, up );
	VectorMA( up, step, dir, to );
	trap_Trace( &tr, up, ent->r.mins, ent->r.maxs, to, ent->s.number, BOARD_CLIP );
	if ( tr.fraction < 1 ) {
		went = tr.fraction > 0.5f;
		// slide along it
		VectorCopy( dir, down );
		VectorMA( down, -DotProduct( down, tr.plane.normal ), tr.plane.normal, down );
		down[2] = 0;
		VectorMA( tr.endpos, step, down, to );
		VectorMA( to, 0.5f, tr.plane.normal, to );
		VectorCopy( tr.endpos, up );
		trap_Trace( &tr, up, ent->r.mins, ent->r.maxs, to, ent->s.number, BOARD_CLIP );
	}
	VectorCopy( tr.endpos, up );
	VectorCopy( up, down );
	down[2] -= 36;
	trap_Trace( &tr, up, ent->r.mins, ent->r.maxs, down, ent->s.number, BOARD_CLIP );
	if ( tr.fraction == 1 ) {
		tr.endpos[2] = org[2];		// over an edge
	}
	BoardPlace( ent, tr.endpos );
	return went;
}

// ------------------------------------------------------------ what they do

static qboolean BoardClimbStart( boarder_t *b ) {
	gentity_t	*ent = b->ent;
	vec3_t		at;

	if ( !G_BoardLanding( bd.ship, b->in, b->out ) ) {
		return qfalse;
	}
	VectorAdd( b->out, bg_ships[bd.ship].org, at );
	at[2] = -70;
	b->fall = 0;
	b->prey = NULL;
	b->stuck = 0;
	b->lift = 44;		// over the rail
	ent->r.contents = CONTENTS_CORPSE;		// (shots hit it, nobody bumps into it)
	ent->s.apos.trBase[YAW] = ent->r.currentAngles[YAW] = b->in[0] > b->out[0] ? 0 : 180;
	BoardState( b, BOARD_CLIMBS );
	BoardPlace( ent, at );
	BoardEvent( at, BOARD_RISES, ent->s.number );
	return qtrue;
}

// one more of them (num: which one of all), nowhere yet
static gentity_t *BoardMake( boarder_t *b, int slot, int num ) {
	gentity_t	*ent = G_Spawn();

	memset( b, 0, sizeof( *b ) );
	b->ent = ent;
	b->chops = num % 4 == 3;
	b->speed = BOARD_SPEED * ( 0.88f + 0.28f * random() );
	ent->classname = "boarder";
	ent->count = slot;
	ent->s.eType = ET_BOARDER;
	ent->s.generic1 = num % GHOST_LOOKS;
	ent->spawnflags = num;
	ent->s.pos.trType = TR_INTERPOLATE;
	ent->s.apos.trType = TR_INTERPOLATE;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->r.ownerNum = ENTITYNUM_NONE;
	VectorSet( ent->r.mins, -15, -15, -24 );
	VectorSet( ent->r.maxs, 15, 15, 32 );
	ent->clipmask = BOARD_CLIP;
	ent->takedamage = qtrue;
	ent->flags |= FL_NO_KNOCKBACK;
	ent->health = BOARD_HEALTH;
	ent->die = Board_Die;
	return ent;
}

static void BoardComes( boarder_t *b, int slot ) {
	gentity_t	*ent = BoardMake( b, slot, bd.come );

	if ( !BoardClimbStart( b ) ) {
		G_FreeEntity( ent );
		b->ent = NULL;
		return;
	}
	bd.come++;
}

static void BoardClimbs( boarder_t *b, float dt ) {
	gentity_t	*ent = b->ent;
	vec3_t		in, out, at, d;
	trace_t		tr;
	float		f, step;

	VectorAdd( b->in, bg_ships[bd.ship].org, in );
	VectorAdd( b->out, bg_ships[bd.ship].org, out );
	VectorCopy( ent->r.currentOrigin, at );
	if ( fabs( at[0] - out[0] ) < 1 && at[2] < in[2] + b->lift ) {
		at[2] += BOARD_CLIMB * dt;
		BoardPlace( ent, at );
		return;
	}
	VectorSubtract( in, at, d );
	d[2] = 0;
	f = VectorNormalize( d );
	step = BOARD_CLIMB * 1.3f * dt;
	if ( f > step ) {
		VectorMA( at, step, d, at );
		BoardPlace( ent, at );
		return;
	}
	// down on the deck, unless somebody is in the way
	at[0] = in[0];
	at[1] = in[1];
	trap_Trace( &tr, at, ent->r.mins, ent->r.maxs, at, ent->s.number, MASK_PLAYERSOLID );
	if ( tr.startsolid && at[2] > in[2] + 2 ) {
		at[2] -= CLIMB_DOWN * dt;		// (under something low)
		BoardPlace( ent, at );
		return;
	}
	if ( tr.startsolid && level.time - ent->s.time < 8000 ) {
		return;
	}
	ent->r.contents = CONTENTS_BODY;
	b->inwards = level.time + 500 + rand() % 900;
	b->nextCheck = level.time + 1000;
	VectorCopy( at, b->checkPos );
	BoardState( b, BOARD_WALKS );
	BoardPlace( ent, at );
}

static void BoardLook( boarder_t *b ) {
	gentity_t	*e;
	vec3_t		d;
	int			i;
	float		dist, near = b->chops ? 230 : 99999;

	b->prey = NULL;
	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( BoardPrey( e ) ) {
			VectorSubtract( e->client->ps.origin, b->ent->r.currentOrigin, d );
			d[2] *= 2;
			dist = VectorLength( d );
			if ( dist < near ) {
				near = dist;
				b->prey = e;
			}
		}
	}
}

static void BoardRuns( boarder_t *b, float dt ) {
	gentity_t	*ent = b->ent, *prey;
	vec3_t		d, dir, land;
	float		flat = 99999, speed = b->speed, yaw = ent->s.apos.trBase[YAW];
	int			age = level.time - ent->s.time, i;
	trace_t		tr;

	if ( BG_ShipAt( ent->r.currentOrigin, 12 ) != bd.ship ) {
		BoardClimbStart( b );		// it fell off: up again
		return;
	}
	if ( level.time >= b->nextLook || ( b->prey && !BoardPrey( b->prey ) ) ) {
		b->nextLook = level.time + 500 + rand() % 300;
		BoardLook( b );
	}
	prey = b->prey;
	if ( prey ) {
		VectorSubtract( prey->client->ps.origin, ent->r.currentOrigin, d );
		flat = sqrt( d[0] * d[0] + d[1] * d[1] );
	}

	if ( ent->s.frame == BOARD_SWINGS ) {
		if ( prey ) {
			yaw = vectoyaw( d );
		}
		if ( !b->hit && age >= SWING_HITS ) {
			b->hit = qtrue;
			BoardEvent( ent->r.currentOrigin, BOARD_SLASH, ent->s.number );
			if ( prey && flat < BOARD_REACH + 10 && fabs( d[2] ) < 62 ) {
				VectorNormalize2( d, dir );
				G_Damage( prey, ent, ent, dir, prey->client->ps.origin, BOARD_DAMAGE, 0, MOD_BOARDER );
			}
		}
		if ( age > SWING_TIME ) {
			BoardState( b, BOARD_WALKS );
		}
		speed *= flat < 40 ? 0 : 0.45f;
	} else if ( prey && flat < BOARD_REACH && fabs( d[2] ) < 56 ) {
		trap_Trace( &tr, ent->r.currentOrigin, NULL, NULL, prey->client->ps.origin, ent->s.number, MASK_SOLID );
		if ( tr.fraction == 1 ) {
			BoardState( b, BOARD_SWINGS );
		}
	}
	if ( ent->s.frame == BOARD_CHOPS ) {
		if ( prey && level.time > b->chopUntil ) {
			BoardState( b, BOARD_WALKS );
		} else {
			if ( !b->hit && age >= SWING_HITS ) {
				b->hit = qtrue;
				BoardEvent( ent->r.currentOrigin, BOARD_CHOP, ent->s.number );
				if ( rand() % 6 == 0 ) {
					G_ShipBreak( bd.ship, ent->r.currentOrigin, 220, ENTITYNUM_NONE );
				}
				G_ShipsHurt( bd.ship, CHOP_HURTS, NULL, NULL );
				if ( b->ent != ent ) {
					return;
				}
			}
			if ( age > SWING_TIME ) {
				BoardState( b, BOARD_CHOPS );
			}
			BoardMove( b, vec3_origin, 0, dt );
			return;
		}
	}

	// ------ the way
	if ( prey ) {
		VectorSubtract( b->way, ent->r.currentOrigin, d );
		d[2] = 0;
		if ( level.time >= b->nextWay || VectorLength( d ) < 14 ) {
			b->nextWay = level.time + 220 + rand() % 120;
			if ( flat < 60 || ( flat < 450 && BoardStraight( ent, prey->client->ps.origin ) ) ) {
				VectorCopy( prey->client->ps.origin, b->way );
			} else if ( ( i = G_BoardWay( ent->r.currentOrigin, b->way, land ) ) == 2 ) {
				// through a hatch, or up a net
				VectorSubtract( land, bg_ships[bd.ship].org, b->in );
				VectorSubtract( b->way, bg_ships[bd.ship].org, b->out );
				b->lift = 6;
				ent->r.contents = CONTENTS_CORPSE;
				VectorCopy( ent->r.currentOrigin, d );
				d[0] = b->way[0];
				d[1] = b->way[1];
				BoardState( b, BOARD_CLIMBS );
				BoardPlace( ent, d );
				return;
			} else if ( !i ) {
				// up a mast, or on a rope: it can't get there
				b->chopUntil = level.time + 2500;
				BoardState( b, BOARD_CHOPS );
				return;
			}
			VectorSubtract( b->way, ent->r.currentOrigin, d );
			d[2] = 0;
		}
		if ( ent->s.frame != BOARD_SWINGS ) {
			yaw = vectoyaw( d );
			if ( level.time < b->asideUntil ) {
				yaw = b->aside;
			}
		}
	} else if ( ent->s.frame != BOARD_SWINGS ) {
		if ( level.time > b->inwards ) {
			BoardState( b, BOARD_CHOPS );
			return;
		}
		speed *= 0.6f;
	}
	if ( flat < 38 ) {
		speed = 0;
	}
	BoardTurn( ent, yaw, dt );
	VectorSet( d, 0, yaw, 0 );
	AngleVectors( d, dir, NULL, NULL );
	if ( !BoardMove( b, dir, speed, dt ) ) {
		// somebody or something in the way: past it
		VectorSet( d, 0, yaw + ( ent->count & 1 ? 70 : -70 ), 0 );
		AngleVectors( d, dir, NULL, NULL );
		BoardMove( b, dir, speed * 0.7f, dt );
	}
	if ( level.time >= b->nextCheck ) {
		if ( speed > 0 && ent->s.frame == BOARD_WALKS && Distance( b->checkPos, ent->r.currentOrigin ) < 24 ) {
			b->aside = yaw + ( rand() & 1 ? 1 : -1 ) * ( 60 + rand() % 70 );
			b->asideUntil = level.time + 400 + rand() % 400;
			if ( ++b->stuck > 3 ) {
				b->stuck = 0;
				b->chopUntil = level.time + 2500;
				BoardState( b, BOARD_CHOPS );
			}
		} else {
			b->stuck = 0;
		}
		VectorCopy( ent->r.currentOrigin, b->checkPos );
		b->nextCheck = level.time + 1000;
	}
}

// ------------------------------------------------------------ all of them

void G_BoardersCome( int ship ) {
	G_BoardersClear();
	bd.on = qtrue;
	bd.ship = ship;
	bd.since = level.time;
	bd.next = level.time + BOARD_WARNS;
	bd.all = IN_ALL + IN_ALL_EACH * level.numPlayingClients;
	if ( bd.all > IN_ALL_MOST ) {
		bd.all = IN_ALL_MOST;
	}
	VectorCopy( bg_ships[ship].org, bd.org );
	BoardEvent( bg_ships[ship].org, BOARD_COMES, 0 )->r.svFlags |= SVF_BROADCAST;
	G_LogPrintf( "Boarders: %i for %i\n", bd.all, ship );
}

static void BoardersEnd( const char *why ) {
	int		i;

	for ( i = 0 ; i < MAX_BOARDERS ; i++ ) {
		if ( boarders[i].ent && boarders[i].ent->s.frame < BOARD_FALLS ) {
			BoardFalls( &boarders[i], BOARD_FALLS );
		}
	}
	BoardEvent( bg_ships[bd.ship].org, BOARD_OVER, 0 )->r.svFlags |= SVF_BROADCAST;
	G_LogPrintf( "Boarders: %s, %i of %i dead after %i\n", why, bd.dead, bd.all, level.time - bd.since );
	bd.on = qfalse;
}

// every frame. qtrue while they're there
qboolean G_BoardersFrame( void ) {
	int			i, n, best = -1, atOnce;
	float		dt = ( level.time - level.previousTime ) * 0.001f, down;
	boarder_t	*b;
	vec3_t		at;

	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	if ( bd.on && level.time >= bd.field ) {
		int		prey[MAX_CLIENTS];

		bd.field = level.time + 300;
		for ( i = n = 0 ; i < level.maxclients ; i++ ) {
			if ( BoardPrey( &g_entities[i] ) ) {
				prey[n++] = i;
			}
		}
		G_BoardField( bd.ship, prey, n );
	}
	down = bg_ships[bd.ship].org[2] - bd.org[2];		// the ship goes up and down, and they with it
	VectorCopy( bg_ships[bd.ship].org, bd.org );
	for ( i = n = 0, b = boarders ; i < MAX_BOARDERS ; i++, b++ ) {
		if ( !b->ent ) {
			continue;
		}
		if ( b->ent->s.frame >= BOARD_FALLS ) {
			if ( level.time - b->ent->s.time > BOARD_LIES || bg_ships[bd.ship].state == SHIP_LOST ) {
				G_FreeEntity( b->ent );
				b->ent = NULL;
				continue;
			}
		} else {
			n++;
		}
		VectorCopy( b->ent->r.currentOrigin, at );
		if ( down && at[2] > -20 ) {
			at[2] += down;
			BoardPlace( b->ent, at );
		}
		if ( b->ent->s.frame >= BOARD_FALLS ) {
			BoardMove( b, vec3_origin, 0, dt );
		} else if ( b->ent->s.frame == BOARD_CLIMBS ) {
			BoardClimbs( b, dt );
		} else {
			BoardRuns( b, dt );
		}
	}
	if ( !bd.on ) {
		return qfalse;
	}
	if ( bg_ships[bd.ship].state != SHIP_AFLOAT ) {
		BoardersEnd( "ship lost" );
		return qfalse;
	}
	if ( bd.dead >= bd.all ) {
		for ( i = 0 ; i < level.maxclients ; i++ ) {
			if ( bd.by[i] && g_entities[i].inuse && level.clients[i].pers.connected == CON_CONNECTED && ( best < 0 || bd.by[i] > bd.by[best] ) ) {
				best = i;
			}
		}
		if ( best >= 0 ) {
			AddScore( &g_entities[best], level.clients[best].ps.origin, 2 );
		}
		G_ShipSay( best >= 0 ? va( "The undead are beaten! %s" S_COLOR_WHITE " killed %i of them", level.clients[best].pers.netname, bd.by[best] ) : "The undead are beaten!" );
		BoardersEnd( "beaten" );
		return qfalse;
	}
	if ( level.time - bd.since > BOARD_STAYS ) {
		G_ShipSay( "The sea takes the undead back" );
		BoardersEnd( "time is up" );
		return qfalse;
	}
	atOnce = AT_ONCE + AT_ONCE_EACH * level.numPlayingClients;
	if ( n < atOnce && bd.come < bd.all && level.time >= bd.next ) {
		for ( i = 0 ; i < MAX_BOARDERS && boarders[i].ent ; i++ ) {
		}
		if ( i < MAX_BOARDERS ) {
			BoardComes( &boarders[i], i );
			bd.next = level.time + 350;
		}
	}
	return qtrue;
}

// ------------------------------------------------------------ a new version during a match (g_ships.c)

void G_BoardersSave( livePut_t put ) {
	int			i;
	boarder_t	*b;
	vec3_t		at;

	if ( !bd.on ) {
		return;
	}
	put( va( "undead %i %i %i %i %i\n", bd.ship, level.time - bd.since, bd.come, bd.all, bd.dead ) );
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( bd.by[i] ) {
			put( va( "undeadby %i %i\n", i, bd.by[i] ) );
		}
	}
	for ( i = 0, b = boarders ; i < MAX_BOARDERS ; i++, b++ ) {
		if ( b->ent && b->ent->s.frame < BOARD_FALLS ) {
			VectorSubtract( b->ent->r.currentOrigin, bg_ships[bd.ship].org, at );
			put( va( "undeadone %i %i %i %i %i %f %f %f", i, b->ent->spawnflags, b->ent->health, b->ent->s.frame == BOARD_CLIMBS, (int)b->ent->r.currentAngles[YAW], b->lift, at[0], at[1] ) );
			put( va( " %f %f %f %f %f %f %f\n", at[2], b->in[0], b->in[1], b->in[2], b->out[0], b->out[1], b->out[2] ) );
		}
	}
}

qboolean G_BoardersLine( const char *token, char **p ) {
	int			i, num, health, climbs, yaw;
	float		lift;
	gentity_t	*ent;
	boarder_t	*b;
	vec3_t		at, in, out;

	if ( !strcmp( token, "undead" ) ) {
		G_BoardersClear();
		bd.on = qtrue;
		bd.ship = G_StateInt( p ) & 1;
		bd.since = level.time - G_StateInt( p );
		bd.next = bd.since + BOARD_WARNS;
		if ( bd.next < level.time + 350 ) {
			bd.next = level.time + 350;
		}
		bd.come = G_StateInt( p );
		bd.all = G_StateInt( p );
		bd.dead = G_StateInt( p );
		VectorCopy( bg_ships[bd.ship].org, bd.org );
		return qtrue;
	}
	if ( !strcmp( token, "undeadby" ) ) {
		i = G_StateInt( p ) & ( MAX_CLIENTS - 1 );
		bd.by[i] = G_StateInt( p );
		return qtrue;
	}
	if ( strcmp( token, "undeadone" ) ) {
		return qfalse;
	}
	i = G_StateInt( p );
	num = G_StateInt( p );
	health = G_StateInt( p );
	climbs = G_StateInt( p );
	yaw = G_StateInt( p );
	lift = atof( COM_Parse( p ) );
	G_StateVec( p, at );
	G_StateVec( p, in );
	G_StateVec( p, out );
	if ( !bd.on || i < 0 || i >= MAX_BOARDERS || boarders[i].ent ) {
		return qtrue;
	}
	b = &boarders[i];
	ent = BoardMake( b, i, num );
	ent->health = health;
	ent->s.apos.trBase[YAW] = ent->r.currentAngles[YAW] = yaw;
	b->lift = lift;
	VectorCopy( in, b->in );
	VectorCopy( out, b->out );
	ent->r.contents = climbs ? CONTENTS_CORPSE : CONTENTS_BODY;
	BoardState( b, climbs ? BOARD_CLIMBS : BOARD_WALKS );
	VectorAdd( at, bg_ships[bd.ship].org, at );
	VectorCopy( at, b->checkPos );
	b->inwards = level.time + 500;
	b->nextCheck = level.time + 1000;
	BoardPlace( ent, at );
	return qtrue;
}

// for the bots: one to shoot at. see = only those in sight
gentity_t *G_BoarderNear( const vec3_t at, float range, qboolean see, int self, vec3_t aim ) {
	int			i;
	gentity_t	*best = NULL, *e;
	float		d;
	trace_t		tr;

	if ( !bd.on ) {
		return NULL;
	}
	for ( i = 0 ; i < MAX_BOARDERS ; i++ ) {
		e = boarders[i].ent;
		if ( !e || !e->takedamage ) {
			continue;
		}
		d = Distance( at, e->r.currentOrigin );
		if ( d >= range ) {
			continue;
		}
		if ( see ) {
			trap_Trace( &tr, at, NULL, NULL, e->r.currentOrigin, self, MASK_SHOT );
			if ( tr.entityNum != e->s.number ) {
				continue;
			}
		}
		range = d;
		best = e;
		VectorCopy( e->r.currentOrigin, aim );
	}
	return best;
}

qboolean G_BoardersCommand( const char *cmd ) {
	char	s[32];
	int		i;

	if ( Q_stricmp( cmd, "boarders" ) ) {		// ship, or "win"
		return qfalse;
	}
	trap_Argv( 1, s, sizeof( s ) );
	if ( !Q_stricmp( s, "win" ) ) {
		for ( i = 0 ; i < MAX_BOARDERS ; i++ ) {
			if ( boarders[i].ent && boarders[i].ent->takedamage ) {
				G_Damage( boarders[i].ent, NULL, NULL, NULL, NULL, 1000, 0, MOD_UNKNOWN );
			}
		}
	} else if ( s[0] && !bd.on ) {
		G_BoardersCome( atoi( s ) & 1 );
	}
	G_Printf( "BOARDERS on %i ship %i come %i dead %i of %i\n", bd.on, bd.ship, bd.come, bd.dead, bd.all );
	for ( i = 0 ; i < MAX_BOARDERS ; i++ ) {
		if ( boarders[i].ent ) {
			G_Printf( " %i state %i at %i %i %i health %i prey %i\n", i, boarders[i].ent->s.frame, (int)boarders[i].ent->r.currentOrigin[0], (int)boarders[i].ent->r.currentOrigin[1],
				(int)boarders[i].ent->r.currentOrigin[2], boarders[i].ent->health, boarders[i].prey ? boarders[i].prey->s.number : -1 );
		}
	}
	return qtrue;
}
