/*
broadside: the guns that only these ships have.

Hook hand (everybody has it): takes the gun out of the hands of whoever it hits.
Blunderbuss: a fistful of scrap and coins, that bounces off things once. It kicks you back.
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
				G_Damage( hit, ent, ent, d, tr.endpos, BLUNDER_DAMAGE * quad, 0, MOD_BLUNDER );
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

// ------------------------------------------------------------ hook hand

// qtrue = it's yours now
qboolean G_HookSteal( gentity_t *ent, gentity_t *from ) {
	gclient_t	*a = ent->client, *b = from->client;
	int			i, w = b->ps.weapon, best = WP_GAUNTLET;
	gentity_t	*te;

	if ( from->health <= 0 || w <= WP_MACHINEGUN || w >= WP_NUM_WEAPONS || OnSameTeam( ent, from ) || !( b->ps.stats[STAT_WEAPONS] & ( 1 << w ) ) ) {
		return qfalse;
	}
	G_HarpoonFree( from );
	b->ps.stats[STAT_WEAPONS] &= ~( 1 << w );
	a->ps.stats[STAT_WEAPONS] |= 1 << w;
	if ( b->ps.ammo[w] < 0 ) {
		a->ps.ammo[w] = -1;
	} else {
		i = b->ps.ammo[w] < 1 ? 1 : b->ps.ammo[w];
		a->ps.ammo[w] = a->ps.ammo[w] + i > 200 ? 200 : a->ps.ammo[w] + i;
	}
	b->ps.ammo[w] = 0;
	for ( i = WP_MACHINEGUN ; i < WP_NUM_WEAPONS ; i++ ) {
		if ( ( b->ps.stats[STAT_WEAPONS] & ( 1 << i ) ) && b->ps.ammo[i] && i != WP_MAP ) {
			best = i;
		}
	}
	b->ps.weapon = best;
	b->ps.weaponstate = WEAPON_RAISING;
	b->ps.weaponTime = 400;
	te = G_TempEntity( b->ps.origin, EV_STOLEN );
	te->s.eventParm = w;
	te->s.otherEntityNum = ent->s.number;
	te->s.otherEntityNum2 = from->s.number;
	te->r.svFlags |= SVF_BROADCAST;
	return qtrue;
}

// ------------------------------------------------------------ boarding axe

void Weapon_Axe_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	int			i, k, num = 0, hit[5], what = -1;
	vec3_t		angles, d, to, at, mins, maxs;
	trace_t		tr;
	gentity_t	*other, *te;
	float		damage;

	VectorSet( mins, -5, -5, -5 );
	VectorSet( maxs, 5, 5, 5 );
	VectorMA( start, AXE_REACH * 0.7f, dir, at );
	if ( G_ShipsCutRope( at, ent ) ) {
		what = 2;
	}
	for ( i = 0 ; i < 5 ; i++ ) {
		// the middle first, then to both sides
		VectorCopy( ent->client->ps.viewangles, angles );
		angles[YAW] += ( i & 1 ? 1 : -1 ) * ( ( i + 1 ) / 2 ) * 19;
		AngleVectors( angles, d, NULL, NULL );
		VectorMA( start, AXE_REACH, d, to );
		trap_Trace( &tr, start, mins, maxs, to, ent->s.number, MASK_SHOT );
		if ( tr.fraction == 1 || ( tr.surfaceFlags & SURF_NOIMPACT ) ) {
			continue;
		}
		other = &g_entities[tr.entityNum];
		if ( !other->takedamage ) {
			if ( !i ) {
				VectorCopy( tr.endpos, at );
				if ( what < 0 ) {
					what = 0;
				}
				VectorMA( tr.endpos, 12, d, to );
				G_ShipsChop( to, ent );
			}
			continue;
		}
		for ( k = 0 ; k < num && hit[k] != tr.entityNum ; k++ ) {
		}
		if ( k < num ) {
			continue;
		}
		hit[num++] = tr.entityNum;
		if ( LogAccuracyHit( other, ent ) ) {
			ent->client->accuracy_hits++;
		}
		what = other->s.eType == ET_TENTACLE ? 3 : other->client ? 1 : what < 0 ? 0 : what;
		VectorCopy( tr.endpos, at );
		damage = AXE_DAMAGE * quad * ( other->s.eType == ET_TENTACLE ? 1.8f : 1 );
		G_Damage( other, ent, ent, d, tr.endpos, damage, 0, MOD_AXE );
	}
	if ( what >= 0 ) {
		te = G_TempEntity( at, EV_AXE );
		te->s.generic1 = what;
		te->s.eventParm = DirToByte( dir );
		te->s.otherEntityNum = ent->s.number;
		te->s.otherEntityNum2 = num ? hit[0] : ENTITYNUM_NONE;
	}
}

// ------------------------------------------------------------ signal flare

void Weapon_Flare_Fire( gentity_t *ent, vec3_t start, vec3_t dir ) {
	gentity_t	*f = G_Spawn();

	f->classname = "flare";
	f->think = G_FreeEntity;
	f->nextthink = level.time + 6000;
	f->s.eType = ET_MISSILE;
	f->s.weapon = WP_FLARE;
	f->r.svFlags = SVF_USE_CURRENT_ORIGIN | SVF_BROADCAST;
	f->r.ownerNum = ent->s.number;
	f->parent = ent;
	f->clipmask = MASK_SHOT;
	f->s.pos.trType = TR_GRAVITY;
	f->s.pos.trDuration = FLARE_GRAVITY;
	f->s.pos.trTime = level.time;
	VectorCopy( start, f->s.pos.trBase );
	VectorScale( dir, FLARE_SPEED, f->s.pos.trDelta );
	SnapVector( f->s.pos.trDelta );
	VectorCopy( start, f->r.currentOrigin );
	trap_LinkEntity( f );
}

static void Signal_Think( gentity_t *sig ) {
	gentity_t	*who = sig->enemy;
	int			age = level.time - sig->s.time;

	sig->nextthink = level.time + 50;
	if ( who ) {
		// it sticks to somebody
		if ( who->inuse && who->client && who->health > 0 ) {
			VectorCopy( who->client->ps.origin, sig->r.currentOrigin );
			sig->r.currentOrigin[2] -= 20;
			VectorCopy( sig->r.currentOrigin, sig->s.pos.trBase );
			sig->s.pos.trType = TR_INTERPOLATE;
			trap_LinkEntity( sig );
		} else {
			sig->enemy = NULL;
		}
	}
	if ( age > FLARE_WAIT - 1100 + sig->count * 230 && sig->count < FLARE_BALLS ) {
		G_ShipsAnswer( sig->r.currentOrigin, sig->parent && sig->parent->inuse ? sig->parent : NULL, sig->count++ );
	}
	if ( age > FLARE_WAIT + FLARE_BALLS * 230 + 600 ) {
		G_FreeEntity( sig );
	}
}

static void FlareHit( gentity_t *f, trace_t *tr ) {
	gentity_t	*sig, *other = &g_entities[tr->entityNum], *te;
	vec3_t		at;

	if ( tr->surfaceFlags & SURF_NOIMPACT ) {
		G_FreeEntity( f );
		return;
	}
	VectorMA( tr->endpos, 2, tr->plane.normal, at );
	SnapVector( at );
	sig = G_ShipSpawnOn( at, other->client ? -2 : -1, "signal", ET_SIGNAL );
	if ( other->client ) {
		sig->ship = 0;
		sig->enemy = other;
	}
	sig->parent = f->parent;
	sig->s.time = level.time;
	sig->r.svFlags |= SVF_BROADCAST;
	sig->think = Signal_Think;
	sig->nextthink = level.time + 50;
	trap_LinkEntity( sig );
	te = G_TempEntity( at, EV_FLARE );
	te->r.svFlags |= SVF_BROADCAST;
	if ( other->takedamage ) {
		G_Damage( other, f, f->parent, NULL, at, 15, 0, MOD_CANNON );
	}
	G_FreeEntity( f );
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
	vec3_t	v;

	if ( keg->s.time2 && mod != MOD_KEG && mod != MOD_CANNON && mod != MOD_POWDER && attacker && attacker->client ) {
		// it stood there: the shot sends it rolling away, on fire
		keg->health = 8;
		G_KegLight( keg, attacker, KEG_LIT );
		keg->ship = 0;
		keg->noise_index = 1;			// what it leaks burns right away
		keg->s.eFlags |= EF_BOUNCE_HALF;
		VectorSubtract( keg->r.currentOrigin, attacker->r.currentOrigin, v );
		v[2] = 0;
		VectorNormalize( v );
		VectorScale( v, 420, v );
		v[2] = 90;
		keg->s.pos.trType = TR_GRAVITY;
		keg->s.pos.trTime = level.time;
		keg->s.pos.trDuration = 0;
		VectorCopy( keg->r.currentOrigin, keg->s.pos.trBase );
		VectorCopy( v, keg->s.pos.trDelta );
		SnapVector( keg->s.pos.trDelta );
		VectorCopy( keg->r.currentOrigin, keg->movedir );
		return;
	}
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
	k->s.eFlags = EF_BOUNCE_HALF;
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
	VectorCopy( start, k->movedir );		// (where it leaked last)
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

// (from G_RunMissile)
void G_KegFrame( gentity_t *keg ) {
	vec3_t	v, at, to;
	int		wet;
	trace_t	tr;

	VectorCopy( keg->r.currentOrigin, at );
	wet = G_ShipsPointContents( at, keg->s.number ) & CONTENTS_WATER;
	if ( keg->s.time2 ) {
		if ( wet ) {
			G_FreeEntity( keg );		// spoilt
		}
		return;
	}
	if ( keg->r.ownerNum != ENTITYNUM_NONE && level.time - keg->s.time > 350 ) {
		keg->r.ownerNum = ENTITYNUM_NONE;		// now whoever threw it can shoot it too
	}
	if ( !wet && !keg->count && Distance( at, keg->movedir ) > 52 ) {
		// powder runs out of it
		VectorCopy( at, to );
		to[2] -= 20;
		trap_Trace( &tr, at, NULL, NULL, to, keg->s.number, CONTENTS_SOLID );
		if ( tr.fraction < 1 && !tr.startsolid ) {
			VectorCopy( keg->movedir, to );
			to[2] = tr.endpos[2];
			if ( Distance( to, tr.endpos ) < 130 ) {
				G_DeckPowder( keg, to, tr.endpos, keg->noise_index );
			}
			VectorCopy( tr.endpos, keg->movedir );
		} else {
			VectorCopy( at, keg->movedir );
		}
	}
	if ( !wet && !keg->count ) {
		return;
	}
	if ( level.time - keg->s.pos.trTime < 100 && keg->count ) {
		return;
	}
	// it floats
	if ( !keg->count ) {
		keg->count = 1;
	}
	BG_EvaluateTrajectoryDelta( &keg->s.pos, level.time, v );
	VectorScale( v, 0.8f, v );
	if ( BG_ShipAt( at, 0 ) < 0 ) {
		v[1] -= 10;
	}
	v[2] = wet ? 70 : -40;
	keg->s.pos.trType = TR_LINEAR;
	keg->s.pos.trTime = level.time;
	VectorCopy( at, keg->s.pos.trBase );
	VectorCopy( v, keg->s.pos.trDelta );
	SnapVector( keg->s.pos.trDelta );
}

// ------------------------------------------------------------

void G_BounceMissile( gentity_t *ent, trace_t *trace );

// one of ours hit something. qfalse = not one of ours
qboolean G_PirateImpact( gentity_t *shot, trace_t *tr ) {
	gentity_t	*other = &g_entities[tr->entityNum];
	vec3_t		v;

	if ( shot->s.generic1 == MISSILE_BALL ) {
		G_BallImpact( shot, tr );
		return qtrue;
	}
	if ( shot->s.weapon == WP_HARPOON ) {
		HarpoonHit( shot, tr );
		return qtrue;
	}
	if ( shot->s.weapon == WP_FLARE ) {
		FlareHit( shot, tr );
		return qtrue;
	}
	if ( shot->s.weapon == WP_KEG ) {
		if ( other->client && other->takedamage ) {
			G_KegBlast( shot );
			shot->s.eType = ET_GENERAL;
			return qtrue;
		}
		BG_EvaluateTrajectoryDelta( &shot->s.pos, level.time, v );
		G_BounceMissile( shot, tr );
		// it rolls on: only what goes into the wood gets lost
		if ( tr->plane.normal[2] > 0.7f && shot->s.pos.trType != TR_STATIONARY ) {
			shot->s.pos.trDelta[0] = v[0] * 0.86f;
			shot->s.pos.trDelta[1] = v[1] * 0.86f;
		}
		if ( DotProduct( v, tr->plane.normal ) < -120 ) {
			G_AddEvent( shot, EV_KEG_BOUNCE, 0 );
		}
		return qtrue;
	}
	return qfalse;
}
