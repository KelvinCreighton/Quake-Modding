// slagworks: the guns of the foundry.
//
// WP_MOLTEN	the slag MIRV: a shell that splits on impact, by itself after a while, or when
//				you press zoom. Out come globs of molten metal. They set players on fire, and
//				leave puddles (ET_PUDDLE) that burn whoever steps in them until they cool.
//				A puddle on a conveyor belt goes along with it.
// WP_SMOKE	the smoke launcher of Shattered Void
// WP_MAGNET	the magnet gun: hold fire to hold a player, a body, a dropped thing, or a
//				rocket / grenade / BFG ball. Let go of fire and it's flung away. Whoever then
//				dies in the metal or below a press, was killed by you (G_ThrownBy).
//				Without any of those, all metal items in front of you come to you.

#include "g_local.h"

#define GLOB_DAMAGE			12
#define BURN_TIME			2000		// you're on fire this long after the last touch
#define BURN_STEP			250
#define BURN_DAMAGE			5
#define PUDDLE_DAMAGE		6			// every PUDDLE_STEP, however many you stand in
#define PUDDLE_STEP			200
#define PUDDLE_THINK		100
#define PUDDLE_HOT			8000
#define PUDDLE_COOL			2500		// harmless, and then it's gone
#define PUDDLE_GROW			5
#define PUDDLE_MAX_RADIUS	48
#define MAX_PUDDLES			72

#define MAGNET_RANGE		1000
#define MAGNET_PULL			8			// how eagerly it goes where it should
#define MAGNET_MAX_HOLD		3000		// then a player slips away...
#define MAGNET_IMMUNE		1500		// ...and can't be held for a moment
#define MAGNET_THROW		950
#define MAGNET_CONE			0.9f		// cosine: metal things this far off your aim come too
#define MAGNET_ITEM_SPEED	650
#define MAGNET_ITEM_BACK	5000		// not picked up for this long: back to its spot
#define MAGNET_CREDIT		4000		// it's your kill if they die this soon after

// ------------------------------------------------------------ on fire

static void G_SetOnFire( gentity_t *victim, int by ) {
	gclient_t	*cl = victim->client;

	if ( !cl || victim->health <= 0 || cl->ps.powerups[PW_BATTLESUIT] > level.time ) {
		return;
	}
	if ( cl->burnEnd < level.time ) {
		cl->burnNext = level.time + BURN_STEP;
	}
	cl->burnEnd = level.time + BURN_TIME;
	cl->burnBy = by;
}

static gentity_t *G_ClientOrNull( int num ) {
	if ( num < 0 || num >= level.maxclients || !g_entities[num].inuse || !g_entities[num].client
		|| g_entities[num].client->pers.connected != CON_CONNECTED ) {
		return NULL;
	}
	return &g_entities[num];
}

static void G_BurnFrame( gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	gentity_t	*by;

	if ( ent->health <= 0 || cl->noclip || cl->ps.powerups[PW_BATTLESUIT] > level.time ) {
		cl->burnEnd = 0;
	}
	if ( cl->burnEnd > level.time && cl->burnNext <= level.time ) {
		cl->burnNext = level.time + BURN_STEP;
		by = G_ClientOrNull( cl->burnBy );
		G_Damage( ent, by, by, NULL, NULL, BURN_DAMAGE, 0, MOD_MOLTEN );
	}
	cl->ps.stats[STAT_BURNING] = cl->burnEnd > level.time && ent->health > 0;
}

// ------------------------------------------------------------ puddles

/*
The widest circle (up to r) that lies on the floor all round: no puddles that stick out
over an edge or into a wall
*/
static int Puddle_Fit( vec3_t org, int r ) {
	int		i;
	vec3_t	mid, from, to;
	trace_t	tr;

	VectorCopy( org, mid );
	mid[2] += 6;
	for ( ; r > 12 ; r -= 8 ) {
		for ( i = 0 ; i < 8 ; i++ ) {
			VectorCopy( mid, from );
			from[0] += r * cos( i * M_PI / 4 );
			from[1] += r * sin( i * M_PI / 4 );
			trap_Trace( &tr, mid, NULL, NULL, from, ENTITYNUM_NONE, MASK_SOLID );
			if ( tr.fraction < 1 ) {
				break;
			}
			VectorCopy( from, to );
			to[2] -= 12;
			trap_Trace( &tr, from, NULL, NULL, to, ENTITYNUM_NONE, MASK_SOLID );
			if ( tr.fraction == 1 || fabs( tr.endpos[2] - org[2] ) > 3 ) {
				break;
			}
		}
		if ( i == 8 ) {
			return r;
		}
	}
	return 12;
}

static void Puddle_Think( gentity_t *ent ) {
	int			i;
	const float	*belt;
	float		r;
	vec3_t		d, below, from;
	trace_t		tr;
	gentity_t	*other, *by;

	if ( level.time >= ent->s.time2 ) {
		G_FreeEntity( ent );
		return;
	}
	ent->nextthink = level.time + PUDDLE_THINK;

	// a belt takes it along, into the fire at the end
	if ( ent->s.groundEntityNum != ENTITYNUM_WORLD ) {
		BG_EvaluateTrajectory( &ent->s.pos, level.time, ent->r.currentOrigin );
		VectorCopy( ent->r.currentOrigin, from );
		VectorCopy( ent->r.currentOrigin, below );
		from[2] += 4;
		below[2] -= 6;
		trap_Trace( &tr, from, NULL, NULL, below, ent->s.number, MASK_SOLID );
		belt = G_Conveyor( tr.entityNum );
		if ( tr.fraction == 1 || tr.startsolid || ( !belt && tr.entityNum != ENTITYNUM_WORLD ) ) {
			G_FreeEntity( ent );
			return;
		}
		if ( belt ) {
			VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
			VectorCopy( belt, ent->s.pos.trDelta );
			ent->s.pos.trType = TR_LINEAR;
			ent->s.pos.trTime = level.time;
		} else {
			G_SetOrigin( ent, ent->r.currentOrigin );
		}
		ent->s.groundEntityNum = tr.entityNum;
		trap_LinkEntity( ent );
	}

	if ( level.time >= ent->s.time ) {
		return;			// cold
	}
	r = ent->s.generic1 + 12;
	by = G_ClientOrNull( ent->count );
	for ( i = 0, other = g_entities ; i < level.maxclients ; i++, other++ ) {
		if ( !other->inuse || !other->client || other->health <= 0 || other->client->noclip
			|| other->s.eType != ET_PLAYER || other->client->puddleNext > level.time ) {
			continue;
		}
		if ( other == by && level.time < ent->timestamp + 700 ) {
			continue;		// (you can walk while you're spraying)
		}
		VectorSubtract( other->r.currentOrigin, ent->r.currentOrigin, d );
		d[2] += other->r.mins[2];
		if ( d[2] < -8 || d[2] > 10 || d[0] * d[0] + d[1] * d[1] > r * r ) {
			continue;
		}
		other->client->puddleNext = level.time + PUDDLE_STEP;
		G_SetOnFire( other, ent->count );
		G_Damage( other, ent, by, NULL, NULL, PUDDLE_DAMAGE, 0, MOD_MOLTEN );
	}
}

static void Puddle_Drop( vec3_t org, int owner, int ground ) {
	int			i, num;
	gentity_t	*ent, *oldest;
	vec3_t		d;

	num = 0;
	oldest = NULL;
	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( !ent->inuse || ent->s.eType != ET_PUDDLE ) {
			continue;
		}
		num++;
		if ( !oldest || ent->s.time2 < oldest->s.time2 ) {
			oldest = ent;
		}
		VectorSubtract( org, ent->r.currentOrigin, d );
		if ( ent->count == owner && fabs( d[2] ) < 6 && d[0] * d[0] + d[1] * d[1] < Square( ent->s.generic1 * 0.8f + 8 ) ) {
			// more of the same: wider, and hot again
			if ( ent->s.generic1 < PUDDLE_MAX_RADIUS ) {
				i = ent->s.generic1 + PUDDLE_GROW;
				i = Puddle_Fit( ent->r.currentOrigin, i > PUDDLE_MAX_RADIUS ? PUDDLE_MAX_RADIUS : i );
				if ( i > ent->s.generic1 ) {
					ent->s.generic1 = i;
				}
			}
			ent->s.time = level.time + PUDDLE_HOT;
			ent->s.time2 = ent->s.time + PUDDLE_COOL;
			return;
		}
	}
	if ( num >= MAX_PUDDLES ) {
		G_FreeEntity( oldest );
	}
	ent = G_Spawn();
	ent->classname = "puddle";
	ent->s.eType = ET_PUDDLE;
	ent->count = owner;
	ent->timestamp = level.time;
	ent->s.generic1 = Puddle_Fit( org, 28 );
	ent->s.time = level.time + PUDDLE_HOT;
	ent->s.time2 = ent->s.time + PUDDLE_COOL;
	ent->s.groundEntityNum = ground;
	VectorSet( ent->r.mins, -24, -24, 0 );
	VectorSet( ent->r.maxs, 24, 24, 8 );
	G_SetOrigin( ent, org );
	ent->think = Puddle_Think;
	ent->nextthink = level.time + 50;
	trap_LinkEntity( ent );
}

// ------------------------------------------------------------ the slag MIRV

// a missile of WP_MOLTEN. s.generic1 = 1: the shell, 0: a glob
static gentity_t *Slag_Missile( gentity_t *owner, const vec3_t start, const vec3_t vel, int damage ) {
	gentity_t	*m;

	m = G_Spawn();
	m->classname = "slag";
	m->nextthink = level.time + 5000;
	m->think = G_FreeEntity;
	m->s.eType = ET_MISSILE;
	m->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	m->s.weapon = WP_MOLTEN;
	m->r.ownerNum = owner->s.number;
	m->parent = owner;
	m->damage = damage;
	m->methodOfDeath = m->splashMethodOfDeath = MOD_MOLTEN;
	m->clipmask = MASK_SHOT;
	m->s.pos.trType = TR_GRAVITY;
	m->s.pos.trTime = level.time;
	VectorCopy( start, m->s.pos.trBase );
	VectorCopy( vel, m->s.pos.trDelta );
	SnapVector( m->s.pos.trDelta );
	VectorCopy( start, m->r.currentOrigin );
	return m;
}

void Weapon_Molten_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*shell;
	vec3_t		vel;

	VectorScale( dir, SLAG_SPEED, vel );
	shell = Slag_Missile( ent, start, vel, SLAG_DAMAGE * quad );
	shell->s.generic1 = 1;
	shell->splashDamage = SLAG_SPLASH * quad;
	shell->splashRadius = SLAG_RADIUS;
	shell->s.pos.trDuration = SLAG_GRAVITY;			// custom gravity, see BG_EvaluateTrajectory
	shell->s.pos.trTime = level.time - 50;			// move a bit on the very first frame
	shell->think = G_SlagSplit;
	shell->nextthink = level.time + SLAG_SPLIT_TIME;
}

// metal everywhere
static void Slag_Release( gentity_t *shell, const vec3_t origin, const vec3_t normal, qboolean onPlayer ) {
	gentity_t	*owner;
	vec3_t		start, carry, vel;
	trace_t		tr;
	int			i;

	// a little off what it hit, or over the head of whom it hit
	VectorMA( origin, 8, normal, start );
	if ( onPlayer ) {
		VectorCopy( origin, vel );
		vel[2] += 50;
		trap_Trace( &tr, origin, NULL, NULL, vel, ENTITYNUM_NONE, MASK_SOLID );
		if ( !tr.startsolid ) {
			VectorCopy( tr.endpos, start );
			start[2] -= 2;
		}
	}
	BG_EvaluateTrajectoryDelta( &shell->s.pos, level.time, carry );
	carry[2] = 0;
	VectorScale( carry, SLAG_KEEP, carry );
	i = DotProduct( carry, normal );
	if ( i < 0 ) {
		VectorMA( carry, -1.5f * i, normal, carry );		// back from a wall
	}
	owner = &g_entities[shell->r.ownerNum];
	for ( i = 0 ; i < SLAG_GLOBS ; i++ ) {
		vel[0] = carry[0] + crandom() * SLAG_SPREAD;
		vel[1] = carry[1] + crandom() * SLAG_SPREAD;
		vel[2] = SLAG_POP * ( 1 + 0.6f * random() );
		if ( normal[2] < -0.5f ) {
			vel[2] *= -0.3f;			// from a ceiling
		}
		VectorMA( vel, 150 * ( 1 - fabs( normal[2] ) ), normal, vel );
		Slag_Missile( owner, start, vel, GLOB_DAMAGE * shell->damage / SLAG_DAMAGE );	// (quad)
	}
	shell->s.weapon = WP_ROCKET_LAUNCHER;		// what the blast looks like
}

// in the air: the time is up, or its owner pressed zoom
void G_SlagSplit( gentity_t *shell ) {
	vec3_t	origin, up = { 0, 0, 1 };

	VectorCopy( shell->r.currentOrigin, origin );
	Slag_Release( shell, origin, up, qfalse );
	shell->think = NULL;
	G_ExplodeMissile( shell );
}

// from ClientThink_real: counts your shells, and zoom splits the oldest one
void G_SlagShells( gentity_t *ent ) {
	int			i, count;
	gentity_t	*m, *oldest;
	gclient_t	*cl = ent->client;

	count = 0;
	oldest = NULL;
	for ( i = MAX_CLIENTS, m = g_entities + i ; i < level.num_entities ; i++, m++ ) {
		if ( m->inuse && m->s.eType == ET_MISSILE && m->s.weapon == WP_MOLTEN && m->s.generic1
			&& !m->freeAfterEvent && m->r.ownerNum == ent->s.number ) {
			count++;
			if ( !oldest || m->nextthink < oldest->nextthink ) {
				oldest = m;
			}
		}
	}
	if ( oldest && ( cl->buttons & BUTTON_SLAGSPLIT ) && !( cl->oldbuttons & BUTTON_SLAGSPLIT ) && ent->health > 0 ) {
		G_SlagSplit( oldest );
		count--;
	}
	cl->ps.stats[STAT_SHELLS] = count;
}

// from G_MissileImpact, which does the damage of the thing itself
void G_MoltenImpact( gentity_t *glob, gentity_t *other, trace_t *tr ) {
	if ( other->client ) {
		G_SetOnFire( other, glob->r.ownerNum );
	}
	if ( glob->s.generic1 ) {
		Slag_Release( glob, tr->endpos, tr->plane.normal, other->client != NULL );
	} else if ( !other->client && tr->plane.normal[2] > 0.95f && ( tr->entityNum == ENTITYNUM_WORLD || G_Conveyor( tr->entityNum ) )
		&& !( trap_PointContents( tr->endpos, -1 ) & MASK_WATER ) ) {
		Puddle_Drop( tr->endpos, glob->r.ownerNum, tr->entityNum );
	}
}

// ------------------------------------------------------------ the magnet gun

typedef enum { MG_NOTHING, MG_PLAYER, MG_BODY, MG_ITEM, MG_MISSILE } magnetKind_t;

// what is this to a magnet?
static magnetKind_t Magnet_Kind( gentity_t *holder, gentity_t *t ) {
	if ( !t->inuse || t == holder ) {
		return MG_NOTHING;
	}
	if ( t->client ) {
		if ( t->client->noclip || t->s.eType != ET_PLAYER || !t->r.linked ) {
			return MG_NOTHING;
		}
		if ( t->health <= 0 ) {
			return t->r.contents & CONTENTS_CORPSE ? MG_BODY : MG_NOTHING;
		}
		return OnSameTeam( holder, t ) ? MG_NOTHING : MG_PLAYER;
	}
	if ( t->s.eType == ET_PLAYER && t->physicsObject && ( t->r.contents & CONTENTS_CORPSE ) ) {
		return MG_BODY;
	}
	if ( t->s.eType == ET_ITEM && ( t->flags & FL_DROPPED_ITEM ) ) {
		return MG_ITEM;
	}
	if ( t->s.eType == ET_MISSILE && ( t->s.weapon == WP_ROCKET_LAUNCHER || t->s.weapon == WP_GRENADE_LAUNCHER
		|| t->s.weapon == WP_BFG || t->s.weapon == WP_SMOKE || ( t->s.weapon == WP_MOLTEN && t->s.generic1 ) ) ) {
		return MG_MISSILE;
	}
	return MG_NOTHING;
}

static qboolean Magnet_Sees( gentity_t *holder, vec3_t eye, gentity_t *t ) {
	trace_t	tr;

	trap_Trace( &tr, eye, NULL, NULL, t->r.currentOrigin, holder->s.number, MASK_SOLID );
	return tr.fraction == 1 || tr.entityNum == t->s.number;
}

static gentity_t *Magnet_Find( gentity_t *holder, vec3_t eye, vec3_t forward ) {
	int				i;
	gentity_t		*t, *best;
	magnetKind_t	kind;
	vec3_t			d;
	float			along, off, width, score, bestScore;

	best = NULL;
	bestScore = 99;
	for ( i = 0, t = g_entities ; i < level.num_entities ; i++, t++ ) {
		kind = Magnet_Kind( holder, t );
		if ( kind == MG_NOTHING || ( kind == MG_PLAYER && t->client->magnetFree > level.time )
			|| ( kind == MG_MISSILE && t->r.ownerNum == holder->s.number ) ) {
			continue;
		}
		VectorSubtract( t->r.currentOrigin, eye, d );
		along = DotProduct( d, forward );
		if ( along < 0 || along > MAGNET_RANGE ) {
			continue;
		}
		VectorMA( d, -along, forward, d );
		off = VectorLength( d );
		width = kind == MG_MISSILE ? 50 + along * 0.12f : 30 + along * 0.05f;
		// players and missiles first
		score = off / width + ( kind == MG_BODY || kind == MG_ITEM ? 1 : 0 );
		if ( off > width || score >= bestScore || !Magnet_Sees( holder, eye, t ) ) {
			continue;
		}
		best = t;
		bestScore = score;
	}
	return best;
}

static void Magnet_Move( gentity_t *holder, gentity_t *t, magnetKind_t kind, vec3_t vel, qboolean thrown ) {
	if ( t->client ) {
		VectorCopy( vel, t->client->ps.velocity );
		if ( kind == MG_PLAYER ) {
			// no brakes on the floor
			t->client->ps.pm_time = thrown ? 250 : 100;
			t->client->ps.pm_flags |= PMF_TIME_KNOCKBACK;
			t->client->thrownBy = holder->s.number;
			t->client->thrownTime = level.time;
		}
		return;
	}
	if ( kind == MG_MISSILE ) {
		// it's yours now
		t->parent = holder;
		t->r.ownerNum = holder->s.number;
		t->s.pos.trType = thrown && ( t->s.weapon == WP_GRENADE_LAUNCHER || t->s.weapon == WP_SMOKE ) ? TR_GRAVITY : TR_LINEAR;
		t->nextthink = level.time + ( t->s.weapon == WP_GRENADE_LAUNCHER || !thrown ? 2500 : 10000 );
	} else {
		t->s.pos.trType = TR_GRAVITY;
		t->s.groundEntityNum = ENTITYNUM_NONE;
	}
	VectorCopy( t->r.currentOrigin, t->s.pos.trBase );
	VectorCopy( vel, t->s.pos.trDelta );
	SnapVector( t->s.pos.trDelta );
	t->s.pos.trTime = level.time;
}

// back to its own spot, if a magnet took it away (also from RespawnItem)
void G_ItemHome( gentity_t *ent ) {
	if ( !ent->itemAway ) {
		return;
	}
	ent->itemAway = qfalse;
	G_SetOrigin( ent, ent->itemHome );
	ent->s.groundEntityNum = ent->itemHomeGround;
	trap_LinkEntity( ent );
}

static void Magnet_ItemBack( gentity_t *ent ) {
	G_ItemHome( ent );
	G_AddEvent( ent, EV_ITEM_RESPAWN, 0 );
}

/*
Everything made of metal that you can use and that's in front of you comes to you: armour,
shards, guns and ammo. The nearest one, or NULL
*/
static gentity_t *Magnet_Items( gentity_t *holder, vec3_t eye, vec3_t forward ) {
	int			i;
	gentity_t	*t, *nearest;
	vec3_t		d, vel;
	float		along, len, best;

	nearest = NULL;
	best = MAGNET_RANGE;
	for ( i = MAX_CLIENTS, t = g_entities + i ; i < level.num_entities ; i++, t++ ) {
		if ( !t->inuse || t->s.eType != ET_ITEM || !t->item || !( t->r.contents & CONTENTS_TRIGGER )
			|| ( t->item->giType != IT_ARMOR && t->item->giType != IT_WEAPON && t->item->giType != IT_AMMO )
			|| !BG_CanItemBeGrabbed( g_gametype.integer, &t->s, &holder->client->ps ) ) {
			continue;
		}
		VectorSubtract( t->r.currentOrigin, eye, d );
		along = DotProduct( d, forward );
		len = VectorLength( d );
		// (what's nearly here comes all the way, wherever you look)
		if ( len > MAGNET_RANGE || ( len > 100 && along < len * MAGNET_CONE ) || !Magnet_Sees( holder, eye, t ) ) {
			continue;
		}
		if ( !( t->flags & FL_DROPPED_ITEM ) ) {
			if ( !t->itemAway ) {
				t->itemAway = qtrue;
				VectorCopy( t->r.currentOrigin, t->itemHome );
				t->itemHomeGround = t->s.groundEntityNum;
			}
			t->think = Magnet_ItemBack;
			t->nextthink = level.time + MAGNET_ITEM_BACK;
		}
		VectorSubtract( holder->client->ps.origin, t->r.currentOrigin, vel );
		VectorNormalize( vel );
		VectorScale( vel, MAGNET_ITEM_SPEED, vel );
		if ( len > 200 ) {
			vel[2] += 60;			// off the floor, over the edges
		}
		Magnet_Move( holder, t, MG_ITEM, vel, qfalse );
		if ( len < best ) {
			best = len;
			nearest = t;
		}
	}
	return nearest;
}

/*
================
G_MagnetFrame

Once per server frame for every player
================
*/
static void G_MagnetFrame( gentity_t *ent ) {
	gclient_t		*cl = ent->client;
	gentity_t		*t;
	magnetKind_t	kind;
	qboolean		firing;
	vec3_t			eye, forward, dest, vel;
	float			speed, most;

	firing = ent->health > 0 && cl->ps.weapon == WP_MAGNET && cl->ps.weaponstate == WEAPON_FIRING
		&& cl->ps.ammo[WP_MAGNET] && ( cl->pers.cmd.buttons & BUTTON_ATTACK );

	VectorCopy( cl->ps.origin, eye );
	eye[2] += cl->ps.viewheight;
	AngleVectors( cl->ps.viewangles, forward, NULL, NULL );

	t = NULL;
	kind = MG_NOTHING;
	if ( cl->magnet ) {
		t = &g_entities[cl->magnet - 1];
		kind = Magnet_Kind( ent, t );
		if ( kind != MG_NOTHING && Magnet_Sees( ent, eye, t ) ) {
			cl->magnetSeen = level.time;
		}
		if ( kind == MG_NOTHING || ent->health <= 0 || level.time - cl->magnetSeen > 400 ) {
			t = NULL;			// gone
			cl->magnetNext = level.time + 300;
		} else if ( !firing ) {
			// throw it
			VectorScale( forward, kind == MG_MISSILE ? MAGNET_THROW * 1.4f : MAGNET_THROW, vel );
			if ( kind != MG_MISSILE || t->s.weapon == WP_GRENADE_LAUNCHER ) {
				vel[2] += 80;
			}
			Magnet_Move( ent, t, kind, vel, qtrue );
			if ( kind == MG_PLAYER ) {
				t->client->magnetFree = level.time + 500;
			}
			G_AddEvent( ent, EV_GENERAL_SOUND, G_SoundIndex( "sound/slagworks/fling.wav" ) );
			t = NULL;
			cl->magnetNext = level.time + 400;
		} else if ( kind == MG_PLAYER && level.time - cl->magnetStart > MAGNET_MAX_HOLD ) {
			t->client->magnetFree = level.time + MAGNET_IMMUNE;
			t = NULL;
			cl->magnetNext = level.time + 1000;
		}
	} else if ( firing && level.time >= cl->magnetNext ) {
		t = Magnet_Find( ent, eye, forward );
		if ( t ) {
			kind = Magnet_Kind( ent, t );
			cl->magnetStart = cl->magnetSeen = level.time;
			G_AddEvent( ent, EV_GENERAL_SOUND, G_SoundIndex( "sound/slagworks/grab.wav" ) );
		}
	}

	if ( t ) {
		if ( kind == MG_ITEM ) {
			VectorCopy( cl->ps.origin, dest );		// you want it, don't you
		} else {
			VectorMA( eye, kind == MG_PLAYER ? 120 : 90, forward, dest );
		}
		VectorSubtract( dest, t->r.currentOrigin, vel );
		speed = VectorNormalize( vel ) * MAGNET_PULL;
		most = kind == MG_MISSILE ? 1200 : 800;
		VectorScale( vel, speed > most ? most : speed, vel );
		if ( kind == MG_MISSILE ) {
			VectorMA( vel, 20, forward, vel );		// so that a rocket points forward
		} else if ( kind == MG_PLAYER && t->client->ps.groundEntityNum != ENTITYNUM_NONE && vel[2] < 120 ) {
			vel[2] = 120;							// off the floor
		}
		Magnet_Move( ent, t, kind, vel, qfalse );
	}
	cl->magnet = t ? t->s.number + 1 : 0;
	cl->ps.stats[STAT_MAGNET] = cl->magnet;
	if ( firing && !t ) {
		t = Magnet_Items( ent, eye, forward );
		cl->ps.stats[STAT_MAGNET] = t ? t->s.number + 1 : 0;		// (only for the beam)
	}
}

/*
================
G_ThrownBy

"targ" is hurt by the map: did somebody throw them there? NULL = no
================
*/
gentity_t *G_ThrownBy( gentity_t *targ ) {
	gentity_t	*by;

	if ( !targ->client || !targ->client->thrownTime || level.time - targ->client->thrownTime > MAGNET_CREDIT ) {
		return NULL;
	}
	by = G_ClientOrNull( targ->client->thrownBy );
	return by && by != targ && !OnSameTeam( targ, by ) ? by : NULL;
}

// from ClientEndFrame
void G_SlagGunsFrame( gentity_t *ent ) {
	if ( ent->client->ps.ammo[WP_MOLTEN] > SLAG_MAX_AMMO ) {
		ent->client->ps.ammo[WP_MOLTEN] = SLAG_MAX_AMMO;
	}
	G_MagnetFrame( ent );
	G_BurnFrame( ent );
}

void G_SlagGunsPrecache( void ) {
	G_SoundIndex( "sound/slagworks/grab.wav" );
	G_SoundIndex( "sound/slagworks/fling.wav" );
}

// ------------------------------------------------------------ the smoke launcher (from Shattered Void)

static int	smokeUntil;			// no smoke clouds anywhere after this time

// a harmless grenade that goes off on the first thing it touches and leaves smoke
void Weapon_Smoke_Fire( gentity_t *ent, vec3_t start, vec3_t dir ) {
	gentity_t	*m;

	// extra vertical velocity, like the grenade launcher
	dir[2] += 0.2f;
	VectorNormalize( dir );

	m = fire_grenade( ent, start, dir );
	m->s.weapon = WP_SMOKE;
	m->s.eFlags &= ~EF_BOUNCE_HALF;		// explodes instead of bouncing
	m->nextthink = level.time + SMOKE_FLY_TIME;
	m->damage = SMOKE_DAMAGE;
	m->splashDamage = SMOKE_DAMAGE;
}

/*
================
G_SpawnSmoke

a cloud of smoke for SMOKE_TIME. It's only something to look at (and
to hide in): the clients draw it, see cg_smoke.c. Bots can't see through it.
================
*/
void G_SpawnSmoke( vec3_t origin ) {
	gentity_t	*smoke;

	smoke = G_Spawn();
	smoke->classname = "smoke";
	smoke->s.eType = ET_SMOKE;
	smoke->s.time = level.time;
	smoke->think = G_FreeEntity;
	smoke->nextthink = level.time + SMOKE_TIME;
	// as big as the cloud, so it's sent to everyone who can see any part of it
	VectorSet( smoke->r.mins, -SMOKE_RADIUS, -SMOKE_RADIUS, -SMOKE_RADIUS );
	VectorSet( smoke->r.maxs, SMOKE_RADIUS, SMOKE_RADIUS, SMOKE_RADIUS );
	G_SetOrigin( smoke, origin );
	trap_LinkEntity( smoke );
	smokeUntil = level.time + SMOKE_TIME;
}

/*
================
G_SmokeBetween

is there enough smoke between two points to hide one from the other?
================
*/
qboolean G_SmokeBetween( const vec3_t a, const vec3_t b ) {
	int		i;

	if ( level.time >= smokeUntil ) {
		return qfalse;
	}
	if ( Distance( a, b ) < 100 ) {
		return qfalse;		// close enough to see each other in it
	}
	for ( i = MAX_CLIENTS ; i < level.num_entities ; i++ ) {
		gentity_t	*e = &g_entities[i];
		vec3_t		ab, ac, nearest;
		float		len2, f;

		if ( !e->inuse || e->s.eType != ET_SMOKE || level.time < e->s.time + SMOKE_GROW_TIME
			|| level.time > e->s.time + SMOKE_TIME - SMOKE_FADE_TIME ) {
			continue;		// not thick enough yet, or any more
		}
		// how close does the line get to the middle of the cloud?
		VectorSubtract( b, a, ab );
		VectorSubtract( e->r.currentOrigin, a, ac );
		len2 = DotProduct( ab, ab );
		f = DotProduct( ac, ab ) / len2;
		if ( f < 0 ) {
			f = 0;
		} else if ( f > 1 ) {
			f = 1;
		}
		VectorMA( a, f, ab, nearest );
		if ( Distance( nearest, e->r.currentOrigin ) < SMOKE_RADIUS * 0.75f ) {
			return qtrue;
		}
	}
	return qfalse;
}
