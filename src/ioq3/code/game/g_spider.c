// g_spider.c -- minimods (mm_spiders): when a part of the map breaks, a mechanical spider
// sometimes crawls out of the hole. It runs over floors, walls and ceilings to whoever
// is nearest, leaps and explodes. They are nobody's.
// Settings: SPIDER_* in bg_public.h; drawn by cg_spider.c.
//
// ent->pos1 = away from the surface it's on, ent->pos2 = where it's heading (along
// the surface); clients get them as s.angles2 and s.origin2. ent->movedir = speed in the air.

#include "g_local.h"

#define CRAWL_STEP	6		// units; small enough not to miss an edge

static qboolean Spider_Prey( gentity_t *ent, gentity_t *owner ) {
	if ( !ent->inuse || !ent->client || ent->client->pers.connected != CON_CONNECTED
		|| ent->client->sess.sessionTeam == TEAM_SPECTATOR || ent->health <= 0
		|| ent->client->ps.pm_type != PM_NORMAL || ( ent->flags & FL_NOTARGET )
		|| ent->client->ps.powerups[PW_FROZEN] > level.time ) {
		return qfalse;
	}
	return !( owner && OnSameTeam( ent, owner ) );		// (without teams: anybody, like mines)
}

static gentity_t *Spider_Owner( gentity_t *ent ) {
	return ( ent->parent && ent->parent->client && ent->parent->client->pers.connected == CON_CONNECTED )
		? ent->parent : NULL;
}

static void Spider_Explode( gentity_t *ent ) {
	gentity_t	*owner = Spider_Owner( ent );

	ent->takedamage = qfalse;
	ent->die = NULL;
	ent->r.contents = 0;
	ent->s.generic1 = SPIDER_GONE;
	ent->s.loopSound = 0;
	ent->think = 0;
	ent->nextthink = 0;
	ent->freeAfterEvent = qtrue;
	G_AddEvent( ent, EV_MISSILE_MISS, DirToByte( ent->pos1 ) );
	G_RadiusDamage( ent->r.currentOrigin, owner ? owner : &g_entities[ENTITYNUM_WORLD],
		SPIDER_DAMAGE, MINE_RADIUS, ent, MOD_SPIDER );
	G_BreakBlast( ent->r.currentOrigin, owner, MINE_BREAK );
	trap_LinkEntity( ent );
}

static void Spider_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	ent->takedamage = qfalse;
	ent->die = NULL;
	ent->think = Spider_Explode;		// a moment later (not inside G_Damage)
	ent->nextthink = level.time + 50 + rand() % 60;
}

static void Spider_Place( gentity_t *ent, const vec3_t org ) {
	VectorCopy( org, ent->r.currentOrigin );
	VectorCopy( org, ent->s.pos.trBase );
	ent->s.pos.trType = TR_INTERPOLATE;
	VectorCopy( ent->pos1, ent->s.angles2 );
	VectorCopy( ent->pos2, ent->s.origin2 );
	trap_LinkEntity( ent );
}

// makes `dir` run along the surface; qfalse if it points straight at it
static qboolean Spider_Flatten( const vec3_t normal, vec3_t dir ) {
	VectorMA( dir, -DotProduct( dir, normal ), normal, dir );
	return VectorNormalize( dir ) > 0.01f;
}

static void Spider_RandomHeading( gentity_t *ent ) {
	do {
		VectorSet( ent->pos2, crandom(), crandom(), crandom() );
	} while ( !Spider_Flatten( ent->pos1, ent->pos2 ) );
}

static qboolean Spider_Touches( gentity_t *ent ) {
	int			i, k;
	gentity_t	*p, *owner = Spider_Owner( ent );

	for ( i = 0, p = g_entities ; i < level.maxclients ; i++, p++ ) {
		if ( !Spider_Prey( p, owner ) ) {
			continue;
		}
		for ( k = 0 ; k < 3 ; k++ ) {
			if ( ent->r.currentOrigin[k] - SPIDER_WIDE - 5 > p->r.currentOrigin[k] + p->r.maxs[k]
				|| ent->r.currentOrigin[k] + SPIDER_WIDE + 5 < p->r.currentOrigin[k] + p->r.mins[k] ) {
				break;
			}
		}
		if ( k == 3 ) {
			return qtrue;
		}
	}
	return qfalse;
}

static gentity_t *Spider_FindPrey( gentity_t *ent ) {
	int			i;
	float		d, best;
	gentity_t	*p, *found, *owner = Spider_Owner( ent );

	found = NULL;
	best = 999999;
	for ( i = 0, p = g_entities ; i < level.maxclients ; i++, p++ ) {
		if ( !Spider_Prey( p, owner ) || p->client->ps.powerups[PW_INVIS] ) {		// can't see those
			continue;
		}
		d = Distance( p->r.currentOrigin, ent->r.currentOrigin );
		if ( p == ent->enemy ) {
			d *= 0.6f;		// doesn't change its mind all the time
		}
		if ( d < best ) {
			best = d;
			found = p;
		}
	}
	return found;
}

static void Spider_Jump( gentity_t *ent, const vec3_t velocity, qboolean falling ) {
	VectorCopy( velocity, ent->movedir );
	ent->s.generic1 = SPIDER_LEAPING;
	ent->s.loopSound = 0;
	ent->timestamp = level.time;
	ent->count = falling;		// just lost its grip: doesn't explode when it lands
}

// Sits down on the surface a trace hit. New heading: the old one, bent round the corner.
static qboolean Spider_Grab( gentity_t *ent, trace_t *tr, vec3_t heading, vec3_t org ) {
	if ( ( tr->surfaceFlags & SURF_SKY ) || tr->entityNum != ENTITYNUM_WORLD ) {
		return qfalse;
	}
	VectorCopy( tr->plane.normal, ent->pos1 );
	VectorMA( tr->endpos, SPIDER_FEET, tr->plane.normal, org );
	VectorCopy( heading, ent->pos2 );
	if ( !Spider_Flatten( ent->pos1, ent->pos2 ) ) {
		Spider_RandomHeading( ent );
	}
	return qtrue;
}

/*
One small step along the surface it's on: up a wall that's in the way, or round
an edge. Changes org. qfalse = can't go on that way.
*/
static qboolean Spider_Step( gentity_t *ent, vec3_t org, float step ) {
	trace_t	tr;
	vec3_t	to, next, normal, dir, back;

	VectorCopy( ent->pos1, normal );
	VectorCopy( ent->pos2, dir );

	// something in front: climb it
	VectorMA( org, step + SPIDER_FEET, dir, to );
	trap_Trace( &tr, org, NULL, NULL, to, ent->s.number, MASK_SOLID );
	if ( tr.startsolid ) {
		VectorMA( org, 2, normal, org );
		return qfalse;
	}
	if ( tr.fraction < 1 ) {
		if ( DotProduct( tr.plane.normal, normal ) < 0.7f ) {
			ent->wait = level.time + 900;		// all the way up before it thinks again
		}
		return Spider_Grab( ent, &tr, DotProduct( tr.plane.normal, normal ) < 0.7f ? normal : dir, org );
	}
	// the surface goes on
	VectorMA( org, step, dir, next );
	VectorMA( next, -( SPIDER_FEET + 5 ), normal, to );
	trap_Trace( &tr, next, NULL, NULL, to, ent->s.number, MASK_SOLID );
	if ( tr.fraction < 1 ) {
		return Spider_Grab( ent, &tr, dir, org );
	}
	// an edge: round it
	VectorMA( to, -( step + SPIDER_FEET + 6 ), dir, back );
	trap_Trace( &tr, to, NULL, NULL, back, ent->s.number, MASK_SOLID );
	if ( tr.fraction < 1 && !tr.startsolid ) {
		VectorNegate( normal, normal );
		if ( ent->wait < level.time + 250 ) {
			ent->wait = level.time + 250;
		} else {
			ent->wait = level.time + 100;		// over the top of what it climbed
		}
		return Spider_Grab( ent, &tr, normal, org );
	}
	return qfalse;
}

static void Spider_Air( gentity_t *ent, float dt ) {
	vec3_t	to, org;
	trace_t	tr;

	ent->movedir[2] -= g_gravity.value * dt;
	VectorMA( ent->r.currentOrigin, dt, ent->movedir, to );
	trap_Trace( &tr, ent->r.currentOrigin, NULL, NULL, to, ent->s.number, MASK_SOLID );
	Spider_Place( ent, tr.endpos );
	if ( Spider_Touches( ent ) ) {
		Spider_Explode( ent );
	} else if ( tr.fraction < 1 || tr.startsolid ) {
		if ( tr.surfaceFlags & SURF_SKY ) {
			G_FreeEntity( ent );
		} else if ( ent->count && !tr.startsolid && Spider_Grab( ent, &tr, ent->pos2, org ) ) {
			ent->s.generic1 = SPIDER_RUNNING;
			ent->s.loopSound = G_SoundIndex( "sound/spider/skitter.wav" );
			Spider_Place( ent, org );
		} else {
			Spider_Explode( ent );
		}
	} else if ( level.time - ent->timestamp > 3000 ) {
		G_FreeEntity( ent );		// fell off the map
	}
}

static void Spider_Think( gentity_t *ent ) {
	vec3_t		to, want, org, vel;
	trace_t		tr;
	float		dt, dist, t, left;
	int			i;

	ent->nextthink = level.time + 1;		// every frame
	dt = ( level.time - level.previousTime ) * 0.001f;
	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	if ( level.time - ent->s.time > SPIDER_UNFOLD_TIME + SPIDER_LIFE ) {
		Spider_Explode( ent );
		return;
	}
	if ( ent->s.generic1 == SPIDER_HATCHING ) {
		if ( level.time - ent->s.time < SPIDER_UNFOLD_TIME ) {
			// the hole got deeper: it comes out of the new bottom
			VectorMA( ent->r.currentOrigin, -( SPIDER_FEET + 72 ), ent->pos1, to );
			trap_Trace( &tr, ent->r.currentOrigin, NULL, NULL, to, ent->s.number, MASK_SOLID );
			if ( tr.startsolid || ( tr.fraction < 1 && tr.entityNum == ENTITYNUM_WORLD ) ) {
				if ( !tr.startsolid && Distance( tr.endpos, ent->r.currentOrigin ) > SPIDER_FEET + 2 ) {
					VectorMA( tr.endpos, SPIDER_FEET, ent->pos1, org );
					Spider_Place( ent, org );
				}
				return;
			}
			// (or there's nothing left behind it: out it falls)
		}
		ent->s.generic1 = SPIDER_RUNNING;
		ent->s.loopSound = G_SoundIndex( "sound/spider/skitter.wav" );
		ent->health = SPIDER_HEALTH;
		ent->takedamage = qtrue;
		ent->die = Spider_Die;
		ent->r.contents = CONTENTS_CORPSE;		// shots hit it, players walk through
		trap_LinkEntity( ent );
	}
	if ( ent->s.generic1 == SPIDER_LEAPING ) {
		Spider_Air( ent, dt );
		return;
	}
	if ( Spider_Touches( ent ) ) {
		Spider_Explode( ent );
		return;
	}

	// what it holds on to is gone (it was on something that moves)
	VectorCopy( ent->r.currentOrigin, org );
	VectorMA( org, -( SPIDER_FEET + 5 ), ent->pos1, to );
	trap_Trace( &tr, org, NULL, NULL, to, ent->s.number, MASK_SOLID );
	if ( tr.fraction == 1 || tr.entityNum != ENTITYNUM_WORLD ) {
		VectorScale( ent->pos1, 60, vel );
		Spider_Jump( ent, vel, qtrue );
		return;
	}

	ent->enemy = Spider_FindPrey( ent );
	if ( !ent->enemy ) {
		return;
	}
	VectorSubtract( ent->enemy->r.currentOrigin, org, to );
	dist = VectorLength( to );
	if ( dist < SPIDER_LEAP_DIST ) {
		trap_Trace( &tr, org, NULL, NULL, ent->enemy->r.currentOrigin, ent->s.number, MASK_SOLID );
		if ( tr.fraction == 1 ) {
			// lands where they are now: keep moving and it misses
			t = dist / SPIDER_LEAP_SPEED;
			VectorScale( to, 1 / t, vel );
			if ( ent->pos1[2] > -0.3f ) {		// (from a ceiling: straight at them)
				vel[2] += 0.5f * g_gravity.value * t;
			}
			G_Sound( ent, CHAN_AUTO, G_SoundIndex( "sound/spider/leap.wav" ) );
			Spider_Jump( ent, vel, qfalse );
			return;
		}
	}

	// not getting any closer: try another way for a while
	if ( ent->pain_debounce_time == 0 || dist < ent->random - 40 ) {
		ent->random = dist;
		ent->pain_debounce_time = level.time + 2500;
	} else if ( level.time > ent->pain_debounce_time ) {
		Spider_RandomHeading( ent );
		ent->wait = level.time + 600 + rand() % 900;
		ent->random = dist;
		ent->pain_debounce_time = level.time + 3500;
	}
	// steer towards them, unless it's busy getting past something
	if ( level.time > ent->wait ) {
		VectorScale( to, 1 / dist, want );
		VectorMA( want, -DotProduct( want, ent->pos1 ), ent->pos1, want );
		if ( VectorLength( want ) > 0.15f ) {		// else they're right behind this wall: just go on
			VectorNormalize( want );
			t = 12 * dt;
			VectorMA( ent->pos2, t > 1 ? 1 : t, want, vel );
			if ( DotProduct( ent->pos2, want ) < -0.9f ) {
				VectorCopy( want, vel );
			}
			if ( Spider_Flatten( ent->pos1, vel ) ) {
				VectorCopy( vel, ent->pos2 );
			}
		}
	}
	for ( left = SPIDER_SPEED * dt, i = 0 ; left > 0.1f && i < 8 ; left -= CRAWL_STEP, i++ ) {
		if ( !Spider_Step( ent, org, left < CRAWL_STEP ? left : CRAWL_STEP ) ) {
			Spider_RandomHeading( ent );
			ent->wait = level.time + 300;
			break;
		}
	}
	Spider_Place( ent, org );
}

static int	nextSpider;

/*
============
G_SpiderHole

Pieces of the map just broke off around `spot`, hit in the direction `dir`. Maybe
there was a spider behind them.
============
*/
void G_SpiderHole( const vec3_t spot, const vec3_t dir ) {
	static const vec3_t	ways[6] = { { 0, 0, -1 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 } };
	int			i, n;
	gentity_t	*ent;
	trace_t		tr;
	vec3_t		to;

	if ( !mm_spiders.integer || ( level.time < nextSpider && nextSpider <= level.time + SPIDER_GAP ) ) {
		return;
	}
	for ( i = MAX_CLIENTS, n = 0 ; i < level.num_entities ; i++ ) {
		if ( g_entities[i].inuse && g_entities[i].s.eType == ET_SPIDER ) {
			n++;
		}
	}
	if ( n >= SPIDER_MAX ) {
		return;
	}
	// something in the hole to sit on: the back of it, or else a side
	for ( i = -1 ; i < 6 ; i++ ) {
		VectorMA( spot, 48, i < 0 ? dir : ways[i], to );
		trap_Trace( &tr, spot, NULL, NULL, to, ENTITYNUM_NONE, MASK_SOLID );
		if ( tr.startsolid ) {
			return;
		}
		if ( tr.fraction < 1 && tr.entityNum == ENTITYNUM_WORLD && !( tr.surfaceFlags & SURF_SKY ) ) {
			break;
		}
	}
	if ( i == 6 ) {
		return;
	}
	nextSpider = level.time + SPIDER_GAP;

	ent = G_Spawn();
	ent->classname = "mm_spider";
	ent->s.eType = ET_SPIDER;
	ent->s.weapon = WP_MINES;			// explodes like one
	ent->s.generic1 = SPIDER_HATCHING;	// can't be hit until it's out (Spider_Think)
	ent->s.time = level.time;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->r.ownerNum = ENTITYNUM_NONE;
	ent->think = Spider_Think;
	ent->nextthink = level.time + 1;
	VectorSet( ent->r.mins, -SPIDER_WIDE, -SPIDER_WIDE, -SPIDER_WIDE );
	VectorSet( ent->r.maxs, SPIDER_WIDE, SPIDER_WIDE, SPIDER_WIDE );
	VectorCopy( tr.plane.normal, ent->pos1 );
	Spider_RandomHeading( ent );
	VectorMA( tr.endpos, SPIDER_FEET, ent->pos1, to );
	Spider_Place( ent, to );
	G_Sound( ent, CHAN_AUTO, G_SoundIndex( "sound/spider/hatch.wav" ) );
}
