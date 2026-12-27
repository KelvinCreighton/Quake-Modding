/*
broadside: Wreckers' Shore: the storm over it, the big waves, the lighthouse, and its two guns (the plank gun and the
kraken whip). What they do: game/g_shore.c
*/
#include "cg_ships.h"

static struct {
	qhandle_t	storm, wave, plank, splinter, bit, box[3];
	qhandle_t	rain, beam, puff, glow, splash;
	sfxHandle_t	loop, thunder, crackle, roar, stick, nail, crash, slap, grab;
} sv;

static float	storm;				// how much of it there is, 0 - 1
static int		flashAt, nextFlash;
static struct {
	vec3_t	from, to;
	int		start, seed;
} strike;
static int		stormLeft, rainTold, sheltered, wavesHeard;
static vec3_t	tips[2] = { SHORE_TOWER_TIP, SHORE_BOW_TIP };

void CG_ShoreRegister( void ) {
	sv.storm = MODEL( "storm" );
	sv.wave = MODEL( "wave" );
	sv.plank = MODEL( "bigplank" );
	sv.splinter = MODEL( "splinter" );
	sv.bit = MODEL( "plank" );
	sv.box[BREAK_BARREL] = MODEL( "barrel" );
	sv.box[BREAK_CRATE] = MODEL( "crate" );
	sv.box[BREAK_RED] = MODEL( "redbarrel" );
	sv.rain = SHADER( "rain" );
	sv.beam = SHADER( "beam_of_light" );
	sv.puff = SHADER( "puff" );
	sv.glow = SHADER( "glow" );
	sv.splash = SHADER( "splash" );
	sv.loop = SOUND( "storm" );
	sv.thunder = SOUND( "thunder" );
	sv.crackle = SOUND( "crackle" );
	sv.roar = SOUND( "bigwave" );
	sv.stick = SOUND( "nailed" );
	sv.nail = SOUND( "stab" );
	sv.crash = SOUND( "smash" );
	sv.slap = SOUND( "whip" );
	sv.grab = SOUND( "whipgrab" );
	storm = 0;
	flashAt = nextFlash = strike.start = stormLeft = 0;
	bg_stormEnd = 0;
}

void CG_ShoreGunRegister( weaponInfo_t *w, int weaponNum ) {
	if ( weaponNum == WP_PLANK ) {
		w->flashSound[0] = SOUND( "plankgun" );
	} else if ( weaponNum == WP_WHIP ) {
		w->flashSound[0] = SOUND( "whip" );
	}
}

// ------------------------------------------------------------ the storm

float CG_Storm( void ) {
	return storm;
}

// qtrue = you hear that, not the open sea
qboolean CG_StormSound( void ) {
	if ( storm < 0.35f ) {
		return qfalse;
	}
	trap_S_AddLoopingSound( ENTITYNUM_WORLD, cg.refdef.vieworg, vec3_origin, sv.loop );
	return qtrue;
}

static void OnShore( const vec3_t p, vec3_t out ) {
	VectorAdd( p, bg_ships[2].org, out );
	out[1] += ISLE_Y;
}

// a number between 0 and 1, always the same one for the same i
static float Fixed( int i ) {
	int		seed = i * 7919 + 13;

	Q_rand( &seed );
	return Q_random( &seed );
}

static float Wrap( float v, float most ) {
	v = v / most;
	v -= (int)v;
	return ( v < 0 ? v + 1 : v ) * most;
}

static void Dome( float flash ) {
	refEntity_t	re;
	int			i;

	memset( &re, 0, sizeof( re ) );
	re.hModel = sv.storm;
	re.renderfx = RF_NOSHADOW;
	VectorSet( re.origin, cg.refdef.vieworg[0], cg.refdef.vieworg[1], 0 );
	VectorCopy( re.origin, re.oldorigin );
	AxisClear( re.axis );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorScale( re.axis[i], 10, re.axis[i] );
	}
	re.nonNormalizedAxes = qtrue;
	Colour( re.shaderRGBA, 0.62f + 0.38f * flash, 0.64f + 0.36f * flash, 0.68f + 0.32f * flash, storm );
	trap_R_AddRefEntityToScene( &re );
}

static void Rain( void ) {
	int		i;
	vec3_t	at, up;
	float	*eye = cg.refdef.vieworg;
	byte	c[4], none[4];
	trace_t	tr;

	if ( cg.time - rainTold > 150 || cg.time < rainTold ) {
		rainTold = cg.time;
		VectorCopy( eye, up );
		up[2] += 1100;
		CG_Trace( &tr, eye, NULL, NULL, up, cg.snap->ps.clientNum, CONTENTS_SOLID );
		sheltered = tr.fraction < 1 && !( tr.surfaceFlags & SURF_SKY );
	}
	if ( sheltered ) {
		return;
	}
	Colour( c, 0.20f * storm, 0.23f * storm, 0.27f * storm, 1 );
	Colour( none, 0.05f * storm, 0.06f * storm, 0.07f * storm, 1 );
	for ( i = 0 ; i < 90 ; i++ ) {
		at[0] = eye[0] - 330 + Wrap( Fixed( i ) * 660 - eye[0], 660 );
		at[1] = eye[1] - 330 + Wrap( Fixed( i + 300 ) * 660 - eye[1] - cg.time * 0.16f, 660 );
		at[2] = eye[2] - 210 + Wrap( Fixed( i + 600 ) * 480 - eye[2] - cg.time * ( 1.15f + 0.3f * Fixed( i + 900 ) ), 480 );
		if ( at[2] < 0 ) {
			continue;
		}
		VectorSet( up, at[0], at[1] + 6, at[2] + 42 );
		Line( sv.rain, at, up, 0.7f, 0, 1, c, none );
	}
}

static void Fog( void ) {
	int		i;
	vec3_t	v, at;
	float	a, d;

	for ( i = 0 ; i < 18 ; i++ ) {
		VectorSet( v, -900 + 1800 * Fixed( i + 40 ) + 90 * sin( cg.time * 0.00013f + i ), -1800 + 3600 * ( i + 0.5f ) / 18 + 120 * sin( cg.time * 0.0001f + i * 2 ), 70 + 60 * Fixed( i + 80 ) );
		OnShore( v, at );
		d = Distance( at, cg.refdef.vieworg );
		a = ( d - 260 ) / 500;			// (never right in your face)
		a = a < 0 ? 0 : a > 1 ? 1 : a;
		if ( a > 0 ) {
			Sprite( sv.puff, at, 260 + 90 * Fixed( i ), i * 40 + cg.time * 0.003f, 0.58f, 0.63f, 0.70f, 0.20f * a * storm );
		}
	}
}

static void Lighthouse( void ) {
	vec3_t	v, at, dir, end;
	int		i, k;
	float	a = DEG2RAD( cg.time * 0.033f ), f;
	byte	c[4], none[4];

	VectorCopy( tips[0], v );
	v[2] = SHORE_LAMP;
	OnShore( v, at );
	for ( i = 0 ; i < 2 ; i++, a += M_PI ) {
		VectorSet( dir, cos( a ), sin( a ), -0.055f );
		VectorMA( at, 2300, dir, end );
		for ( k = 0 ; k < 3 ; k++ ) {
			f = storm * ( 0.10f + 0.05f * k );
			Colour( c, f, f * 0.88f, f * 0.55f, 1 );
			Colour( none, 0, 0, 0, 1 );
			Line( sv.beam, at, end, 95 - 32 * k, 0, 1, c, none );
		}
		// it looks at you
		VectorSubtract( cg.refdef.vieworg, at, end );
		end[2] = 0;
		VectorNormalize( end );
		f = DotProduct( end, dir );
		if ( f > 0.95f ) {
			f = ( f - 0.95f ) * 20;
			Sprite( sv.glow, at, 90 + 330 * f, 0, 0.9f * f, 0.75f * f, 0.45f * f, 1 );
		}
	}
	Sprite( sv.glow, at, 120, 0, 0.9f, 0.72f, 0.35f, 1 );
}

static void Wave( void ) {
	refEntity_t	re;
	int			i, n;
	float		y, x;
	vec3_t		v, at, vel;

	// you hear it before it's there
	if ( bg_stormEnd ) {
		n = ( bg_stormEnd - cg.time - WAVE_EVERY + WAVE_EVERY - 1300 ) / WAVE_EVERY;
		if ( n < wavesHeard && bg_stormEnd - cg.time > 5000 ) {
			VectorSet( v, 0, 900, 60 );
			OnShore( v, at );
			trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, sv.roar );
			trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, sv.roar );
		}
		wavesHeard = n;
	} else {
		wavesHeard = 0;
	}
	if ( !BG_WaveAt( cg.time, &y ) ) {
		return;
	}
	VectorSet( v, 0, y, 0 );
	OnShore( v, at );
	memset( &re, 0, sizeof( re ) );
	re.hModel = sv.wave;
	re.renderfx = RF_NOSHADOW | RF_MINLIGHT;
	VectorCopy( at, re.origin );
	VectorCopy( at, re.oldorigin );
	AxisClear( re.axis );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorScale( re.axis[i], 10, re.axis[i] );
	}
	re.nonNormalizedAxes = qtrue;
	Colour( re.shaderRGBA, 1, 1, 1, 1 );
	trap_R_AddRefEntityToScene( &re );
	if ( rand() % 2 ) {
		for ( i = 0 ; i < 3 ; i++ ) {
			// spray, mostly near you
			x = i ? cg.refdef.vieworg[0] - bg_ships[2].org[0] + crandom() * 420 : crandom() * 1050;
			if ( fabs( x ) > 1080 ) {
				continue;
			}
			VectorSet( v, x, y - 20 + crandom() * 30, WAVE_HIGH - 12 );
			OnShore( v, at );
			VectorSet( vel, crandom() * 50, -WAVE_SPEED * 0.75f + crandom() * 90, 60 + random() * 130 );
			Puff( sv.splash, at, vel, 26 + rand() % 26, 0.86f, 0.92f, 0.96f, 0.65f, 700 + rand() % 400 );
		}
	}
}

static void Lightning( float *flash ) {
	int		left, was = stormLeft, i, tip;
	vec3_t	at, v;
	float	f;

	left = bg_stormEnd ? bg_stormEnd - cg.time : 0;
	stormLeft = left;
	if ( left > 0 ) {
		tip = ( left / BOLT_EVERY ) & 1;
		i = left % BOLT_EVERY;
		if ( was > left && was - left < 1000 && was / BOLT_EVERY != left / BOLT_EVERY ) {
			OnShore( tips[( was / BOLT_EVERY ) & 1], strike.to );
			VectorSet( v, crandom() * 500, crandom() * 500, 1500 );
			VectorAdd( strike.to, v, strike.from );
			strike.start = flashAt = cg.time;
			strike.seed = rand() & 0x7fff;
			trap_S_StartSound( strike.to, ENTITYNUM_WORLD, CHAN_AUTO, sv.thunder );
			trap_S_StartLocalSound( sv.thunder, CHAN_LOCAL_SOUND );
			for ( i = 0 ; i < 14 ; i++ ) {
				VectorSet( v, crandom() * 260, crandom() * 260, crandom() * 200 );
				Puff( sv.glow, strike.to, v, 16 + rand() % 14, 0.6f, 0.8f, 1, 1, 400 + rand() % 500 );
			}
		} else if ( i < BOLT_CRACKLES && left > BOLT_EVERY ) {
			// it crackles up there: go away
			f = 1 - i / (float)BOLT_CRACKLES;
			OnShore( tips[tip], at );
			if ( was % BOLT_EVERY >= BOLT_CRACKLES ) {
				trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, sv.crackle );
				trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, sv.crackle );
			}
			Sprite( sv.glow, at, 30 + 90 * f + random() * 30, rand() % 360, 0.35f * f, 0.6f * f, f, 1 );
			trap_R_AddLightToScene( at, 200 + 300 * f * random(), 0.4f, 0.65f, 1 );
			for ( i = 0 ; i < 3 ; i++ ) {
				if ( random() < 0.25f + 0.6f * f ) {
					VectorSet( v, at[0] + crandom() * 170, at[1] + crandom() * 170, at[2] - random() * 270 );
					CG_BigBolt( at, v, 1.6f, 0.4f + 0.6f * f, rand() & 0x7fff );
				}
			}
		}
	}
	// and further away, now and then
	if ( cg.time > nextFlash || nextFlash > cg.time + 20000 ) {
		if ( nextFlash ) {
			flashAt = cg.time;
			VectorSet( v, cg.refdef.vieworg[0] + crandom() * 1500, cg.refdef.vieworg[1] + 1500, 900 );
			trap_S_StartSound( v, ENTITYNUM_WORLD, CHAN_AUTO, sv.thunder );
		}
		nextFlash = cg.time + 6000 + rand() % 9000;
	}
	i = cg.time - flashAt;
	*flash = i < 0 || i > 420 ? 0 : ( 1 - i / 420.0f ) * ( ( i / 60 ) % 3 == 1 ? 0.35f : 1 );
	i = cg.time - strike.start;
	if ( strike.start && i >= 0 && i < 450 ) {
		f = 1 - i / 450.0f;
		CG_BigBolt( strike.from, strike.to, 13, f, strike.seed + i / 70 * 977 );
		CG_BigBolt( strike.from, strike.to, 7, f, strike.seed + 5 + i / 50 * 131 );
		Sprite( sv.glow, strike.to, 330 * f + 40, 0, 0.6f * f, 0.8f * f, f, 1 );
		trap_R_AddLightToScene( strike.to, 1100 * f, 0.6f, 0.75f, 1 );
	}
}

// each picture (from CG_AddShips)
void CG_AddShore( void ) {
	float	flash = 0;

	storm = 0;
	if ( bg_land != LAND_SHORE || bg_ships[2].state == SHIP_LOST ) {
		stormLeft = 0;
		return;
	}
	storm = ( 6400 - fabs( bg_ships[2].org[1] + ISLE_Y ) ) / 3200;
	storm = storm < 0 ? 0 : storm > 1 ? 1 : storm;
	if ( storm <= 0 ) {
		return;
	}
	Lightning( &flash );
	Dome( flash );
	Rain();
	Fog();
	Lighthouse();
	Wave();
}

// ------------------------------------------------------------ planks

// scale: along, across, thick
static void BigPlank( const vec3_t at, vec3_t axis[3], float along, float across, float thick ) {
	refEntity_t	re;

	memset( &re, 0, sizeof( re ) );
	re.hModel = sv.plank;
	re.renderfx = RF_NOSHADOW;
	VectorCopy( at, re.origin );
	VectorCopy( at, re.oldorigin );
	VectorScale( axis[0], along, re.axis[0] );
	VectorScale( axis[1], across, re.axis[1] );
	VectorScale( axis[2], thick, re.axis[2] );
	re.nonNormalizedAxes = qtrue;
	Colour( re.shaderRGBA, 1, 1, 1, 1 );
	trap_R_AddRefEntityToScene( &re );
}

// one that sticks in something, or in somebody
void CG_Plank( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			axis[3], at;
	int				age = cg.time - es->time, left = es->time2 - cg.time, k;
	float			*half = es->origin2, shake;

	VectorCopy( cent->lerpOrigin, at );
	if ( es->frame ) {
		if ( es->otherEntityNum == cg.snap->ps.clientNum ) {
			VectorCopy( cg.predictedPlayerState.origin, at );
			at[2] -= 6;
		} else if ( es->otherEntityNum < MAX_CLIENTS ) {
			VectorCopy( cg_entities[es->otherEntityNum].lerpOrigin, at );
			at[2] += 8;
		}
		AnglesToAxis( cent->lerpAngles, axis );
		VectorMA( at, 6, axis[0], at );
		BigPlank( at, axis, 0.75f, 0.35f, 0.8f );
		return;
	}
	// it quivers when it's new, and before it breaks
	shake = age < 350 ? 1 - age / 350.0f : left < 2500 ? 0.35f : 0;
	at[2] += shake * 2.2f * sin( cg.time * 0.09f );
	AxisClear( axis );
	if ( half[2] > 10 ) {
		// upright
		k = half[0] < half[1];
		VectorSet( axis[0], 0, 0, 1 );
		VectorSet( axis[1], k ? 0 : 1, k ? 1 : 0, 0 );
		VectorSet( axis[2], k ? 1 : 0, k ? 0 : 1, 0 );
		BigPlank( at, axis, half[2] / 46, half[k] / 15, 1.15f );
	} else {
		if ( half[1] > half[0] ) {
			VectorSet( axis[0], 0, 1, 0 );
			VectorSet( axis[1], -1, 0, 0 );
		}
		BigPlank( at, axis, half[half[1] > half[0] ? 1 : 0] / 46, 16 / 15.0f, 1.15f );
	}
}

// ------------------------------------------------------------ the whip

static void Held( int kind, const vec3_t at, const vec3_t angles, float scale ) {
	vec3_t	axis[3], low;

	if ( kind == WHIP_PLANK ) {
		AnglesToAxis( angles, axis );
		BigPlank( at, axis, scale * 0.8f, scale, scale );
	} else if ( kind >= 0 && kind <= BREAK_RED ) {
		VectorCopy( at, low );
		low[2] -= 18 * scale;
		Model( sv.box[kind], low, angles, scale );
	}
}

#define ARM_POINTS		11

// (after everything else has its place) the arm of everybody who swings one, and what it holds
static void Whips( void ) {
	int			i, k, age, held;
	centity_t	*cent;
	vec3_t		at[ARM_POINTS], hand, f, r, u, angles, light;
	float		t, a, len, swing;
	qboolean	me, alive;

	for ( i = 0 ; i < MAX_CLIENTS ; i++ ) {
		me = i == cg.snap->ps.clientNum;
		cent = me ? &cg.predictedPlayerEntity : &cg_entities[i];
		if ( !me && !cent->currentValid ) {
			continue;
		}
		alive = me ? cg.snap->ps.stats[STAT_HEALTH] > 0 && cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR : !( cent->currentState.eFlags & EF_DEAD ) && cent->currentState.eType == ET_PLAYER;
		if ( !alive || cent->currentState.weapon != WP_WHIP ) {
			continue;
		}
		held = ( me ? cg.snap->ps.generic1 : cent->currentState.generic1 ) - 1;
		age = cg.time - cent->muzzleFlashTime;
		CG_ShipHand( i, hand );
		if ( me && !cg.renderingThirdPerson ) {
			VectorCopy( cg.refdef.viewaxis[0], f );
			VectorNegate( cg.refdef.viewaxis[1], r );
			VectorCopy( cg.refdef.viewaxis[2], u );
			VectorCopy( cg.predictedPlayerState.viewangles, angles );
		} else {
			VectorCopy( cent->lerpAngles, angles );
			AngleVectors( angles, f, r, u );
		}
		VectorCopy( hand, light );
		if ( age >= 0 && age < WHIP_SWINGS ) {
			// from the right to the left, the tip last
			swing = age / (float)WHIP_SWINGS;
			for ( k = 0 ; k < ARM_POINTS ; k++ ) {
				t = k / (float)( ARM_POINTS - 1 );
				a = swing * 1.45f - t * 0.45f;
				a = a < 0 ? 0 : a > 1 ? 1 : a;
				a = DEG2RAD( 78 - 156 * a * a * ( 3 - 2 * a ) );
				len = ( WHIP_REACH - 14 ) * t * ( 0.35f + 0.65f * sin( swing * M_PI ) );
				VectorMA( hand, len * cos( a ), f, at[k] );
				VectorMA( at[k], len * sin( a ), r, at[k] );
				VectorMA( at[k], 16 * sin( t * M_PI ) * sin( swing * M_PI ) - 7 * t, u, at[k] );
			}
			CG_KrakenArm( at, ARM_POINTS, me && !cg.renderingThirdPerson ? 0.24f : 0.55f, light );
		} else if ( held >= 0 && held <= WHIP_PLANK ) {
			// it holds something up, ready to throw
			for ( k = 0 ; k < ARM_POINTS ; k++ ) {
				t = k / (float)( ARM_POINTS - 1 );
				VectorMA( hand, ( me && !cg.renderingThirdPerson ? 62 : 40 ) * t, f, at[k] );
				VectorMA( at[k], 26 * sin( t * M_PI * 0.8f ) + 3 * sin( cg.time * 0.004f + t * 4 ), r, at[k] );
				VectorMA( at[k], ( me && !cg.renderingThirdPerson ? 6 : 52 ) * t * t + 2 * sin( cg.time * 0.003f + t * 3 ), u, at[k] );
			}
			CG_KrakenArm( at, ARM_POINTS, me && !cg.renderingThirdPerson ? 0.18f : 0.42f, light );
			angles[PITCH] = 8 * sin( cg.time * 0.003f );
			angles[YAW] += 40;
			angles[ROLL] = 10 * sin( cg.time * 0.0023f );
			VectorMA( at[ARM_POINTS - 1], 4, u, at[ARM_POINTS - 1] );
			Held( held, at[ARM_POINTS - 1], angles, me && !cg.renderingThirdPerson ? 0.55f : 0.9f );
		}
	}
}

// ------------------------------------------------------------

// qtrue = one of these
qboolean CG_ShoreMissile( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			v, angles, axis[3];

	if ( es->weapon == WP_PLANK ) {
		BG_EvaluateTrajectoryDelta( &es->pos, cg.time, v );
		vectoangles( v, angles );
		angles[ROLL] = ( cg.time - es->pos.trTime ) * 0.5f;
		AnglesToAxis( angles, axis );
		BigPlank( cent->lerpOrigin, axis, 0.7f, 0.6f, 0.9f );
		return qtrue;
	}
	if ( es->weapon == WP_WHIP ) {
		VectorSet( angles, cg.time * 0.6f, es->number * 40, cg.time * 0.35f );
		Held( es->generic1 - 1, cent->lerpOrigin, angles, 1 );
		if ( cg.time - cent->trailTime > 45 ) {
			cent->trailTime = cg.time;
			VectorSet( v, crandom() * 20, crandom() * 20, crandom() * 20 );
			Puff( sv.splash, cent->lerpOrigin, v, 7, 0.24f, 0.10f, 0.38f, 0.7f, 420 );
		}
		return qtrue;
	}
	return qfalse;
}

qboolean CG_ShoreEvent( centity_t *cent, int event, vec3_t position ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			dir, v;
	int				i;

	VectorSet( dir, 0, 0, 1 );
	switch ( event ) {
	case EV_PLANK:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, es->generic1 == PLANK_BREAKS ? sv.crash : es->generic1 == PLANK_NAILS_IT || es->generic1 == PLANK_PIN ? sv.nail : sv.stick );
		if ( es->generic1 == PLANK_PIN ) {
			Junk( sv.splinter, position, dir, 60, 0.6f, 900 );
			return qtrue;
		}
		for ( i = 0 ; i < ( es->generic1 == PLANK_BREAKS ? 12 : 5 ) ; i++ ) {
			Junk( i % 4 ? sv.splinter : sv.bit, position, dir, es->generic1 == PLANK_BREAKS ? 210 : 130, 1, 1800 );
		}
		VectorSet( v, 0, 0, 14 );
		Puff( sv.puff, position, v, 16, 0.62f, 0.52f, 0.40f, 0.5f, 600 );
		return qtrue;
	case EV_WHIP:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, es->generic1 ? sv.grab : sv.slap );
		for ( i = 0 ; i < 9 ; i++ ) {
			VectorSet( v, crandom() * 130, crandom() * 130, 30 + random() * 110 );
			Puff( sv.splash, position, v, 8 + rand() % 9, 0.22f, 0.10f, 0.36f, 0.85f, 380 + rand() % 250 );
		}
		return qtrue;
	case EV_WRECK:
		CG_PieceFlies( cgs.inlineDrawModel[es->modelindex], bg_ships[2].org );
		return qtrue;
	}
	return qfalse;
}

void CG_AddWhips( void ) {
	Whips();
}
