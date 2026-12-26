/*
gravemoon: the dead get up again.

Whoever dies and isn't blown up or burnt rises a few seconds later, and skeletons climb out of the
graves of the map (info_grave) so that there are always some about. They hunt whoever is nearest.

A zombie isn't a client. It finds its way with the bots' map of the floors (the .aas file), a few
steps ahead at a time, and walks, climbs low walls and falls by itself here. What it's doing is in
s.generic1 (ZOMBIE_*, bg_public.h); CG_Zombie draws it.

Shots in the body only knock it down for a while. For good: the head, fire, or blowing it up.
Without legs it crawls.
*/
#include "g_local.h"
#include "../botlib/botlib.h"
#include "../botlib/be_aas.h"

#define MAX_ZOMBIES			16
#define ZOMBIE_LIFE			120000	// ms, then it falls apart by itself
#define BODY_RISES			5000	// ms after you died
#define HEAD_HEALTH			20
#define BODY_HEALTH			60
#define LEGS_HEALTH			45
#define CRAWL_SPEED			0.5f	// of the normal speed
#define CLAW_REACH			62
#define CLIMB_HIGH			60
#define SPAWN_PEACE			3000	// ms that they leave you alone after you spawned
#define WAYS				( TFL_WALK | TFL_CROUCH | TFL_BARRIERJUMP | TFL_WALKOFFLEDGE | TFL_AIR | TFL_WATER | TFL_SWIM )

typedef struct {
	gentity_t	*ent;
	int			born, falls;
	int			head, body, legs;
	int			target, nextTarget;		// client number + 1
	vec3_t		way;
	int			nextWay, wanderUntil;
	float		wanderYaw, speed;
	float		fall;					// speed downwards
	int			airSince, climbUntil;
	int			nextCheck, nextGroan;
	vec3_t		checkPos;
	qboolean	hit;					// this swing has hit (or missed)
	int			side;
	int			lastArea, lost;
	int			owner, life;			// client number + 1 of who raised it with the staff; how long it lasts
} zombie_t;

static zombie_t		zombies[MAX_ZOMBIES];
static gentity_t	*graves[64];
static int			numGraves, nextGrave;
static vmCvar_t		gm_zombies, gm_zombiespeed, gm_zombiedamage;
static int			watch;
static int			lastArea[MAX_CLIENTS];
static int			calledBy[MAX_CLIENTS];	// the staff hit them when they were dead: client number + 1
static zombie_t		swarmWays[8];

/*QUAKED info_grave (.3 .3 1) (-15 -15 -24) (15 15 32)
A skeleton can climb out here
*/
void SP_info_grave( gentity_t *ent ) {
	if ( numGraves < ARRAY_LEN( graves ) ) {
		G_SetOrigin( ent, ent->s.origin );
		graves[numGraves++] = ent;
	}
}

void G_ZombieInit( void ) {
	memset( zombies, 0, sizeof( zombies ) );
	memset( lastArea, 0, sizeof( lastArea ) );
	memset( calledBy, 0, sizeof( calledBy ) );
	memset( swarmWays, 0, sizeof( swarmWays ) );
	numGraves = nextGrave = watch = 0;
	trap_Cvar_Register( &gm_zombies, "gm_zombies", "6", CVAR_ARCHIVE );
	trap_Cvar_Register( &gm_zombiespeed, "gm_zombiespeed", "150", CVAR_ARCHIVE );
	trap_Cvar_Register( &gm_zombiedamage, "gm_zombiedamage", "15", CVAR_ARCHIVE );
	G_SoundIndex( "sound/gravemoon/rise.wav" );
	G_SoundIndex( "sound/gravemoon/claw.wav" );
	G_SoundIndex( "sound/gravemoon/groan1.wav" );
	G_SoundIndex( "sound/gravemoon/groan2.wav" );
	G_SoundIndex( "sound/gravemoon/groan3.wav" );
}

static void Zombie_State( zombie_t *z, int state ) {
	gentity_t	*ent = z->ent;
	qboolean	lies = state == ZOMBIE_LIES || state == ZOMBIE_RISES;
	qboolean	low = lies || state == ZOMBIE_CRAWLS || state == ZOMBIE_CRAWL_CLAWS;

	ent->s.generic1 = state;
	ent->s.time = level.time;
	z->hit = qfalse;
	VectorSet( ent->r.mins, -15, -15, -24 );
	VectorSet( ent->r.maxs, 15, 15, low ? -2 : 32 );
	ent->r.contents = lies ? CONTENTS_CORPSE : CONTENTS_BODY;		// you walk over those that lie
	trap_LinkEntity( ent );
}

static void Zombie_Place( gentity_t *ent, const vec3_t org ) {
	VectorCopy( org, ent->r.currentOrigin );
	VectorCopy( org, ent->s.pos.trBase );
	ent->s.pos.trType = TR_INTERPOLATE;
	trap_LinkEntity( ent );
}

// how: 0 = crumbles, 1 = blown to pieces
static void Zombie_Gone( zombie_t *z, int how, int mod, gentity_t *by ) {
	gentity_t	*ent = z->ent;

	ent->s.generic1 = ZOMBIE_GONE;
	ent->s.weapon = mod;
	ent->s.otherEntityNum = by && by->client ? by->s.number : ENTITYNUM_WORLD;
	ent->takedamage = qfalse;
	ent->r.contents = 0;
	ent->think = 0;
	ent->nextthink = 0;
	ent->freeAfterEvent = qtrue;
	G_AddEvent( ent, EV_ZOMBIE_GONE, how );
	trap_LinkEntity( ent );
	z->ent = NULL;
}

// ------------------------------------------------------------ where to

static qboolean Zombie_Prey( gentity_t *p ) {
	return p->inuse && p->client && p->client->pers.connected == CON_CONNECTED && p->health > 0
		&& p->client->sess.sessionTeam != TEAM_SPECTATOR && p->client->ps.pm_type == PM_NORMAL
		&& !( p->flags & FL_NOTARGET ) && !p->client->ps.powerups[PW_INVIS]
		&& level.time - p->client->respawnTime > SPAWN_PEACE;
}

static qboolean Zombie_Friend( zombie_t *z, gentity_t *p ) {
	gentity_t	*owner = z->owner ? &g_entities[z->owner - 1] : NULL;

	return owner && ( owner == p || OnSameTeam( owner, p ) );
}

static void Zombie_FindPrey( zombie_t *z ) {
	int			i;
	float		d, best = 4000;
	gentity_t	*p;
	int			was = z->target;

	z->target = 0;
	for ( i = 0, p = g_entities ; i < level.maxclients ; i++, p++ ) {
		if ( !Zombie_Prey( p ) || Zombie_Friend( z, p ) ) {
			continue;
		}
		d = Distance( p->r.currentOrigin, z->ent->r.currentOrigin );
		if ( i + 1 == was ) {
			d *= 0.7f;		// doesn't change its mind all the time
		}
		if ( d < best ) {
			best = d;
			z->target = i + 1;
		}
	}
}

static qboolean Zombie_Straight( gentity_t *ent, const vec3_t to ) {
	vec3_t	from, end, mins, maxs, p;
	trace_t	tr;
	int		i;

	VectorSet( mins, -14, -14, 0 );
	VectorSet( maxs, 14, 14, 24 );
	VectorCopy( ent->r.currentOrigin, from );
	VectorCopy( to, end );
	trap_Trace( &tr, from, mins, maxs, end, ent->s.number, MASK_SOLID | CONTENTS_PLAYERCLIP );
	if ( tr.fraction < 1 || tr.startsolid ) {
		return qfalse;
	}
	// and there's a floor all the way
	for ( i = 1 ; i < 6 ; i++ ) {
		p[0] = from[0] + ( end[0] - from[0] ) * i / 6;
		p[1] = from[1] + ( end[1] - from[1] ) * i / 6;
		p[2] = from[2] + ( end[2] - from[2] ) * i / 6;
		VectorCopy( p, end );
		end[2] -= 70;
		trap_Trace( &tr, p, NULL, NULL, end, ent->s.number, MASK_SOLID );
		VectorCopy( to, end );
		if ( tr.fraction == 1 ) {
			return qfalse;
		}
	}
	return qtrue;
}

/*
The piece of floor somebody stands on. The bots' map also has pieces that are only air, without
ways to anywhere: from those down, and then a little to the sides
*/
static int Zombie_Area( const vec3_t point ) {
	static const int	side[9][2] = { {0,0}, {12,0}, {-12,0}, {0,12}, {0,-12}, {20,20}, {-20,20}, {20,-20}, {-20,-20} };
	int					i, k, n, areas[12];
	vec3_t				from, to;

	if ( !trap_AAS_Initialized() ) {
		return 0;
	}
	for ( i = 0 ; i < 9 ; i++ ) {
		VectorSet( from, point[0] + side[i][0], point[1] + side[i][1], point[2] + 4 );
		VectorCopy( from, to );
		to[2] -= 80;
		n = trap_AAS_TraceAreas( from, to, areas, NULL, ARRAY_LEN( areas ) );
		for ( k = 0 ; k < n ; k++ ) {
			if ( trap_AAS_AreaReachability( areas[k] ) ) {
				return areas[k];
			}
		}
	}
	return 0;
}

static void Zombie_FindWay( zombie_t *z, gentity_t *prey ) {
	gentity_t			*ent = z->ent;
	int					here, there, hops;
	aas_predictroute_t	route;
	vec3_t				goal;

	VectorCopy( prey->r.currentOrigin, goal );
	there = Zombie_Area( goal );
	if ( there ) {
		lastArea[prey->s.number] = there;
	} else {
		there = lastArea[prey->s.number];		// in the air, or in a corner: where they were
	}
	if ( Zombie_Straight( ent, goal ) || !trap_AAS_Initialized() ) {
		VectorCopy( goal, z->way );
		z->lost = 0;
		return;
	}
	here = Zombie_Area( ent->r.currentOrigin );
	if ( here ) {
		z->lastArea = here;
	} else {
		here = z->lastArea;
	}
	if ( here == there || !here || !there ) {
		VectorCopy( goal, z->way );
		return;
	}
	if ( !trap_AAS_AreaTravelTimeToGoalArea( here, ent->r.currentOrigin, there, WAYS ) ) {
		// (the way may only be worked out in a moment)
		if ( ++z->lost > 6 ) {
			VectorCopy( goal, z->way );
		}
		return;
	}
	z->lost = 0;
	for ( hops = 1 ; hops <= 5 ; hops++ ) {
		memset( &route, 0, sizeof( route ) );
		trap_AAS_PredictRoute( &route, here, ent->r.currentOrigin, there, WAYS, hops, 0, 0, 0, 0, 0 );
		if ( !route.endarea || route.stopevent == RSE_NOROUTE ) {
			return;
		}
		if ( hops > 1 && !Zombie_Straight( ent, route.endpos ) ) {
			return;
		}
		// (the first ones can be where it stands already)
		if ( hops > 1 || Distance( route.endpos, ent->r.currentOrigin ) > 20 ) {
			VectorCopy( route.endpos, z->way );
		}
		if ( route.endarea == there ) {
			return;
		}
	}
}

// ------------------------------------------------------------ legs

#define ZOMBIE_CLIP		( MASK_PLAYERSOLID )

/*
One step in the direction dir (flat), over stairs, up a low wall, or down.
qfalse = something's in the way
*/
static qboolean Zombie_Move( zombie_t *z, const vec3_t dir, float speed, float dt ) {
	gentity_t	*ent = z->ent;
	vec3_t		org, up, to, down;
	trace_t		tr, tr2;
	qboolean	went = qtrue;
	float		step = speed * dt;

	VectorCopy( ent->r.currentOrigin, org );
	VectorCopy( org, to );
	to[2] -= 1.5f;
	trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, ZOMBIE_CLIP );
	if ( tr.startsolid ) {
		// somebody is in it: let them out
		if ( tr.entityNum < ENTITYNUM_MAX_NORMAL ) {
			VectorMA( org, step, dir, to );
			trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, MASK_SOLID | CONTENTS_PLAYERCLIP );
			if ( !tr.startsolid ) {
				Zombie_Place( ent, tr.endpos );
			}
		} else {
			org[2] += 1;
			Zombie_Place( ent, org );
		}
		return qtrue;
	}
	if ( tr.fraction == 1 && level.time > z->climbUntil ) {
		// in the air
		z->fall += 800 * dt;
		VectorMA( org, step * 0.8f, dir, to );
		to[2] -= z->fall * dt;
		trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, ZOMBIE_CLIP );
		if ( tr.fraction < 1 && tr.plane.normal[2] < 0.7f ) {
			// along a wall: straight down
			VectorCopy( tr.endpos, org );
			VectorCopy( org, to );
			to[2] -= z->fall * dt;
			trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, ZOMBIE_CLIP );
		}
		if ( tr.fraction < 1 && tr.plane.normal[2] >= 0.7f ) {
			z->fall = 0;
		}
		Zombie_Place( ent, tr.endpos );
		return qtrue;
	}
	z->fall = 0;
	z->airSince = level.time;

	// up a stair, forward, down again
	VectorCopy( org, up );
	up[2] += 18;
	trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, up, ent->s.number, ZOMBIE_CLIP );
	VectorCopy( tr.endpos, up );
	VectorMA( up, step, dir, to );
	trap_Trace( &tr, up, ent->r.mins, ent->r.maxs, to, ent->s.number, ZOMBIE_CLIP );
	if ( tr.fraction < 1 ) {
		// under a low ceiling: without lifting the feet
		VectorMA( org, step, dir, down );
		trap_Trace( &tr2, org, ent->r.mins, ent->r.maxs, down, ent->s.number, ZOMBIE_CLIP );
		if ( tr2.fraction > tr.fraction ) {
			tr = tr2;
		}
	}
	if ( tr.fraction < 1 ) {
		went = tr.fraction > 0.5f;
		if ( tr.entityNum == ENTITYNUM_WORLD || g_entities[tr.entityNum].s.eType == ET_MOVER ) {
			// a low wall?
			VectorCopy( org, down );
			down[2] += CLIMB_HIGH;
			trap_Trace( &tr2, org, ent->r.mins, ent->r.maxs, down, ent->s.number, ZOMBIE_CLIP );
			VectorCopy( tr2.endpos, down );
			VectorMA( down, 14, dir, to );
			trap_Trace( &tr2, down, ent->r.mins, ent->r.maxs, to, ent->s.number, ZOMBIE_CLIP );
			if ( tr2.fraction == 1 && down[2] > org[2] + 18 ) {
				z->climbUntil = level.time + 150;
				org[2] += 90 * dt;
				Zombie_Place( ent, org );
				return qtrue;
			}
			// slide along it
			VectorCopy( dir, down );
			VectorMA( down, -DotProduct( down, tr.plane.normal ), tr.plane.normal, down );
			down[2] = 0;
			VectorMA( tr.endpos, step, down, to );
			VectorMA( to, 0.5f, tr.plane.normal, to );
			trap_Trace( &tr, tr.endpos, ent->r.mins, ent->r.maxs, to, ent->s.number, ZOMBIE_CLIP );
		}
	}
	VectorCopy( tr.endpos, up );
	VectorCopy( up, down );
	down[2] -= level.time <= z->climbUntil ? 18 : 36;
	trap_Trace( &tr, up, ent->r.mins, ent->r.maxs, down, ent->s.number, ZOMBIE_CLIP );
	if ( tr.fraction == 1 ) {
		tr.endpos[2] = org[2];		// over an edge
	}
	Zombie_Place( ent, tr.endpos );
	return went;
}

static void Zombie_Turn( gentity_t *ent, float yaw, float dt ) {
	float	now = ent->s.apos.trBase[YAW], d = AngleSubtract( yaw, now ), most = 200 * dt;

	if ( d > most ) {
		d = most;
	} else if ( d < -most ) {
		d = -most;
	}
	ent->s.apos.trType = TR_INTERPOLATE;
	ent->s.apos.trBase[YAW] = AngleMod( now + d );
	ent->r.currentAngles[YAW] = ent->s.apos.trBase[YAW];
}

// ------------------------------------------------------------ every frame

static void Zombie_Think( gentity_t *ent ) {
	zombie_t	*z = &zombies[ent->count];
	gentity_t	*prey;
	vec3_t		d, dir, eye;
	float		dt, flat, speed, yaw;
	int			state = ent->s.generic1, age = level.time - ent->s.time;
	qboolean	crawls = z->legs <= 0;
	trace_t		tr;

	ent->nextthink = level.time + 1;
	dt = ( level.time - level.previousTime ) * 0.001f;
	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	if ( z->ent != ent ) {
		G_FreeEntity( ent );
		return;
	}
	if ( level.intermissiontime ) {
		return;
	}
	if ( level.time - z->airSince > 5000 || ( trap_PointContents( ent->r.currentOrigin, -1 ) & CONTENTS_NODROP ) ) {
		z->ent = NULL;		// fell off the world
		G_FreeEntity( ent );
		return;
	}

	VectorClear( dir );
	if ( state == ZOMBIE_RISES ) {
		z->airSince = level.time;
		if ( age < ZOMBIE_RISE_TIME ) {
			return;
		}
		// not while somebody stands on it
		VectorSet( d, 15, 15, crawls ? -2 : 32 );
		trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, d, ent->r.currentOrigin, ent->s.number, MASK_PLAYERSOLID );
		if ( tr.startsolid && tr.entityNum < ENTITYNUM_WORLD && age < ZOMBIE_RISE_TIME + 3000 ) {
			return;
		}
		z->body = z->falls ? BODY_HEALTH / 2 : BODY_HEALTH;
		Zombie_State( z, crawls ? ZOMBIE_CRAWLS : ZOMBIE_WALKS );
		return;
	}
	if ( state == ZOMBIE_LIES ) {
		Zombie_Move( z, dir, 0, dt );
		if ( z->head <= 0 || z->falls > 2 ) {
			if ( age > ZOMBIE_LIE_TIME ) {
				Zombie_Gone( z, 0, 0, NULL );
			}
		} else if ( age > ZOMBIE_LIE_TIME ) {
			G_Sound( ent, CHAN_BODY, G_SoundIndex( "sound/gravemoon/rise.wav" ) );
			Zombie_State( z, ZOMBIE_RISES );
		}
		return;
	}
	if ( z->owner && ( !g_entities[z->owner - 1].inuse || g_entities[z->owner - 1].client->pers.connected != CON_CONNECTED ) ) {
		z->owner = ent->s.modelindex = 0;
	}
	if ( level.time - z->born > z->life ) {
		Zombie_Gone( z, 0, 0, NULL );
		return;
	}
	if ( level.time > z->nextGroan ) {
		z->nextGroan = level.time + 3000 + rand() % 7000;
		G_Sound( ent, CHAN_VOICE, G_SoundIndex( va( "sound/gravemoon/groan%i.wav", 1 + rand() % 3 ) ) );
	}

	// ------ who
	if ( level.time >= z->nextTarget || ( z->target && !Zombie_Prey( &g_entities[z->target - 1] ) ) ) {
		z->nextTarget = level.time + 700 + rand() % 400;
		Zombie_FindPrey( z );
		z->nextWay = 0;
	}
	prey = z->target ? &g_entities[z->target - 1] : NULL;
	speed = z->speed * ( crawls ? CRAWL_SPEED : 1 ) * ( z->owner ? 1.6f : 1 );
	if ( !prey ) {
		// about
		if ( level.time > z->wanderUntil ) {
			z->wanderUntil = level.time + 1500 + rand() % 3000;
			z->wanderYaw = rand() % 360;
		}
		speed *= 0.4f;
	}

	// ------ in reach?
	if ( prey ) {
		VectorSubtract( prey->r.currentOrigin, ent->r.currentOrigin, d );
		flat = sqrt( d[0] * d[0] + d[1] * d[1] );
		if ( state == ZOMBIE_CLAWS || state == ZOMBIE_CRAWL_CLAWS ) {
			if ( !z->hit && age >= ZOMBIE_CLAW_HIT ) {
				z->hit = qtrue;
				if ( flat < CLAW_REACH + 10 && fabs( d[2] ) < 60 ) {
					VectorNormalize2( d, dir );
					if ( z->owner ) {
						G_Damage( prey, ent, &g_entities[z->owner - 1], dir, prey->r.currentOrigin, gm_zombiedamage.integer * 4 / 3, 0, MOD_STAFF );
					} else {
						G_Damage( prey, ent, ent, dir, prey->r.currentOrigin, gm_zombiedamage.integer, 0, MOD_ZOMBIE );
					}
					G_Sound( ent, CHAN_WEAPON, G_SoundIndex( "sound/gravemoon/claw.wav" ) );
				}
			}
			speed *= 0.35f;
		} else if ( flat < CLAW_REACH && fabs( d[2] ) < 56 ) {
			VectorCopy( ent->r.currentOrigin, eye );
			trap_Trace( &tr, eye, NULL, NULL, prey->r.currentOrigin, ent->s.number, MASK_SOLID );
			if ( tr.fraction == 1 ) {
				Zombie_State( z, crawls ? ZOMBIE_CRAWL_CLAWS : ZOMBIE_CLAWS );
			}
		}
		if ( flat < 40 ) {
			speed = 0;
		}
	}
	if ( ( state == ZOMBIE_CLAWS || state == ZOMBIE_CRAWL_CLAWS ) && age >= ZOMBIE_CLAW_TIME ) {
		Zombie_State( z, crawls ? ZOMBIE_CRAWLS : ZOMBIE_WALKS );
	}

	// ------ the way
	if ( prey ) {
		VectorSubtract( z->way, ent->r.currentOrigin, d );
		d[2] = 0;
		if ( level.time >= z->nextWay || VectorLength( d ) < 16 ) {
			z->nextWay = level.time + 250 + rand() % 150;
			Zombie_FindWay( z, prey );
			VectorSubtract( z->way, ent->r.currentOrigin, d );
			d[2] = 0;
		}
		yaw = vectoyaw( d );
		if ( level.time < z->wanderUntil ) {
			yaw = z->wanderYaw;		// round something
		}
	} else {
		yaw = z->wanderYaw;
	}
	VectorClear( d );
	d[YAW] = yaw;
	AngleVectors( d, dir, NULL, NULL );
	Zombie_Turn( ent, yaw, dt );
	if ( speed > 0 && !Zombie_Move( z, dir, speed, dt ) ) {
		// somebody or something in the way: past it
		d[YAW] = yaw + 70 * z->side;
		AngleVectors( d, dir, NULL, NULL );
		Zombie_Move( z, dir, speed * 0.7f, dt );
	} else if ( speed <= 0 ) {
		Zombie_Move( z, vec3_origin, 0, dt );
	}
	if ( level.time >= z->nextCheck ) {
		if ( prey && speed > 0 && Distance( z->checkPos, ent->r.currentOrigin ) < 24 && ent->s.generic1 != ZOMBIE_CLAWS && ent->s.generic1 != ZOMBIE_CRAWL_CLAWS ) {
			z->side = -z->side;
			z->wanderYaw = yaw + z->side * ( 60 + rand() % 70 );
			z->wanderUntil = level.time + 500 + rand() % 500;
		}
		VectorCopy( ent->r.currentOrigin, z->checkPos );
		z->nextCheck = level.time + 1000;
	}
}

// ------------------------------------------------------------ hits

static void Zombie_Falls( zombie_t *z ) {
	z->falls++;
	z->ent->s.otherEntityNum2 = rand() % 3;
	z->body = 40;		// lying there. More than that and it's in pieces
	Zombie_State( z, ZOMBIE_LIES );
}

static qboolean Burns( int mod ) {
	return mod == MOD_PLASMA || mod == MOD_PLASMA_SPLASH || mod == MOD_LIGHTNING || mod == MOD_BFG || mod == MOD_BFG_SPLASH || mod == MOD_LAVA || mod == MOD_TOAD || mod == MOD_ROOTS;
}

static void Zombie_Hit( gentity_t *ent, gentity_t *attacker, const vec3_t dir, const vec3_t point, int damage, int dflags, int mod ) {
	zombie_t	*z = &zombies[ent->count];
	float		high;
	qboolean	blast = ( dflags & DAMAGE_RADIUS ) || mod == MOD_ROCKET || mod == MOD_GRENADE || mod == MOD_TELEFRAG || mod == MOD_CRUSH;
	int			state = ent->s.generic1;

	if ( z->ent != ent || ( z->owner && attacker && attacker->client && Zombie_Friend( z, attacker ) ) ) {
		return;
	}
	if ( attacker && attacker->client ) {
		attacker->client->ps.persistant[PERS_HITS]++;		// the "hit" sound
	}
	if ( blast || Burns( mod ) || mod == MOD_GAUNTLET ) {
		z->body -= damage;
		if ( z->body <= 0 ) {
			Zombie_Gone( z, 1, mod, attacker );
		}
		return;
	}
	high = point ? point[2] - ent->r.currentOrigin[2] : 0;
	if ( state == ZOMBIE_LIES || state == ZOMBIE_RISES ) {
		z->body -= damage;
		if ( z->body <= 0 ) {
			Zombie_Gone( z, 1, mod, attacker );
		}
		return;
	}
	if ( z->legs > 0 ? high > 14 : z->legs <= 0 && high > -10 ) {
		z->head -= damage;
		if ( z->head <= 0 ) {
			ent->s.modelindex2 = 1;		// no head
			G_AddEvent( ent, EV_ZOMBIE_HEAD, DirToByte( (float *)dir ) );
			Zombie_Falls( z );
			return;
		}
	} else if ( z->legs > 0 && high < -6 ) {
		z->legs -= damage;
		if ( z->legs <= 0 ) {
			G_AddEvent( ent, EV_ZOMBIE_LEGS, 0 );
			Zombie_State( z, ZOMBIE_CRAWLS );
			return;
		}
	} else {
		z->body -= damage;
		if ( z->body < -60 ) {
			Zombie_Gone( z, 1, mod, attacker );
			return;
		}
		if ( z->body <= 0 ) {
			Zombie_Falls( z );
			return;
		}
	}
	// it stumbles
	if ( damage > 15 && state == ZOMBIE_CLAWS && !z->hit ) {
		Zombie_State( z, ZOMBIE_WALKS );
	}
}

void G_ZombieHit( gentity_t *zombie, gentity_t *attacker, const vec3_t dir, const vec3_t point, int damage, int dflags, int mod ) {
	Zombie_Hit( zombie, attacker, dir ? dir : vec3_origin, point, damage, dflags, mod );
}

static void Zombie_Die( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
}

// ------------------------------------------------------------ they come

static int Zombie_Count( void ) {
	int		i, n = 0;

	for ( i = 0 ; i < MAX_ZOMBIES ; i++ ) {
		n += zombies[i].ent != NULL;
	}
	return n;
}

static gentity_t *Zombie_Spawn( const vec3_t origin, float yaw, int whose, int pose, qboolean force ) {
	int			i, old = -1;
	gentity_t	*ent;
	zombie_t	*z;

	for ( i = 0 ; i < MAX_ZOMBIES && zombies[i].ent ; i++ ) {
		if ( zombies[i].owner ) {
			continue;
		}
		if ( old < 0 || zombies[i].born < zombies[old].born ) {
			old = i;
		}
	}
	if ( i == MAX_ZOMBIES ) {
		if ( old < 0 || ( whose >= MAX_CLIENTS && !force ) ) {
			return NULL;
		}
		Zombie_Gone( &zombies[old], 0, 0, NULL );
		i = old;
	}
	z = &zombies[i];
	memset( z, 0, sizeof( *z ) );
	ent = G_Spawn();
	z->ent = ent;
	z->born = z->airSince = level.time;
	z->life = ZOMBIE_LIFE;
	z->head = HEAD_HEALTH;
	z->body = 40;
	z->legs = LEGS_HEALTH;
	z->side = ( i & 1 ) ? 1 : -1;
	z->speed = gm_zombiespeed.value * ( 0.8f + 0.4f * random() );
	z->nextGroan = level.time + 1500 + rand() % 2500;
	ent->classname = "zombie";
	ent->count = i;
	ent->s.eType = ET_ZOMBIE;
	ent->s.clientNum = whose;
	ent->s.otherEntityNum2 = pose;
	ent->s.apos.trType = TR_INTERPOLATE;
	ent->s.apos.trBase[YAW] = yaw;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->r.ownerNum = ENTITYNUM_NONE;
	ent->clipmask = ZOMBIE_CLIP;
	ent->takedamage = qtrue;
	ent->health = 100;		// (never changes: Zombie_Hit)
	ent->die = Zombie_Die;
	ent->think = Zombie_Think;
	ent->nextthink = level.time + 1;
	VectorCopy( origin, ent->r.currentOrigin );
	VectorCopy( origin, ent->s.pos.trBase );
	Zombie_State( z, ZOMBIE_RISES );
	Zombie_Place( ent, origin );
	G_Sound( ent, CHAN_BODY, G_SoundIndex( "sound/gravemoon/rise.wav" ) );
	return ent;
}

static void Zombie_Serve( zombie_t *z, gentity_t *owner, int life ) {
	int		i, n = 0, old = -1;

	z->owner = owner->s.number + 1;
	z->ent->s.modelindex = z->owner;
	z->born = level.time;
	z->life = life;
	z->target = 0;
	z->nextTarget = 0;
	G_AddEvent( z->ent, EV_RAISED, 0 );
	for ( i = 0 ; i < MAX_ZOMBIES ; i++ ) {
		if ( zombies[i].ent && zombies[i].owner == z->owner && &zombies[i] != z ) {
			n++;
			if ( old < 0 || zombies[i].born < zombies[old].born ) {
				old = i;
			}
		}
	}
	if ( n >= STAFF_MOST ) {
		Zombie_Gone( &zombies[old], 0, 0, NULL );
	}
}

/*
When a corpse was left behind (CopyToBodyQue), this many ms until it gets up. -1 = never
*/
int G_ZombieWaits( gentity_t *body, int died ) {
	int		mod = body->s.generic1, wait = died + BODY_RISES - level.time;
	int		who = body->s.clientNum;

	body->count = who >= 0 && who < MAX_CLIENTS ? calledBy[who] : 0;
	if ( body->count ) {
		calledBy[who] = 0;
		return 50;
	}
	if ( gm_zombies.integer <= 0 || Burns( mod ) || mod == MOD_GAUNTLET ) {
		return -1;
	}
	return wait < 300 ? 300 : wait;
}

qboolean G_ZombieRises( gentity_t *body ) {
	gentity_t	*ent;
	int		pose = body->s.legsAnim & ~ANIM_TOGGLEBIT;

	if ( body->s.eType != ET_PLAYER || level.intermissiontime ) {
		return qfalse;		// in pieces
	}
	pose = pose == BOTH_DEAD1 ? 0 : pose == BOTH_DEAD2 ? 1 : 2;
	ent = Zombie_Spawn( body->r.currentOrigin, body->s.apos.trBase[YAW], body->s.generic1 == MOD_FLIES ? ZOMBIE_BONES : body->s.clientNum, pose, qtrue );
	if ( ent && body->count ) {
		Zombie_Serve( &zombies[ent->count], &g_entities[body->count - 1], STAFF_TIME );
	}
	return ent != NULL;
}

/*
The bone staff hit something at this place. Somebody dead there, or a zombie: it gets up and fights
for owner. Nobody: a skeleton comes out of the ground, for a shorter time.
*/
void G_ZombieCall( gentity_t *owner, const vec3_t at, gentity_t *hit ) {
	int			i;
	float		d, best = 110;
	gentity_t	*p, *found = NULL;
	zombie_t	*z;
	vec3_t		from, to, mins, maxs;
	trace_t		tr;

	if ( hit && hit->client && hit->health > 0 ) {
		return;
	}
	for ( i = 0, p = g_entities ; i < level.num_entities ; i++, p++ ) {
		if ( !p->inuse || !p->r.linked ) {
			continue;
		}
		if ( p->s.eType == ET_ZOMBIE ) {
			if ( zombies[p->count].ent != p || zombies[p->count].owner == owner->s.number + 1 ) {
				continue;
			}
		} else if ( p->s.eType != ET_PLAYER || !( p->s.eFlags & EF_DEAD ) || p == owner ) {
			continue;		// (in pieces: not a player any more)
		}
		d = p == hit ? 0 : Distance( p->r.currentOrigin, at );
		if ( d < best ) {
			best = d;
			found = p;
		}
	}
	if ( found && found->s.eType == ET_ZOMBIE ) {
		z = &zombies[found->count];
		z->head = HEAD_HEALTH;
		z->legs = LEGS_HEALTH;
		z->falls = 0;
		if ( found->s.generic1 == ZOMBIE_LIES ) {
			z->body = 40;
			Zombie_State( z, ZOMBIE_RISES );
		} else if ( found->s.generic1 != ZOMBIE_RISES ) {
			z->body = BODY_HEALTH;
			if ( found->s.generic1 == ZOMBIE_CRAWLS || found->s.generic1 == ZOMBIE_CRAWL_CLAWS ) {
				Zombie_State( z, ZOMBIE_RISES );		// it has legs again
			}
		}
		Zombie_Serve( z, owner, STAFF_TIME );
		return;
	}
	if ( found && found->client ) {
		calledBy[found->s.number] = owner->s.number + 1;		// as soon as they've left it
		return;
	}
	if ( found ) {
		found->count = owner->s.number + 1;
		if ( G_ZombieRises( found ) ) {
			trap_UnlinkEntity( found );
			found->physicsObject = qfalse;
			found->think = 0;
			found->nextthink = 0;
		}
		return;
	}
	// is there room on the floor?
	VectorSet( mins, -15, -15, -24 );
	VectorSet( maxs, 15, 15, 32 );
	VectorCopy( at, from );
	from[2] += 26;
	VectorCopy( from, to );
	to[2] -= 120;
	trap_Trace( &tr, from, mins, maxs, to, owner->s.number, MASK_PLAYERSOLID );
	if ( tr.startsolid || tr.fraction == 1 || tr.plane.normal[2] < 0.7f ) {
		return;
	}
	p = Zombie_Spawn( tr.endpos, owner->client->ps.viewangles[YAW], ZOMBIE_BONES, rand() % 3, qtrue );
	if ( p ) {
		Zombie_Serve( &zombies[p->count], owner, STAFF_BONES_TIME );
	}
}

qboolean G_ZombieCalled( gentity_t *dead ) {
	return dead->s.eType == ET_PLAYER && calledBy[dead->s.number] != 0;
}

// for things that fly: where next, to get to prey
void G_ZombieWay( int which, gentity_t *ent, gentity_t *prey, vec3_t way ) {
	zombie_t	*z = &swarmWays[which % ARRAY_LEN( swarmWays )];

	if ( z->ent != ent || z->born != ent->s.time ) {
		memset( z, 0, sizeof( *z ) );
		z->ent = ent;
		z->born = ent->s.time;
		VectorCopy( prey->r.currentOrigin, z->way );
	}
	Zombie_FindWay( z, prey );
	VectorCopy( z->way, way );
}

void G_ZombieFrame( void ) {
	int			i, k, tries, at;
	gentity_t	*p;
	vec3_t		org;

	trap_Cvar_Update( &gm_zombies );
	trap_Cvar_Update( &gm_zombiespeed );
	trap_Cvar_Update( &gm_zombiedamage );
	if ( watch && level.time / watch != level.previousTime / watch ) {
		G_ZombieCommand( "zombies" );
	}
	if ( level.time < nextGrave || level.intermissiontime || !numGraves || level.time < 3000 ) {
		return;
	}
	nextGrave = level.time + 1500;
	if ( Zombie_Count() >= gm_zombies.integer || Zombie_Count() >= MAX_ZOMBIES ) {
		return;
	}
	for ( i = k = 0, p = g_entities ; i < level.maxclients ; i++, p++ ) {
		k += p->inuse && p->client && p->client->pers.connected == CON_CONNECTED && p->client->sess.sessionTeam != TEAM_SPECTATOR;
	}
	if ( !k ) {
		return;		// nobody to scare
	}
	// a grave that nobody stands on
	for ( tries = 0 ; tries < 8 ; tries++ ) {
		at = rand() % numGraves;
		for ( i = 0, p = g_entities ; i < level.maxclients ; i++, p++ ) {
			if ( p->inuse && p->client && p->health > 0 && Distance( p->r.currentOrigin, graves[at]->r.currentOrigin ) < 160 ) {
				break;
			}
		}
		if ( i < level.maxclients ) {
			continue;
		}
		VectorCopy( graves[at]->r.currentOrigin, org );
		Zombie_Spawn( org, graves[at]->s.angles[YAW], ZOMBIE_BONES, rand() % 3, qfalse );
		return;
	}
}

/*
In the console of the server, for tests:
	zombies							where they are
	zombiewatch MSEC				that, every so often
	zombieput X Y Z [YAW] [PLAYER]	one gets up there
	playerput PLAYER X Y Z YAW PITCH
*/
qboolean G_ZombieCommand( const char *cmd ) {
	char		a[16];
	vec3_t		org, angles;
	int			i;
	gentity_t	*p;
	zombie_t	*z;

	if ( !Q_stricmp( cmd, "zombies" ) ) {
		for ( i = 0, z = zombies ; i < MAX_ZOMBIES ; i++, z++ ) {
			if ( z->ent ) {
				G_Printf( "ZOMBIE %i owner %i %s state %i at %i %i %i after %i head %i body %i legs %i lost %i way %i %i %i area %i t %i\n", i, z->owner - 1,
					z->ent->s.clientNum == ZOMBIE_BONES ? "bones" : va( "player%i", z->ent->s.clientNum ), z->ent->s.generic1,
					(int)z->ent->r.currentOrigin[0], (int)z->ent->r.currentOrigin[1], (int)z->ent->r.currentOrigin[2],
					z->target - 1, z->head, z->body, z->legs, z->lost, (int)z->way[0], (int)z->way[1], (int)z->way[2],
					Zombie_Area( z->ent->r.currentOrigin ), level.time );
			}
		}
		for ( i = 0, p = g_entities ; i < level.maxclients ; i++, p++ ) {
			if ( p->inuse && p->client && p->client->pers.connected == CON_CONNECTED ) {
				G_Printf( "PLAYER %i at %i %i %i hp %i score %i area %i t %i\n", i, (int)p->client->ps.origin[0], (int)p->client->ps.origin[1],
					(int)p->client->ps.origin[2], p->health, p->client->ps.persistant[PERS_SCORE],
					Zombie_Area( p->client->ps.origin ), level.time );
			}
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "zombieway" ) ) {		// X Y Z X Y Z: how they'd go from there to there
		vec3_t				to;
		aas_predictroute_t	route;
		int					area, there;

		for ( i = 0 ; i < 6 ; i++ ) {
			trap_Argv( 1 + i, a, sizeof( a ) );
			( i < 3 ? org : to )[i % 3] = atof( a );
		}
		area = Zombie_Area( org );
		there = Zombie_Area( to );
		G_Printf( "WAY from area %i to %i: %i\n", area, there, trap_AAS_AreaTravelTimeToGoalArea( area, org, there, WAYS ) );
		for ( i = 0 ; i < 40 && area != there ; i++ ) {
			memset( &route, 0, sizeof( route ) );
			trap_AAS_PredictRoute( &route, area, org, there, WAYS, 1, 0, 0, 0, 0, 0 );
			if ( route.stopevent == RSE_NOROUTE ) {
				break;
			}
			VectorCopy( route.endpos, org );
			area = route.endarea;
			G_Printf( "WAY area %i at %s flags %x\n", area, vtos( org ), route.endtravelflags );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "zombiewatch" ) ) {
		trap_Argv( 1, a, sizeof( a ) );
		watch = atoi( a );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "toad" ) ) {				// toad N: for tests
		trap_Argv( 1, a, sizeof( a ) );
		i = atoi( a );
		if ( i >= 0 && i < level.maxclients && g_entities[i].inuse && g_entities[i].client ) {
			g_entities[i].client->ps.powerups[PW_TOAD] = level.time + TOAD_TIME;
			G_AddEvent( &g_entities[i], EV_TOAD, 1 );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "zombieput" ) || !Q_stricmp( cmd, "playerput" ) ) {
		int		first = !Q_stricmp( cmd, "zombieput" ) ? 1 : 2;

		for ( i = 0 ; i < 3 ; i++ ) {
			trap_Argv( first + i, a, sizeof( a ) );
			org[i] = atof( a );
		}
		VectorClear( angles );
		trap_Argv( first + 3, a, sizeof( a ) );
		angles[YAW] = atof( a );
		trap_Argv( first + 4, a, sizeof( a ) );
		if ( first == 1 ) {
			Zombie_Spawn( org, angles[YAW], a[0] ? atoi( a ) : ZOMBIE_BONES, 0, qfalse );
			return qtrue;
		}
		angles[PITCH] = atof( a );
		trap_Argv( 1, a, sizeof( a ) );
		i = atoi( a );
		if ( i >= 0 && i < level.maxclients && g_entities[i].inuse && g_entities[i].client ) {
			p = &g_entities[i];
			VectorCopy( org, p->client->ps.origin );
			VectorClear( p->client->ps.velocity );
			p->client->ps.eFlags ^= EF_TELEPORT_BIT;
			SetClientViewAngle( p, angles );
			BG_PlayerStateToEntityState( &p->client->ps, &p->s, qtrue );
			VectorCopy( org, p->r.currentOrigin );
			trap_LinkEntity( p );
		}
		return qtrue;
	}
	return qfalse;
}
