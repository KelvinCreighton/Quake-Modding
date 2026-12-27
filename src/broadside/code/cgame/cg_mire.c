/*
broadside: The Hag's Mire: its night, the hut on its legs, the hands in the swamp, and its two guns (the voodoo doll and
the mirror shard). What they do: game/g_mire.c, game/g_voodoo.c
*/
#include "cg_ships.h"

static struct {
	qhandle_t	dome, moon, puff, glow, splash, smoke, thread, skin;
	qhandle_t	thigh, shin, foot, feather, hand, doll, dollHead, pin, shard;
	sfxHandle_t	loop, rise, step, sit, grab, throwPin, pinHit, stab, fling, slam, twist, mirror, glass, whisper;
} mv;

static float	mire;				// how much of it there is, 0 - 1
static int		hutNum;				// the entity
static float	stepWas[2];
static int		smokeNext, hints;
static struct {
	int			victim, kind, time, stabs, swung;
	vec3_t		dir;
} mine[MAX_CLIENTS];				// what happened to the doll in whose hand
static struct {
	vec3_t		at;
	int			time, who;
} hands[8];
static int		nextHands;

void CG_MireRegister( void ) {
	mv.dome = MODEL( "storm" );
	mv.moon = SHADER( "moon" );
	mv.puff = SHADER( "puff" );
	mv.glow = SHADER( "glow" );
	mv.splash = SHADER( "splash" );
	mv.smoke = SHADER( "puff" );
	mv.thread = SHADER( "thread" );
	mv.skin = SHADER( "mirrorskin" );
	mv.thigh = MODEL( "hutthigh" );
	mv.shin = MODEL( "hutshin" );
	mv.foot = MODEL( "hutfoot" );
	mv.feather = MODEL( "crowfeather" );
	mv.hand = MODEL( "deadhand" );
	mv.doll = MODEL( "doll" );
	mv.dollHead = MODEL( "dollhead" );
	mv.pin = MODEL( "voodoopin" );
	mv.shard = MODEL( "glassbit" );
	mv.loop = SOUND( "mire" );
	mv.rise = SOUND( "hutrise" );
	mv.step = SOUND( "hutstep" );
	mv.sit = SOUND( "hutsit" );
	mv.grab = SOUND( "deadgrab" );
	mv.throwPin = SOUND( "pinthrow" );
	mv.pinHit = SOUND( "pinhit" );
	mv.stab = SOUND( "dollstab" );
	mv.fling = SOUND( "dollfling" );
	mv.slam = SOUND( "bodyslam" );
	mv.twist = SOUND( "headtwist" );
	mv.mirror = SOUND( "mirrorgun" );
	mv.glass = SOUND( "glassbreak" );
	mv.whisper = SOUND( "ghostwail" );
	mire = 0;
	hutNum = smokeNext = hints = nextHands = 0;
	bg_sails = 0;
	memset( mine, 0, sizeof( mine ) );
	memset( hands, 0, sizeof( hands ) );
}

void CG_MireGunRegister( weaponInfo_t *w, int weaponNum ) {
	if ( weaponNum == WP_DOLL ) {
		w->flashSound[0] = SOUND( "pinthrow" );
	} else if ( weaponNum == WP_MIRROR ) {
		w->flashSound[0] = SOUND( "mirrorgun" );
	}
}

// ------------------------------------------------------------ the night

float CG_Mire( void ) {
	return mire;
}

qboolean CG_MireSound( void ) {
	if ( mire < 0.35f ) {
		return qfalse;
	}
	trap_S_AddLoopingSound( ENTITYNUM_WORLD, cg.refdef.vieworg, vec3_origin, mv.loop );
	return qtrue;
}

static void InMire( float x, float y, float z, vec3_t out ) {
	VectorSet( out, bg_ships[2].org[0] + x, bg_ships[2].org[1] + ISLE_Y + y, bg_ships[2].org[2] + z );
}

static float Same( int i ) {
	int		seed = i * 7919 + 17;

	Q_rand( &seed );
	return Q_random( &seed );
}

static void Night( void ) {
	refEntity_t	re;
	vec3_t		at;
	int			i;

	memset( &re, 0, sizeof( re ) );
	re.hModel = mv.dome;
	re.renderfx = RF_NOSHADOW;
	VectorSet( re.origin, cg.refdef.vieworg[0], cg.refdef.vieworg[1], 0 );
	VectorCopy( re.origin, re.oldorigin );
	AxisClear( re.axis );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorScale( re.axis[i], 10, re.axis[i] );
	}
	re.nonNormalizedAxes = qtrue;
	Colour( re.shaderRGBA, 0.13f, 0.24f, 0.17f, mire );
	trap_R_AddRefEntityToScene( &re );
	VectorCopy( cg.refdef.vieworg, at );
	at[0] -= 3550;
	at[1] += 1200;
	at[2] = 2100;
	Sprite( mv.moon, at, 760, 20, 0.95f * mire, mire, 0.88f * mire, 1 );
}

static void Mist( void ) {
	int		i;
	vec3_t	at;
	float	a, x, y;

	for ( i = 0 ; i < 24 ; i++ ) {
		x = -900 + 1800 * Same( i + 40 ) + 110 * sin( cg.time * 0.00011f + i );
		y = -1850 + 3700 * ( i + 0.5f ) / 24 + 130 * sin( cg.time * 0.00009f + i * 2 );
		InMire( x, y, 52 + 40 * Same( i + 80 ), at );
		a = ( Distance( at, cg.refdef.vieworg ) - 240 ) / 480;		// (never right in your face)
		a = a < 0 ? 0 : a > 1 ? 1 : a;
		if ( a > 0 ) {
			Sprite( mv.puff, at, 230 + 90 * Same( i ), i * 40 + cg.time * 0.003f, 0.27f, 0.45f, 0.34f, 0.40f * a * mire );
		}
	}
}

static void Lights( void ) {
	static const float	pond[5][2] = { { 400, 690 }, { -480, 640 }, { 470, -520 }, { -400, -400 }, { 400, 130 } };
	int		i;
	vec3_t	at;
	float	a, t = cg.time * 0.001f, x, y;

	for ( i = 0 ; i < 60 ; i++ ) {				// fireflies
		a = sin( t * ( 1.1f + Same( i ) ) + i * 1.7f );
		if ( a < 0.1f ) {
			continue;
		}
		x = -820 + 1640 * Same( i + 100 ) + 60 * sin( t * 0.43f + i );
		y = -1700 + 3400 * Same( i + 200 ) + 60 * cos( t * 0.37f + i * 2 );
		InMire( x, y, 75 + 130 * Same( i + 300 ) + 22 * sin( t * 0.8f + i ), at );
		if ( Distance( at, cg.refdef.vieworg ) < 1500 ) {
			Sprite( mv.glow, at, 7, 0, 0.75f * a * mire, 0.95f * a * mire, 0.25f * a * mire, 1 );
		}
	}
	for ( i = 0 ; i < 5 ; i++ ) {				// lights over the water that lead nowhere good
		a = 0.65f + 0.35f * sin( t * 3.1f + i * 2 );
		InMire( pond[i][0] + 75 * sin( t * 0.31f + i ), pond[i][1] + 75 * cos( t * 0.23f + i * 3 ), 46 + 12 * sin( t * 0.9f + i ), at );
		Sprite( mv.glow, at, 34 * a, 0, 0.25f * mire, 0.75f * mire, 0.85f * mire, 1 );
		Sprite( mv.glow, at, 12, 0, 0.7f * mire, mire, mire, 1 );
		trap_R_AddLightToScene( at, 130 * a, 0.2f, 0.6f, 0.7f );
	}
}

// ------------------------------------------------------------ the hut

void CG_HutIs( int num ) {
	hutNum = num;
}

// is it on its way? (then you stand on it, and not on the land)
qboolean CG_HutWalks( const entityState_t *es ) {
	return es->pos.trType == TR_LINEAR_STOP;
}

// a part of a leg from here to there. The models are 100 long
static void Limb( qhandle_t model, const vec3_t from, const vec3_t to, float thick, const vec3_t light ) {
	refEntity_t	re;
	vec3_t		d, angles;
	float		len;

	memset( &re, 0, sizeof( re ) );
	VectorSubtract( to, from, d );
	len = VectorLength( d );
	vectoangles( d, angles );
	AnglesToAxis( angles, re.axis );
	VectorScale( re.axis[0], len / 100, re.axis[0] );
	VectorScale( re.axis[1], thick, re.axis[1] );
	VectorScale( re.axis[2], thick, re.axis[2] );
	re.nonNormalizedAxes = qtrue;
	re.hModel = model;
	VectorCopy( from, re.origin );
	VectorCopy( from, re.oldorigin );
	VectorCopy( light, re.lightingOrigin );
	re.renderfx = RF_LIGHTING_ORIGIN | RF_NOSHADOW;
	Colour( re.shaderRGBA, 1, 1, 1, 1 );
	CG_AddLit( &re );
}

#define LEG_A		108.0f
#define LEG_B		112.0f
#define STRIDE		250.0f

static void HutLeg( const vec3_t base, int side, float lift, float gone, float dir, qboolean walks ) {
	vec3_t		hip, foot, knee, d, out, light, angles;
	float		s = side ? 1 : -1, cyc = 0, len, a, h, up = 0, rel = 0;

	VectorSet( hip, base[0] + s * 74, base[1], base[2] + 38 + lift );
	if ( walks ) {
		cyc = gone / STRIDE + ( side ? 0.5f : 0 );
		cyc -= (int)cyc;
		if ( cyc < 0.5f ) {
			rel = STRIDE * ( 0.25f - cyc );
		} else {
			rel = STRIDE * ( -0.25f + ( cyc - 0.5f ) );
			up = 58 * sin( ( cyc - 0.5f ) * 2 * M_PI );
		}
		// (you hear each foot come down)
		if ( stepWas[side] > cyc + 0.3f ) {
			VectorSet( foot, hip[0] + s * 26, hip[1] + dir * rel, base[2] + 46 );
			trap_S_StartSound( foot, ENTITYNUM_WORLD, CHAN_AUTO, mv.step );
			a = Distance( foot, cg.refdef.vieworg );
			if ( a < 700 ) {
				CG_StartShake( 1 - a / 700 );
			}
			VectorSet( d, 0, 0, 40 );
			Puff( mv.puff, foot, d, 50, 0.20f, 0.17f, 0.12f, 0.6f, 700 );
			Puff( mv.splash, foot, d, 34, 0.24f, 0.22f, 0.14f, 0.7f, 500 );
		}
		stepWas[side] = cyc;
	} else {
		stepWas[side] = 0;
	}
	h = lift / HUT_LIFT;
	VectorSet( foot, hip[0] + s * ( 96 - 70 * h ), hip[1] + dir * rel, base[2] + 43 + up );
	VectorSubtract( foot, hip, d );
	len = VectorLength( d );
	if ( len > LEG_A + LEG_B - 1 ) {
		len = LEG_A + LEG_B - 1;
	}
	// where its knee is: back as a bird's, and out when it sits
	a = ( LEG_A * LEG_A - LEG_B * LEG_B + len * len ) / ( 2 * len );
	h = sqrt( LEG_A * LEG_A - a * a );
	VectorNormalize( d );
	VectorSet( out, s * ( 0.85f - 0.4f * lift / HUT_LIFT ), -dir * 0.75f * lift / HUT_LIFT, 0.8f * ( 1 - lift / HUT_LIFT ) );
	VectorMA( out, -DotProduct( out, d ), d, out );
	VectorNormalize( out );
	VectorMA( hip, a, d, knee );
	VectorMA( knee, h, out, knee );
	VectorCopy( base, light );
	light[0] += s * 215;
	light[2] = base[2] + 80;
	Limb( mv.thigh, hip, knee, 1.05f, light );
	VectorCopy( foot, d );
	d[2] += 13;
	Limb( mv.shin, knee, d, 1.1f, light );
	VectorSet( angles, up > 0 ? 28 * up / 58 : 0, dir > 0 ? 90 : 270, 0 );
	Model( mv.foot, foot, angles, 1.1f );
}

static void Hut( void ) {
	centity_t	*cent = &cg_entities[hutNum];
	vec3_t		base, from, to, at, v;
	int			phase, start, msec;
	float		lift = 0, gone = 0, dir = -1;

	if ( !hutNum || !cent->currentValid || cent->currentState.eType != ET_MOVER || ( cent->currentState.generic1 & 15 ) != PART_HUT ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, base );
	base[1] += 135 + ISLE_Y;								// (HUT_SITES 0)
	lift = base[2] - bg_ships[2].org[2];
	base[2] -= lift;
	phase = BG_HutAt( cg.time, from, to, &start, &msec );
	if ( phase == HUT_WALKS ) {
		VectorSubtract( to, from, v );
		dir = v[1] > 0 ? 1 : -1;
		gone = VectorLength( v ) * ( cg.time - start ) / msec;
	}
	if ( lift < 0 ) {
		lift = 0;
	}
	HutLeg( base, 0, lift, gone, dir, phase == HUT_WALKS );
	HutLeg( base, 1, lift, gone, dir, phase == HUT_WALKS );
	// smoke from the chimney, green light from the windows
	if ( cg.time > smokeNext || smokeNext > cg.time + 1000 ) {
		smokeNext = cg.time + 170;
		VectorSet( at, base[0] - 84, base[1] + 78, base[2] + lift + 372 );
		VectorSet( v, 14 + crandom() * 6, crandom() * 9, 46 );
		Puff( mv.smoke, at, v, 17 + random() * 10, 0.30f, 0.52f, 0.30f, 0.4f, 2400 );
		VectorSet( at, base[0] + crandom() * 20, base[1] + crandom() * 20, base[2] + lift + 98 );
		VectorSet( v, crandom() * 5, crandom() * 5, 30 );
		Puff( mv.glow, at, v, 9, 0.20f, 0.55f, 0.12f, 1, 700 );
	}
	if ( phase != HUT_SITS ) {
		VectorSet( at, base[0], base[1], base[2] + lift + 20 );
		trap_R_AddLightToScene( at, 330, 0.3f, 0.75f, 0.25f );
	}
}

// ------------------------------------------------------------ hands in the water

static void Hands( void ) {
	int		i, k, age;
	vec3_t	at, angles;
	float	f, w;

	for ( i = 0 ; i < 8 ; i++ ) {
		age = cg.time - hands[i].time;
		if ( !hands[i].time || age < 0 || age > HANDS_HOLD + 350 ) {
			continue;
		}
		// up, holding on, down again
		f = age < 160 ? age / 160.0f : age > HANDS_HOLD ? 1 - ( age - HANDS_HOLD ) / 350.0f : 1;
		for ( k = 0 ; k < 4 ; k++ ) {
			w = k * M_PI / 2 + i + 0.5f;
			VectorSet( at, hands[i].at[0] + 21 * cos( w ), hands[i].at[1] + 21 * sin( w ), hands[i].at[2] - 46 + 40 * f + 3 * sin( cg.time * 0.017f + k * 2 ) );
			VectorSet( angles, 12 * f + 5 * sin( cg.time * 0.013f + k ), RAD2DEG( w ) + 180, 8 * sin( cg.time * 0.011f + k * 3 ) );
			Model( mv.hand, at, angles, 0.92f + 0.14f * ( k & 1 ) );
		}
	}
}

// ------------------------------------------------------------ the doll

static void Tint( refEntity_t *re, int client ) {
	clientInfo_t	*ci = &cgs.clientinfo[client];

	Colour( re->shaderRGBA, 0.25f + 0.75f * ci->color1[0], 0.25f + 0.75f * ci->color1[1], 0.25f + 0.75f * ci->color1[2], 1 );
}

static void Part( qhandle_t model, qhandle_t skin, const vec3_t at, vec3_t axis[3], float scale, int client, const vec3_t light, qboolean first ) {
	refEntity_t	re;
	int			i;

	memset( &re, 0, sizeof( re ) );
	re.hModel = model;
	re.customSkin = skin;
	re.renderfx = RF_NOSHADOW | RF_LIGHTING_ORIGIN | RF_MINLIGHT | ( first ? RF_DEPTHHACK | RF_FIRST_PERSON : 0 );
	VectorCopy( at, re.origin );
	VectorCopy( at, re.oldorigin );
	VectorCopy( light, re.lightingOrigin );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorScale( axis[i], scale, re.axis[i] );
	}
	re.nonNormalizedAxes = qtrue;
	Tint( &re, client );
	CG_AddLit( &re );
}

// it's them: their own head on a body of sacking. head = how far it's turned, 0 - 1. After that it's gone
static void Doll( int client, const vec3_t at, const vec3_t angles, float scale, int stabs, float head, const vec3_t light, qboolean first ) {
	static const float	pins[3][3] = { { 2, 1.4f, 1.6f }, { 2, -1.3f, -1.6f }, { 2, 0.6f, -3.2f } };
	clientInfo_t	*ci = &cgs.clientinfo[client];
	vec3_t			axis[3], p, a, turned[3];
	int				i, k;

	AnglesToAxis( angles, axis );
	Part( mv.doll, 0, at, axis, scale, client, light, first );
	for ( i = 0 ; i < stabs && i < 3 ; i++ ) {
		VectorCopy( at, p );
		for ( k = 0 ; k < 3 ; k++ ) {
			VectorMA( p, pins[i][k] * scale, axis[k], p );
		}
		VectorSet( a, angles[PITCH] + 14 - 12 * i, angles[YAW] + 180 + 24 * ( i - 1 ), 0 );
		AnglesToAxis( a, turned );
		VectorMA( p, -7 * scale, turned[0], p );
		Part( mv.pin, 0, p, turned, scale * 0.42f, client, light, first );
	}
	if ( head >= 1 ) {
		return;
	}
	VectorMA( at, ( 4.6f + 2.2f * head ) * scale, axis[2], p );
	VectorCopy( angles, a );
	a[YAW] += 540 * head;
	AnglesToAxis( a, turned );
	if ( ci->infoValid && ci->headModel ) {
		Part( ci->headModel, ci->headSkin, p, turned, scale * 0.8f, client, light, first );
	} else {
		VectorMA( p, 3.2f * scale, axis[2], p );
		Part( mv.dollHead, 0, p, turned, scale, client, light, first );
	}
}

static void Blood( const vec3_t at, float size, int num, float speed ) {
	int		i;
	vec3_t	v;

	for ( i = 0 ; i < num ; i++ ) {
		VectorSet( v, crandom() * speed, crandom() * speed, speed * 0.4f + crandom() * speed );
		Puff( mv.splash, at, v, size * ( 0.6f + 0.8f * random() ), 0.50f + 0.2f * random(), 0.01f, 0.01f, 0.95f, 300 + rand() % 350 );
	}
}

// a drop close to your eye: it stays as small as it is
static void Drop( const vec3_t at, const vec3_t v, float size, int msec ) {
	localEntity_t	*le = CG_SmokePuff( at, v, size, 0.55f, 0.01f, 0.01f, 1, msec, cg.time, 0, LEF_PUFF_DONT_SCALE, mv.splash );

	le->refEntity.rotation = rand() % 360;
}

static qboolean Holds( int i, int *victim ) {
	centity_t	*cent = &cg_entities[i];

	if ( i == cg.snap->ps.clientNum ) {
		*victim = cg.snap->ps.generic1 - 1;
		return BG_HasDoll( &cg.snap->ps ) && cg.snap->ps.stats[STAT_HEALTH] > 0 && *victim < MAX_CLIENTS;
	}
	*victim = cent->currentState.generic1 - 1;
	return cent->currentValid && cent->currentState.eType == ET_PLAYER && cent->currentState.weapon == WP_DOLL && cent->currentState.generic1 && !( cent->currentState.eFlags & EF_DEAD ) && *victim < MAX_CLIENTS;
}

static void ChestOf( int i, vec3_t out ) {
	if ( i == cg.snap->ps.clientNum ) {
		if ( cg.renderingThirdPerson ) {
			VectorCopy( cg.predictedPlayerState.origin, out );
			out[2] += 8;
		} else {
			VectorMA( cg.refdef.vieworg, 17, cg.refdef.viewaxis[0], out );
			VectorMA( out, -11, cg.refdef.viewaxis[2], out );
		}
	} else {
		VectorCopy( cg_entities[i].lerpOrigin, out );
		out[2] += 8;
	}
}

// a red thread, that beats like a heart
static void Thread( const vec3_t from, const vec3_t to ) {
	vec3_t	p[13], d, side, up;
	byte	c[4], glow[4];
	int		i;
	float	len, t, near, beat = 0.5f + 0.5f * sin( cg.time * 0.013f );

	VectorSubtract( to, from, d );
	len = VectorNormalize( d );
	PerpendicularVector( side, d );
	CrossProduct( d, side, up );
	for ( i = 0 ; i < 13 ; i++ ) {
		t = i / 12.0f;
		VectorMA( from, len * t, d, p[i] );
		VectorMA( p[i], sin( t * M_PI ) * 7 * sin( cg.time * 0.009f + t * 9 ), side, p[i] );
		VectorMA( p[i], sin( t * M_PI ) * 7 * cos( cg.time * 0.011f + t * 7 ), up, p[i] );
	}
	Colour( c, 0.85f, 0.02f, 0.03f, 0.95f );
	Colour( glow, 0.8f, 0, 0.02f, 0.16f + 0.22f * beat );
	for ( i = 0 ; i < 12 ; i++ ) {
		near = Distance( p[i], cg.refdef.vieworg ) / 160;		// (as thin close to your eye as it is far away)
		near = near < 0.03f ? 0.03f : near > 1 ? 1 : near;
		Line( mv.thread, p[i], p[i + 1], ( 1.9f + 1.5f * beat ) * near, 0, 1, glow, glow );
		Line( mv.thread, p[i], p[i + 1], 0.55f * near, 0, 1, c, c );
	}
}

static void Dolls( void ) {
	int			i, victim, age;
	vec3_t		at, angles, light, chest, v, axis[3];
	qboolean	me, holds;
	float		scale, head, t;

	for ( i = 0 ; i < MAX_CLIENTS ; i++ ) {
		holds = Holds( i, &victim );
		age = cg.time - mine[i].time;
		if ( mine[i].time && ( age < 0 || age > 1500 ) && !holds ) {
			mine[i].time = 0;
		}
		if ( !holds && !mine[i].time ) {
			continue;
		}
		if ( holds ) {
			if ( mine[i].victim != victim ) {
				memset( &mine[i], 0, sizeof( mine[i] ) );	// (we came in late)
				mine[i].victim = victim;
			}
		} else {
			victim = mine[i].victim;
			if ( mine[i].kind < DOLL_THROWN ) {
				continue;
			}
		}
		me = i == cg.snap->ps.clientNum && !cg.renderingThirdPerson;
		if ( !me && !cg_entities[i].currentValid && i != cg.snap->ps.clientNum ) {
			continue;
		}
		if ( me ) {
			VectorMA( cg.refdef.vieworg, 15, cg.refdef.viewaxis[0], at );
			VectorMA( at, 6.2f, cg.refdef.viewaxis[1], at );
			VectorMA( at, -3.6f, cg.refdef.viewaxis[2], at );
			scale = 0.33f;
			VectorCopy( cg.refdefViewAngles, angles );
			angles[PITCH] = -angles[PITCH];
			angles[YAW] += 198;
			angles[ROLL] = 0;
		} else {
			centity_t	*cent = i == cg.snap->ps.clientNum ? &cg.predictedPlayerEntity : &cg_entities[i];

			AngleVectors( cent->lerpAngles, axis[0], axis[1], axis[2] );
			VectorMA( cent->lerpOrigin, 21, axis[0], at );
			VectorMA( at, -9, axis[1], at );
			at[2] += 15;
			scale = 0.75f;
			VectorCopy( cent->lerpAngles, angles );
			angles[PITCH] = 0;
			angles[YAW] += 200;
		}
		if ( me ) {
			VectorCopy( cg.refdef.vieworg, light );
		} else {
			VectorCopy( at, light );
		}
		head = 0;
		if ( holds ) {
			// it hangs there and kicks. Harder when it's hurt
			t = age < 350 && mine[i].kind == DOLL_STAB ? 1 - age / 350.0f : 0;
			angles[ROLL] = 5 * sin( cg.time * 0.006f ) + 26 * t * sin( cg.time * 0.06f );
			angles[PITCH] += 14 * t * cos( cg.time * 0.05f );
			t = cg.time - mine[i].swung < 330 && mine[i].swung ? 1 - ( cg.time - mine[i].swung ) / 330.0f : 0;
			angles[ROLL] += 75 * t * sin( cg.time * 0.045f );
			VectorMA( at, scale * 7 * t * sin( cg.time * 0.05f ), cg.refdef.viewaxis[1], at );
			VectorMA( at, scale * 5 * t * cos( cg.time * 0.04f ), cg.refdef.viewaxis[2], at );
		} else if ( mine[i].kind == DOLL_THROWN ) {
			if ( age > 500 ) {
				continue;
			}
			VectorMA( at, age * 0.9f, mine[i].dir, at );
			at[2] += age * 0.12f - age * age * 0.0004f;
			angles[PITCH] += age * 1.3f;
			angles[ROLL] = age * 0.9f;
			scale *= 1 + age * 0.003f;
		} else if ( mine[i].kind == DOLL_TWIST ) {
			if ( age > 1300 ) {
				continue;
			}
			head = age / 380.0f;
			if ( age < 380 ) {
				angles[ROLL] = 8 * sin( cg.time * 0.08f );
			} else {
				// the head goes its own way, and it spouts
				vec3_t	p, turned[3], a;

				AnglesToAxis( angles, axis );
				VectorMA( at, 6 * scale, axis[2], p );
				if ( rand() % 2 ) {
					VectorScale( axis[2], me ? 34 : 60, v );
					v[0] += crandom() * 14;
					v[1] += crandom() * 14;
					Drop( p, v, me ? 1.1f : 4, 420 );
				}
				t = ( age - 380 ) * 0.001f;
				VectorMA( p, ( me ? 16 : 50 ) * t, axis[1], p );
				p[2] += ( me ? 26 : 90 ) * t - ( me ? 60 : 200 ) * t * t;
				VectorSet( a, angles[PITCH] + t * 500, angles[YAW] + t * 300, t * 700 );
				AnglesToAxis( a, turned );
				if ( cgs.clientinfo[victim].infoValid && cgs.clientinfo[victim].headModel ) {
					Part( cgs.clientinfo[victim].headModel, cgs.clientinfo[victim].headSkin, p, turned, scale * 0.8f, victim, light, me );
				} else {
					Part( mv.dollHead, 0, p, turned, scale, victim, light, me );
				}
			}
		} else if ( mine[i].kind == DOLL_ENDS ) {
			// straw and rags
			if ( age > 420 ) {
				continue;
			}
			scale *= 1 - age / 420.0f;
			at[2] -= age * age * ( me ? 0.00008f : 0.0002f );
			angles[ROLL] = age * 0.4f;
		}
		Doll( victim, at, angles, scale, mine[i].stabs, head, light, me );
		if ( !holds ) {
			continue;
		}
		if ( cg_entities[victim].currentValid || victim == cg.snap->ps.clientNum ) {
			ChestOf( victim, chest );
			Thread( at, chest );
			if ( victim != cg.snap->ps.clientNum || cg.renderingThirdPerson ) {
				t = 0.5f + 0.5f * sin( cg.time * 0.013f );
				Sprite( mv.glow, chest, 20 + 13 * t, 0, 0.55f + 0.35f * t, 0.02f, 0.03f, 1 );
			}
			if ( victim == cg.snap->ps.clientNum ) {
				trap_S_AddLoopingSound( ENTITYNUM_WORLD, cg.refdef.vieworg, vec3_origin, mv.whisper );
			}
		}
		if ( mine[i].stabs && cg.time - cg_entities[victim].trailTime > 90 && victim != cg.snap->ps.clientNum && cg_entities[victim].currentValid ) {
			cg_entities[victim].trailTime = cg.time;
			ChestOf( victim, chest );
			Blood( chest, 5, mine[i].stabs, 60 );
		}
	}
}

// your hand with the needle goes to the doll (from CG_PirateGunSwing). f = 0 - 1 - 0
void CG_NeedleHand( const playerState_t *ps, refEntity_t *hand, float f ) {
	if ( ps->weapon == WP_DOLL && BG_HasDoll( ps ) ) {
		VectorMA( hand->origin, 5 * f, cg.refdef.viewaxis[0], hand->origin );
		VectorMA( hand->origin, 8.5f * f, cg.refdef.viewaxis[1], hand->origin );
		VectorMA( hand->origin, 2.5f * f, cg.refdef.viewaxis[2], hand->origin );
	}
}

// what it can do, small, the first times (from CG_DrawDeck)
void CG_DrawMire( void ) {
	static int	was;
	const char	*text = "Fire stabs it. Swing the mouse hard to shake it. The right mouse button throws it";

	if ( !BG_HasDoll( &cg.snap->ps ) || cg.snap->ps.stats[STAT_HEALTH] <= 0 ) {
		was = 0;
		return;
	}
	if ( !was ) {
		was = cg.time;
		hints++;
	}
	if ( hints <= 3 && cg.time - was < 4000 ) {
		CG_DrawStringExt( 320 - CG_DrawStrlen( text ) * 3, 330, text, colorYellow, qtrue, qtrue, 6, 11, 0 );
	}
}

// ------------------------------------------------------------ the mirror

void CG_Copy( centity_t *cent ) {
	if ( cent->currentState.clientNum < 0 || cent->currentState.clientNum >= MAX_CLIENTS ) {
		return;
	}
	CG_Player( cent );
	if ( cg.time - cent->currentState.time > MIRROR_LASTS - 1500 && rand() % 4 == 0 ) {
		vec3_t	at, v;

		VectorSet( at, cent->lerpOrigin[0] + crandom() * 14, cent->lerpOrigin[1] + crandom() * 14, cent->lerpOrigin[2] + crandom() * 26 );
		VectorSet( v, 0, 0, 12 );
		Puff( mv.glow, at, v, 9, 0.5f, 0.7f, 0.9f, 1, 300 );
	}
}

// (from CG_AddRefEntityWithPowerups) its owner sees well that it's glass. The others, if they look twice
void CG_CopyShines( refEntity_t *ent, const entityState_t *es ) {
	float	f = es->clientNum == cg.snap->ps.clientNum ? 0.30f : 0.13f + 0.10f * sin( cg.time * 0.004f + es->number );

	if ( cg.time - es->time < 500 ) {
		f = 1;
	}
	ent->customShader = mv.skin;
	Colour( ent->shaderRGBA, f, f, f, 1 );
	trap_R_AddRefEntityToScene( ent );
}

static void Shards( const vec3_t at, int num, float speed ) {
	int		i;
	vec3_t	p, up;

	VectorSet( up, 0, 0, 0.7f );
	for ( i = 0 ; i < num ; i++ ) {
		VectorSet( p, at[0] + crandom() * 12, at[1] + crandom() * 12, at[2] + crandom() * 26 );
		Junk( mv.shard, p, up, speed, 0.5f + random(), 1800 );
	}
}

// ------------------------------------------------------------

qboolean CG_MireMissile( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			angles, tail, d;
	byte			c[4], none[4];

	if ( es->weapon != WP_DOLL ) {
		return qfalse;
	}
	vectoangles( es->pos.trDelta, angles );
	angles[ROLL] = cg.time * 0.9f;
	Model( mv.pin, cent->lerpOrigin, angles, 0.8f );
	VectorCopy( es->pos.trDelta, d );
	VectorNormalize( d );
	VectorMA( cent->lerpOrigin, -90, d, tail );
	Colour( c, 0.85f, 0.03f, 0.03f, 0.8f );
	Colour( none, 0.85f, 0.03f, 0.03f, 0 );
	Line( mv.thread, cent->lerpOrigin, tail, 0.7f, 0, 1, c, none );
	return qtrue;
}

static void DollEvents( const entityState_t *es, const vec3_t position ) {
	int			owner = es->otherEntityNum & ( MAX_CLIENTS - 1 ), who = es->otherEntityNum2 & ( MAX_CLIENTS - 1 ), i;
	vec3_t		at, v, hand;
	qboolean	mine_ = owner == cg.snap->ps.clientNum, me = who == cg.snap->ps.clientNum;

	VectorCopy( position, at );
	at[2] += 8;
	if ( es->generic1 == DOLL_BOUND ) {
		memset( &mine[owner], 0, sizeof( mine[owner] ) );
		mine[owner].victim = who;
	}
	if ( es->generic1 == DOLL_SWUNG ) {
		mine[owner].swung = cg.time;
	} else if ( es->generic1 != DOLL_SLAM ) {
		mine[owner].victim = who;
		mine[owner].kind = es->generic1;
		mine[owner].time = cg.time;
	}
	CG_ShipHand( owner, hand );
	switch ( es->generic1 ) {
	case DOLL_BOUND:
		trap_S_StartSound( (float *)at, ENTITYNUM_WORLD, CHAN_AUTO, mv.pinHit );
		if ( mine_ ) {
			trap_S_StartLocalSound( mv.pinHit, CHAN_LOCAL_SOUND );
		}
		CG_GoreHit( at, who );
		break;
	case DOLL_STAB:
		mine[owner].stabs++;
		trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, mv.stab );
		if ( mine_ ) {
			trap_S_StartLocalSound( mv.stab, CHAN_LOCAL_SOUND );
			// it bleeds in your hand as well
			VectorMA( cg.refdef.vieworg, 14, cg.refdef.viewaxis[0], v );
			VectorMA( v, 5.7f, cg.refdef.viewaxis[1], v );
			VectorMA( v, -3.4f, cg.refdef.viewaxis[2], v );
			for ( i = 0 ; i < 12 ; i++ ) {
				VectorSet( hand, crandom() * 15, crandom() * 15, 6 + crandom() * 15 );
				Drop( v, hand, 0.5f + 0.7f * random(), 300 + rand() % 300 );
			}
		}
		if ( me ) {
			CG_StartShake( 1 );
		}
		for ( i = 0 ; i < 4 ; i++ ) {
			VectorSet( v, at[0] + crandom() * 9, at[1] + crandom() * 9, at[2] + crandom() * 14 );
			CG_GoreHit( v, who );
		}
		Blood( at, 13, 16, 190 );
		break;
	case DOLL_SWUNG:
		trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, mv.fling );
		if ( mine_ ) {
			trap_S_StartLocalSound( mv.throwPin, CHAN_LOCAL_SOUND );
		}
		break;
	case DOLL_SLAM:
		trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, mv.slam );
		if ( mine_ ) {
			trap_S_StartLocalSound( mv.slam, CHAN_LOCAL_SOUND );
		}
		if ( me ) {
			CG_StartShake( 1 );
		}
		for ( i = 0 ; i < 3 ; i++ ) {
			VectorSet( v, at[0] + crandom() * 12, at[1] + crandom() * 12, at[2] + crandom() * 20 );
			CG_GoreHit( v, who );
		}
		Blood( at, 11, 10, 150 );
		VectorSet( v, 0, 0, 20 );
		Puff( mv.puff, at, v, 34, 0.5f, 0.45f, 0.4f, 0.5f, 500 );
		break;
	case DOLL_THROWN:
		trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, mv.fling );
		if ( mine_ ) {
			trap_S_StartLocalSound( mv.fling, CHAN_LOCAL_SOUND );
			VectorCopy( cg.refdef.viewaxis[0], mine[owner].dir );
		} else {
			AngleVectors( cg_entities[owner].lerpAngles, mine[owner].dir, NULL, NULL );
		}
		break;
	case DOLL_TWIST:
		trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, mv.twist );
		if ( mine_ ) {
			trap_S_StartLocalSound( mv.twist, CHAN_LOCAL_SOUND );
		}
		at[2] += 16;
		Blood( at, 15, 26, 240 );
		break;
	}
}

qboolean CG_MireEvent( centity_t *cent, int event, vec3_t position ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			at, v;
	int				i;

	switch ( event ) {
	case EV_HUT:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, es->generic1 == HUT_RISES ? mv.rise : mv.sit );
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, es->generic1 == HUT_RISES ? mv.rise : mv.sit );
		if ( es->generic1 != HUT_RISES && Distance( position, cg.refdef.vieworg ) < 900 ) {
			CG_StartShake( 1 - Distance( position, cg.refdef.vieworg ) / 900 );
		}
		for ( i = 0 ; i < 22 ; i++ ) {
			VectorSet( v, cos( i * 0.2856f ), sin( i * 0.2856f ), 0 );
			VectorMA( position, 150, v, at );
			VectorScale( v, 90 + rand() % 60, v );
			v[2] = 26 + rand() % 30;
			Puff( mv.puff, at, v, 40 + rand() % 26, 0.22f, 0.20f, 0.14f, 0.55f, 900 + rand() % 600 );
			if ( i % 2 ) {
				v[2] = 120 + rand() % 140;
				Puff( mv.splash, at, v, 9 + rand() % 9, 0.22f, 0.19f, 0.12f, 0.9f, 700 );
			}
		}
		return qtrue;
	case EV_HANDS:
		VectorCopy( position, hands[nextHands].at );
		hands[nextHands].time = cg.time;
		hands[nextHands].who = es->otherEntityNum;
		nextHands = ( nextHands + 1 ) % 8;
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, mv.grab );
		for ( i = 0 ; i < 14 ; i++ ) {
			VectorSet( at, position[0] + crandom() * 24, position[1] + crandom() * 24, position[2] + 24 );
			VectorSet( v, crandom() * 70, crandom() * 70, 70 + random() * 110 );
			Puff( mv.splash, at, v, 8 + rand() % 9, 0.26f, 0.34f, 0.16f, 0.9f, 500 + rand() % 300 );
		}
		return qtrue;
	case EV_DOLL:
		DollEvents( es, position );
		return qtrue;
	case EV_MIRROR:
		if ( es->generic1 == MIRROR_COMES ) {
			for ( i = 0 ; i < 12 ; i++ ) {
				VectorSet( at, position[0] + crandom() * 18, position[1] + crandom() * 18, position[2] + crandom() * 28 );
				VectorSet( v, crandom() * 40, crandom() * 40, crandom() * 40 );
				Puff( mv.glow, at, v, 13, 0.5f, 0.75f, 1, 1, 450 );
			}
			return qtrue;
		}
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, mv.glass );
		Shards( position, es->generic1 == MIRROR_BREAKS ? 26 : es->generic1 == MIRROR_CUTS ? 12 : 9, es->generic1 == MIRROR_ENDS ? 110 : 330 );
		if ( es->generic1 == MIRROR_CUTS ) {
			VectorCopy( position, at );
			at[2] += 8;
			for ( i = 0 ; i < 4 ; i++ ) {
				VectorSet( v, at[0] + crandom() * 10, at[1] + crandom() * 10, at[2] + crandom() * 16 );
				CG_GoreHit( v, es->otherEntityNum & ( MAX_CLIENTS - 1 ) );
			}
			Blood( at, 13, 14, 200 );
			if ( es->otherEntityNum == cg.snap->ps.clientNum ) {
				trap_S_StartLocalSound( mv.glass, CHAN_LOCAL_SOUND );
				CG_StartShake( 1 );
			}
		} else {
			for ( i = 0 ; i < 8 ; i++ ) {
				VectorSet( v, crandom() * 120, crandom() * 120, crandom() * 120 );
				Puff( mv.glow, position, v, 14, 0.5f, 0.75f, 1, 1, 380 );
			}
		}
		return qtrue;
	}
	return qfalse;
}

// each picture (from CG_AddShips)
void CG_AddMire( void ) {
	mire = 0;
	if ( bg_land == LAND_MIRE && bg_ships[2].state != SHIP_LOST ) {
		mire = ( 6400 - fabs( bg_ships[2].org[1] + ISLE_Y ) ) / 3200;
		mire = mire < 0 ? 0 : mire > 1 ? 1 : mire;
	}
	if ( mire > 0 ) {
		Night();
		Mist();
		Lights();
		Hut();
		Hands();
	}
	Dolls();
}
