/*
broadside: the crows of the crow's nest. What they do: game/g_crows.c
*/
#include "cg_ships.h"

static struct {
	qhandle_t	body, wing, feather, puff;
	sfxHandle_t	caw[2], peck;
} cr;

void CG_CrowsRegister( void ) {
	cr.body = MODEL( "crow" );
	cr.wing = MODEL( "crowwing" );
	cr.feather = MODEL( "crowfeather" );
	cr.puff = SHADER( "puff" );
	cr.caw[0] = SOUND( "caw1" );
	cr.caw[1] = SOUND( "caw2" );
	cr.peck = SOUND( "stab" );
}

void CG_Crow( centity_t *cent ) {
	entityState_t	*s = &cent->currentState;
	refEntity_t		re;
	vec3_t			angles, axis[3], turn[3], a;
	float			flap;
	int				i, side;

	VectorCopy( cent->lerpAngles, angles );
	AnglesToAxis( angles, axis );
	Model( cr.body, cent->lerpOrigin, angles, 1.5f );
	// in a dive the wings lie back, or they beat
	flap = s->frame ? 24 + 6 * sin( cg.time * 0.03f + s->number ) : 8 + 46 * sin( cg.time * 0.019f + s->number * 2 );
	for ( side = -1 ; side <= 1 ; side += 2 ) {
		memset( &re, 0, sizeof( re ) );
		re.hModel = cr.wing;
		// (the right one is the left one turned round)
		VectorSet( a, 0, side < 0 ? 180 : ( s->frame ? 32 : 0 ), flap );
		if ( side < 0 && s->frame ) {
			a[YAW] = 148;
		}
		AnglesToAxis( a, turn );
		MatrixMultiply( turn, axis, re.axis );
		for ( i = 0 ; i < 3 ; i++ ) {
			VectorScale( re.axis[i], 1.5f, re.axis[i] );
		}
		re.nonNormalizedAxes = qtrue;
		VectorMA( cent->lerpOrigin, 1.5f, axis[2], re.origin );
		VectorMA( re.origin, side * 1.5f, axis[1], re.origin );
		VectorCopy( re.origin, re.oldorigin );
		re.renderfx = RF_NOSHADOW;
		trap_R_AddRefEntityToScene( &re );
	}
}

qboolean CG_CrowEvent( centity_t *cent, int event, vec3_t position ) {
	vec3_t	up, v;
	int		i, n = 0;

	if ( event != EV_CROW ) {
		return qfalse;
	}
	VectorSet( up, 0, 0, 1 );
	switch ( cent->currentState.generic1 ) {
	case CROW_CAWS:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, cr.caw[rand() & 1] );
		break;
	case CROW_PECKS:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, cr.peck );
		n = 1;
		break;
	case CROW_DIES:
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, cr.caw[1] );
		VectorSet( v, 0, 0, 10 );
		Puff( cr.puff, position, v, 14, 0.12f, 0.12f, 0.14f, 0.7f, 500 );
		n = 9;
		break;
	}
	for ( i = 0 ; i < n ; i++ ) {
		Junk( cr.feather, position, up, 90, 1.4f, 2500 );
	}
	return qtrue;
}
