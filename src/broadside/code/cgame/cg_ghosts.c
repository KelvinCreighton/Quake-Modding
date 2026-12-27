/*
broadside: the drowned dead. What they do: game/g_ghosts.c

The bodies are those of the game (a skeleton, two sailors who have been in the water for long), drawn
with see-through shaders, with a hat and a cutlass of ours.
*/
#include "cg_ships.h"

static clientInfo_t	ghostInfo[GHOST_LOOKS];
static qhandle_t	ghostBody[GHOST_LOOKS], ghostHead[GHOST_LOOKS];
static struct {
	qhandle_t	hat, scarf, cutlass, puff, splash, glow;
	sfxHandle_t	moan[2], wail, slash, sink;
} gh;

void CG_GhostsRegister( void ) {
	static const char	*models[GHOST_LOOKS] = { "bones", "biker", "bones", "ranger" };
	static const char	*skins[GHOST_LOOKS] = { "ghost_bones", "ghost_biker", "ghost_bones", "ghost_ranger" };
	static const char	*heads[GHOST_LOOKS] = { "ghost_bones", "ghost_biker_h", "ghost_bones", "ghost_ranger_h" };
	int		i;

	for ( i = 0 ; i < GHOST_LOOKS ; i++ ) {
		memset( &ghostInfo[i], 0, sizeof( ghostInfo[i] ) );
		ghostInfo[i].infoValid = CG_RegisterClientModelname( &ghostInfo[i], models[i], "default", models[i], "default", "" );
		ghostBody[i] = trap_R_RegisterShader( va( "broadside/%s", skins[i] ) );
		ghostHead[i] = trap_R_RegisterShader( va( "broadside/%s", heads[i] ) );
	}
	gh.hat = MODEL( "ghosthat" );
	gh.scarf = MODEL( "ghostscarf" );
	gh.cutlass = MODEL( "ghostcutlass" );
	gh.puff = SHADER( "puff" );
	gh.splash = SHADER( "splash" );
	gh.glow = SHADER( "glow" );
	gh.moan[0] = SOUND( "ghostmoan1" );
	gh.moan[1] = SOUND( "ghostmoan2" );
	gh.wail = SOUND( "ghostwail" );
	gh.slash = SOUND( "ghostslash" );
	gh.sink = SOUND( "splash" );
}

static void GhostPart( refEntity_t *re, qhandle_t shader, const byte *colour ) {
	re->customShader = shader;
	re->shaderRGBA[0] = colour[0];
	re->shaderRGBA[1] = colour[1];
	re->shaderRGBA[2] = colour[2];
	re->shaderRGBA[3] = colour[3];
	re->renderfx = RF_NOSHADOW;
	trap_R_AddRefEntityToScene( re );
}

void CG_Ghost( centity_t *cent ) {
	entityState_t	*s = &cent->currentState;
	int				look = s->generic1 % GHOST_LOOKS, age = cg.time - s->time, i;
	clientInfo_t	*ci = &ghostInfo[look];
	refEntity_t		legs, torso, head, thing;
	vec3_t			at, p, v, angles;
	byte			colour[4];
	float			there = 1, t, yaw, f;
	qboolean		bones = !( look & 1 ), swings = s->frame == GHOST_SWINGS;

	if ( bg_ships[2].state == SHIP_LOST || !ci->infoValid || !ci->legsModel ) {
		return;
	}
	VectorCopy( s->origin2, at );
	yaw = s->angles2[YAW];
	if ( cg.nextSnap && cent->interpolate ) {
		for ( i = 0 ; i < 3 ; i++ ) {
			at[i] += ( cent->nextState.origin2[i] - at[i] ) * cg.frameInterpolation;
		}
		yaw = LerpAngle( yaw, cent->nextState.angles2[YAW], cg.frameInterpolation );
	}
	VectorAdd( at, bg_ships[2].org, at );
	VectorCopy( at, cent->lerpOrigin );

	age = age < 0 ? 0 : age;
	if ( s->frame == GHOST_RISES ) {
		there = 0.25f + 0.75f * age / GHOST_RISE_TIME;
	} else if ( s->frame == GHOST_FADES ) {
		there = 1 - age / (float)GHOST_FADE_TIME;
	}
	there = there < 0 ? 0 : there > 1 ? 1 : there;
	t = cg.time * 0.001f + s->number * 1.7f;
	there *= 0.86f + 0.14f * sin( t * 7 ) * sin( t * 2.3f );
	at[2] += 2 + 3 * sin( t * 2.1f );		// (they don't quite touch the ground)
	if ( bones ) {
		Colour( colour, 0.58f * there, 0.86f * there, 0.8f * there, 0.6f * there );
	} else {
		Colour( colour, 0.5f * there, 0.86f * there, 0.58f * there, 0.62f * there );
	}

	memset( &legs, 0, sizeof( legs ) );
	memset( &torso, 0, sizeof( torso ) );
	memset( &head, 0, sizeof( head ) );
	if ( cent->pe.legs.animation == NULL || cent->pe.legs.frameTime < cg.time - 1000 ) {
		CG_ClearLerpFrame( ci, &cent->pe.legs, LEGS_WALK );
		CG_ClearLerpFrame( ci, &cent->pe.torso, TORSO_STAND2 );
	}
	CG_RunLerpFrame( ci, &cent->pe.legs, LEGS_WALK, 1.3f );
	// (a new swing: the other toggle bit, so that it starts again)
	CG_RunLerpFrame( ci, &cent->pe.torso, swings ? TORSO_ATTACK2 | ( ( s->time / 50 ) & 1 ? ANIM_TOGGLEBIT : 0 ) : TORSO_STAND2, swings ? 0.8f : 1 );
	legs.oldframe = cent->pe.legs.oldFrame;
	legs.frame = cent->pe.legs.frame;
	legs.backlerp = cent->pe.legs.backlerp;
	torso.oldframe = cent->pe.torso.oldFrame;
	torso.frame = cent->pe.torso.frame;
	torso.backlerp = cent->pe.torso.backlerp;

	VectorSet( angles, 0, yaw, 0 );
	AnglesToAxis( angles, legs.axis );
	VectorCopy( at, legs.origin );
	VectorCopy( at, legs.oldorigin );
	legs.hModel = ci->legsModel;
	GhostPart( &legs, ghostBody[look], colour );

	torso.hModel = ci->torsoModel;
	VectorSet( angles, ( swings ? 16 : 8 ) + 5 * sin( t * 1.3f ), 9 * sin( t * 2.6f ), 7 * sin( t * 1.9f ) );
	AnglesToAxis( angles, torso.axis );
	CG_PositionRotatedEntityOnTag( &torso, &legs, ci->legsModel, "tag_torso" );
	GhostPart( &torso, ghostBody[look], colour );

	head.hModel = ci->headModel;
	VectorSet( angles, 4 * sin( t * 3.1f ), 8 * sin( t * 0.9f ), ( ( s->number & 1 ) ? 14 : -14 ) + 6 * sin( t * 2.6f ) );
	AnglesToAxis( angles, head.axis );
	CG_PositionRotatedEntityOnTag( &head, &torso, ci->torsoModel, "tag_head" );
	GhostPart( &head, ghostHead[look], colour );

	memset( &thing, 0, sizeof( thing ) );
	thing.hModel = look & 2 ? gh.scarf : gh.hat;
	AxisCopy( head.axis, thing.axis );
	VectorMA( head.origin, bones ? 0.8f : -0.4f, head.axis[0], thing.origin );
	VectorMA( thing.origin, bones ? 3.6f : look == 1 ? 4.2f : 5.6f, head.axis[2], thing.origin );
	if ( !bones ) {
		for ( i = 0 ; i < 3 ; i++ ) {
			VectorScale( thing.axis[i], 1.2f, thing.axis[i] );
		}
		thing.nonNormalizedAxes = qtrue;
	}
	VectorCopy( thing.origin, thing.oldorigin );
	GhostPart( &thing, 0, colour );

	memset( &thing, 0, sizeof( thing ) );
	thing.hModel = gh.cutlass;
	AxisClear( thing.axis );
	CG_PositionEntityOnTag( &thing, &torso, ci->torsoModel, "tag_weapon" );
	GhostPart( &thing, 0, colour );

	// the eyes
	for ( i = -1 ; i <= 1 ; i += 2 ) {
		VectorMA( head.origin, bones ? 4.2f : 6.0f, head.axis[0], p );
		VectorMA( p, ( bones ? 1.3f : 2.0f ) * i, head.axis[1], p );
		VectorMA( p, bones ? 1.1f : 2.6f, head.axis[2], p );
		Sprite( gh.glow, p, bones ? 1.9f : 2.3f, 0, 0.6f * there, 1.0f * there, 0.7f * there, 1 );
	}
	// a cold light in the chest, and around it
	VectorCopy( torso.origin, p );
	p[2] += 12;
	f = 0.8f + 0.2f * sin( t * 5 );
	Sprite( gh.glow, p, 34, 0, 0.05f * there * f, 0.17f * there * f, 0.13f * there * f, 1 );
	if ( s->number % 3 == 0 ) {
		trap_R_AddLightToScene( p, 150 * there, 0.25f, 1, 0.75f );
	}

	// mist about the feet, and water that runs off them
	if ( cent->trailTime > cg.time || cent->trailTime < cg.time - 110 ) {
		cent->trailTime = cg.time;
		VectorSet( p, at[0] + crandom() * 12, at[1] + crandom() * 12, at[2] - 20 + random() * 8 );
		if ( p[2] < 4 ) {
			p[2] = 4;
			VectorSet( v, crandom() * 25, crandom() * 25, 12 + random() * 20 );
			Puff( gh.splash, p, v, 9 + rand() % 9, 0.8f, 1, 0.95f, 0.5f * there, 600 );
		} else {
			VectorSet( v, crandom() * 12, crandom() * 12, 8 + random() * 10 );
			Puff( gh.puff, p, v, 13 + rand() % 8, 0.45f, 0.85f, 0.75f, 0.28f * there, 900 );
		}
	}
	if ( s->number % 4 == 0 && s->frame != GHOST_FADES ) {
		trap_S_AddLoopingSound( s->number, at, vec3_origin, gh.wail );
	}
}

qboolean CG_GhostEvent( centity_t *cent, int event, vec3_t position ) {
	vec3_t	v, p;
	int		i, num = cent->currentState.otherEntityNum;

	if ( event != EV_GHOST ) {
		return qfalse;
	}
	switch ( cent->currentState.generic1 ) {
	case 0:			// up it comes
		for ( i = 0 ; i < 9 ; i++ ) {
			VectorSet( p, position[0] + crandom() * 26, position[1] + crandom() * 26, 3 );
			VectorSet( v, crandom() * 35, crandom() * 35, 30 + random() * 60 );
			Puff( i & 1 ? gh.splash : gh.puff, p, v, 14 + rand() % 14, 0.75f, 1, 0.92f, 0.65f, 1000 );
		}
		VectorSet( p, position[0], position[1], 10 );
		trap_S_StartSound( p, ENTITYNUM_WORLD, CHAN_AUTO, gh.sink );
		trap_S_StartSound( p, ENTITYNUM_WORLD, CHAN_AUTO, gh.moan[num & 1] );
		break;
	case 1:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, gh.slash );
		break;
	default:
		if ( num % 3 == 0 ) {
			trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, gh.moan[1] );
		}
		break;
	}
	return qtrue;
}

/*
============================================================
The undead crew: the same people, but solid. What they do: game/g_boarders.c
============================================================
*/

static struct {
	qhandle_t	body[GHOST_LOOKS], head[GHOST_LOOKS], hat, steel, bone[5];
	sfxHandle_t	chop, bones, horn;
} un;
static int		boardShip, boardSince, boardLeft;		// boardSince = 0: nobody's coming

void CG_BoardersRegister( void ) {
	static const char	*skins[GHOST_LOOKS] = { "undead_bones", "undead_biker", "undead_bones", "undead_ranger" };
	static const char	*heads[GHOST_LOOKS] = { "undead_bones", "undead_biker_h", "undead_bones", "undead_ranger_h" };
	static const char	*bones[5] = { "skull", "ribcage", "longbone", "pelvis", "longbone" };
	int		i;

	for ( i = 0 ; i < GHOST_LOOKS ; i++ ) {
		un.body[i] = trap_R_RegisterShader( va( "broadside/%s", skins[i] ) );
		un.head[i] = trap_R_RegisterShader( va( "broadside/%s", heads[i] ) );
	}
	for ( i = 0 ; i < 5 ; i++ ) {
		un.bone[i] = trap_R_RegisterModel( va( "models/gore/%s.md3", bones[i] ) );
	}
	un.hat = SHADER( "undead_hat" );
	un.steel = SHADER( "undead_steel" );
	un.chop = SOUND( "chop" );
	un.bones = SOUND( "bones" );
	un.horn = SOUND( "deadhorn" );
	boardSince = 0;
}

static void DeadPart( refEntity_t *re, qhandle_t shader, const vec3_t light ) {
	re->customShader = shader;
	VectorCopy( light, re->lightingOrigin );
	re->renderfx = RF_LIGHTING_ORIGIN | RF_MINLIGHT;
	trap_R_AddRefEntityToScene( re );
}

void CG_Boarder( centity_t *cent ) {
	entityState_t	*s = &cent->currentState;
	int				look = s->generic1 % GHOST_LOOKS, age = cg.time - s->time, i, anim, arms, toggle;
	clientInfo_t	*ci = &ghostInfo[look];
	refEntity_t		legs, torso, head, thing;
	vec3_t			at, p, v, angles;
	float			t, rate = 1.1f, armRate = 1;
	qboolean		bones = !( look & 1 ), dead = s->frame >= BOARD_FALLS;

	if ( s->frame == BOARD_GONE || !ci->infoValid || !ci->legsModel ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, at );
	t = cg.time * 0.001f + s->number * 1.7f;
	if ( dead && age > BOARD_LIES - 900 ) {
		at[2] -= ( age - ( BOARD_LIES - 900 ) ) * 0.02f;		// it crumbles into the deck
	}

	toggle = ( s->time / 50 ) & 1 ? ANIM_TOGGLEBIT : 0;		// (a new swing starts again)
	arms = TORSO_STAND2;
	switch ( s->frame ) {
	case BOARD_CLIMBS:
		anim = LEGS_WALKCR;
		rate = 1.5f;
		arms = TORSO_GESTURE;
		break;
	case BOARD_WALKS:
		anim = LEGS_RUN;
		break;
	case BOARD_SWINGS:
		anim = LEGS_WALK;
		arms = TORSO_ATTACK2 | toggle;
		armRate = 0.8f;
		break;
	case BOARD_CHOPS:
		anim = LEGS_IDLECR;
		arms = TORSO_ATTACK2 | toggle;
		armRate = 0.8f;
		break;
	default:
		anim = arms = s->number % 3 == 0 ? BOTH_DEATH1 : s->number % 3 == 1 ? BOTH_DEATH2 : BOTH_DEATH3;
		rate = 1;
		break;
	}
	memset( &legs, 0, sizeof( legs ) );
	memset( &torso, 0, sizeof( torso ) );
	memset( &head, 0, sizeof( head ) );
	if ( cent->pe.legs.animation == NULL || cent->pe.legs.frameTime < cg.time - 1000 ) {
		CG_ClearLerpFrame( ci, &cent->pe.legs, anim );
		CG_ClearLerpFrame( ci, &cent->pe.torso, arms );
	}
	CG_RunLerpFrame( ci, &cent->pe.legs, anim, rate );
	CG_RunLerpFrame( ci, &cent->pe.torso, arms, armRate );
	legs.oldframe = cent->pe.legs.oldFrame;
	legs.frame = cent->pe.legs.frame;
	legs.backlerp = cent->pe.legs.backlerp;
	torso.oldframe = cent->pe.torso.oldFrame;
	torso.frame = cent->pe.torso.frame;
	torso.backlerp = cent->pe.torso.backlerp;

	VectorSet( angles, s->frame == BOARD_CLIMBS ? -14 : 0, cent->lerpAngles[YAW], s->frame == BOARD_CLIMBS ? 7 * sin( t * 9 ) : 0 );
	AnglesToAxis( angles, legs.axis );
	VectorCopy( at, legs.origin );
	VectorCopy( at, legs.oldorigin );
	legs.hModel = ci->legsModel;
	DeadPart( &legs, un.body[look], at );

	torso.hModel = ci->torsoModel;
	VectorClear( angles );
	if ( !dead ) {
		VectorSet( angles, ( s->frame == BOARD_CHOPS ? 34 : 10 ) + 5 * sin( t * 3.3f ), 9 * sin( t * 2.6f ), 7 * sin( t * 1.9f ) );
	}
	AnglesToAxis( angles, torso.axis );
	CG_PositionRotatedEntityOnTag( &torso, &legs, ci->legsModel, "tag_torso" );
	DeadPart( &torso, un.body[look], at );

	head.hModel = ci->headModel;
	VectorClear( angles );
	if ( !dead ) {
		VectorSet( angles, 4 * sin( t * 3.1f ), 8 * sin( t * 0.9f ), ( ( s->number & 1 ) ? 14 : -14 ) + 6 * sin( t * 2.6f ) );
	}
	AnglesToAxis( angles, head.axis );
	CG_PositionRotatedEntityOnTag( &head, &torso, ci->torsoModel, "tag_head" );
	DeadPart( &head, un.head[look], at );

	memset( &thing, 0, sizeof( thing ) );
	thing.hModel = look & 2 ? gh.scarf : gh.hat;
	AxisCopy( head.axis, thing.axis );
	VectorMA( head.origin, bones ? 0.8f : -0.4f, head.axis[0], thing.origin );
	VectorMA( thing.origin, bones ? 3.6f : look == 1 ? 4.2f : 5.6f, head.axis[2], thing.origin );
	if ( !bones ) {
		for ( i = 0 ; i < 3 ; i++ ) {
			VectorScale( thing.axis[i], 1.2f, thing.axis[i] );
		}
		thing.nonNormalizedAxes = qtrue;
	}
	VectorCopy( thing.origin, thing.oldorigin );
	DeadPart( &thing, look & 2 ? trap_R_RegisterShader( "broadside/bandana" ) : un.hat, at );

	memset( &thing, 0, sizeof( thing ) );
	thing.hModel = gh.cutlass;
	AxisClear( thing.axis );
	CG_PositionEntityOnTag( &thing, &torso, ci->torsoModel, "tag_weapon" );
	DeadPart( &thing, un.steel, at );

	if ( dead ) {
		return;
	}
	for ( i = -1 ; i <= 1 ; i += 2 ) {
		VectorMA( head.origin, bones ? 4.2f : 6.0f, head.axis[0], p );
		VectorMA( p, ( bones ? 1.3f : 2.0f ) * i, head.axis[1], p );
		VectorMA( p, bones ? 1.1f : 2.6f, head.axis[2], p );
		Sprite( gh.glow, p, bones ? 1.7f : 2.0f, 0, 1, 0.45f, 0.1f, 1 );
	}
	// still wet
	if ( ( s->frame == BOARD_CLIMBS || age < 2500 ) && ( cent->trailTime > cg.time || cent->trailTime < cg.time - 70 ) ) {
		cent->trailTime = cg.time;
		VectorSet( p, at[0] + crandom() * 12, at[1] + crandom() * 12, at[2] - 20 + random() * 30 );
		VectorSet( v, crandom() * 12, crandom() * 12, -60 );
		Puff( gh.splash, p, v, 4 + rand() % 5, 0.8f, 0.95f, 1, 0.45f, 450 );
	}
}

static void BoardBones( const vec3_t at, float speed, int num ) {
	vec3_t	p, v;
	int		i;

	for ( i = 0 ; i < num && cg_gibs.integer ; i++ ) {
		VectorSet( p, at[0] + crandom() * 8, at[1] + crandom() * 8, at[2] + 20 - i * 5 );
		VectorSet( v, crandom() * speed, crandom() * speed, speed * 0.5f + random() * speed );
		CG_LaunchGib( p, v, un.bone[i % 5] );
	}
}

static void BoardDust( const vec3_t at, int num, float size, float r, float g, float b ) {
	vec3_t	p, v;
	int		i;

	for ( i = 0 ; i < num ; i++ ) {
		VectorSet( p, at[0] + crandom() * size * 0.6f, at[1] + crandom() * size * 0.6f, at[2] + crandom() * size * 0.6f );
		VectorSet( v, crandom() * size * 2, crandom() * size * 2, 10 + random() * size * 2 );
		Puff( gh.puff, p, v, size * ( 0.5f + random() * 0.6f ), r, g, b, 0.7f, 500 + rand() % 400 );
	}
}

qboolean CG_BoardEvent( centity_t *cent, int event, vec3_t position ) {
	entityState_t	*s = &cent->currentState;
	vec3_t			p, v, up;
	int				i;

	if ( event != EV_BOARD ) {
		return qfalse;
	}
	switch ( s->generic1 ) {
	case BOARD_COMES:
		boardShip = s->otherEntityNum2 & 1;
		boardSince = cg.time;
		boardLeft = s->eventParm;
		trap_S_StartLocalSound( un.horn, CHAN_LOCAL_SOUND );
		break;
	case BOARD_RISES:
		for ( i = 0 ; i < 9 ; i++ ) {
			VectorSet( p, position[0] + crandom() * 22, position[1] + crandom() * 26, 3 );
			VectorSet( v, crandom() * 35, crandom() * 35, 40 + random() * 90 );
			Puff( gh.splash, p, v, 14 + rand() % 14, 0.85f, 0.95f, 1, 0.7f, 900 );
		}
		VectorSet( p, position[0], position[1], 10 );
		trap_S_StartSound( p, ENTITYNUM_WORLD, CHAN_AUTO, gh.sink );
		if ( s->otherEntityNum & 1 ) {
			trap_S_StartSound( p, ENTITYNUM_WORLD, CHAN_AUTO, gh.moan[( s->otherEntityNum >> 1 ) & 1] );
		}
		break;
	case BOARD_SLASH:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, gh.slash );
		break;
	case BOARD_CHOP:
		VectorSet( p, position[0], position[1], position[2] - 18 );
		VectorSet( up, 0, 0, 1 );
		BoardDust( p, 3, 9, 0.6f, 0.5f, 0.38f );
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, un.chop );
		break;
	case BOARD_HURT:
		BoardDust( position, 3, 7, 0.75f, 0.78f, 0.62f );
		VectorSet( up, 0, 0, -60 );
		Puff( gh.splash, position, up, 7, 0.16f, 0.24f, 0.12f, 0.9f, 500 );
		break;
	case BOARD_KILLED:
		boardLeft = s->eventParm;
		BoardDust( position, 5, 14, 0.6f, 0.65f, 0.5f );
		BoardBones( position, 70, 1 );
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, un.bones );
		break;
	case BOARD_BURST:
		boardLeft = s->eventParm;
		BoardDust( position, 8, 22, 0.6f, 0.65f, 0.5f );
		BoardBones( position, 240, 8 );
		CG_KrakenBlood( position, 5 );
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, un.bones );
		break;
	case BOARD_OVER:
		boardSince = 0;
		break;
	}
	return qtrue;
}

// the sea boils along the ship they're coming for
void CG_AddBoarders( void ) {
	static int	next;
	vec3_t		p, v;
	float		y;

	if ( boardSince > cg.time || cg.time - boardSince > 90000 ) {
		boardSince = 0;			// (another match)
	}
	if ( !boardSince || ( cg.time < next && cg.time > next - 1000 ) ) {
		return;
	}
	next = cg.time + ( cg.time - boardSince < 9000 ? 18 : 60 );
	y = crandom() * 900;
	VectorSet( p, ( boardShip ? SHIP_GAP : -SHIP_GAP ) + ( rand() & 1 ? 1 : -1 ) * ( BG_ShipWidth( y ) + SHIP_WALL + 14 + random() * 70 ), y, 4 );
	VectorSet( v, crandom() * 16, crandom() * 16, 20 + rand() % 50 );
	Puff( rand() % 3 ? gh.puff : gh.splash, p, v, 12 + rand() % 20, 0.6f, 0.9f, 0.7f, 0.55f, 700 + rand() % 500 );
}

void CG_DrawBoarders( void ) {
	static float	colour[4] = { 0.6f, 1, 0.5f, 1 };
	const char		*text;

	if ( !boardSince || boardLeft <= 0 ) {
		return;
	}
	text = va( "UNDEAD: %i more to kill", boardLeft );
	CG_DrawStringExt( 320 - CG_DrawStrlen( text ) * 5, 40, text, colour, qtrue, qtrue, 10, 16, 0 );
}
