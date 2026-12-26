// slagworks: what the slag MIRV and the magnet gun look like (game/g_slagguns.c),
// and the ladles (game/g_foundry.c)

#include "cg_local.h"

static qhandle_t	globShader, puddleShader, crustShader, magnetBeamShader, magnetGlowShader;
static qhandle_t	bodyShader, hotGunShader, magnetGunShader, burnMark;
static sfxHandle_t	sizzleSound[2];

static int			flameTime[MAX_CLIENTS];
static float		puddleRadius[MAX_GENTITIES];
static int			puddleSeen[MAX_GENTITIES];

// from CG_RegisterWeapon
void CG_RegisterSlagGun( weaponInfo_t *w, int weaponNum ) {
	globShader = trap_R_RegisterShader( "slagworks/glob" );
	magnetGlowShader = trap_R_RegisterShader( "slagworks/magnetGlow" );
	if ( weaponNum == WP_MOLTEN ) {
		puddleShader = trap_R_RegisterShader( "slagworks/puddle" );
		crustShader = trap_R_RegisterShader( "slagworks/crust" );
		hotGunShader = trap_R_RegisterShader( "slagworks/hotGun" );
		burnMark = trap_R_RegisterShader( "gfx/damage/burn_med_mrk" );
		sizzleSound[0] = trap_S_RegisterSound( "sound/slagworks/sizzle1.wav", qfalse );
		sizzleSound[1] = trap_S_RegisterSound( "sound/slagworks/sizzle2.wav", qfalse );
		w->flashSound[0] = trap_S_RegisterSound( "sound/weapons/rocket/rocklf1a.wav", qfalse );
		VectorSet( w->flashDlightColor, 1, 0.4f, 0 );
		w->missileModel = trap_R_RegisterModel( "models/ammo/rocket/rocket.md3" );
		w->missileSound = trap_S_RegisterSound( "sound/weapons/rocket/rockfly.wav", qfalse );
		cgs.media.rocketExplosionShader = trap_R_RegisterShader( "rocketExplosion" );
		trap_S_RegisterSound( "sound/weapons/rocket/rocklx1a.wav", qfalse );
	} else {
		magnetBeamShader = trap_R_RegisterShader( "slagworks/magnetBeam" );
		magnetGunShader = trap_R_RegisterShader( "slagworks/magnetGun" );
		w->firingSound = trap_S_RegisterSound( "sound/slagworks/magnet.wav", qfalse );
		VectorSet( w->flashDlightColor, 0.05f, 0.1f, 0.18f );
	}
}

// a second layer over Quake 3's gun, so that you can tell which it is
void CG_SlagGunGlow( const refEntity_t *gun, int weaponNum ) {
	refEntity_t	re;

	if ( weaponNum != WP_MOLTEN && weaponNum != WP_MAGNET && weaponNum != WP_SMOKE ) {
		return;
	}
	re = *gun;
	re.customShader = weaponNum == WP_MOLTEN ? hotGunShader : weaponNum == WP_MAGNET ? magnetGunShader : cgs.media.smokeGunShader;
	trap_R_AddRefEntityToScene( &re );
}

qhandle_t CG_SlagGunFlash( int weaponNum ) {
	return weaponNum == WP_MOLTEN ? globShader : weaponNum == WP_MAGNET ? magnetGlowShader : 0;
}

static void CG_Sprite( const vec3_t org, float radius, float rotation, qhandle_t shader, float alpha ) {
	refEntity_t	re;

	memset( &re, 0, sizeof( re ) );
	re.reType = RT_SPRITE;
	VectorCopy( org, re.origin );
	re.radius = radius;
	re.rotation = rotation;
	re.customShader = shader;
	re.shaderRGBA[0] = re.shaderRGBA[1] = re.shaderRGBA[2] = 255;
	re.shaderRGBA[3] = 255 * alpha;
	trap_R_AddRefEntityToScene( &re );
}

// ------------------------------------------------------------ the slag MIRV

// (no light: it would blind you, and the globs have some)
void CG_SlagGunFlashSprite( const vec3_t origin, qhandle_t shader ) {
	if ( shader == magnetGlowShader && Distance( origin, cg.refdef.vieworg ) < 50 ) {
		return;
	}
	CG_Sprite( origin, 2.5f + random() * 1.5f, rand() % 360, shader, 0.7f );
}

// a glob in the air: a hot blob, and the drops behind it
void CG_Glob( centity_t *cent ) {
	vec3_t	dir, p;
	int		i;
	float	near;

	BG_EvaluateTrajectoryDelta( &cent->currentState.pos, cg.time, dir );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorMA( cent->lerpOrigin, -0.013f * i, dir, p );
		// (small as long as it's right in front of your eyes)
		near = Distance( p, cg.refdef.vieworg ) / 160;
		CG_Sprite( p, ( 9 - 2.5f * i ) * ( near > 1 ? 1 : near ), ( cent->currentState.number * 77 + cg.time / 3 ) % 360, globShader, 1 - 0.25f * i );
	}
	if ( cent->currentState.number % 3 == 0 && Distance( cent->lerpOrigin, cg.refdef.vieworg ) > 150 ) {
		trap_R_AddLightToScene( cent->lerpOrigin, 130, 1, 0.45f, 0.08f );
	}
}

void CG_GlobHit( const vec3_t origin, const vec3_t dir, qboolean flesh ) {
	localEntity_t	*le;
	vec3_t			vel;
	int				i;

	for ( i = 0 ; i < 2 ; i++ ) {
		VectorScale( dir, 60 + random() * 80, vel );
		vel[0] += crandom() * 60;
		vel[1] += crandom() * 60;
		vel[2] += 30;
		le = CG_SmokePuff( origin, vel, 2 + random() * 2, 1, 1, 1, 0.6f, 200 + random() * 200, cg.time, 0, 0, globShader );
		le->leType = LE_SCALE_FADE;
	}
	if ( rand() % 3 == 0 ) {
		VectorCopy( origin, vel );
		trap_S_StartSound( vel, ENTITYNUM_WORLD, CHAN_AUTO, sizzleSound[rand() & 1] );
	}
	if ( !flesh ) {
		CG_ImpactMark( burnMark, origin, dir, random() * 360, 1, 1, 1, 1, qfalse, 10 + random() * 6, qfalse );
	}
}

static void CG_FloorQuad( const vec3_t org, float up, float r, float angle, qhandle_t shader, int light, int alpha ) {
	polyVert_t	v[4];
	int			i;
	float		s = sin( angle ) * r, c = cos( angle ) * r;

	for ( i = 0 ; i < 4 ; i++ ) {
		VectorCopy( org, v[i].xyz );
		v[i].xyz[2] += up;
		v[i].st[0] = i == 1 || i == 2;
		v[i].st[1] = i > 1;
		v[i].modulate[0] = v[i].modulate[1] = v[i].modulate[2] = light;
		v[i].modulate[3] = alpha;
	}
	v[0].xyz[0] += -c + s;	v[0].xyz[1] += -s - c;
	v[1].xyz[0] += c + s;	v[1].xyz[1] += s - c;
	v[2].xyz[0] += c - s;	v[2].xyz[1] += s + c;
	v[3].xyz[0] += -c - s;	v[3].xyz[1] += -s + c;
	trap_R_AddPolyToScene( shader, 4, v );
}

void CG_Puddle( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	int				n = es->number;
	float			hot, there, *r;
	vec3_t			p;

	r = &puddleRadius[n];
	if ( puddleSeen[n] < cg.time - 300 || puddleSeen[n] > cg.time ) {
		*r = es->time2 - cg.time > 9500 ? 8 : es->generic1;		// new, or only new to you
	}
	puddleSeen[n] = cg.time;
	*r += ( es->generic1 - *r ) * ( cg.frametime > 100 ? 1 : cg.frametime * 0.01f );

	hot = ( es->time - cg.time ) / 1500.0f;
	hot = hot < 0 ? 0 : hot > 1 ? 1 : hot;
	there = ( es->time2 - cg.time ) / 1000.0f;
	there = there < 0 ? 0 : there > 1 ? 1 : there;

	// (the blob in the picture doesn't fill it, so make that a bit bigger)
	CG_FloorQuad( cent->lerpOrigin, 0.6f + ( n & 7 ) * 0.05f, *r * 1.2f, n, crustShader, 255, 255 * there );
	if ( hot > 0 ) {
		CG_FloorQuad( cent->lerpOrigin, 1.2f + ( n & 7 ) * 0.05f, *r * 1.2f, n, puddleShader,
			255 * hot * ( 0.85f + 0.15f * sin( cg.time * 0.004f + n ) ), 255 );
		if ( ( n & 1 ) == 0 ) {
			VectorCopy( cent->lerpOrigin, p );
			p[2] += 16;
			trap_R_AddLightToScene( p, 60 + *r * 1.5f, hot, 0.4f * hot, 0.06f * hot );
		}
	}
}

// flames on a player who's on fire
void CG_PlayerOnFire( centity_t *cent ) {
	int				n = cent->currentState.number;
	vec3_t			p, vel;

	if ( !cent->currentState.time2 || ( cent->currentState.eFlags & EF_DEAD ) || n >= MAX_CLIENTS
		|| n == cg.snap->ps.clientNum && !cg.renderingThirdPerson ) {
		return;
	}
	trap_R_AddLightToScene( cent->lerpOrigin, 160 + ( rand() & 31 ), 1, 0.45f, 0.08f );
	if ( flameTime[n] > cg.time - 45 && flameTime[n] <= cg.time ) {
		return;
	}
	flameTime[n] = cg.time;
	VectorCopy( cent->lerpOrigin, p );
	p[0] += crandom() * 13;
	p[1] += crandom() * 13;
	p[2] += -16 + random() * 42;
	VectorSet( vel, crandom() * 12, crandom() * 12, 50 + random() * 40 );
	CG_SmokePuff( p, vel, 8 + random() * 6, 1, 1, 1, 0.9f, 350 + random() * 150, cg.time, 0, 0, globShader );
}

// ------------------------------------------------------------ the magnet gun

/*
Two arcs from the gun to what it holds, and a glow there. "flash" = the end of the gun.
*/
void CG_MagnetBeam( centity_t *cent, const vec3_t flash ) {
	int			held = cent->currentState.otherEntityNum2 - 1, i;
	centity_t	*t;
	vec3_t		to, mid, d, side, up;
	refEntity_t	re;
	float		len, bend;

	if ( cent->currentState.weapon != WP_MAGNET || held < 0 || held >= ENTITYNUM_WORLD ) {
		return;
	}
	t = &cg_entities[held];
	if ( held == cg.snap->ps.clientNum ) {
		VectorCopy( cg.predictedPlayerEntity.lerpOrigin, to );
	} else if ( t->currentValid ) {
		VectorCopy( t->lerpOrigin, to );
	} else {
		return;
	}
	VectorSubtract( to, flash, d );
	len = VectorNormalize( d );
	PerpendicularVector( side, d );
	CrossProduct( d, side, up );

	memset( &re, 0, sizeof( re ) );
	re.reType = RT_LIGHTNING;
	re.customShader = magnetBeamShader;
	for ( i = 0 ; i < 2 ; i++ ) {
		// by way of a point that swings around
		bend = len * 0.09f * ( i ? -1 : 1 );
		VectorMA( flash, len * 0.5f, d, mid );
		VectorMA( mid, bend * sin( cg.time * 0.013f ), side, mid );
		VectorMA( mid, bend * cos( cg.time * 0.017f ), up, mid );
		VectorMA( flash, len > 80 ? 25 : 0, d, re.origin );	// (not right in front of your eyes)
		VectorCopy( mid, re.oldorigin );
		trap_R_AddRefEntityToScene( &re );
		VectorCopy( mid, re.origin );
		VectorCopy( to, re.oldorigin );
		trap_R_AddRefEntityToScene( &re );
	}
	CG_Sprite( to, 34 + 6 * sin( cg.time * 0.02f ), ( cg.time / 5 ) % 360, magnetGlowShader, 0.8f );
	trap_R_AddLightToScene( to, 150, 0.15f, 0.3f, 0.5f );
}

// ------------------------------------------------------------ the ladles

#define STREAM_SIDES	10

static qhandle_t	streamShader, holeShader, flapModel, dropShader;

void CG_RegisterPour( void ) {
	streamShader = trap_R_RegisterShader( "slagworks/stream" );
	holeShader = trap_R_RegisterShader( "slagworks/puddle" );
	dropShader = trap_R_RegisterShader( "slagworks/glob" );
	flapModel = trap_R_RegisterModel( "models/slagworks/flap.md3" );

	// also for the gore
	globShader = dropShader;
	puddleShader = holeShader;
	crustShader = trap_R_RegisterShader( "slagworks/crust" );
	bodyShader = trap_R_RegisterShader( "slagworks/body" );
	burnMark = trap_R_RegisterShader( "gfx/damage/burn_med_mrk" );
	sizzleSound[0] = trap_S_RegisterSound( "sound/slagworks/sizzle1.wav", qfalse );
	sizzleSound[1] = trap_S_RegisterSound( "sound/slagworks/sizzle2.wav", qfalse );
}

// a piece of the stream. It gets thinner as it falls
static void CG_Stream( const vec3_t org, float z1, float r1, float z2, float r2 ) {
	polyVert_t	v[4];
	int			i, k;
	float		w, z, r;

	for ( i = 0 ; i < STREAM_SIDES ; i++ ) {
		for ( k = 0 ; k < 4 ; k++ ) {
			w = ( i + ( k == 1 || k == 2 ) ) * 2 * M_PI / STREAM_SIDES;
			z = k < 2 ? z1 : z2;
			r = k < 2 ? r1 : r2;
			VectorSet( v[k].xyz, org[0] + r * cos( w ), org[1] + r * sin( w ), z );
			v[k].st[0] = ( i + ( k == 1 || k == 2 ) ) * 2.0f / STREAM_SIDES;
			v[k].st[1] = -z / 96;
			v[k].modulate[0] = v[k].modulate[1] = v[k].modulate[2] = v[k].modulate[3] = 255;
		}
		trap_R_AddPolyToScene( streamShader, 4, v );
	}
}

void CG_Pour( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	float			top = es->origin2[2], floor = es->pos.trBase[2], radius = es->origin2[0];
	float			open, from, to, sec, mid;
	int				i, t;
	vec3_t			p, angles;
	refEntity_t		re;

	// the two flaps
	open = 0;
	if ( es->time && cg.time < es->time2 + 900 ) {
		open = ( cg.time - ( es->time - POUR_WARN ) ) / 700.0f;
		if ( cg.time > es->time2 + 300 ) {
			open = 1 - ( cg.time - es->time2 - 300 ) / 600.0f;
		}
		open = open < 0 ? 0 : open > 1 ? 1 : open;
	}
	for ( i = 0 ; i < 2 ; i++ ) {
		memset( &re, 0, sizeof( re ) );
		re.hModel = flapModel;
		re.renderfx = RF_MINLIGHT;
		VectorSet( angles, 105 * open, i * 180, 0 );		// (it hangs at its outer edge)
		AnglesToAxis( angles, re.axis );
		VectorCopy( es->pos.trBase, re.origin );
		re.origin[0] += i ? 42 : -42;
		re.origin[2] = top - 2;
		VectorCopy( re.origin, re.oldorigin );
		trap_R_AddRefEntityToScene( &re );
	}
	if ( open <= 0 ) {
		return;
	}
	VectorCopy( es->pos.trBase, p );
	p[2] = top - 1;
	CG_FloorQuad( p, 0, 42, 0, holeShader, 255, 255 );
	p[2] = top - 30;
	trap_R_AddLightToScene( p, 220 * open, 1, 0.45f, 0.08f );

	// a few drops first
	for ( i = 0 ; i < 4 ; i++ ) {
		t = cg.time - ( es->time - 850 + i * 210 );
		sec = t * 0.001f;
		if ( t > 0 && top - POUR_FALL( sec ) > floor ) {
			p[0] = es->pos.trBase[0] + ( i * 37 % 23 ) - 11;
			p[1] = es->pos.trBase[1] + ( i * 53 % 19 ) - 9;
			p[2] = top - POUR_FALL( sec );
			CG_Sprite( p, 8 + i, i * 60, dropShader, 1 );
		}
	}
	if ( cg.time < es->time ) {
		return;
	}

	// the metal comes down, and at the end the last of it
	sec = ( cg.time - es->time ) * 0.001f;
	to = top - POUR_FALL( sec );
	from = top;
	if ( cg.time > es->time2 ) {
		sec = ( cg.time - es->time2 ) * 0.001f;
		from = top - POUR_FALL( sec );
	}
	if ( from <= floor + 1 ) {
		return;
	}
	VectorCopy( es->pos.trBase, p );
	if ( to > floor ) {
		// a rounded front
		mid = to + 30 < from ? to + 30 : from;
		CG_Stream( p, from, radius, mid, radius * 0.95f );
		CG_Stream( p, mid, radius * 0.95f, to, radius * 0.45f );
		p[2] = to + 8;
		CG_Sprite( p, radius * 1.1f, 0, dropShader, 1 );
	} else {
		CG_Stream( p, from, radius, floor + 1, radius * 0.85f );
		p[2] = floor;
		CG_FloorQuad( p, 1.5f, radius * 2 + 4 * sin( cg.time * 0.02f ), cg.time * 0.0007f, holeShader, 255, 255 );
		if ( rand() % 100 < cg.frametime * 3 ) {
			VectorSet( angles, 0, 0, 1 );
			p[0] += crandom() * radius;
			p[1] += crandom() * radius;
			CG_GlobHit( p, angles, qtrue );
		}
	}
	VectorCopy( es->pos.trBase, p );
	p[2] = to > floor ? to + 20 : floor + 50;
	trap_R_AddLightToScene( p, 280 + ( rand() & 15 ), 1, 0.45f, 0.08f );
}

// ------------------------------------------------------------ gore and molten metal (from cg_gore.c)

#define POOL_HOT		3500		// ms the pool below a melted body stays hot
#define POOL_GONE		6000

// how high is the metal here? NO_LAVA = you aren't in it
float CG_LavaTop( const vec3_t p ) {
	vec3_t	q;
	int		i;

	VectorCopy( p, q );
	q[2] -= 20;
	if ( !( CG_PointContents( q, -1 ) & CONTENTS_LAVA ) ) {
		return NO_LAVA;
	}
	for ( i = 0 ; i < 40 && ( CG_PointContents( q, -1 ) & CONTENTS_LAVA ) ; i++ ) {
		q[2] += 6;
	}
	return q[2] - 3;
}

// something fell into it: it flares up. size 1 = a drop, 5 = an arm
void CG_LavaFlare( const vec3_t p, float size ) {
	vec3_t	up, org;
	int		i;

	VectorCopy( p, org );
	org[2] += 8;
	for ( i = 0 ; i < size ; i++ ) {
		VectorSet( up, crandom() * 25, crandom() * 25, 40 + random() * 30 * size );
		CG_SmokePuff( org, up, 3 + size * 2, 1, 1, 1, 0.8f, 300 + random() * 100 * size, cg.time, 0, 0, globShader );
	}
	if ( size >= 3 ) {
		VectorSet( up, 0, 0, 45 );
		CG_SmokePuff( org, up, 14, 0.12f, 0.12f, 0.12f, 0.6f, 1300, cg.time, 0, 0, cgs.media.smokePuffShader );
		if ( rand() & 1 ) {
			trap_S_StartSound( org, ENTITYNUM_WORLD, CHAN_AUTO, sizzleSound[rand() & 1] );
		}
	}
}

// a body that glows from the inside. heat 0 = black
void CG_SlagHeat( refEntity_t *re, float heat ) {
	re->customShader = bodyShader;
	re->shaderRGBA[0] = re->shaderRGBA[1] = re->shaderRGBA[2] = 255 * ( heat < 0 ? 0 : heat > 1 ? 1 : heat );
	re->shaderRGBA[3] = 255;
}

/*
What's around a body that was killed by the metal: fire and smoke, and a pool that cools
when it lies on a floor
*/
void CG_SlagCorpse( const vec3_t org, int age, int *next ) {
	float	top, hot, r;
	vec3_t	p, end, up;
	trace_t	tr;

	top = CG_LavaTop( org );
	VectorCopy( org, p );
	if ( top != NO_LAVA ) {
		p[2] = top;
		if ( age > 4600 ) {
			return;
		}
		hot = 1;
	} else {
		p[2] += 8;
		VectorCopy( p, end );
		end[2] -= 90;
		CG_Trace( &tr, p, NULL, NULL, end, -1, CONTENTS_SOLID );
		if ( tr.fraction == 1 || tr.startsolid ) {
			return;
		}
		VectorCopy( tr.endpos, p );
		hot = 1 - (float)( age - POOL_HOT ) / 1500;
		hot = hot > 1 ? 1 : hot < 0 ? 0 : hot;
		if ( age > 400 && tr.plane.normal[2] > 0.95f ) {
			r = ( age - 400 ) / 1800.0f;
			r = 46 * ( r > 1 ? 1 : r * ( 2 - r ) );
			CG_FloorQuad( p, 0.5f, r, 1, crustShader, 255, age > POOL_GONE - 600 ? 255 * ( POOL_GONE - age ) / 600 : 255 );
			if ( hot > 0 ) {
				CG_FloorQuad( p, 1, r, 1, puddleShader, 255 * hot, 255 );
			}
		}
	}
	if ( hot > 0 ) {
		VectorCopy( p, end );
		end[2] += 20;
		trap_R_AddLightToScene( end, ( 150 + ( rand() & 31 ) ) * hot, 1, 0.4f, 0.06f );
	}
	if ( cg.time < *next ) {
		return;
	}
	*next = cg.time + 60 + age / 40;
	p[0] += crandom() * 26;
	p[1] += crandom() * 26;
	p[2] += 4;
	VectorSet( up, crandom() * 10, crandom() * 10, 40 + random() * 45 );
	if ( hot > 0.3f && rand() % 3 ) {
		CG_SmokePuff( p, up, 9 + random() * 8, 1, 1, 1, 0.9f, 400 + random() * 250, cg.time, 0, 0, globShader );
	} else {
		CG_SmokePuff( p, up, 15, 0.12f, 0.12f, 0.12f, 0.55f, 1500, cg.time, 0, 0, cgs.media.smokePuffShader );
	}
}

// the shell before it splits: a glowing rocket along its arc, that drips
void CG_SlagShell( centity_t *cent ) {
	const weaponInfo_t	*w = &cg_weapons[WP_MOLTEN];
	refEntity_t			re;
	vec3_t				vel, p, v;

	BG_EvaluateTrajectoryDelta( &cent->currentState.pos, cg.time, vel );
	memset( &re, 0, sizeof( re ) );
	VectorCopy( cent->lerpOrigin, re.origin );
	VectorCopy( cent->lerpOrigin, re.oldorigin );
	re.hModel = w->missileModel;
	re.renderfx = RF_NOSHADOW;
	if ( VectorNormalize2( vel, re.axis[0] ) == 0 ) {
		re.axis[0][2] = 1;
	}
	RotateAroundDirection( re.axis, cg.time / 4 );
	trap_R_AddRefEntityToScene( &re );
	re.customShader = hotGunShader;
	trap_R_AddRefEntityToScene( &re );
	VectorMA( cent->lerpOrigin, -14, re.axis[0], p );
	CG_Sprite( p, 13 + random() * 3, rand() % 360, globShader, 0.9f );
	trap_R_AddLightToScene( cent->lerpOrigin, 220, 1, 0.45f, 0.08f );
	trap_S_AddLoopingSound( cent->currentState.number, cent->lerpOrigin, vel, w->missileSound );
	if ( cg.frametime > 0 && cg.time - cent->currentState.pos.trTime > 90 ) {
		VectorSet( v, crandom() * 30, crandom() * 30, -60 );
		CG_SmokePuff( p, v, 4 + random() * 4, 1, 1, 1, 0.8f, 350 + rand() % 250, cg.time, 0, 0, globShader );
		CG_SmokePuff( p, v, 9, 0.25f, 0.2f, 0.18f, 0.4f, 900, cg.time, 0, 0, cgs.media.smokePuffShader );
	}
}
