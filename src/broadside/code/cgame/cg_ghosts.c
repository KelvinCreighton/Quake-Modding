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
