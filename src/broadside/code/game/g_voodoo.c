/*
broadside: the two guns of The Hag's Mire.

The voodoo doll throws a pin. Whoever it hits is a doll in your hand for some seconds, wherever they are and whether
you see them or not: fire stabs it, a hard swing with the mouse shakes it (they fly around, and every wall they hit
hurts), the right mouse button throws it. Close to death you twist its head off. They are free when the time is
up, when they hurt you enough, or when you take something else in your hands.
The mirror shard leaves a copy of you that walks and shoots. Whoever breaks it is hurt instead.
Both have the same place among the guns (WP_DOLL): HELD_MIRROR says which. What you see: cgame/cg_mire.c
*/
#include "g_local.h"

#define MAX_COPIES		12
#define COPY_CLIP		MASK_PLAYERSOLID

typedef struct {
	int		victim;				// + 1
	int		since, until, stabs, dealt, hurt;
	int		nextStab, nextSwing, turnedAt, nextBot;
	float	yaw, pitch, quad;
} doll_t;

typedef struct {
	int		by;					// + 1
	int		until, nextSlam, swungAt;
	qboolean	thrown;
	vec3_t	vel;
} fling_t;

typedef struct {
	gentity_t	*ent;
	int			owner, until, nextShot, nextSide, side, stuck;
	float		fall, yaw;
} copy_t;

static doll_t	dolls[MAX_CLIENTS];			// whose hands
static fling_t	flung[MAX_CLIENTS];			// who flies
static copy_t	copies[MAX_COPIES];
static int		backDoll[MAX_CLIENTS][4], backMirror[MAX_CLIENTS];

void G_VoodooClear( void ) {
	memset( dolls, 0, sizeof( dolls ) );
	memset( flung, 0, sizeof( flung ) );
	memset( copies, 0, sizeof( copies ) );
	memset( backDoll, 0, sizeof( backDoll ) );
	memset( backMirror, 0, sizeof( backMirror ) );
}

// ------------------------------------------------------------ one place for two guns

int G_GunSlot( int gun ) {
	return gun == WP_MIRROR ? WP_DOLL : gun;
}

// which gun somebody has in that place
int G_GunIn( const gentity_t *ent, int slot ) {
	return slot == WP_DOLL && ( ent->client->ps.stats[STAT_HELD] & HELD_MIRROR ) ? WP_MIRROR : slot;
}

// they have this one there now
void G_GunIs( gentity_t *ent, int gun ) {
	if ( gun == WP_MIRROR ) {
		ent->client->ps.stats[STAT_HELD] |= HELD_MIRROR;
	} else if ( gun == WP_DOLL ) {
		ent->client->ps.stats[STAT_HELD] &= ~HELD_MIRROR;
	}
}

// ------------------------------------------------------------ the doll

static void DollEvent( int kind, int owner, int victim ) {
	gentity_t	*te = G_TempEntity( g_entities[victim].client->ps.origin, EV_DOLL );

	te->s.generic1 = kind;
	te->s.otherEntityNum = owner;
	te->s.otherEntityNum2 = victim;
	te->r.svFlags |= SVF_BROADCAST;
}

static void DollGoes( int owner, int kind ) {
	doll_t	*d = &dolls[owner];

	if ( d->victim && kind >= 0 ) {
		DollEvent( kind, owner, d->victim - 1 );
	}
	d->victim = 0;
	level.clients[owner].ps.generic1 = 0;
}

static qboolean CanFly( const gentity_t *e ) {
	return e->client->ps.pm_type == PM_NORMAL && !e->client->cannon && !e->client->tentacle && e->client->ps.stats[STAT_ROPE] <= 0;
}

// they are flung that way, by this doll
static void Swing( int owner, gentity_t *who, const vec3_t v, qboolean thrown ) {
	fling_t		*f = &flung[who->s.number];
	playerState_t	*ps = &who->client->ps;

	if ( !CanFly( who ) ) {
		return;
	}
	G_ShipsThrown( who, &g_entities[owner] );
	if ( thrown ) {
		VectorCopy( v, ps->velocity );
	} else {
		VectorScale( ps->velocity, 0.3f, ps->velocity );
		VectorAdd( ps->velocity, v, ps->velocity );
		if ( ps->velocity[2] > 480 ) {
			ps->velocity[2] = 480;
		}
	}
	if ( ps->groundEntityNum != ENTITYNUM_NONE && ps->velocity[2] < 210 ) {
		ps->velocity[2] = 210;
	}
	ps->groundEntityNum = ENTITYNUM_NONE;
	ps->pm_flags |= PMF_TIME_KNOCKBACK;
	ps->pm_time = thrown ? 900 : 350;			// (no holding against it)
	f->by = owner + 1;
	f->until = level.time + ( thrown ? 2600 : 1400 );
	f->thrown = thrown;
	f->swungAt = level.time;
	VectorCopy( ps->velocity, f->vel );
}

// close to death: its head comes off, and theirs
static void Twist( gentity_t *owner, gentity_t *who ) {
	int		n = owner->s.number, damage = ( who->health + 6 ) / GUN_STRENGTH + 1;

	who->client->ps.powerups[PW_BATTLESUIT] = 0;
	DollGoes( n, DOLL_TWIST );
	flung[who->s.number].by = 0;
	G_Damage( who, owner, owner, NULL, who->client->ps.origin, damage * 100 / ( owner->client->ps.stats[STAT_MAX_HEALTH] > 0 ? owner->client->ps.stats[STAT_MAX_HEALTH] : 100 ), DAMAGE_NO_ARMOR, MOD_DOLL );
}

// qtrue = that was the last of it
static qboolean Hurt( gentity_t *owner, gentity_t *who, int damage ) {
	doll_t	*d = &dolls[owner->s.number];

	if ( who->health <= DOLL_TWISTS ) {
		Twist( owner, who );
		return qtrue;
	}
	d->dealt += damage;
	G_Damage( who, owner, owner, NULL, who->client->ps.origin, damage * d->quad, 0, MOD_DOLL );
	return who->health <= 0;
}

static void Stab( gentity_t *owner ) {
	int			n = owner->s.number;
	doll_t		*d = &dolls[n];
	gentity_t	*who = &g_entities[d->victim - 1];
	vec3_t		v;

	if ( level.time < d->nextStab ) {
		return;
	}
	d->nextStab = level.time + DOLL_STAB_TIME - 60;
	d->stabs++;
	DollEvent( DOLL_STAB, n, who->s.number );
	if ( CanFly( who ) ) {						// it jerks them off their feet
		VectorSet( v, crandom() * 170, crandom() * 170, 190 );
		VectorAdd( who->client->ps.velocity, v, who->client->ps.velocity );
		who->client->ps.pm_flags |= PMF_TIME_KNOCKBACK;
		who->client->ps.pm_time = 150;
	}
	if ( !Hurt( owner, who, DOLL_STAB_DAMAGE ) && d->victim && d->stabs >= DOLL_STABS ) {
		DollGoes( n, DOLL_ENDS );					// there's nothing left of it
	}
}

void Weapon_Doll_Fire( gentity_t *ent, vec3_t start, vec3_t dir, float quad ) {
	gentity_t	*g;

	if ( dolls[ent->s.number].victim ) {
		dolls[ent->s.number].quad = quad;
		Stab( ent );
		return;
	}
	g = G_Spawn();
	g->classname = "voodoopin";
	g->s.eType = ET_MISSILE;
	g->s.weapon = WP_DOLL;
	g->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	g->r.ownerNum = ent->s.number;
	g->parent = ent;
	g->damage = DOLL_PIN_DAMAGE * quad;
	g->methodOfDeath = MOD_DOLL;
	g->clipmask = MASK_SHOT;
	g->nextthink = level.time + 4000;
	g->think = G_FreeEntity;
	g->random = quad;
	g->s.pos.trType = TR_LINEAR;
	g->s.pos.trTime = level.time - 40;
	VectorCopy( start, g->s.pos.trBase );
	VectorScale( dir, DOLL_PIN_SPEED, g->s.pos.trDelta );
	SnapVector( g->s.pos.trDelta );
	VectorCopy( start, g->r.currentOrigin );
}

static void Bind( int owner, int victim, float quad ) {
	doll_t	*d = &dolls[owner];

	memset( d, 0, sizeof( *d ) );
	d->victim = victim + 1;
	d->since = level.time;
	d->until = level.time + DOLL_LASTS;
	d->nextStab = level.time + 250;
	d->nextBot = level.time + 600;
	d->quad = quad;
	d->yaw = level.clients[owner].ps.viewangles[YAW];
	d->pitch = level.clients[owner].ps.viewangles[PITCH];
	d->turnedAt = level.time;
	level.clients[owner].ps.generic1 = victim + 1;
}

// (from G_ShoreImpact) qtrue = one of these
qboolean G_VoodooImpact( gentity_t *shot, trace_t *tr ) {
	gentity_t	*hit = &g_entities[tr->entityNum], *by = shot->parent, *te;
	vec3_t		dir;
	int			n;

	if ( shot->s.weapon != WP_DOLL ) {
		return qfalse;
	}
	VectorCopy( shot->s.pos.trDelta, dir );
	VectorNormalize( dir );
	if ( hit->takedamage ) {
		G_Damage( hit, shot, by, dir, tr->endpos, shot->damage, 0, MOD_DOLL );
		if ( by && by->client && hit->client && hit != by ) {
			LogAccuracyHit( hit, by );
		}
	}
	n = by ? by->s.number : 0;
	if ( by && by->client && hit->client && hit != by && hit->health > 0 && by->health > 0 && !OnSameTeam( hit, by ) && by->client->ps.weapon == WP_DOLL
		&& !( by->client->ps.stats[STAT_HELD] & HELD_MIRROR ) && !dolls[n].victim ) {
		Bind( n, hit->s.number, shot->random );
		DollEvent( DOLL_BOUND, n, hit->s.number );
	} else if ( !hit->client ) {
		te = G_TempEntity( tr->endpos, EV_PLANK );
		te->s.generic1 = PLANK_PIN;
	}
	G_FreeEntity( shot );
	return qtrue;
}

// the right mouse button: it flies out of your hand, and so do they
void G_DollThrow( gentity_t *ent ) {
	int			n = ent->s.number;
	doll_t		*d = &dolls[n];
	gentity_t	*who;
	vec3_t		v;

	if ( !d->victim || ent->client->ps.weapon != WP_DOLL || !( ent->client->pers.cmd.buttons & BUTTON_POUR ) || level.time < d->since + 250 ) {
		return;
	}
	who = &g_entities[d->victim - 1];
	AngleVectors( ent->client->ps.viewangles, v, NULL, NULL );
	VectorScale( v, DOLL_THROW, v );
	v[2] += 320;
	if ( v[2] < 260 ) {
		v[2] = 260;
	}
	Swing( n, who, v, qtrue );
	d->nextStab = 0;
	DollGoes( n, DOLL_THROWN );
}

// (from G_Damage) somebody hurt you: when it's enough and you have their doll, it falls
void G_DollHurt( gentity_t *targ, gentity_t *attacker, int take ) {
	doll_t	*d;

	if ( !targ->client || !attacker->client || targ == attacker ) {
		return;
	}
	d = &dolls[targ->s.number];
	if ( d->victim == attacker->s.number + 1 ) {
		d->hurt += take;
		if ( d->hurt >= DOLL_FREES ) {
			DollGoes( targ->s.number, DOLL_ENDS );
		}
	}
}

// how hard you shake it
static void Shake( gentity_t *ent ) {
	int			n = ent->s.number, msec;
	doll_t		*d = &dolls[n];
	float		yaw, pitch, turn;
	vec3_t		v, f, r, u;
	playerState_t	*ps = &ent->client->ps;

	msec = level.time - d->turnedAt;
	if ( msec < 90 ) {
		return;
	}
	yaw = AngleSubtract( ps->viewangles[YAW], d->yaw );
	pitch = AngleSubtract( ps->viewangles[PITCH], d->pitch );
	d->yaw = ps->viewangles[YAW];
	d->pitch = ps->viewangles[PITCH];
	d->turnedAt = level.time;
	turn = sqrt( yaw * yaw + pitch * pitch ) * 1000 / msec;
	if ( turn < DOLL_SHAKES || level.time < d->nextSwing || msec > 400 ) {
		return;
	}
	d->nextSwing = level.time + 170;
	AngleVectors( ps->viewangles, f, r, u );
	VectorScale( r, -yaw, v );
	VectorMA( v, -pitch, u, v );
	VectorNormalize( v );
	VectorScale( v, DOLL_SWING, v );
	v[2] += 130;
	Swing( n, &g_entities[d->victim - 1], v, qfalse );
	DollEvent( DOLL_SWUNG, n, d->victim - 1 );
}

// a bot with a doll has ideas of its own
static void BotPlays( gentity_t *ent ) {
	doll_t	*d = &dolls[ent->s.number];
	vec3_t	v;

	if ( level.time < d->nextBot ) {
		return;
	}
	d->nextBot = level.time + 450 + rand() % 500;
	if ( d->until - level.time < 1100 && CanFly( &g_entities[d->victim - 1] ) ) {
		VectorSet( v, crandom(), crandom(), 0 );
		VectorNormalize( v );
		VectorScale( v, DOLL_THROW * 0.9f, v );
		v[2] = 340;
		Swing( ent->s.number, &g_entities[d->victim - 1], v, qtrue );
		DollGoes( ent->s.number, DOLL_THROWN );
	} else if ( rand() % 5 < 3 ) {
		VectorSet( v, crandom(), crandom(), 0.2f );
		VectorNormalize( v );
		VectorScale( v, DOLL_SWING, v );
		v[2] += 130;
		Swing( ent->s.number, &g_entities[d->victim - 1], v, qfalse );
		DollEvent( DOLL_SWUNG, ent->s.number, d->victim - 1 );
	} else {
		Stab( ent );
	}
}

// did they hit something on their way?
static void Slam( gentity_t *who ) {
	fling_t		*f = &flung[who->s.number];
	gentity_t	*by;
	float		lost, *v = who->client->ps.velocity;
	int			damage, most;
	vec3_t		d;

	if ( !f->by ) {
		return;
	}
	by = &g_entities[f->by - 1];
	if ( level.time > f->until || who->health <= 0 || !by->client || by->client->pers.connected != CON_CONNECTED || !CanFly( who ) ) {
		f->by = 0;
		return;
	}
	VectorSubtract( v, f->vel, d );
	d[2] *= d[2] < 0 && d[2] > -130 ? 0 : 1;		// (falling)
	lost = VectorLength( d );
	if ( VectorLength( f->vel ) > 280 && lost > ( f->thrown ? DOLL_LANDS : DOLL_SLAMS ) && VectorLength( v ) < VectorLength( f->vel ) && level.time > f->nextSlam ) {
		damage = f->thrown ? 18 + ( lost - DOLL_LANDS ) * 0.045f : 9 + ( lost - DOLL_SLAMS ) * 0.05f;
		most = f->thrown ? DOLL_THROWN_DAMAGE : DOLL_STAB_DAMAGE;
		damage = damage > most ? most : damage;
		f->nextSlam = level.time + 240;
		DollEvent( DOLL_SLAM, by->s.number, who->s.number );
		if ( f->thrown ) {
			f->until = level.time + 700;
		}
		if ( who->health <= DOLL_TWISTS * 0.6f ) {
			f->by = 0;
			Twist( by, who );
			return;
		}
		if ( dolls[by->s.number].victim == who->s.number + 1 ) {
			if ( !Hurt( by, who, damage ) && dolls[by->s.number].victim && dolls[by->s.number].dealt >= DOLL_MOST ) {
				DollGoes( by->s.number, DOLL_ENDS );
			}
		} else {
			G_Damage( who, by, by, NULL, who->client->ps.origin, damage * dolls[by->s.number].quad, 0, MOD_DOLL );
		}
	}
	VectorCopy( v, f->vel );
}

static void RunDolls( void ) {
	int			i;
	gentity_t	*e, *who;
	doll_t		*d;

	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( !e->inuse || !e->client ) {
			dolls[i].victim = flung[i].by = 0;
			continue;
		}
		if ( e->client->pers.connected != CON_CONNECTED ) {
			dolls[i].victim = flung[i].by = 0;
			continue;
		}
		d = &dolls[i];
		if ( d->victim ) {
			who = &g_entities[d->victim - 1];
			if ( !who->inuse || !who->client || who->client->pers.connected != CON_CONNECTED || who->client->sess.sessionTeam == TEAM_SPECTATOR ) {
				DollGoes( i, -1 );
			} else if ( who->health <= 0 || e->health <= 0 || e->client->sess.sessionTeam == TEAM_SPECTATOR || e->client->ps.weapon != WP_DOLL || ( e->client->ps.stats[STAT_HELD] & HELD_MIRROR ) || level.time >= d->until ) {
				DollGoes( i, DOLL_ENDS );
			} else {
				e->client->ps.generic1 = d->victim;
				if ( e->r.svFlags & SVF_BOT ) {
					BotPlays( e );
				} else {
					Shake( e );
				}
			}
		} else if ( e->client->ps.weapon == WP_DOLL && e->health > 0 ) {
			e->client->ps.generic1 = 0;
		}
		Slam( e );
	}
}

// ------------------------------------------------------------ the mirror

static void CopyBreaks( copy_t *c, int kind ) {
	gentity_t	*te;

	if ( c->ent ) {
		te = G_TempEntity( c->ent->r.currentOrigin, EV_MIRROR );
		te->s.generic1 = kind;
		te->s.otherEntityNum = c->owner;
		G_FreeEntity( c->ent );
	}
	c->ent = NULL;
}

static void Copy_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	copy_t		*c = &copies[ent->count];
	gentity_t	*owner = &g_entities[c->owner], *te;

	ent->takedamage = qfalse;
	CopyBreaks( c, MIRROR_BREAKS );
	// all of it comes back to whoever did that
	if ( attacker && attacker->client && attacker != owner && attacker->health > 0 && owner->inuse && owner->client && !OnSameTeam( attacker, owner ) ) {
		te = G_TempEntity( attacker->client->ps.origin, EV_MIRROR );
		te->s.generic1 = MIRROR_CUTS;
		te->s.otherEntityNum = attacker->s.number;
		G_Damage( attacker, owner, owner, NULL, attacker->client->ps.origin, MIRROR_DAMAGE, 0, MOD_MIRROR );
	}
}

static copy_t *CopyMake( int owner, const vec3_t at, float yaw, int msec ) {
	copy_t		*c = NULL, *old = NULL;
	gentity_t	*ent;
	int			i, n = 0;

	for ( i = 0 ; i < MAX_COPIES ; i++ ) {
		if ( copies[i].ent && copies[i].owner == owner ) {
			n++;
			old = !old || copies[i].until < old->until ? &copies[i] : old;
		} else if ( !copies[i].ent && !c ) {
			c = &copies[i];
		}
	}
	if ( n >= MIRROR_EACH ) {
		CopyBreaks( old, MIRROR_ENDS );
		c = old;
	}
	if ( !c ) {
		return NULL;
	}
	memset( c, 0, sizeof( *c ) );
	ent = c->ent = G_Spawn();
	c->owner = owner;
	c->until = level.time + msec;
	c->yaw = yaw;
	c->nextShot = level.time + 700;
	ent->classname = "copy";
	ent->count = c - copies;
	ent->s.eType = ET_MIRROR;
	ent->s.clientNum = owner;
	ent->s.otherEntityNum = owner;
	ent->s.weapon = WP_MACHINEGUN;
	ent->s.time = level.time;
	ent->s.legsAnim = LEGS_RUN;
	ent->s.torsoAnim = TORSO_STAND;
	ent->s.pos.trType = TR_INTERPOLATE;
	ent->s.apos.trType = TR_INTERPOLATE;
	ent->s.apos.trBase[YAW] = yaw;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	ent->r.ownerNum = ENTITYNUM_NONE;
	VectorSet( ent->r.mins, -15, -15, -24 );
	VectorSet( ent->r.maxs, 15, 15, 32 );
	ent->r.contents = 0;							// (solid as soon as you are out of it)
	ent->clipmask = COPY_CLIP;
	ent->takedamage = qtrue;
	ent->flags |= FL_NO_KNOCKBACK;
	ent->health = MIRROR_HEALTH;
	ent->die = Copy_Die;
	VectorCopy( at, ent->s.pos.trBase );
	VectorCopy( at, ent->r.currentOrigin );
	trap_LinkEntity( ent );
	return c;
}

void Weapon_Mirror_Fire( gentity_t *ent, vec3_t start, vec3_t dir ) {
	gentity_t	*te;

	if ( CopyMake( ent->s.number, ent->client->ps.origin, ent->client->ps.viewangles[YAW], MIRROR_LASTS ) ) {
		te = G_TempEntity( ent->client->ps.origin, EV_MIRROR );
		te->s.generic1 = MIRROR_COMES;
		te->s.otherEntityNum = ent->s.number;
	}
}

static void CopyAt( gentity_t *ent, const vec3_t at ) {
	VectorCopy( at, ent->r.currentOrigin );
	VectorCopy( at, ent->s.pos.trBase );
	SnapVector( ent->s.pos.trBase );
	trap_LinkEntity( ent );
}

// one step. qfalse = something's in the way, or there's no ground there
static qboolean CopyWalks( copy_t *c, const vec3_t dir, float dt ) {
	gentity_t	*ent = c->ent;
	vec3_t		org, to, up;
	trace_t		tr;
	float		step = MIRROR_SPEED * dt;

	VectorCopy( ent->r.currentOrigin, org );
	VectorCopy( org, to );
	to[2] -= 1.5f;
	trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, COPY_CLIP );
	if ( tr.startsolid ) {
		if ( tr.entityNum >= level.maxclients ) {
			org[2] += 2;							// (the deck came up)
			CopyAt( ent, org );
		}
		if ( tr.entityNum >= level.maxclients ) {
			return qtrue;
		}
	}
	if ( tr.fraction == 1 && !tr.startsolid ) {
		c->fall += 800 * dt;
		VectorMA( org, step, dir, to );
		to[2] -= c->fall * dt;
		trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, to, ent->s.number, COPY_CLIP );
		if ( tr.fraction < 1 && tr.plane.normal[2] >= 0.7f ) {
			c->fall = 0;
		}
		CopyAt( ent, tr.endpos );
		return qtrue;
	}
	c->fall = 0;
	VectorCopy( org, up );
	up[2] += 18;
	trap_Trace( &tr, org, ent->r.mins, ent->r.maxs, up, ent->s.number, MASK_SOLID | CONTENTS_PLAYERCLIP );
	VectorCopy( tr.endpos, up );
	VectorMA( up, step, dir, to );
	trap_Trace( &tr, up, ent->r.mins, ent->r.maxs, to, ent->s.number, MASK_SOLID | CONTENTS_PLAYERCLIP );
	if ( tr.fraction < 0.5f ) {
		return qfalse;
	}
	VectorCopy( tr.endpos, up );
	VectorCopy( up, to );
	to[2] -= 90;
	trap_Trace( &tr, up, ent->r.mins, ent->r.maxs, to, ent->s.number, MASK_SOLID | CONTENTS_PLAYERCLIP );
	if ( tr.fraction == 1 ) {
		return qfalse;								// not over the rail
	}
	if ( tr.endpos[2] < org[2] - 24 ) {
		VectorCopy( up, tr.endpos );
		tr.endpos[2] = org[2];
	}
	CopyAt( ent, tr.endpos );
	return qtrue;
}

static gentity_t *CopyPrey( copy_t *c, const vec3_t eye ) {
	int			i;
	gentity_t	*e, *best = NULL;
	float		d, bestDist = 1500;
	trace_t		tr;

	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( i == c->owner || !e->inuse || !e->client || e->health <= 0 || e->client->sess.sessionTeam == TEAM_SPECTATOR || OnSameTeam( e, &g_entities[c->owner] ) || e->client->cannon ) {
			continue;
		}
		d = Distance( eye, e->r.currentOrigin );
		if ( d > bestDist ) {
			continue;
		}
		trap_Trace( &tr, eye, NULL, NULL, e->r.currentOrigin, c->ent->s.number, MASK_SHOT );
		if ( tr.fraction == 1 || tr.entityNum == i ) {
			best = e;
			bestDist = d;
		}
	}
	return best;
}

static void CopyShoots( copy_t *c, gentity_t *prey, const vec3_t eye ) {
	vec3_t		d, end, r, u;
	trace_t		tr;
	gentity_t	*te, *hit, *owner = &g_entities[c->owner];

	c->nextShot = level.time + MIRROR_FIRE_TIME;
	VectorSubtract( prey->r.currentOrigin, eye, d );
	VectorNormalize( d );
	PerpendicularVector( r, d );
	CrossProduct( d, r, u );
	VectorMA( eye, 2000, d, end );
	VectorMA( end, crandom() * 130, r, end );
	VectorMA( end, crandom() * 130, u, end );
	trap_Trace( &tr, eye, NULL, NULL, end, c->ent->s.number, MASK_SHOT );
	c->ent->s.torsoAnim = ( ( c->ent->s.torsoAnim & ANIM_TOGGLEBIT ) ^ ANIM_TOGGLEBIT ) | TORSO_ATTACK;
	G_AddEvent( c->ent, EV_FIRE_WEAPON, 0 );
	if ( tr.fraction == 1 || ( tr.surfaceFlags & SURF_NOIMPACT ) ) {
		return;
	}
	hit = &g_entities[tr.entityNum];
	te = G_TempEntity( tr.endpos, hit->takedamage && hit->client ? EV_BULLET_HIT_FLESH : EV_BULLET_HIT_WALL );
	te->s.eventParm = hit->takedamage && hit->client ? hit->s.number : DirToByte( tr.plane.normal );
	te->s.otherEntityNum = c->ent->s.number;
	if ( hit->takedamage && hit != owner ) {
		G_Damage( hit, c->ent, owner, d, tr.endpos, MIRROR_SHOT_DAMAGE, 0, MOD_MIRROR );
	}
}

static void RunCopy( copy_t *c, float dt ) {
	gentity_t	*ent = c->ent, *owner = &g_entities[c->owner], *prey;
	vec3_t		eye, dir, d, a;
	float		dist = 0;
	qboolean	went;

	if ( level.time >= c->until || !owner->inuse || !owner->client || owner->client->pers.connected != CON_CONNECTED || ent->r.currentOrigin[2] < SHIP_KEEL ) {
		CopyBreaks( c, MIRROR_ENDS );
		return;
	}
	if ( !ent->r.contents && ( Distance( ent->r.currentOrigin, owner->r.currentOrigin ) > 34 || owner->health <= 0 ) ) {
		ent->r.contents = CONTENTS_BODY;
		trap_LinkEntity( ent );
	}
	VectorCopy( ent->r.currentOrigin, eye );
	eye[2] += 22;
	prey = CopyPrey( c, eye );
	if ( prey ) {
		VectorSubtract( prey->r.currentOrigin, eye, d );
		dist = VectorLength( d );
		vectoangles( d, a );
		c->yaw += AngleSubtract( a[YAW], c->yaw ) * ( dt * 9 > 1 ? 1 : dt * 9 );
		ent->s.apos.trBase[PITCH] = AngleNormalize180( a[PITCH] );
		if ( level.time > c->nextShot && fabs( AngleSubtract( a[YAW], c->yaw ) ) < 12 ) {
			CopyShoots( c, prey, eye );
		}
	} else {
		ent->s.apos.trBase[PITCH] = 0;
	}
	if ( ( ent->s.torsoAnim & ~ANIM_TOGGLEBIT ) == TORSO_ATTACK && level.time > c->nextShot - MIRROR_FIRE_TIME + 330 ) {
		ent->s.torsoAnim = ( ( ent->s.torsoAnim & ANIM_TOGGLEBIT ) ^ ANIM_TOGGLEBIT ) | TORSO_STAND;
	}
	if ( level.time > c->nextSide ) {
		c->nextSide = level.time + 500 + rand() % 900;
		c->side = rand() % 3 - 1;
		if ( !prey ) {
			c->yaw += crandom() * 35;
		}
	}
	// forward unless they're close, and to the sides, as people do
	VectorSet( a, 0, c->yaw, 0 );
	AngleVectors( a, dir, d, NULL );
	VectorScale( dir, prey && dist < 330 ? ( dist < 170 ? -0.8f : 0 ) : 1, dir );
	VectorMA( dir, c->side ? c->side : prey ? 0.7f : 0, d, dir );
	VectorNormalize( dir );
	went = CopyWalks( c, dir, dt );
	if ( !went ) {
		c->side = c->side ? -c->side : 1;
		c->nextSide = level.time + 400;
		if ( !prey ) {
			c->yaw += 70 + rand() % 120;
		}
	}
	ent->s.legsAnim = ( ent->s.legsAnim & ANIM_TOGGLEBIT ) | ( went ? ( prey && dist < 170 ? LEGS_BACK : LEGS_RUN ) : LEGS_IDLE );
	ent->s.apos.trBase[YAW] = c->yaw;
	VectorCopy( ent->s.apos.trBase, ent->r.currentAngles );
	ent->s.powerups = owner->client->ps.powerups[PW_QUAD] ? 1 << PW_QUAD : 0;
}

// (from Fight in g_shipbot.c) a bot sees a copy of the one it's after: is that them? Then it aims there
qboolean G_MirrorFools( int bot, int enemy, const vec3_t eye, vec3_t at ) {
	int		i;
	trace_t	tr;

	for ( i = 0 ; i < MAX_COPIES ; i++ ) {
		if ( copies[i].ent && copies[i].owner == enemy && ( ( bot + i + copies[i].until / 1000 ) & 1 ) ) {
			trap_Trace( &tr, eye, NULL, NULL, copies[i].ent->r.currentOrigin, bot, MASK_SHOT );
			if ( tr.fraction == 1 || tr.entityNum == copies[i].ent->s.number ) {
				VectorCopy( copies[i].ent->r.currentOrigin, at );
				return qtrue;
			}
		}
	}
	return qfalse;
}

// ------------------------------------------------------------

void G_VoodooFrame( void ) {
	int		i;
	float	dt = ( level.time - level.previousTime ) * 0.001f;

	RunDolls();
	for ( i = 0 ; i < MAX_COPIES ; i++ ) {
		if ( copies[i].ent ) {
			if ( level.intermissiontime ) {
				CopyBreaks( &copies[i], MIRROR_ENDS );
			} else {
				RunCopy( &copies[i], dt > 0.1f ? 0.1f : dt );
			}
		}
	}
}

// ------------------------------------------------------------ a new version during a match

void G_VoodooSave( livePut_t put ) {
	int		i;
	float	*v;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( level.clients[i].pers.connected != CON_CONNECTED || g_entities[i].health <= 0 ) {
			continue;
		}
		if ( level.clients[i].ps.stats[STAT_HELD] & HELD_MIRROR ) {
			put( va( "mirrorgun %i\n", i ) );
		}
		if ( dolls[i].victim ) {
			put( va( "doll %i %i %i %i %i\n", i, dolls[i].victim, dolls[i].until - level.time, dolls[i].stabs, dolls[i].dealt ) );
		}
	}
	for ( i = 0 ; i < MAX_COPIES ; i++ ) {
		if ( copies[i].ent ) {
			v = copies[i].ent->r.currentOrigin;
			put( va( "copy %i %i %i %f %f %f %f\n", copies[i].owner, copies[i].until - level.time, copies[i].ent->health, v[0], v[1], v[2], copies[i].yaw ) );
		}
	}
}

qboolean G_VoodooLine( const char *token, char **p ) {
	int		i, k, h;
	vec3_t	at;
	copy_t	*c;

	if ( !strcmp( token, "mirrorgun" ) ) {
		backMirror[G_StateInt( p ) & ( MAX_CLIENTS - 1 )] = 1;
	} else if ( !strcmp( token, "doll" ) ) {
		i = G_StateInt( p ) & ( MAX_CLIENTS - 1 );
		for ( k = 0 ; k < 4 ; k++ ) {
			backDoll[i][k] = G_StateInt( p );
		}
		if ( backDoll[i][0] < 1 || backDoll[i][0] > MAX_CLIENTS ) {
			backDoll[i][0] = 0;
		}
	} else if ( !strcmp( token, "copy" ) ) {
		i = G_StateInt( p ) & ( MAX_CLIENTS - 1 );
		k = G_StateInt( p );
		h = G_StateInt( p );
		G_StateVec( p, at );
		c = CopyMake( i, at, 0, k );
		at[0] = G_StateInt( p );
		if ( c ) {
			c->ent->health = h;
			c->yaw = at[0];
		}
	} else {
		return qfalse;
	}
	return qtrue;
}

// (from ClientSpawn, when somebody comes back)
void G_VoodooBack( gentity_t *ent ) {
	int		n = ent->s.number, *b = backDoll[n];

	if ( backMirror[n] ) {
		ent->client->ps.stats[STAT_HELD] |= HELD_MIRROR;
	}
	backMirror[n] = 0;
	if ( b[0] && ent->client->ps.weapon == WP_DOLL ) {
		Bind( n, b[0] - 1, 1 );
		dolls[n].until = level.time + ( b[1] > DOLL_LASTS ? DOLL_LASTS : b[1] );
		dolls[n].stabs = b[2];
		dolls[n].dealt = b[3];
	}
	b[0] = 0;
}

// for the tests: shipdoll owner victim [stab|swing|throw], shipmirror player, shipcopies
qboolean G_VoodooCommand( const char *cmd ) {
	char	s[32];
	int		a, b, i;
	vec3_t	v;

	if ( !Q_stricmp( cmd, "shipdoll" ) ) {
		trap_Argv( 1, s, sizeof( s ) );
		a = atoi( s ) & ( MAX_CLIENTS - 1 );
		trap_Argv( 2, s, sizeof( s ) );
		b = atoi( s ) & ( MAX_CLIENTS - 1 );
		trap_Argv( 3, s, sizeof( s ) );
		if ( !level.clients[a].ps.stats[STAT_WEAPONS] || !g_entities[b].client ) {
			return qtrue;
		}
		if ( !s[0] ) {
			Bind( a, b, 1 );
			dolls[a].nextBot = level.time + 100000;
			DollEvent( DOLL_BOUND, a, b );
		} else if ( dolls[a].victim && !Q_stricmp( s, "stab" ) ) {
			dolls[a].nextStab = 0;
			Stab( &g_entities[a] );
		} else {
			VectorSet( v, crandom(), crandom(), 0 );
			VectorNormalize( v );
			VectorScale( v, s[1] == 'w' ? DOLL_SWING : DOLL_THROW, v );
			v[2] = 320;
			Swing( a, &g_entities[b], v, s[1] != 'w' );
			if ( s[1] == 'w' ) {
				DollEvent( DOLL_SWUNG, a, b );
			} else if ( dolls[a].victim ) {
				DollGoes( a, DOLL_THROWN );
			}
		}
		G_Printf( "DOLL of %i in hand of %i: stabs %i dealt %i left %i health %i\n", dolls[a].victim - 1, a, dolls[a].stabs, dolls[a].dealt, dolls[a].until - level.time, g_entities[b].health );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipmirror" ) ) {
		trap_Argv( 1, s, sizeof( s ) );
		a = atoi( s ) & ( MAX_CLIENTS - 1 );
		if ( g_entities[a].client && g_entities[a].health > 0 ) {
			Weapon_Mirror_Fire( &g_entities[a], NULL, NULL );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipcopies" ) ) {
		for ( i = 0 ; i < MAX_COPIES ; i++ ) {
			if ( copies[i].ent ) {
				G_Printf( "COPY %i of %i health %i left %i at %i %i %i ent %i\n", i, copies[i].owner, copies[i].ent->health, copies[i].until - level.time, (int)copies[i].ent->r.currentOrigin[0],
					(int)copies[i].ent->r.currentOrigin[1], (int)copies[i].ent->r.currentOrigin[2], copies[i].ent->s.number );
			}
		}
		return qtrue;
	}
	return qfalse;
}
