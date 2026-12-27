/*
broadside: everything you see and hear of the ships that isn't in the map: the guns and ropes,
what sails past, foam, smoke, holes in the wood, and the three guns of the pirates.

The ships don't sail. The sea slides past them (its texture does: broadside.shader, at SAIL_SPEED),
and the islands, birds and driftwood here go just as fast. How far they've come is in the entity
"sea" (g_ships.c); it stops when a ship lies at an island.

What the server does: game/g_ships.c and g_pirateguns.c
*/
#include "cg_ships.h"

static qhandle_t	curseSkull;

#define SHIP_WAKE		1068.0f
#define MAX_SHIP_MARKS	96

static const char	*shipNames[] = { "Black Marlin", "Rusty Mermaid", "Widow's Grin", "Salty Kraken", "Gilded Rat", "Drowned Duke", "Crimson Gull", "Leaky Lady",
	"Broken Compass", "Sea Goat", "Last Laugh", "Mad Oyster" };		// (the same as in game/g_ships.c)

static struct {
	qhandle_t	carriage, cannon, ball, isle[4], drift[2], shark, keg, harpoon, splinter, plank;
	qhandle_t	glow, puff, splash, gull, wake, ballhole, line, white, feather, smoketrail, sail[2];
	sfxHandle_t	snap;
	sfxHandle_t	bell, bite, cannonShot, cannonFar, coin, crash, creak, flood, fuse, groan, gullCry, horn, kegBounce, reel, sea, splashSound, stab, rip, whoosh, steal;
} sh;

// guns that a hook took (Stolen)
#define MAX_THEFTS		6
#define THEFT_FLIES		480
#define THEFT_SHOWS		2000
typedef struct {
	int		start, weapon, thief, victim, trail;		// start 0 = none
	vec3_t	from;
} theft_t;
static theft_t	thefts[MAX_THEFTS];
static int		nextTheft;

static void Stolen( const entityState_t *es, const vec3_t at );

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
static int			hullNum[2], floodNum[2], seaNum, isleNum;
static float		sailed = 0;			// so far
static float		hullTilt[2];

// what has broken off, on its way into the sea
#define MAX_FLYING		60
typedef struct {
	qhandle_t	model;
	int			start;
	vec3_t		mid, from, vel, axis;
	float		spin, pull, size;
	qboolean	wet;
	qboolean	onLand;
} flying_t;

static flying_t		flying[MAX_FLYING];
static int			nextFlying;
static struct {
	int			first;				// model of the first piece, 0 = we don't know the ship yet
	int			gone[3];
	vec3_t		mins[MAX_BITS], maxs[MAX_BITS];
} seen[2];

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
	sh.smoketrail = SHADER( "smoketrail" );
	sh.sail[0] = SHADER( "sail_a" );
	sh.sail[1] = SHADER( "sail_b" );
	sh.rip = SOUND( "rip" );
	sh.whoosh = SOUND( "whoosh" );
	sh.steal = SOUND( "steal" );
	CG_DeckRegister();
	CG_KrakenRegister();
	CG_GhostsRegister();
	CG_BoardersRegister();
	CG_TridentRegister();
	CG_CaveRegister();
	CG_ShoreRegister();
	CG_MireRegister();
	CG_CrowsRegister();
	curseSkull = MODEL( "curseskull" );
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
	memset( seen, 0, sizeof( seen ) );
	memset( flying, 0, sizeof( flying ) );
	memset( thefts, 0, sizeof( thefts ) );
	sh.snap = SOUND( "mastsnap" );
	hullNum[0] = hullNum[1] = floodNum[0] = floodNum[1] = seaNum = isleNum = 0;
	bg_ships[2].state = SHIP_LOST;
	CG_PourKey( qtrue );
}

void CG_PirateGunRegister( weaponInfo_t *w, int weaponNum ) {
	cgs.media.rocketExplosionShader = trap_R_RegisterShader( "rocketExplosion" );
	cgs.media.grenadeExplosionShader = trap_R_RegisterShader( "grenadeExplosion" );
	cgs.media.bulletExplosionShader = trap_R_RegisterShader( "bulletExplosion" );
	CG_ShoreGunRegister( w, weaponNum );
	CG_MireGunRegister( w, weaponNum );
	switch ( weaponNum ) {
	case WP_GAUNTLET:
		w->flashSound[0] = SOUND( "hook" );
		break;
	case WP_ROCKET_LAUNCHER:
		w->flashSound[0] = SOUND( "handcannon" );
		w->missileModel = MODEL( "ball" );
		VectorSet( w->flashDlightColor, 1, 0.75f, 0.35f );
		break;
	case WP_RAILGUN:
		w->flashSound[0] = SOUND( "musket" );
		VectorSet( w->flashDlightColor, 1, 0.75f, 0.35f );
		break;
	case WP_BLUNDER:
		w->flashSound[0] = SOUND( "blunder" );
		VectorSet( w->flashDlightColor, 1, 0.75f, 0.35f );
		break;
	case WP_BFG:
		w->flashSound[0] = SOUND( "curse" );
		w->readySound = SOUND( "ghostwail" );
		cgs.media.bfgExplosionShader = trap_R_RegisterShader( "bfgExplosion" );
		VectorSet( w->flashDlightColor, 0.25f, 1, 0.4f );
		break;
	case WP_TRIDENT:
		w->flashSound[0] = SOUND( "trident" );
		VectorSet( w->flashDlightColor, 0.4f, 0.7f, 1 );
		break;
	case WP_CONCH:
		w->flashSound[0] = SOUND( "conch" );
		VectorSet( w->flashDlightColor, 1, 0.75f, 0.6f );
		break;
	case WP_GEODE:
		w->flashSound[0] = SOUND( "geodefire" );
		VectorSet( w->flashDlightColor, 0.3f, 0.9f, 1 );
		break;
	case WP_HARPOON:
		w->flashSound[0] = SOUND( "harpoon" );
		break;
	case WP_KEG:
		w->flashSound[0] = SOUND( "kegthrow" );
		break;
	}
}

static void Turn( vec3_t axis[3], float pitch, float yaw, float roll ) {
	vec3_t	angles, turn[3], old[3];

	VectorSet( angles, pitch, yaw, roll );
	AnglesToAxis( angles, turn );
	AxisCopy( axis, old );
	MatrixMultiply( turn, old, axis );
}

void CG_CurseBlast( const vec3_t at, const vec3_t dir ) {
	vec3_t	p, v;
	int		i;

	for ( i = 0 ; i < 12 ; i++ ) {
		VectorMA( at, 6 + random() * 14, dir, p );
		VectorSet( v, dir[0] * 70 + crandom() * 120, dir[1] * 70 + crandom() * 120, dir[2] * 70 + 40 + crandom() * 110 );
		Puff( i % 3 ? sh.glow : sh.puff, p, v, 24 + rand() % 22, 0.12f, i % 3 ? 0.7f : 0.3f, 0.2f, 0.8f, 450 + rand() % 400 );
	}
}

// your own arms: a hook swings, a map you hold up
void CG_PirateGunSwing( const playerState_t *ps, centity_t *cent, refEntity_t *hand ) {
	// where it's in the picture: forward, left, up
	static const float	place[GUN_LOOKS][3] = { { 0, 0, 0 }, { 9, -2, -5 }, { 0, 0, 0 }, { 0, 0, 0 }, { 10, -3, -5 }, { 5, -2, -1 }, { 13, -3, -5 }, { 5, 3, 3 }, { 13, 6, -3 }, { 12, -2, -5 },
		{ 12, -3, -6 }, { 8, -3, -5 }, { 0, 0, 0 }, { 0, 0, 0 }, { 14, -3, -5 }, { 7, -5, -9 }, { 9, -3, -5 } };
	float	f = ( cg.time - cent->muzzleFlashTime ) / 380.0f;
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		VectorMA( hand->origin, place[BG_GunLook( ps )][i], cg.refdef.viewaxis[i], hand->origin );
	}

	if ( f < 0 || f > 1 ) {
		f = 1;
	}
	// fast there, slow back
	f = f < 0.3f ? sin( f / 0.3f * M_PI / 2 ) : 0.5f + 0.5f * cos( ( f - 0.3f ) / 0.7f * M_PI );
	CG_NeedleHand( ps, hand, f );
	if ( ps->weapon == WP_GAUNTLET ) {
		VectorMA( hand->origin, 16 * f, cg.refdef.viewaxis[0], hand->origin );
		VectorMA( hand->origin, 8 * f, cg.refdef.viewaxis[1], hand->origin );
		Turn( hand->axis, 14 * f, 46 * f, -20 * f );
	}
}

// ------------------------------------------------------------ where the ships are

// (from CG_BuildSolidList) a part of a ship. qfalse = you can't bump into it now
qboolean CG_ShipPartSolid( const entityState_t *es ) {
	int		part = es->generic1 & 15, ship = es->generic1 >> 4;

	if ( es->eType != ET_MOVER || !es->generic1 ) {
		return qtrue;
	}
	if ( part == PART_SEA ) {
		seaNum = es->number;
		return qfalse;
	}
	if ( part == PART_ISLE ) {
		if ( es->weapon != ISLE_NONE ) {
			isleNum = es->number;		// (there are several. This is the one that comes)
			bg_land = es->generic1 >> 4;
		}
		return es->weapon != ISLE_NONE;
	}
	if ( part == PART_HULL ) {
		hullNum[ship] = es->number;
	} else if ( part == PART_FLOOD ) {
		floodNum[ship] = es->number;
		return qfalse;
	}
	if ( part == PART_WRECK ) {
		return qtrue;
	}
	if ( part == PART_HUT ) {
		CG_HutIs( es->number );
		return qtrue;
	}
	return !hullNum[ship] || cg_entities[hullNum[ship]].currentState.weapon != SHIP_LOST;
}

// whoever stands on a piece of the wreck, or on a plank, stands on what that belongs to (as in G_ShipTrace)
int CG_ShipPartOf( const entityState_t *es ) {
	if ( es->eType == ET_PLANK ) {
		return es->otherEntityNum2;
	}
	if ( es->eType == ET_MOVER && ( es->generic1 & 15 ) == PART_HUT && isleNum && !CG_HutWalks( es ) ) {
		return isleNum;
	}
	return es->eType == ET_MOVER && ( es->generic1 & 15 ) == PART_WRECK && isleNum ? isleNum : es->number;
}

// before the prediction: that needs to know where it's wet
void CG_ShipsNewFrame( void ) {
	int			i, state;
	centity_t	*cent;
	float		f;
	vec3_t		at, move;

	cent = &cg_entities[isleNum];
	bg_sails = isleNum && cent->currentState.weapon == ISLE_HERE ? cent->currentState.time2 : 0;
	bg_stormEnd = isleNum && bg_land == LAND_SHORE && cent->currentState.weapon == ISLE_HERE ? cent->currentState.time2 : 0;

	// a hook took it (or the treasure is found): you hold what the server says
	if ( cg.weaponSelect > WP_NONE && !( cg.snap->ps.stats[STAT_WEAPONS] & ( 1 << cg.weaponSelect ) ) && cg.snap->ps.stats[STAT_HEALTH] > 0
		&& !( cg.snap->ps.pm_flags & PMF_FOLLOW ) && cg.snap->ps.weapon && cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR ) {
		cg.weaponSelect = cg.snap->ps.weapon;
	}

	if ( seaNum ) {
		BG_EvaluateTrajectory( &cg_entities[seaNum].currentState.apos, cg.time, at );
		sailed = at[1];
		BG_EvaluateTrajectoryDelta( &cg_entities[seaNum].currentState.apos, cg.time, at );
		bg_sailing = at[1] / SAIL_SPEED;
	}
	if ( isleNum && cg_entities[isleNum].currentValid && cg_entities[isleNum].currentState.weapon != ISLE_NONE ) {
		BG_EvaluateTrajectory( &cg_entities[isleNum].currentState.pos, cg.time, at );
		if ( bg_ships[2].state != SHIP_LOST ) {
			VectorSubtract( at, bg_ships[2].org, move );
			if ( VectorLengthSquared( move ) > 0 && VectorLengthSquared( move ) < 40000 ) {
				CG_GoreCarry( 2, move, qfalse );
			}
		}
		bg_ships[2].state = cg_entities[isleNum].currentState.weapon == ISLE_HERE ? SHIP_AFLOAT : SHIP_COMING;
		VectorCopy( at, bg_ships[2].org );
	} else {
		if ( bg_ships[2].state != SHIP_LOST ) {
			CG_GoreCarry( 2, vec3_origin, qtrue );		// it's gone, and so is the blood on it
		}
		bg_ships[2].state = SHIP_LOST;
	}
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

void Colour( byte *c, float r, float g, float b, float a ) {
	c[0] = r * 255;
	c[1] = g * 255;
	c[2] = b * 255;
	c[3] = a * 255;
}

void Sprite( qhandle_t shader, const vec3_t at, float radius, float turn, float r, float g, float b, float a ) {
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

void Quad( qhandle_t shader, const vec3_t a, const vec3_t b, const vec3_t c, const vec3_t d, float s1, float s2, const byte *near, const byte *far ) {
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
void Line( qhandle_t shader, const vec3_t a, const vec3_t b, float wide, float s1, float s2, const byte *ca, const byte *cb ) {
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

void Rope( const vec3_t a, const vec3_t b, float sag, float wide ) {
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

void Model( qhandle_t model, const vec3_t at, const vec3_t angles, float scale ) {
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
void Puff( qhandle_t shader, const vec3_t at, const vec3_t vel, float radius, float r, float g, float b, float a, int msec ) {
	localEntity_t	*le = CG_SmokePuff( at, vel, radius, r, g, b, a, msec, cg.time, 0, 0, shader );

	le->refEntity.rotation = rand() % 360;
}

void Junk( qhandle_t model, const vec3_t at, const vec3_t dir, float speed, float scale, int msec ) {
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

// where you fly to if you fire now: a line of dots
static void FlyWay( const centity_t *gun ) {
	vec3_t	angles, dir, at, from, v;
	float	yaw, pitch, t;
	int		i;
	trace_t	tr;

	yaw = AngleSubtract( cg.predictedPlayerState.viewangles[YAW], gun->currentState.angles[YAW] );
	yaw = yaw > 40 ? 40 : yaw < -40 ? -40 : yaw;
	pitch = AngleNormalize180( cg.predictedPlayerState.viewangles[PITCH] );
	pitch = pitch > SHIPGUN_DOWN ? SHIPGUN_DOWN : pitch < -FLY_UP ? -FLY_UP : pitch;
	VectorSet( angles, pitch - FLY_LIFT, gun->currentState.angles[YAW] + yaw, 0 );
	AngleVectors( angles, dir, NULL, NULL );
	VectorCopy( gun->lerpOrigin, from );
	from[0] += gun->currentState.generic1 ? -FLY_FROM : FLY_FROM;
	from[2] += 34;
	VectorScale( dir, FLY_SPEED, v );
	VectorCopy( from, at );
	for ( i = 1 ; i < 60 ; i++ ) {
		vec3_t	next;

		t = i * 0.055f;
		VectorMA( from, t, v, next );
		next[2] -= 0.5f * cg.predictedPlayerState.gravity * t * t;
		CG_Trace( &tr, at, NULL, NULL, next, cg.predictedPlayerState.clientNum, MASK_SHOT | CONTENTS_WATER );
		if ( tr.fraction < 1 ) {
			t = tr.contents & CONTENTS_WATER ? 0.1f : 0.9f;
			Sprite( sh.glow, tr.endpos, 34 + 5 * sin( cg.time * 0.01f ), 0, 1, t, 0.2f, 1 );
			return;
		}
		Sprite( sh.glow, next, 7, 0, 0.9f, 0.7f, 0.3f, 1 );
		VectorCopy( next, at );
	}
}

// somebody's head looks out of it
static void CG_InCannon( centity_t *cent, const vec3_t at, vec3_t axis[3] ) {
	clientInfo_t	*ci = &cgs.clientinfo[cent->currentState.otherEntityNum];
	refEntity_t		re;

	if ( cent->currentState.otherEntityNum == cg.predictedPlayerState.clientNum && !cg.renderingThirdPerson ) {
		FlyWay( cent );
		return;
	}
	if ( !ci->infoValid ) {
		return;
	}
	memset( &re, 0, sizeof( re ) );
	re.hModel = ci->headModel;
	re.customSkin = ci->headSkin;
	VectorMA( at, 62, axis[0], re.origin );
	VectorMA( re.origin, 2, axis[2], re.origin );
	VectorCopy( re.origin, re.oldorigin );
	VectorCopy( cent->lerpOrigin, re.lightingOrigin );
	re.renderfx = RF_LIGHTING_ORIGIN | RF_NOSHADOW;
	AxisCopy( axis, re.axis );
	Turn( re.axis, 0, sin( cg.time * 0.003f ) * 25, 0 );
	Colour( re.shaderRGBA, 1, 1, 1, 1 );
	trap_R_AddRefEntityToScene( &re );
}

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
	if ( es->frame && es->otherEntityNum < MAX_CLIENTS ) {
		CG_InCannon( cent, at, re.axis );
	}
	if ( es->time2 ) {
		// the crew has lit it
		VectorMA( at, -24, re.axis[0], at );
		at[2] += 11;
		Sprite( sh.glow, at, 7 + random() * 6, rand() % 360, 1, 0.7f, 0.3f, 1 );
		trap_R_AddLightToScene( at, 90 + rand() % 40, 1, 0.6f, 0.2f );
		trap_S_AddLoopingSound( es->number, cent->lerpOrigin, vec3_origin, sh.fuse );
	}
}

static int	ropeNear;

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
	if ( age < 0 ) {
		// cut off: what's left of it
		VectorCopy( cent->lerpOrigin, end );
		end[0] += sin( cg.time * 0.002f + es->number ) * 12;
		end[2] -= 90;
		Rope( cent->lerpOrigin, end, 0, 1.3f );
		return;
	}
	VectorSubtract( cg.predictedPlayerState.origin, end, d );
	if ( age >= ROPE_BACK && d[0] * d[0] + d[1] * d[1] < ROPE_GRAB * ROPE_GRAB && d[2] > -70 && d[2] < 60 ) {
		ropeNear = cg.time;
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

// ------------------------------------------------------------ the pieces of the ships

static const entityState_t *Hull( int ship ) {
	const entityState_t	*es = &cg_entities[hullNum[ship]].currentState;

	return hullNum[ship] && cg_entities[hullNum[ship]].currentValid && es->otherEntityNum && es->legsAnim <= MAX_BITS ? es : NULL;
}

// (from CG_ClipMoveToEntities) you bump into those that are still there
void CG_ShipBitsClip( const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, const vec3_t lo, const vec3_t hi, int skipNumber, int mask, trace_t *tr ) {
	int					ship, i;
	const entityState_t	*es;
	vec3_t				org;
	trace_t				t;

	for ( ship = 0 ; ship < 2 ; ship++ ) {
		es = Hull( ship );
		if ( !es || !seen[ship].first || es->weapon == SHIP_LOST || es->number == skipNumber ) {
			continue;
		}
		BG_EvaluateTrajectory( &es->pos, cg.physicsTime, org );
		for ( i = 0 ; i < es->legsAnim ; i++ ) {
			if ( lo[0] > org[0] + seen[ship].maxs[i][0] || hi[0] < org[0] + seen[ship].mins[i][0] || lo[1] > org[1] + seen[ship].maxs[i][1]
				|| hi[1] < org[1] + seen[ship].mins[i][1] || lo[2] > org[2] + seen[ship].maxs[i][2] || hi[2] < org[2] + seen[ship].mins[i][2] || BIT_GONE( es, i ) ) {
				continue;
			}
			trap_CM_TransformedBoxTrace( &t, start, end, mins, maxs, trap_CM_InlineModel( es->otherEntityNum + i ), mask, org, vec3_origin );
			if ( t.allsolid || t.fraction < tr->fraction ) {
				t.entityNum = es->number;		// (as in G_ShipTrace)
				*tr = t;
			} else if ( t.startsolid ) {
				tr->startsolid = qtrue;
			}
			if ( tr->allsolid ) {
				return;
			}
		}
	}
}

static void BitFlies( int ship, int num ) {
	flying_t	*p = &flying[nextFlying];
	vec3_t		size, dir, at, v;
	int			i, k;
	float		out;
	qboolean	bitten = bg_ships[ship].state == SHIP_LOST || bg_ships[ship].org[2] < -JAWS_DEPTH + 10;

	nextFlying = ( nextFlying + 1 ) % MAX_FLYING;
	memset( p, 0, sizeof( *p ) );
	p->model = cgs.inlineDrawModel[seen[ship].first + num];
	p->start = cg.time;
	VectorSubtract( seen[ship].maxs[num], seen[ship].mins[num], size );
	VectorAdd( seen[ship].maxs[num], seen[ship].mins[num], p->mid );
	VectorScale( p->mid, 0.5f, p->mid );
	VectorAdd( p->mid, bg_ships[ship].org, p->from );
	p->size = VectorLength( size );

	// away from the middle of the ship. What's in the middle: to one side or the other
	out = p->mid[0] - ( ship ? SHIP_GAP : -SHIP_GAP );
	out = fabs( out ) < 60 ? crandom() : out < 0 ? -0.7f - 0.3f * random() : 0.7f + 0.3f * random();
	VectorSet( dir, out, crandom() * 0.5f, 0 );
	if ( p->size > 420 ) {						// a mast, a sail
		VectorSet( p->vel, ( out < 0 ? -1 : 1 ) * ( 110 + rand() % 110 ), crandom() * 90, bitten ? 170 + rand() % 160 : 40 );
		p->pull = 420;
		p->spin = 24 + rand() % 30;
		VectorSet( p->axis, crandom() * 0.4f, out < 0 ? -1 : 1, 0 );		// it topples
		trap_S_StartSound( p->from, ENTITYNUM_WORLD, CHAN_AUTO, sh.snap );
	} else {
		VectorSet( p->vel, dir[0] * ( 170 + rand() % 150 ), dir[1] * 200, 150 + rand() % 170 );
		p->pull = 760;
		p->spin = 90 + rand() % 200;
		VectorSet( p->axis, crandom(), crandom(), crandom() * 0.5f );
	}
	VectorNormalize( p->axis );
	if ( VectorLength( p->axis ) < 0.5f ) {
		VectorSet( p->axis, 0, 1, 0 );
	}
	k = 5 + p->size / 45;
	for ( i = 0 ; i < k && i < 16 ; i++ ) {
		at[0] = p->from[0] + crandom() * size[0] * 0.4f;
		at[1] = p->from[1] + crandom() * size[1] * 0.4f;
		at[2] = p->from[2] + crandom() * size[2] * 0.4f;
		Junk( i % 3 ? sh.splinter : sh.plank, at, dir, 240, 1, 2600 );
		if ( i % 3 == 0 ) {
			VectorSet( v, dir[0] * 40, dir[1] * 40, 20 );
			Puff( sh.puff, at, v, 18 + rand() % 14, 0.62f, 0.52f, 0.40f, 0.5f, 900 );
		}
	}
	trap_S_StartSound( p->from, ENTITYNUM_WORLD, CHAN_AUTO, sh.crash );

	// the holes in it go as well
	for ( i = 0 ; i < MAX_SHIP_MARKS ; i++ ) {
		if ( marks[i].ship == ship && marks[i].at[0] > seen[ship].mins[num][0] - 3 && marks[i].at[0] < seen[ship].maxs[num][0] + 3 && marks[i].at[1] > seen[ship].mins[num][1] - 3
			&& marks[i].at[1] < seen[ship].maxs[num][1] + 3 && marks[i].at[2] > seen[ship].mins[num][2] - 3 && marks[i].at[2] < seen[ship].maxs[num][2] + 3 ) {
			marks[i].ship = -1;
		}
	}
}

// a piece of the wreck on the shore (EV_WRECK)
void CG_PieceFlies( qhandle_t model, const vec3_t org ) {
	flying_t	*p = &flying[nextFlying];
	vec3_t		mins, maxs, size, at, dir;
	int			i;
	float		out;

	nextFlying = ( nextFlying + 1 ) % MAX_FLYING;
	memset( p, 0, sizeof( *p ) );
	trap_R_ModelBounds( model, mins, maxs );
	p->model = model;
	p->start = cg.time;
	VectorSubtract( maxs, mins, size );
	VectorAdd( maxs, mins, p->mid );
	VectorScale( p->mid, 0.5f, p->mid );
	VectorAdd( p->mid, org, p->from );
	p->size = VectorLength( size );
	p->onLand = qtrue;
	out = p->from[0] - bg_ships[2].org[0] < 0 ? -1 : 1;
	VectorSet( dir, out, crandom() * 0.4f, 0 );
	VectorSet( p->vel, out * ( 110 + rand() % 130 ), crandom() * 120, 130 + rand() % 150 );
	p->pull = 760;
	p->spin = 80 + rand() % 170;
	VectorSet( p->axis, crandom(), crandom() + 0.2f, crandom() * 0.5f );
	if ( VectorNormalize( p->axis ) < 0.1f ) {
		VectorSet( p->axis, 0, 1, 0 );
	}
	for ( i = 0 ; i < 9 ; i++ ) {
		at[0] = p->from[0] + crandom() * size[0] * 0.4f;
		at[1] = p->from[1] + crandom() * size[1] * 0.4f;
		at[2] = p->from[2] + crandom() * size[2] * 0.4f;
		Junk( i % 3 ? sh.splinter : sh.plank, at, dir, 220, 1, 2600 );
		if ( i % 3 == 0 ) {
			VectorSet( mins, dir[0] * 40, dir[1] * 40, 20 );
			Puff( sh.puff, at, mins, 20 + rand() % 14, 0.55f, 0.50f, 0.44f, 0.5f, 900 );
		}
	}
	trap_S_StartSound( p->from, ENTITYNUM_WORLD, CHAN_AUTO, sh.crash );
}

// what has come off since the last time, and what's in the air
static void Bits( void ) {
	int					ship, i, gone[3];
	const entityState_t	*es;
	flying_t			*p;
	refEntity_t			re;
	float				t;
	vec3_t				at;

	for ( ship = 0 ; ship < 2 ; ship++ ) {
		es = Hull( ship );
		if ( !es ) {
			continue;
		}
		gone[0] = es->time;
		gone[1] = es->time2;
		gone[2] = es->powerups;
		if ( seen[ship].first != es->otherEntityNum ) {
			seen[ship].first = es->otherEntityNum;
			for ( i = 0 ; i < es->legsAnim ; i++ ) {
				trap_R_ModelBounds( cgs.inlineDrawModel[es->otherEntityNum + i], seen[ship].mins[i], seen[ship].maxs[i] );
			}
		} else if ( gone[0] != seen[ship].gone[0] || gone[1] != seen[ship].gone[1] || gone[2] != seen[ship].gone[2] ) {
			for ( i = 0 ; i < es->legsAnim ; i++ ) {
				if ( ( ( gone[i >> 5] & ~seen[ship].gone[i >> 5] ) >> ( i & 31 ) ) & 1 ) {
					BitFlies( ship, i );
				}
			}
		}
		memcpy( seen[ship].gone, gone, sizeof( gone ) );
	}

	for ( i = 0, p = flying ; i < MAX_FLYING ; i++, p++ ) {
		if ( !p->model ) {
			continue;
		}
		t = ( cg.time - p->start ) * 0.001f;
		VectorMA( p->from, t, p->vel, at );
		at[2] -= 0.5f * p->pull * t * t;
		if ( t < 0 || t > 9 || at[2] < -p->size * 0.5f - 40 ) {
			p->model = 0;
			continue;
		}
		if ( p->onLand && ( at[2] < 62 || t > 2.5f ) ) {
			// it hits the ground, and that's the end of it
			p->model = 0;
			for ( ship = 0 ; ship < 7 ; ship++ ) {
				VectorSet( re.origin, crandom(), crandom(), 1 );
				Junk( ship % 2 ? sh.splinter : sh.plank, at, re.origin, 170, 1, 3000 );
			}
			VectorSet( re.origin, 0, 0, 30 );
			Puff( sh.puff, at, re.origin, 40, 0.5f, 0.48f, 0.45f, 0.5f, 900 );
			continue;
		}
		if ( !p->wet && at[2] < 10 ) {
			p->wet = qtrue;
			at[2] = 0;
			Splash( at, p->size > 420 ? 260 : 90 );
			trap_S_StartSound( at, ENTITYNUM_WORLD, CHAN_AUTO, sh.splashSound );
			at[2] = p->from[2] + t * p->vel[2] - 0.5f * p->pull * t * t;
		}
		memset( &re, 0, sizeof( re ) );
		re.hModel = p->model;
		re.renderfx = RF_NOSHADOW;
		Colour( re.shaderRGBA, 1, 1, 1, 1 );
		RotatePointAroundVector( re.axis[0], p->axis, axisDefault[0], p->spin * t );
		RotatePointAroundVector( re.axis[1], p->axis, axisDefault[1], p->spin * t );
		RotatePointAroundVector( re.axis[2], p->axis, axisDefault[2], p->spin * t );
		// (it turns around its own middle)
		VectorMA( at, -p->mid[0], re.axis[0], at );
		VectorMA( at, -p->mid[1], re.axis[1], at );
		VectorMA( at, -p->mid[2], re.axis[2], at );
		VectorCopy( at, re.origin );
		VectorCopy( at, re.oldorigin );
		trap_R_AddRefEntityToScene( &re );
	}
}

// a sea that can stand still, and an island that comes up over the horizon
void CG_ShipPartDraw( const entityState_t *es, refEntity_t *re ) {
	int		part = es->generic1 & 15, i;
	float	f;
	vec3_t	mid;

	re->shaderRGBA[3] = 255;
	CG_Dimmed( re->shaderRGBA );
	if ( part == PART_HULL && es->otherEntityNum ) {
		refEntity_t	bit = *re;

		for ( i = 0 ; i < es->legsAnim ; i++ ) {
			if ( !BIT_GONE( es, i ) ) {
				bit.hModel = cgs.inlineDrawModel[es->otherEntityNum + i];
				trap_R_AddRefEntityToScene( &bit );
			}
		}
	}
	if ( part == PART_SEA && CG_Mire() > 0 ) {
		f = CG_Mire();				// (as green in the distance as the night over it)
		Colour( re->shaderRGBA, 1 - 0.87f * f, 1 - 0.69f * f, 1 - 0.68f * f, 1 );
	}
	if ( part == PART_SEA || part == PART_FLOOD ) {
		re->shaderTime = cg.time * 0.001f - sailed / SAIL_SPEED;
		AxisClear( re->axis );		// (apos isn't an angle here)
	} else if ( ( part == PART_ISLE || part == PART_WRECK ) && es->generic1 ) {
		re->shaderRGBA[0] = re->shaderRGBA[1] = re->shaderRGBA[2] = 255;
		f = ( ( es->generic1 >> 4 == LAND_CAVE ? 9700 : 7000 ) - fabs( re->origin[1] + ISLE_Y ) ) / 2400;
		f = f < 0.02f ? 0.02f : f > 1 ? 1 : f;
		f *= 2 - f;
		if ( f < 1 ) {
			VectorSet( mid, 0, ISLE_Y, 0 );
			VectorMA( re->origin, 1 - f, mid, re->origin );
			for ( i = 0 ; i < 3 ; i++ ) {
				VectorScale( re->axis[i], f, re->axis[i] );
			}
			re->nonNormalizedAxes = qtrue;
		}
		if ( es->generic1 >> 4 == LAND_CAVE ) {
			CG_SkullEyes( re->origin, f );
		}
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

void CG_ShipHand( int clientNum, vec3_t out ) {
	MuzzleOf( clientNum, out );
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

	if ( CG_CaveMissile( cent ) || CG_ShoreMissile( cent ) || CG_MireMissile( cent ) ) {
		return qtrue;
	}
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
	if ( es->weapon == WP_ROCKET_LAUNCHER ) {
		VectorSet( angles, 0, cg.time % 360, 0 );
		Model( sh.ball, cent->lerpOrigin, angles, 0.8f );
		Sprite( sh.glow, cent->lerpOrigin, 11 + random() * 3, 0, 0.7f, 0.35f, 0.1f, 1 );
		if ( cg.time - cent->trailTime > 28 ) {
			cent->trailTime = cg.time;
			VectorSet( v, crandom() * 6, crandom() * 6, 8 );
			Puff( sh.puff, cent->lerpOrigin, v, 7, 0.62f, 0.6f, 0.57f, 0.42f, 900 );
		}
		return qtrue;
	}
	if ( es->weapon == WP_BFG ) {
		// a skull that burns
		vectoangles( es->pos.trDelta, angles );
		angles[ROLL] = ( cg.time - es->pos.trTime ) * 0.9f;
		Model( curseSkull, cent->lerpOrigin, angles, 1.5f );
		Sprite( sh.glow, cent->lerpOrigin, 34 + random() * 8, rand() % 360, 0.12f, 0.75f, 0.22f, 1 );
		trap_R_AddLightToScene( cent->lerpOrigin, 220, 0.25f, 1, 0.4f );
		if ( cg.time - cent->trailTime > 14 ) {
			cent->trailTime = cg.time;
			VectorSet( v, crandom() * 25, crandom() * 25, 15 + random() * 25 );
			Puff( sh.glow, cent->lerpOrigin, v, 15 + rand() % 8, 0.1f, 0.6f, 0.2f, 1, 420 );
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
	if ( es->weapon == WP_KEG && es->time2 ) {
		// somebody put it there. It waits
		VectorCopy( cent->lerpOrigin, up );
		VectorSet( angles, 0, es->number * 40, 0 );
		Model( sh.keg, up, angles, 1.15f );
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

void Boom( vec3_t at, vec3_t dir, float size, float dark, int planks ) {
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

void Splash( const vec3_t at, float size ) {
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

// a musket: a straight line of smoke, that gets wider and drifts away
void CG_MusketTrail( const vec3_t start, const vec3_t end ) {
	localEntity_t	*le = CG_AllocLocalEntity();
	vec3_t			d, at, v;
	int				i;
	float			len;

	le->leType = LE_STREAK;
	le->startTime = cg.time;
	le->endTime = cg.time + 2600;
	le->radius = 1;
	VectorCopy( start, le->pos.trBase );
	VectorCopy( end, le->pos.trDelta );
	// and for a moment the ball itself
	le = CG_AllocLocalEntity();
	le->leType = LE_STREAK;
	le->startTime = cg.time;
	le->endTime = cg.time + 110;
	VectorCopy( start, le->pos.trBase );
	VectorCopy( end, le->pos.trDelta );
	VectorSubtract( end, start, d );
	len = VectorNormalize( d );
	for ( i = 0 ; i < 6 ; i++ ) {
		VectorMA( start, 10 + 9 * i, d, at );
		VectorScale( d, 110 - 14 * i, v );
		v[2] += 10;
		Puff( sh.puff, at, v, 6 + 2 * i, 0.86f, 0.85f, 0.82f, 0.5f, 1100 + 150 * i );
	}
	for ( i = 1 ; i < 9 && i * 220 < len ; i++ ) {
		VectorMA( start, i * 220 + crandom() * 60, d, at );
		VectorSet( v, crandom() * 8, crandom() * 8 - 10, 6 );
		Puff( sh.puff, at, v, 7, 0.88f, 0.87f, 0.85f, 0.35f, 1900 );
	}
}

// (from CG_AddLocalEntities)
void CG_ShipStreak( localEntity_t *le ) {
	float	f = ( le->endTime - cg.time ) / (float)( le->endTime - le->startTime );
	byte	a[4], b[4];

	if ( le->radius ) {
		vec3_t	p, q, last;
		int		i, k;
		float	len = Distance( le->pos.trBase, le->pos.trDelta );

		Colour( a, 0.9f, 0.89f, 0.86f, 0.62f * f * f );
		VectorCopy( le->pos.trBase, last );
		for ( i = 1 ; i <= 8 ; i++ ) {
			for ( k = 0 ; k < 3 ; k++ ) {
				q[k] = le->pos.trBase[k] + ( le->pos.trDelta[k] - le->pos.trBase[k] ) * i / 8.0f;
			}
			q[1] -= 26 * ( 1 - f ) * ( 1 + sin( i * 2.4f ) * 0.7f );
			q[2] += 13 * ( 1 - f ) * ( 1 + cos( i * 1.9f ) );
			VectorCopy( last, p );
			Line( sh.smoketrail, p, q, 1.6f + 9 * ( 1 - f ), ( i - 1 ) * len / 8 / 128, i * len / 8 / 128, a, a );
			VectorCopy( q, last );
		}
		return;
	}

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
	case EV_STOLEN:
		if ( es->eventParm > 0 && es->eventParm < GUN_LOOKS && cg_weapons[es->eventParm].item ) {
			if ( es->otherEntityNum2 == cg.snap->ps.clientNum ) {
				CG_Printf( "%s" S_COLOR_WHITE " took your %s!\n", cgs.clientinfo[es->otherEntityNum & 63].name, cg_weapons[es->eventParm].item->pickup_name );
			} else if ( es->otherEntityNum == cg.snap->ps.clientNum ) {
				CG_Printf( "You took the %s!\n", cg_weapons[es->eventParm].item->pickup_name );
			}
		}
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, sh.steal );
		if ( es->eventParm > 0 && es->eventParm < GUN_LOOKS ) {
			Stolen( es, position );
		}
		return qtrue;
	case EV_FLYING:
		trap_S_StartSound( NULL, es->number, CHAN_AUTO, sh.whoosh );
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
	return CG_MireEvent( cent, event, position ) || CG_ShoreEvent( cent, event, position ) || CG_CaveEvent( cent, event, position ) || CG_DeckEvent( cent, event, position ) || CG_KrakenEvent( cent, event, position ) || CG_GhostEvent( cent, event, position ) || CG_BoardEvent( cent, event, position ) || CG_CrowEvent( cent, event, position ) || CG_TridentEvent( cent, event, position );
}

// ------------------------------------------------------------ what sails past

static float Slide( float offset, float length ) {
	// (+ length / 2 .. - length / 2, at the speed of the sea)
	float	y = offset + sailed;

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
		size = isles[i].size * f * ( 2 - f ) * ( 1.001f - ( CG_Mire() > 0 ? CG_Mire() : CG_Storm() ) );	// (you don't see far in a storm)
		VectorSet( angles, 0, isles[i].turn, 0 );
		at[2] = -10 * f;
		Model( sh.isle[isles[i].model], at, angles, size );
	}
}

static void Driftwood( void ) {
	static const struct {
		float	x, y;
		int		model;
	} drift[] = { { 20, 0, 0 }, { -30, 1700, 1 }, { 960, 900, 1 }, { -1020, 2600, 0 }, { 60, 3400, 1 }, { -1700, 4300, 1 }, { 1800, 5000, 0 }, { 10, 5600, 0 } };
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
		r = 600 + i * 170;
		VectorSet( mid, i & 1 ? 500 : -460, i * 300 - 900, 1300 + i * 60 );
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
	static const float	ys[] = { -1068, -840, -600, -195, 195, 570, 780, 930, 1035, 1104 };
	vec3_t	a, b, c, d;
	byte	near[4], far[4], none[4];
	int		i, s;
	float	w1, w2, y, strong, mid = ship ? SHIP_GAP : -SHIP_GAP, along;

	strong = ( bg_sailing > 1 ? 1 : bg_sailing ) * ( bg_ships[ship].org[2] < -SHIP_MAIN ? 1 - ( -SHIP_MAIN - bg_ships[ship].org[2] ) / 210 : 1 );
	if ( bg_ships[ship].state == SHIP_LOST || strong <= 0 ) {
		return;
	}
	y = bg_ships[ship].org[1];
	Colour( far, 0.9f, 0.97f, 1, 0 );
	Colour( none, 0.9f, 0.97f, 1, 0 );
	for ( s = -1 ; s < 2 ; s += 2 ) {
		for ( i = 0 ; i < ARRAY_LEN( ys ) - 1 ; i++ ) {
			w1 = i == ARRAY_LEN( ys ) - 1 ? 8 : BG_ShipWidth( ys[i] ) + 28;
			w2 = i == ARRAY_LEN( ys ) - 2 ? 8 : BG_ShipWidth( ys[i + 1] ) + 28;
			along = 0.62f + 0.38f * i / ARRAY_LEN( ys );
			Colour( near, 0.95f, 1, 1, strong * along );
			VectorSet( a, mid + s * w1, y + ys[i], 1.2f );
			VectorSet( b, mid + s * w2, y + ys[i + 1], 1.2f );
			VectorSet( c, mid + s * ( w2 + 90 ), y + ys[i + 1] - 20, 0.8f );
			VectorSet( d, mid + s * ( w1 + 90 ), y + ys[i] - 20, 0.8f );
			Quad( sh.wake, a, b, c, d, ys[i] / 200, ys[i + 1] / 200, near, far );
		}
		// astern
		for ( i = 0 ; i < 4 ; i++ ) {
			w1 = 225 + i * 70;
			w2 = 225 + ( i + 1 ) * 70;
			Colour( near, 0.95f, 1, 1, strong * 0.6f * ( 1 - i / 4.0f ) );
			VectorSet( a, mid + s * w1, y - SHIP_WAKE - i * 420, 1.2f );
			VectorSet( b, mid + s * w2, y - SHIP_WAKE - ( i + 1 ) * 420, 1.2f );
			VectorSet( c, mid + s * w2 * 0.35f, y - SHIP_WAKE - ( i + 1 ) * 420, 0.8f );
			VectorSet( d, mid + s * w1 * 0.35f, y - SHIP_WAKE - i * 420, 0.8f );
			Quad( sh.wake, a, b, c, d, -i * 2.1f, -( i + 1 ) * 2.1f, near, none );
		}
	}
}

// a place on a ship, in its own numbers, to the world
void OnShip( int ship, float x, float y, float z, vec3_t out ) {
	vec3_t	v;

	VectorSet( v, x, y, z );
	BG_FromShip( ship, v, out );
}

static void ShipSmoke( int ship ) {
	static int			next[2], spray[2];
	static const float	spots[5][3] = { { 135, 495, SHIP_GUN + 90 }, { 90, -150, SHIP_MAIN }, { -120, 375, SHIP_MAIN }, { 60, -720, SHIP_QUARTER }, { 0, 840, SHIP_FORE } };
	vec3_t	at, v;
	int		whole, i, n;

	if ( !hullNum[ship] || bg_ships[ship].state == SHIP_LOST ) {
		// bubbles, where it went
		if ( bg_ships[ship].state == SHIP_LOST && bg_ships[ship].org[2] > -1300 && cg.time > spray[ship] ) {
			spray[ship] = cg.time + 45;
			OnShip( ship, crandom() * 255, crandom() * 975, 0, at );
			at[2] = 3;
			VectorSet( v, crandom() * 30, -40, 25 + rand() % 50 );
			Puff( rand() & 1 ? sh.splash : sh.puff, at, v, 14 + rand() % 22, 0.92f, 0.97f, 1, 0.7f, 900 );
		}
		return;
	}
	whole = cg_entities[hullNum[ship]].currentState.frame;
	// the bow in the waves
	if ( cg.time > spray[ship] && bg_ships[ship].org[2] > -SHIP_MAIN && bg_sailing > 0.3f ) {
		spray[ship] = cg.time + 70 + rand() % 60;
		n = rand() & 1 ? 1 : -1;
		OnShip( ship, n * ( 30 + rand() % 80 ), 1117 - rand() % 75, 0, at );
		at[2] = 3;
		VectorSet( v, ( ship ? -n : n ) * ( 40 + rand() % 50 ), -90, 60 + rand() % 60 );
		Puff( rand() & 1 ? sh.splash : sh.puff, at, v, 13 + rand() % 14, 0.94f, 0.98f, 1, 0.6f, 800 );
		if ( bg_ships[ship].state == SHIP_GOING ) {
			OnShip( ship, crandom() * 300, crandom() * 1050, 0, at );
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
// ------------------------------------------------------------ a hook took somebody's gun

/*
Everybody sees it: the gun itself flies out of their hands, on a rope, to whoever took it, and turns over
their head for a moment. Those two get its picture on their screens as well: it comes, or it's torn away
*/
static void Stolen( const entityState_t *es, const vec3_t at ) {
	theft_t	*t = &thefts[nextTheft];
	int		i;
	vec3_t	v;

	nextTheft = ( nextTheft + 1 ) % MAX_THEFTS;
	memset( t, 0, sizeof( *t ) );
	t->start = cg.time;
	t->weapon = es->eventParm;
	t->thief = es->otherEntityNum & ( MAX_CLIENTS - 1 );
	t->victim = es->otherEntityNum2 & ( MAX_CLIENTS - 1 );
	VectorCopy( at, t->from );
	t->from[2] += 12;
	CG_RegisterWeapon( t->weapon );
	if ( t->victim == cg.snap->ps.clientNum && !cg.renderingThirdPerson ) {
		// (not in your own face)
		VectorMA( cg.refdef.vieworg, 46, cg.refdef.viewaxis[0], t->from );
		VectorMA( t->from, -16, cg.refdef.viewaxis[2], t->from );
	} else for ( i = 0 ; i < 12 ; i++ ) {
		VectorSet( v, crandom() * 170, crandom() * 170, 40 + random() * 150 );
		Puff( sh.glow, t->from, v, 5 + rand() % 7, 1, 0.75f, 0.25f, 1, 500 + rand() % 400 );
	}
	trap_S_StartSound( t->from, ENTITYNUM_WORLD, CHAN_AUTO, sh.reel );
	if ( t->thief == cg.snap->ps.clientNum || t->victim == cg.snap->ps.clientNum ) {
		trap_S_StartLocalSound( sh.steal, CHAN_LOCAL_SOUND );
		trap_S_StartLocalSound( t->thief == cg.snap->ps.clientNum ? sh.coin : sh.rip, CHAN_LOCAL_SOUND );
	}
}

static void Thefts( void ) {
	int				i, k, age;
	theft_t			*t;
	vec3_t			to, at, hand, v, angles;
	float			f, scale;
	qboolean		mine;
	refEntity_t		re;
	weaponInfo_t	*wi;

	for ( i = 0, t = thefts ; i < MAX_THEFTS ; i++, t++ ) {
		age = cg.time - t->start;
		if ( !t->start || age < 0 || age > THEFT_SHOWS || ( !cg_entities[t->thief].currentValid && t->thief != cg.snap->ps.clientNum ) ) {
			t->start = 0;
			continue;
		}
		wi = &cg_weapons[t->weapon];
		mine = t->thief == cg.snap->ps.clientNum && !cg.renderingThirdPerson;
		if ( mine ) {
			if ( age > THEFT_FLIES ) {
				continue;			// (it's in your hands: the picture, below)
			}
			VectorMA( cg.refdef.vieworg, 34, cg.refdef.viewaxis[0], to );
			VectorMA( to, -15, cg.refdef.viewaxis[2], to );
			VectorCopy( to, hand );
		} else {
			if ( t->thief == cg.snap->ps.clientNum ) {
				VectorCopy( cg.predictedPlayerState.origin, to );
			} else {
				VectorCopy( cg_entities[t->thief].lerpOrigin, to );
			}
			VectorCopy( to, hand );
			hand[2] += 10;
			to[2] += 58 + 3 * sin( cg.time * 0.006f );
		}
		scale = t->victim == cg.snap->ps.clientNum ? 1.2f : 1.5f;
		if ( age < THEFT_FLIES ) {
			f = age / (float)THEFT_FLIES;
			f = f * f * ( 3 - 2 * f );
			for ( k = 0 ; k < 3 ; k++ ) {
				at[k] = t->from[k] + ( to[k] - t->from[k] ) * f;
			}
			at[2] += ( mine ? 16 : 34 ) * sin( f * M_PI );
			if ( mine ) {
				scale = 1.5f - 0.8f * f;
			} else if ( t->victim == cg.snap->ps.clientNum ) {
				scale = 0.5f + 0.7f * f;
			}
			Rope( hand, at, 2, 1.2f );
			if ( cg.time - t->trail > 16 && ( f > 0.4f || t->victim != cg.snap->ps.clientNum ) ) {
				t->trail = cg.time;
				VectorSet( v, crandom() * 25, crandom() * 25, crandom() * 25 );
				Puff( sh.glow, at, v, 6 + rand() % 5, 1, 0.75f, 0.25f, 0.9f, 450 );
			}
		} else {
			VectorCopy( to, at );
			f = ( THEFT_SHOWS - age ) / 300.0f;
			if ( f < 1 ) {
				scale *= f;
				at[2] -= 30 * ( 1 - f );			// down to its new owner
			}
		}
		Sprite( sh.glow, at, 38 * scale, cg.time * 0.05f, 0.9f, 0.6f, 0.15f, 1 );
		if ( !wi->weaponModel ) {
			continue;
		}
		memset( &re, 0, sizeof( re ) );
		VectorSet( angles, age < THEFT_FLIES ? age * 0.9f : 0, cg.time * 0.32f, 0 );
		AnglesToAxis( angles, re.axis );
		VectorCopy( at, re.origin );
		for ( k = 0 ; k < 3 ; k++ ) {
			VectorScale( re.axis[k], scale, re.axis[k] );
			VectorMA( re.origin, -wi->weaponMidpoint[k], re.axis[k], re.origin );
		}
		VectorCopy( re.origin, re.oldorigin );
		VectorCopy( at, re.lightingOrigin );
		re.nonNormalizedAxes = qtrue;
		re.hModel = wi->weaponModel;
		re.renderfx = RF_MINLIGHT | RF_NOSHADOW | RF_LIGHTING_ORIGIN;
		Colour( re.shaderRGBA, 1, 1, 1, 1 );
		trap_R_AddRefEntityToScene( &re );
	}
}

static void TheftPicture( qhandle_t shader, float x, float y, float size, float r, float g, float b, float a ) {
	vec4_t	colour;

	colour[0] = r;
	colour[1] = g;
	colour[2] = b;
	colour[3] = a;
	trap_R_SetColor( colour );
	CG_DrawPic( x - size / 2, y - size / 2, size, size, shader );
	trap_R_SetColor( NULL );
}

// (from CG_DrawShips)
static void DrawThefts( void ) {
	int			i, age;
	theft_t		*t;
	float		f, x, y, size, a;
	vec4_t		red;
	qhandle_t	icon;

	for ( i = 0, t = thefts ; i < MAX_THEFTS ; i++, t++ ) {
		age = cg.time - t->start;
		if ( !t->start || age < 0 ) {
			continue;
		}
		icon = cg_weapons[t->weapon].weaponIcon;
		if ( t->thief == cg.snap->ps.clientNum && age > THEFT_FLIES - 120 ) {
			// it lands in your hands: big, then down to where your ammo is
			age -= THEFT_FLIES - 120;
			f = age / 160.0f;
			size = f < 1 ? 40 + 60 * f : f < 2 ? 100 - 24 * ( f - 1 ) : 76;
			x = 320;
			y = 330;
			a = 1;
			if ( age > 1000 ) {
				f = ( age - 1000 ) / 350.0f;
				if ( f > 1 ) {
					continue;
				}
				size *= 1 - 0.7f * f;
				y += 115 * f * f;
				a = 1 - f * f;
			}
			TheftPicture( sh.glow, x, y, size * 2.7f, 0.8f * a, 0.5f * a, 0.12f * a, a );
			TheftPicture( icon, x, y, size, 1, 1, 1, a );
			TheftPicture( cg_weapons[WP_GAUNTLET].weaponIcon, x - size * 0.62f, y - size * 0.42f, size * 0.5f, 1, 0.9f, 0.6f, a );
		} else if ( t->victim == cg.snap->ps.clientNum && age < 1100 ) {
			// torn out of yours
			f = age / 1100.0f;
			a = 1 - f * f;
			if ( age < 550 ) {
				VectorSet( red, 0.8f, 0.05f, 0 );
				red[3] = 0.5f * ( 1 - age / 550.0f );
				CG_FillRect( 0, 0, 640, 18, red );
				CG_FillRect( 0, 462, 640, 18, red );
				CG_FillRect( 0, 18, 18, 444, red );
				CG_FillRect( 622, 18, 18, 444, red );
			}
			x = 320 + ( age < 300 ? 7 * sin( age * 0.09f ) : 0 );
			y = 340 - ( age > 300 ? 190 * ( f - 0.27f ) : 0 );
			size = 84 * ( age > 300 ? 1 - 0.7f * ( f - 0.27f ) : 1 );
			TheftPicture( icon, x, y, size, 1, 0.35f, 0.3f, a );
			TheftPicture( cg_weapons[WP_GAUNTLET].weaponIcon, x, y - size * 0.6f, size * 0.55f, 1, 1, 1, a );
		}
	}
}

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
	Bits();
	Marks();
	Thefts();
	CG_AddSkeletons();
	CG_AddKraken();
	CG_AddBoarders();
	CG_AddBolts();
	CG_AddShore();
	CG_AddMire();
	CG_AddWhips();
	if ( !CG_CaveSound() && !CG_StormSound() && !CG_MireSound() ) {
		trap_S_AddLoopingSound( ENTITYNUM_WORLD, cg.refdef.vieworg, vec3_origin, sh.sea );
	}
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
	static float	at = 1;		// so much of it
	float			step;

	if ( !cg_shipSway.value ) {
		return 0;
	}
	// the island lies still. (Over a second, so the view doesn't jump at the pier)
	step = cg.frametime * 0.001f;
	if ( cg.snap && BG_OnIsle( cg.predictedPlayerState.origin ) ) {
		at -= step;
	} else {
		at += step;
	}
	at = at < 0 ? 0 : ( at > 1 ? 1 : at );
	return at * cg_shipSway.value * ( sin( cg.time * 0.00085f ) + 0.4f * sin( cg.time * 0.0019f + 1 ) );
}

// ------------------------------------------------------------ on the screen

static void Prompt( int y, const char *text, float *colour ) {
	CG_DrawStringExt( 320 - CG_DrawStrlen( text ) * 4, y, text, colour, qfalse, qtrue, 8, 14, 0 );
}

// how long the ship stays
static void DrawIsle( void ) {
	entityState_t	*es = &cg_entities[isleNum].currentState;
	static float	gold[4] = { 1, 0.85f, 0.45f, 1 }, red[4] = { 1, 0.35f, 0.25f, 1 };
	const char		*text;
	int				left;

	if ( !isleNum || bg_ships[2].state == SHIP_LOST ) {
		return;
	}
	if ( es->weapon == ISLE_HERE ) {
		left = ( es->time2 - cg.time ) / 1000;
		if ( left < 0 ) {
			left = 0;
		}
		text = va( "%i:%02i", left / 60, left % 60 );
		CG_DrawStringExt( 320 - CG_DrawStrlen( text ) * 5, 28, text, left < 16 ? red : gold, qtrue, qtrue, 10, 15, 0 );
	}
}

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
			name = state == SHIP_LOST && bg_ships[2].state != SHIP_LOST ? "SUNK" : "SINKING";
			colour[1] = colour[2] = 0.35f;
			colour[3] = 0.6f + 0.4f * sin( cg.time * 0.008f );
		}
		w = CG_DrawStrlen( name ) * 7;
		CG_DrawStringExt( i ? x : x + 120 - w, 5, name, colour, qtrue, qtrue, 7, 10, 0 );
	}
	DrawIsle();
	CG_DrawDeck();
	DrawThefts();
	if ( cg.snap->ps.stats[STAT_HEALTH] <= 0 || cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		return;
	}
	if ( cg.snap->ps.stats[STAT_HELD] & HELD_TENTACLE ) {
		CG_DrawStringExt( 320 - 26 * 4, 300, "It has got you! Shoot at it!", colorRed, qfalse, qtrue, 8, 14, 0 );
	}
	if ( cg.snap->ps.stats[STAT_SHIPGUN] > 0 ) {
		qboolean	in = cg.snap->ps.stats[STAT_HELD] & HELD_CANNON;
		int			age;

		cent = &cg_entities[cg.snap->ps.stats[STAT_SHIPGUN] - 1];
		age = cg.time - cent->currentState.time;
		if ( age >= SHIPGUN_RELOAD ) {
			Prompt( 300, in ? "ATTACK to fire yourself!" : "ATTACK to fire", colorYellow );
		} else {
			Prompt( 298, "Loading", colorWhite );
			CG_FillRect( 270, 316, 100, 5, back );
			VectorSet( colour, 0.9f, 0.7f, 0.3f );
			colour[3] = 0.9f;
			CG_FillRect( 270, 316, age * 100.0f / SHIPGUN_RELOAD, 5, colour );
		}
		Prompt( 324, in ? "SPACE to get out" : "SPACE to climb in", colorWhite );
	} else if ( cg.snap->ps.stats[STAT_ROPE] > 0 ) {
		Prompt( 300, "SPACE to let go", colorYellow );
	} else if ( cg.time - ropeNear < 100 ) {
		Prompt( 300, "SPACE to grab the rope", colorYellow );
	}
}
