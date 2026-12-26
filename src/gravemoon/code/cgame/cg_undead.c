// gravemoon: what the dead leave behind, and their eyes. (The bodies: CG_Zombie in cg_players.c)

#include "cg_local.h"

static qhandle_t	eyeShader, dustShader;
static qhandle_t	boneModel[7];

void CG_UndeadRegister( void ) {
	static const char	*names[7] = { "skull", "ribcage", "pelvis", "longbone", "forearm", "jaw", "spine" };
	int		i;

	eyeShader = trap_R_RegisterShader( "gravemoon/eye" );
	dustShader = trap_R_RegisterShader( "gravemoon/dust" );
	for ( i = 0 ; i < 7 ; i++ ) {
		boneModel[i] = trap_R_RegisterModel( va( "models/gore/%s.md3", names[i] ) );
	}
	CG_RegisterZombies();
}

void CG_ZombieEyes( const refEntity_t *head, float bright, qboolean bones, qboolean servant ) {
	refEntity_t	re;
	int			i;

	if ( bright <= 0 ) {
		return;
	}
	memset( &re, 0, sizeof( re ) );
	re.reType = RT_SPRITE;
	re.customShader = eyeShader;
	re.radius = bones ? 1.3f : 2.0f;
	re.shaderRGBA[0] = ( servant ? 255 : 120 ) * bright;
	re.shaderRGBA[1] = ( servant ? 60 : 255 ) * bright;
	re.shaderRGBA[2] = ( servant ? 255 : 70 ) * bright;
	re.shaderRGBA[3] = 255;
	for ( i = -1 ; i <= 1 ; i += 2 ) {
		VectorMA( head->origin, bones ? 4.0f : 6.0f, head->axis[0], re.origin );
		VectorMA( re.origin, ( bones ? 1.3f : 2.2f ) * i, head->axis[1], re.origin );
		VectorMA( re.origin, bones ? 0.9f : 2.0f, head->axis[2], re.origin );
		trap_R_AddRefEntityToScene( &re );
	}
}

static void Dust( const vec3_t org, int count, float wide ) {
	vec3_t	p, up;
	int		i;

	for ( i = 0 ; i < count ; i++ ) {
		VectorSet( p, org[0] + crandom() * wide, org[1] + crandom() * wide, org[2] - 16 + random() * 24 );
		VectorSet( up, crandom() * 20, crandom() * 20, 10 + random() * 25 );
		CG_SmokePuff( p, up, 18 + random() * 14, 0.6f, 0.6f, 0.5f, 0.6f, 900 + rand() % 700, cg.time, 0, 0, dustShader );
	}
}

static void Bones( const vec3_t org, float speed, int from, int to ) {
	vec3_t	v, p;
	int		i;

	if ( !cg_gibs.integer ) {
		return;
	}
	for ( i = from ; i < to ; i++ ) {
		VectorSet( p, org[0] + crandom() * 8, org[1] + crandom() * 8, org[2] + 20 - i * 5 );
		VectorSet( v, crandom() * speed, crandom() * speed, speed * 0.4f + random() * speed );
		CG_LaunchGib( p, v, boneModel[i % 7] );
	}
}

void CG_ZombieEvent( centity_t *cent, int event, const vec3_t position ) {
	entityState_t	*s = &cent->currentState;
	qboolean		bones = s->clientNum >= MAX_CLIENTS;
	vec3_t			at, v;
	int				was;

	VectorCopy( cent->lerpOrigin, at );
	switch ( event ) {
	case EV_ZOMBIE_GONE:
		Dust( at, 6, 16 );
		if ( !s->eventParm ) {
			Bones( at, 60, 0, 7 );
			break;
		}
		if ( bones ) {
			Bones( at, 260, 0, 10 );
			trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.gibBounce1Sound );
			break;
		}
		was = s->generic1;			// for the gore: how it died
		s->generic1 = s->weapon;
		if ( !CG_GoreGibPlayer( cent, s->otherEntityNum ) ) {
			CG_GibPlayer( at );
		}
		s->generic1 = was;
		trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.gibSound );
		break;
	case EV_ZOMBIE_HEAD:
		at[2] += 26;
		if ( bones ) {
			Bones( at, 200, 0, 1 );
		} else {
			CG_Bleed( at, s->number );
			CG_GoreHit( at, s->number );
			CG_GoreHit( at, s->number );
			VectorSet( v, crandom() * 120, crandom() * 120, 260 );
			CG_LaunchGib( at, v, boneModel[0] );
		}
		trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.gibSound );
		break;
	case EV_ZOMBIE_LEGS:
		at[2] -= 14;
		Bones( at, 130, 3, 5 );
		Bones( at, 130, 3, 5 );
		if ( !bones ) {
			CG_Bleed( at, s->number );
			CG_GoreHit( at, s->number );
			trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.gibSound );
		}
		break;
	}
}

//=====================================================================
// the guns (game/g_witchguns.c)

static qhandle_t	flyShader, skullBolt, jarModel, toadModel, rootModel, seedModel;
static sfxHandle_t	poofSound, raiseSound, glassSound, croakSound, tugSound, snapSound;

void CG_WitchGunRegister( weaponInfo_t *w, int weaponNum ) {
	if ( weaponNum == WP_STAFF ) {
		w->flashSound[0] = trap_S_RegisterSound( "sound/gravemoon/fire_staff.wav", qfalse );
		VectorSet( w->flashDlightColor, 0.8f, 0.3f, 1 );
	} else if ( weaponNum == WP_TOAD ) {
		w->flashSound[0] = trap_S_RegisterSound( "sound/gravemoon/fire_toad.wav", qfalse );
		VectorSet( w->flashDlightColor, 0.4f, 1, 0.2f );
	} else if ( weaponNum == WP_ROOTS ) {
		w->flashSound[0] = trap_S_RegisterSound( "sound/gravemoon/fire_roots.wav", qfalse );
		VectorSet( w->flashDlightColor, 1, 0.35f, 0.1f );
	} else {
		w->flashSound[0] = trap_S_RegisterSound( "sound/gravemoon/fire_flies.wav", qfalse );
		VectorSet( w->flashDlightColor, 0.05f, 0.1f, 0.05f );
	}
}

static void WitchMedia( void ) {
	if ( flyShader ) {
		return;
	}
	flyShader = trap_R_RegisterShader( "gravemoon/fly" );
	skullBolt = trap_R_RegisterModel( "models/gravemoon/skullbolt.md3" );
	jarModel = trap_R_RegisterModel( "models/gravemoon/jar.md3" );
	toadModel = trap_R_RegisterModel( "models/gravemoon/toad.md3" );
	rootModel = trap_R_RegisterModel( "models/gravemoon/root.md3" );
	seedModel = trap_R_RegisterModel( "models/gravemoon/seed.md3" );
	poofSound = trap_S_RegisterSound( "sound/gravemoon/poof.wav", qfalse );
	raiseSound = trap_S_RegisterSound( "sound/gravemoon/raise.wav", qfalse );
	glassSound = trap_S_RegisterSound( "sound/gravemoon/glass.wav", qfalse );
	tugSound = trap_S_RegisterSound( "sound/gravemoon/tug.wav", qfalse );
	snapSound = trap_S_RegisterSound( "sound/gravemoon/snap.wav", qfalse );
	croakSound = trap_S_RegisterSound( "sound/gravemoon/croak2.wav", qfalse );
}

static void Glow( const vec3_t at, float radius, int r, int g, int b ) {
	refEntity_t	re;

	memset( &re, 0, sizeof( re ) );
	re.reType = RT_SPRITE;
	re.customShader = eyeShader;
	re.radius = radius;
	re.shaderRGBA[0] = r;
	re.shaderRGBA[1] = g;
	re.shaderRGBA[2] = b;
	re.shaderRGBA[3] = 255;
	VectorCopy( at, re.origin );
	trap_R_AddRefEntityToScene( &re );
}

// coloured smoke that goes up
static void Fumes( const vec3_t at, int count, float wide, float speed, float r, float g, float b, float size, int msec ) {
	vec3_t	p, v;
	int		i;

	for ( i = 0 ; i < count ; i++ ) {
		VectorSet( p, at[0] + crandom() * wide, at[1] + crandom() * wide, at[2] + crandom() * wide * 0.7f );
		VectorSet( v, crandom() * speed, crandom() * speed, random() * speed );
		CG_SmokePuff( p, v, size * ( 0.7f + 0.6f * random() ), r, g, b, 0.7f, msec * ( 0.6f + 0.5f * random() ), cg.time, 0, 0, dustShader );
	}
}

qboolean CG_WitchMissile( centity_t *cent ) {
	entityState_t	*s = &cent->currentState;
	refEntity_t		re;
	vec3_t			angles, dir, at;
	int				i, step;

	if ( s->weapon != WP_STAFF && s->weapon != WP_TOAD && s->weapon != WP_FLIES && s->weapon != WP_ROOTS ) {
		return qfalse;
	}
	WitchMedia();
	memset( &re, 0, sizeof( re ) );
	VectorCopy( cent->lerpOrigin, re.origin );
	VectorCopy( cent->lerpOrigin, re.oldorigin );
	step = cent->trailTime < cg.time - 200 ? 1 : ( cg.time - cent->trailTime ) / 25;
	if ( step > 0 ) {
		cent->trailTime = cg.time;
	}
	if ( s->weapon == WP_STAFF ) {
		VectorCopy( s->pos.trDelta, dir );
		vectoangles( dir, angles );
		angles[ROLL] = 14 * sin( cg.time * 0.012f );
		AnglesToAxis( angles, re.axis );
		re.hModel = skullBolt;
		re.renderfx = RF_MINLIGHT;
		trap_R_AddRefEntityToScene( &re );
		Glow( re.origin, 20 + 3 * sin( cg.time * 0.03f ), 150, 40, 190 );
		trap_R_AddLightToScene( re.origin, 170, 0.8f, 0.25f, 1 );
		if ( step ) {
			Fumes( re.origin, 1, 3, 12, 0.6f, 0.2f, 0.8f, 9, 500 );
		}
	} else if ( s->weapon == WP_TOAD ) {
		// a blob of slime with bubbles round it
		Glow( re.origin, 15 + 3 * sin( cg.time * 0.04f ), 90, 255, 40 );
		Glow( re.origin, 7, 255, 255, 160 );
		for ( i = 0 ; i < 4 ; i++ ) {
			VectorSet( at, sin( cg.time * 0.013f + i * 1.6f ) * 9, cos( cg.time * 0.017f + i * 2.1f ) * 9, sin( cg.time * 0.015f + i * 2.9f ) * 9 );
			VectorAdd( at, re.origin, at );
			Glow( at, 4, 70, 220, 60 );
		}
		trap_R_AddLightToScene( re.origin, 170, 0.35f, 1, 0.2f );
		if ( step ) {
			Fumes( re.origin, 1, 3, 14, 0.3f, 0.75f, 0.15f, 7, 450 );
		}
	} else if ( s->weapon == WP_ROOTS ) {
		VectorSet( angles, cg.time * 0.9f, cg.time * 0.4f, 0 );
		AnglesToAxis( angles, re.axis );
		re.hModel = seedModel;
		re.renderfx = RF_MINLIGHT;
		trap_R_AddRefEntityToScene( &re );
		Glow( re.origin, 15 + 2 * sin( cg.time * 0.03f ), 200, 60, 15 );
		trap_R_AddLightToScene( re.origin, 150, 1, 0.35f, 0.1f );
		if ( step ) {
			Fumes( re.origin, 1, 3, 12, 0.35f, 0.2f, 0.1f, 7, 450 );
		}
	} else {
		VectorSet( angles, cg.time * 0.5f, cg.time * 0.31f, 0 );
		AnglesToAxis( angles, re.axis );
		re.hModel = jarModel;
		re.renderfx = RF_MINLIGHT;
		trap_R_AddRefEntityToScene( &re );
	}
	return qtrue;
}

void CG_WitchEvent( centity_t *cent, int event, const vec3_t position ) {
	entityState_t	*s = &cent->currentState;
	vec3_t			at, dir, v;
	int				i;
	float			w;

	WitchMedia();
	VectorCopy( cent->lerpOrigin, at );
	switch ( event ) {
	case EV_RAISED:
		at[2] -= 18;
		for ( i = 0 ; i < 14 ; i++ ) {		// a ring of violet fire
			w = i * M_PI / 7;
			VectorSet( dir, at[0] + cos( w ) * 26, at[1] + sin( w ) * 26, at[2] );
			VectorSet( v, 0, 0, 50 + random() * 50 );
			CG_SmokePuff( dir, v, 12, 0.65f, 0.15f, 0.9f, 0.8f, 800 + rand() % 300, cg.time, 0, 0, dustShader );
		}
		trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, raiseSound );
		break;
	case EV_WITCH_HIT:
		VectorCopy( position, at );
		if ( s->weapon == WP_STAFF ) {
			Fumes( at, 8, 6, 60, 0.6f, 0.2f, 0.85f, 16, 600 );
			trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.gibBounce1Sound );
		} else if ( s->weapon == WP_ROOTS ) {
			Fumes( at, 8, 14, 60, 0.25f, 0.18f, 0.1f, 20, 700 );
		} else {
			Fumes( at, 10, 8, 70, 0.3f, 0.8f, 0.15f, 15, 650 );
			trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, poofSound );
		}
		break;
	case EV_TOAD:
		Fumes( at, 16, 16, 45, 0.35f, 0.8f, 0.2f, 24, 900 );
		trap_S_StartSound( NULL, s->number, CHAN_AUTO, poofSound );
		if ( s->eventParm ) {
			trap_S_StartSound( NULL, s->number, CHAN_VOICE, croakSound );
		}
		if ( s->number == cg.snap->ps.clientNum && s->eventParm ) {
			CG_CenterPrint( "You're a toad!\nHop away! Don't get stepped on.", SCREEN_HEIGHT * 0.30, BIGCHAR_WIDTH );
		}
		break;
	case EV_ROOTED:
		if ( s->number == cg.snap->ps.clientNum ) {
			CG_CenterPrint( "The roots have you!\nKeep jumping to tear loose!", SCREEN_HEIGHT * 0.30, BIGCHAR_WIDTH );
		}
		break;
	case EV_ROOT_TUG:
		at[2] -= 20;
		Fumes( at, s->eventParm ? 12 : 4, 14, 60, 0.25f, 0.18f, 0.1f, s->eventParm ? 18 : 10, 500 );
		trap_S_StartSound( NULL, s->number, CHAN_BODY, s->eventParm ? snapSound : tugSound );
		if ( s->number == cg.snap->ps.clientNum && s->eventParm ) {
			CG_CenterPrint( "Free!", SCREEN_HEIGHT * 0.30, BIGCHAR_WIDTH );
		}
		break;
	case EV_FLY_BREAK:
		VectorCopy( position, at );
		ByteToDir( s->eventParm, dir );
		trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, glassSound );
		Fumes( at, 5, 8, 40, 0.12f, 0.14f, 0.08f, 18, 700 );
		break;
	}
}

// so that you find them in the dark
void CG_WitchItemGlow( centity_t *cent, int weaponNum ) {
	float	k = 0.75f + 0.25f * sin( cg.time * 0.003f + cent->currentState.number );
	int		i;
	vec3_t	at;

	if ( weaponNum != WP_STAFF && weaponNum != WP_TOAD && weaponNum != WP_FLIES && weaponNum != WP_ROOTS ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, at );
	at[2] += 6;
	for ( i = 0 ; i < 5 ; i++ ) {		// a pillar of light
		if ( weaponNum == WP_STAFF ) {
			Glow( at, 26 - 3 * i, ( 75 - 13 * i ) * k, ( 18 - 3 * i ) * k, ( 95 - 17 * i ) * k );
		} else if ( weaponNum == WP_TOAD ) {
			Glow( at, 26 - 3 * i, ( 25 - 4 * i ) * k, ( 90 - 16 * i ) * k, ( 10 - i ) * k );
		} else if ( weaponNum == WP_ROOTS ) {
			Glow( at, 26 - 3 * i, ( 110 - 20 * i ) * k, ( 30 - 5 * i ) * k, ( 8 - i ) * k );
		} else {
			Glow( at, 26 - 3 * i, ( 90 - 16 * i ) * k, ( 70 - 12 * i ) * k, ( 10 - i ) * k );
		}
		at[2] += 22;
	}
	if ( weaponNum == WP_STAFF ) {
		trap_R_AddLightToScene( cent->lerpOrigin, 130 * k, 0.8f, 0.25f, 1 );
	} else if ( weaponNum == WP_TOAD ) {
		trap_R_AddLightToScene( cent->lerpOrigin, 130 * k, 0.35f, 1, 0.2f );
	} else if ( weaponNum == WP_ROOTS ) {
		trap_R_AddLightToScene( cent->lerpOrigin, 130 * k, 1, 0.3f, 0.1f );
	} else {
		trap_R_AddLightToScene( cent->lerpOrigin, 130 * k, 1, 0.8f, 0.2f );
	}
}

// each fly goes its own way round the middle
void CG_Flies( centity_t *cent ) {
	refEntity_t	re;
	int			i, count = 46;
	float		t = cg.time * 0.001f, a, b, r, left;

	WitchMedia();
	left = ( cent->currentState.time2 - cg.time ) / 900.0f;		// they scatter at the end
	memset( &re, 0, sizeof( re ) );
	re.reType = RT_SPRITE;
	re.customShader = flyShader;
	re.shaderRGBA[0] = re.shaderRGBA[1] = re.shaderRGBA[2] = re.shaderRGBA[3] = 255;
	for ( i = 0 ; i < count ; i++ ) {
		a = t * ( 5 + i % 5 ) + i * 2.4f;
		b = t * ( 3.1f + i % 4 ) + i * 1.3f;
		r = 8 + 17 * ( 0.5f + 0.5f * sin( t * ( 2 + i % 3 ) + i ) );
		if ( left < 1 ) {
			r += 70 * ( 1 - left );
		}
		re.radius = 1.7f + ( i % 4 ) * 0.35f;
		re.rotation = a * 57 + i * 40;
		re.origin[0] = cent->lerpOrigin[0] + cos( a ) * cos( b ) * r;
		re.origin[1] = cent->lerpOrigin[1] + sin( a ) * r;
		re.origin[2] = cent->lerpOrigin[2] + sin( b ) * r;
		trap_R_AddRefEntityToScene( &re );
	}
	if ( cent->trailTime < cg.time - 90 || cent->trailTime > cg.time ) {
		cent->trailTime = cg.time;
		Fumes( cent->lerpOrigin, 1, 9, 10, 0.05f, 0.06f, 0.04f, 20, 420 );
	}
}

void CG_ToadModel( centity_t *cent, int renderfx ) {
	refEntity_t	re;
	vec3_t		angles, end, mins, maxs;
	trace_t		tr;
	float		speed, up, k = 1, hop;

	WitchMedia();
	memset( &re, 0, sizeof( re ) );
	VectorCopy( cent->lerpOrigin, re.origin );
	re.origin[2] -= 24;
	speed = sqrt( cent->currentState.pos.trDelta[0] * cent->currentState.pos.trDelta[0] + cent->currentState.pos.trDelta[1] * cent->currentState.pos.trDelta[1] );
	up = cent->currentState.pos.trDelta[2];
	VectorSet( angles, 0, cent->lerpAngles[YAW], 0 );
	if ( cent->currentState.groundEntityNum == ENTITYNUM_NONE ) {
		k = 1 + ( up > 0 ? up : -up ) * 0.0007f;		// it stretches in the air
		angles[PITCH] = -up * 0.06f;
	} else if ( speed > 40 ) {
		hop = sin( cg.time * 0.018f );				// little hops
		hop = hop < 0 ? -hop : hop;
		re.origin[2] += hop * 5;
		k = 0.88f + 0.2f * hop;
	} else {
		k = 1 + 0.05f * sin( cg.time * 0.006f );		// it breathes
	}
	AnglesToAxis( angles, re.axis );
	VectorScale( re.axis[2], k, re.axis[2] );
	VectorScale( re.axis[1], 1.06f / k, re.axis[1] );
	re.nonNormalizedAxes = qtrue;
	re.hModel = toadModel;
	re.renderfx = renderfx | RF_LIGHTING_ORIGIN;
	VectorCopy( cent->lerpOrigin, re.lightingOrigin );
	VectorCopy( re.origin, re.oldorigin );
	trap_R_AddRefEntityToScene( &re );
	if ( cg_shadows.integer ) {
		VectorCopy( cent->lerpOrigin, end );
		end[2] -= 128;
		VectorSet( mins, -8, -8, 0 );
		VectorSet( maxs, 8, 8, 2 );
		CG_Trace( &tr, cent->lerpOrigin, mins, maxs, end, cent->currentState.number, MASK_PLAYERSOLID );
		if ( tr.fraction < 1 && !tr.startsolid ) {
			CG_ImpactMark( cgs.media.shadowMarkShader, tr.endpos, tr.plane.normal, 0, 1, 1, 1, 0.8f, qfalse, 16, qtrue );
		}
	}
}

// one root. up = how far it is out (0-1), it leans and turns to yaw
static void Root( const vec3_t at, float yaw, float lean, float size, float up ) {
	refEntity_t	re;
	vec3_t		angles;

	memset( &re, 0, sizeof( re ) );
	VectorCopy( at, re.origin );
	VectorCopy( at, re.oldorigin );
	VectorSet( angles, lean, yaw, 0 );
	AnglesToAxis( angles, re.axis );
	VectorScale( re.axis[0], size, re.axis[0] );
	VectorScale( re.axis[1], size, re.axis[1] );
	VectorScale( re.axis[2], size * up, re.axis[2] );
	re.nonNormalizedAxes = qtrue;
	re.hModel = rootModel;
	VectorCopy( at, re.lightingOrigin );
	re.lightingOrigin[2] += 20;
	re.renderfx = RF_LIGHTING_ORIGIN | RF_MINLIGHT;
	trap_R_AddRefEntityToScene( &re );
}

void CG_Roots( centity_t *cent ) {
	entityState_t	*s = &cent->currentState;
	int				i, age = cg.time - s->time, left = s->time2 - cg.time;
	float			w, r, up;
	vec3_t			at;

	WitchMedia();
	if ( age < 0 || left <= 0 ) {
		return;
	}
	for ( i = 0 ; i < 15 ; i++ ) {
		w = i * 2.4f + s->number;
		r = 14 + 25 * sqrt( (float)i );
		up = ( age - r * 1.6f ) / 170.0f;			// from the middle outwards
		if ( up > left / 350.0f ) {
			up = left / 350.0f;
		}
		if ( up <= 0.02f ) {
			continue;
		}
		if ( up > 1 ) {
			up = 1;
		}
		VectorSet( at, cent->lerpOrigin[0] + cos( w ) * r, cent->lerpOrigin[1] + sin( w ) * r, cent->lerpOrigin[2] - 3 );
		// they feel around
		Root( at, w * 57.3f + 180 + 25 * sin( cg.time * 0.003f + i ), 6 * sin( cg.time * 0.005f + i * 2 ), 0.75f + 0.45f * ( ( i * 7 ) % 5 ) / 4.0f, up );
	}
	VectorCopy( cent->lerpOrigin, at );
	at[2] += 30;
	trap_R_AddLightToScene( at, 170 * ( left < 400 ? left / 400.0f : 1 ), 1, 0.3f, 0.08f );
	if ( age < 500 && ( cent->trailTime < cg.time - 60 || cent->trailTime > cg.time ) ) {
		cent->trailTime = cg.time;
		at[2] -= 24;
		Fumes( at, 3, 80, 50, 0.22f, 0.17f, 0.1f, 16, 600 );
	}
}

void CG_RootsAtFeet( centity_t *cent ) {
	int		i;
	float	w;
	vec3_t	at;

	WitchMedia();
	for ( i = 0 ; i < 5 ; i++ ) {
		w = i * 1.257f + cent->currentState.number;
		VectorSet( at, cent->lerpOrigin[0] + cos( w ) * 17, cent->lerpOrigin[1] + sin( w ) * 17, cent->lerpOrigin[2] - 26 );
		Root( at, w * 57.3f + 180, 4 * sin( cg.time * 0.012f + i ), 0.62f + 0.1f * ( i & 1 ), 1 );
	}
}
