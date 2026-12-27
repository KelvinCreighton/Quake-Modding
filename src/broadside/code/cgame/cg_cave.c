/*
broadside: Skull Grotto, and its two guns: the siren's conch (rings of sound that come back from the walls) and the
geode gun (crystals grow where it hits). What they do: game/g_pirateguns.c. And how dark it is in there.
*/
#include "cg_ships.h"
#undef trap_R_AddRefEntityToScene

static struct {
	qhandle_t	ring, glow, puff, crystals, shard, geode, spike, bit;
	sfxHandle_t	echo, grow, broken, crack, fall, cave;
} cv;

void CG_CaveRegister( void ) {
	cv.ring = SHADER( "ring" );
	cv.glow = SHADER( "glow" );
	cv.puff = SHADER( "puff" );
	cv.crystals = MODEL( "crystals" );
	cv.shard = MODEL( "crystalshard" );
	cv.geode = MODEL( "geode" );
	cv.spike = MODEL( "stalactite" );
	cv.bit = MODEL( "stonebit" );
	cv.echo = SOUND( "echo" );
	cv.grow = SOUND( "crystalgrow" );
	cv.broken = SOUND( "crystalbreak" );
	cv.crack = SOUND( "stonecrack" );
	cv.fall = SOUND( "stonefall" );
	cv.cave = SOUND( "cave" );
	bg_land = 0;
}

// ------------------------------------------------------------ light

// is this in the cave?
static qboolean InCave( const vec3_t p ) {
	return bg_land == LAND_CAVE && bg_ships[2].state != SHIP_LOST && fabs( p[1] - ISLE_Y - bg_ships[2].org[1] ) < 2400
		&& fabs( p[0] - bg_ships[2].org[0] ) < 2300 && p[2] < 1950;
}

static qboolean InShore( const vec3_t p ) {
	return bg_land == LAND_SHORE && bg_ships[2].state != SHIP_LOST && fabs( p[1] - ISLE_Y - bg_ships[2].org[1] ) < 2300
		&& fabs( p[0] - bg_ships[2].org[0] ) < ISLE_WIDE && p[2] < 1000 && p[2] > -100;
}

static qboolean InTheMire( const vec3_t p ) {
	return bg_land == LAND_MIRE && bg_ships[2].state != SHIP_LOST && fabs( p[1] - ISLE_Y - bg_ships[2].org[1] ) < 2300
		&& fabs( p[0] - bg_ships[2].org[0] ) < ISLE_WIDE && p[2] < 1000 && p[2] > -100;
}

/*
Everything that isn't part of the map gets its light from a net of points in the world. In the cave that must be the
light of the place where it was made (cg_localents.c sends all models through here)
*/
void CG_AddLit( const refEntity_t *re ) {
	refEntity_t	r;

	if ( re->reType == RT_MODEL && ( InCave( re->origin ) || InShore( re->origin ) || InTheMire( re->origin ) ) ) {
		r = *re;
		if ( !( r.renderfx & RF_LIGHTING_ORIGIN ) ) {
			VectorCopy( r.origin, r.lightingOrigin );
			r.renderfx |= RF_LIGHTING_ORIGIN;
		}
		VectorSubtract( r.lightingOrigin, bg_ships[2].org, r.lightingOrigin );
		r.lightingOrigin[1] += bg_land * LAND_APART;
		trap_R_AddRefEntityToScene( &r );
		return;
	}
	trap_R_AddRefEntityToScene( re );
}

// the ships have their own light, from outside. The further they are in there, the darker
void CG_Dimmed( byte *rgba ) {
	float	f = 0;

	if ( bg_land == LAND_CAVE && bg_ships[2].state != SHIP_LOST ) {
		f = ( 3000 - fabs( bg_ships[2].org[1] + ISLE_Y ) ) / 1700;
		f = f < 0 ? 0 : f > 1 ? 1 : f;
	}
	if ( CG_Mire() > 0 ) {
		f = CG_Mire();
		Colour( rgba, 1 - 0.66f * f, 1 - 0.50f * f, 1 - 0.60f * f, 1 );
		return;
	}
	if ( CG_Storm() > 0 ) {
		f = CG_Storm();
		Colour( rgba, 1 - 0.50f * f, 1 - 0.38f * f, 1 - 0.20f * f, 1 );
		return;
	}
	Colour( rgba, 1 - 0.56f * f, 1 - 0.50f * f, 1 - 0.36f * f, 1 );
}

// qtrue = you hear the cave, not the sea
qboolean CG_CaveSound( void ) {
	if ( !InCave( cg.refdef.vieworg ) ) {
		return qfalse;
	}
	trap_S_AddLoopingSound( ENTITYNUM_WORLD, cg.refdef.vieworg, vec3_origin, cv.cave );
	return qtrue;
}

// a fire deep in each eye of the mountain (far away it's smaller: size)
void CG_SkullEyes( const vec3_t at, float size ) {
	int		i;
	vec3_t	p;
	float	f;

	for ( i = 0 ; i < 2 ; i++ ) {
		f = 0.8f + 0.12f * sin( cg.time * 0.011f + i * 2 ) + 0.08f * sin( cg.time * 0.027f + i );
		VectorSet( p, at[0] + ( i ? 960 : -960 ) * size, at[1] + ( ISLE_Y - 2520 ) * size, at[2] + 2740 * size );
		Sprite( cv.glow, p, 420 * size * f, 0, 0.9f * f, 0.32f * f, 0.05f, 1 );
		Sprite( cv.glow, p, 190 * size, 0, f, 0.6f * f, 0.2f * f, 1 );
	}
}

// ------------------------------------------------------------ the conch

static void Ring( const vec3_t at, const vec3_t dir, float r, const byte *c ) {
	vec3_t	right, up, p[4];
	int		i;

	PerpendicularVector( right, dir );
	CrossProduct( dir, right, up );
	for ( i = 0 ; i < 4 ; i++ ) {
		VectorMA( at, i == 0 || i == 3 ? -r : r, right, p[i] );
		VectorMA( p[i], i < 2 ? -r : r, up, p[i] );
	}
	Quad( cv.ring, p[0], p[1], p[2], p[3], 0, 1, c, c );
}

static void EchoColour( int echoes, float f, byte *c ) {
	float	k = echoes / (float)CONCH_ECHOES;

	Colour( c, f * ( 0.75f + 0.25f * k ), f * ( 0.85f - 0.6f * k ), f * ( 0.65f + 0.2f * k ), 1 );
}

static void EchoRing( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			dir, at;
	byte			c[4];
	int				i;
	float			f, age = cg.time - es->pos.trTime, beat = 0.9f + 0.12f * sin( cg.time * 0.045f );

	VectorCopy( es->pos.trDelta, dir );
	VectorNormalize( dir );
	for ( i = 0 ; i < 4 ; i++ ) {
		if ( age * 0.001f * CONCH_SPEED < i * 34 ) {
			break;		// (not behind the wall it comes from)
		}
		VectorMA( cent->lerpOrigin, -34 * i, dir, at );
		f = 1 - i * 0.24f;
		EchoColour( es->generic1, f, c );
		Ring( at, dir, ( es->generic1 || age > 120 ? 50 : 12 + 38 * age / 120 ) * beat * ( 1 - i * 0.09f ), c );
	}
	trap_R_AddLightToScene( cent->lerpOrigin, 150 + 20 * es->generic1, 1, 0.75f - 0.08f * es->generic1, 0.75f );
}

// ------------------------------------------------------------ the crystals

// qtrue = one of those
qboolean CG_CaveMissile( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			angles, v;

	if ( es->weapon == WP_CONCH ) {
		EchoRing( cent );
		return qtrue;
	}
	if ( es->weapon != WP_GEODE ) {
		return qfalse;
	}
	VectorSet( angles, cg.time * 0.7f, es->number * 50, cg.time * 0.4f );
	Model( cv.geode, cent->lerpOrigin, angles, 1.1f );
	Sprite( cv.glow, cent->lerpOrigin, 17 + random() * 4, 0, 0.12f, 0.6f, 0.75f, 1 );
	trap_R_AddLightToScene( cent->lerpOrigin, 150, 0.3f, 0.9f, 1 );
	if ( cg.time - cent->trailTime > 30 ) {
		cent->trailTime = cg.time;
		VectorSet( v, crandom() * 25, crandom() * 25, crandom() * 25 );
		Puff( cv.glow, cent->lerpOrigin, v, 6, 0.25f, 0.8f, 0.95f, 1, 380 );
	}
	return qtrue;
}

void CG_Crystal( centity_t *cent ) {
	refEntity_t	re;
	int			age = cg.time - cent->currentState.time, i;
	float		f, size = age / 190.0f;
	vec3_t		at;

	size = size < 0.05f ? 0.05f : size > 1 ? 1 : size;
	size = size * ( 2 - size ) * ( size < 1 ? 1.1f : 1 ) * 1.12f;
	f = age > GEODE_STAYS - 1600 ? 0.5f + 0.5f * sin( age * 0.03f ) : 0.25f + 0.1f * sin( age * 0.004f );
	memset( &re, 0, sizeof( re ) );
	re.hModel = cv.crystals;
	VectorCopy( cent->lerpOrigin, re.origin );
	AngleVectors( cent->lerpAngles, re.axis[2], NULL, NULL );
	PerpendicularVector( re.axis[0], re.axis[2] );
	CrossProduct( re.axis[2], re.axis[0], re.axis[1] );
	VectorMA( re.origin, 28, re.axis[2], at );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorScale( re.axis[i], size, re.axis[i] );
	}
	re.nonNormalizedAxes = qtrue;
	CG_PutRefEntity( &re );
	Sprite( cv.glow, at, 62, 0, 0.1f * f, 0.65f * f, 0.8f * f, 1 );
	trap_R_AddLightToScene( at, 130 + 150 * f, 0.3f, 0.9f, 1 );
}

// a stone icicle: hangs, trembles, falls
void CG_Icicle( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			at, v;
	float			t;

	if ( es->frame ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, at );
	if ( es->time2 ) {
		t = ( cg.time - es->time2 - SPIKE_HANGS ) * 0.001f;
		if ( t < 0 ) {
			at[0] += crandom() * 2.5f;
			at[1] += crandom() * 2.5f;
		} else {
			at[2] -= 0.5f * SPIKE_GRAVITY * t * t;
			if ( at[2] < cent->lerpOrigin[2] - es->origin2[2] + 40 ) {
				at[2] = cent->lerpOrigin[2] - es->origin2[2] + 40;
			}
		}
		if ( cg.time - cent->trailTime > 35 ) {
			cent->trailTime = cg.time;
			VectorSet( v, crandom() * 25, crandom() * 25, 10 );
			Puff( cv.puff, at, v, 13, 0.45f, 0.43f, 0.48f, 0.45f, 700 );
		}
	}
	Model( cv.spike, at, cent->lerpAngles, 1 );
}

qboolean CG_CaveEvent( centity_t *cent, int event, vec3_t position ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			v, dir, at;
	byte			c[4];
	int				i;

	VectorSet( dir, 0, 0, 1 );
	switch ( event ) {
	case EV_ECHO:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, cv.echo );
		ByteToDir( es->eventParm, dir );
		EchoColour( es->generic1, 1, c );
		VectorMA( position, 2, dir, at );
		for ( i = 0 ; i < 9 ; i++ ) {
			VectorSet( v, dir[0] * 40 + crandom() * 110, dir[1] * 40 + crandom() * 110, dir[2] * 40 + crandom() * 110 );
			Puff( cv.glow, at, v, 9, c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, 1, 330 );
		}
		return qtrue;
	case EV_CRYSTAL:
		if ( es->generic1 == 2 ) {
			trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, cv.crack );
			return qtrue;
		}
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, es->generic1 ? cv.broken : cv.grow );
		if ( es->generic1 ) {
			for ( i = 0 ; i < 18 ; i++ ) {
				Junk( cv.shard, position, dir, 340, 1 + random(), 1500 );
			}
			trap_R_AddLightToScene( position, 340, 0.4f, 0.95f, 1 );
		}
		for ( i = 0 ; i < ( es->generic1 ? 14 : 7 ) ; i++ ) {
			VectorSet( v, crandom() * 190, crandom() * 190, 20 + random() * 170 );
			Puff( cv.glow, position, v, es->generic1 ? 17 : 9, 0.25f, 0.8f, 0.95f, 1, 420 );
		}
		return qtrue;
	case EV_BREAK:
		if ( es->generic1 != BREAK_SPIKE ) {
			return qfalse;
		}
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, cv.fall );
		for ( i = 0 ; i < 16 ; i++ ) {
			Junk( cv.bit, position, dir, 290, 0.6f + 1.5f * random(), 2600 );
		}
		for ( i = 0 ; i < 12 ; i++ ) {
			VectorSet( v, crandom() * 170, crandom() * 170, 20 + random() * 60 );
			Puff( cv.puff, position, v, 34, 0.45f, 0.43f, 0.48f, 0.6f, 1100 );
		}
		return qtrue;
	}
	return qfalse;
}
