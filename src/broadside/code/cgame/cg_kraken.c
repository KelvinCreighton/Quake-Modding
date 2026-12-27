/*
broadside: the kraken. What it does is in game/g_kraken.c

A tentacle is a chain of round pieces along a curve, thinner to the end, the suckers on the inside
of the bend. They all grow out of its body, that's as big as the ship and waits under it, with the mouth
upwards. When nobody has beaten it the body comes up around the ship. The ship sinks into it, the jaws
shut with a snap (JAWS_SHUT), what stuck out breaks off, and both go down.
*/
#include "cg_ships.h"

#define PIECES		TENT_PIECES

static struct {
	qhandle_t	piece, tip, stump, body, tooth;
	qhandle_t	puff, splash, dark, eye, slime;
	sfxHandle_t	roar, slam, grab, cut, rise, gulp, jaws;
} kk;

static int		comes[2], leaves[2], eats[2];	// when it did that at a ship
static int		cutOff, grips;
static struct {
	float		lip;			// how high its mouth is, 0 = nothing there
	float		wide, longer, lean;
	int			arms, mouth;	// when we saw those last
	int			since, shut;	// of the mouth
	float		hullThen;		// when they were shut the ship was here
} body[2];

#define BODY_X			534.0f	// half as wide and as long as its mouth is, open
#define BODY_Y			1236.0f
#define BODY_WAITS		-640.0f	// under the ship
#define BODY_DEEP		-2100.0f
static float	shake;
static int		shakeTime;

void CG_KrakenRegister( void ) {
	kk.piece = MODEL( "tentacle" );
	kk.tip = MODEL( "tentacle_tip" );
	kk.stump = MODEL( "tentacle_cut" );
	kk.body = MODEL( "krakenbody" );
	kk.tooth = MODEL( "krakentooth" );
	kk.jaws = SOUND( "jaws" );
	memset( body, 0, sizeof( body ) );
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

// one piece of an arm. The suckers look down, or to the ship
static void ArmPiece( qhandle_t model, const vec3_t from, const vec3_t to, float side, float thick, const vec3_t light ) {
	vec3_t		q, d, x, y;
	float		f;
	refEntity_t	re;

	VectorSubtract( to, from, d );
	f = VectorNormalize( d );
	VectorSet( q, -side * 0.5f, 0, -1 );
	VectorMA( q, -DotProduct( q, d ), d, y );
	if ( VectorNormalize( y ) < 0.05f ) {
		VectorSet( y, -side, 0, 0 );
	}
	CrossProduct( y, d, x );
	memset( &re, 0, sizeof( re ) );
	re.hModel = model;
	re.renderfx = RF_NOSHADOW | RF_LIGHTING_ORIGIN;
	VectorCopy( from, re.origin );
	VectorCopy( from, re.oldorigin );
	VectorCopy( light, re.lightingOrigin );
	// the model is 32 long (z) and 24 thick; it reaches a bit into the next
	VectorScale( x, -thick, re.axis[0] );
	VectorScale( y, -thick, re.axis[1] );
	VectorScale( d, f / 32 * 1.06f, re.axis[2] );
	re.nonNormalizedAxes = qtrue;
	Colour( re.shaderRGBA, 1, 1, 1, 1 );
	trap_R_AddRefEntityToScene( &re );
}

// (for the whip) at[0] = the hand
void CG_KrakenArm( vec3_t *at, int num, float thick, const vec3_t light ) {
	int		i;

	for ( i = 1 ; i < num ; i++ ) {
		ArmPiece( i == num - 1 ? kk.tip : kk.piece, at[i - 1], at[i], 1, thick * ( 1 - 0.8f * i / num ), light );
	}
}

#define ROOTS			7

void CG_Tentacle( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	int				state = es->frame, age = cg.time - es->time, i, last, ship = es->generic1 & 1;
	float			side, t, f;
	vec3_t			at[TENT_PIECES + 1], held, p, old, d, light, a, b, c;
	qboolean		cut = state == TENT_LEAVES && !es->time2;

	side = cent->lerpOrigin[0] > ( ship ? SHIP_GAP : -SHIP_GAP ) ? 1 : -1;		// it bends to -side
	if ( state == TENT_HOLDS && es->otherEntityNum < MAX_CLIENTS ) {
		if ( es->otherEntityNum == cg.predictedPlayerState.clientNum ) {
			VectorCopy( cg.predictedPlayerState.origin, held );
		} else {
			VectorCopy( cg_entities[es->otherEntityNum].lerpOrigin, held );
		}
	} else {
		VectorCopy( es->origin2, held );
	}
	BG_Tentacle( es, cent->lerpOrigin, held, cg.time, at );		// (the server knows where it is, too: it can be shot there)
	VectorCopy( cent->lerpOrigin, light );
	light[2] += SHIP_MAIN + 200;
	if ( state != TENT_LEAVES || cut ) {
		body[ship].arms = cg.time;
	}

	last = cut ? 9 : PIECES;
	VectorCopy( at[0], old );
	for ( i = 1 ; i <= last ; i++ ) {
		t = i / (float)PIECES;
		ArmPiece( i == last ? ( cut ? kk.stump : kk.tip ) : kk.piece, old, at[i], side, 2.2f * ( 1 - 0.86f * t ), light );
		VectorCopy( at[i], old );
	}
	// from the water down to where it grows out of the body
	if ( body[ship].lip ) {
		VectorCopy( at[0], a );
		VectorSet( c, ( ship ? SHIP_GAP : -SHIP_GAP ) + side * BODY_X * 1.02f * body[ship].wide * sqrt( 1 - ( at[0][1] / BODY_Y ) * ( at[0][1] / BODY_Y ) ), at[0][1], body[ship].lip - 90 );
		if ( Distance( a, c ) > 60 ) {
			// (first on in the direction in which it comes, then in from the side)
			VectorSubtract( at[0], at[1], d );
			VectorNormalize( d );
			f = Distance( a, c ) * 0.4f;
			VectorMA( a, f, d, b );
			b[0] += side * f * 0.55f;
			b[1] += sin( cg.time * 0.0011f + es->number ) * 26;
			VectorCopy( a, p );
			for ( i = 1 ; i <= ROOTS ; i++ ) {
				int		k;
				vec3_t	q;

				t = i / (float)ROOTS;
				for ( k = 0 ; k < 3 ; k++ ) {
					q[k] = a[k] * ( 1 - t ) * ( 1 - t ) + b[k] * 2 * t * ( 1 - t ) + c[k] * t * t;
				}
				ArmPiece( kk.piece, q, p, side, 2.2f + 1.9f * t * t, light );
				VectorCopy( q, p );
			}
		}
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

// ------------------------------------------------------------ the body and its mouth

void CG_KrakenMouth( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	int				ship = es->generic1 & 1;

	body[ship].mouth = cg.time;
	body[ship].since = es->time;
	body[ship].shut = es->time2;
	if ( cg.time - cent->trailTime > 30 && body[ship].lip > -250 ) {
		vec3_t	p, v;
		float	w = random() * M_PI * 2;

		cent->trailTime = cg.time;
		VectorSet( p, cent->lerpOrigin[0] + cos( w ) * ( BODY_X + 20 ) * body[ship].wide, sin( w ) * BODY_Y * body[ship].longer, 4 );
		VectorSet( v, crandom() * 50, crandom() * 50 - 40, 90 + rand() % 160 );
		Puff( kk.splash, p, v, 26 + rand() % 34, 0.85f, 0.9f, 0.95f, 0.75f, 1100 );
	}
}

// a ring of teeth. lean = degrees inwards
static void Teeth( int ship, int num, float ring, float down, float size, float lean ) {
	int			i;
	float		a, s, c, mid = ship ? SHIP_GAP : -SHIP_GAP, k;
	vec3_t		out, up;
	refEntity_t	re;

	for ( i = 0 ; i < num ; i++ ) {
		// (they stand closer where the ring is long and straight)
		a = ( i + 0.5f ) * 2 * M_PI / num;
		a -= 0.24f * sin( 2 * a );
		k = size * ( 0.82f + 0.36f * ( ( i * 7 + num ) % 11 ) / 10.0f );
		VectorSet( out, cos( a ) / ( BODY_X * body[ship].wide ), sin( a ) / ( BODY_Y * body[ship].longer ), 0 );
		VectorNormalize( out );
		s = sin( ( lean + ( i * 5 ) % 7 - 3 ) * M_PI / 180 );
		c = cos( ( lean + ( i * 5 ) % 7 - 3 ) * M_PI / 180 );
		memset( &re, 0, sizeof( re ) );
		re.hModel = kk.tooth;
		VectorSet( re.origin, mid + cos( a ) * BODY_X * ring * body[ship].wide, sin( a ) * BODY_Y * ring * body[ship].longer, body[ship].lip - down );
		VectorCopy( re.origin, re.oldorigin );
		VectorSet( re.lightingOrigin, mid, re.origin[1], 420 );
		re.renderfx = RF_NOSHADOW | RF_LIGHTING_ORIGIN;
		// x of the model = outwards
		VectorSet( up, -out[0] * s, -out[1] * s, c );
		VectorSet( re.axis[0], out[0] * c * k, out[1] * c * k, s * k );
		VectorSet( re.axis[1], -out[1] * k, out[0] * k, 0 );
		VectorScale( up, k, re.axis[2] );
		re.nonNormalizedAxes = qtrue;
		Colour( re.shaderRGBA, 1, 1, 1, 1 );
		trap_R_AddRefEntityToScene( &re );
	}
}

static void Body( int ship ) {
	float		to, f, step = cg.frametime * 0.001f, sunk = -bg_ships[ship].org[2], mid = ship ? SHIP_GAP : -SHIP_GAP;
	int			age, i, k;
	refEntity_t	re;
	vec3_t		p[4], at;
	byte		c[4];

	if ( cg.time - body[ship].mouth < 300 && cg.time >= body[ship].mouth ) {
		age = cg.time - body[ship].since;
		f = Ease( age / 3400.0f );
		body[ship].lip = BODY_WAITS + ( 20 - BODY_WAITS ) * f;
		body[ship].lean = 48 - 60 * f;
		body[ship].wide = 0.92f + 0.08f * f;
		body[ship].longer = 1;
		if ( bg_ships[ship].state == SHIP_GOING || body[ship].shut ) {
			f = Ease( ( sunk - 40 ) / ( JAWS_DEPTH - 40.0f ) );
			body[ship].wide -= 0.2f * f;
			body[ship].lean += 26 * f;
		}
		if ( body[ship].shut ) {
			f = ( cg.time - body[ship].shut ) / (float)JAWS_SHUT;
			f = f < 0 ? 0 : f > 1 ? 1 : f * f;
			body[ship].lean += ( 76 - body[ship].lean ) * f;
			body[ship].wide += ( 0.67f - body[ship].wide ) * f;
			body[ship].longer = 1 - 0.07f * f;
			if ( f < 1 ) {
				body[ship].hullThen = bg_ships[ship].org[2];
			} else {
				if ( !body[ship].hullThen ) {
					body[ship].hullThen = -JAWS_DEPTH;
				}
				if ( bg_ships[ship].state == SHIP_LOST ) {
					body[ship].lip += bg_ships[ship].org[2] - body[ship].hullThen;		// both together
				}
			}
		}
	} else {
		body[ship].hullThen = 0;
		body[ship].wide = 0.92f;
		body[ship].longer = 1;
		body[ship].lean = 48;
		to = BODY_DEEP;
		if ( ( cg.time - body[ship].arms < 300 && cg.time >= body[ship].arms ) || ( comes[ship] && !leaves[ship] && cg.time - comes[ship] < KRAKEN_WARNS + 1500 ) ) {
			to = BODY_WAITS;
			if ( !body[ship].lip ) {
				body[ship].lip = BODY_DEEP;
			}
		}
		if ( !body[ship].lip ) {
			return;
		}
		if ( body[ship].lip < to ) {
			body[ship].lip += 700 * step;
			if ( body[ship].lip > to ) {
				body[ship].lip = to;
			}
		} else {
			body[ship].lip -= 480 * step;
			if ( body[ship].lip < to ) {
				body[ship].lip = to;
			}
		}
		if ( body[ship].lip <= BODY_DEEP && to <= BODY_DEEP ) {
			body[ship].lip = 0;
			return;
		}
	}
	if ( body[ship].lip < BODY_DEEP ) {
		return;
	}
	memset( &re, 0, sizeof( re ) );
	re.hModel = kk.body;
	VectorSet( re.origin, mid, 0, body[ship].lip );
	VectorCopy( re.origin, re.oldorigin );
	VectorSet( re.lightingOrigin, mid, 0, 420 );
	re.renderfx = RF_NOSHADOW | RF_LIGHTING_ORIGIN;
	// (it breathes)
	f = 1 + 0.012f * sin( cg.time * 0.0016f );
	VectorSet( re.axis[0], 3 * body[ship].wide * f, 0, 0 );
	VectorSet( re.axis[1], 0, 3 * body[ship].longer, 0 );
	VectorSet( re.axis[2], 0, 0, 4 );
	re.nonNormalizedAxes = qtrue;
	Colour( re.shaderRGBA, 1, 1, 1, 1 );
	trap_R_AddRefEntityToScene( &re );
	Teeth( ship, 46, 1, 6, 4.3f, body[ship].lean );
	Teeth( ship, 34, 0.90f, 60, 2.5f, body[ship].lean * 0.8f );

	// two eyes on each side of it
	for ( i = -1 ; i < 2 ; i += 2 ) {
		for ( k = -1 ; k < 2 ; k += 2 ) {
			f = sin( cg.time * 0.0009f + i * 2 + k + ship );
			f = Ease( ( f + 0.93f ) * 9 );			// (it blinks)
			VectorSet( at, mid + i * ( BODY_X * 1.19f * body[ship].wide * 0.955f + 16 ), k * 420 * body[ship].longer, body[ship].lip - 330 );
			Colour( c, 1, 1, 1, 1 );
			for ( age = 0 ; age < 4 ; age++ ) {
				VectorCopy( at, p[age] );
				p[age][1] += age == 0 || age == 3 ? -115 : 115;
				p[age][0] -= i * ( ( age == 0 || age == 3 ) == ( k < 0 ) ? 26 : -8 );
				p[age][2] += ( age < 2 ? -92 : 92 ) * f;
			}
			Quad( kk.eye, p[0], p[1], p[2], p[3], 0, 1, c, c );
		}
	}
}

// ------------------------------------------------------------ the rest

void CG_StartShake( float how ) {
	if ( how * 7 > shake * ( 1 - ( cg.time - shakeTime ) / 700.0f ) ) {
		shake = how * 7;
		shakeTime = cg.time;
	}
}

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
		case KRAKEN_SNAPS:
			trap_S_StartLocalSound( kk.jaws, CHAN_LOCAL_SOUND );
			VectorSet( p, position[0], 0, 100 );
			Shake( p, 14, 3200 );
			for ( i = 0 ; i < 14 ; i++ ) {
				VectorSet( p, position[0] + cos( i * 0.45f ) * 380, sin( i * 0.45f ) * 1100, 6 );
				Splash( p, 190 );
			}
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
	case 4:			// somebody hit it
		CG_KrakenBlood( position, 4 );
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
		Body( ship );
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
			VectorSet( p[0], mid + i * 294, -1900, 1.6f );
			VectorSet( p[1], mid + i * 294, 1900, 1.6f );
			VectorSet( p[2], mid + i * 780, 1900, 1.6f );
			VectorSet( p[3], mid + i * 780, -1900, 1.6f );
			Quad( kk.dark, p[0], p[1], p[2], p[3], 0, 1, c, c );
			// an eye looks up at you, now and then
			k = sin( cg.time * 0.0007f + i + ship );
			if ( k > -0.4f && !eats[ship] ) {
				k = Ease( ( k + 0.4f ) * 2.2f ) * f;
				w = mid + i * 440;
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
