// minimods: the skull lights next to the crusher. They look around, and repair what
// the lightning gun broke with lasers from their eyes (which pieces: g_break.c). Nothing
// can damage them: they aren't a part of the map, and not solid.
// They turn and shine here; cg_skull.c draws them.

#include "g_local.h"

#define MAX_SKULLS		4
#define SKULL_FIX		200			// ms for a piece, with each eye
#define SKULL_TURN		130			// degrees per second, to where it's needed
#define SKULL_LOOK		24			// when there's nothing to do
#define SKULL_AIM		7			// degrees: close enough to shoot
#define SKULL_HEAL		5			// health for a player in a laser...
#define SKULL_HEAL_TIME	100			// ...every this many ms, up to the usual 100
#define SKULL_WIDE		100			// how far from the player still counts

typedef struct {
	gentity_t	*ent;
	int			code[2];			// what each eye repairs, -1 = nothing
	int			pad;				// the jump pad it repairs, -1 = something else
	int			next;				// when that's done, or when to look for work again
	float		yaw, pitch;
	vec3_t		last;				// where it was busy
} skull_t;

static skull_t	skulls[MAX_SKULLS];
static int		numSkulls, skullTime;
static int		healTime[MAX_CLIENTS], healSound[MAX_CLIENTS];

void G_SkullInit( void ) {
	numSkulls = skullTime = 0;
	memset( healTime, 0, sizeof( healTime ) );
	memset( healSound, 0, sizeof( healSound ) );
}

int G_SkullCount( void ) {
	return numSkulls;
}

/*QUAKED misc_repairskull
A skull light that repairs the map
*/
void SP_misc_repairskull( gentity_t *ent ) {
	skull_t	*s;

	if ( numSkulls == MAX_SKULLS ) {
		G_FreeEntity( ent );
		return;
	}
	s = &skulls[numSkulls++];
	s->ent = ent;
	s->code[0] = s->code[1] = s->pad = -1;
	s->next = 0;
	s->yaw = ent->s.angles[YAW];
	s->pitch = 0;
	VectorCopy( ent->s.origin, s->last );
	ent->s.eType = ET_SKULL;
	ent->r.svFlags |= SVF_BROADCAST;
	ent->noise_index = G_SoundIndex( "sound/break/laser.wav" );
	G_SetOrigin( ent, ent->s.origin );
	ent->s.apos.trType = TR_INTERPOLATE;
	VectorCopy( ent->s.angles, ent->s.apos.trBase );
	trap_LinkEntity( ent );
}

// is one of them repairing this piece?
qboolean G_SkullFixing( int code ) {
	int		i;

	for ( i = 0 ; i < numSkulls ; i++ ) {
		if ( skulls[i].code[0] == code || skulls[i].code[1] == code ) {
			return qtrue;
		}
	}
	return qfalse;
}

static float G_SkullStep( float from, float to, float most ) {
	float	d = AngleSubtract( to, from );

	if ( d > most ) {
		d = most;
	} else if ( d < -most ) {
		d = -most;
	}
	return AngleMod( from + d );
}

// where another skull is busy, NULL if none is
static const float *G_SkullOther( const skull_t *s ) {
	static vec3_t	spot;
	int				i, k;

	for ( i = 0 ; i < numSkulls ; i++ ) {
		for ( k = 0 ; k < 2 && s != &skulls[i] ; k++ ) {
			if ( skulls[i].code[k] >= 0 ) {
				VectorCopy( skulls[i].last, spot );
				G_BreakCodeMiddle( skulls[i].code[k], spot );
				return spot;
			}
		}
	}
	return NULL;
}

// does the line go through this player?
static qboolean G_SkullTouches( const vec3_t from, const vec3_t to, const gentity_t *ent ) {
	float	first = 0, last = 1, d, a, b, lo, hi;
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		lo = ent->r.currentOrigin[i] + ent->r.mins[i] - SKULL_WIDE;
		hi = ent->r.currentOrigin[i] + ent->r.maxs[i] + SKULL_WIDE;
		d = to[i] - from[i];
		if ( fabs( d ) < 0.01f ) {
			if ( from[i] < lo || from[i] > hi ) {
				return qfalse;
			}
			continue;
		}
		a = ( lo - from[i] ) / d;
		b = ( hi - from[i] ) / d;
		if ( a > b ) {
			d = a;
			a = b;
			b = d;
		}
		if ( a > first ) {
			first = a;
		}
		if ( b < last ) {
			last = b;
		}
	}
	return first <= last;
}

// the lasers heal the players they pass over
static void G_SkullHeal( const gentity_t *skull ) {
	int			i, max;
	gentity_t	*ent;

	for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
		if ( !ent->inuse || !ent->client || ent->client->pers.connected != CON_CONNECTED
			|| ent->client->sess.sessionTeam == TEAM_SPECTATOR || ent->health <= 0
			|| ent->client->ps.pm_type != PM_NORMAL ) {
			continue;
		}
		max = ent->client->ps.stats[STAT_MAX_HEALTH];
		if ( ent->health >= max || ( level.time >= healTime[i] - SKULL_HEAL_TIME && level.time < healTime[i] ) ) {
			continue;
		}
		if ( !G_SkullTouches( skull->r.currentOrigin, skull->s.origin2, ent )
			&& !G_SkullTouches( skull->r.currentOrigin, skull->s.angles2, ent ) ) {
			continue;
		}
		healTime[i] = level.time + SKULL_HEAL_TIME;
		ent->health += SKULL_HEAL;
		if ( ent->health > max ) {
			ent->health = max;
		}
		ent->client->ps.stats[STAT_HEALTH] = ent->health;
		if ( level.time >= healSound[i] || healSound[i] > level.time + 1000 ) {
			healSound[i] = level.time + 1000;
			G_AddEvent( ent, EV_POWERUP_REGEN, 0 );
		}
	}
}

static void G_SkullRun( skull_t *s, float seconds ) {
	const float	*other;
	gentity_t	*ent = s->ent;
	vec3_t		dir, angles, a, b;
	int			i, otherPad;
	qboolean	busy;

	// still something to do there?
	for ( i = 0 ; i < 2 ; i++ ) {
		if ( s->code[i] >= 0 && !G_BreakCanFix( s->code[i] ) ) {
			s->code[i] = -1;
		}
	}
	if ( ent->s.generic1 && level.time >= s->next ) {
		for ( i = 0 ; i < 2 ; i++ ) {
			if ( s->code[i] >= 0 ) {
				G_BreakCodeMiddle( s->code[i], s->last );
				G_BreakFix( s->code[i] );
				s->code[i] = -1;
			}
		}
	}
	if ( s->code[0] < 0 && s->code[1] < 0 && ( ent->s.generic1 || level.time >= s->next ) ) {
		other = G_SkullOther( s );
		s->pad = -1;
		for ( i = 0, otherPad = -1 ; i < numSkulls ; i++ ) {
			if ( skulls[i].pad >= 0 ) {
				otherPad = skulls[i].pad;
			}
		}
		s->pad = G_BreakToFixPads( s->last, otherPad, s->code );
		if ( s->pad < 0 && G_BreakToFix( s->last, -1, other, &s->code[0] ) ) {
			G_BreakCodeMiddle( s->code[0], a );
			G_BreakToFix( a, s->code[0], other, &s->code[1] );
		}
		s->next = level.time + ( s->code[0] >= 0 ? SKULL_FIX : 500 );
	}
	busy = s->code[0] >= 0 || s->code[1] >= 0;

	if ( !busy ) {
		ent->s.generic1 = 0;
		s->yaw = AngleMod( s->yaw + SKULL_LOOK * seconds );
		s->pitch = G_SkullStep( s->pitch, 18 + 14 * sin( level.time * 0.0007f ), SKULL_LOOK * seconds );
	} else {
		G_BreakCodeMiddle( s->code[0] >= 0 ? s->code[0] : s->code[1], a );
		G_BreakCodeMiddle( s->code[1] >= 0 ? s->code[1] : s->code[0], b );
		VectorAdd( a, b, dir );
		VectorScale( dir, 0.5f, dir );
		VectorSubtract( dir, ent->r.currentOrigin, dir );
		vectoangles( dir, angles );
		s->yaw = G_SkullStep( s->yaw, angles[YAW], SKULL_TURN * seconds );
		s->pitch = G_SkullStep( s->pitch, angles[PITCH], SKULL_TURN * seconds );
		if ( fabs( AngleSubtract( s->yaw, angles[YAW] ) ) < SKULL_AIM
			&& fabs( AngleSubtract( s->pitch, angles[PITCH] ) ) < SKULL_AIM ) {
			if ( !ent->s.generic1 ) {
				ent->s.generic1 = 1;
				s->next = level.time + SKULL_FIX;
			}
			// each eye takes what's on its own side
			AngleVectors( tv( 0, s->yaw, 0 ), NULL, angles, NULL );
			VectorSubtract( a, b, dir );
			if ( DotProduct( dir, angles ) > 0 ) {
				VectorCopy( b, ent->s.origin2 );
				VectorCopy( a, ent->s.angles2 );
			} else {
				VectorCopy( a, ent->s.origin2 );
				VectorCopy( b, ent->s.angles2 );
			}
		} else {
			ent->s.generic1 = 0;
			s->next = level.time + SKULL_FIX;
		}
	}
	if ( ent->s.generic1 ) {
		G_SkullHeal( ent );
	}
	ent->s.loopSound = ent->s.generic1 ? ent->noise_index : 0;
	VectorSet( ent->s.apos.trBase, s->pitch, s->yaw, 0 );
	VectorCopy( ent->s.apos.trBase, ent->r.currentAngles );
}

void G_SkullFrame( void ) {
	int		i;
	float	seconds = ( level.time - skullTime ) * 0.001f;

	if ( seconds < 0 || seconds > 0.2f ) {
		seconds = 0.05f;
	}
	skullTime = level.time;
	for ( i = 0 ; i < numSkulls ; i++ ) {
		G_SkullRun( &skulls[i], seconds );
	}
}
