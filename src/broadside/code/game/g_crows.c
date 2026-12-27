/*
broadside: the crow's nest belongs to the crows. Whoever stays up there gets a warning, and then they come:
they circle, dive at the head, peck, and fly up again. They can be shot, but others come, as long as somebody
is up there. What you see: cgame/cg_crows.c
*/
#include "g_local.h"

#define MAX_CROWS		8
#define CROWS_EACH		4
#define CROW_WARNS		8000	// ms up there
#define CROW_COMES		13000
#define CROW_DAMAGE		7
#define CROW_AGAIN		2500	// after one was shot

typedef struct {
	gentity_t	*ent;
	int			prey, dive, next;	// dive = it comes down since then
	float		turn, high;
	vec3_t		vel;
} crow_t;

static crow_t	crows[MAX_CROWS];
static int		nestTime[MAX_CLIENTS], crowNext;

void G_CrowsClear( void ) {
	memset( crows, 0, sizeof( crows ) );
	memset( nestTime, 0, sizeof( nestTime ) );
	crowNext = 0;
}

static qboolean InNest( gentity_t *e ) {
	vec3_t	v;
	int		ship;

	if ( !e->inuse || !e->client || e->client->pers.connected != CON_CONNECTED || e->health <= 0 || e->client->ps.pm_type != PM_NORMAL
		|| e->client->sess.sessionTeam == TEAM_SPECTATOR ) {
		return qfalse;
	}
	ship = BG_ShipAt( e->client->ps.origin, 0 );
	if ( ship < 0 || bg_ships[ship].state != SHIP_AFLOAT ) {
		return qfalse;
	}
	BG_ToShip( ship, e->client->ps.origin, v );
	return v[2] > SHIP_NEST - 20;
}

static void CrowEvent( const vec3_t at, int what ) {
	G_TempEntity( (float *)at, EV_CROW )->s.generic1 = what;
}

static void Crow_Die( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	crow_t	*c = &crows[self->count];

	if ( c->ent != self ) {
		return;
	}
	CrowEvent( self->r.currentOrigin, CROW_DIES );
	self->takedamage = qfalse;
	self->r.contents = 0;
	trap_UnlinkEntity( self );
	self->think = G_FreeEntity;
	self->nextthink = level.time + 1;
	c->ent = NULL;
	crowNext = level.time + CROW_AGAIN;
}

static void CrowComes( crow_t *c, int slot, gentity_t *prey ) {
	gentity_t	*ent = G_Spawn();
	float		a = random() * 2 * M_PI;

	memset( c, 0, sizeof( *c ) );
	c->ent = ent;
	c->prey = prey->s.number;
	c->turn = a;
	c->high = 90 + random() * 80;
	c->next = level.time + 1500 + rand() % 1500;
	ent->classname = "crow";
	ent->count = slot;
	ent->s.eType = ET_CROW;
	ent->s.pos.trType = ent->s.apos.trType = TR_INTERPOLATE;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	VectorSet( ent->r.mins, -13, -13, -9 );
	VectorSet( ent->r.maxs, 13, 13, 9 );
	ent->r.contents = CONTENTS_CORPSE;
	ent->takedamage = qtrue;
	ent->flags |= FL_NO_KNOCKBACK;
	ent->health = 6;
	ent->die = Crow_Die;
	VectorCopy( prey->client->ps.origin, ent->r.currentOrigin );
	ent->r.currentOrigin[0] += 750 * cos( a );
	ent->r.currentOrigin[1] += 750 * sin( a );
	ent->r.currentOrigin[2] += 260;
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	trap_LinkEntity( ent );
}

static void CrowFlies( crow_t *c, float dt ) {
	gentity_t	*ent = c->ent, *prey = &g_entities[c->prey];
	vec3_t		to, d;
	float		speed = 430, dist, k;

	if ( !InNest( prey ) ) {
		// that's what they wanted. Away
		VectorSet( to, ent->r.currentOrigin[0] + 900 * cos( c->turn ), ent->r.currentOrigin[1] + 900 * sin( c->turn ), ent->r.currentOrigin[2] + 260 );
		if ( !ent->s.time2 ) {
			ent->s.time2 = level.time;
		}
		if ( level.time - ent->s.time2 > 3500 ) {
			G_FreeEntity( ent );
			c->ent = NULL;
			return;
		}
	} else {
		ent->s.time2 = 0;
		VectorCopy( prey->client->ps.origin, to );
		to[2] += prey->client->ps.viewheight;
		if ( c->dive ) {
			speed = 640;
			dist = Distance( to, ent->r.currentOrigin );
			if ( dist < 34 ) {
				CrowEvent( to, CROW_PECKS );
				G_Damage( prey, NULL, NULL, NULL, NULL, CROW_DAMAGE, DAMAGE_NO_KNOCKBACK, MOD_CROWS );
			}
			if ( dist < 34 || level.time - c->dive > 2200 ) {
				c->dive = 0;
				c->next = level.time + 1300 + rand() % 1300;
			}
		} else {
			c->turn += 1.9f * dt * ( c->ent->count & 1 ? 1 : -1 );
			to[0] += 210 * cos( c->turn );
			to[1] += 210 * sin( c->turn );
			to[2] += c->high;
			if ( level.time > c->next ) {
				c->dive = level.time;
				CrowEvent( ent->r.currentOrigin, CROW_CAWS );
			}
		}
	}
	VectorSubtract( to, ent->r.currentOrigin, d );
	VectorNormalize( d );
	k = dt * ( c->dive ? 6 : 3.2f );
	k = k > 1 ? 1 : k;
	VectorScale( d, speed, d );
	VectorSubtract( d, c->vel, d );
	VectorMA( c->vel, k, d, c->vel );
	VectorMA( ent->r.currentOrigin, dt, c->vel, ent->r.currentOrigin );
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	vectoangles( c->vel, d );
	d[PITCH] = AngleNormalize180( d[PITCH] ) * 0.7f;
	VectorCopy( d, ent->s.apos.trBase );
	ent->s.frame = c->dive != 0;
	trap_LinkEntity( ent );
}

void G_CrowsFrame( void ) {
	int			i, k, n, was, ms = level.time - level.previousTime;
	float		dt = ms * 0.001f;
	gentity_t	*e;

	if ( level.intermissiontime ) {
		return;
	}
	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		was = nestTime[i];
		if ( !InNest( e ) ) {
			nestTime[i] = was > ms * 2 ? was - ms * 2 : 0;		// (a quick jump down doesn't help)
			if ( e->inuse && e->client && e->health <= 0 ) {
				nestTime[i] = 0;
			}
			continue;
		}
		nestTime[i] += ms;
		if ( nestTime[i] > CROW_COMES + 4000 ) {
			nestTime[i] = CROW_COMES + 4000;
		}
		if ( was < CROW_WARNS && nestTime[i] >= CROW_WARNS ) {
			trap_SendServerCommand( i, "cp \"The crows want their nest back!\"" );
			CrowEvent( e->client->ps.origin, CROW_CAWS );
		}
		if ( nestTime[i] < CROW_COMES || level.time < crowNext ) {
			continue;
		}
		for ( k = n = 0 ; k < MAX_CROWS ; k++ ) {
			n += crows[k].ent && crows[k].prey == i;
		}
		for ( k = 0 ; k < MAX_CROWS && crows[k].ent ; k++ ) {
		}
		if ( n < CROWS_EACH && k < MAX_CROWS ) {
			CrowComes( &crows[k], k, e );
			crowNext = level.time + 250;
		}
	}
	for ( i = 0 ; i < MAX_CROWS ; i++ ) {
		if ( crows[i].ent ) {
			CrowFlies( &crows[i], dt );
		}
	}
}
