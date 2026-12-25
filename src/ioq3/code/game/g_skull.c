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

typedef struct {
	gentity_t	*ent;
	int			code[2];			// what each eye repairs, -1 = nothing
	int			next;				// when that's done, or when to look for work again
	float		yaw, pitch;
	vec3_t		last;				// where it was busy
} skull_t;

static skull_t	skulls[MAX_SKULLS];
static int		numSkulls, skullTime;

void G_SkullInit( void ) {
	numSkulls = skullTime = 0;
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
	s->code[0] = s->code[1] = -1;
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

static float G_SkullStep( float from, float to, float most ) {
	float	d = AngleSubtract( to, from );

	if ( d > most ) {
		d = most;
	} else if ( d < -most ) {
		d = -most;
	}
	return AngleMod( from + d );
}

static void G_SkullRun( skull_t *s, float seconds ) {
	gentity_t	*ent = s->ent;
	vec3_t		dir, angles, a, b;
	int			i;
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
		if ( G_BreakToFix( s->last, -1, &s->code[0] ) ) {
			G_BreakCodeMiddle( s->code[0], a );
			G_BreakToFix( a, s->code[0], &s->code[1] );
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
