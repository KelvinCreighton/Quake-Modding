// zerohour: what the clock (game/g_clock.c) and its guns (game/g_clockguns.c) look like,
// the rain, and the things that ride on the gears.

#include "cg_local.h"

typedef struct {
	int			time;			// when it was drawn last
	refEntity_t	part[3];
} pose_t;

typedef struct {
	int			start, end;		// end 0 = unused
	refEntity_t	part[3];
	vec3_t		move;			// from where it's drawn
	qboolean	steady;			// a ghost on the way back in time, doesn't jump about
} glitch_t;

typedef struct {
	int			start;
	vec3_t		org, axis[3];
	int			ground;
	int			time;
	float		radius;
} ridingPool_t;

#define MAX_GLITCHES		24
#define GLITCH_TIME			900
#define MAX_RIDING_POOLS	16
#define POOL_LIFE			20000

static pose_t			poses[MAX_CLIENTS];
static glitch_t			glitches[MAX_GLITCHES];
static int				nextGlitch;
static ridingPool_t		ridingPools[MAX_RIDING_POOLS];
static int				nextRidingPool;
static const entityState_t	*clockState;
static int				clockSeen;

static qhandle_t	holoShader, sparkShader, glowShader, beamShader, laserShader, rainShader, whiteShader;
static qhandle_t	bubbleShader, bubbleModel, cogModel, droneModel, gunShaders[3], icons[3];
static sfxHandle_t	rewindSound, cutSound, grindSound, cogRollSound;

void CG_ClockRegister( void ) {
	holoShader = trap_R_RegisterShader( "zerohour/holo" );
	sparkShader = trap_R_RegisterShader( "zerohour/spark" );
	glowShader = trap_R_RegisterShader( "zerohour/glow" );
	beamShader = trap_R_RegisterShader( "zerohour/rewindBeam" );
	laserShader = trap_R_RegisterShader( "zerohour/laser" );
	rainShader = trap_R_RegisterShader( "zerohour/rain" );
	whiteShader = trap_R_RegisterShader( "white" );
	bubbleShader = trap_R_RegisterShader( "zerohour/bubble" );
	bubbleModel = trap_R_RegisterModel( "models/zerohour/ball.md3" );
	cogModel = trap_R_RegisterModel( "models/zerohour/cog.md3" );
	droneModel = trap_R_RegisterModel( "models/zerohour/drone.md3" );
	gunShaders[0] = trap_R_RegisterShader( "zerohour/gunRewind" );
	gunShaders[1] = trap_R_RegisterShader( "zerohour/gunCog" );
	gunShaders[2] = trap_R_RegisterShader( "zerohour/gunBubble" );
	rewindSound = trap_S_RegisterSound( "sound/zerohour/rewind.wav", qfalse );
	cutSound = trap_S_RegisterSound( "sound/zerohour/cut.wav", qfalse );
	grindSound = trap_S_RegisterSound( "sound/zerohour/grind.wav", qfalse );
	cogRollSound = trap_S_RegisterSound( "sound/zerohour/cogroll.wav", qfalse );
	memset( poses, 0, sizeof( poses ) );
	memset( glitches, 0, sizeof( glitches ) );
	memset( ridingPools, 0, sizeof( ridingPools ) );
	clockState = NULL;
}

// from CG_RegisterWeapon
void CG_RegisterClockGun( weaponInfo_t *w, int weaponNum ) {
	if ( weaponNum == WP_REWIND ) {
		w->flashSound[0] = trap_S_RegisterSound( "sound/zerohour/fire_rewind.wav", qfalse );
		w->readySound = trap_S_RegisterSound( "sound/weapons/railgun/rg_hum.wav", qfalse );
		VectorSet( w->flashDlightColor, 0.2f, 0.9f, 1 );
	} else if ( weaponNum == WP_COG ) {
		w->flashSound[0] = trap_S_RegisterSound( "sound/zerohour/fire_cog.wav", qfalse );
		VectorSet( w->flashDlightColor, 1, 0.7f, 0.2f );
	} else {
		w->flashSound[0] = trap_S_RegisterSound( "sound/zerohour/fire_bubble.wav", qfalse );
		VectorSet( w->flashDlightColor, 0.8f, 0.2f, 1 );
	}
}

static void CG_Sprite( const vec3_t org, float radius, qhandle_t shader, float r, float g, float b ) {
	refEntity_t	re;

	memset( &re, 0, sizeof( re ) );
	re.reType = RT_SPRITE;
	VectorCopy( org, re.origin );
	re.radius = radius;
	re.rotation = rand() % 360;
	re.customShader = shader;
	re.shaderRGBA[0] = 255 * r;
	re.shaderRGBA[1] = 255 * g;
	re.shaderRGBA[2] = 255 * b;
	re.shaderRGBA[3] = 255;
	trap_R_AddRefEntityToScene( &re );
}

// a second layer over Quake 3's gun, so that you can tell which it is
void CG_ClockGunGlow( const refEntity_t *gun, int weaponNum ) {
	refEntity_t	re;

	if ( weaponNum < WP_REWIND || weaponNum > WP_BUBBLE ) {
		return;
	}
	re = *gun;
	re.customShader = gunShaders[weaponNum - WP_REWIND];
	trap_R_AddRefEntityToScene( &re );
}

// instead of the flash model. qfalse = not one of ours
qboolean CG_ClockGunFlash( const vec3_t org, int weaponNum ) {
	if ( weaponNum < WP_REWIND || weaponNum > WP_BUBBLE ) {
		return qfalse;
	}
	CG_Sprite( org, 5 + random() * 2, glowShader, weaponNum == WP_REWIND ? 0.2f : 0.8f, weaponNum == WP_BUBBLE ? 0.2f : 0.6f,
		weaponNum == WP_COG ? 0.1f : 0.9f );
	return qtrue;
}

static void CG_Beam3( const vec3_t from, const vec3_t to, qhandle_t shader, float r, float g, float b ) {
	refEntity_t	re;

	memset( &re, 0, sizeof( re ) );
	re.reType = RT_LIGHTNING;
	re.customShader = shader;
	VectorCopy( from, re.origin );
	VectorCopy( to, re.oldorigin );
	re.shaderRGBA[0] = 255 * r;
	re.shaderRGBA[1] = 255 * g;
	re.shaderRGBA[2] = 255 * b;
	re.shaderRGBA[3] = 255;
	trap_R_AddRefEntityToScene( &re );
}

static void CG_Sparks( const vec3_t org, int count, float speed, float r, float g, float b ) {
	localEntity_t	*le;
	refEntity_t		*re;
	int				i;

	for ( i = 0 ; i < count ; i++ ) {
		le = CG_AllocLocalEntity();
		re = &le->refEntity;
		le->leType = LE_MOVE_SCALE_FADE;
		le->leFlags = LEF_PUFF_DONT_SCALE;
		le->startTime = cg.time;
		le->endTime = cg.time + 250 + rand() % 350;
		le->lifeRate = 1.0f / ( le->endTime - le->startTime );
		le->color[0] = r;
		le->color[1] = g;
		le->color[2] = b;
		le->color[3] = 1;
		le->radius = 1.5f + random() * 1.5f;
		le->pos.trType = TR_GRAVITY;
		le->pos.trTime = cg.time;
		VectorCopy( org, le->pos.trBase );
		VectorSet( le->pos.trDelta, crandom() * speed, crandom() * speed, random() * speed * 1.4f );
		VectorCopy( org, re->origin );
		re->reType = RT_SPRITE;
		re->radius = le->radius;
		re->customShader = sparkShader;
		re->shaderRGBA[0] = 255 * r;
		re->shaderRGBA[1] = 255 * g;
		re->shaderRGBA[2] = 255 * b;
		re->shaderRGBA[3] = 255;
		re->shaderTime = cg.time / 1000.0f;
	}
}

// ------------------------------------------------------------ the machine

// from CG_Mover: the light of an axle
void CG_AxleColour( const entityState_t *s1, refEntity_t *ent ) {
	int		since = cg.time - s1->time;
	float	k;
	vec3_t	p;

	if ( s1->frame ) {
		// out, but for a flicker
		k = ( ( cg.time / 70 * 7919 ) % 13 ) < 3 ? 0.8f : 0.12f;
		ent->shaderRGBA[0] = 255 * k;
		ent->shaderRGBA[1] = 30 * k;
		ent->shaderRGBA[2] = 20 * k;
		VectorCopy( ent->origin, p );
		trap_R_AddLightToScene( p, 260, k, 0.1f * k, 0.05f * k );
		if ( rand() % 1000 < cg.frametime * 6 ) {
			p[0] += crandom() * 40;
			p[1] += crandom() * 40;
			p[2] += crandom() * 60;
			CG_Sparks( p, 6, 130, 1, 0.75f, 0.3f );
		}
	} else {
		k = since < 700 && since >= 0 && s1->time ? 1.0f : 0.72f + 0.2f * sin( cg.time * 0.004f );
		ent->shaderRGBA[0] = 40 * k;
		ent->shaderRGBA[1] = 235 * k;
		ent->shaderRGBA[2] = 255 * k;
	}
	ent->shaderRGBA[3] = 255;
}

// where teeth meet: red light and sparks, so you know
void CG_Mesh( centity_t *cent ) {
	float	fast = cent->currentState.generic1 * 0.01f;
	vec3_t	p;

	if ( fast < 0.05f ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, p );
	p[2] += 6;
	CG_Sprite( p, 13 + 3 * sin( cg.time * 0.012f ), glowShader, 0.75f * fast, 0.12f * fast, 0.05f * fast );
	trap_R_AddLightToScene( p, 110 + ( rand() & 15 ), fast, 0.2f * fast, 0.05f );
	trap_S_AddLoopingSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, grindSound );
	if ( rand() % 1000 < cg.frametime * 9 * fast ) {
		CG_Sparks( p, 2, 110, 1, 0.65f, 0.2f );
	}
}

void CG_Drone( centity_t *cent ) {
	refEntity_t	re;
	vec3_t		to, dir, angles, p;
	int			state = cent->currentState.generic1;

	memset( &re, 0, sizeof( re ) );
	re.hModel = droneModel;
	VectorCopy( cent->lerpOrigin, re.origin );
	re.origin[2] += 3 * sin( cg.time * 0.003f + cent->currentState.number );
	VectorCopy( re.origin, re.oldorigin );
	re.renderfx = RF_MINLIGHT;
	VectorSubtract( cent->currentState.origin2, re.origin, dir );
	vectoangles( dir, angles );
	angles[PITCH] = angles[ROLL] = 0;
	AnglesToAxis( angles, re.axis );
	trap_R_AddRefEntityToScene( &re );
	trap_R_AddLightToScene( re.origin, state ? 140 : 70, 0.1f, 1, 0.5f );
	if ( state != 2 ) {
		return;
	}
	VectorCopy( cent->currentState.origin2, to );
	to[0] += 14 * sin( cg.time * 0.0021f );
	to[1] += 14 * sin( cg.time * 0.0027f );
	to[2] += 40 * sin( cg.time * 0.0013f );
	VectorMA( re.origin, 12, re.axis[0], p );
	CG_Beam3( p, to, laserShader, 0.2f, 1, 0.5f );
	VectorNormalize( dir );
	VectorMA( to, -30, dir, to );
	CG_Sprite( to, 10 + random() * 6, glowShader, 0.2f, 1, 0.5f );
	if ( rand() % 1000 < cg.frametime * 12 ) {
		CG_Sparks( to, 3, 140, 0.5f, 1, 0.7f );
	}
}

void CG_ClockEntity( centity_t *cent ) {
	clockState = &cent->currentState;
	clockSeen = cg.time;
}

/*
Something lies on a mover: go along with it, from "from" until now. axis may be NULL
*/
void CG_Ride( vec3_t org, vec3_t axis[3], int ground, int from ) {
	vec3_t	was, tip, to, angles;
	int		i;

	if ( ground < MAX_CLIENTS || ground >= ENTITYNUM_WORLD || from >= cg.time ) {
		return;
	}
	VectorCopy( org, was );
	CG_AdjustPositionForMover( was, ground, from, cg.time, org, vec3_origin, angles );
	for ( i = 0 ; axis && i < 3 ; i++ ) {
		VectorMA( was, 32, axis[i], tip );
		CG_AdjustPositionForMover( tip, ground, from, cg.time, to, vec3_origin, angles );
		VectorSubtract( to, org, axis[i] );
		VectorScale( axis[i], 1.0f / 32, axis[i] );
	}
}

// blood on a gear, which Quake 3's marks can't do. From the gore, when somebody dies
void CG_RidingPool( const vec3_t org, float radius ) {
	ridingPool_t	*p;
	vec3_t			end, start;
	trace_t			tr;

	VectorCopy( org, start );
	VectorCopy( org, end );
	end[2] -= 70;
	CG_Trace( &tr, start, NULL, NULL, end, -1, CONTENTS_SOLID );
	if ( tr.fraction == 1 || tr.startsolid || tr.entityNum == ENTITYNUM_WORLD || tr.plane.normal[2] < 0.9f ) {
		return;
	}
	p = &ridingPools[nextRidingPool];
	nextRidingPool = ( nextRidingPool + 1 ) % MAX_RIDING_POOLS;
	p->start = p->time = cg.time;
	VectorCopy( tr.endpos, p->org );
	AxisClear( p->axis );
	p->ground = tr.entityNum;
	p->radius = radius;
}

static void CG_AddRidingPools( void ) {
	ridingPool_t	*p;
	polyVert_t		v[4];
	int				i, k, age;
	float			r, a, b, fade;

	for ( i = 0, p = ridingPools ; i < MAX_RIDING_POOLS ; i++, p++ ) {
		age = cg.time - p->start;
		if ( !p->start || age < 0 || age > POOL_LIFE ) {
			p->start = 0;
			continue;
		}
		CG_Ride( p->org, p->axis, p->ground, p->time );
		p->time = cg.time;
		r = p->radius * ( age < 900 ? 0.3f + 0.7f * sqrt( age / 900.0f ) : 1 );
		fade = age > POOL_LIFE - 2000 ? ( POOL_LIFE - age ) / 2000.0f : 1;
		for ( k = 0 ; k < 4 ; k++ ) {
			a = k == 0 || k == 3 ? -r : r;
			b = k < 2 ? -r : r;
			VectorMA( p->org, a, p->axis[0], v[k].xyz );
			VectorMA( v[k].xyz, b, p->axis[1], v[k].xyz );
			v[k].xyz[2] += 0.5f + i * 0.04f;
			v[k].st[0] = a > 0;
			v[k].st[1] = b > 0;
			v[k].modulate[0] = v[k].modulate[1] = v[k].modulate[2] = 255 - 130 * age / POOL_LIFE;
			v[k].modulate[3] = 255 * fade;
		}
		trap_R_AddPolyToScene( cgs.media.bloodDecalShader, 4, v );
	}
}

// ------------------------------------------------------------ glitches

// from CG_Player, every frame: this is what they look like now
void CG_ClockPose( int clientNum, const refEntity_t *legs, const refEntity_t *torso, const refEntity_t *head ) {
	pose_t	*p = &poses[clientNum];

	p->time = cg.time;
	p->part[0] = *legs;
	p->part[1] = *torso;
	p->part[2] = *head;
}

static void CG_AddGlitch( int clientNum, const vec3_t move, int start, int time, qboolean steady ) {
	glitch_t	*g;

	if ( clientNum < 0 || clientNum >= MAX_CLIENTS || !poses[clientNum].time || poses[clientNum].time < cg.time - 400 ) {
		return;
	}
	g = &glitches[nextGlitch];
	nextGlitch = ( nextGlitch + 1 ) % MAX_GLITCHES;
	memcpy( g->part, poses[clientNum].part, sizeof( g->part ) );
	VectorCopy( move, g->move );
	g->start = start;
	g->end = start + time;
	g->steady = steady;
}

// they died: a broken hologram stays for a moment
void CG_GlitchDeath( int clientNum ) {
	CG_AddGlitch( clientNum, vec3_origin, cg.time, GLITCH_TIME, qfalse );
}

static void CG_AddGlitches( void ) {
	int			i, k, c, seed;
	glitch_t	*g;
	refEntity_t	re;
	float		left, jump;

	for ( i = 0, g = glitches ; i < MAX_GLITCHES ; i++, g++ ) {
		if ( !g->end || cg.time < g->start ) {
			continue;
		}
		if ( cg.time >= g->end ) {
			g->end = 0;
			continue;
		}
		left = (float)( g->end - cg.time ) / ( g->end - g->start );
		for ( k = 0 ; k < 3 ; k++ ) {
			seed = ( cg.time / 55 + k * 7 + i ) * 7919;
			if ( !g->steady && seed % 5 == 0 ) {
				continue;		// this piece is gone for a moment
			}
			for ( c = 0 ; c < ( g->steady ? 1 : 2 ) ; c++ ) {
				re = g->part[k];
				re.customShader = holoShader;
				re.customSkin = 0;
				re.renderfx = 0;
				VectorAdd( re.origin, g->move, re.origin );
				if ( !g->steady ) {
					jump = ( ( seed / 7 ) % 21 - 10 ) * ( 1.6f - left ) + ( c ? 3 : -3 );
					VectorMA( re.origin, jump, cg.refdef.viewaxis[1], re.origin );
				}
				VectorCopy( re.origin, re.oldorigin );
				re.shaderRGBA[0] = ( c ? 255 : 20 ) * left;
				re.shaderRGBA[1] = ( c ? 30 : 220 ) * left;
				re.shaderRGBA[2] = ( c ? 160 : 255 ) * left;
				re.shaderRGBA[3] = 255;
				trap_R_AddRefEntityToScene( &re );
			}
		}
	}
}

// ------------------------------------------------------------ the guns

void CG_RewindBeam( const entityState_t *es, const vec3_t end ) {
	localEntity_t	*le;
	refEntity_t		*re;
	vec3_t			start, dir, p;
	int				i;
	float			len;

	VectorCopy( es->origin2, start );
	if ( es->clientNum == cg.snap->ps.clientNum && !cg.renderingThirdPerson ) {
		VectorMA( start, -5, cg.refdef.viewaxis[1], start );
		VectorMA( start, 14, cg.refdef.viewaxis[0], start );
	}
	start[2] -= 6;
	le = CG_AllocLocalEntity();
	le->leType = LE_FADE_RGB;
	le->startTime = cg.time;
	le->endTime = cg.time + 500;
	le->lifeRate = 1.0f / 500;
	VectorSet( le->color, 0.35f, 0.95f, 1 );
	le->color[3] = 1;
	re = &le->refEntity;
	re->reType = RT_RAIL_CORE;
	re->customShader = beamShader;
	re->shaderTime = cg.time / 1000.0f;
	VectorCopy( start, re->origin );
	VectorCopy( end, re->oldorigin );
	re->shaderRGBA[0] = 90;
	re->shaderRGBA[1] = 240;
	re->shaderRGBA[2] = re->shaderRGBA[3] = 255;
	AxisClear( re->axis );

	VectorSubtract( end, start, dir );
	len = VectorNormalize( dir );
	for ( i = 1 ; i < 12 && i * 90 < len ; i++ ) {
		VectorMA( start, i * 90, dir, p );
		CG_Sparks( p, 1, 25, 0.4f, 0.95f, 1 );
	}
	if ( es->eventParm != 255 ) {
		CG_Sparks( end, 8, 130, 0.4f, 0.95f, 1 );
	}
}

// somebody goes back: ghosts all the way
void CG_RewindGhosts( const entityState_t *es, const vec3_t from ) {
	vec3_t	move, d, p;
	int		i;

	VectorSubtract( es->origin2, from, d );
	for ( i = 0 ; i <= 7 ; i++ ) {
		VectorScale( d, i / 7.0f, move );
		CG_AddGlitch( es->otherEntityNum, move, cg.time + i * 45, 450, qtrue );
	}
	VectorCopy( from, p );
	trap_S_StartSound( p, ENTITYNUM_WORLD, CHAN_AUTO, rewindSound );
	VectorCopy( es->origin2, p );
	trap_S_StartSound( p, ENTITYNUM_WORLD, CHAN_AUTO, rewindSound );
	CG_Sparks( p, 14, 160, 0.4f, 0.95f, 1 );
	if ( es->otherEntityNum == cg.snap->ps.clientNum ) {
		CG_CenterPrint( "REWIND", SCREEN_HEIGHT * 0.3f, BIGCHAR_WIDTH );
	}
}

void CG_CogEvent( centity_t *cent, qboolean gone ) {
	if ( gone ) {
		CG_Sparks( cent->lerpOrigin, 14, 190, 1, 0.75f, 0.25f );
	}
	trap_S_StartSound( NULL, cent->currentState.number, CHAN_AUTO, cutSound );
}

void CG_Cog( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	refEntity_t		re;
	vec3_t			dir, n, p;
	float			w, s, c;
	int				i;

	memset( &re, 0, sizeof( re ) );
	re.hModel = cogModel;
	re.renderfx = RF_MINLIGHT | RF_NOSHADOW;
	VectorCopy( cent->lerpOrigin, re.origin );
	if ( es->generic1 ) {
		// stuck, and shaking
		VectorSet( dir, 1, 0, 0 );
		VectorSet( n, 0, 0, 1 );
		w = 0.2f * sin( cg.time * 0.09f );
		VectorCopy( cent->lerpOrigin, p );
		if ( rand() % 1000 < cg.frametime * 25 ) {
			CG_Sparks( p, 3, 170, 1, 0.75f, 0.25f );
		}
	} else {
		if ( VectorNormalize2( es->pos.trDelta, dir ) == 0 ) {
			VectorSet( dir, 1, 0, 0 );
		}
		VectorCopy( es->origin2, n );
		if ( VectorLengthSquared( n ) < 0.5f ) {
			VectorSet( n, 0, 0, 1 );
		} else {
			if ( rand() % 1000 < cg.frametime * 20 ) {
				VectorMA( cent->lerpOrigin, -8, n, p );
				CG_Sparks( p, 1, 70, 1, 0.75f, 0.25f );
			}
		}
		VectorMA( n, -DotProduct( n, dir ), dir, n );
		if ( VectorNormalize( n ) == 0 ) {
			PerpendicularVector( n, dir );
		}
		w = -( cg.time % 100000 ) * 0.045f;
		trap_S_AddLoopingSound( es->number, cent->lerpOrigin, vec3_origin, cogRollSound );
	}
	// it turns round the axis that is across the way it goes
	s = sin( w );
	c = cos( w );
	for ( i = 0 ; i < 3 ; i++ ) {
		re.axis[0][i] = dir[i] * c + n[i] * s;
		re.axis[2][i] = n[i] * c - dir[i] * s;
	}
	CrossProduct( re.axis[2], re.axis[0], re.axis[1] );
	VectorCopy( re.origin, re.oldorigin );
	trap_R_AddRefEntityToScene( &re );
	trap_R_AddLightToScene( re.origin, 90, 1, 0.6f, 0.2f );
}

void CG_BubbleShot( centity_t *cent ) {
	CG_Sprite( cent->lerpOrigin, 12 + 2 * sin( cg.time * 0.02f ), glowShader, 0.75f, 0.25f, 1 );
	CG_Sprite( cent->lerpOrigin, 5, glowShader, 1, 0.8f, 1 );
	trap_R_AddLightToScene( cent->lerpOrigin, 150, 0.7f, 0.2f, 1 );
}

void CG_Bubble( centity_t *cent ) {
	refEntity_t	re;
	float		k, r;
	int			i;

	k = ( cg.time - cent->currentState.time ) / 300.0f;
	r = ( cent->currentState.time2 - cg.time ) / 400.0f;
	k = k > 1 ? 1 : k < 0.05f ? 0.05f : k;
	r = r > 1 ? 1 : r < 0.05f ? 0.05f : r;
	k *= r;
	memset( &re, 0, sizeof( re ) );
	re.hModel = bubbleModel;			// (its radius is 64)
	re.customShader = bubbleShader;
	VectorCopy( cent->lerpOrigin, re.origin );
	VectorCopy( cent->lerpOrigin, re.oldorigin );
	AxisClear( re.axis );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorScale( re.axis[i], k * BUBBLE_RADIUS / 64.0f, re.axis[i] );
	}
	re.nonNormalizedAxes = qtrue;
	re.renderfx = RF_NOSHADOW;
	re.shaderRGBA[0] = re.shaderRGBA[1] = re.shaderRGBA[2] = re.shaderRGBA[3] = 255;
	trap_R_AddRefEntityToScene( &re );
	trap_R_AddLightToScene( cent->lerpOrigin, 260 * k, 0.45f, 0.1f, 0.7f );
}

// ------------------------------------------------------------ rain

#define RAIN_DROPS		170
#define RAIN_BOX		620.0f
#define RAIN_SPEED		1500.0f

static float Rain_Wrap( float at, float middle ) {
	at = ( at - middle ) / ( 2 * RAIN_BOX ) + 0.5f;
	at -= floor( at );
	return middle + ( at - 0.5f ) * 2 * RAIN_BOX;
}

static void CG_AddRain( void ) {
	int			i;
	polyVert_t	v[4];
	vec3_t		p, side, eye;
	float		fall = ( cg.time % 1000000 ) * 0.001f * RAIN_SPEED;

	VectorCopy( cg.refdef.vieworg, eye );
	if ( fabs( eye[0] ) < CLOCK_HALF - RAIN_BOX && fabs( eye[1] ) < CLOCK_HALF - RAIN_BOX && eye[2] < CLOCK_ROOF - RAIN_BOX ) {
		return;
	}
	for ( i = 0 ; i < RAIN_DROPS ; i++ ) {
		p[0] = Rain_Wrap( i * 397.31f, eye[0] );
		p[1] = Rain_Wrap( i * 941.77f, eye[1] );
		p[2] = Rain_Wrap( i * 613.13f - fall * ( 0.9f + ( i & 7 ) * 0.03f ), eye[2] );
		// not in the tower, nor below the balcony round it
		if ( fabs( p[0] ) < CLOCK_HALF + 8 && fabs( p[1] ) < CLOCK_HALF + 8 && p[2] < CLOCK_ROOF + 4 ) {
			continue;
		}
		if ( fabs( p[0] ) < CLOCK_HALF + 200 && fabs( p[1] ) < CLOCK_HALF + 200 && p[2] < 768 && p[2] > 500 ) {
			continue;
		}
		side[0] = p[1] - eye[1];
		side[1] = eye[0] - p[0];
		side[2] = 0;
		if ( VectorNormalize( side ) < 30 ) {
			continue;
		}
		VectorMA( p, -0.45f, side, v[0].xyz );
		VectorMA( p, 0.45f, side, v[1].xyz );
		VectorCopy( v[1].xyz, v[2].xyz );
		VectorCopy( v[0].xyz, v[3].xyz );
		v[2].xyz[2] += 46;
		v[3].xyz[2] += 46;
		v[0].st[0] = v[3].st[0] = 0;
		v[1].st[0] = v[2].st[0] = 1;
		v[0].st[1] = v[1].st[1] = 1;
		v[2].st[1] = v[3].st[1] = 0;
		*(int *)v[0].modulate = *(int *)v[1].modulate = *(int *)v[2].modulate = *(int *)v[3].modulate = -1;
		trap_R_AddPolyToScene( rainShader, 4, v );
	}
}

// once a frame, from CG_DrawActiveFrame
void CG_AddClock( void ) {
	CG_AddRidingPools();
	CG_AddGlitches();
	CG_AddRain();
}

// ------------------------------------------------------------ on the screen

void CG_DrawClock( void ) {
	static const char	*names[] = { "GEARS", "LIFTS", "PIT", "BRIDGE" };
	int					left, i, x, y, n;
	char				*s;
	vec4_t				c, back;

	if ( cg.snap->ps.stats[STAT_SLOW] ) {
		VectorSet( c, 0.45f, 0.1f, 0.7f );
		c[3] = 0.16f;
		CG_FillRect( 0, 0, 640, 480, c );
	}
	if ( !clockState || cg.time - clockSeen > 1000 || cg.showScores ) {
		return;
	}
	left = ( clockState->time - cg.time + 999 ) / 1000;
	if ( left < 0 ) {
		left = 0;
	}
	VectorSet( back, 0, 0, 0 );
	back[3] = 0.45f;
	if ( left <= 10 ) {
		// here it comes
		VectorSet( c, 1, 0.12f, 0.35f );
		c[3] = 0.55f + 0.45f * sin( cg.time * 0.0125f );
		s = va( "THE CLOCK STRIKES IN %i", left );
		CG_DrawStringExt( 320 - strlen( s ) * 5, 34, s, c, qfalse, qtrue, 10, 16, 0 );
	} else {
		VectorSet( c, 0.25f, 0.95f, 1 );
		c[3] = 0.9f;
		s = va( "%i:%02i", left / 60, left % 60 );
		n = strlen( s ) * 8;
		CG_FillRect( 320 - n / 2 - 6, 4, n + 12, 18, back );
		CG_FillRect( 320 - n / 2 - 6, 21, ( n + 12 ) * ( left * 1000.0f / STRIKE_TIME ), 1.5f, c );
		CG_DrawStringExt( 320 - n / 2, 6, s, c, qfalse, qtrue, 8, 14, 0 );
	}
	if ( cg.time - clockState->time2 < 2500 && clockState->time2 ) {
		VectorSet( c, 1, 1, 1 );
		c[3] = 1 - ( cg.time - clockState->time2 ) / 2500.0f;
		s = "EVERYTHING TURNS THE OTHER WAY";
		CG_DrawStringExt( 320 - strlen( s ) * 4, 54, s, c, qfalse, qtrue, 8, 14, 0 );
		c[3] *= 0.35f;
		if ( cg.time - clockState->time2 < 350 ) {
			CG_FillRect( 0, 0, 640, 480, c );
		}
	}
	y = 26;
	VectorSet( c, 1, 0.45f, 0.1f );
	c[3] = 0.7f + 0.3f * sin( cg.time * 0.008f );
	for ( i = n = 0 ; i < 4 ; i++ ) {
		n += ( clockState->frame & ( 1 << i ) ) ? strlen( names[i] ) + 9 : 0;
	}
	x = 320 - n * 3;
	for ( i = 0 ; i < 4 && left > 10 ; i++ ) {
		if ( clockState->frame & ( 1 << i ) ) {
			s = va( "%s STOPPED ", names[i] );
			CG_DrawStringExt( x, y, s, c, qfalse, qtrue, 6, 10, 0 );
			x += strlen( s ) * 6;
		}
	}
}

// ------------------------------------------------------------ for cg_gore.c, which slagworks shares

const float *CG_Conveyor( int entityNum ) {
	return NULL;
}

float CG_LavaTop( const vec3_t p ) {
	return NO_LAVA;
}

void CG_LavaFlare( const vec3_t p, float size ) {
}

void CG_SlagCorpse( const vec3_t org, int age, int *next ) {
}

void CG_SlagHeat( refEntity_t *re, float heat ) {
}
