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

void CG_ZombieEyes( const refEntity_t *head, float bright, qboolean bones ) {
	refEntity_t	re;
	int			i;

	if ( bright <= 0 ) {
		return;
	}
	memset( &re, 0, sizeof( re ) );
	re.reType = RT_SPRITE;
	re.customShader = eyeShader;
	re.radius = bones ? 1.3f : 2.0f;
	re.shaderRGBA[0] = 120 * bright;
	re.shaderRGBA[1] = 255 * bright;
	re.shaderRGBA[2] = 70 * bright;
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
