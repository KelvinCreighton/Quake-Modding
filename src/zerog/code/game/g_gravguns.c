// zerog: the guns: flip gun, gravity well, anchor rifle. What they do to movement is in
// bg_pmove.c and BG_WellPull (bg_gravity.c), so that it's predicted.

#include "g_local.h"

static gentity_t *Bolt( gentity_t *ent, const char *name, int weapon, vec3_t start ) {
	gentity_t	*bolt;

	bolt = G_Spawn();
	bolt->classname = (char *)name;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = weapon;
	bolt->r.ownerNum = ent->s.number;
	bolt->parent = ent;
	bolt->clipmask = MASK_SHOT;
	bolt->nextthink = level.time + 10000;
	bolt->think = G_ExplodeMissile;
	VectorCopy( start, bolt->r.currentOrigin );
	return bolt;
}

/*
The flip gun: whoever is hit, or near where it hits (you too: shoot your own feet), falls the
other way for a while.
*/
void Weapon_Flip_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*bolt = Bolt( ent, "flip", WP_FLIP, start );

	bolt->damage = 25 * quad;
	bolt->methodOfDeath = MOD_FLIP;
	bolt->splashMethodOfDeath = MOD_FLIP;
	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time - 50;
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, FLIP_SPEED, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );
}

void G_FlipBlast( gentity_t *bolt, const vec3_t at ) {
	int			i;
	gentity_t	*ent;
	gclient_t	*cl;
	vec3_t		d;
	float		reach;

	for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
		cl = ent->client;
		if ( !ent->inuse || !cl || cl->sess.sessionTeam == TEAM_SPECTATOR || cl->ps.pm_type != PM_NORMAL ) {
			continue;
		}
		VectorSubtract( cl->ps.origin, at, d );
		reach = ent == bolt->parent ? 70 : 60;
		if ( VectorLength( d ) > reach || cl->ps.stats[STAT_ADRIFT] ) {
			continue;
		}
		if ( ent != bolt->parent && bolt->parent && OnSameTeam( ent, bolt->parent ) && !g_friendlyFire.integer ) {
			continue;
		}
		cl->flipDown = BG_Opposite( cl->ps.stats[STAT_DOWN] ) + 1;
		cl->flipUntil = level.time + FLIP_TIME;
		G_GravBlame( ent, bolt->parent );
		G_AddEvent( ent, EV_FLIPPED, cl->flipDown - 1 );
	}
}

/*
The gravity well: a grenade that opens into a hole. It pulls everything to it, and then it bursts.
*/
static void Well_Burst( gentity_t *well ) {
	gentity_t	*parent = well->parent;

	bg_wells[well->count].end = 0;
	well->s.eType = ET_GENERAL;
	well->s.loopSound = 0;
	G_AddEvent( well, EV_WELL_BURST, 0 );
	well->freeAfterEvent = qtrue;
	if ( G_RadiusDamage( well->r.currentOrigin, parent && parent->client ? parent : NULL, well->splashDamage, 190, well, MOD_WELL ) ) {
		parent->client->accuracy_hits++;
	}
	trap_LinkEntity( well );
}

void G_OpenWell( gentity_t *nade ) {
	int			i;
	bg_well_t	*w;
	vec3_t		at;

	VectorCopy( nade->r.currentOrigin, at );
	SnapVector( at );
	for ( i = 0, w = bg_wells ; i < MAX_WELLS && w->end ; i++, w++ ) {
	}
	if ( i == MAX_WELLS ) {
		G_ExplodeMissile( nade );
		return;
	}
	w->start = level.time;
	w->end = level.time + WELL_TIME;
	VectorCopy( at, w->origin );
	G_SetOrigin( nade, at );
	nade->s.eType = ET_WELL;
	nade->s.time = w->start;
	nade->s.time2 = w->end;
	nade->s.eFlags = 0;
	nade->r.contents = 0;
	nade->count = i;
	nade->s.loopSound = G_SoundIndex( "sound/zerog/well.wav" );
	nade->think = Well_Burst;
	nade->nextthink = w->end;
	G_AddEvent( nade, EV_WELL_OPEN, 0 );
	trap_LinkEntity( nade );
}

void Weapon_Well_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*nade = Bolt( ent, "well", WP_WELL, start );
	vec3_t		v;

	BG_Rise( ent->client->ps.stats[STAT_DOWN], dir, 0.12f );
	VectorNormalize( dir );
	nade->s.eFlags = EF_BOUNCE_HALF;
	nade->splashDamage = 85 * quad;
	nade->think = G_OpenWell;
	nade->nextthink = level.time + 750;
	VectorScale( dir, WELL_SPEED, v );
	SnapVector( v );
	BG_Fall( &nade->s.pos, start, v, level.time - 50 );
}

// a well pulls rockets, guns that lie about and corpses too
qboolean G_WellDrag( gentity_t *ent, const vec3_t at ) {
	vec3_t	pull, v;
	float	dt;

	if ( ent->s.eType == ET_ITEM && !( ent->flags & FL_DROPPED_ITEM ) ) {
		return qfalse;
	}
	if ( !BG_WellPull( at, level.time, pull ) ) {
		return qfalse;
	}
	dt = ( level.time - level.previousTime ) * 0.001f;
	BG_EvaluateTrajectoryDelta( &ent->s.pos, level.time, v );
	VectorMA( v, ent->s.weapon == WP_WELL && ent->s.eType == ET_MISSILE ? 0 : dt, pull, v );
	VectorCopy( at, ent->s.pos.trBase );
	VectorCopy( v, ent->s.pos.trDelta );
	ent->s.pos.trTime = level.time;
	return qtrue;
}

/*
The anchor rifle: four times the weight, slow, and no jumping. Anyone in the air comes down hard.
*/
void Weapon_Anchor_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	trace_t		tr;
	vec3_t		end;
	gentity_t	*hit, *tent;

	VectorMA( start, 8192, dir, end );
	trap_Trace( &tr, start, NULL, NULL, end, ent->s.number, MASK_SHOT );
	hit = &g_entities[tr.entityNum];
	VectorCopy( tr.endpos, end );
	SnapVectorTowards( end, start );
	tent = G_TempEntity( end, EV_ANCHOR_BEAM );
	VectorCopy( start, tent->s.origin2 );
	tent->s.clientNum = ent->s.clientNum;
	tent->s.otherEntityNum = tr.entityNum;
	tent->s.eventParm = hit->client != NULL;
	if ( hit->takedamage ) {
		if ( hit->client && hit->health > 0 && !OnSameTeam( hit, ent ) ) {
			hit->client->heavyUntil = level.time + ANCHOR_TIME;
			G_GravBlame( hit, ent );
		}
		if ( LogAccuracyHit( hit, ent ) ) {
			ent->client->accuracy_hits++;
		}
		G_Damage( hit, ent, ent, dir, tr.endpos, 45 * quad, DAMAGE_NO_KNOCKBACK, MOD_ANCHOR );
	}
}
