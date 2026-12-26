// zerohour: the clock that is the map.
//
// Everything that turns belongs to a train: gears that drive each other. A train has an
// axle that glows. Shoot it to pieces and the whole train stops, until a drone has mended
// it, or somebody shoots it again (that kicks it back to life). A cog from the cog launcher
// between two teeth stops it too, for a moment. Who's between the teeth when it starts
// again, is killed by whoever made it start.
//
// In the map these are func_static with a key "clock" (that's a name the bots know):
//	gear		turns. "ratio" = degrees a second, "axis" x y z
//	lift		up and down. "height", "period"
//	hammer		falls, and goes up slowly. "height" (down), "period", "phase"
//	pendulum	"swing" = degrees to each side, "period"
//	axle		"train"
//	hand		"strike" 1: once round until the clock strikes. 0: once round in a match
//	bell		swings when it strikes
//	vault		a door that's open every other strike. "side" 0 or 1, "height"
// And the points clock_mesh (where teeth meet), clock_dock (where a drone waits),
// clock_ring (in the void, throws you back up).

#include "g_local.h"

#define MAX_TRAINS			4
#define MAX_MESHES			16
#define MAX_RINGS			8
#define SPEED_UP			1300		// ms from standing still to full speed
#define SLOW_DOWN			700
#define AXLE_HEALTH			45
#define KICK_HEALTH			100			// damage that starts a broken one
#define REPAIR_TIME			25000
#define DRONE_WAIT			3500		// ms after it breaks, the drone leaves
#define DRONE_SPEED			190
#define START_CREDIT		3000		// ms after a start its victims are yours
#define MESH_REACH			25			// from the middle between the teeth

typedef enum { CK_NONE, CK_GEAR, CK_LIFT, CK_HAMMER, CK_PENDULUM, CK_AXLE, CK_HAND, CK_BELL, CK_VAULT } clockKind_t;

typedef struct {
	float		phase;			// seconds it has turned, back counts back
	float		run;			// the same, always forward
	float		speed;			// -1 to 1
	int			broken;			// time it broke, 0 = no
	int			jammed;			// until
	int			by;				// who stopped it, client number + 1
	int			startedBy, startedTime;
	gentity_t	*axle, *drone;
	float		axleHealth;
} train_t;

static train_t		trains[MAX_TRAINS];
static gentity_t	*meshes[MAX_MESHES];
static int			numMeshes;
static gentity_t	*rings[MAX_RINGS];
static int			numRings;
static int			direction, strikes, nextStrike, lastStrike, lastTick;
static gentity_t	*clockEnt;
static int			nextToll, tolls;
static qboolean		wasStill;
static int			pausedAt, pausedUntil, ringer;	// somebody hit the bell. ringer = client number + 1
static qboolean		inPause;
static int			breakSound, startSound, tickSound, bellSound, mendSound, stillSound, boomSound;

void G_ClockInit( void ) {
	memset( trains, 0, sizeof( trains ) );
	numMeshes = 0;
	numRings = 0;
	direction = 1;
	strikes = 0;
	lastStrike = 0;
	lastTick = 0;
	nextStrike = 0;
	tolls = 0;
	wasStill = qfalse;
	pausedAt = pausedUntil = ringer = 0;
	inPause = qfalse;
	clockEnt = NULL;
}

// the last moment before it strikes: time stands still
qboolean G_ClockStill( void ) {
	return clockEnt && nextStrike && nextStrike - level.time < STILL_TIME && !level.intermissiontime;
}

static qboolean Clock_Paused( void ) {
	return pausedUntil > level.time;
}

static float Train_Speed( int n, float speed, float dt ) {
	const train_t	*t = &trains[n];
	float			want = t->broken || t->jammed > level.time ? 0 : direction, step;
	qboolean		still = G_ClockStill();

	if ( Clock_Paused() ) {
		still = qtrue;
	}
	if ( still ) {
		want = 0;
	} else if ( lastStrike && level.time - lastStrike < WILD_TIME ) {
		want *= WILD_SPEED;
	}
	step = dt * 1000.0f / ( still ? 350 : want == 0 ? SLOW_DOWN : SPEED_UP );
	if ( fabs( want ) > 1 || fabs( speed ) > 1 ) {
		step *= 2;
	}
	if ( speed < want ) {
		speed += step;
		return speed > want ? want : speed;
	}
	speed -= step;
	return speed < want ? want : speed;
}

// where a mover is. "ahead" = seconds from now
static float Clock_Value( const gentity_t *ent, float ahead ) {
	const train_t	*t = &trains[ent->clockTrain];
	float			phase = t->phase + t->speed * ahead, run = t->run + fabs( t->speed ) * ahead, f, sec;

	switch ( ent->clock ) {
	case CK_GEAR:
		return ent->clockBase + ent->clockRate * phase;
	case CK_LIFT:
		f = run / ent->clockPeriod + ent->clockPhase;
		f -= floor( f );
		// waits, goes up, waits, goes down
		f = f < 0.25f ? 0 : f < 0.5f ? ( f - 0.25f ) * 4 : f < 0.75f ? 1 : ( 1 - f ) * 4;
		return ent->clockRate * f * f * ( 3 - 2 * f );
	case CK_HAMMER:
		sec = ( run / ent->clockPeriod + ent->clockPhase );
		sec = ( sec - floor( sec ) ) * ent->clockPeriod;
		f = sec < 0.2f ? sec / 0.2f : sec < 0.8f ? 1 : 1 - ( sec - 0.8f ) / 1.5f;
		return -ent->clockRate * ( f < 0 ? 0 : f < 1 && sec < 0.2f ? f * f : f );
	case CK_PENDULUM:
		return ent->clockRate * sin( run * 2 * M_PI / ent->clockPeriod );
	case CK_HAND:
		if ( ent->clockRate ) {
			return 360 * ( 1 - ( nextStrike - level.time - ( Clock_Paused() ? 0 : ahead * 1000 ) ) / (float)STRIKE_TIME );
		}
		f = g_timelimit.integer > 0 ? g_timelimit.integer * 60000.0f : 900000.0f;
		if ( Clock_Paused() ) {
			return 360 * ( pausedAt - level.startTime ) / f;
		}
		return 360 * ( level.time + ahead * 1000 - level.startTime ) / f;
	case CK_BELL:
		sec = lastStrike > pausedAt ? lastStrike : pausedAt;
		sec = sec ? ( level.time - sec ) * 0.001f + ahead : 99;
		return sec > 12 ? 0 : 46 * ( 1 - sec / 12 ) * ( 1 - sec / 12 ) * sin( sec * 3.6f );
	case CK_VAULT:
		sec = lastStrike ? ( level.time - lastStrike ) * 0.001f + ahead : 99;
		f = sec > 1.5f ? 1 : sec / 1.5f;
		return ent->clockRate * ( ( strikes & 1 ) == ent->clockSide ? f : 1 - f );
	default:
		return 0;
	}
}

static trajectory_t *Clock_Trajectory( gentity_t *ent ) {
	return ent->clock == CK_LIFT || ent->clock == CK_HAMMER || ent->clock == CK_VAULT ? &ent->s.pos : &ent->s.apos;
}

/*
The clients (and G_MoverTeam) go on along a straight line from here, so only tell them
something new when that isn't good enough any more
*/
static void Clock_Move( gentity_t *ent, float dt ) {
	trajectory_t	*tr = Clock_Trajectory( ent );
	int				axis = ent->clockAxis;
	float			now, next, was, will;
	vec3_t			v;

	now = Clock_Value( ent, 0 );
	next = Clock_Value( ent, dt );
	if ( tr == &ent->s.pos ) {
		now += ent->pos1[2];
		next += ent->pos1[2];
	}
	BG_EvaluateTrajectory( tr, level.time, v );
	was = v[axis];
	BG_EvaluateTrajectory( tr, level.time + dt * 1000, v );
	will = v[axis];
	if ( fabs( was - now ) < 0.015f && fabs( will - next ) < 0.02f ) {
		return;
	}
	tr->trTime = level.time;
	tr->trBase[axis] = now;
	tr->trDelta[axis] = ( next - now ) / dt;
	// (it has to be one that G_RunMover looks at, also for the last step before it stands still)
	tr->trType = TR_LINEAR;
	if ( tr == &ent->s.pos ) {
		tr->trBase[0] = ent->pos1[0];
		tr->trBase[1] = ent->pos1[1];
	}
}

static void Clock_Sound( gentity_t *at, int sound ) {
	gentity_t	*te;
	vec3_t		mid;

	VectorAdd( at->r.absmin, at->r.absmax, mid );
	VectorScale( mid, 0.5f, mid );
	te = G_TempEntity( mid, EV_GENERAL_SOUND );
	te->s.eventParm = sound;
}

static void Clock_GlobalSound( int sound ) {
	gentity_t	*te = G_TempEntity( vec3_origin, EV_GLOBAL_SOUND );

	te->s.eventParm = sound;
	te->r.svFlags |= SVF_BROADCAST;
}

// ------------------------------------------------------------ axles and drones

static void Train_Start( int n, int by ) {
	train_t	*t = &trains[n];

	if ( by ) {
		t->startedBy = by;
		t->startedTime = level.time;
	}
	t->broken = 0;
	t->axleHealth = AXLE_HEALTH;
	if ( t->axle ) {
		t->axle->s.frame = 0;
		t->axle->s.time = level.time;
		Clock_Sound( t->axle, startSound );
	}
}

static void Train_Break( int n, gentity_t *attacker ) {
	train_t	*t = &trains[n];

	t->broken = level.time;
	t->by = attacker && attacker->client ? attacker->s.number + 1 : 0;
	t->axleHealth = KICK_HEALTH;
	t->axle->s.frame = 1;
	t->axle->s.time = level.time;
	Clock_Sound( t->axle, breakSound );
}

// from G_Damage
void G_AxleDamage( gentity_t *axle, gentity_t *attacker, int damage ) {
	train_t	*t = &trains[axle->clockTrain];

	if ( !attacker || !attacker->client || level.time - axle->s.time < 800 ) {
		return;		// (the shot that broke it doesn't start it again too)
	}
	t->axleHealth -= damage;
	if ( t->axleHealth > 0 ) {
		return;
	}
	if ( t->broken ) {
		Train_Start( axle->clockTrain, attacker->s.number + 1 );
	} else {
		Train_Break( axle->clockTrain, attacker );
	}
}

/*
From G_Damage: a player hits the bell. The clock and all it drives stand still for a while,
and so does its countdown. What it does to who did that comes in the next frame (Pause_Frame):
their shot isn't over yet
*/
void G_RingBell( gentity_t *attacker ) {
	if ( !attacker || !attacker->client || attacker->health <= 0 || !nextStrike || level.intermissiontime
		|| level.time < pausedUntil + ( pausedUntil ? PAUSE_REST : 0 ) ) {
		return;
	}
	// it's about to strike, or just did
	if ( nextStrike - level.time < 11000 || ( lastStrike && level.time - lastStrike < 8000 ) ) {
		return;
	}
	pausedAt = level.time;
	pausedUntil = level.time + PAUSE_TIME;
	ringer = attacker->s.number + 1;
	inPause = qtrue;
	Clock_GlobalSound( bellSound );
	trap_SendServerCommand( -1, va( "print \"%s" S_COLOR_WHITE " rang the bell: the clock stands still\n\"", attacker->client->pers.netname ) );
}

// the bottom of the tower, on the side where nobody is
static void Pause_Teleport( gentity_t *ent ) {
	static vec3_t	spots[] = { { 480, 480, 25 }, { -480, 480, 25 }, { 480, -480, 25 }, { -480, -480, 25 } };
	vec3_t	angles;
	int		i, j, best = 0;
	float	d, near, far = -1;

	for ( i = 0 ; i < ARRAY_LEN( spots ) ; i++ ) {
		near = 99999;
		for ( j = 0 ; j < level.maxclients ; j++ ) {
			if ( !g_entities[j].inuse || g_entities[j].health <= 0 || &g_entities[j] == ent ) {
				continue;
			}
			d = Distance( g_entities[j].client->ps.origin, spots[i] );
			if ( d < near ) {
				near = d;
			}
		}
		near += random() * 100;
		if ( near > far ) {
			far = near;
			best = i;
		}
	}
	// looking at the middle
	VectorSet( angles, -spots[best][0], -spots[best][1], 0 );
	vectoangles( angles, angles );
	TeleportPlayer( ent, spots[best], angles );
	VectorClear( ent->client->ps.velocity );
}

static void Pause_Frame( void ) {
	int			i, dt = level.time - level.previousTime;
	gentity_t	*ent;

	if ( !inPause ) {
		return;
	}
	if ( ringer > 0 && level.time > pausedAt ) {
		ent = &g_entities[ringer - 1];
		if ( ent->inuse && ent->client && ent->health > 0 && ent->client->sess.sessionTeam != TEAM_SPECTATOR ) {
			Pause_Teleport( ent );
		}
		ringer = -ringer;
	}
	if ( !Clock_Paused() ) {
		// it goes on. Who stands between the teeth now has the one who rang to thank for it
		inPause = qfalse;
		dt -= level.time - pausedUntil;
		level.startTime += PAUSE_TIME;
		trap_SetConfigstring( CS_LEVEL_START_TIME, va( "%i", level.startTime ) );
		for ( i = 0 ; i < MAX_TRAINS ; i++ ) {
			if ( ringer && !trains[i].broken && !trains[i].jammed ) {
				trains[i].startedBy = abs( ringer );
				trains[i].startedTime = level.time;
			}
		}
		Clock_GlobalSound( startSound );
	}
	// everything that waits for something waits longer
	nextStrike += dt;
	for ( i = 0 ; i < MAX_TRAINS ; i++ ) {
		if ( trains[i].broken ) {
			trains[i].broken += dt;
		}
		if ( trains[i].jammed ) {
			trains[i].jammed += dt;
		}
	}
	for ( i = MAX_CLIENTS, ent = &g_entities[i] ; i < level.num_entities ; i++, ent++ ) {
		if ( ent->inuse && ent->s.eType == ET_ITEM && ent->nextthink > level.previousTime ) {
			ent->nextthink += dt;
		}
	}
}

static void Drone_FlyTo( gentity_t *d, const vec3_t to ) {
	vec3_t	dir;
	float	len;

	BG_EvaluateTrajectory( &d->s.pos, level.time, d->r.currentOrigin );
	VectorCopy( d->r.currentOrigin, d->s.pos.trBase );
	VectorSubtract( to, d->r.currentOrigin, dir );
	len = VectorNormalize( dir );
	VectorScale( dir, DRONE_SPEED, d->s.pos.trDelta );
	d->s.pos.trType = TR_LINEAR_STOP;
	d->s.pos.trTime = level.time;
	d->s.pos.trDuration = len * 1000 / DRONE_SPEED + 1;
	VectorCopy( to, d->pos2 );
}

/*
s.generic1: 0 = in its dock, 1 = on its way, 2 = mending. s.origin2 = the axle
*/
static void Drone_Frame( int n ) {
	train_t		*t = &trains[n];
	gentity_t	*d = t->drone;
	int			since = level.time - t->broken;

	if ( !d ) {
		if ( t->broken && since > REPAIR_TIME ) {
			Train_Start( n, 0 );
		}
		return;
	}
	BG_EvaluateTrajectory( &d->s.pos, level.time, d->r.currentOrigin );
	trap_LinkEntity( d );
	if ( t->broken ) {
		if ( since > DRONE_WAIT && d->s.generic1 == 0 ) {
			d->s.generic1 = 1;
			Drone_FlyTo( d, d->pos1 );
		} else if ( d->s.generic1 == 1 && level.time > d->s.pos.trTime + d->s.pos.trDuration ) {
			d->s.generic1 = 2;
			d->s.loopSound = mendSound;
		}
		if ( since > REPAIR_TIME && d->s.generic1 == 2 ) {
			Train_Start( n, 0 );
		}
	} else if ( d->s.generic1 ) {
		// done, or somebody was faster
		d->s.generic1 = 0;
		d->s.loopSound = 0;
		Drone_FlyTo( d, d->s.angles2 );
	}
}

/*QUAKED clock_dock (0 .5 .8) (-16 -16 -16) (16 16 16)
Where the drone of a "train" waits. "hover" = where it stands to mend the axle
*/
void SP_clock_dock( gentity_t *ent ) {
	G_SpawnVector( "hover", "0 0 0", ent->pos1 );
	G_SpawnInt( "train", "0", &ent->clockTrain );
	ent->clockTrain &= MAX_TRAINS - 1;
	ent->s.eType = ET_DRONE;
	VectorCopy( ent->s.origin, ent->s.angles2 );
	G_SetOrigin( ent, ent->s.origin );
	VectorSet( ent->r.mins, -16, -16, -16 );
	VectorSet( ent->r.maxs, 16, 16, 16 );
	trains[ent->clockTrain].drone = ent;
	if ( trains[ent->clockTrain].axle ) {
		VectorCopy( trains[ent->clockTrain].axle->s.origin, ent->s.origin2 );
	}
	trap_LinkEntity( ent );
}

// ------------------------------------------------------------ crushing

// who gets the kill when this train eats somebody? (NULL: nobody)
static gentity_t *Train_Killer( int n, gentity_t *victim ) {
	gentity_t	*by;

	if ( !trains[n].startedBy || level.time - trains[n].startedTime > START_CREDIT ) {
		return NULL;
	}
	by = &g_entities[trains[n].startedBy - 1];
	return by->inuse && by->client && by != victim ? by : NULL;
}

/*
From G_MoverPush: "other" is stuck between the clock and something else. The clock doesn't
wait for anybody
*/
void G_ClockCrush( gentity_t *ent, gentity_t *other ) {
	gentity_t	*by;

	if ( !other->takedamage ) {
		return;		// (an item: it stays where it was)
	}
	by = Train_Killer( ent->clockTrain, other );
	G_Damage( other, ent, by ? by : ent, NULL, NULL, 1000, DAMAGE_NO_PROTECTION, ent->clock == CK_GEAR ? MOD_GEARS : MOD_CRUSH );
}

// How players move: like trap_Trace, but out of a shut vault you can always go (BG_VaultSide)
void G_PlayerTrace( trace_t *results, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int passEntityNum, int contentmask ) {
	gentity_t			*open;
	gentity_t			*ent;
	vec3_t				lo, hi;
	int					i, side, contents;

	open = NULL;
	contents = 0;
	if ( start[1] > 800 ) {		// (both are at the north wall)
		for ( i = MAX_CLIENTS ; i < level.num_entities ; i++ ) {
			ent = &g_entities[i];
			if ( ent->clock != CK_VAULT || !ent->inuse ) {
				continue;
			}
			side = BG_VaultSide( ent->r.currentOrigin, start );
			if ( side == 1 ) {
				VectorAdd( start, mins, lo );
				VectorAdd( start, maxs, hi );
				side = trap_EntityContact( lo, hi, ent ) ? 2 : 0;
			}
			if ( side ) {
				open = ent;
				contents = ent->r.contents;
				ent->r.contents = 0;
				break;
			}
		}
	}
	trap_Trace( results, start, mins, maxs, end, passEntityNum, contentmask );
	if ( open ) {
		open->r.contents = contents;
	}
}

// From G_MoverPush: a door that shuts doesn't hurt anybody
qboolean G_ClockGentle( gentity_t *ent, gentity_t *other ) {
	return ent->clock == CK_VAULT && other->client;
}

// From G_MoverPush: in the way of something sharp? qtrue = that was it
qboolean G_ClockCut( gentity_t *ent, gentity_t *other ) {
	if ( ent->clock != CK_PENDULUM || other->s.groundEntityNum == ent->s.number || !other->takedamage
		|| fabs( trains[ent->clockTrain].speed ) < 0.3f ) {
		return qfalse;
	}
	G_Damage( other, ent, ent, NULL, NULL, 1000, DAMAGE_NO_PROTECTION, MOD_SLICE );
	return qtrue;
}

static void Mesh_Frame( gentity_t *m ) {
	int			i;
	gentity_t	*ent, *by;
	vec3_t		d;
	float		speed = fabs( trains[m->clockTrain].speed );

	m->s.generic1 = 100 * speed;		// for the clients: sparks
	if ( speed < 0.15f ) {
		return;
	}
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		ent = &g_entities[i];
		if ( !ent->inuse || ent->health <= 0 || ent->client->noclip || ent->client->sess.sessionTeam == TEAM_SPECTATOR
			|| ent->client->ps.pm_type != PM_NORMAL || ent->client->ps.groundEntityNum == ENTITYNUM_NONE ) {
			continue;		// (you can jump over it)
		}
		VectorSubtract( ent->client->ps.origin, m->s.origin, d );
		if ( fabs( d[2] - 24 ) > 20 || d[0] * d[0] + d[1] * d[1] > MESH_REACH * MESH_REACH ) {
			continue;
		}
		by = Train_Killer( m->clockTrain, ent );
		G_Damage( ent, m, by ? by : m, NULL, NULL, 1000, DAMAGE_NO_PROTECTION, MOD_GEARS );
	}
}

/*QUAKED clock_mesh (0 .5 .8) (-16 -16 -16) (16 16 16)
Where the teeth of two gears of "train" meet, at the height of their top
*/
void SP_clock_mesh( gentity_t *ent ) {
	G_SpawnInt( "train", "0", &ent->clockTrain );
	ent->clockTrain &= MAX_TRAINS - 1;
	ent->s.eType = ET_MESH;
	G_SetOrigin( ent, ent->s.origin );
	VectorSet( ent->r.mins, -16, -16, -8 );
	VectorSet( ent->r.maxs, 16, 16, 24 );
	trap_LinkEntity( ent );
	if ( numMeshes < MAX_MESHES ) {
		meshes[numMeshes++] = ent;
	}
}

/*
A cog rolls by: does it get stuck between the teeth? (g_clockguns.c). Returns where
*/
gentity_t *G_ClockJam( const vec3_t org, gentity_t *by, int msec ) {
	int			i;
	train_t		*t;

	for ( i = 0 ; i < numMeshes ; i++ ) {
		t = &trains[meshes[i]->clockTrain];
		if ( t->broken || t->jammed > level.time || Distance( org, meshes[i]->s.origin ) > 62 ) {
			continue;
		}
		t->jammed = level.time + msec;
		t->by = by && by->client ? by->s.number + 1 : 0;
		Clock_Sound( meshes[i], breakSound );
		return meshes[i];
	}
	return NULL;
}

// ------------------------------------------------------------ rings in the void

/*
Who falls through it lands at "land", from wherever in the ring they are. (A trigger_push
gives everybody the same push, that's why this isn't one)
*/
static void Ring_Frame( gentity_t *r ) {
	int			i;
	gentity_t	*ent;
	vec3_t		d;
	float		up, down, g = g_gravity.value;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		ent = &g_entities[i];
		if ( !ent->inuse || ent->health <= 0 || ent->client->ps.pm_type != PM_NORMAL || ent->client->ps.velocity[2] > 200 ) {
			continue;
		}
		VectorSubtract( ent->client->ps.origin, r->s.origin, d );
		// (so fast that it can be 80 units a frame)
		if ( d[2] > 30 || d[2] < -110 || d[0] * d[0] + d[1] * d[1] > r->splashRadius * r->splashRadius ) {
			continue;
		}
		up = sqrt( 2 * ( r->pos2[2] - ent->client->ps.origin[2] ) / g );
		down = sqrt( 2 * ( r->pos2[2] - r->pos1[2] - 24 ) / g );
		ent->client->ps.velocity[0] = ( r->pos1[0] - ent->client->ps.origin[0] ) / ( up + down );
		ent->client->ps.velocity[1] = ( r->pos1[1] - ent->client->ps.origin[1] ) / ( up + down );
		ent->client->ps.velocity[2] = up * g;
		// they can't steer until they land, or they miss the tower
		ent->client->ps.pm_flags = ( ent->client->ps.pm_flags & ~PMF_PAD_FLIGHT ) | PMF_RING_FLIGHT;
		G_AddEvent( ent, EV_JUMP_PAD, 0 );
	}
}

/*QUAKED clock_ring (0 .5 .8) (-16 -16 -16) (16 16 16)
"radius", "land" = where you come down, "apex" = how high it throws
*/
void SP_clock_ring( gentity_t *ent ) {
	G_SpawnVector( "land", "0 0 0", ent->pos1 );
	G_SpawnFloat( "apex", "1000", &ent->pos2[2] );
	G_SpawnInt( "radius", "200", &ent->splashRadius );
	if ( numRings < MAX_RINGS ) {
		rings[numRings++] = ent;
	}
}

// ------------------------------------------------------------ the clock strikes

static void Clock_Strike( void ) {
	int			i;
	gentity_t	*ent;
	vec3_t		dir;

	lastStrike = level.time;
	nextStrike = level.time + STRIKE_TIME;
	strikes++;
	direction = -direction;
	clockEnt->s.time = nextStrike;
	clockEnt->s.time2 = lastStrike;
	clockEnt->s.generic1 = strikes & 1;
	Clock_GlobalSound( bellSound );
	Clock_GlobalSound( boomSound );
	tolls = TOLLS - 1;
	nextToll = level.time + TOLL_TIME;

	// nobody can stand next to that bell
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		ent = &g_entities[i];
		if ( !ent->inuse || ent->health <= 0 || ent->client->sess.sessionTeam == TEAM_SPECTATOR || ent->client->noclip ) {
			continue;
		}
		if ( ent->client->ps.origin[2] < CLOCK_ROOF ) {
			// the blow goes through the whole tower and lifts everybody off their feet
			if ( ent->client->ps.groundEntityNum != ENTITYNUM_NONE && ent->client->ps.velocity[2] < 330 ) {
				ent->client->ps.velocity[2] = 330;
				ent->client->ps.groundEntityNum = ENTITYNUM_NONE;
			}
			continue;
		}
		VectorCopy( ent->client->ps.origin, dir );
		dir[2] = 0;
		if ( VectorNormalize( dir ) < 1 ) {
			dir[0] = 1;
		}
		VectorScale( dir, 900, ent->client->ps.velocity );
		ent->client->ps.velocity[2] = 380;
		ent->client->ps.pm_time = 200;
		ent->client->ps.pm_flags |= PMF_TIME_KNOCKBACK;
	}
}

// g_live.c: a new version during a match. The clock goes on where it was
char *G_ClockSave( void ) {
	return va( "clock %i %i\n", strikes, nextStrike - level.time );
}

void G_ClockLoad( int struck, int left ) {
	strikes = struck;
	direction = ( strikes & 1 ) ? -1 : 1;
	nextStrike = level.time + ( left > 1000 ? left : 1000 );
}

// for testing: "clockstrike" in the console of the server
qboolean G_ClockCommand( const char *cmd ) {
	char	arg[16];
	int		n;

	if ( !Q_stricmp( cmd, "clockstrike" ) ) {
		nextStrike = level.time + 10500;
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "clockbell" ) ) {
		G_RingBell( &g_entities[0] );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "clockbreak" ) ) {
		trap_Argv( 1, arg, sizeof( arg ) );
		n = atoi( arg ) & ( MAX_TRAINS - 1 );
		if ( trains[n].axle ) {
			if ( trains[n].broken ) {
				Train_Start( n, 0 );
			} else {
				Train_Break( n, NULL );
			}
		}
		return qtrue;
	}
	return qfalse;
}

/*
================
G_ClockFrame

At the start of every frame, before anything moves
================
*/
void G_ClockFrame( void ) {
	int			i, stopped, left;
	train_t		*t;
	gentity_t	*ent;
	float		dt = ( level.time - level.previousTime ) * 0.001f;

	if ( !clockEnt || dt <= 0 || level.intermissiontime ) {
		return;
	}
	if ( !nextStrike ) {
		nextStrike = level.time + STRIKE_TIME;
	}
	Pause_Frame();
	stopped = 0;
	for ( i = 0, t = trains ; i < MAX_TRAINS ; i++, t++ ) {
		t->phase += t->speed * dt;
		t->run += fabs( t->speed ) * dt;
		if ( t->jammed && t->jammed <= level.time ) {
			t->jammed = 0;
			if ( !t->broken ) {
				Train_Start( i, t->by );
			}
		}
		t->speed = Train_Speed( i, t->speed, dt );
		Drone_Frame( i );
		if ( t->broken || t->jammed ) {
			stopped |= 1 << i;
		}
	}
	if ( G_ClockStill() && !wasStill ) {
		Clock_GlobalSound( stillSound );
	}
	wasStill = G_ClockStill();
	if ( level.time >= nextStrike ) {
		Clock_Strike();
	} else if ( tolls && level.time >= nextToll ) {
		tolls--;
		nextToll += TOLL_TIME;
		Clock_GlobalSound( bellSound );
	}
	clockEnt->s.time = nextStrike;
	clockEnt->s.apos.trTime = pausedUntil;
	clockEnt->s.frame = stopped;
	left = ( nextStrike - level.time ) / 1000;
	if ( left < 10 && left != lastTick ) {
		Clock_GlobalSound( tickSound );
	}
	lastTick = left;

	for ( i = MAX_CLIENTS, ent = &g_entities[i] ; i < level.num_entities ; i++, ent++ ) {
		if ( ent->inuse && ent->clock && ent->clock != CK_AXLE ) {
			Clock_Move( ent, dt );
		}
	}
	for ( i = 0 ; i < numMeshes ; i++ ) {
		Mesh_Frame( meshes[i] );
	}
	for ( i = 0 ; i < numRings ; i++ ) {
		Ring_Frame( rings[i] );
	}
}

/*QUAKED clock_master (0 .5 .8) (-16 -16 -16) (16 16 16)
One in the map. It tells the clients about the time: s.time = next strike, s.time2 = last one,
s.frame = the trains that stand still, s.generic1 = which vault is open,
s.apos.trTime = the clock stands still until then
*/
void SP_clock_master( gentity_t *ent ) {
	clockEnt = ent;
	ent->s.eType = ET_CLOCK;
	ent->r.svFlags |= SVF_BROADCAST;
	G_SetOrigin( ent, ent->s.origin );
	trap_LinkEntity( ent );
	breakSound = G_SoundIndex( "sound/zerohour/break.wav" );
	startSound = G_SoundIndex( "sound/zerohour/start.wav" );
	tickSound = G_SoundIndex( "sound/zerohour/tick.wav" );
	bellSound = G_SoundIndex( "sound/zerohour/bell.wav" );
	mendSound = G_SoundIndex( "sound/zerohour/mend.wav" );
	stillSound = G_SoundIndex( "sound/zerohour/still.wav" );
	boomSound = G_SoundIndex( "sound/zerohour/boom.wav" );
}

// from SP_func_static
void SP_Clock( gentity_t *ent, const char *kind ) {
	static const char	*names[] = { "", "gear", "lift", "hammer", "pendulum", "axle", "hand", "bell", "vault" };
	char				*s;
	int					i;

	for ( i = 1 ; i < ARRAY_LEN( names ) ; i++ ) {
		if ( !strcmp( kind, names[i] ) ) {
			ent->clock = i;
		}
	}
	G_SpawnInt( "train", "0", &ent->clockTrain );
	ent->clockTrain &= MAX_TRAINS - 1;
	G_SpawnFloat( "period", "10", &ent->clockPeriod );
	G_SpawnFloat( "phase", "0", &ent->clockPhase );
	G_SpawnFloat( "turned", "0", &ent->clockBase );
	G_SpawnInt( "side", "0", &ent->clockSide );
	G_SpawnString( "axis", "z", &s );
	ent->clockAxis = s[0] == 'z' ? YAW : s[0] == 'y' ? PITCH : ROLL;
	G_SpawnFloat( ent->clock == CK_GEAR ? "ratio" : ent->clock == CK_PENDULUM ? "swing" : ent->clock == CK_HAND ? "strike" : "height",
		"0", &ent->clockRate );
	if ( Clock_Trajectory( ent ) == &ent->s.pos ) {
		ent->clockAxis = 2;
	}

	trap_SetBrushModel( ent, ent->model );
	VectorClear( ent->s.angles );
	VectorCopy( ent->s.origin, ent->pos1 );
	VectorCopy( ent->s.origin, ent->pos2 );
	InitMover( ent );
	ent->use = NULL;
	ent->reached = NULL;
	ent->blocked = NULL;
	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->s.origin, ent->r.currentOrigin );
	if ( ent->clock == CK_AXLE ) {
		ent->takedamage = qtrue;
		ent->s.generic1 = MOVER_AXLE;
		trains[ent->clockTrain].axle = ent;
		trains[ent->clockTrain].axleHealth = AXLE_HEALTH;
		if ( trains[ent->clockTrain].drone ) {
			VectorCopy( ent->s.origin, trains[ent->clockTrain].drone->s.origin2 );
		}
	}
	if ( ent->clock == CK_VAULT ) {
		ent->s.generic1 = MOVER_VAULT;
	}
	if ( ent->clock == CK_BELL ) {
		ent->takedamage = qtrue;
		ent->s.generic1 = MOVER_BELL;
	}
	if ( ent->clock == CK_GEAR ) {
		// where it starts
		ent->s.apos.trBase[ent->clockAxis] = ent->clockBase;
		ent->r.currentAngles[ent->clockAxis] = ent->clockBase;
	}
	trap_LinkEntity( ent );
}
