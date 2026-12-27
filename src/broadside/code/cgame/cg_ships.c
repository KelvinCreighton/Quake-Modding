/*
broadside: everything you see and hear of the ships that isn't in the map: the guns and ropes,
what sails past, foam, smoke, holes in the wood, and the three guns of the pirates.

The ships don't sail. The sea slides past them at SAIL_SPEED (its texture does: broadside.shader),
and the islands, birds and driftwood here go just as fast.

What the server does: game/g_ships.c and g_pirateguns.c
*/
#include "cg_local.h"

#define SAIL_SPEED		160.0f
#define MAX_SHIP_MARKS	96
#define MODEL( n )		trap_R_RegisterModel( "models/broadside/" n ".md3" )
#define SHADER( n )		trap_R_RegisterShader( "broadside/" n )
#define SOUND( n )		trap_S_RegisterSound( "sound/broadside/" n ".wav", qfalse )

static const char	*shipNames[] = { "Black Marlin", "Rusty Mermaid", "Widow's Grin", "Salty Kraken", "Gilded Rat", "Drowned Duke", "Crimson Gull", "Leaky Lady",
	"Broken Compass", "Sea Goat", "Last Laugh", "Mad Oyster" };		// (the same as in game/g_ships.c)

static struct {
	qhandle_t	carriage, cannon, ball, isle[4], drift[2], shark, keg, harpoon, splinter, plank, blunder;
	qhandle_t	glow, puff, splash, gull, wake, ballhole, line, white, feather;
	sfxHandle_t	bell, bite, cannonShot, cannonFar, coin, crash, creak, flood, fuse, groan, gullCry, horn, kegBounce, reel, sea, splashSound, stab;
} sh;

typedef struct {
	int			ship;		// -1 = none
	vec3_t		at, axis[2];
	float		size;
	qhandle_t	shader;
	float		rgba[4];
	int			time;
	qboolean	fade;
} shipMark_t;

static shipMark_t	marks[MAX_SHIP_MARKS];
static int			nextMark;
static int			hullNum[2], floodNum[2];
static float		hullTilt[2];

void CG_ShipsRegister( void ) {
	int		i;

	sh.carriage = MODEL( "carriage" );
	sh.cannon = MODEL( "cannon" );
	sh.ball = MODEL( "ball" );
	sh.isle[0] = MODEL( "isle1" );
	sh.isle[1] = MODEL( "isle2" );
	sh.isle[2] = MODEL( "isle3" );
	sh.isle[3] = MODEL( "needle" );
	sh.drift[0] = MODEL( "drift1" );
	sh.drift[1] = MODEL( "drift2" );
	sh.shark = MODEL( "shark" );
	sh.keg = MODEL( "keg" );
	sh.harpoon = MODEL( "harpoon" );
	sh.splinter = MODEL( "splinter" );
	sh.plank = MODEL( "plank" );
	sh.glow = SHADER( "glow" );
	sh.puff = SHADER( "puff" );
	sh.splash = SHADER( "splash" );
	sh.gull = SHADER( "gull" );
	sh.wake = SHADER( "wake" );
	sh.ballhole = SHADER( "ballhole" );
	sh.line = SHADER( "line" );
	sh.white = SHADER( "white" );
	sh.feather = SHADER( "feather" );
	sh.bell = SOUND( "bell" );
	sh.bite = SOUND( "bite" );
	sh.cannonShot = SOUND( "cannon" );
	sh.cannonFar = SOUND( "cannon_far" );
	sh.coin = SOUND( "coin" );
	sh.crash = SOUND( "crash" );
	sh.creak = SOUND( "creak" );
	sh.flood = SOUND( "flood" );
	sh.fuse = SOUND( "fuse" );
	sh.groan = SOUND( "groan" );
	sh.gullCry = SOUND( "gull" );
	sh.horn = SOUND( "horn" );
	sh.kegBounce = SOUND( "kegbounce" );
	sh.reel = SOUND( "reel" );
	sh.sea = SOUND( "sea" );
	sh.splashSound = SOUND( "splash" );
	sh.stab = SOUND( "stab" );
	for ( i = 0 ; i < MAX_SHIP_MARKS ; i++ ) {
		marks[i].ship = -1;
	}
	memset( bg_ships, 0, sizeof( bg_ships ) );
	hullNum[0] = hullNum[1] = floodNum[0] = floodNum[1] = 0;
}

void CG_PirateGunRegister( weaponInfo_t *w, int weaponNum ) {
	w->flashSound[0] = weaponNum == WP_BLUNDER ? SOUND( "blunder" ) : weaponNum == WP_HARPOON ? SOUND( "harpoon" ) : SOUND( "kegthrow" );
	if ( weaponNum == WP_BLUNDER ) {
		VectorSet( w->flashDlightColor, 1, 0.75f, 0.35f );
	}
}

// ------------------------------------------------------------ where the ships are

// (from CG_BuildSolidList) a part of a ship. qfalse = you can't bump into it now
qboolean CG_ShipPartSolid( const entityState_t *es ) {
	int		part = es->generic1 & 15, ship = es->generic1 >> 4;

	if ( es->eType != ET_MOVER || !es->generic1 ) {
		return qtrue;
	}
	if ( part == PART_HULL ) {
		hullNum[ship] = es->number;
	} else if ( part == PART_FLOOD ) {
		floodNum[ship] = es->number;
		return qfalse;
	}
	return !hullNum[ship] || cg_entities[hullNum[ship]].currentState.weapon != SHIP_LOST;
}

// before the prediction: that needs to know where it's wet
void CG_ShipsNewFrame( void ) {
	int			i, state;
	centity_t	*cent;
	float		f;
	vec3_t		at, move;

	for ( i = 0 ; i < 2 ; i++ ) {
		if ( !hullNum[i] || !floodNum[i] ) {
			continue;
		}
		cent = &cg_entities[hullNum[i]];
		BG_EvaluateTrajectory( &cent->currentState.pos, cg.time, at );
		state = cent->currentState.weapon;
		if ( bg_ships[i].state < SHIP_LOST ) {
			VectorSubtract( at, bg_ships[i].org, move );
			if ( state >= SHIP_LOST || ( VectorLengthSquared( move ) > 0 && VectorLengthSquared( move ) < 10000 ) ) {
				CG_GoreCarry( i, move, state >= SHIP_LOST );	// the blood on it
			}
		}
		VectorCopy( at, bg_ships[i].org );
		bg_ships[i].state = state;
		cent = &cg_entities[floodNum[i]];
		f = cent->currentState.pos.trBase[2];
		if ( cg.nextSnap && cent->interpolate ) {
			f += ( cent->nextState.pos.trBase[2] - f ) * cg.frameInterpolation;
		}
		bg_ships[i].flood = bg_ships[i].state == SHIP_COMING ? -9999 : f;
	}
}

// ------------------------------------------------------------ drawing

static void Colour( byte *c, float r, float g, float b, float a ) {
	c[0] = r * 255;
	c[1] = g * 255;
	c[2] = b * 255;
	c[3] = a * 255;
}

static void Sprite( qhandle_t shader, const vec3_t at, float radius, float turn, float r, float g, float b, float a ) {
	refEntity_t	re;

	memset( &re, 0, sizeof( re ) );
	re.reType = RT_SPRITE;
	re.customShader = shader;
	re.radius = radius;
	re.rotation = turn;
	Colour( re.shaderRGBA, r, g, b, a );
	VectorCopy( at, re.origin );
	trap_R_AddRefEntityToScene( &re );
}

static void Quad( qhandle_t shader, const vec3_t a, const vec3_t b, const vec3_t c, const vec3_t d, float s1, float s2, const byte *near, const byte *far ) {
	polyVert_t	v[4];
	int			i;

	VectorCopy( a, v[0].xyz );
	VectorCopy( b, v[1].xyz );
	VectorCopy( c, v[2].xyz );
	VectorCopy( d, v[3].xyz );
	v[0].st[0] = v[3].st[0] = s1;
	v[1].st[0] = v[2].st[0] = s2;
	v[0].st[1] = v[1].st[1] = 0;
	v[2].st[1] = v[3].st[1] = 1;
	for ( i = 0 ; i < 4 ; i++ ) {
		v[0].modulate[i] = v[1].modulate[i] = near[i];
		v[2].modulate[i] = v[3].modulate[i] = far[i];
	}
	trap_R_AddPolyToScene( shader, 4, v );
}

// a band that turns to you
static void Line( qhandle_t shader, const vec3_t a, const vec3_t b, float wide, float s1, float s2, const byte *ca, const byte *cb ) {
	vec3_t		d, side, v, p[4];
	polyVert_t	q[4];
	int			i, k;

	VectorSubtract( b, a, d );
	VectorSubtract( a, cg.refdef.vieworg, v );
	CrossProduct( d, v, side );
	if ( !VectorNormalize( side ) ) {
		return;
	}
	VectorMA( a, wide, side, p[0] );
	VectorMA( b, wide, side, p[1] );
	VectorMA( b, -wide, side, p[2] );
	VectorMA( a, -wide, side, p[3] );
	for ( i = 0 ; i < 4 ; i++ ) {
		VectorCopy( p[i], q[i].xyz );
		q[i].st[0] = i == 1 || i == 2 ? s2 : s1;
		q[i].st[1] = i > 1;
		for ( k = 0 ; k < 4 ; k++ ) {
			q[i].modulate[k] = i == 1 || i == 2 ? cb[k] : ca[k];
		}
	}
	trap_R_AddPolyToScene( shader, 4, q );
}

static void Rope( const vec3_t a, const vec3_t b, float sag, float wide ) {
	vec3_t	p, q;
	byte	c[4];
	int		i, k, n = sag ? 10 : 4;
	float	f, len = Distance( a, b ), s = 0;

	Colour( c, 0.82f, 0.68f, 0.46f, 1 );
	VectorCopy( a, p );
	for ( i = 1 ; i <= n ; i++ ) {
		f = i / (float)n;
		for ( k = 0 ; k < 3 ; k++ ) {
			q[k] = a[k] + ( b[k] - a[k] ) * f;
		}
		q[2] -= sag * 4 * f * ( 1 - f );
		Line( sh.line, p, q, wide, s, s + len / n / 24, c, c );
		s += len / n / 24;
		VectorCopy( q, p );
	}
}

static void Model( qhandle_t model, const vec3_t at, const vec3_t angles, float scale ) {
	refEntity_t	re;
	int			i;

	memset( &re, 0, sizeof( re ) );
	re.hModel = model;
	re.renderfx = RF_NOSHADOW;
	VectorCopy( at, re.origin );
	VectorCopy( at, re.oldorigin );
	VectorCopy( at, re.lightingOrigin );
	AnglesToAxis( angles, re.axis );
	if ( scale != 1 ) {
		for ( i = 0 ; i < 3 ; i++ ) {
			VectorScale( re.axis[i], scale, re.axis[i] );
		}
		re.nonNormalizedAxes = qtrue;
	}
	Colour( re.shaderRGBA, 1, 1, 1, 1 );
	trap_R_AddRefEntityToScene( &re );
}

// smoke, spray: a puff that moves, grows and fades
static void Puff( qhandle_t shader, const vec3_t at, const vec3_t vel, float radius, float r, float g, float b, float a, int msec ) {
	localEntity_t	*le = CG_SmokePuff( at, vel, radius, r, g, b, a, msec, cg.time, 0, 0, shader );

	le->refEntity.rotation = rand() % 360;
}

static void Junk( qhandle_t model, const vec3_t at, const vec3_t dir, float speed, float scale, int msec ) {
	localEntity_t	*le = CG_AllocLocalEntity();
	refEntity_t		*re = &le->refEntity;
	int				i;

	le->leType = LE_FRAGMENT;
	le->startTime = cg.time;
	le->endTime = cg.time + msec + rand() % 1000;
	VectorCopy( at, re->origin );
	AxisCopy( axisDefault, re->axis );
	re->hModel = model;
	re->renderfx = RF_NOSHADOW;
	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time;
	VectorCopy( at, le->pos.trBase );
	for ( i = 0 ; i < 3 ; i++ ) {
		le->pos.trDelta[i] = dir[i] * speed * ( 0.4f + random() ) + crandom() * speed * 0.5f;
	}
	le->pos.trDelta[2] += speed * 0.4f;
	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	for ( i = 0 ; i < 3 ; i++ ) {
		le->angles.trBase[i] = rand() % 360;
		le->angles.trDelta[i] = crandom() * 700;
	}
	le->leFlags = LEF_TUMBLE;
	le->bounceFactor = 0.35f;
	le->leBounceSoundType = LEBS_NONE;
	le->leMarkType = LEMT_NONE;
}

// ------------------------------------------------------------ marks that stay on the wood

/*
The engine only makes marks on the map itself. On a ship they're one flat piece, that goes with it.
qfalse = not on a ship
*/
qboolean CG_ShipMark( qhandle_t shader, const vec3_t origin, const vec3_t dir, float turn, float r, float g, float b, float a, qboolean fade, float size ) {
	shipMark_t	*m;
	vec3_t		n, side, p, from;
	int			ship = BG_ShipAt( origin, 60 ), i;
	trace_t		tr;

	if ( ship < 0 || !hullNum[ship] ) {
		return qfalse;
	}
	VectorNormalize2( dir, n );
	PerpendicularVector( side, n );
	m = &marks[nextMark];
	RotatePointAroundVector( m->axis[0], n, side, turn );
	CrossProduct( n, m->axis[0], m->axis[1] );
	// (not over an edge: make it smaller there)
	for ( ; size > 3 ; size *= 0.7f ) {
		for ( i = 0 ; i < 4 ; i++ ) {
			VectorMA( origin, i & 1 ? size * 0.7f : -size * 0.7f, m->axis[0], p );
			VectorMA( p, i & 2 ? size * 0.7f : -size * 0.7f, m->axis[1], p );
			VectorMA( p, 3, n, from );
			VectorMA( p, -4, n, p );
			CG_Trace( &tr, from, NULL, NULL, p, -1, CONTENTS_SOLID );
			if ( tr.fraction == 1 || tr.startsolid ) {
				break;
			}
		}
		if ( i == 4 ) {
			break;
		}
	}
	VectorSubtract( origin, bg_ships[ship].org, m->at );
	VectorMA( m->at, 0.3f, n, m->at );
	m->ship = ship;
	m->size = size;
	m->shader = shader;
	m->rgba[0] = r;
	m->rgba[1] = g;
	m->rgba[2] = b;
	m->rgba[3] = a;
	m->fade = fade;
	m->time = cg.time;
	nextMark = ( nextMark + 1 ) % MAX_SHIP_MARKS;
	return qtrue;
}

static void Marks( void ) {
	int			i, k;
	shipMark_t	*m;
	vec3_t		p[4], at;
	byte		c[4];
	float		f;
	polyVert_t	v[4];

	for ( i = 0, m = marks ; i < MAX_SHIP_MARKS ; i++, m++ ) {
		if ( m->ship < 0 ) {
			continue;
		}
		f = ( m->time + ( m->shader == sh.ballhole ? 90000 : 12000 ) - cg.time ) / 1500.0f;
		if ( f <= 0 || bg_ships[m->ship].state >= SHIP_LOST ) {
			m->ship = -1;
			continue;
		}
		if ( f > 1 ) {
			f = 1;
		}
		if ( m->fade ) {
			Colour( c, m->rgba[0], m->rgba[1], m->rgba[2], m->rgba[3] * f );
		} else {
			Colour( c, m->rgba[0] * f, m->rgba[1] * f, m->rgba[2] * f, m->rgba[3] );
		}
		VectorAdd( m->at, bg_ships[m->ship].org, at );
		for ( k = 0 ; k < 4 ; k++ ) {
			VectorMA( at, k == 0 || k == 3 ? -m->size : m->size, m->axis[0], p[k] );
			VectorMA( p[k], k < 2 ? -m->size : m->size, m->axis[1], v[k].xyz );
			v[k].st[0] = k == 1 || k == 2;
			v[k].st[1] = k > 1;
			v[k].modulate[0] = c[0];
			v[k].modulate[1] = c[1];
			v[k].modulate[2] = c[2];
			v[k].modulate[3] = c[3];
		}
		trap_R_AddPolyToScene( m->shader, 4, v );
	}
}

// ------------------------------------------------------------ the guns of the ships, the ropes, the sharks

void CG_ShipGun( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	refEntity_t		re;
	vec3_t			angles, forward, right, base, at;
	float			back = 0, age = cg.time - es->time, want, k;
	int				i;
	static float	aim[MAX_GENTITIES][2];		// it turns smoothly

	if ( bg_ships[es->generic1 & 1].state == SHIP_LOST && cent->lerpOrigin[2] < -500 ) {
		return;
	}
	if ( age >= 0 && age < 1400 ) {
		back = age < 90 ? 22 * age / 90 : 22 * ( 1 - ( age - 90 ) / 1310 );
	}
	angles[PITCH] = es->apos.trBase[PITCH];
	angles[YAW] = es->apos.trBase[YAW];
	if ( es->otherEntityNum == cg.predictedPlayerState.clientNum && cg.predictedPlayerState.stats[STAT_SHIPGUN] == es->number + 1 ) {
		// your own: right away
		want = AngleSubtract( cg.predictedPlayerState.viewangles[YAW], es->angles[YAW] );
		angles[YAW] = es->angles[YAW] + ( want > SHIPGUN_YAW ? SHIPGUN_YAW : want < -SHIPGUN_YAW ? -SHIPGUN_YAW : want );
		want = AngleNormalize180( cg.predictedPlayerState.viewangles[PITCH] ) - 2;
		angles[PITCH] = want > SHIPGUN_DOWN ? SHIPGUN_DOWN : want < -SHIPGUN_UP ? -SHIPGUN_UP : want;
	}
	k = cg.frametime * 0.014f;
	if ( k > 1 ) {
		k = 1;
	}
	i = es->number;
	aim[i][0] = LerpAngle( aim[i][0], angles[PITCH], k );
	aim[i][1] = LerpAngle( aim[i][1], angles[YAW], k );
	VectorCopy( cent->lerpOrigin, base );
	VectorSet( angles, 0, aim[i][1], 0 );
	AngleVectors( angles, forward, right, NULL );
	VectorMA( base, -back, forward, base );
	Model( sh.carriage, base, angles, 1 );
	angles[PITCH] = aim[i][0];
	VectorCopy( base, at );
	at[2] += SHIPGUN_AXLE;
	memset( &re, 0, sizeof( re ) );
	re.hModel = sh.cannon;
	VectorCopy( at, re.origin );
	VectorCopy( at, re.oldorigin );
	VectorCopy( base, re.lightingOrigin );
	re.renderfx = RF_LIGHTING_ORIGIN | RF_NOSHADOW;
	AnglesToAxis( angles, re.axis );
	trap_R_AddRefEntityToScene( &re );
	if ( es->time2 ) {
		// the crew has lit it
		VectorMA( at, -24, re.axis[0], at );
		at[2] += 11;
		Sprite( sh.glow, at, 7 + random() * 6, rand() % 360, 1, 0.7f, 0.3f, 1 );
		trap_R_AddLightToScene( at, 90 + rand() % 40, 1, 0.6f, 0.2f );
		trap_S_AddLoopingSound( es->number, cent->lerpOrigin, vec3_origin, sh.fuse );
	}
}

void CG_ShipRope( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			end, home, d, hand, tail;
	float			f, t;
	int				age = cg.time - es->time, i;
	centity_t		*who;

	if ( bg_ships[es->generic1 & 1].state == SHIP_LOST ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, home );
	home[0] += ( SHIP_GAP - ROPE_HOME_X ) * ( es->generic1 ? 1 : -1 );
	home[2] = bg_ships[es->generic1 & 1].org[2] + ROPE_HOME_Z;
	if ( es->otherEntityNum < MAX_CLIENTS ) {
		who = &cg_entities[es->otherEntityNum];
		if ( es->otherEntityNum == cg.predictedPlayerState.clientNum ) {
			VectorCopy( cg.predictedPlayerState.origin, hand );
			if ( !cg.renderingThirdPerson ) {
				// just in front of your nose, or you'd look right along it
				VectorCopy( cg.refdef.vieworg, hand );
				VectorMA( hand, 15, cg.refdef.viewaxis[0], hand );
				VectorMA( hand, 7, cg.refdef.viewaxis[1], hand );
				hand[2] -= 6;
			}
		} else {
			VectorCopy( who->lerpOrigin, hand );
		}
		hand[2] += 14;
		Rope( cent->lerpOrigin, hand, 0, 1.3f );
		VectorSet( tail, hand[0], hand[1], hand[2] - 46 );
		Rope( hand, tail, 0, 1.3f );
		return;
	}
	VectorCopy( home, end );
	if ( age >= 0 && age < ROPE_BACK ) {
		// swings back
		t = age / (float)ROPE_BACK;
		f = 0.5f - 0.5f * cos( t * M_PI );
		for ( i = 0 ; i < 3 ; i++ ) {
			d[i] = es->origin2[i] + ( home[i] - es->origin2[i] ) * f - cent->lerpOrigin[i];
		}
		d[2] -= 240 * f * ( 1 - f );
		VectorNormalize( d );
		VectorMA( cent->lerpOrigin, ROPE_LENGTH, d, end );
	} else {
		end[0] += sin( cg.time * 0.0011f + es->number ) * 3;
		end[2] += sin( cg.time * 0.0017f + es->number ) * 1.5f;
	}
	Rope( cent->lerpOrigin, end, age < ROPE_BACK ? 0 : 7, 1.3f );
	VectorSet( tail, end[0], end[1], end[2] - 38 );
	Rope( end, tail, 0, 1.3f );
	Sprite( sh.puff, end, 3.4f, 0, 0.72f, 0.56f, 0.34f, 1 );		// a knot
	if ( age >= ROPE_BACK && Distance( end, cg.refdef.vieworg ) < 700 ) {
		// something you can use
		f = 0.35f + 0.2f * sin( cg.time * 0.004f );
		Sprite( sh.glow, end, 16, 0, 1.0f * f, 0.75f * f, 0.3f * f, 1 );
	}
}

void CG_Shark( centity_t *cent ) {
	vec3_t	angles;

	VectorCopy( cent->lerpAngles, angles );
	angles[YAW] += sin( cg.time * 0.011f + cent->currentState.number ) * 7;
	angles[ROLL] = 0;
	Model( sh.shark, cent->lerpOrigin, angles, 1.25f );
	if ( cent->lerpOrigin[2] > -26 && cg.time - cent->miscTime > 90 ) {
		vec3_t	at, v;

		cent->miscTime = cg.time;
		VectorSet( at, cent->lerpOrigin[0], cent->lerpOrigin[1], 3 );
		VectorSet( v, crandom() * 10, crandom() * 10, 4 );
		Puff( sh.puff, at, v, 7, 1, 1, 1, 0.5f, 700 );
	}
}

static void MuzzleOf( int clientNum, vec3_t out ) {
	if ( clientNum == cg.predictedPlayerState.clientNum && !cg.renderingThirdPerson ) {
		VectorCopy( cg.refdef.vieworg, out );
		VectorMA( out, 16, cg.refdef.viewaxis[0], out );
		VectorMA( out, -6, cg.refdef.viewaxis[1], out );
		VectorMA( out, -7, cg.refdef.viewaxis[2], out );
	} else if ( clientNum >= 0 && clientNum < MAX_CLIENTS ) {
		vec3_t	f, r;

		VectorCopy( cg_entities[clientNum].lerpOrigin, out );
		AngleVectors( cg_entities[clientNum].lerpAngles, f, r, NULL );
		VectorMA( out, 20, f, out );
		VectorMA( out, 6, r, out );
		out[2] += 16;
	}
}

// the harpoon when it's stuck, in wood or in somebody
void CG_HarpoonStuck( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			from, at, angles;

	MuzzleOf( es->otherEntityNum, from );
	VectorCopy( cent->lerpOrigin, at );
	if ( es->otherEntityNum2 < MAX_CLIENTS ) {
		if ( es->otherEntityNum2 == cg.predictedPlayerState.clientNum ) {
			VectorCopy( cg.predictedPlayerState.origin, at );
		} else {
			VectorCopy( cg_entities[es->otherEntityNum2].lerpOrigin, at );
		}
		at[2] += 6;
	}
	Rope( from, at, 0, 0.8f );
	VectorSubtract( at, from, angles );
	vectoangles( angles, angles );
	Model( sh.harpoon, at, angles, 1 );
	trap_S_AddLoopingSound( es->number, from, vec3_origin, sh.reel );
}

// qtrue = that was one of ours
qboolean CG_ShipMissile( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			v, angles, from, up;
	float			speed;

	if ( es->generic1 == MISSILE_BALL ) {
		VectorSet( angles, 0, cg.time % 360, 0 );
		Model( sh.ball, cent->lerpOrigin, angles, 1.25f );
		if ( cg.time - cent->trailTime > 22 ) {
			cent->trailTime = cg.time;
			VectorSet( v, crandom() * 8, crandom() * 8, 6 );
			Puff( sh.puff, cent->lerpOrigin, v, 9, 0.8f, 0.8f, 0.8f, 0.35f, 700 );
		}
		return qtrue;
	}
	if ( es->weapon == WP_HARPOON ) {
		vectoangles( es->pos.trDelta, angles );
		Model( sh.harpoon, cent->lerpOrigin, angles, 1 );
		MuzzleOf( es->otherEntityNum, from );
		Rope( from, cent->lerpOrigin, 0, 0.8f );
		return qtrue;
	}
	if ( es->weapon == WP_KEG ) {
		BG_EvaluateTrajectoryDelta( &es->pos, cg.time, v );
		speed = sqrt( v[0] * v[0] + v[1] * v[1] );
		// it rolls on its side
		cent->pe.barrelAngle += speed * cg.frametime * 0.001f * 7;
		if ( speed > 5 ) {
			cent->pe.barrelTime = atan2( v[1], v[0] ) * 180 / M_PI;
		}
		VectorSet( angles, cent->pe.barrelAngle, cent->pe.barrelTime, 90 );
		Model( sh.keg, cent->lerpOrigin, angles, 1.15f );
		VectorCopy( cent->lerpOrigin, up );
		up[2] += 11;
		speed = ( cg.time - es->time ) / (float)KEG_FUSE;
		Sprite( sh.glow, up, 6 + 9 * speed + random() * 6, rand() % 360, 1, 0.75f - 0.4f * speed, 0.3f, 1 );
		trap_R_AddLightToScene( up, 60 + 90 * speed + rand() % 30, 1, 0.6f, 0.2f );
		trap_S_AddLoopingSound( es->number, cent->lerpOrigin, vec3_origin, sh.fuse );
		if ( cg.time - cent->trailTime > 50 ) {
			cent->trailTime = cg.time;
			VectorSet( v, crandom() * 6, crandom() * 6, 20 );
			Puff( sh.puff, up, v, 4, 0.7f, 0.7f, 0.7f, 0.5f, 600 );
		}
		return qtrue;
	}
	return qfalse;
}

// ------------------------------------------------------------ bangs

static void Boom( vec3_t at, vec3_t dir, float size, float dark, int planks ) {
	vec3_t			v, p;
	int				i, k;
	localEntity_t	*le;

	for ( i = 0 ; i < 7 ; i++ ) {
		for ( k = 0 ; k < 3 ; k++ ) {
			v[k] = dir[k] * 40 + crandom() * size * 0.7f;
			p[k] = at[k] + dir[k] * 8 + crandom() * size * 0.25f;
		}
		v[2] += 24;
		Puff( sh.puff, p, v, size * ( 0.35f + 0.3f * random() ), dark, dark, dark, 0.75f, 900 + rand() % 900 );
	}
	VectorMA( at, 10, dir, p );
	le = CG_MakeExplosion( p, dir, cgs.media.dishFlashModel, cgs.media.rocketExplosionShader, 900, qtrue );
	le->light = size * 6;
	VectorSet( le->lightColor, 1, 0.7f, 0.3f );
	for ( i = 0 ; i < planks ; i++ ) {
		Junk( i % 3 ? sh.splinter : sh.plank, p, dir, 260, 1, 2200 );
	}
}

static void Splash( const vec3_t at, float size ) {
	vec3_t	v, p;
	int		i;

	for ( i = 0 ; i < 9 ; i++ ) {
		VectorSet( p, at[0] + crandom() * size * 0.3f, at[1] + crandom() * size * 0.3f, at[2] + 4 );
		VectorSet( v, crandom() * size * 0.6f, crandom() * size * 0.6f - 60, size * ( 0.8f + 1.4f * random() ) );
		Puff( i & 1 ? sh.splash : sh.puff, p, v, size * ( 0.25f + 0.25f * random() ), 0.92f, 0.97f, 1, 0.75f, 700 + rand() % 500 );
	}
}

// the same ways as in Weapon_Blunder_Fire
static void Blunder( const entityState_t *es ) {
	vec3_t		forward, right, up, from, to, d, start;
	int			i, k, seed = es->eventParm, pass;
	float		left, r, u;
	trace_t		tr;
	byte		c1[4], c2[4];

	VectorNormalize2( es->origin2, forward );
	PerpendicularVector( right, forward );
	CrossProduct( forward, right, up );
	MuzzleOf( es->otherEntityNum, start );
	for ( i = 0 ; i < 5 ; i++ ) {
		VectorScale( forward, 60 + 40 * i, d );
		VectorMA( start, 6 * i, forward, to );
		Puff( sh.puff, to, d, 9 + 3 * i, 0.75f, 0.72f, 0.68f, 0.45f, 700 + 120 * i );
	}
	for ( i = 0 ; i < BLUNDER_PELLETS ; i++ ) {
		r = Q_crandom( &seed ) * BLUNDER_SPREAD / 8192.0f;
		u = Q_crandom( &seed ) * BLUNDER_SPREAD / 8192.0f;
		VectorMA( forward, r, right, d );
		VectorMA( d, u, up, d );
		VectorNormalize( d );
		VectorCopy( es->pos.trBase, from );
		left = BLUNDER_RANGE;
		pass = es->otherEntityNum;
		for ( k = 0 ; k < 2 ; k++ ) {
			localEntity_t	*le;

			VectorMA( from, left, d, to );
			CG_Trace( &tr, from, NULL, NULL, to, pass, MASK_SHOT );
			// a streak
			Colour( c1, 1, 0.85f, 0.4f, 1 );
			Colour( c2, 1, 0.6f, 0.2f, 1 );
			le = CG_AllocLocalEntity();
			le->leType = LE_STREAK;
			le->startTime = cg.time;
			le->endTime = cg.time + 130 + 60 * k;
			if ( k ) {
				VectorCopy( from, le->pos.trBase );
			} else {
				VectorCopy( start, le->pos.trBase );
			}
			VectorCopy( tr.endpos, le->pos.trDelta );
			if ( tr.fraction == 1 || ( tr.surfaceFlags & SURF_NOIMPACT ) ) {
				break;
			}
			if ( tr.entityNum < MAX_CLIENTS ) {
				CG_Bleed( tr.endpos, tr.entityNum );
				break;
			}
			if ( i % 3 == 0 ) {
				CG_ImpactMark( cgs.media.bulletMarkShader, tr.endpos, tr.plane.normal, random() * 360, 1, 1, 1, 1, qfalse, 5, qfalse );
				if ( i % 6 == 0 ) {
					trap_S_StartSound( tr.endpos, ENTITYNUM_WORLD, CHAN_AUTO, sh.coin );
				}
			}
			Puff( sh.glow, tr.endpos, tr.plane.normal, 4, 1, 0.8f, 0.4f, 1, 160 );
			left *= 1 - tr.fraction;
			VectorMA( tr.endpos, 1, tr.plane.normal, from );
			VectorMA( d, -2 * DotProduct( d, tr.plane.normal ), tr.plane.normal, d );
			pass = ENTITYNUM_NONE;
		}
	}
}

// (from CG_AddLocalEntities)
void CG_ShipStreak( localEntity_t *le ) {
	float	f = ( le->endTime - cg.time ) / (float)( le->endTime - le->startTime );
	byte	a[4], b[4];

	Colour( a, 1 * f * 0.4f, 0.75f * f * 0.4f, 0.35f * f * 0.4f, 1 );
	Colour( b, f, 0.85f * f, 0.5f * f, 1 );
	Line( sh.glow, le->pos.trBase, le->pos.trDelta, 1.8f, 0.5f, 0.5f, a, b );
}

// qtrue = that was one of ours
qboolean CG_ShipEvent( centity_t *cent, int event, vec3_t position ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			dir, v, p;
	int				i;

	switch ( event ) {
	case EV_BLUNDER:
		Blunder( es );
		return qtrue;
	case EV_SHIPGUN_FIRE:
		ByteToDir( es->eventParm, dir );
		for ( i = 0 ; i < 14 ; i++ ) {
			VectorScale( dir, 30 + 22 * i, v );
			v[0] += crandom() * 24;
			v[1] += crandom() * 24 - 30;
			v[2] += crandom() * 18 + 12;
			VectorMA( position, 14 + i * 5, dir, p );
			Puff( sh.puff, p, v, 16 + i * 1.8f, 0.86f, 0.84f, 0.8f, 0.7f, 1200 + rand() % 1500 );
		}
		VectorMA( position, 24, dir, p );
		Puff( sh.glow, p, dir, 46, 1, 0.75f, 0.35f, 1, 160 );
		{
			localEntity_t	*le = CG_AllocLocalEntity();

			le->leType = LE_FADE_RGB;		// (just the light)
			le->startTime = cg.time;
			le->endTime = cg.time + 50;
			le->lifeRate = 1.0f / 50;
			le->refEntity.reType = RT_SPRITE;
			le->refEntity.radius = 60;
			le->refEntity.customShader = sh.glow;
			le->color[0] = 1;
			le->color[1] = 0.7f;
			le->color[2] = 0.3f;
			le->color[3] = 1;
			VectorCopy( p, le->refEntity.origin );
		}
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, sh.cannonShot );
		if ( Distance( position, cg.refdef.vieworg ) > 600 ) {
			trap_S_StartLocalSound( sh.cannonFar, CHAN_LOCAL_SOUND );
		}
		return qtrue;
	case EV_BALL_HIT:
		ByteToDir( es->eventParm, dir );
		if ( es->generic1 == 2 ) {
			Splash( position, 95 );
			trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, sh.splashSound );
		} else {
			Boom( position, dir, 46, 0.45f, 13 );
			trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, sh.crash );
			if ( !es->generic1 ) {
				CG_ShipMark( sh.ballhole, position, dir, random() * 360, 1, 1, 1, 1, qtrue, 22 );
			}
		}
		return qtrue;
	case EV_PANEL:
		VectorSet( dir, es->generic1 ? -1 : 1, 0, 0.2f );
		for ( i = 0 ; i < 18 ; i++ ) {
			VectorSet( p, position[0], position[1] + crandom() * 28, position[2] + crandom() * 26 );
			Junk( i % 3 ? sh.plank : sh.splinter, p, dir, 300, 1, 3000 );
		}
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, sh.crash );
		return qtrue;
	case EV_HARPOON_HIT:
		ByteToDir( es->eventParm, dir );
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, sh.stab );
		if ( !es->generic1 ) {
			for ( i = 0 ; i < 4 ; i++ ) {
				Junk( sh.splinter, position, dir, 130, 1, 1200 );
			}
		}
		return qtrue;
	case EV_KEG_BOUNCE:
		trap_S_StartSound( NULL, es->number, CHAN_AUTO, sh.kegBounce );
		return qtrue;
	case EV_KEG_BLAST:
		VectorSet( dir, 0, 0, 1 );
		Boom( position, dir, 74, 0.3f, 14 );
		Boom( position, dir, 40, 0.7f, 0 );
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.sfx_rockexp );
		VectorSet( p, position[0], position[1], position[2] - 8 );
		CG_ImpactMark( cgs.media.burnMarkShader, p, dir, random() * 360, 1, 1, 1, 1, qfalse, 60, qfalse );
		if ( position[2] < 12 && BG_ShipAt( position, 0 ) < 0 ) {
			Splash( position, 110 );
		}
		return qtrue;
	case EV_BITE:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, sh.bite );
		for ( i = 0 ; i < 6 ; i++ ) {
			VectorSet( v, crandom() * 30, crandom() * 30, 14 );
			VectorSet( p, position[0] + crandom() * 24, position[1] + crandom() * 24, 2 );
			Puff( sh.puff, p, v, 12, 0.6f, 0.03f, 0.02f, 0.7f, 1500 );
		}
		return qtrue;
	case EV_SHIP_DOWN:
		trap_S_StartLocalSound( sh.bell, CHAN_LOCAL_SOUND );
		VectorSet( p, es->generic1 ? SHIP_GAP : -SHIP_GAP, 0, 0 );
		trap_S_StartSound( p, ENTITYNUM_WORLD, CHAN_AUTO, sh.groan );
		return qtrue;
	case EV_SHIP_NEW:
		trap_S_StartLocalSound( sh.horn, CHAN_LOCAL_SOUND );
		return qtrue;
	}
	return qfalse;
}

// ------------------------------------------------------------ what sails past

static float Slide( float offset, float length ) {
	// (+ length / 2 .. - length / 2, at the speed of the sea)
	float	y = offset + ( cg.time % 3600000 ) * 0.001f * SAIL_SPEED;

	return length * 0.5f - ( y - length * floor( y / length ) );
}

static void Islands( void ) {
	static const struct {
		float	x, y, size, turn;
		int		model;
	} isles[] = {
		{ 4600, 800, 8, 40, 0 }, { -4300, 4200, 8, 130, 1 }, { 3900, 6200, 6.5f, 250, 3 }, { -5000, 8600, 9, 10, 2 },
		{ 4900, 11000, 9, 300, 1 }, { -3700, 12200, 5.5f, 77, 3 }, { -4700, 15500, 8, 200, 0 }, { 4300, 16000, 7, 160, 2 } };
	int		i;
	vec3_t	at, angles;
	float	f, size;

	for ( i = 0 ; i < ARRAY_LEN( isles ) ; i++ ) {
		VectorSet( at, isles[i].x, Slide( isles[i].y, 19000 ), 0 );
		f = ( 6000 - fabs( at[1] ) ) / 1500;
		if ( f <= 0.02f ) {
			continue;
		}
		if ( f > 1 ) {
			f = 1;
		}
		// far away it's small: they come up over the horizon
		size = isles[i].size * f * ( 2 - f );
		VectorSet( angles, 0, isles[i].turn, 0 );
		at[2] = -10 * f;
		Model( sh.isle[isles[i].model], at, angles, size );
	}
}

static void Driftwood( void ) {
	static const struct {
		float	x, y;
		int		model;
	} drift[] = { { 20, 0, 0 }, { -30, 1700, 1 }, { 760, 900, 1 }, { -820, 2600, 0 }, { 60, 3400, 1 }, { -1200, 4300, 1 }, { 1300, 5000, 0 }, { 10, 5600, 0 } };
	int		i;
	vec3_t	at, angles;
	float	f;

	for ( i = 0 ; i < ARRAY_LEN( drift ) ; i++ ) {
		VectorSet( at, drift[i].x, Slide( drift[i].y, 6800 ), 0 );
		f = cg.time * 0.0016f + i * 2;
		at[2] = sin( f ) * 3 - 3;
		if ( fabs( at[1] ) > 3000 ) {
			at[2] -= ( fabs( at[1] ) - 3000 ) * 0.1f;
		}
		VectorSet( angles, sin( f * 1.3f ) * 6, i * 47 + sin( f * 0.3f ) * 30, cos( f ) * 9 );
		Model( sh.drift[drift[i].model], at, angles, 1.3f );
	}
}

static void Gulls( void ) {
	int			i, k, s;
	vec3_t		at, mid, forward, right, tip, v;
	polyVert_t	q[4];
	float		a, r, flap;

	for ( i = 0 ; i < 7 ; i++ ) {
		a = cg.time * ( 0.00022f + 0.00003f * i ) + i * 1.9f;
		r = 420 + i * 130;
		VectorSet( mid, i & 1 ? 300 : -260, i * 160 - 480, 860 + i * 45 );
		VectorSet( at, mid[0] + r * cos( a ), mid[1] + r * sin( a ), mid[2] + 50 * sin( a * 2.3f ) );
		VectorSet( forward, -sin( a ), cos( a ), 0 );
		VectorSet( right, cos( a ), sin( a ), 0 );
		// a few beats, then it glides
		flap = sin( cg.time * 0.0009f + i * 2 ) > 0.1f ? sin( cg.time * 0.011f + i ) * 0.55f : 0.16f;
		for ( s = -1 ; s < 2 ; s += 2 ) {
			for ( k = 0 ; k < 3 ; k++ ) {
				tip[k] = right[k] * s * 34 * ( 1 - 0.3f * fabs( flap ) );
			}
			tip[2] += flap * 34 - s * 6;
			for ( k = 0 ; k < 4 ; k++ ) {
				VectorMA( at, k == 0 || k == 1 ? 17 : -17, forward, v );
				if ( k == 1 || k == 2 ) {
					VectorAdd( v, tip, v );
				}
				VectorCopy( v, q[k].xyz );
				q[k].st[0] = 0.5f + ( k == 1 || k == 2 ? 0.5f * s : 0 );
				q[k].st[1] = k > 1;
				q[k].modulate[0] = q[k].modulate[1] = q[k].modulate[2] = 240;
				q[k].modulate[3] = 255;
			}
			trap_R_AddPolyToScene( sh.gull, 4, q );
		}
	}
}

// the white water along a hull, and what it leaves behind
static void Foam( int ship ) {
	static const float	ys[] = { -712, -560, -400, -130, 130, 380, 520, 620, 690, 734 };
	vec3_t	a, b, c, d;
	byte	near[4], far[4], none[4];
	int		i, s;
	float	w1, w2, y, strong, mid = ship ? SHIP_GAP : -SHIP_GAP, along;

	strong = bg_ships[ship].org[2] < -SHIP_MAIN ? 1 - ( -SHIP_MAIN - bg_ships[ship].org[2] ) / 140 : 1;
	if ( bg_ships[ship].state == SHIP_LOST || strong <= 0 ) {
		return;
	}
	y = bg_ships[ship].org[1];
	Colour( far, 0.9f, 0.97f, 1, 0 );
	Colour( none, 0.9f, 0.97f, 1, 0 );
	for ( s = -1 ; s < 2 ; s += 2 ) {
		for ( i = 0 ; i < ARRAY_LEN( ys ) - 1 ; i++ ) {
			w1 = i == ARRAY_LEN( ys ) - 1 ? 8 : BG_ShipWidth( ys[i] ) + 19;
			w2 = i == ARRAY_LEN( ys ) - 2 ? 8 : BG_ShipWidth( ys[i + 1] ) + 19;
			along = 0.62f + 0.38f * i / ARRAY_LEN( ys );
			Colour( near, 0.95f, 1, 1, strong * along );
			VectorSet( a, mid + s * w1, y + ys[i], 1.2f );
			VectorSet( b, mid + s * w2, y + ys[i + 1], 1.2f );
			VectorSet( c, mid + s * ( w2 + 62 ), y + ys[i + 1] - 20, 0.8f );
			VectorSet( d, mid + s * ( w1 + 62 ), y + ys[i] - 20, 0.8f );
			Quad( sh.wake, a, b, c, d, ys[i] / 200, ys[i + 1] / 200, near, far );
		}
		// astern
		for ( i = 0 ; i < 4 ; i++ ) {
			w1 = 150 + i * 60;
			w2 = 150 + ( i + 1 ) * 60;
			Colour( near, 0.95f, 1, 1, strong * 0.6f * ( 1 - i / 4.0f ) );
			VectorSet( a, mid + s * w1, y - 712 - i * 420, 1.2f );
			VectorSet( b, mid + s * w2, y - 712 - ( i + 1 ) * 420, 1.2f );
			VectorSet( c, mid + s * w2 * 0.35f, y - 712 - ( i + 1 ) * 420, 0.8f );
			VectorSet( d, mid + s * w1 * 0.35f, y - 712 - i * 420, 0.8f );
			Quad( sh.wake, a, b, c, d, -i * 2.1f, -( i + 1 ) * 2.1f, near, none );
		}
	}
}

// a place on a ship, in its own numbers, to the world
static void OnShip( int ship, float x, float y, float z, vec3_t out ) {
	vec3_t	v;

	VectorSet( v, x, y, z );
	BG_FromShip( ship, v, out );
}

static void ShipSmoke( int ship ) {
	static int			next[2], spray[2];
	static const float	spots[5][3] = { { 90, 330, SHIP_GUN + 60 }, { 60, -100, SHIP_MAIN }, { -80, 250, SHIP_MAIN }, { 40, -480, SHIP_QUARTER }, { 0, 560, SHIP_FORE } };
	vec3_t	at, v;
	int		whole, i, n;

	if ( !hullNum[ship] || bg_ships[ship].state == SHIP_LOST ) {
		// bubbles, where it went
		if ( bg_ships[ship].state == SHIP_LOST && bg_ships[ship].org[2] > -900 && cg.time > spray[ship] ) {
			spray[ship] = cg.time + 45;
			OnShip( ship, crandom() * 170, crandom() * 640, 0, at );
			at[2] = 3;
			VectorSet( v, crandom() * 30, -40, 25 + rand() % 50 );
			Puff( rand() & 1 ? sh.splash : sh.puff, at, v, 14 + rand() % 22, 0.92f, 0.97f, 1, 0.7f, 900 );
		}
		return;
	}
	whole = cg_entities[hullNum[ship]].currentState.frame;
	// the bow in the waves
	if ( cg.time > spray[ship] && bg_ships[ship].org[2] > -SHIP_MAIN ) {
		spray[ship] = cg.time + 70 + rand() % 60;
		n = rand() & 1 ? 1 : -1;
		OnShip( ship, n * ( 20 + rand() % 60 ), 745 - rand() % 50, 0, at );
		at[2] = 3;
		VectorSet( v, ( ship ? -n : n ) * ( 40 + rand() % 50 ), -90, 60 + rand() % 60 );
		Puff( rand() & 1 ? sh.splash : sh.puff, at, v, 13 + rand() % 14, 0.94f, 0.98f, 1, 0.6f, 800 );
		if ( bg_ships[ship].state == SHIP_GOING ) {
			OnShip( ship, crandom() * 200, crandom() * 700, 0, at );
			at[2] = 3;
			VectorSet( v, crandom() * 30, -40, 40 + rand() % 60 );
			Puff( sh.splash, at, v, 18 + rand() % 20, 0.92f, 0.97f, 1, 0.7f, 900 );
		}
	}
	// what burns
	if ( whole >= 70 ) {
		return;
	}
	n = 1 + ( 70 - whole ) / 15;
	if ( n > 5 ) {
		n = 5;
	}
	for ( i = 0 ; i < n ; i++ ) {
		float	z = spots[i][2];

		OnShip( ship, spots[i][0], spots[i][1], z + 6, at );
		if ( at[2] < 8 ) {
			continue;		// out
		}
		if ( whole < 50 && i ) {
			// fire
			int		k;

			for ( k = 0 ; k < 4 ; k++ ) {
				float	f = ( cg.time + k * 170 + i * 90 ) % 680 / 680.0f;

				VectorSet( v, at[0] + sin( k * 2.1f + i ) * 13, at[1] + cos( k * 1.7f + i ) * 13 - f * 16, at[2] + f * 46 );
				Sprite( sh.glow, v, 20 * ( 1 - f ) + 5, k * 90, ( 1 - f ), 0.5f * ( 1 - f ) * ( 1 - f ), 0.1f * ( 1 - f ), 1 );
			}
			trap_R_AddLightToScene( at, 170 + rand() % 50, 1, 0.5f, 0.15f );
		}
	}
	if ( cg.time > next[ship] ) {
		next[ship] = cg.time + 260 / n;
		i = rand() % n;
		OnShip( ship, spots[i][0] + crandom() * 14, spots[i][1] + crandom() * 14, spots[i][2] + 14, at );
		if ( at[2] > 8 ) {
			float	g = whole < 50 ? 0.16f : 0.42f;

			VectorSet( v, crandom() * 12, -46 - rand() % 30, 60 + rand() % 40 );
			Puff( sh.puff, at, v, 20 + rand() % 16, g, g, g, 0.55f, 2600 + rand() % 1200 );
		}
	}
}

// the whole scene around you, every frame
void CG_AddShips( void ) {
	static int	nextGull, nextCreak;
	int			i;

	Islands();
	Driftwood();
	Gulls();
	for ( i = 0 ; i < 2 ; i++ ) {
		Foam( i );
		ShipSmoke( i );
	}
	Marks();
	trap_S_AddLoopingSound( ENTITYNUM_WORLD, cg.refdef.vieworg, vec3_origin, sh.sea );
	if ( cg.time > nextGull || cg.time < nextGull - 60000 ) {
		if ( nextGull ) {
			trap_S_StartLocalSound( sh.gullCry, CHAN_LOCAL_SOUND );
		}
		nextGull = cg.time + 9000 + rand() % 16000;
	}
	if ( cg.time > nextCreak || cg.time < nextCreak - 60000 ) {
		i = BG_ShipAt( cg.refdef.vieworg, 0 );
		if ( nextCreak && i >= 0 ) {
			trap_S_StartSound( cg.refdef.vieworg, ENTITYNUM_WORLD, CHAN_AUTO, bg_ships[i].org[2] < -60 ? sh.groan : sh.creak );
		}
		nextCreak = cg.time + 7000 + rand() % 11000;
	}
}

// the horizon leans a little. (Only sideways: you still hit what's in the middle)
float CG_ShipSway( void ) {
	if ( !cg_shipSway.value ) {
		return 0;
	}
	return cg_shipSway.value * ( sin( cg.time * 0.00085f ) + 0.4f * sin( cg.time * 0.0019f + 1 ) );
}

// ------------------------------------------------------------ on the screen

void CG_DrawShips( void ) {
	int			i, whole, w, state;
	float		x, colour[4], back[4];
	const char	*name;
	centity_t	*cent;
	static float	shown[2];

	VectorSet( back, 0, 0, 0 );
	back[3] = 0.45f;
	for ( i = 0 ; i < 2 ; i++ ) {
		if ( !hullNum[i] ) {
			continue;
		}
		cent = &cg_entities[hullNum[i]];
		whole = cent->currentState.frame;
		state = cent->currentState.weapon;
		shown[i] += ( whole - shown[i] ) * ( cg.frametime > 150 ? 1 : cg.frametime / 150.0f );
		name = shipNames[cent->currentState.otherEntityNum2 % ARRAY_LEN( shipNames )];
		x = i ? 332 : 188;
		CG_FillRect( x, 17, 120, 7, back );
		w = state == SHIP_AFLOAT ? shown[i] * 1.2f : 0;
		colour[0] = whole > 50 ? 0.85f : 0.95f;
		colour[1] = whole > 50 ? 0.72f : whole > 25 ? 0.45f : 0.12f;
		colour[2] = whole > 50 ? 0.4f : 0.1f;
		colour[3] = 0.85f;
		CG_FillRect( i ? x : x + 120 - w, 18, w, 5, colour );
		colour[0] = colour[1] = colour[2] = 1;
		colour[3] = BG_ShipAt( cg.refdef.vieworg, 0 ) == i ? 1 : 0.6f;
		if ( state == SHIP_GOING || state == SHIP_LOST ) {
			name = "SINKING";
			colour[1] = colour[2] = 0.35f;
			colour[3] = 0.6f + 0.4f * sin( cg.time * 0.008f );
		}
		w = CG_DrawStrlen( name ) * 7;
		CG_DrawStringExt( i ? x : x + 120 - w, 5, name, colour, qtrue, qtrue, 7, 10, 0 );
		if ( state == SHIP_COMING ) {
			CG_DrawStringExt( i ? x : x + 120 - 63, 26, "SAIL HO!", colour, qtrue, qtrue, 7, 9, 0 );
		}
	}
	if ( cg.snap->ps.stats[STAT_SHIPGUN] > 0 && cg.snap->ps.stats[STAT_HEALTH] > 0 ) {
		int		age;

		cent = &cg_entities[cg.snap->ps.stats[STAT_SHIPGUN] - 1];
		age = cg.time - cent->currentState.time;
		if ( age >= SHIPGUN_RELOAD ) {
			CG_DrawStringExt( 320 - 22 * 4, 300, "FIRE!  (attack button)", colorYellow, qfalse, qtrue, 8, 14, 0 );
		} else {
			CG_DrawStringExt( 320 - 7 * 4, 298, "Loading", colorWhite, qfalse, qtrue, 8, 14, 0 );
			CG_FillRect( 270, 316, 100, 5, back );
			VectorSet( colour, 0.9f, 0.7f, 0.3f );
			colour[3] = 0.9f;
			CG_FillRect( 270, 316, age * 100.0f / SHIPGUN_RELOAD, 5, colour );
		}
	} else if ( cg.snap->ps.stats[STAT_ROPE] > 0 && cg.snap->ps.stats[STAT_HEALTH] > 0 ) {
		CG_DrawStringExt( 320 - 15 * 4, 300, "JUMP to let go!", colorYellow, qfalse, qtrue, 8, 14, 0 );
	}
}
