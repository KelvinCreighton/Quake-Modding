/*
broadside: the drowned dead.

Whoever is still on the island when the ship has sailed isn't alone there for long. Skeletons and drowned
sailors come up out of the sea all around, with cutlasses. They are ghosts: nothing hits them (they aren't
in anybody's way, and take no damage), and they walk through rocks and trees. They're faster than you, and
each blow takes half of what you had: after the second one you're dead.

A ghost isn't solid and has no weight. s.origin2 = where it is on the island (its own numbers, so it
goes along with the island smoothly), s.angles2[YAW], s.generic1 = what it looks like, s.frame = GHOST_*
since s.time. What you see: cgame/cg_ghosts.c
*/
#include "g_local.h"

#define MAX_GHOSTS		16
#define FIRST_WAVE		9		// for one player, and for each one more:
#define MORE_EACH		4
#define COME_AFTER		1200	// ms after the anchor is up
#define ONE_EACH		170		// ms from one to the next
#define GHOST_REACH		84
#define GHOST_SPEED		400		// 1.25 times a player
#define SWING_HITS		360		// ms after it starts...
#define SWING_TIME		850		// ...and so long it takes

typedef struct {
	gentity_t	*ent, *prey;
	vec3_t		at;				// on the island
	float		yaw, side, speed;
	qboolean	hit;
} ghost_t;

static ghost_t	ghosts[MAX_GHOSTS];
static int		ghostNext, ghostCount;
static int		ghostWarned[MAX_CLIENTS], ghostHalf[MAX_CLIENTS];	// half = what one blow takes

void G_GhostsClear( void ) {
	memset( ghosts, 0, sizeof( ghosts ) );
	memset( ghostWarned, 0, sizeof( ghostWarned ) );
	memset( ghostHalf, 0, sizeof( ghostHalf ) );
	ghostNext = ghostCount = 0;
}

void G_GhostsGone( void ) {
	int		i;

	for ( i = 0 ; i < MAX_GHOSTS ; i++ ) {
		if ( ghosts[i].ent ) {
			G_FreeEntity( ghosts[i].ent );
		}
	}
	G_GhostsClear();
}

// left behind on the island? (who swims for it is left to the sharks)
qboolean G_Marooned( gentity_t *ent ) {
	return ent->inuse && ent->client && ent->client->pers.connected == CON_CONNECTED && ent->health > 0 && ent->client->sess.sessionTeam != TEAM_SPECTATOR
		&& ent->client->ps.pm_type == PM_NORMAL && BG_OnIsle( ent->client->ps.origin ) && BG_ShipAt( ent->client->ps.origin, 0 ) < 0
		&& ( ent->waterlevel < 2 || ent->s.groundEntityNum == G_ShipHull( 2 )->s.number );
}

static void GhostState( ghost_t *g, int state ) {
	g->ent->s.frame = state;
	g->ent->s.time = level.time;
	g->hit = qfalse;
}

static void GhostEvent( ghost_t *g, int what ) {
	gentity_t	*te;
	vec3_t		at;

	VectorAdd( g->at, bg_ships[2].org, at );
	te = G_TempEntity( at, EV_GHOST );
	te->s.generic1 = what;
	te->s.otherEntityNum = g->ent->s.number;
}

// how high the island is here (island numbers). fallback = nothing there, or inside the rock
static float GhostGround( const vec3_t at, float from, float fallback ) {
	trace_t	tr;
	vec3_t	a, b;

	VectorAdd( at, bg_ships[2].org, a );
	VectorCopy( a, b );
	a[2] = from;
	b[2] = from - 700;
	trap_Trace( &tr, a, NULL, NULL, b, ENTITYNUM_NONE, CONTENTS_SOLID );
	if ( tr.startsolid ) {
		return fallback;
	}
	return tr.fraction < 1 ? tr.endpos[2] : -400;
}

static void GhostComes( ghost_t *g, gentity_t *prey, int num ) {
	vec3_t		p, dir;
	float		a = num * 2.4f + random() * 0.6f;
	int			i;

	// from the prey outwards to where the sea begins
	VectorSubtract( prey->client->ps.origin, bg_ships[2].org, p );
	VectorSet( dir, cos( a ), sin( a ), 0 );
	for ( i = 0 ; i < 36 ; i++ ) {
		VectorMA( p, 55, dir, p );
		if ( i > 3 && GhostGround( p, 500, 0 ) < -30 ) {
			break;
		}
	}
	p[2] = -78;
	memset( g, 0, sizeof( *g ) );
	VectorCopy( p, g->at );
	g->prey = prey;
	g->side = a;
	g->speed = GHOST_SPEED * ( 0.95f + random() * 0.1f );
	g->yaw = atan2( -dir[1], -dir[0] ) * 180 / M_PI;
	g->ent = G_Spawn();
	g->ent->classname = "ghost";
	g->ent->s.eType = ET_GHOST;
	g->ent->s.generic1 = num % GHOST_LOOKS;
	g->ent->r.svFlags = SVF_USE_CURRENT_ORIGIN | SVF_BROADCAST;
	g->ent->r.contents = 0;
	VectorCopy( p, g->ent->s.origin2 );
	g->ent->s.angles2[YAW] = g->yaw;
	GhostState( g, GHOST_RISES );
	GhostEvent( g, 0 );
}

static void GhostRuns( ghost_t *g, float dt ) {
	entityState_t	*s = &g->ent->s;
	gentity_t		*p, *best = NULL;
	vec3_t			to, d, at;
	float			dist, wide, goal, turn, speed, near = 99999;
	int				i, since = level.time - s->time;

	if ( s->frame == GHOST_FADES ) {
		if ( since > GHOST_FADE_TIME ) {
			G_FreeEntity( g->ent );
			g->ent = NULL;
			return;
		}
		g->at[2] -= 25 * dt;
	} else {
		if ( !g->prey || !G_Marooned( g->prey ) ) {
			for ( i = 0, p = g_entities ; i < level.maxclients ; i++, p++ ) {
				if ( G_Marooned( p ) ) {
					VectorSubtract( p->client->ps.origin, bg_ships[2].org, d );
					dist = Distance( d, g->at );
					if ( dist < near ) {
						near = dist;
						best = p;
					}
				}
			}
			g->prey = best;
			if ( !best ) {
				GhostState( g, GHOST_FADES );		// nobody left. Back to the bottom
				GhostEvent( g, 2 );
				return;
			}
		}
		VectorSubtract( g->prey->client->ps.origin, bg_ships[2].org, to );
		VectorSubtract( to, g->at, d );
		dist = VectorLength( d );
		wide = sqrt( d[0] * d[0] + d[1] * d[1] );
		if ( wide > 1 ) {
			turn = AngleSubtract( atan2( d[1], d[0] ) * 180 / M_PI, g->yaw );
			g->yaw = AngleMod( g->yaw + turn * ( dt * 9 > 1 ? 1 : dt * 9 ) );
		}

		// everybody has their own place around the prey
		to[0] += cos( g->side ) * 42;
		to[1] += sin( g->side ) * 42;
		VectorSubtract( to, g->at, d );
		d[2] = 0;
		speed = g->speed;
		if ( s->frame == GHOST_RISES ) {
			speed *= 0.35f;
			if ( since > GHOST_RISE_TIME ) {
				GhostState( g, GHOST_WALKS );
			}
		} else if ( s->frame == GHOST_SWINGS ) {
			speed *= 0.6f;
		}
		turn = VectorNormalize( d );
		speed *= dt;
		VectorMA( g->at, speed > turn ? turn : speed, d, g->at );

		// over the ground, but up through everything to those who climbed somewhere
		goal = GhostGround( g->at, g->at[2] + 60, g->at[2] - 24 ) + 24;
		if ( goal < -12 ) {
			goal = -12;			// up to the hips in the sea
		}
		if ( wide < 170 && to[2] > goal ) {
			goal = to[2];
		}
		turn = goal - g->at[2];
		speed = ( s->frame == GHOST_RISES ? 75 : 330 ) * dt;
		g->at[2] += turn > speed ? speed : turn < -speed ? -speed : turn;

		if ( s->frame == GHOST_WALKS && dist < GHOST_REACH ) {
			GhostState( g, GHOST_SWINGS );
		} else if ( s->frame == GHOST_SWINGS ) {
			if ( !g->hit && since >= SWING_HITS ) {
				g->hit = qtrue;
				GhostEvent( g, 1 );
				if ( dist < GHOST_REACH + 14 ) {
					// (cold steel from the other side: armor doesn't help)
					i = g->prey->s.number;
					if ( !ghostHalf[i] ) {
						ghostHalf[i] = ( g->prey->health + 1 ) / 2;
					}
					G_Damage( g->prey, NULL, NULL, NULL, NULL, ghostHalf[i], DAMAGE_NO_ARMOR | DAMAGE_NO_KNOCKBACK, MOD_MAROONED );
				}
			}
			if ( since > SWING_TIME ) {
				GhostState( g, dist < GHOST_REACH ? GHOST_SWINGS : GHOST_WALKS );
			}
		}
	}
	VectorCopy( g->at, s->origin2 );
	s->angles2[YAW] = g->yaw;
	VectorAdd( g->at, bg_ships[2].org, at );
	G_SetOrigin( g->ent, at );
	trap_LinkEntity( g->ent );
}

// each frame while the island stays behind. age = since the anchor is up
void G_GhostsFrame( int age ) {
	int			i, n = 0, want, prey[MAX_CLIENTS];
	gentity_t	*p;
	float		dt = ( level.time - level.previousTime ) * 0.001f;

	if ( age < COME_AFTER ) {
		return;
	}
	for ( i = 0, p = g_entities ; i < level.maxclients ; i++, p++ ) {
		if ( G_Marooned( p ) ) {
			prey[n++] = i;
			if ( !ghostWarned[i] ) {
				ghostWarned[i] = 1;
				trap_SendServerCommand( i, "cp \"The drowned dead are coming for you!\nNothing can hurt them\"" );
			}
		}
	}
	want = n ? FIRST_WAVE + MORE_EACH * ( n - 1 ) : 0;
	if ( want > MAX_GHOSTS ) {
		want = MAX_GHOSTS;
	}
	for ( i = 0 ; i < MAX_GHOSTS ; i++ ) {
		if ( ghosts[i].ent ) {
			GhostRuns( &ghosts[i], dt );
		} else if ( i < want && level.time >= ghostNext ) {
			GhostComes( &ghosts[i], &g_entities[prey[ghostCount % n]], ghostCount );
			ghostCount++;
			ghostNext = level.time + ONE_EACH;
		}
	}
}
