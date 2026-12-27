// zerog: gravity on the screen: the view that rolls over, what the guns and the reactor look
// like, the dust that shows which way things fall, and the line at the bottom of the screen.
// How gravity itself works is in ../game/bg_gravity.c.

#include "cg_local.h"

static qhandle_t	sparkShader, glowShader, beamShader, wellShader, holeShader, ringShader, dustShader, gunShaders[3];
static qhandle_t	flipShell, heavyShell, heartShader, whiteShader;
static qhandle_t	ballModel, ringModel;
static sfxHandle_t	flipSound, openSound, burstSound, anchorSound, turnSound, warnSound, rollSound, adriftSound;

const char *cg_gravNames[GRAV_NUM] = { "CYAN", "ORANGE", "GREEN", "PINK", "YELLOW", "VIOLET" };

void CG_GravRegister( void ) {
	sparkShader = trap_R_RegisterShader( "zerog/spark" );
	glowShader = trap_R_RegisterShader( "zerog/glow" );
	beamShader = trap_R_RegisterShader( "zerog/beam" );
	wellShader = trap_R_RegisterShader( "zerog/well" );
	holeShader = trap_R_RegisterShader( "zerog/hole" );
	ringShader = trap_R_RegisterShader( "zerog/ring" );
	dustShader = trap_R_RegisterShader( "zerog/dust" );
	flipShell = trap_R_RegisterShader( "zerog/flipShell" );
	heavyShell = trap_R_RegisterShader( "zerog/heavyShell" );
	heartShader = trap_R_RegisterShader( "zerog/heart" );
	whiteShader = trap_R_RegisterShader( "white" );
	gunShaders[0] = trap_R_RegisterShader( "zerog/gunFlip" );
	gunShaders[1] = trap_R_RegisterShader( "zerog/gunWell" );
	gunShaders[2] = trap_R_RegisterShader( "zerog/gunAnchor" );
	ballModel = trap_R_RegisterModel( "models/zerog/ball.md3" );
	ringModel = trap_R_RegisterModel( "models/zerog/ring.md3" );
	flipSound = trap_S_RegisterSound( "sound/zerog/flip.wav", qfalse );
	openSound = trap_S_RegisterSound( "sound/zerog/open.wav", qfalse );
	burstSound = trap_S_RegisterSound( "sound/zerog/burst.wav", qfalse );
	anchorSound = trap_S_RegisterSound( "sound/zerog/anchor.wav", qfalse );
	turnSound = trap_S_RegisterSound( "sound/zerog/turn.wav", qfalse );
	warnSound = trap_S_RegisterSound( "sound/zerog/warn.wav", qfalse );
	rollSound = trap_S_RegisterSound( "sound/zerog/roll.wav", qfalse );
	adriftSound = trap_S_RegisterSound( "sound/zerog/adrift.wav", qfalse );
}

int CG_ViewDown( void ) {
	return cg.predictedPlayerState.stats[STAT_DOWN] % GRAV_NUM;
}

// ------------------------------------------------------------ rolling over
/*
On a curve what's up for a player leans over bit by bit, with where they are (BG_Frame), so there's
nothing to do here. But falling into another zone it's somewhere else at once. Then what you see
follows: "from" is the rotation between the last picture and the new one, and it fades to none.
*/
typedef struct {
	int		down;
	vec3_t	up;				// of the frame (BG_Frame) last time
	int		start;			// 0 = isn't turning
	int		time;			// ms it takes
	qboolean	going;		// was turning already when this one began
	vec3_t	pivot;			// axis of the rotation...
	float	angle;			// ...and how much, degrees
	vec3_t	last[3];		// as it was drawn
	vec3_t	at, shift;		// the same for the place of the eye
	int		shiftStart, shiftTime;
	int		seen;			// cg.time
} roll_t;

static roll_t	viewRoll, playerRoll[MAX_CLIENTS];

// the rotation that turns "to" into "from", as axis and angle
static void Roll_Between( vec3_t from[3], vec3_t to[3], vec3_t pivot, float *angle ) {
	float	m[3][3], q[4], t, s;
	int		i, j, k;

	for ( i = 0 ; i < 3 ; i++ ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			m[i][j] = from[0][i] * to[0][j] + from[1][i] * to[1][j] + from[2][i] * to[2][j];
		}
	}
	t = m[0][0] + m[1][1] + m[2][2];
	if ( t > 0 ) {
		s = sqrt( t + 1 ) * 2;
		q[3] = 0.25f * s;
		q[0] = ( m[2][1] - m[1][2] ) / s;
		q[1] = ( m[0][2] - m[2][0] ) / s;
		q[2] = ( m[1][0] - m[0][1] ) / s;
	} else {
		i = m[1][1] > m[0][0] ? 1 : 0;
		if ( m[2][2] > m[i][i] ) {
			i = 2;
		}
		j = ( i + 1 ) % 3;
		k = ( i + 2 ) % 3;
		t = m[i][i] - m[j][j] - m[k][k] + 1;
		s = sqrt( t > 0 ? t : 0 ) * 2;
		if ( s < 0.001f ) {
			*angle = 0;
			return;
		}
		q[i] = 0.25f * s;
		q[3] = ( m[k][j] - m[j][k] ) / s;
		q[j] = ( m[j][i] + m[i][j] ) / s;
		q[k] = ( m[k][i] + m[i][k] ) / s;
	}
	VectorSet( pivot, q[0], q[1], q[2] );
	s = VectorNormalize( pivot );
	*angle = 2 * atan2( s, q[3] ) * 180 / M_PI;
	if ( *angle > 180 ) {
		*angle -= 360;
	}
}

static float Fade( int start, int time, qboolean going ) {
	float	f;

	if ( !start || time <= 0 ) {
		return 0;
	}
	f = (float)( cg.time - start ) / time;
	if ( f >= 1 || f < 0 ) {
		return 0;
	}
	return going ? ( 1 - f ) * ( 1 - f ) : 1 - f * f * ( 3 - 2 * f );
}

static float Roll_Left( const roll_t *r ) {
	return Fade( r->start, r->time, r->going );
}

static void Roll_Apply( const roll_t *r, vec3_t axis[3] ) {
	float	f = Roll_Left( r );
	vec3_t	v;
	int		i;

	if ( f <= 0 || r->angle == 0 ) {
		return;
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorCopy( axis[i], v );
		RotatePointAroundVector( axis[i], r->pivot, v, r->angle * f );
	}
}

static qboolean Roll_Run( roll_t *r, const vec3_t up, vec3_t axis[3], qboolean jump ) {
	qboolean	began = qfalse;

	if ( jump || r->seen < cg.time - 300 || r->seen > cg.time ) {
		r->start = 0;
	} else if ( DotProduct( up, r->up ) < 0.96f && zg_roll.integer > 0 ) {
		r->going = Roll_Left( r ) > 0.02f;
		Roll_Between( r->last, axis, r->pivot, &r->angle );
		r->start = cg.time;
		// right over takes a bit longer than a quarter
		r->time = zg_roll.integer * ( 0.7f + fabs( r->angle ) / 300 );
		began = qtrue;
	}
	VectorCopy( up, r->up );
	r->seen = cg.time;
	Roll_Apply( r, axis );
	VectorCopy( axis[0], r->last[0] );
	VectorCopy( axis[1], r->last[1] );
	VectorCopy( axis[2], r->last[2] );
	return began;
}

vec3_t	cg_gravFrame[3];		// of the player whose eyes we have

void CG_GravFrame( void ) {
	BG_PlayerFrame( &cg.predictedPlayerState, cg_gravFrame );
}

// cg.refdef was in the frame of the player until here
void CG_GravView( void ) {
	static int	spawned, client;
	qboolean	jump, began;
	int			down = CG_ViewDown();
	float		f;
	trace_t		tr;
	vec3_t		eye;
	static vec3_t	mins = { -3, -3, -3 }, maxs = { 3, 3, 3 };

	BG_FrameToWorld( cg_gravFrame, cg.refdef.vieworg, cg.refdef.vieworg );
	BG_FrameAxis( cg_gravFrame, cg.refdef.viewaxis );

	jump = cg.predictedPlayerState.persistant[PERS_SPAWN_COUNT] != spawned || cg.thisFrameTeleport
		|| cg.predictedPlayerState.clientNum != client || cg.predictedPlayerState.pm_type == PM_SPECTATOR;
	spawned = cg.predictedPlayerState.persistant[PERS_SPAWN_COUNT];
	client = cg.predictedPlayerState.clientNum;
	VectorCopy( cg.refdef.vieworg, eye );
	began = Roll_Run( &viewRoll, cg_gravFrame[2], cg.refdef.viewaxis, jump );
	if ( jump ) {
		viewRoll.shiftStart = 0;
	} else if ( zg_roll.integer > 0 && ( began || down != viewRoll.down ) ) {
		// the eyes aren't where they'd have been: go there bit by bit
		VectorMA( viewRoll.at, cg.frametime * 0.001f, cg.predictedPlayerState.velocity, viewRoll.shift );
		VectorSubtract( viewRoll.shift, eye, viewRoll.shift );
		viewRoll.shiftStart = VectorLength( viewRoll.shift ) > 120 ? 0 : cg.time;
		viewRoll.shiftTime = began ? viewRoll.time : 150;
	}
	if ( began ) {
		trap_S_StartLocalSound( rollSound, CHAN_LOCAL_SOUND );
	}
	viewRoll.down = down;
	f = Fade( viewRoll.shiftStart, viewRoll.shiftTime, qfalse );
	if ( f > 0 ) {
		VectorMA( eye, f, viewRoll.shift, cg.refdef.vieworg );
		// (the way between the two can go round a corner)
		trap_CM_BoxTrace( &tr, eye, cg.refdef.vieworg, mins, maxs, 0, CONTENTS_SOLID );
		if ( !tr.startsolid ) {
			VectorCopy( tr.endpos, cg.refdef.vieworg );
		}
	}
	VectorCopy( cg.refdef.vieworg, viewRoll.at );
	if ( zg_watch.integer ) {		// for tests: every picture
		CG_Printf( "VIEW %i %i %i %f %f %f %f %f %f %f %f %f %i %i %i %f %f %f\n", cg.time, down, cg.predictedPlayerState.groundEntityNum != ENTITYNUM_NONE,
			cg.refdef.vieworg[0], cg.refdef.vieworg[1], cg.refdef.vieworg[2],
			cg.refdef.viewaxis[0][0], cg.refdef.viewaxis[0][1], cg.refdef.viewaxis[0][2],
			cg.refdef.viewaxis[2][0], cg.refdef.viewaxis[2][1], cg.refdef.viewaxis[2][2],
			(int)cg.predictedPlayerState.velocity[0], (int)cg.predictedPlayerState.velocity[1], (int)cg.predictedPlayerState.velocity[2],
			cg.predictedPlayerState.origin[0], cg.predictedPlayerState.origin[1], cg.predictedPlayerState.origin[2] );
	}
}

// the gun in your hands
void CG_GravWeapon( vec3_t axis[3] ) {
	BG_FrameAxis( cg_gravFrame, axis );
	Roll_Apply( &viewRoll, axis );
}

void CG_PlayerFrame( const centity_t *cent, vec3_t axis[3] ) {
	BG_Frame( cent->lerpOrigin, cg.time, cent->currentState.time2 % GRAV_NUM, axis );
}

// before their angles are worked out: these count from another side now
void CG_GravPlayerTurn( centity_t *cent ) {
	int		num = cent->currentState.number, down = cent->currentState.time2 % GRAV_NUM;
	vec3_t	from[3], to[3];
	float	d;

	if ( num >= MAX_CLIENTS || playerRoll[num].down == down ) {
		return;
	}
	BG_Frame( cent->lerpOrigin, cg.time, playerRoll[num].down, from );
	BG_Frame( cent->lerpOrigin, cg.time, down, to );
	playerRoll[num].down = down;
	if ( DotProduct( from[2], to[2] ) > 0.86f ) {
		d = atan2( DotProduct( from[0], to[1] ), DotProduct( from[0], to[0] ) ) * 180 / M_PI;
		cent->pe.legs.yawAngle = AngleMod( cent->pe.legs.yawAngle + d );
		cent->pe.torso.yawAngle = AngleMod( cent->pe.torso.yawAngle + d );
	} else {
		// don't let the body turn round to the new yaw too
		cent->pe.legs.yawAngle = cent->pe.torso.yawAngle = cent->lerpAngles[YAW];
		cent->pe.legs.yawing = cent->pe.torso.yawing = qfalse;
	}
}

// the legs of a player; the rest hangs on those
void CG_GravPlayer( centity_t *cent, vec3_t axis[3] ) {
	vec3_t	frame[3];

	CG_PlayerFrame( cent, frame );
	BG_FrameAxis( frame, axis );
	if ( cent->currentState.number < MAX_CLIENTS ) {
		Roll_Run( &playerRoll[cent->currentState.number], frame[2], axis, qfalse );
		if ( zg_watch.integer > 1 ) {
			CG_Printf( "BODY %i %i %f %f %f %f %f %f %f %f %f\n", cent->currentState.number, cg.time, cent->lerpOrigin[0], cent->lerpOrigin[1], cent->lerpOrigin[2],
				axis[0][0], axis[0][1], axis[0][2], axis[2][0], axis[2][1], axis[2][2] );
		}
	}
}

// CG_Trace for the code that thinks up is +Z
// (the box doesn't turn: only for ones that are the same on all sides)
void CG_TraceTurned( trace_t *result, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int skipNumber, int mask ) {
	vec3_t	s, e;

	BG_FrameToWorld( cg_gravFrame, start, s );
	BG_FrameToWorld( cg_gravFrame, end, e );
	CG_Trace( result, s, mins, maxs, e, skipNumber, mask );
	BG_FrameToLocal( cg_gravFrame, result->endpos, result->endpos );
	BG_FrameToLocal( cg_gravFrame, result->plane.normal, result->plane.normal );
}

// ------------------------------------------------------------ drawing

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

static void CG_Beam3( const vec3_t from, const vec3_t to, qhandle_t shader, float r, float g, float b, float bright ) {
	localEntity_t	*le = CG_AllocLocalEntity();
	refEntity_t		*re = &le->refEntity;

	le->leType = LE_FADE_RGB;
	le->startTime = cg.time;
	le->endTime = cg.time + 450;
	le->lifeRate = 1.0f / ( le->endTime - le->startTime );
	le->color[0] = r * bright;
	le->color[1] = g * bright;
	le->color[2] = b * bright;
	le->color[3] = 1;
	re->reType = RT_RAIL_CORE;
	re->shaderTime = cg.time / 1000.0f;
	re->customShader = shader;
	VectorCopy( from, re->origin );
	VectorCopy( to, re->oldorigin );
	re->shaderRGBA[0] = 255 * r;
	re->shaderRGBA[1] = 255 * g;
	re->shaderRGBA[2] = 255 * b;
	re->shaderRGBA[3] = 255;
	AxisClear( re->axis );
}

static void CG_Sparks( const vec3_t org, int count, float speed, float r, float g, float b ) {
	localEntity_t	*le;
	refEntity_t		*re;

	while ( count-- > 0 ) {
		le = CG_AllocLocalEntity();
		re = &le->refEntity;
		le->leType = LE_MOVE_SCALE_FADE;
		le->leFlags = LEF_PUFF_DONT_SCALE;
		le->startTime = cg.time;
		le->endTime = cg.time + 300 + rand() % 450;
		le->lifeRate = 1.0f / ( le->endTime - le->startTime );
		le->color[0] = r;
		le->color[1] = g;
		le->color[2] = b;
		le->color[3] = 1;
		le->radius = 1.5f + random() * 1.5f;
		VectorSet( le->pos.trDelta, crandom() * speed, crandom() * speed, crandom() * speed );
		BG_Fall( &le->pos, org, le->pos.trDelta, cg.time );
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

static void CG_Ball( const vec3_t org, float radius, qhandle_t shader, float r, float g, float b ) {
	refEntity_t	re;

	memset( &re, 0, sizeof( re ) );
	re.hModel = ballModel;
	re.customShader = shader;
	VectorCopy( org, re.origin );
	VectorCopy( org, re.oldorigin );
	AxisCopy( cg.autoAxis, re.axis );
	VectorScale( re.axis[0], radius / 16, re.axis[0] );
	VectorScale( re.axis[1], radius / 16, re.axis[1] );
	VectorScale( re.axis[2], radius / 16, re.axis[2] );
	re.nonNormalizedAxes = qtrue;
	re.shaderRGBA[0] = 255 * r;
	re.shaderRGBA[1] = 255 * g;
	re.shaderRGBA[2] = 255 * b;
	re.shaderRGBA[3] = 255;
	trap_R_AddRefEntityToScene( &re );
}

// a ring of 16 units, round "up"
static void CG_Hoop( const vec3_t org, float radius, const vec3_t angles, qhandle_t shader, float r, float g, float b ) {
	refEntity_t	re;

	memset( &re, 0, sizeof( re ) );
	re.hModel = ringModel;
	re.customShader = shader;
	VectorCopy( org, re.origin );
	VectorCopy( org, re.oldorigin );
	AnglesToAxis( angles, re.axis );
	VectorScale( re.axis[0], radius / 16, re.axis[0] );
	VectorScale( re.axis[1], radius / 16, re.axis[1] );
	VectorScale( re.axis[2], radius / 16, re.axis[2] );
	re.nonNormalizedAxes = qtrue;
	re.shaderRGBA[0] = 255 * r;
	re.shaderRGBA[1] = 255 * g;
	re.shaderRGBA[2] = 255 * b;
	re.shaderRGBA[3] = 255;
	trap_R_AddRefEntityToScene( &re );
}

// ------------------------------------------------------------ the guns

void CG_GravGunRegister( weaponInfo_t *w, int weaponNum ) {
	if ( weaponNum == WP_FLIP ) {
		w->flashSound[0] = trap_S_RegisterSound( "sound/zerog/fire_flip.wav", qfalse );
		VectorSet( w->flashDlightColor, 0.3f, 1, 0.8f );
	} else if ( weaponNum == WP_WELL ) {
		w->flashSound[0] = trap_S_RegisterSound( "sound/zerog/fire_well.wav", qfalse );
		VectorSet( w->flashDlightColor, 0.6f, 0.3f, 1 );
	} else {
		w->flashSound[0] = trap_S_RegisterSound( "sound/zerog/fire_anchor.wav", qfalse );
		VectorSet( w->flashDlightColor, 1, 0.7f, 0.2f );
	}
}

// a second layer over Quake 3's gun, so that you can tell which it is
void CG_GravGunGlow( const refEntity_t *gun, int weaponNum ) {
	refEntity_t	re;

	if ( weaponNum < WP_FLIP || weaponNum > WP_ANCHOR ) {
		return;
	}
	re = *gun;
	re.customShader = gunShaders[weaponNum - WP_FLIP];
	trap_R_AddRefEntityToScene( &re );
}

// instead of the flash model. qfalse = not one of ours
qboolean CG_GravGunFlash( const vec3_t org, int weaponNum ) {
	if ( weaponNum == WP_FLIP ) {
		CG_Sprite( org, 6 + random() * 2, glowShader, 0.2f, 1, 0.8f );
	} else if ( weaponNum == WP_WELL ) {
		CG_Sprite( org, 7 + random() * 2, glowShader, 0.6f, 0.3f, 1 );
	} else if ( weaponNum == WP_ANCHOR ) {
		CG_Sprite( org, 6 + random() * 3, glowShader, 1, 0.65f, 0.15f );
	} else {
		return qfalse;
	}
	return qtrue;
}

void CG_GravShot( centity_t *cent ) {
	vec3_t	a, v, p;
	int		i;

	if ( cent->currentState.weapon == WP_WELL ) {
		VectorSet( a, cg.time * 0.4f, cg.time * 0.7f, 0 );
		CG_Ball( cent->lerpOrigin, 5, holeShader, 0, 0, 0 );
		CG_Hoop( cent->lerpOrigin, 9, a, ringShader, 0.6f, 0.3f, 1 );
		CG_Sprite( cent->lerpOrigin, 14, glowShader, 0.35f, 0.15f, 0.8f );
		trap_R_AddLightToScene( cent->lerpOrigin, 120, 0.5f, 0.25f, 1 );
		return;
	}
	// two sparks that chase each other: one up, one down
	VectorNormalize2( cent->currentState.pos.trDelta, v );
	PerpendicularVector( a, v );
	for ( i = 0 ; i < 2 ; i++ ) {
		RotatePointAroundVector( p, v, a, cg.time * 1.1f + i * 180 );
		VectorMA( cent->lerpOrigin, 7, p, p );
		CG_Sprite( p, 7, glowShader, i ? 1 : 0.1f, i ? 0.45f : 0.9f, i ? 0.1f : 1 );
	}
	CG_Sprite( cent->lerpOrigin, 10, glowShader, 0.5f, 1, 0.8f );
	trap_R_AddLightToScene( cent->lerpOrigin, 160, 0.3f, 1, 0.8f );
	trap_S_AddLoopingSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, cg_weapons[WP_PLASMAGUN].missileSound );
}

void CG_FlipHit( const vec3_t origin, const vec3_t dir ) {
	CG_Sparks( origin, 14, 160, 0.2f, 1, 0.9f );
	CG_Sparks( origin, 10, 160, 1, 0.5f, 0.1f );
	trap_S_StartSound( (float *)origin, ENTITYNUM_WORLD, CHAN_AUTO, flipSound );
}

// who is under the spell of one of the guns
void CG_GravShell( refEntity_t *ent, const entityState_t *state ) {
	if ( state->eType != ET_PLAYER || ( state->eFlags & EF_DEAD ) ) {
		return;
	}
	if ( state->time & 1 ) {
		ent->customShader = flipShell;
		trap_R_AddRefEntityToScene( ent );
	}
	if ( state->time & 2 ) {
		ent->customShader = heavyShell;
		trap_R_AddRefEntityToScene( ent );
	}
}

// BG_WellPull needs to know where they are, also for the prediction
void CG_GravFindWells( void ) {
	int				i, n;
	entityState_t	*es;
	snapshot_t		*snap = cg.nextSnap ? cg.nextSnap : cg.snap;

	n = 0;
	for ( i = 0 ; i < snap->numEntities && n < MAX_WELLS ; i++ ) {
		es = &snap->entities[i];
		if ( es->eType == ET_WELL ) {
			bg_wells[n].start = es->time;
			bg_wells[n].end = es->time2;
			VectorCopy( es->pos.trBase, bg_wells[n].origin );
			n++;
		}
	}
	for ( ; n < MAX_WELLS ; n++ ) {
		bg_wells[n].end = 0;
	}
}

// for local pieces: gore, brass
void CG_WellDrag( trajectory_t *tr, const vec3_t at ) {
	vec3_t	pull, v;

	if ( !bg_wells[0].end || !BG_WellPull( at, cg.time, pull ) ) {
		return;
	}
	BG_EvaluateTrajectoryDelta( tr, cg.time, v );
	VectorMA( v, cg.frametime * 0.001f, pull, v );
	VectorScale( v, 1 - cg.frametime * 0.001f, v );
	VectorCopy( at, tr->trBase );
	VectorCopy( v, tr->trDelta );
	tr->trTime = cg.time;
}

void CG_Well( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	float			age, left, size, a, r, near;
	vec3_t			angles, p, d;
	int				i;

	age = ( cg.time - es->time ) * 0.001f;
	left = ( es->time2 - cg.time ) * 0.001f;
	size = age < 0.25f ? age * 4 : left < 0.2f ? 1 + ( 0.2f - left ) * 6 : 1;
	if ( size <= 0 ) {
		return;
	}
	// (from the inside it would only be white)
	VectorSubtract( cent->lerpOrigin, cg.refdef.vieworg, d );
	near = ( VectorLength( d ) - 40 ) / 130;
	near = near < 0.12f ? 0.12f : near > 1 ? 1 : near;
	CG_Ball( cent->lerpOrigin, 17 * size + sin( cg.time * 0.03f ) * 1.5f, holeShader, 0, 0, 0 );
	CG_Ball( cent->lerpOrigin, 30 * size, wellShader, 0.5f * near, 0.25f * near, 0.9f * near );
	CG_Sprite( cent->lerpOrigin, 75 * size, glowShader, 0.4f * near, 0.18f * near, 0.9f * near );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorSet( angles, 20 + i * 60 + cg.time * 0.05f * ( i + 1 ), cg.time * ( 0.3f + i * 0.1f ), 0 );
		CG_Hoop( cent->lerpOrigin, ( 44 + i * 16 ) * size, angles, ringShader, 0.42f * near, 0.2f * near, 0.85f * near );
	}
	// bits that spiral in
	for ( i = 0 ; i < 26 ; i++ ) {
		a = 1 - (float)( ( cg.time + i * 137 ) % 900 ) / 900;
		r = a * a * WELL_RADIUS * 0.75f;
		VectorSet( angles, i * 73, i * 131 + ( 1 - a ) * 420, 0 );
		AngleVectors( angles, d, NULL, NULL );
		VectorMA( cent->lerpOrigin, r, d, p );
		CG_Sprite( p, 2.2f + 2 * a, sparkShader, 0.7f, 0.5f, 1 );
	}
	trap_R_AddLightToScene( cent->lerpOrigin, 260 * size + ( rand() & 31 ), 0.5f, 0.25f, 1 );
}

void CG_GravEvent( centity_t *cent, int event, const vec3_t position ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			from, d;
	int				i;

	switch ( event ) {
	case EV_FLIPPED:
		trap_S_StartSound( NULL, es->number, CHAN_AUTO, flipSound );
		CG_Sparks( cent->lerpOrigin, 16, 140, bg_gravColor[es->eventParm % GRAV_NUM][0], bg_gravColor[es->eventParm % GRAV_NUM][1],
			bg_gravColor[es->eventParm % GRAV_NUM][2] );
		break;
	case EV_WELL_OPEN:
		trap_S_StartSound( NULL, es->number, CHAN_AUTO, openSound );
		break;
	case EV_WELL_BURST:
		trap_S_StartSound( (float *)position, ENTITYNUM_WORLD, CHAN_AUTO, burstSound );
		CG_Sparks( position, 46, 420, 0.7f, 0.45f, 1 );
		CG_Sparks( position, 20, 260, 1, 1, 1 );
		VectorSet( d, 0, 0, 1 );
		CG_MakeExplosion( (float *)position, d, cgs.media.ringFlashModel, cgs.media.railExplosionShader, 600, qfalse );
		break;
	case EV_ANCHOR_BEAM:
		// from the end of the gun you see
		VectorCopy( es->origin2, from );
		if ( es->clientNum == cg.snap->ps.clientNum && !cg.renderingThirdPerson ) {
			VectorMA( cg.refdef.vieworg, 12, cg.refdef.viewaxis[0], from );
			VectorMA( from, -5, cg.refdef.viewaxis[1], from );
			VectorMA( from, -6, cg.refdef.viewaxis[2], from );
		}
		CG_Beam3( from, position, beamShader, 1, 0.7f, 0.2f, 1 );
		CG_Sparks( position, es->eventParm ? 30 : 12, 150, 1, 0.7f, 0.2f );
		if ( es->eventParm ) {
			for ( i = 0 ; i < 3 ; i++ ) {
				CG_Sprite( position, 40, glowShader, 1, 0.6f, 0.1f );
			}
			trap_S_StartSound( (float *)position, ENTITYNUM_WORLD, CHAN_AUTO, anchorSound );
		}
		break;
	}
}

// ------------------------------------------------------------ the reactor

static int	coreAt, coreTo, coreEnds;		// CS_GRAVTURN
static int	reactorReady;					// 0 = not in sight

void CG_GravTurnChanged( const char *str ) {
	char	*p = (char *)str;

	BG_GravityTurnParse( str );
	coreAt = atoi( COM_Parse( &p ) );
	coreEnds = atoi( COM_Parse( &p ) );
	coreTo = atoi( COM_Parse( &p ) ) % GRAV_NUM;
	if ( coreAt > cg.time ) {
		trap_S_StartLocalSound( warnSound, CHAN_ANNOUNCER );
	}
}

void CG_Reactor( centity_t *cent ) {
	int			c = ( cg.time / REACTOR_STEP ) % GRAV_NUM, i;
	float		f, pulse, dim;
	vec3_t		a, col;
	qboolean	ready = cg.time >= cent->currentState.time;
	trace_t		tr;

	f = (float)( cg.time % REACTOR_STEP ) / REACTOR_STEP;
	pulse = ready ? 1 + 0.12f * ( 1 - f ) : 0.8f;
	dim = ready ? 1 : 0.18f;
	if ( cg.time < coreEnds && coreEnds ) {
		c = coreTo;			// the way it works now
		dim = 1;
	}
	VectorScale( bg_gravColor[c], dim, col );
	CG_Ball( cent->lerpOrigin, 30 * pulse, heartShader, col[0], col[1], col[2] );
	CG_Sprite( cent->lerpOrigin, 95 * pulse, glowShader, col[0] * 0.6f, col[1] * 0.6f, col[2] * 0.6f );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorSet( a, i * 60 + cg.time * 0.02f * ( i + 1 ), cg.time * ( 0.06f + 0.03f * i ), i * 45 );
		CG_Hoop( cent->lerpOrigin, 52 + i * 12, a, ringShader, col[0], col[1], col[2] );
	}
	trap_R_AddLightToScene( cent->lerpOrigin, 380 * pulse, col[0], col[1], col[2] );
	VectorSubtract( cent->lerpOrigin, cg.refdef.vieworg, a );
	// (not from the core: a shot doesn't go through the glass)
	trap_CM_BoxTrace( &tr, cg.refdef.vieworg, cent->lerpOrigin, NULL, NULL, 0, CONTENTS_SOLID );
	if ( VectorLength( a ) < 900 && tr.fraction == 1 ) {
		reactorReady = cent->currentState.time + 1;
	}
}

// the lamps in the shaft. qfalse = this one is off
qboolean CG_GravLamp( int kind, refEntity_t *ent ) {
	int		down = BG_ShaftDown( cg.time ) ? GRAV_UP : GRAV_DOWN, left = SHAFT_TIME - cg.time % SHAFT_TIME;

	if ( left < SHAFT_WARN && ( ( left / 160 ) & 1 ) ) {		// it's about to turn over
		if ( kind != LAMP_LINE ) {
			return qfalse;
		}
		down = BG_Opposite( down );
	}
	if ( ( kind == LAMP_ARROW_DOWN && down != GRAV_DOWN ) || ( kind == LAMP_ARROW_UP && down != GRAV_UP ) ) {
		return qfalse;
	}
	ent->shaderRGBA[0] = 255 * bg_gravColor[down][0];
	ent->shaderRGBA[1] = 255 * bg_gravColor[down][1];
	ent->shaderRGBA[2] = 255 * bg_gravColor[down][2];
	ent->shaderRGBA[3] = 255;
	return qtrue;
}

// ------------------------------------------------------------ dust that falls the way you would

#define DUST			110
#define DUST_RANGE		420

typedef struct {
	vec3_t	at, vel;
	int		down;
	int		power;
	float	size;
} dust_t;

static dust_t	dust[DUST];

static void CG_AddDust( void ) {
	int			i, k;
	dust_t		*d;
	vec3_t		v, pull;
	gravity_t	g;
	polyVert_t	p[4];
	float		dt = cg.frametime * 0.001f, dist, bright, want;
	const float	*c;

	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	for ( i = 0, d = dust ; i < DUST ; i++, d++ ) {
		VectorSubtract( d->at, cg.refdef.vieworg, v );
		dist = VectorLength( v );
		if ( dist > DUST_RANGE ) {
			// a new one, somewhere around
			for ( k = 0 ; k < 3 ; k++ ) {
				d->at[k] = cg.refdef.vieworg[k] + crandom() * DUST_RANGE * 0.57f;
				d->vel[k] = crandom() * 10;
			}
			d->size = 0.35f + random() * 0.55f;
			BG_GravityAt( d->at, cg.time, GRAV_DOWN, &g );
			d->down = g.down;
			d->power = g.power;
			continue;
		}
		if ( ( cg.clientFrame + i ) % 6 == 0 ) {		// (it's a long list of zones)
			BG_GravityAt( d->at, cg.time, d->down, &g );
			d->down = g.down;
			d->power = g.power;
			if ( trap_CM_PointContents( d->at, 0 ) & CONTENTS_SOLID ) {
				d->at[0] = 99999;
				continue;
			}
		}
		// it soon falls as fast as it's ever going to
		want = d->power * 0.13f;
		for ( k = 0 ; k < 3 ; k++ ) {
			d->vel[k] += ( -bg_gravAxis[d->down][2][k] * want - d->vel[k] ) * dt * ( d->power ? 1.6f : 0.4f );
		}
		if ( bg_wells[0].end && BG_WellPull( d->at, cg.time, pull ) ) {
			VectorMA( d->vel, dt * 0.6f, pull, d->vel );
		}
		VectorMA( d->at, dt, d->vel, d->at );

		bright = dist < 40 ? 0 : 1 - dist / DUST_RANGE;
		c = bg_gravColor[d->down];
		for ( k = 0 ; k < 4 ; k++ ) {
			VectorMA( d->at, ( k == 1 || k == 2 ) ? d->size : -d->size, cg.refdef.viewaxis[1], p[k].xyz );
			// (a short streak along the fall)
			if ( d->power ) {
				VectorMA( p[k].xyz, k >= 2 ? d->size * 7 : 0, bg_gravAxis[d->down][2], p[k].xyz );
			} else {
				VectorMA( p[k].xyz, k >= 2 ? d->size : -d->size, cg.refdef.viewaxis[2], p[k].xyz );
			}
			p[k].st[0] = k == 1 || k == 2;
			p[k].st[1] = k >= 2;
			p[k].modulate[0] = 255 * bright * ( d->power ? c[0] : 0.8f );
			p[k].modulate[1] = 255 * bright * ( d->power ? c[1] : 0.85f );
			p[k].modulate[2] = 255 * bright * ( d->power ? c[2] : 1 );
			p[k].modulate[3] = 255;
		}
		trap_R_AddPolyToScene( dustShader, 4, p );
	}
}

// once a frame, from CG_DrawActiveFrame
void CG_AddGravity( void ) {
	CG_AddDust();
}

// ------------------------------------------------------------ on the screen

static void CG_Message( int y, const char *s, const float *rgb, float alpha ) {
	vec4_t	c;

	VectorCopy( rgb, c );
	c[3] = alpha;
	CG_DrawStringExt( 320 - strlen( s ) * 5, y, s, c, qfalse, qtrue, 10, 16, 0 );
}

void CG_DrawGravity( void ) {
	playerState_t	*ps = &cg.predictedPlayerState;
	int				down = CG_ViewDown(), left, y = 40;
	static int		lastDown, changed, lastLeft;
	static float	shown[3];
	const float		*c = bg_gravColor[down];
	vec4_t			line;
	float			f, blink, step;
	gravity_t		g;
	char			*s;

	if ( cg.showScores || ps->pm_type == PM_INTERMISSION || ps->persistant[PERS_TEAM] == TEAM_SPECTATOR || ps->pm_type == PM_DEAD ) {
		reactorReady = 0;
		return;
	}
	if ( ps->pm_flags & PMF_FOLLOW ) {
		y = 100;		// (whose view it is stands there)
	}
	if ( down != lastDown ) {
		lastDown = down;
		changed = cg.time;
	}
	step = cg.frametime * 0.008f;
	step = step > 1 ? 1 : step;
	shown[0] += ( c[0] - shown[0] ) * step;
	shown[1] += ( c[1] - shown[1] ) * step;
	shown[2] += ( c[2] - shown[2] ) * step;

	// your floor: a line in its colour along the bottom
	f = 1 - ( cg.time - changed ) / 500.0f;
	f = f < 0 || f > 1 ? 0 : f;
	VectorCopy( shown, line );
	line[3] = 0.85f;
	CG_FillRect( 0, 476 - 5 * f, 640, 4 + 5 * f, line );
	line[3] = 0.16f + 0.3f * f;
	CG_FillRect( 0, 466 - 10 * f, 640, 10 + 5 * f, line );
	s = va( "%i.%i G", ps->gravity / DEFAULT_GRAVITY, ( ps->gravity * 10 / DEFAULT_GRAVITY ) % 10 );
	line[3] = 0.9f;
	CG_DrawStringExt( 636 - strlen( s ) * 7, 448, s, line, qfalse, qtrue, 7, 12, 0 );

	blink = 0.65f + 0.35f * sin( cg.time * 0.015f );
	if ( ps->stats[STAT_ADRIFT] > 0 ) {
		VectorSet( line, 1, 0.15f, 0.1f );
		CG_Message( 150, va( "ADRIFT: %i", ps->stats[STAT_ADRIFT] ), line, blink );
		if ( ps->stats[STAT_ADRIFT] != lastLeft ) {
			trap_S_StartLocalSound( adriftSound, CHAN_LOCAL_SOUND );
		}
		line[3] = 0.05f * ( 6 - ps->stats[STAT_ADRIFT] );
		CG_FillRect( 0, 0, 640, 480, line );
	}
	lastLeft = ps->stats[STAT_ADRIFT];
	if ( ps->stats[STAT_HEAVY] ) {
		VectorSet( line, 1, 0.7f, 0.2f );
		CG_Message( 170, "ANCHORED", line, blink );
	}
	if ( cg.time < coreAt && coreAt - cg.time < 10000 ) {
		CG_Message( y, va( "THE CORE FALLS TO %s!", cg_gravNames[coreTo] ), bg_gravColor[coreTo], blink );
		y += 18;
	} else if ( cg.time < coreEnds ) {
		CG_Message( y, va( "CORE: %s  %i", cg_gravNames[coreTo], ( coreEnds - cg.time + 999 ) / 1000 ), bg_gravColor[coreTo],
			cg.time - coreAt < 1500 ? blink : 0.75f );
		y += 18;
	}
	BG_GravityAt( ps->origin, cg.time, down, &g );
	if ( g.kind == GZ_SHAFT ) {
		left = SHAFT_TIME - cg.time % SHAFT_TIME;
		if ( left < SHAFT_WARN + 2500 ) {
			CG_Message( y, va( "THE SHAFT TURNS OVER IN %i", ( left + 999 ) / 1000 ), bg_gravColor[BG_Opposite( down )], blink );
			y += 18;
		}
	}
	if ( reactorReady ) {
		if ( reactorReady - 1 > cg.time ) {
			VectorSet( line, 0.6f, 0.65f, 0.7f );
			CG_Message( y, va( "REACTOR READY IN %i", ( reactorReady - 1 - cg.time + 999 ) / 1000 ), line, 0.8f );
		} else {
			left = ( cg.time / REACTOR_STEP ) % GRAV_NUM;
			CG_Message( y, va( "SHOOT IT NOW: THE CORE FALLS TO %s", cg_gravNames[left] ), bg_gravColor[left], 0.9f );
		}
	}
	reactorReady = 0;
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

/*
============================================================================
Blood and bones (cg_gore.c) fall whichever way it's down where they are
============================================================================
*/
int CG_GoreDown( const vec3_t at ) {
	return BG_DownAt( at, cg.time );
}

void CG_GoreShift( vec3_t v, const vec3_t at, float h ) {
	const float	*up = bg_gravAxis[BG_DownAt( at, cg.time )][2];

	VectorMA( v, h, up, v );
}

// h = how fast up, whatever it was before
void CG_GoreThrow( vec3_t v, const vec3_t at, float h ) {
	const float	*up = bg_gravAxis[BG_DownAt( at, cg.time )][2];

	h -= DotProduct( v, up );
	VectorMA( v, h, up, v );
}

// There are thousands of drops, so each looks only now and then which way is down
#define DROPS	3072
static byte	dropDown[DROPS], dropPower[DROPS];		// power / 10

void CG_GoreDropAt( int drop, const vec3_t at ) {
	gravity_t	g;

	BG_GravityAt( at, cg.time, dropDown[drop], &g );
	dropDown[drop] = g.down;
	dropPower[drop] = g.power / 10;
}

void CG_GoreFall( vec3_t v, int drop, float h ) {
	float	slow;

	if ( !dropPower[drop] ) {
		// no weight: it slows down, and hangs there as a round blob
		slow = 1 - cg.frametime * 0.0016f;
		if ( slow < 0.5f ) {
			slow = 0.5f;
		}
		VectorScale( v, slow, v );
		return;
	}
	h *= -dropPower[drop] / 80.0f;
	VectorMA( v, h, bg_gravAxis[dropDown[drop]][2], v );
}

void CG_GoreFallen( vec3_t p, int drop, float h ) {
	h *= -dropPower[drop] / 80.0f;
	VectorMA( p, h, bg_gravAxis[dropDown[drop]][2], p );
}

void CG_GoreDownward( vec3_t v, const vec3_t at ) {
	VectorScale( bg_gravAxis[BG_DownAt( at, cg.time )][2], -1, v );
}

void CG_GoreUnturn( vec3_t angles, const vec3_t at ) {
	vec3_t	dir;

	AngleVectors( angles, dir, NULL, NULL );
	BG_ToLocal( BG_DownAt( at, cg.time ), dir, dir );
	vectoangles( dir, angles );
}

void CG_GoreTurnMore( vec3_t v, const vec3_t base, const vec3_t at ) {
	vec3_t	d;

	VectorSubtract( v, base, d );
	BG_ToWorld( BG_DownAt( at, cg.time ), d, d );
	VectorAdd( base, d, v );
}

// (cg_gore.c did its best with +Z: 0.4 of what was in there stays. Give it a real way up)
void CG_GoreAwayUp( vec3_t v, const vec3_t push, const vec3_t at, float up ) {
	const float	*axis = bg_gravAxis[BG_DownAt( at, cg.time )][2];

	v[2] = push[2] + crandom() * up * 0.4f;
	VectorMA( v, up * ( 0.4f + random() ), axis, v );
}
