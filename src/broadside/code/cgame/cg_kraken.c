/*
broadside: the kraken. What it does is in game/g_kraken.c

A tentacle is a chain of round pieces along a curve, thinner to the end, the suckers on the inside
of the bend.
*/
#include "cg_ships.h"

#define PIECES		17

static struct {
	qhandle_t	piece, tip, stump, mouth;
	qhandle_t	puff, splash, dark, eye, slime;
	sfxHandle_t	roar, slam, grab, cut, rise, gulp;
} kk;

static int		comes[2], leaves[2], eats[2];	// when it did that at a ship
static int		cutOff, grips;
static float	shake;
static int		shakeTime;

void CG_KrakenRegister( void ) {
	kk.piece = MODEL( "tentacle" );
	kk.tip = MODEL( "tentacle_tip" );
	kk.stump = MODEL( "tentacle_cut" );
	kk.mouth = MODEL( "mouth" );
	kk.puff = SHADER( "puff" );
	kk.splash = SHADER( "splash" );
	kk.dark = SHADER( "darkwater" );
	kk.eye = SHADER( "krakeneye" );
	kk.slime = SHADER( "slime" );
	kk.roar = SOUND( "roar" );
	kk.slam = SOUND( "slam" );
	kk.grab = SOUND( "grab" );
	kk.cut = SOUND( "cutoff" );
	kk.rise = SOUND( "splash" );
	kk.gulp = SOUND( "gulp" );
	comes[0] = comes[1] = leaves[0] = leaves[1] = eats[0] = eats[1] = grips = 0;
}

void CG_KrakenBlood( const vec3_t at, int num ) {
	vec3_t	v, p;
	int		i, k;

	for ( i = 0 ; i < num ; i++ ) {
		for ( k = 0 ; k < 3 ; k++ ) {
			v[k] = crandom() * 90;
			p[k] = at[k] + crandom() * 12;
		}
		v[2] += 40;
		Puff( kk.splash, p, v, 9 + rand() % 9, 0.12f, 0.07f, 0.24f, 0.9f, 600 + rand() % 500 );
	}
}

// ------------------------------------------------------------ a tentacle

static float Ease( float f ) {
	f = f < 0 ? 0 : f > 1 ? 1 : f;
	return f * f * ( 3 - 2 * f );
}

static void Mix( const vec3_t a, const vec3_t b, float f, vec3_t out ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		out[i] = a[i] + ( b[i] - a[i] ) * f;
	}
}

void CG_Tentacle( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	int				state = es->frame, age = cg.time - es->time, i, k, num = es->number, last;
	float			side, t, f, up, thick, len, wave = cg.time * 0.0017f + num * 2.1f;
	vec3_t			root, a, b, c, reach, rest[2], hit[2], p, q, old, d, x, y;
	refEntity_t		re;
	qboolean		cut = state == TENT_LEAVES && !es->time2;
	centity_t		*who;

	side = cent->lerpOrigin[0] > ( es->generic1 & 1 ? SHIP_GAP : -SHIP_GAP ) ? 1 : -1;		// it bends to -side
	VectorCopy( cent->lerpOrigin, root );
	root[2] -= 60;
	up = 1;
	if ( state == TENT_RISES ) {
		up = Ease( age / 1300.0f );
	} else if ( state == TENT_LEAVES ) {
		up = 1 - Ease( ( age - ( cut ? 500 : 0 ) ) / 1600.0f );
	}
	// at rest: up along the hull, and the end sways over the deck
	VectorSet( rest[0], root[0] + side * 46, root[1] + sin( wave * 0.7f ) * 40, root[2] + 330 );
	VectorSet( rest[1], root[0] - side * 30 + sin( wave ) * 60, root[1] + cos( wave * 0.8f ) * 90, root[2] + SHIP_MAIN + 470 );
	VectorSet( reach, root[0] - side * ( 190 + 60 * sin( wave * 1.1f ) ), root[1] + sin( wave * 0.9f ) * 150, root[2] + SHIP_MAIN + 340 + 60 * cos( wave * 1.3f ) );
	// reaching out: flat over the deck
	Mix( root, es->origin2, 0.35f, hit[0] );
	hit[0][2] = root[2] + SHIP_MAIN + 330;
	Mix( root, es->origin2, 0.72f, hit[1] );
	hit[1][2] = es->origin2[2] + 110;
	f = 0;
	VectorCopy( es->origin2, c );
	switch ( state ) {
	case TENT_AIMS:			// high up over it
		f = Ease( age / 550.0f );
		hit[1][2] += 330;
		c[2] += 300 + 14 * sin( cg.time * 0.02f );
		break;
	case TENT_HITS:
		f = 1;
		t = Ease( age / 130.0f );
		hit[1][2] += 330 * ( 1 - t );
		c[2] += 300 * ( 1 - t ) + 8;
		if ( age > 450 ) {
			f = 1 - Ease( ( age - 450 ) / 450.0f );
		}
		break;
	case TENT_HOLDS:
		f = 1;
		if ( es->otherEntityNum < MAX_CLIENTS ) {
			who = &cg_entities[es->otherEntityNum];
			if ( es->otherEntityNum == cg.predictedPlayerState.clientNum ) {
				VectorCopy( cg.predictedPlayerState.origin, c );
			} else {
				VectorCopy( who->lerpOrigin, c );
			}
		}
		c[2] -= 8;
		hit[1][2] = c[2] + 60;
		break;
	}
	Mix( rest[0], hit[0], f, a );
	Mix( rest[1], hit[1], f, b );
	Mix( reach, c, f, c );
	root[2] -= ( 1 - up ) * 700;
	a[2] -= ( 1 - up ) * 700;
	b[2] -= ( 1 - up ) * 760;
	c[2] -= ( 1 - up ) * 800;

	last = cut ? 9 : PIECES;
	VectorCopy( root, old );
	len = Distance( root, a ) + Distance( a, b ) + Distance( b, c );
	for ( i = 1 ; i <= last ; i++ ) {
		t = i / (float)PIECES;
		for ( k = 0 ; k < 3 ; k++ ) {
			p[k] = root[k] * ( 1 - t ) * ( 1 - t ) * ( 1 - t ) + a[k] * 3 * t * ( 1 - t ) * ( 1 - t ) + b[k] * 3 * t * t * ( 1 - t ) + c[k] * t * t * t;
		}
		// it's never still
		p[1] += sin( wave * 2 + i * 0.6f ) * 9 * t;
		thick = 2.2f * ( 1 - 0.86f * t );
		VectorSubtract( p, old, d );
		f = VectorNormalize( d );
		// the suckers look down, or to the ship
		VectorSet( q, -side * 0.5f, 0, -1 );
		VectorMA( q, -DotProduct( q, d ), d, y );
		if ( VectorNormalize( y ) < 0.05f ) {
			VectorSet( y, -side, 0, 0 );
		}
		CrossProduct( y, d, x );
		memset( &re, 0, sizeof( re ) );
		re.hModel = i == last ? ( cut ? kk.stump : kk.tip ) : kk.piece;
		re.renderfx = RF_NOSHADOW | RF_LIGHTING_ORIGIN;
		VectorCopy( old, re.origin );
		VectorCopy( old, re.oldorigin );
		VectorCopy( cent->lerpOrigin, re.lightingOrigin );
		re.lightingOrigin[2] += SHIP_MAIN + 200;
		// the model is 32 long (z) and 24 thick; it reaches a bit into the next
		VectorScale( x, thick, re.axis[0] );
		VectorScale( y, thick, re.axis[1] );
		VectorScale( d, f / 32 * 1.06f, re.axis[2] );
		VectorInverse( re.axis[1] );
		VectorInverse( re.axis[0] );
		re.nonNormalizedAxes = qtrue;
		Colour( re.shaderRGBA, 1, 1, 1, 1 );
		if ( p[2] > -120 || old[2] > -120 ) {
			trap_R_AddRefEntityToScene( &re );
		}
		VectorCopy( p, old );
	}
	if ( cut && age < 900 && cg.time - cent->miscTime > 40 ) {
		cent->miscTime = cg.time;
		CG_KrakenBlood( old, 3 );
	}
	// water runs off it
	if ( cg.time - cent->trailTime > 60 && ( state == TENT_RISES || state == TENT_LEAVES || rand() % 4 == 0 ) ) {
		cent->trailTime = cg.time;
		VectorSet( p, cent->lerpOrigin[0] + crandom() * 34, cent->lerpOrigin[1] + crandom() * 34, 4 );
		VectorSet( d, crandom() * 30, crandom() * 30 - 40, 60 + rand() % 90 );
		Puff( kk.splash, p, d, 14 + rand() % 16, 0.8f, 0.86f, 0.92f, 0.7f, 800 );
	}
}

// ------------------------------------------------------------ the mouth

void CG_KrakenMouth( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	int				age = cg.time - es->time;
	refEntity_t		re;
	float			f, wide, sink = -bg_ships[es->generic1 & 1].org[2];

	// it comes up around the ship, and closes over what's left of it
	f = Ease( age / 3400.0f );
	wide = 1;
	if ( bg_ships[es->generic1 & 1].state == SHIP_GOING ) {
		wide = 1 - 0.55f * Ease( ( sink - 200 ) / 1500.0f );
	} else if ( bg_ships[es->generic1 & 1].state == SHIP_LOST ) {
		wide = 0.45f;
	}
	memset( &re, 0, sizeof( re ) );
	re.hModel = kk.mouth;
	VectorCopy( cent->lerpOrigin, re.origin );
	re.origin[2] = -720 + 890 * f - ( 1 - wide ) * 220;
	if ( bg_ships[es->generic1 & 1].state == SHIP_LOST ) {
		re.origin[2] -= ( cg.time - eats[es->generic1 & 1] > 9000 ? 0.12f : 0.05f ) * ( cg.time - eats[es->generic1 & 1] - 6000 );
	}
	VectorCopy( re.origin, re.oldorigin );
	VectorCopy( cent->lerpOrigin, re.lightingOrigin );
	re.lightingOrigin[2] = 160;
	re.renderfx = RF_NOSHADOW | RF_LIGHTING_ORIGIN;
	VectorSet( re.axis[0], 4 * wide, 0, 0 );
	VectorSet( re.axis[1], 0, 4 * wide, 0 );
	VectorSet( re.axis[2], 0, 0, 4 );
	re.nonNormalizedAxes = qtrue;
	Colour( re.shaderRGBA, 1, 1, 1, 1 );
	if ( re.origin[2] > -900 ) {
		trap_R_AddRefEntityToScene( &re );
	}
	if ( cg.time - cent->trailTime > 30 ) {
		vec3_t	p, v;
		float	w = random() * M_PI * 2;

		cent->trailTime = cg.time;
		VectorSet( p, cent->lerpOrigin[0] + cos( w ) * 740 * wide, sin( w ) * 1640 * wide, 4 );
		VectorSet( v, crandom() * 50, crandom() * 50 - 40, 90 + rand() % 160 );
		Puff( kk.splash, p, v, 26 + rand() % 34, 0.85f, 0.9f, 0.95f, 0.75f, 1100 );
	}
}

// ------------------------------------------------------------ the rest

static void Shake( const vec3_t at, float how, float range ) {
	float	d = Distance( at, cg.refdef.vieworg );

	if ( d < range && how * ( 1 - d / range ) > shake * ( 1 - ( cg.time - shakeTime ) / 700.0f ) ) {
		shake = how * ( 1 - d / range );
		shakeTime = cg.time;
	}
}

qboolean CG_KrakenEvent( centity_t *cent, int event, vec3_t position ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			p, v, dir;
	int				i, ship = es->otherEntityNum & 1;

	VectorSet( dir, 0, 0, 1 );
	if ( event == EV_KRAKEN ) {
		switch ( es->generic1 ) {
		case KRAKEN_COMES:
			comes[ship] = cg.time;
			leaves[ship] = 0;
			trap_S_StartLocalSound( kk.roar, CHAN_LOCAL_SOUND );
			break;
		case KRAKEN_GRIPS:
			cutOff = 0;
			grips = cg.time;
			trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, kk.roar );
			break;
		case KRAKEN_LEAVES:
			grips = 0;
			leaves[ship] = cg.time;
			trap_S_StartLocalSound( kk.roar, CHAN_LOCAL_SOUND );
			break;
		case KRAKEN_EATS:
			grips = 0;
			eats[ship] = cg.time;
			leaves[ship] = cg.time + 14000;
			trap_S_StartLocalSound( kk.gulp, CHAN_LOCAL_SOUND );
			break;
		}
		return qtrue;
	}
	if ( event != EV_TENTACLE ) {
		return qfalse;
	}
	switch ( es->generic1 ) {
	case 0:
		VectorSet( p, position[0], position[1], 4 );
		Splash( p, 150 );
		trap_S_StartSound( p, ENTITYNUM_WORLD, CHAN_AUTO, kk.rise );
		break;
	case 1:
		for ( i = 0 ; i < 10 ; i++ ) {
			VectorSet( v, cos( i * 0.63f ) * 210, sin( i * 0.63f ) * 210, 26 );
			VectorSet( p, position[0], position[1], position[2] + 8 );
			Puff( kk.puff, p, v, 20, 0.6f, 0.52f, 0.42f, 0.5f, 700 );
		}
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, kk.slam );
		CG_ImpactMark( kk.slime, position, dir, random() * 360, 1, 1, 1, 0.8f, qtrue, 60, qfalse );
		Shake( position, 7, 900 );
		break;
	case 2:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, kk.grab );
		break;
	case 3:
		cutOff++;
		CG_KrakenBlood( position, 16 );
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, kk.cut );
		break;
	}
	return qtrue;
}

// the water around a ship it's under
void CG_AddKraken( void ) {
	int			ship, i;
	float		f, mid, w, k;
	vec3_t		p[4], v;
	byte		c[4];
	static int	next;

	for ( ship = 0 ; ship < 2 ; ship++ ) {
		if ( !comes[ship] ) {
			continue;
		}
		f = Ease( ( cg.time - comes[ship] ) / 3500.0f );
		if ( leaves[ship] && cg.time > leaves[ship] ) {
			f *= 1 - Ease( ( cg.time - leaves[ship] ) / 4000.0f );
			if ( cg.time - leaves[ship] > 4000 ) {
				comes[ship] = 0;
				continue;
			}
		}
		mid = ship ? SHIP_GAP : -SHIP_GAP;
		// dark, on both sides of the hull (the inside of the ship stays as it is)
		Colour( c, 1, 1, 1, 0.9f * f );
		for ( i = -1 ; i < 2 ; i += 2 ) {
			VectorSet( p[0], mid + i * 392, -1900, 1.6f );
			VectorSet( p[1], mid + i * 392, 1900, 1.6f );
			VectorSet( p[2], mid + i * 980, 1900, 1.6f );
			VectorSet( p[3], mid + i * 980, -1900, 1.6f );
			Quad( kk.dark, p[0], p[1], p[2], p[3], 0, 1, c, c );
			// an eye looks up at you, now and then
			k = sin( cg.time * 0.0007f + i + ship );
			if ( k > -0.4f && !eats[ship] ) {
				k = Ease( ( k + 0.4f ) * 2.2f ) * f;
				w = mid + i * 590;
				Colour( c, k, k, k, 1 );
				VectorSet( p[0], w - 110, 180 - 110, 2.2f );
				VectorSet( p[1], w + 110, 180 - 110, 2.2f );
				VectorSet( p[2], w + 110, 180 + 110, 2.2f );
				VectorSet( p[3], w - 110, 180 + 110, 2.2f );
				Quad( kk.eye, p[0], p[1], p[2], p[3], 0, 1, c, c );
				Colour( c, 1, 1, 1, 0.9f * f );
			}
		}
		if ( cg.time > next || cg.time < next - 1000 ) {
			next = cg.time + 26;
			i = rand() & 1 ? 1 : -1;
			VectorSet( p[0], mid + i * ( 410 + rand() % 420 ), crandom() * 1500, 3 );
			VectorSet( v, crandom() * 16, -30, 24 + rand() % 60 );
			Puff( rand() % 3 ? kk.puff : kk.splash, p[0], v, 10 + rand() % 22, 0.75f, 0.85f, 0.9f, 0.6f * f, 700 + rand() % 500 );
		}
		if ( cg.time - comes[ship] < KRAKEN_WARNS || ( eats[ship] && cg.time - eats[ship] < 9000 && cg.time > eats[ship] ) ) {
			VectorSet( v, mid, 0, 200 );
			Shake( v, 1.6f, 2400 );
		}
	}
	for ( ship = 0 ; ship < 2 ; ship++ ) {
		if ( eats[ship] && ( cg.time - eats[ship] > 20000 || cg.time < eats[ship] ) ) {
			eats[ship] = 0;
		}
	}
	if ( cg.time - shakeTime < 700 && cg.time >= shakeTime ) {
		f = shake * ( 1 - ( cg.time - shakeTime ) / 700.0f );
		cg.refdef.vieworg[2] += f * sin( cg.time * 0.06f );
		cg.refdef.vieworg[0] += f * 0.5f * sin( cg.time * 0.047f );
	}
}

void CG_DrawKraken( void ) {
	static float	g_red[4] = { 1, 0.35f, 0.25f, 1 };
	const char	*text;
	int			left = KRAKEN_TENTACLES - 2 - cutOff;

	if ( !grips || cg.time - grips > 60000 || cg.time < grips || left <= 0 ) {
		return;
	}
	text = va( "KRAKEN: %i more tentacle%s to cut off", left, left == 1 ? "" : "s" );
	CG_DrawStringExt( 320 - CG_DrawStrlen( text ) * 5, 40, text, g_red, qtrue, qtrue, 10, 16, 0 );
}
