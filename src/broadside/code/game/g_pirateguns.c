/*
broadside: the guns that only these ships have.

Hook hand (everybody has it): takes the gun out of the hands of whoever it hits.
Blunderbuss: a fistful of scrap and coins, that bounces off things once. It kicks you back.
Neptune's trident: three bolts of lightning side by side, that jump from whoever they hit to the next one.
Siren's conch: a ring of sound that comes back from walls, louder each time.
Geode gun: where its stone hits, crystals grow. They break after a while, or when somebody shoots them.
Harpoon: in somebody = they come to you. In wood = you go there, as long as you hold fire.
Boarding axe: hits everybody in front of you, and cuts ropes, masts and tentacles.
Signal flare: where it lands the guns of the other ship fire, two seconds later.
Powder kegs: they roll, float, leak powder, and go off when the fuse is through. Put one down (look
at the floor, or crouch) and it waits until something lights it.
*/
#include "g_local.h"

void G_PirateGunsPrecache( void ) {
	G_SoundIndex( "sound/broadside/gate.wav" );
	G_SoundIndex( "sound/broadside/creak.wav" );
}

// ------------------------------------------------------------ the trident

static void Bolt( const vec3_t from, const vec3_t to, int kind, gentity_t *by ) {
	gentity_t	*te = G_TempEntity( (float *)from, EV_BOLT );

	VectorCopy( to, te->s.origin2 );
	SnapVector( te->s.origin2 );
	te->s.generic1 = kind;
	te->s.otherEntityNum = by->s.number;
}

static qboolean Alive( const gentity_t *e ) {
	return e->inuse && e->r.linked && e->takedamage && e->health > 0 && ( e->client || e->s.eType == ET_BOARDER || e->s.eType == ET_MIRROR );
}

// somebody who isn't on the list yet, the nearest one the lightning gets to from here
static gentity_t *JumpsTo( gentity_t *ent, gentity_t *last, const vec3_t from, gentity_t **struck, int numStruck ) {
	gentity_t	*e, *best = NULL;
	vec3_t		mid;
	trace_t		tr;
	float		d, reach, bestDist = 1e9f;
	int			i, k;

	for ( i = 0, e = g_entities ; i < level.num_entities ; i++, e++ ) {
		if ( e == ent || !Alive( e ) || ( e->client && OnSameTeam( e, ent ) ) ) {
			continue;
		}
		for ( k = 0 ; k < numStruck && struck[k] != e ; k++ ) {
		}
		if ( k < numStruck ) {
			continue;
		}
		VectorAdd( e->r.absmin, e->r.absmax, mid );
		VectorScale( mid, 0.5f, mid );
		d = Distance( mid, from );
		reach = last->waterlevel && e->waterlevel ? TRIDENT_JUMP * 2 : TRIDENT_JUMP;
		if ( d > reach || d >= bestDist ) {
			continue;
		}
		trap_Trace( &tr, from, NULL, NULL, mid, last->s.number, CONTENTS_SOLID );
		if ( tr.fraction < 1 && tr.entityNum != i ) {
			continue;
		}
		best = e;
		bestDist = d;
	}
	return best;
}

void Weapon_Trident_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	static const float	prong[3] = { 0, 0.075f, -0.075f };		// the one in the middle first
	gentity_t	*struck[3 + TRIDENT_JUMPS], *hit, *next;
	vec3_t		from, to, d, right, up, blast;
	int			i, k, num = 0, first;
	trace_t		tr;

	VectorSet( up, 0, 0, 1 );
	CrossProduct( dir, up, right );
	VectorNormalize( right );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorMA( dir, prong[i], right, d );
		VectorNormalize( d );
		VectorMA( start, TRIDENT_RANGE, d, to );
		trap_Trace( &tr, start, NULL, NULL, to, ent->s.number, MASK_SHOT );
		hit = &g_entities[tr.entityNum];
		k = tr.fraction < 1 && Alive( hit );
		Bolt( start, tr.endpos, k ? 1 : tr.fraction == 1 || ( tr.surfaceFlags & SURF_NOIMPACT ) ? 3 : 0, ent );
		if ( tr.fraction == 1 || ( tr.surfaceFlags & SURF_NOIMPACT ) ) {
			continue;
		}
		if ( !i ) {
			// (after the direct hits: what it does to those next to it)
			VectorMA( tr.endpos, 4, tr.plane.normal, blast );
		}
		if ( k ) {
			// one prong each, however close they stand
			for ( first = 0 ; first < num && struck[first] != hit ; first++ ) {
			}
			if ( first < num ) {
				continue;
			}
			struck[num++] = hit;
			if ( LogAccuracyHit( hit, ent ) && num == 1 ) {
				ent->client->accuracy_hits++;
			}
			G_Damage( hit, ent, ent, d, tr.endpos, TRIDENT_DAMAGE * quad, 0, MOD_LIGHTNING );
		} else {
			if ( hit->takedamage ) {
				G_Damage( hit, ent, ent, d, tr.endpos, TRIDENT_DAMAGE * quad, 0, MOD_LIGHTNING );
			}
			if ( !i ) {
				// into the ground: whoever stands there gets some of it
				G_RadiusDamage( blast, ent, 70 * quad, 110, NULL, MOD_LIGHTNING );
			}
		}
	}
	// and on, from one to the next
	for ( i = k = 0 ; i < num && k < TRIDENT_JUMPS ; i++ ) {
		VectorAdd( struck[i]->r.absmin, struck[i]->r.absmax, from );
		VectorScale( from, 0.5f, from );
		next = JumpsTo( ent, struck[i], from, struck, num );
		if ( !next ) {
			continue;
		}
		VectorAdd( next->r.absmin, next->r.absmax, to );
		VectorScale( to, 0.5f, to );
		VectorSubtract( to, from, d );
		VectorNormalize( d );
		Bolt( from, to, 2, ent );
		struck[num++] = next;
		k++;
		G_Damage( next, ent, ent, d, to, TRIDENT_JUMP_DAMAGE * quad, 0, MOD_LIGHTNING );
	}
}

// ------------------------------------------------------------ the siren's conch

/*
A ring of sound. It goes through everybody, and comes back from every wall, louder each time. After the first
wall it's nobody's friend: half of it for whoever blew
*/
void Weapon_Conch_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*e = G_Spawn();

	e->classname = "echo";
	e->s.eType = ET_MISSILE;
	e->s.weapon = WP_CONCH;
	e->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	e->r.ownerNum = ent->s.number;
	e->parent = ent;
	e->damage = CONCH_DAMAGE * quad;
	e->splashDamage = CONCH_LOUDER * quad;
	e->count = CONCH_MOST * quad;
	e->methodOfDeath = MOD_ECHO;
	e->nextthink = level.time + CONCH_LASTS;
	e->think = G_FreeEntity;
	e->target_ent = NULL;
	e->s.pos.trType = TR_LINEAR;
	e->s.pos.trTime = level.time;
	VectorCopy( start, e->s.pos.trBase );
	VectorScale( dir, CONCH_SPEED, e->s.pos.trDelta );
	SnapVector( e->s.pos.trDelta );
	VectorCopy( start, e->r.currentOrigin );
	trap_LinkEntity( e );
}

// how far is p from the way from a to b?
static float FromWay( const vec3_t p, const vec3_t a, const vec3_t b ) {
	vec3_t	d, v;
	float	k, l;

	VectorSubtract( b, a, d );
	VectorSubtract( p, a, v );
	l = DotProduct( d, d );
	k = l > 0 ? DotProduct( v, d ) / l : 0;
	k = k < 0 ? 0 : k > 1 ? 1 : k;
	VectorMA( v, -k, d, v );
	return VectorLength( v );
}

static void EchoHurts( gentity_t *echo, const vec3_t from, const vec3_t to ) {
	int			i, n, list[64], hurt;
	gentity_t	*e, *by = echo->parent;
	vec3_t		mins, maxs, mid, dir;

	for ( i = 0 ; i < 3 ; i++ ) {
		mins[i] = ( from[i] < to[i] ? from[i] : to[i] ) - CONCH_WIDE - 20;
		maxs[i] = ( from[i] > to[i] ? from[i] : to[i] ) + CONCH_WIDE + 20;
	}
	VectorCopy( echo->s.pos.trDelta, dir );
	VectorNormalize( dir );
	n = trap_EntitiesInBox( mins, maxs, list, 64 );
	for ( i = 0 ; i < n ; i++ ) {
		e = &g_entities[list[i]];
		if ( !e->inuse || !e->takedamage || e == echo || e->s.eType == ET_MOVER ) {
			continue;
		}
		VectorAdd( e->r.absmin, e->r.absmax, mid );
		VectorScale( mid, 0.5f, mid );
		if ( FromWay( mid, from, to ) > CONCH_WIDE + ( e->client ? 10 : 18 ) ) {
			continue;
		}
		hurt = echo->damage;
		if ( e->client ) {
			if ( ( e == by && !echo->s.generic1 ) || ( echo->heard[list[i] >> 5 & 1] & ( 1 << ( list[i] & 31 ) ) ) ) {
				continue;
			}
			echo->heard[list[i] >> 5 & 1] |= 1 << ( list[i] & 31 );
			if ( e == by ) {
				hurt /= 2;
			} else if ( by && by->client && LogAccuracyHit( e, by ) && !echo->s.generic1 ) {
				by->client->accuracy_hits++;
			}
			if ( e->health > 0 ) {
				// off your feet
				e->client->ps.velocity[2] += 130;
				e->client->ps.groundEntityNum = ENTITYNUM_NONE;
			}
		} else {
			if ( level.time - e->pain_debounce_time < 250 ) {
				continue;
			}
			e->pain_debounce_time = level.time;
		}
		G_Damage( e, echo, by, dir, mid, hurt, 0, MOD_ECHO );
	}
}

// the rock is rough: a song that only came back like a ball would hardly ever find anybody. It leans to those it can reach
static void EchoLeans( gentity_t *echo, const vec3_t from, vec3_t dir ) {
	int			i;
	gentity_t	*e;
	vec3_t		d, best;
	trace_t		tr;
	float		dist, how, most = 0;

	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( !e->inuse || !e->client || !e->takedamage || e->health <= 0 || e == echo->parent || !e->r.linked
			|| ( echo->parent && OnSameTeam( e, echo->parent ) ) ) {
			continue;
		}
		VectorSubtract( e->r.currentOrigin, from, d );
		dist = VectorNormalize( d );
		how = DotProduct( d, dir );
		if ( dist > CONCH_LEANS || how < 0.35f || ( how -= dist / 2500 ) <= most ) {
			continue;
		}
		trap_Trace( &tr, from, NULL, NULL, e->r.currentOrigin, ENTITYNUM_NONE, CONTENTS_SOLID );
		if ( tr.fraction < 1 ) {
			continue;
		}
		most = how;
		VectorCopy( d, best );
	}
	if ( most > 0 ) {
		VectorCopy( best, dir );
	}
}

// (from G_RunMissile)
void G_EchoFrame( gentity_t *echo ) {
	vec3_t		to, was, d;
	trace_t		tr;
	gentity_t	*te;
	float		k;

	BG_EvaluateTrajectory( &echo->s.pos, level.time, to );
	VectorCopy( echo->r.currentOrigin, was );
	trap_Trace( &tr, was, NULL, NULL, to, ENTITYNUM_NONE, CONTENTS_SOLID );
	if ( tr.startsolid ) {
		G_FreeEntity( echo );
		return;
	}
	EchoHurts( echo, was, tr.endpos );
	if ( !echo->inuse ) {
		return;
	}
	VectorCopy( tr.endpos, echo->r.currentOrigin );
	if ( tr.fraction < 1 ) {
		if ( ( tr.surfaceFlags & SURF_NOIMPACT ) || echo->s.generic1 >= CONCH_ECHOES ) {
			G_FreeEntity( echo );
			return;
		}
		// back from the wall
		echo->s.generic1++;
		echo->damage += echo->splashDamage;
		if ( echo->damage > echo->count ) {
			echo->damage = echo->count;
		}
		echo->heard[0] = echo->heard[1] = 0;
		VectorCopy( echo->s.pos.trDelta, d );
		k = -2 * DotProduct( d, tr.plane.normal );
		VectorMA( d, k, tr.plane.normal, d );
		VectorNormalize( d );
		VectorMA( tr.endpos, 2, tr.plane.normal, echo->r.currentOrigin );
		EchoLeans( echo, echo->r.currentOrigin, d );
		VectorScale( d, CONCH_SPEED, echo->s.pos.trDelta );
		SnapVector( echo->s.pos.trDelta );
		VectorCopy( echo->r.currentOrigin, echo->s.pos.trBase );
		echo->s.pos.trTime = level.time;
		te = G_TempEntity( echo->r.currentOrigin, EV_ECHO );
		te->s.generic1 = echo->s.generic1;
		te->s.eventParm = DirToByte( tr.plane.normal );
	}
	trap_LinkEntity( echo );
	G_RunThink( echo );
}

// ------------------------------------------------------------ the geode gun

#define MAX_CRYSTALS	28

static void Crystal_Burst( gentity_t *ent ) {
	gentity_t	*te;
	vec3_t		at;

	ent->takedamage = qfalse;
	VectorMA( ent->r.currentOrigin, 24, ent->movedir, at );
	te = G_TempEntity( at, EV_CRYSTAL );
	te->s.generic1 = 1;
	G_RadiusDamage( at, ent->parent, ent->splashDamage, GEODE_BURST_FAR, ent, MOD_GEODE );
	ent->think = G_FreeEntity;
	ent->nextthink = level.time + 1;
	ent->s.eType = ET_INVISIBLE;
	trap_UnlinkEntity( ent );
}

// somebody shot it, or the one next to it broke: a moment later it breaks too (not at once: they would all wait for each other)
static void Crystal_Break( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	ent->takedamage = qfalse;
	if ( attacker && attacker->client ) {
		ent->parent = attacker;			// (whoever shoots it gets the points)
	}
	ent->think = Crystal_Burst;
	ent->nextthink = level.time + ( mod == MOD_GEODE ? 110 : 1 );
}

static void Crystal_Think( gentity_t *ent ) {
	int			i, age = level.time - ent->s.time;
	gentity_t	*e;
	vec3_t		at;

	if ( age >= GEODE_STAYS ) {
		Crystal_Burst( ent );
		return;
	}
	VectorMA( ent->r.currentOrigin, 26, ent->movedir, at );
	if ( !ent->count ) {
		// up through whoever stands there
		ent->count = 1;
		ent->takedamage = qfalse;
		G_RadiusDamage( at, ent->parent, ent->damage, GEODE_REACH, ent, MOD_GEODE );
		ent->takedamage = qtrue;
	}
	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( e->inuse && e->client && e->r.linked && e->health > 0 && e->client->ps.pm_type == PM_NORMAL && Distance( e->r.currentOrigin, at ) < 58
			&& level.time - e->client->powderTime > 400 ) {
			e->client->powderTime = level.time;
			G_Damage( e, ent, ent->parent, NULL, NULL, 18, 0, MOD_GEODE );		// it's all points and edges
		}
	}
	ent->nextthink = level.time + 100;
}

// it hits something: there it grows
void G_GeodeHit( gentity_t *shot, trace_t *tr ) {
	gentity_t	*c, *e, *hit = &g_entities[tr->entityNum], *old = NULL;
	vec3_t		at, up, end;
	trace_t		down;
	int			i, n;

	VectorCopy( tr->plane.normal, up );
	VectorCopy( tr->endpos, at );
	if ( hit->takedamage && ( hit->client || hit->s.eType == ET_BOARDER || hit->s.eType == ET_MIRROR || hit->s.eType == ET_BREAKABLE || hit->s.eType == ET_TENTACLE ) ) {
		VectorCopy( shot->s.pos.trDelta, end );
		VectorNormalize( end );
		G_Damage( hit, shot, shot->parent, end, at, shot->damage, 0, MOD_GEODE );
		// at their feet
		VectorCopy( at, end );
		end[2] -= 110;
		trap_Trace( &down, at, NULL, NULL, end, tr->entityNum, CONTENTS_SOLID );
		VectorSet( up, 0, 0, 1 );
		if ( down.fraction < 1 && !down.startsolid ) {
			VectorCopy( down.endpos, at );
			VectorCopy( down.plane.normal, up );
		}
	}
	for ( i = MAX_CLIENTS, n = 0, e = g_entities + i ; i < level.num_entities ; i++, e++ ) {
		if ( e->inuse && e->s.eType == ET_CRYSTAL ) {
			n++;
			if ( !old || e->s.time < old->s.time ) {
				old = e;
			}
		}
	}
	if ( n >= MAX_CRYSTALS ) {
		G_FreeEntity( old );
	}
	c = G_ShipSpawnOn( at, -1, "crystal", ET_CRYSTAL );
	c->parent = shot->parent;
	c->damage = shot->splashDamage;
	c->splashDamage = shot->splashDamage * GEODE_BURST / GEODE_SPIKES;
	VectorCopy( up, c->movedir );
	vectoangles( up, c->s.angles );
	VectorCopy( c->s.angles, c->s.apos.trBase );
	c->s.time = level.time;
	VectorSet( c->r.mins, -20, -20, up[2] < -0.5f ? -46 : -8 );
	VectorSet( c->r.maxs, 20, 20, up[2] < -0.5f ? 8 : 46 );
	c->r.contents = CONTENTS_CORPSE;		// (you can shoot it, and walk through it. That hurts)
	c->takedamage = qtrue;
	c->health = 1;
	c->die = Crystal_Break;
	c->think = Crystal_Think;
	c->nextthink = level.time + 100;
	trap_LinkEntity( c );
	G_TempEntity( at, EV_CRYSTAL );
}

void Weapon_Geode_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*g = G_Spawn();

	g->classname = "geode";
	g->s.eType = ET_MISSILE;
	g->s.weapon = WP_GEODE;
	g->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	g->r.ownerNum = ent->s.number;
	g->parent = ent;
	g->damage = GEODE_HIT * quad;
	g->splashDamage = GEODE_SPIKES * quad;
	g->methodOfDeath = MOD_GEODE;
	g->clipmask = MASK_SHOT;
	g->nextthink = level.time + 8000;
	g->think = G_FreeEntity;
	g->target_ent = NULL;
	g->s.pos.trType = TR_GRAVITY;
	g->s.pos.trDuration = GEODE_GRAVITY;
	g->s.pos.trTime = level.time - 40;
	VectorCopy( start, g->s.pos.trBase );
	VectorScale( dir, GEODE_SPEED, g->s.pos.trDelta );
	g->s.pos.trDelta[2] += 60;
	SnapVector( g->s.pos.trDelta );
	VectorCopy( start, g->r.currentOrigin );
}

// ------------------------------------------------------------ blunderbuss

// (CG_Blunder in cgame/cg_pirateguns.c goes the same ways, from the same seed)
void Weapon_Blunder_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*te, *hit;
	vec3_t		forward, right, up, from, to, d;
	int			i, k, seed, pass;
	float		left, r, u;
	trace_t		tr;
	qboolean	counted = qfalse;

	te = G_TempEntity( start, EV_BLUNDER );
	VectorScale( dir, 4096, te->s.origin2 );
	SnapVector( te->s.origin2 );
	te->s.eventParm = rand() & 255;
	te->s.otherEntityNum = ent->s.number;

	VectorNormalize2( te->s.origin2, forward );
	PerpendicularVector( right, forward );
	CrossProduct( forward, right, up );
	seed = te->s.eventParm;
	for ( i = 0 ; i < BLUNDER_PELLETS ; i++ ) {
		r = Q_crandom( &seed ) * BLUNDER_SPREAD / 8192.0f;
		u = Q_crandom( &seed ) * BLUNDER_SPREAD / 8192.0f;
		VectorMA( forward, r, right, d );
		VectorMA( d, u, up, d );
		VectorNormalize( d );
		VectorCopy( te->s.pos.trBase, from );
		left = BLUNDER_RANGE;
		pass = ent->s.number;
		for ( k = 0 ; k < 2 ; k++ ) {
			VectorMA( from, left, d, to );
			trap_Trace( &tr, from, NULL, NULL, to, pass, MASK_SHOT );
			if ( tr.fraction == 1 || ( tr.surfaceFlags & SURF_NOIMPACT ) ) {
				break;
			}
			hit = &g_entities[tr.entityNum];
			if ( hit->takedamage ) {
				if ( LogAccuracyHit( hit, ent ) && !counted ) {
					counted = qtrue;
					ent->client->accuracy_hits++;
				}
				G_Damage( hit, ent, ent, d, tr.endpos, ( BLUNDER_DAMAGE - ( i & 1 ) ) * quad, 0, MOD_BLUNDER );
				break;
			}
			// off the wall, once. (And now you can hit yourself)
			left *= 1 - tr.fraction;
			VectorMA( tr.endpos, 1, tr.plane.normal, from );
			VectorMA( d, -2 * DotProduct( d, tr.plane.normal ), tr.plane.normal, d );
			pass = ENTITYNUM_NONE;
		}
	}
	VectorMA( ent->client->ps.velocity, -BLUNDER_KICK, dir, ent->client->ps.velocity );
	ent->client->ps.pm_flags |= PMF_TIME_KNOCKBACK;
	ent->client->ps.pm_time = 80;
}

// ------------------------------------------------------------ harpoon

void G_HarpoonFree( gentity_t *ent ) {
	gentity_t	*h;

	if ( !ent->client ) {
		return;
	}
	h = ent->client->harpoon;
	ent->client->harpoon = NULL;
	ent->client->ps.stats[STAT_LINE] = 0;
	if ( h ) {
		if ( !ent->client->rope ) {
			ent->client->ps.pm_flags &= ~PMF_GRAPPLE_PULL;
		}
		G_FreeEntity( h );
	}
}

static void Harpoon_Gone( gentity_t *h ) {
	if ( h->parent && h->parent->client && h->parent->client->harpoon == h ) {
		G_HarpoonFree( h->parent );
	} else {
		G_FreeEntity( h );
	}
}

void Weapon_Harpoon_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*h;

	G_HarpoonFree( ent );
	h = G_Spawn();
	h->classname = "harpoon";
	h->nextthink = level.time + HARPOON_RANGE * 1000 / HARPOON_SPEED;
	h->think = Harpoon_Gone;
	h->s.eType = ET_MISSILE;
	h->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	h->s.weapon = WP_HARPOON;
	h->r.ownerNum = ent->s.number;
	h->s.otherEntityNum = ent->s.number;
	h->s.otherEntityNum2 = ENTITYNUM_NONE;
	h->parent = ent;
	h->damage = HARPOON_DAMAGE * quad;
	h->methodOfDeath = MOD_HARPOON;
	h->clipmask = MASK_SHOT;
	h->s.pos.trType = TR_LINEAR;
	h->s.pos.trTime = level.time - 30;
	VectorCopy( start, h->s.pos.trBase );
	VectorScale( dir, HARPOON_SPEED, h->s.pos.trDelta );
	SnapVector( h->s.pos.trDelta );
	VectorCopy( start, h->r.currentOrigin );
	vectoangles( dir, h->s.angles );
	ent->client->harpoon = h;
	ent->client->lineStart = level.time;
	ent->client->ps.stats[STAT_LINE] = 1;
}

static void HarpoonHit( gentity_t *h, trace_t *tr ) {
	gentity_t	*other = &g_entities[tr->entityNum], *by = h->parent, *te;
	vec3_t		d;

	if ( !by || !by->client || by->client->harpoon != h ) {
		G_FreeEntity( h );
		return;
	}
	if ( tr->surfaceFlags & SURF_NOIMPACT ) {
		G_HarpoonFree( by );
		return;
	}
	te = G_TempEntity( tr->endpos, EV_HARPOON_HIT );
	te->s.eventParm = DirToByte( tr->plane.normal );
	te->s.generic1 = other->client != NULL;
	h->s.eType = ET_HARPOON;
	h->think = Harpoon_Gone;
	h->r.svFlags |= SVF_BROADCAST;
	by->client->lineStart = level.time;
	G_SetOrigin( h, tr->endpos );
	if ( other->takedamage ) {
		VectorCopy( h->s.pos.trDelta, d );
		VectorSubtract( other->r.currentOrigin, by->r.currentOrigin, d );
		if ( LogAccuracyHit( other, by ) ) {
			by->client->accuracy_hits++;
		}
		if ( other->client ) {
			h->enemy = other;
			h->s.otherEntityNum2 = other->s.number;
			by->client->ps.stats[STAT_LINE] = 3;
			h->nextthink = level.time + HARPOON_PULL_TIME;
			G_ShipsThrown( other, by );
		}
		G_Damage( other, h, by, d, tr->endpos, h->damage, DAMAGE_NO_KNOCKBACK, MOD_HARPOON );
		if ( !other->client && by->client->harpoon == h ) {
			G_HarpoonFree( by );
		}
		return;
	}
	// in the wood
	h->ship = BG_OnIsle( tr->endpos ) ? 3 : BG_ShipAt( tr->endpos, 60 ) + 1;
	if ( h->ship ) {
		VectorSubtract( tr->endpos, bg_ships[h->ship - 1].org, h->shipOffset );
	}
	h->nextthink = level.time + 12000;
	by->client->ps.stats[STAT_LINE] = 2;
	by->client->ps.pm_flags |= PMF_GRAPPLE_PULL;
	by->client->ps.stats[STAT_ROPE] = 0;
	VectorCopy( tr->endpos, by->client->ps.grapplePoint );
	trap_LinkEntity( h );
}

// every frame, for everybody
void G_HarpoonFrame( gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	gentity_t	*h = cl->harpoon, *prey;
	vec3_t		d;
	float		dist;

	if ( cl->ps.stats[STAT_WEAPONS] & ( 1 << WP_HARPOON ) ) {
		cl->ps.ammo[WP_HARPOON] = -1;		// it comes back on its line: it never runs out
	}
	if ( !h ) {
		cl->ps.stats[STAT_LINE] = 0;
		return;
	}
	if ( ent->health <= 0 || cl->ps.weapon != WP_HARPOON || cl->ps.pm_type != PM_NORMAL ) {
		G_HarpoonFree( ent );
		return;
	}
	if ( cl->ps.stats[STAT_LINE] == 2 ) {
		if ( !( cl->pers.cmd.buttons & BUTTON_ATTACK ) || ( h->ship && bg_ships[h->ship - 1].state == SHIP_LOST ) ) {
			G_HarpoonFree( ent );
			return;
		}
		VectorCopy( h->r.currentOrigin, cl->ps.grapplePoint );
	} else if ( cl->ps.stats[STAT_LINE] == 3 ) {
		prey = h->enemy;
		if ( !prey || !prey->inuse || !prey->client || prey->health <= 0 || prey->client->ps.pm_type != PM_NORMAL ) {
			G_HarpoonFree( ent );
			return;
		}
		VectorSubtract( cl->ps.origin, prey->client->ps.origin, d );
		dist = VectorNormalize( d );
		if ( dist < 85 || dist > HARPOON_RANGE + 300 ) {
			G_HarpoonFree( ent );
			return;
		}
		VectorCopy( prey->client->ps.origin, h->s.pos.trBase );
		VectorCopy( prey->client->ps.origin, h->r.currentOrigin );
		h->s.pos.trType = TR_INTERPOLATE;
		trap_LinkEntity( h );
		// over the rail
		VectorScale( d, HARPOON_PULL, prey->client->ps.velocity );
		prey->client->ps.velocity[2] += dist > 200 ? 190 : 80;
		if ( prey->client->ps.groundEntityNum != ENTITYNUM_NONE && prey->client->ps.velocity[2] < 220 ) {
			prey->client->ps.velocity[2] = 220;
		}
		prey->client->ps.groundEntityNum = ENTITYNUM_NONE;
		prey->client->ps.pm_flags |= PMF_TIME_KNOCKBACK;
		prey->client->ps.pm_time = 100;
	}
}

// ------------------------------------------------------------ the big guns of the places where a ship puts in

qboolean G_BigGun( int weapon ) {
	return ( BIG_GUNS & ( 1 << weapon ) ) != 0;
}

// somebody who takes this one: which other one do they have? A treasure map counts too. (0 = none)
int G_OtherBigGun( gentity_t *ent, int weapon ) {
	int		i;

	if ( !( ONE_OF_THESE & ( 1 << weapon ) ) ) {
		return WP_NONE;
	}
	for ( i = WP_MACHINEGUN ; i < WP_NUM_WEAPONS ; i++ ) {
		if ( G_GunIn( ent, i ) != weapon && ( ent->client->ps.stats[STAT_WEAPONS] & ONE_OF_THESE & ( 1 << i ) ) ) {
			return i;			// (its place: G_GunIn says which one)
		}
	}
	return WP_NONE;
}

// nobody carries two of them. You have got one: the other one falls out of your hands, with what's left in it
void G_OneBigGun( gentity_t *ent, int got ) {
	gclient_t	*cl = ent->client;
	gentity_t	*drop;
	int			other = G_OtherBigGun( ent, got );

	if ( !other ) {
		return;
	}
	if ( other == WP_MAP ) {
		G_TreasureDrop( ent );
	} else {
		drop = Drop_Item( ent, BG_FindItemForWeapon( G_GunIn( ent, other ) ), 180 );		// (behind you, not where you're going)
		drop->count = cl->ps.ammo[other] > 0 ? cl->ps.ammo[other] : -1;
	}
	cl->bigSwap = level.time + 2500;
	cl->ps.stats[STAT_WEAPONS] &= ~( 1 << other );
	cl->ps.ammo[other] = 0;
	if ( cl->ps.weapon == other ) {
		cl->ps.weapon = G_GunSlot( got );
		cl->ps.weaponstate = WEAPON_RAISING;
		cl->ps.weaponTime = 250;
	}
	G_OneBigGun( ent, got );		// (both, from a version where that was allowed)
}

/*
(from TossClientItems) whoever dies leaves theirs to the next one, in their hands or not: there's only one of each. When
the ship has left the land it's gone with them
*/
void G_DropBigGuns( gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	gentity_t	*drop;
	int			i, angle = 90;

	for ( i = WP_MACHINEGUN ; i < WP_NUM_WEAPONS ; i++ ) {
		if ( !G_BigGun( i ) || !( cl->ps.stats[STAT_WEAPONS] & ( 1 << i ) ) ) {
			continue;
		}
		if ( G_IslePhase() == ISLE_HERE ) {
			drop = Drop_Item( ent, BG_FindItemForWeapon( G_GunIn( ent, i ) ), angle );
			drop->count = cl->ps.ammo[i] > BIG_GUN_LEFT ? cl->ps.ammo[i] : BIG_GUN_LEFT;
			angle += 90;
		}
		cl->ps.stats[STAT_WEAPONS] &= ~( 1 << i );
		cl->ps.ammo[i] = 0;
	}
}

// ------------------------------------------------------------ hook hand

// qtrue = it's yours now
qboolean G_HookSteal( gentity_t *ent, gentity_t *from ) {
	gclient_t	*a = ent->client, *b = from->client;
	int			i, w = b->ps.weapon, best = WP_GAUNTLET, look = G_GunIn( from, b->ps.weapon );
	gentity_t	*te;

	if ( from->health <= 0 || w <= WP_MACHINEGUN || w >= WP_NUM_WEAPONS || OnSameTeam( ent, from ) || !( b->ps.stats[STAT_WEAPONS] & ( 1 << w ) ) ) {
		return qfalse;
	}
	if ( w == WP_MAP ) {
		if ( a->ps.stats[STAT_WEAPONS] & ( 1 << WP_MAP ) ) {
			return qfalse;		// (one is enough)
		}
		G_MapStolen( ent, from );
	}
	G_HarpoonFree( from );
	b->ps.stats[STAT_WEAPONS] &= ~( 1 << w );
	if ( w == WP_DOLL ) {
		b->ps.stats[STAT_HELD] &= ~HELD_MIRROR;
		G_OneBigGun( ent, look );		// (it takes the place of theirs)
		G_GunIs( ent, look );
	}
	a->ps.stats[STAT_WEAPONS] |= 1 << w;
	if ( b->ps.ammo[w] < 0 ) {
		a->ps.ammo[w] = -1;
	} else {
		i = b->ps.ammo[w] < 1 ? 1 : b->ps.ammo[w];
		Add_Ammo( ent, w, i );
	}
	b->ps.ammo[w] = 0;
	G_OneBigGun( ent, look );
	for ( i = WP_MACHINEGUN ; i < WP_NUM_WEAPONS ; i++ ) {
		if ( ( b->ps.stats[STAT_WEAPONS] & ( 1 << i ) ) && b->ps.ammo[i] && i != WP_MAP ) {
			best = i;
		}
	}
	b->ps.weapon = best;
	b->ps.weaponstate = WEAPON_RAISING;
	b->ps.weaponTime = 400;
	te = G_TempEntity( b->ps.origin, EV_STOLEN );
	te->s.eventParm = look;
	te->s.otherEntityNum = ent->s.number;
	te->s.otherEntityNum2 = from->s.number;
	te->r.svFlags |= SVF_BROADCAST;
	return qtrue;
}

// ------------------------------------------------------------ powder kegs

void G_KegBlast( gentity_t *keg ) {
	gentity_t	*te;

	keg->takedamage = qfalse;
	te = G_TempEntity( keg->r.currentOrigin, EV_KEG_BLAST );
	te->r.svFlags |= SVF_BROADCAST;
	G_RadiusDamage( keg->r.currentOrigin, keg->parent, keg->splashDamage, KEG_RADIUS, keg, MOD_KEG );
	G_FreeEntity( keg );
}

// from now on it burns
void G_KegLight( gentity_t *keg, gentity_t *by, int msec ) {
	if ( by && by->client ) {
		keg->parent = by;
	}
	keg->s.time2 = 0;
	keg->s.time = level.time + msec - KEG_FUSE;
	keg->think = G_KegBlast;
	keg->nextthink = level.time + msec;
}

static void Keg_Die( gentity_t *keg, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	keg->takedamage = qfalse;
	if ( attacker && attacker->client ) {
		keg->parent = attacker;
	}
	keg->think = G_KegBlast;
	keg->nextthink = level.time + 90;		// (one after the other looks better)
}

#define KEGS_EACH		4

void Weapon_Keg_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*k, *oldest = NULL;
	vec3_t		v, to;
	trace_t		tr;
	int			i, num = 0;
	qboolean	stand = ent->client->ps.viewangles[PITCH] > 38 || ( ent->client->ps.pm_flags & PMF_DUCKED );

	k = G_Spawn();
	k->classname = "keg";
	k->think = G_KegBlast;
	k->nextthink = level.time + KEG_FUSE;
	k->s.eType = ET_MISSILE;
	k->s.weapon = WP_KEG;
	k->s.time = level.time;
	k->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	k->r.ownerNum = ent->s.number;
	k->parent = ent;
	k->splashDamage = KEG_DAMAGE * quad;
	k->clipmask = MASK_SHOT;
	k->r.contents = CONTENTS_CORPSE;		// shots hit it, people don't stumble over it
	k->takedamage = qtrue;
	k->health = 8;
	k->die = Keg_Die;
	VectorSet( k->r.mins, -8, -8, -8 );
	VectorSet( k->r.maxs, 8, 8, 8 );
	if ( stand ) {
		AngleVectors( ent->client->ps.viewangles, v, NULL, NULL );
		v[2] = 0;
		VectorNormalize( v );
		VectorMA( ent->client->ps.origin, 34, v, to );
		trap_Trace( &tr, ent->client->ps.origin, k->r.mins, k->r.maxs, to, ent->s.number, MASK_SHOT );
		VectorCopy( tr.endpos, v );
		VectorCopy( v, to );
		to[2] -= 80;
		trap_Trace( &tr, v, k->r.mins, k->r.maxs, to, ent->s.number, MASK_SHOT );
		stand = tr.fraction < 1 && !tr.startsolid && tr.plane.normal[2] > 0.7f && ( BG_ShipAt( tr.endpos, 0 ) >= 0 || BG_OnIsle( tr.endpos ) );
	}
	if ( stand ) {
		k->ship = BG_OnIsle( tr.endpos ) ? 3 : BG_ShipAt( tr.endpos, 0 ) + 1;
		VectorSubtract( tr.endpos, bg_ships[k->ship - 1].org, k->shipOffset );
		G_SetOrigin( k, tr.endpos );
		k->s.time2 = 1;
		k->r.ownerNum = ENTITYNUM_NONE;
		k->nextthink = level.time + KEG_STANDS;
		k->think = G_FreeEntity;
		trap_LinkEntity( k );
		for ( i = MAX_CLIENTS ; i < level.num_entities ; i++ ) {
			gentity_t	*e = &g_entities[i];

			if ( e != k && e->inuse && e->s.eType == ET_MISSILE && e->s.weapon == WP_KEG && e->s.time2 && e->parent == ent ) {
				num++;
				if ( !oldest || e->s.time < oldest->s.time ) {
					oldest = e;
				}
			}
		}
		if ( num >= KEGS_EACH ) {
			G_FreeEntity( oldest );
		}
		return;
	}
	k->s.pos.trType = TR_GRAVITY;
	k->s.pos.trTime = level.time;
	VectorCopy( start, k->s.pos.trBase );
	VectorScale( dir, KEG_SPEED, v );
	v[2] += 130;
	VectorMA( v, 0.5f, ent->client->ps.velocity, v );
	VectorCopy( v, k->s.pos.trDelta );
	SnapVector( k->s.pos.trDelta );
	VectorCopy( start, k->r.currentOrigin );
	trap_LinkEntity( k );
}

// kegs in your hands and the right mouse button: a trail of powder, wherever you walk
void G_PourPowder( gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	vec3_t		at, to;
	trace_t		tr;

	if ( cl->ps.ammo[WP_KEG] <= 0 ) {
		cl->ps.ammo[AMMO_POURED] = 0;
	}
	if ( ent->health <= 0 || cl->ps.pm_type != PM_NORMAL || cl->ps.weapon != WP_KEG || cl->ps.ammo[WP_KEG] <= 0 || !( cl->pers.cmd.buttons & BUTTON_POUR ) || cl->ps.stats[STAT_SHIPGUN]
		|| cl->ps.groundEntityNum == ENTITYNUM_NONE ) {
		cl->pouring = qfalse;
		return;
	}
	VectorCopy( cl->ps.origin, at );
	VectorCopy( at, to );
	to[2] -= 48;
	trap_Trace( &tr, at, NULL, NULL, to, ent->s.number, CONTENTS_SOLID );
	if ( tr.fraction == 1 || tr.startsolid || ( G_ShipsPointContents( tr.endpos, ent->s.number ) & CONTENTS_WATER ) ) {
		cl->pouring = qfalse;
		return;
	}
	if ( cl->pouring && Distance( tr.endpos, cl->pourAt ) < 40 ) {
		return;
	}
	if ( !cl->pouring || Distance( tr.endpos, cl->pourAt ) > 130 ) {
		VectorCopy( tr.endpos, cl->pourAt );		// the first heap, right here
	}
	G_DeckPowder( ent, cl->pourAt, tr.endpos );
	VectorCopy( tr.endpos, cl->pourAt );
	cl->pouring = qtrue;
	if ( ++cl->ps.ammo[AMMO_POURED] >= KEG_HEAPS ) {
		// this one is empty
		cl->ps.ammo[AMMO_POURED] = 0;
		cl->ps.ammo[WP_KEG]--;
	}
}

// (from G_RunMissile)
void G_KegFrame( gentity_t *keg ) {
	qboolean	wet = ( G_ShipsPointContents( keg->r.currentOrigin, keg->s.number ) & CONTENTS_WATER ) != 0;

	if ( keg->s.time2 ) {
		if ( wet ) {
			G_FreeEntity( keg );		// spoilt
		}
		return;
	}
	if ( wet ) {
		G_KegBlast( keg );				// the sea counts as well
		return;
	}
	if ( level.time - keg->s.time > 350 ) {
		keg->r.ownerNum = ENTITYNUM_NONE;		// now whoever threw it can shoot it too
	}
}

// ------------------------------------------------------------

void G_BounceMissile( gentity_t *ent, trace_t *trace );

// one of ours hit something. qfalse = not one of ours
qboolean G_PirateImpact( gentity_t *shot, trace_t *tr ) {
	if ( shot->s.generic1 == MISSILE_BALL ) {
		G_BallImpact( shot, tr );
		return qtrue;
	}
	if ( shot->s.weapon == WP_HARPOON ) {
		HarpoonHit( shot, tr );
		return qtrue;
	}
	if ( shot->s.weapon == WP_GEODE ) {
		G_GeodeHit( shot, tr );
		G_FreeEntity( shot );
		return qtrue;
	}
	if ( G_ShoreImpact( shot, tr ) ) {
		return qtrue;
	}
	if ( shot->s.weapon == WP_KEG ) {
		// (no bouncing: whatever it hits)
		G_KegBlast( shot );
		shot->s.eType = ET_GENERAL;
		return qtrue;
	}
	return qfalse;
}
