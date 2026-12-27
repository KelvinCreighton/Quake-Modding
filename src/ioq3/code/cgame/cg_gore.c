// cg_gore.c -- minimods (mm_gore): every weapon kills in its own way, and blood
// behaves like a liquid: it flies in drops, pools, runs down walls, drips from
// ceilings, dries, and sticks to shoes.
//
// Everybody dies as what they are (goreSpecies): humans bleed red, Klesk and Sorlag
// don't, machines leak oil and throw sparks, Bones is dry. Whoever is blown up comes
// apart into pieces of their own body, in their own skin: models/bodies/, cut from
// the player models by src/tools/make_body_parts.py. Without those files (they are in
// the local pk3) the pieces are Quake 3's own gibs.
//
// All of it is only drawn: nothing here changes the game. The server's one part
// is telling us how a player died (generic1 of a dead player = MOD_*).

#include "cg_local.h"

// Which way it all falls. In a mod with gravity from any side (GORE_GRAVITY, see cg_local.h there)
// that depends on where it is; everywhere else it's -Z.
#ifndef GORE_GRAVITY
#define GORE_LIFT( p, h )				( (p)[2] += ( h ) )
#define GORE_SINK( p, h )				( (p)[2] -= ( h ) )
#define GORE_LIFTV( v, at, h )			( (v)[2] += ( h ) )			// v = a speed, at a place
#define GORE_SINKV( v, at, h )			( (v)[2] -= ( h ) )
#define GORE_THROW( v, at, h )			( (v)[2] = ( h ) )
#define GORE_WHERE( d, drop )
#define GORE_FALL( v, drop, h )			( (v)[2] -= ( h ) )			// (for drops: which one)
#define GORE_FALLEN( p, drop, h )		( (p)[2] -= ( h ) )
#define GORE_DOWNWARD( v, at )			VectorSet( v, 0, 0, -1 )
#define GORE_UPNESS( normal, at )		( (normal)[2] )
#define GORE_RIGHT( right, dir, at )	VectorSet( right, (dir)[1], -(dir)[0], 0 )
#define GORE_TURN( v, at )								// v was made as if up is +Z
#define GORE_UNTURN( v, at )
#define GORE_TURNMORE( v, base, at )					// the same for what's added to base
#define GORE_STAND( axis, at )
#define GORE_AWAY( v, push, at, up )
#endif

#define GORE_AMOUNT			3		// how much of everything (1 = a third of it)

#define MAX_DROPS			3072	// blood in the air
#define MAX_DECALS			3072	// polygons of blood on surfaces
#define BIG_DECALS			480		// of those, kept for pools and big splats
#define MAX_DRIPS			480		// blood running down walls
#define MAX_POOLS			64
#define MAX_BLEEDERS		16		// fresh corpses
#define MAX_IMPLOSIONS		8
#define MAX_SCREEN_BLOOD	32

#define DECAL_TIME			30000	// ms blood stays
#define DECAL_FADE			3000
#define DROP_GRAVITY		800
#define POOL_RADIUS			65.0f
#define IMPLODE_TIME		1000	// ms the black hole takes to swallow a body
#define IMPLODE_PIECES		11
#define MELT_START			500		// ms after death that a plasma victim starts melting
#define MELT_TIME			2000
#define ASH_START			2200	// ms after death that a lightning victim crumbles
#define ASH_TIME			1800
#define TWITCH_TIME			1500	// ms the current keeps the body moving
#define WOUND_TIME			5000	// ms somebody who got hit leaves a trail
#define KICK_DIST			30		// this close to a loose piece kicks it
#define FOOTPRINTS			16		// steps before shoes are clean
#define SCREEN_BLOOD_TIME	3500
#define BONE_TIME			18000	// ms bones and organs stay (up to 6 s more)
#define MAX_ROPES			16		// intestines
#define ROPE_POINTS			14
#define ROPE_STEP			5.0f	// units between those points
#define ROPE_TIME			20000
#define MAX_STANDERS		8		// skeletons that haven't noticed yet
#define STAND_TIME			1900	// ms until they do
#define SHATTER_TIME		2500	// killed this soon after thawing (freeze gun) = shatters

typedef struct {
	vec3_t		org, vel;
	float		size;
	int			startTime;		// may be in the future: hanging from a ceiling
	int			endTime;		// 0 = unused
	int			blood;
	int			clear;			// nothing in its way until this time
} goreDrop_t;

typedef struct {
	int			startTime;
	int			endTime;		// 0 = unused
	int			growTime;		// ms to reach full size
	int			numVerts;
	qboolean	ash;			// black instead of red
	int			blood;
	vec3_t		xyz[MAX_VERTS_ON_POLY];
	float		st[MAX_VERTS_ON_POLY][2];
} goreDecal_t;

typedef struct {
	vec3_t		start, side, down;
	float		length, width;
	int			startTime;
	int			endTime;
	int			blood;
} goreDrip_t;

typedef struct {
	vec3_t		org;
	float		radius;
	int			startTime, endTime;
	int			blood;
} gorePool_t;

typedef struct {
	int			entityNum;
	int			mod;
	int			startTime;		// 0 = unused
	int			nextSpurt;
	int			nextSmoke;
	float		yaw;
	vec3_t		org;
	qboolean	pooled;
	qboolean	ashed;
	int			species;
} goreBleeder_t;

typedef struct {
	vec3_t		org;
	int			startTime;		// 0 = unused
	int			nextDrops;
	int			clientNum;
	float		phase[IMPLODE_PIECES];
	float		dist[IMPLODE_PIECES];
	float		height[IMPLODE_PIECES];
} goreImplosion_t;

typedef struct {
	float		x, y, size, run;
	int			startTime;		// 0 = unused
	int			blood;
} goreScreen_t;

typedef struct {
	vec3_t		lastPos;
	int			steps;
	int			blood;
} goreShoes_t;

static goreDrop_t		drops[MAX_DROPS];
static int				nextDrop;
static goreDecal_t		decals[MAX_DECALS];
static int				nextSmallDecal, nextBigDecal;
static goreDrip_t		drips[MAX_DRIPS];
static int				nextDrip;
static gorePool_t		pools[MAX_POOLS];
static int				nextPool;
static goreBleeder_t	bleeders[MAX_BLEEDERS];
static int				nextBleeder;
static goreImplosion_t	implosions[MAX_IMPLOSIONS];
static int				nextImplosion;
static goreScreen_t		screenBlood[MAX_SCREEN_BLOOD];
static int				nextScreen;
static goreShoes_t		shoes[MAX_CLIENTS];
static int				woundedUntil[MAX_CLIENTS];
static int				nextWoundDrop[MAX_CLIENTS];
static qboolean			decalAsh;		// what CG_GoreDecal is making

// when did each corpse die? (corpses change entity number when the player respawns)
static int				clientDeathTime[MAX_CLIENTS];
static int				corpseDeathTime[MAX_GENTITIES];
static int				corpseSeenFrame[MAX_GENTITIES];

// our own models (made by src/tools/make_gore_models.py), and how they lie on the floor
typedef enum {
	GK_NONE,
	GK_SKULL, GK_JAW, GK_RIBCAGE, GK_SPINE, GK_PELVIS, GK_LONGBONE, GK_FOREARM, GK_HAND, GK_FOOT,
	GK_SKULLSPINE,		// the last of the bones
	GK_HEART, GK_EYEBALL, GK_MEATBALL,
	GK_BODY,			// a piece of somebody (bodyParts)
	GK_SHARD1, GK_SHARD2,
	GK_NUM
} goreKind_t;

typedef struct {
	char		*model;
	float		height;		// of its middle, at rest
	float		pitch;
} goreKindInfo_t;

static goreKindInfo_t	kindInfo[GK_NUM] = {
	{ "", 0, 0 },
	{ "skull", 4.2f, 0 },
	{ "jaw", 1.4f, 0 },
	{ "ribcage", 4.4f, -90 },
	{ "spine", 2, 90 },
	{ "pelvis", 2.5f, -75 },
	{ "longbone", 1.2f, 0 },
	{ "forearm", 1, 0 },
	{ "hand", 1.7f, 0 },
	{ "foot", 1.3f, 0 },
	{ "skullspine", 4.2f, -84 },
	{ "heart", 1.8f, 90 },
	{ "eyeball", 1.7f, 0 },
	{ "meatball", 5.6f, 0 },
	{ "", 0, 0 },
	{ "shard1", 0.8f, 0 },
	{ "shard2", 0.8f, 0 }
};
static qhandle_t		kindModel[GK_NUM];
static qhandle_t		gutShader, burntBoneShader, xrayShader;

#define SKEL_PARTS		17

typedef struct {
	int			kind;
	vec3_t		origin;
	vec3_t		axis[3];
	float		stretch;	// along axis[0] (the spine: axis[2])
} skelPart_t;

typedef struct {
	vec3_t		org;		// on the floor
	float		yaw;
	int			startTime;	// 0 = unused
	qboolean	looked;
	int			species;
} goreStander_t;

typedef struct {
	vec3_t		p[ROPE_POINTS], v[ROPE_POINTS];
	int			startTime;
	int			endTime;	// 0 = unused
	qboolean	still;
	int			blood;		// not BLOOD_RED = a cable, or guts of that colour
} goreRope_t;

static goreStander_t	standers[MAX_STANDERS];
static int				nextStander;
static goreRope_t		ropes[MAX_ROPES];
static int				nextRope;
static int				lastFrozen[MAX_CLIENTS];
static qboolean			clientShattered[MAX_CLIENTS];
static qboolean			corpseShattered[MAX_GENTITIES];

/*
======================================================================

WHO BLEEDS WHAT

======================================================================
*/

typedef enum {
	BLOOD_RED,			// the only one with its own pictures (id's)
	BLOOD_OIL,
	BLOOD_JELLY,		// what's inside an eye
	BLOOD_AMBER,
	BLOOD_GREEN,
	BLOOD_TAR,
	BLOOD_OLD,			// has been dead for a while
	BLOOD_DUST,			// from here on: dry
	BLOOD_EMBER,		// from here on: glows, and leaves no stain
	BLOOD_SPARK,
	BLOOD_NUM
} goreBlood_t;

static float	bloodColor[BLOOD_NUM][3] = {
	{ 0.55f, 0.02f, 0.02f },
	{ 0.07f, 0.06f, 0.05f },
	{ 0.80f, 0.72f, 0.66f },
	{ 0.74f, 0.36f, 0.02f },
	{ 0.20f, 0.50f, 0.05f },
	{ 0.12f, 0.04f, 0.06f },
	{ 0.30f, 0.09f, 0.05f },
	{ 0.74f, 0.69f, 0.57f },
	{ 1.00f, 0.50f, 0.10f },
	{ 1.00f, 0.88f, 0.50f }
};

typedef enum {
	SP_HUMAN, SP_CYBORG, SP_ORBB, SP_BONES, SP_KLESK, SP_SORLAG, SP_URIEL, SP_DEAD,
	SP_NUM
} goreSpeciesNum_t;

#define SPF_MACHINE		1		// sparks
#define SPF_NOFLESH		2		// no organs, no lumps of meat: scraps instead
#define SPF_NOSKELETON	4		// no human skeleton inside

typedef struct {
	int			blood;
	int			mixed, mixedOneIn;		// every so many drops are something else
	int			flags;
	char		*fleshName, *boneName, *cutName;		// "" = the human ones
	qhandle_t	flesh, bone, cut;
} goreSpecies_t;

static goreSpecies_t	species[SP_NUM] = {
	{ BLOOD_RED, 0, 0, 0, "", "", "" },
	{ BLOOD_RED, BLOOD_OIL, 3, SPF_MACHINE, "", "minimods/goreMetal", "cyborg" },
	{ BLOOD_JELLY, BLOOD_OIL, 2, SPF_MACHINE | SPF_NOFLESH | SPF_NOSKELETON, "minimods/goreMetal", "minimods/goreMetal", "cyborg" },
	{ BLOOD_DUST, 0, 0, SPF_NOFLESH | SPF_NOSKELETON, "minimods/bone", "", "" },
	{ BLOOD_AMBER, 0, 0, 0, "minimods/meatAmber", "minimods/boneAmber", "amber" },
	{ BLOOD_GREEN, 0, 0, 0, "minimods/meatGreen", "minimods/boneGreen", "green" },
	{ BLOOD_TAR, BLOOD_EMBER, 5, 0, "minimods/meatTar", "minimods/boneTar", "tar" },
	{ BLOOD_OLD, 0, 0, 0, "minimods/meatOld", "minimods/boneOld", "old" }
};

// everybody who isn't here is human
static struct {
	char	*model, *skin;		// skin NULL = all of them
	int		species;
} speciesOf[] = {
	{ "anarki", NULL, SP_CYBORG },
	{ "keel", NULL, SP_CYBORG },
	{ "tankjr", NULL, SP_CYBORG },
	{ "visor", NULL, SP_CYBORG },
	{ "orbb", NULL, SP_ORBB },
	{ "bones", NULL, SP_BONES },
	{ "klesk", NULL, SP_KLESK },
	{ "sorlag", NULL, SP_SORLAG },
	{ "uriel", NULL, SP_URIEL },
	{ "biker", "cadavre", SP_DEAD }
};

// the pieces of a body, in the order of bodyPartName
#define BODY_PARTS		10
#define MAX_BODIES		32

static char		*bodyPartName[BODY_PARTS] = {
	"torso", "pelvis", "thigh_l", "shin_l", "uarm_l", "farm_l", "thigh_r", "shin_r", "uarm_r", "farm_r"
};
// which bones of a skeleton (CG_BuildSkeleton) are inside each of them
static int		bodyPartBones[BODY_PARTS] = {
	( 1 << 1 ) | ( 1 << 2 ), 1 << 0,
	1 << 5, ( 1 << 6 ) | ( 1 << 7 ), 1 << 8, ( 1 << 9 ) | ( 1 << 10 ),
	1 << 11, ( 1 << 12 ) | ( 1 << 13 ), 1 << 14, ( 1 << 15 ) | ( 1 << 16 )
};
#define HEAD_BONES		( ( 1 << 3 ) | ( 1 << 4 ) )

typedef struct {
	char		name[MAX_QPATH];
	qboolean	present;
	qhandle_t	part[BODY_PARTS], cut[BODY_PARTS];
} goreBody_t;

static goreBody_t	bodies[MAX_BODIES];
static int			numBodies;
static qhandle_t	stainShader, stainScreenShader, gutGreyShader;

// whose blood is flowing right now: set before making anything
static int			bloodNow, speciesNow;

static void CG_GoreSpecies( int sp ) {
	speciesNow = sp;
	bloodNow = species[sp].blood;
}

static qboolean CG_GoreIs( int flag ) {
	return ( species[speciesNow].flags & flag ) != 0;
}

static int CG_GoreClientSpecies( int clientNum ) {
	int				i;
	clientInfo_t	*ci;

	if ( clientNum < 0 || clientNum >= MAX_CLIENTS || !cgs.clientinfo[clientNum].infoValid ) {
		return SP_HUMAN;
	}
	ci = &cgs.clientinfo[clientNum];
	for ( i = 0 ; i < ARRAY_LEN( speciesOf ) ; i++ ) {
		if ( !Q_stricmp( ci->modelName, speciesOf[i].model )
			&& ( !speciesOf[i].skin || !Q_stricmp( ci->skinName, speciesOf[i].skin ) ) ) {
			return speciesOf[i].species;
		}
	}
	return SP_HUMAN;
}

// players and corpses
static void CG_GoreVictim( const centity_t *cent ) {
	CG_GoreSpecies( cent->currentState.eType == ET_PLAYER || cent->currentState.number < MAX_CLIENTS
		? CG_GoreClientSpecies( cent->currentState.clientNum ) : SP_HUMAN );
}

static goreBody_t *CG_GoreBody( const char *modelName ) {
	int				i;
	goreBody_t		*b;
	fileHandle_t	f;
	char			*path;

	for ( i = 0, b = bodies ; i < numBodies ; i++, b++ ) {
		if ( !Q_stricmp( b->name, modelName ) ) {
			return b->present ? b : NULL;
		}
	}
	if ( numBodies == MAX_BODIES ) {
		return NULL;
	}
	numBodies++;
	memset( b, 0, sizeof( *b ) );
	Q_strncpyz( b->name, modelName, sizeof( b->name ) );
	path = va( "models/bodies/%s/torso.md3", modelName );
	if ( trap_FS_FOpenFile( path, &f, FS_READ ) <= 0 ) {
		return NULL;
	}
	trap_FS_FCloseFile( f );
	b->present = qtrue;
	for ( i = 0 ; i < BODY_PARTS ; i++ ) {
		b->part[i] = trap_R_RegisterModel( va( "models/bodies/%s/%s.md3", modelName, bodyPartName[i] ) );
		b->cut[i] = trap_R_RegisterModel( va( "models/bodies/%s/%s_cut.md3", modelName, bodyPartName[i] ) );
	}
	return b;
}

static goreBody_t *CG_GoreClientBody( int clientNum ) {
	if ( clientNum < 0 || clientNum >= MAX_CLIENTS || !cgs.clientinfo[clientNum].infoValid ) {
		return NULL;
	}
	return CG_GoreBody( cgs.clientinfo[clientNum].modelName );
}

// when a player's own model is loaded, so there's no hitch at their first death
void CG_GoreRegisterBody( const char *modelName ) {
	CG_GoreBody( modelName );
}

static void CG_BloodModulate( polyVert_t *v, int blood, float light, int alpha ) {
	int		k;
	float	c;

	for ( k = 0 ; k < 3 ; k++ ) {
		c = bloodColor[blood][k] * light;
		v->modulate[k] = c > 255 ? 255 : c;
	}
	v->modulate[3] = alpha;
}

void CG_GoreRegister( void ) {
	int		i;

	for ( i = 0 ; i < SP_NUM ; i++ ) {
		species[i].flesh = species[i].fleshName[0] ? trap_R_RegisterShader( species[i].fleshName ) : 0;
		species[i].bone = species[i].boneName[0] ? trap_R_RegisterShader( species[i].boneName ) : 0;
		species[i].cut = species[i].cutName[0] ? trap_R_RegisterSkin( va( "models/gore/cut_%s.skin", species[i].cutName ) ) : 0;
	}
	stainShader = trap_R_RegisterShader( "minimods/stain" );
	stainScreenShader = trap_R_RegisterShader( "minimods/stainScreen" );
	gutGreyShader = trap_R_RegisterShader( "minimods/gutGrey" );
	for ( i = 1 ; i < GK_NUM ; i++ ) {
		if ( !kindInfo[i].model[0] ) {
			continue;
		}
		kindModel[i] = trap_R_RegisterModel( va( "models/gore/%s.md3", kindInfo[i].model ) );
	}
	gutShader = trap_R_RegisterShader( "minimods/gut" );
	burntBoneShader = trap_R_RegisterShader( "minimods/burntBone" );
	xrayShader = trap_R_RegisterShader( "minimods/xray" );
}

qboolean CG_GoreOn( void ) {
	return cg_blood.integer && mm_gore.integer;
}

/*
======================================================================

BLOOD ON SURFACES

======================================================================
*/

static goreDecal_t *CG_AllocDecal( qboolean big ) {
	goreDecal_t	*d;

	if ( big ) {
		d = &decals[nextBigDecal];
		nextBigDecal = ( nextBigDecal + 1 ) % BIG_DECALS;
	} else {
		d = &decals[BIG_DECALS + nextSmallDecal];
		nextSmallDecal = ( nextSmallDecal + 1 ) % ( MAX_DECALS - BIG_DECALS );
	}
	return d;
}

// pieces of the map went away, and the blood on them
void CG_GoreLost( int chunk, const byte *lost, const vec3_t mins, const vec3_t maxs ) {
	int			i, j;
	vec3_t		mid, lo, hi;

	for ( i = 0 ; i < 3 ; i++ ) {
		lo[i] = mins[i] - 200;		// (no stain is bigger: a quick look at one corner first)
		hi[i] = maxs[i] + 200;
	}

	for ( i = 0 ; i < MAX_DECALS ; i++ ) {
		if ( decals[i].endTime && BoundsIntersectPoint( lo, hi, decals[i].xyz[0] ) ) {
			VectorClear( mid );
			for ( j = 0 ; j < decals[i].numVerts ; j++ ) {
				VectorMA( mid, 1.0f / decals[i].numVerts, decals[i].xyz[j], mid );
			}
			if ( CG_BreakOnLost( chunk, lost, mid ) ) {
				decals[i].endTime = 0;
			}
		}
	}
	for ( i = 0 ; i < MAX_DRIPS ; i++ ) {
		if ( drips[i].endTime && BoundsIntersectPoint( lo, hi, drips[i].start ) && CG_BreakOnLost( chunk, lost, drips[i].start ) ) {
			drips[i].endTime = 0;
		}
	}
}

static void CG_FinishDecal( goreDecal_t *d, int growTime ) {
	d->startTime = cg.time;
	d->endTime = cg.time + DECAL_TIME;
	d->growTime = growTime;
	d->ash = decalAsh;
	d->blood = bloodNow;
}

/*
=================
CG_GoreDecal

A stain, rx by ry units (half sizes). With growTime it spreads out from its
middle. "along" is the direction of rx, or NULL for a random one.
=================
*/
#define	GORE_FRAGMENTS	64
#define	GORE_POINTS		256

static void CG_GoreDecal( const vec3_t origin, const vec3_t normal, const vec3_t along,
						 float rx, float ry, int growTime, qboolean big ) {
	static markFragment_t	fragments[GORE_FRAGMENTS];
	static vec3_t			points[GORE_POINTS];
	vec3_t			n, ax, ay, corners[4], projection, delta, p, q;
	float			sx, sy;
	int				i, j, num, tries;
	goreDecal_t		*d;
	trace_t			tr;

	if ( !cg_addMarks.integer || ( bloodNow >= BLOOD_EMBER && !decalAsh ) ) {
		return;
	}
	VectorNormalize2( normal, n );
	if ( along ) {
		VectorMA( along, -DotProduct( along, n ), n, ax );
	}
	if ( !along || VectorNormalize( ax ) < 0.01f ) {
		PerpendicularVector( p, n );
		RotatePointAroundVector( ax, n, p, random() * 360 );
	}
	CrossProduct( ax, n, ay );		// this way round, or the engine clips it all away

	for ( i = 0 ; i < 4 ; i++ ) {
		sx = ( i == 1 || i == 2 ) ? rx : -rx;
		sy = ( i >= 2 ) ? ry : -ry;
		VectorMA( origin, sx, ax, corners[i] );
		VectorMA( corners[i], sy, ay, corners[i] );
	}
	VectorScale( n, -20, projection );
	num = CG_MarkFragments( 4, (void *)corners, projection, GORE_POINTS, points[0],
		GORE_FRAGMENTS, fragments );

	for ( i = 0 ; i < num ; i++ ) {
		d = CG_AllocDecal( big );
		d->numVerts = fragments[i].numPoints;
		if ( d->numVerts > MAX_VERTS_ON_POLY ) {
			d->numVerts = MAX_VERTS_ON_POLY;
		}
		for ( j = 0 ; j < d->numVerts ; j++ ) {
			VectorCopy( points[fragments[i].firstPoint + j], d->xyz[j] );
			VectorSubtract( d->xyz[j], origin, delta );
			d->st[j][0] = 0.5f + DotProduct( delta, ax ) * 0.5f / rx;
			d->st[j][1] = 0.5f + DotProduct( delta, ay ) * 0.5f / ry;
		}
		CG_FinishDecal( d, growTime );
	}
	if ( num ) {
		return;
	}

	// Map Creator blocks aren't part of the map, so the engine finds nothing
	// there: use a plain square, smaller if it would stick out over an edge
	for ( tries = 0 ; tries < 3 ; tries++ ) {
		for ( i = 0 ; i < 4 ; i++ ) {
			sx = ( i == 1 || i == 2 ) ? rx : -rx;
			sy = ( i >= 2 ) ? ry : -ry;
			VectorMA( origin, sx, ax, corners[i] );
			VectorMA( corners[i], sy, ay, corners[i] );
			VectorMA( corners[i], 2, n, p );
			VectorMA( corners[i], -2, n, q );
			CG_Trace( &tr, p, NULL, NULL, q, -1, CONTENTS_SOLID );
			if ( tr.startsolid || tr.fraction == 1 ) {
				break;
			}
			VectorMA( tr.endpos, 0.2f, n, corners[i] );
		}
		if ( i == 4 ) {
			d = CG_AllocDecal( big );
			d->numVerts = 4;
			for ( j = 0 ; j < 4 ; j++ ) {
				VectorCopy( corners[j], d->xyz[j] );
				d->st[j][0] = ( j == 1 || j == 2 ) ? 1 : 0;
				d->st[j][1] = ( j >= 2 ) ? 1 : 0;
			}
			CG_FinishDecal( d, growTime );
			return;
		}
		rx *= 0.5f;
		ry *= 0.5f;
	}
}

/*
=================
CG_GoreDrip

Blood running down a wall from here
=================
*/
static goreDrip_t *CG_GoreDrip( const vec3_t origin, const vec3_t normal, float maxLength ) {
	goreDrip_t	*d;
	trace_t		tr;
	vec3_t		down, p, q;
	float		len;

	if ( bloodNow >= BLOOD_DUST ) {
		return NULL;
	}
	GORE_DOWNWARD( down, origin );
	VectorMA( down, GORE_UPNESS( normal, origin ), normal, down );
	if ( VectorNormalize( down ) < 0.5f ) {
		return NULL;		// not steep enough to run
	}
	// how far down does the wall go?
	VectorMA( origin, 1, normal, p );
	VectorMA( p, maxLength, down, q );
	CG_Trace( &tr, p, NULL, NULL, q, -1, CONTENTS_SOLID );
	maxLength *= tr.fraction;
	for ( len = 6 ; len < maxLength ; len += 6 ) {
		VectorMA( origin, len, down, p );
		VectorMA( p, -2, normal, q );
		VectorMA( p, 2, normal, p );
		CG_Trace( &tr, p, NULL, NULL, q, -1, CONTENTS_SOLID );
		if ( tr.startsolid || tr.fraction == 1 ) {
			break;
		}
	}
	len -= 6;
	if ( len < 6 ) {
		return NULL;
	}
	d = &drips[nextDrip];
	nextDrip = ( nextDrip + 1 ) % MAX_DRIPS;
	VectorMA( origin, 0.3f, normal, d->start );
	VectorCopy( down, d->down );
	CrossProduct( normal, down, d->side );
	d->length = len;
	d->width = 0.4f + random() * 0.8f;
	d->startTime = cg.time + rand() % 500;
	d->endTime = cg.time + DECAL_TIME;
	d->blood = bloodNow;
	return d;
}

// how much of its length a run of blood has covered: quick at first, then it creeps
static float CG_DripLength( float length, int age ) {
	float	f;

	f = 1 - age / 5000.0f;
	if ( f < 0 ) {
		f = 0;
	}
	return length * ( 1 - f * f * f );
}

// a stain on the floor below origin that isn't a pool
static void CG_GoreDecal2Floor( const vec3_t origin, float radius, int growTime ) {
	trace_t		tr;
	vec3_t		end;

	VectorCopy( origin, end );
	GORE_SINK( end, 72 );
	CG_Trace( &tr, origin, NULL, NULL, end, -1, CONTENTS_SOLID );
	if ( !tr.startsolid && tr.fraction < 1 ) {
		CG_GoreDecal( tr.endpos, tr.plane.normal, NULL, radius, radius, growTime, qtrue );
	}
}

static void CG_GorePool( const vec3_t origin, float radius, int growTime ) {
	trace_t		tr;
	vec3_t		end;
	gorePool_t	*p;

	if ( bloodNow >= BLOOD_DUST ) {
		return;
	}
	VectorCopy( origin, end );
	GORE_SINK( end, 72 );
	CG_Trace( &tr, origin, NULL, NULL, end, -1, CONTENTS_SOLID );
	if ( tr.startsolid || tr.fraction == 1 || GORE_UPNESS( tr.plane.normal, origin ) < 0.7f
		|| ( CG_PointContents( tr.endpos, -1 ) & CONTENTS_NODROP ) ) {
		return;
	}
	CG_GoreDecal( tr.endpos, tr.plane.normal, NULL, radius, radius, growTime, qtrue );
	p = &pools[nextPool];
	nextPool = ( nextPool + 1 ) % MAX_POOLS;
	VectorCopy( tr.endpos, p->org );
	p->radius = radius * 0.6f;		// the stain picture has a ragged edge
	p->blood = bloodNow;
	p->startTime = cg.time;
	p->endTime = cg.time + DECAL_TIME * 2 / 3;	// too dry to step in after that
}

/*
======================================================================

BLOOD IN THE AIR

======================================================================
*/

static void CG_GoreDrop( const vec3_t org, const vec3_t vel, float size, int delay ) {
	goreDrop_t	*d;

	d = &drops[nextDrop];
	nextDrop = ( nextDrop + 1 ) % MAX_DROPS;
	VectorCopy( org, d->org );
	VectorCopy( vel, d->vel );
	d->size = size;
	d->startTime = cg.time + delay;
	d->endTime = d->startTime + 3000;
	d->clear = 0;
	d->blood = ( species[speciesNow].mixedOneIn && !( rand() % species[speciesNow].mixedOneIn ) )
		? species[speciesNow].mixed : bloodNow;
}

// a cone of drops (spread 0 = a beam, 1 = half a ball), or a whole ball without dir
static void CG_GoreSpray( const vec3_t org, const vec3_t dir, float spread, float minSpeed,
						 float maxSpeed, int count ) {
	int		i, j;
	vec3_t	v;

	count *= ( bloodNow == BLOOD_DUST ) ? 1 : GORE_AMOUNT;
	while ( count-- > 0 ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			v[j] = crandom();
		}
		VectorNormalize( v );
		if ( dir ) {
			VectorScale( v, spread, v );
			for ( i = 0 ; i < 3 ; i++ ) {
				v[i] += dir[i];
			}
			VectorNormalize( v );
		}
		VectorScale( v, minSpeed + random() * ( maxSpeed - minSpeed ), v );
		CG_GoreDrop( org, v, 0.5f + random() * 1.3f, 0 );
	}
}

// blood that went up high comes down as rain
static void CG_GoreRain( const vec3_t org, float radius, int count ) {
	vec3_t	top, spot, vel;
	trace_t	tr;

	if ( bloodNow >= BLOOD_DUST ) {
		return;
	}
	VectorCopy( org, top );
	GORE_LIFT( top, 300 );
	CG_Trace( &tr, org, NULL, NULL, top, -1, CONTENTS_SOLID );
	if ( tr.startsolid ) {
		return;
	}
	count *= GORE_AMOUNT;
	while ( count-- > 0 ) {
		VectorCopy( tr.endpos, spot );
		spot[0] += crandom() * radius;
		spot[1] += crandom() * radius;
		spot[2] -= 6;
		GORE_TURNMORE( spot, tr.endpos, org );
		VectorSet( vel, crandom() * 25, crandom() * 25, -60 );
		GORE_TURN( vel, spot );
		CG_GoreDrop( spot, vel, 0.5f + random() * 0.9f, 500 + rand() % 2400 );
	}
}

// long splashes over the floor, away from the middle
static void CG_GoreStreaks( const vec3_t org, int count, float length ) {
	int		i;
	float	angle, len;
	vec3_t	dir, spot, end;
	trace_t	tr;

	count *= GORE_AMOUNT;
	for ( i = 0 ; i < count ; i++ ) {
		angle = ( i + random() * 0.7f ) * 2 * M_PI / count;
		len = length * ( 0.45f + random() * 0.55f );
		VectorSet( dir, cos( angle ), sin( angle ), 0 );
		GORE_TURN( dir, org );
		VectorMA( org, len * 1.1f, dir, spot );
		CG_Trace( &tr, org, NULL, NULL, spot, -1, CONTENTS_SOLID );
		if ( tr.fraction < 1 ) {
			continue;
		}
		VectorCopy( spot, end );
		GORE_SINK( end, 72 );
		CG_Trace( &tr, spot, NULL, NULL, end, -1, CONTENTS_SOLID );
		if ( tr.fraction < 1 && !tr.startsolid && !( tr.surfaceFlags & SURF_NOIMPACT ) ) {
			CG_GoreDecal( tr.endpos, tr.plane.normal, dir, len, 5 + random() * 6, 250, qtrue );
		}
	}
}

// a cloud of blood too fine to fall
static void CG_GoreMist( const vec3_t org, int count, float radius ) {
	vec3_t			spot, vel;
	localEntity_t	*le;

	count *= GORE_AMOUNT;
	while ( count-- > 0 ) {
		VectorSet( spot, org[0] + crandom() * radius, org[1] + crandom() * radius, org[2] + crandom() * radius * 0.7f );
		VectorSet( vel, crandom() * 45, crandom() * 45, 10 + random() * 35 );
		GORE_TURN( vel, org );
		le = CG_SmokePuff( spot, vel, 26 + random() * 22, bloodColor[bloodNow][0], bloodColor[bloodNow][1],
			bloodColor[bloodNow][2], 0.45f, 1300 + random() * 1300, cg.time, 0, 0,
			cgs.media.smokePuffShader );
		le->refEntity.rotation = rand() % 360;
	}
}

static void CG_GoreDropHit( goreDrop_t *d, trace_t *tr ) {
	float	r;
	vec3_t	org, vel;

	d->endTime = 0;
	if ( tr->surfaceFlags & SURF_NOIMPACT ) {
		return;
	}
	speciesNow = SP_HUMAN;		// (nothing mixed in)
	bloodNow = d->blood;
	r = d->size * ( 3 + random() * 4 );
	// fast drops leave streaks
	CG_GoreDecal( tr->endpos, tr->plane.normal, d->vel,
		r * ( 1 + VectorLength( d->vel ) * 0.0012f ), r, 0, qfalse );
	if ( GORE_UPNESS( tr->plane.normal, tr->endpos ) < -0.7f ) {
		// ceiling: comes loose again a bit later
		if ( rand() & 1 ) {
			VectorMA( tr->endpos, 1, tr->plane.normal, org );
			VectorClear( vel );
			CG_GoreDrop( org, vel, d->size, 400 + rand() % 3000 );
		}
	} else if ( GORE_UPNESS( tr->plane.normal, tr->endpos ) < 0.3f && d->size > 0.9f && ( rand() & 1 ) ) {
		CG_GoreDrip( tr->endpos, tr->plane.normal, 12 + random() * 50 );
	}
}

static void CG_GoreQuad( polyVert_t *v, const vec3_t a, const vec3_t b, const vec3_t side,
						   float wa, float wb, int blood, int red, int alpha ) {
	int			i;

	VectorMA( a, -wa, side, v[0].xyz );
	VectorMA( a, wa, side, v[1].xyz );
	VectorMA( b, wb, side, v[2].xyz );
	VectorMA( b, -wb, side, v[3].xyz );
	for ( i = 0 ; i < 4 ; i++ ) {
		v[i].st[0] = ( i == 1 || i == 2 ) ? 1 : 0;
		v[i].st[1] = ( i >= 2 ) ? 1 : 0;
		if ( blood == BLOOD_RED ) {
			v[i].modulate[0] = red;
			v[i].modulate[1] = v[i].modulate[2] = red / 14;
			v[i].modulate[3] = alpha;
		} else {
			CG_BloodModulate( &v[i], blood, red * 1.8f, alpha );
		}
	}
}

static void CG_AddGoreQuad( qhandle_t shader, const vec3_t a, const vec3_t b, const vec3_t side,
						   float wa, float wb, int blood, int red, int alpha ) {
	polyVert_t	v[4];

	CG_GoreQuad( v, a, b, side, wa, wb, blood, red, alpha );
	trap_R_AddPolyToScene( shader, 4, v );
}

#define DROP_AHEAD		80		// ms
#define DROP_BATCH		64		// for one call to the engine

static void CG_RunDrops( float dt ) {
	static polyVert_t	dropQuads[4 * DROP_BATCH];
	int			i, num = 0;
	goreDrop_t	*d;
	vec3_t		next, view, side, tail, ahead;
	trace_t		tr;
	float		len, width;

	for ( i = 0, d = drops ; i < MAX_DROPS ; i++, d++ ) {
		if ( !d->endTime || cg.time < d->startTime ) {
			continue;
		}
		if ( cg.time > d->endTime ) {
			d->endTime = 0;
			continue;
		}
		if ( dt > 0 ) {
			GORE_WHERE( d, i );
			GORE_FALL( d->vel, i, DROP_GRAVITY * dt );
			VectorMA( d->org, dt, d->vel, next );
			if ( cg.time >= d->clear || d->clear > cg.time + DROP_AHEAD ) {
				// (thousands of these, so not every frame: a longer step first. Only close
				// to something it takes the exact one)
				VectorMA( d->org, DROP_AHEAD * 0.001f, d->vel, ahead );
				GORE_FALLEN( ahead, i, 0.5f * DROP_GRAVITY * ( DROP_AHEAD * 0.001f ) * ( DROP_AHEAD * 0.001f ) );
				CG_Trace( &tr, d->org, NULL, NULL, ahead, -1, CONTENTS_SOLID );
				if ( tr.startsolid ) {
					d->endTime = 0;
					continue;
				}
				if ( tr.fraction == 1 && dt * 1000 < DROP_AHEAD ) {
					d->clear = cg.time + DROP_AHEAD - (int)( dt * 1000 );
				} else if ( tr.fraction > 0.3f && dt * 1000 < DROP_AHEAD * tr.fraction * 0.5f ) {
					d->clear = cg.time + (int)( DROP_AHEAD * tr.fraction * 0.6f - dt * 1000 );
				} else {
					CG_Trace( &tr, d->org, NULL, NULL, next, -1, CONTENTS_SOLID );
					if ( tr.fraction < 1 ) {
						CG_GoreDropHit( d, &tr );
						continue;
					}
				}
			}
			VectorCopy( next, d->org );
#ifdef GORE_LAVA
			// (all the metal is below the ground floor, z = 0)
			if ( next[2] < 0 && ( CG_PointContents( next, -1 ) & CONTENTS_LAVA ) ) {
				if ( d->blood < BLOOD_EMBER && !( rand() & 3 ) ) {
					CG_LavaFlare( next, 1 );
				}
				d->endTime = 0;
				continue;
			}
#endif
		}
		if ( CG_OutOfView( d->org, 16 ) ) {
			continue;
		}
		// a short streak along its path
		len = VectorLength( d->vel ) * 0.022f;
		if ( len < d->size * 1.5f ) {
			len = d->size * 1.5f;
		} else if ( len > 14 ) {
			len = 14;
		}
		VectorSubtract( d->org, cg.refdef.vieworg, view );
		// smaller right in front of your eyes, where it would be a big triangle
		width = ( VectorLength( view ) - 20 ) / 180;
		if ( width <= 0 || DotProduct( view, cg.refdef.viewaxis[0] ) < 0 ) {
			continue;		// too close or behind you
		}
		if ( width > 1 ) {
			width = 1;
		}
		len *= 0.3f + 0.7f * width;
		width *= d->size;
		VectorNormalize2( d->vel, tail );
		if ( VectorLength( tail ) < 0.5f ) {
			VectorSet( tail, 0, 0, -1 );
		}
		VectorMA( d->org, -len, tail, tail );
		CrossProduct( d->vel, view, side );
		if ( VectorNormalize( side ) < 0.01f ) {
			continue;
		}
		CG_GoreQuad( dropQuads + 4 * num, tail, d->org, side, width * 0.25f, width * 0.7f, d->blood, 130, 235 );
		if ( ++num == DROP_BATCH ) {
			trap_R_AddPolysToScene( cgs.media.bloodDropShader, 4, dropQuads, num );
			num = 0;
		}
	}
	if ( num ) {
		trap_R_AddPolysToScene( cgs.media.bloodDropShader, 4, dropQuads, num );
	}
}

static void CG_AddDecals( void ) {
	int			i, j, age, color;
	goreDecal_t	*d;
	polyVert_t	v[MAX_VERTS_ON_POLY];
	float		grow, shade, alpha;

	for ( i = 0, d = decals ; i < MAX_DECALS ; i++, d++ ) {
		if ( !d->endTime ) {
			continue;
		}
		if ( cg.time >= d->endTime ) {
			d->endTime = 0;
			continue;
		}
		// (its corners can't be further than this from the first)
		if ( CG_OutOfView( d->xyz[0], i < BIG_DECALS ? 300 : 140 ) ) {
			continue;
		}
		age = cg.time - d->startTime;
		grow = 1;
		if ( age < d->growTime ) {
			grow = 0.12f + 0.88f * sqrt( (float)age / d->growTime );
		}
		shade = 1 - 0.6f * age / DECAL_TIME;		// blood goes dark as it dries
		alpha = 1;
		if ( d->endTime - cg.time < DECAL_FADE ) {
			alpha = (float)( d->endTime - cg.time ) / DECAL_FADE;
		}
		// one color for all corners
		if ( d->blood == BLOOD_RED || d->ash ) {
			v[0].modulate[0] = v[0].modulate[1] = v[0].modulate[2] = d->ash ? 14 : 255 * shade;
			v[0].modulate[3] = 255 * alpha;
		} else {
			CG_BloodModulate( &v[0], d->blood, 235 * shade, ( d->blood == BLOOD_DUST ? 130 : 255 ) * alpha );
		}
		color = *(int *)v[0].modulate;
		for ( j = 0 ; j < d->numVerts ; j++ ) {
			VectorCopy( d->xyz[j], v[j].xyz );
			v[j].st[0] = d->st[j][0];
			v[j].st[1] = d->st[j][1];
			*(int *)v[j].modulate = color;
		}
		if ( grow < 1 ) {
			for ( j = 0 ; j < d->numVerts ; j++ ) {
				v[j].st[0] = 0.5f + ( v[j].st[0] - 0.5f ) / grow;
				v[j].st[1] = 0.5f + ( v[j].st[1] - 0.5f ) / grow;
			}
		}
		trap_R_AddPolyToScene( ( d->blood == BLOOD_RED || d->ash ) ? cgs.media.bloodDecalShader : stainShader, d->numVerts, v );
	}
}

static void CG_AddDrips( void ) {
	int			i, age;
	goreDrip_t	*d;
	float		f, len, alpha;
	vec3_t		end, tip;

	for ( i = 0, d = drips ; i < MAX_DRIPS ; i++, d++ ) {
		if ( cg.time >= d->endTime || cg.time <= d->startTime ) {
			continue;
		}
		if ( CG_OutOfView( d->start, d->length + 8 ) ) {
			continue;
		}
		age = cg.time - d->startTime;
		len = CG_DripLength( d->length, age );
		alpha = 1;
		if ( d->endTime - cg.time < DECAL_FADE ) {
			alpha = (float)( d->endTime - cg.time ) / DECAL_FADE;
		}
		VectorMA( d->start, len, d->down, end );
		VectorMA( end, d->width * 1.6f, d->down, tip );
		f = 110 - 60.0f * age / DECAL_TIME;
		if ( d->width > 2 ) {
			// a smear from something sliding down: ragged, like the stains
			CG_AddGoreQuad( d->blood == BLOOD_RED ? cgs.media.bloodDecalShader : stainShader, d->start, tip, d->side,
				d->width * 1.3f, d->width * 2, d->blood, f * 2.2f, 255 * alpha );
			continue;
		}
		CG_AddGoreQuad( cgs.media.bloodDripShader, d->start, end, d->side, d->width * 0.45f, d->width, d->blood, f, 225 * alpha );
		CG_AddGoreQuad( cgs.media.bloodDripShader, end, tip, d->side, d->width, d->width * 0.3f, d->blood, f, 225 * alpha );
	}
}

/*
======================================================================

BLOOD ON THE SCREEN

======================================================================
*/

// blood in your face, if you were close to it and looking at it
static void CG_GoreScreen( const vec3_t org, float range, int count ) {
	vec3_t			dir;
	trace_t			tr;
	float			dist;
	goreScreen_t	*s;

	if ( cg.renderingThirdPerson || bloodNow >= BLOOD_DUST ) {
		return;
	}
	VectorSubtract( org, cg.refdef.vieworg, dir );
	dist = VectorNormalize( dir );
	if ( dist > range || ( dist > 40 && DotProduct( dir, cg.refdef.viewaxis[0] ) < 0.4f ) ) {
		return;
	}
	CG_Trace( &tr, cg.refdef.vieworg, NULL, NULL, org, -1, CONTENTS_SOLID );
	if ( tr.fraction < 1 ) {
		return;
	}
	count *= GORE_AMOUNT;
	while ( count-- > 0 ) {
		s = &screenBlood[nextScreen];
		nextScreen = ( nextScreen + 1 ) % MAX_SCREEN_BLOOD;
		s->startTime = cg.time + rand() % 80 + 1;
		s->blood = bloodNow;
		s->size = 50 + random() * 110;
		s->run = 30 + random() * 90;
		// around the edges, so you can still aim
		s->x = random() * 230;
		if ( rand() & 1 ) {
			s->x = 640 - s->x;
		}
		s->y = random() * 330;
	}
}

void CG_DrawGoreScreen( void ) {
	int				i, age;
	goreScreen_t	*s;
	float			f, x, y, w, h, slide;
	vec4_t			color;

	for ( i = 0, s = screenBlood ; i < MAX_SCREEN_BLOOD ; i++, s++ ) {
		if ( !s->startTime || cg.time < s->startTime ) {
			continue;
		}
		age = cg.time - s->startTime;
		if ( age >= SCREEN_BLOOD_TIME ) {
			s->startTime = 0;
			continue;
		}
		f = (float)age / SCREEN_BLOOD_TIME;
		color[0] = color[1] = color[2] = 1;
		if ( s->blood != BLOOD_RED ) {
			VectorCopy( bloodColor[s->blood], color );
		}
		color[3] = 0.85f * ( 1 - f * f );
		slide = s->run * f;

		trap_R_SetColor( color );
		x = s->x - s->size / 2;
		y = s->y - s->size / 2 + slide * 0.25f;
		w = h = s->size;
		CG_AdjustFrom640( &x, &y, &w, &h );
		trap_R_DrawStretchPic( x, y, w, h, 0, 0, 1, 1,
			s->blood == BLOOD_RED ? cgs.media.bloodScreenShader : stainScreenShader );

		// and a run below it
		color[0] = 0.4f;
		color[1] = color[2] = 0.02f;
		if ( s->blood != BLOOD_RED ) {
			VectorScale( bloodColor[s->blood], 0.8f, color );
		}
		color[3] *= 0.8f;
		trap_R_SetColor( color );
		x = s->x - 1.5f;
		y = s->y + slide * 0.25f;
		w = 3;
		h = s->size * 0.25f + slide;
		CG_AdjustFrom640( &x, &y, &w, &h );
		trap_R_DrawStretchPic( x, y, w, h, 0, 0, 0, 0, cgs.media.whiteShader );
	}
	trap_R_SetColor( NULL );
}

/*
======================================================================

GIBS

======================================================================
*/

#define NUM_GIB_MODELS	11

static qhandle_t CG_GibModel( int i ) {
	switch ( i % NUM_GIB_MODELS ) {
	case 0: return cgs.media.gibSkull;
	case 1: return cgs.media.gibChest;
	case 2: return cgs.media.gibAbdomen;
	case 3: return cgs.media.gibIntestine;
	case 4: return cgs.media.gibLeg;
	case 5: return cgs.media.gibArm;
	case 6: return cgs.media.gibBrain;
	case 7: return cgs.media.gibForearm;
	case 8: return cgs.media.gibFoot;
	case 9: return cgs.media.gibLeg;
	default: return cgs.media.gibFist;
	}
}

// burnt gibs are black and leave smoke instead of blood
static localEntity_t *CG_GoreGib( const vec3_t org, const vec3_t vel, int model, qboolean burnt ) {
	localEntity_t	*le;
	refEntity_t		*re;
	int				i;

	le = CG_AllocLocalEntity();
	re = &le->refEntity;
	le->leType = LE_FRAGMENT;
	le->leFlags = LEF_GORE | LEF_TUMBLE;
	le->startTime = cg.time;
	le->endTime = cg.time + 9000 + random() * 5000;

	VectorCopy( org, re->origin );
	AxisCopy( axisDefault, re->axis );
	re->hModel = CG_GibModel( model );
	if ( burnt ) {
		le->leFlags |= LEF_BURNT;
		re->customShader = cgs.media.charredShader;
	} else {
		re->customShader = species[speciesNow].flesh;
	}
	le->goreSpecies = speciesNow;

	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time;
	VectorCopy( org, le->pos.trBase );
	VectorCopy( vel, le->pos.trDelta );

	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	for ( i = 0 ; i < 3 ; i++ ) {
		le->angles.trBase[i] = random() * 360;
		le->angles.trDelta[i] = crandom() * 500;
	}

	le->bounceFactor = 0.45f;
	le->leBounceSoundType = LEBS_BLOOD;
	le->leMarkType = burnt ? LEMT_BURN : LEMT_BLOOD;
	if ( bloodNow == BLOOD_DUST ) {		// dry: no trail, no splat
		le->leBounceSoundType = LEBS_NONE;
		le->leMarkType = LEMT_NONE;
	}
	return le;
}

// le->radius of a gib is its size (0 = normal). Turning it resets that, so
// this is called again after every turn
void CG_GoreGibScale( localEntity_t *le ) {
	int		i;

	if ( !le->radius ) {
		return;
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorScale( le->refEntity.axis[i], le->radius, le->refEntity.axis[i] );
	}
	le->refEntity.nonNormalizedAxes = qtrue;
}

// a gib and the raw side of it, if it has one
void CG_GoreAddEntity( localEntity_t *le ) {
	refEntity_t	re;

	trap_R_AddRefEntityToScene( &le->refEntity );
	if ( !le->goreCut ) {
		return;
	}
	re = le->refEntity;
	re.hModel = le->goreCut;
	re.customSkin = species[le->goreSpecies].cut;
#ifdef GORE_LAVA
	if ( le->leFlags & LEF_BURNT ) {
		re.customShader = cgs.media.charredShader;
	}
#endif
	trap_R_AddRefEntityToScene( &re );
}

static localEntity_t *CG_GoreBit( const vec3_t org, const vec3_t vel, int kind, qboolean burnt );

// what flies around instead of meat, from those who have none
static localEntity_t *CG_GoreScrap( const vec3_t org, const vec3_t vel ) {
	localEntity_t	*le;

	le = CG_GoreBit( org, vel, ( rand() & 1 ) ? GK_SHARD1 : GK_SHARD2, qfalse );
	le->radius = 0.25f + random() * 0.55f;
	le->refEntity.customShader = species[speciesNow].flesh;
	le->bounceFactor = 0.55f;
	return le;
}

// small lumps of meat, mostly following dir
static void CG_GoreChunks( const vec3_t org, const vec3_t dir, float speed, float sideways, int count, int flags ) {
	localEntity_t	*le;
	vec3_t			v;

	count *= GORE_AMOUNT;
	while ( count-- > 0 ) {
		VectorScale( dir, speed * ( 0.5f + random() ), v );
		v[0] += crandom() * sideways;
		v[1] += crandom() * sideways;
		GORE_LIFTV( v, org, crandom() * sideways * 0.6f + 90 );
		if ( CG_GoreIs( SPF_NOFLESH ) ) {
			if ( count & 1 ) {
				CG_GoreScrap( org, v );
			}
			continue;
		}
		le = CG_GoreGib( org, v, 2 + ( rand() & 1 ), qfalse );		// abdomen or intestine
		le->radius = 0.25f + random() * 0.3f;
		le->leFlags |= flags;
	}
}

// their own head
static void CG_GoreHead( const vec3_t org, const vec3_t dir, int clientNum ) {
	localEntity_t	*le;
	clientInfo_t	*ci;
	vec3_t			v, spot;

	ci = &cgs.clientinfo[clientNum];
	if ( !ci->infoValid || !ci->headModel ) {
		return;
	}
	VectorCopy( org, spot );
	GORE_LIFT( spot, 26 );
	VectorScale( dir, 130, v );
	v[0] += crandom() * 50;
	v[1] += crandom() * 50;
	GORE_THROW( v, spot, 290 + random() * 90 );
	le = CG_GoreGib( spot, v, 0, qfalse );
	le->refEntity.hModel = ci->headModel;
	le->refEntity.customSkin = ci->headSkin;
	le->refEntity.customShader = 0;
	le->leFlags |= LEF_HEAD;
	le->endTime = cg.time + 25000;
	le->bounceFactor = 0.55f;
}

static void CG_GoreGibs( const vec3_t org, const vec3_t push, float sideways, float up,
						int count, int burntOneIn, qboolean lumps ) {
	int				i;
	vec3_t			v;
	localEntity_t	*le;

	count *= GORE_AMOUNT;
	for ( i = 0 ; i < count ; i++ ) {
		v[0] = crandom() * sideways + push[0];
		v[1] = crandom() * sideways + push[1];
		v[2] = up * ( 0.4f + random() ) + push[2];
		GORE_TURNMORE( v, push, org );
		if ( CG_GoreIs( SPF_NOFLESH ) ) {
			if ( i & 1 ) {
				CG_GoreScrap( org, v );
			}
		} else if ( lumps ) {
			// their own arms and legs fly around too (CG_GoreBones): only meat here
			le = CG_GoreGib( org, v, 2 + ( i & 1 ), burntOneIn && ( i % burntOneIn ) == 0 );
			le->radius = 0.3f + random() * 0.5f;
		} else {
			CG_GoreGib( org, v, i, burntOneIn && ( i % burntOneIn ) == 0 );
		}
	}
}

// a gib in flight (called instead of the normal blood puffs)
void CG_GoreGibTrail( localEntity_t *le ) {
	vec3_t	vel, up;
	int		step;

	CG_GoreSpecies( le->goreSpecies );
#ifdef GORE_LAVA
	if ( cg.time > le->startTime + 200 && ( CG_PointContents( le->refEntity.origin, -1 ) & CONTENTS_LAVA ) ) {
		CG_LavaFlare( le->refEntity.origin, le->radius ? 3 : 5 );
		le->endTime = cg.time;		// gone
		return;
	}
#endif
	step = ( ( le->leFlags & LEF_BURNT ) ? 90 : 55 ) / GORE_AMOUNT;
	if ( le->radius || ( le->goreKind && le->goreKind != GK_BODY ) ) {
		step *= 3;		// a small lump, or a bone
	}
	if ( cg.time / step == ( cg.time - cg.frametime ) / step ) {
		return;
	}
	if ( le->leFlags & LEF_BURNT ) {
		VectorSet( up, 0, 0, 25 );
		GORE_TURN( up, le->refEntity.origin );
		CG_SmokePuff( le->refEntity.origin, up, 9, 0.25f, 0.25f, 0.25f, 0.6f, 900, cg.time, 0, 0,
			cgs.media.smokePuffShader );
		return;
	}
	BG_EvaluateTrajectoryDelta( &le->pos, cg.time, vel );
	VectorScale( vel, 0.35f, vel );
	vel[0] += crandom() * 25;
	vel[1] += crandom() * 25;
	CG_GoreDrop( le->refEntity.origin, vel, 0.5f + random(), 0 );
}

// a gib hits something. qtrue = it stuck there
qboolean CG_GoreGibHit( localEntity_t *le, trace_t *tr ) {
	float		r;
	goreDrip_t	*d;

	if ( le->leMarkType != LEMT_BLOOD ) {
		return qfalse;
	}
	le->leMarkType = LEMT_NONE;		// one splat each
	CG_GoreSpecies( le->goreSpecies );
	r = 12 + random() * 16;
	if ( le->goreKind == GK_MEATBALL ) {
		r *= 2.5f;
	} else if ( le->radius || ( le->goreKind && le->goreKind != GK_BODY ) ) {
		r *= 0.6f;
	}
	CG_GoreDecal( tr->endpos, tr->plane.normal, NULL, r, r, 0, qfalse );
	CG_GoreSpray( le->refEntity.origin, tr->plane.normal, 0.9f, 40, 160, 4 );

	if ( ( tr->surfaceFlags & SURF_NOIMPACT ) || GORE_UPNESS( tr->plane.normal, tr->endpos ) > 0.3f
		|| ( !( le->leFlags & LEF_PINNED ) && ( random() > 0.6f || le->goreKind == GK_MEATBALL || le->goreKind == GK_BODY
			|| ( le->goreKind && le->goreKind <= GK_SKULLSPINE ) ) ) ) {	// bones don't stick
		return qfalse;
	}
	// stuck to the wall or ceiling for a moment. It slides down slowly and
	// leaves a smear (a wide run of blood that grows just as fast)
	d = CG_GoreDrip( tr->endpos, tr->plane.normal, 40 + random() * 50 );
	le->color[0] = 0;
	if ( d ) {
		d->startTime = cg.time;
		if ( !( le->leFlags & LEF_PINNED ) ) {
			d->width = le->radius ? 2.5f : 5;
			le->color[0] = d->length;
			le->lifeRate = cg.time;
			VectorCopy( d->down, le->angles.trBase );
		}
	}
	CG_FragmentBounceSound( le, tr );
	VectorMA( tr->endpos, 2, tr->plane.normal, le->pos.trBase );
	VectorCopy( le->pos.trBase, le->refEntity.origin );
	VectorClear( le->pos.trDelta );
	le->pos.trType = TR_STATIONARY;
	le->fadeInTime = cg.time + 1200 + rand() % 3500;		// when it lets go
	if ( le->leFlags & LEF_PINNED ) {
		le->fadeInTime = le->endTime + 1;	// never
	}
	return qtrue;
}

// qtrue while a gib is stuck to a wall
qboolean CG_GoreGibStuck( localEntity_t *le ) {
	if ( !le->fadeInTime ) {
		return qfalse;
	}
	if ( cg.time < le->fadeInTime ) {
		if ( le->color[0] > 0 ) {
			VectorMA( le->pos.trBase, CG_DripLength( le->color[0], cg.time - (int)le->lifeRate ),
				le->angles.trBase, le->refEntity.origin );
		}
		return qtrue;
	}
	le->fadeInTime = 0;
	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time;
	VectorCopy( le->refEntity.origin, le->pos.trBase );
	VectorClear( le->pos.trDelta );
	if ( !le->goreKind ) {
		le->leFlags &= ~LEF_TUMBLE;
	}
	return qfalse;
}

/*
======================================================================

BONES AND ORGANS

======================================================================
*/

static localEntity_t *CG_GoreBit( const vec3_t org, const vec3_t vel, int kind, qboolean burnt ) {
	localEntity_t	*le;

	le = CG_GoreGib( org, vel, 0, burnt );
	le->goreKind = kind;
	le->refEntity.hModel = kindModel[kind];
	le->refEntity.customShader = burnt ? burntBoneShader : 0;
	if ( !burnt && kind <= GK_SKULLSPINE ) {
		le->refEntity.customShader = species[speciesNow].bone;
	} else if ( !burnt && ( kind == GK_HEART || kind == GK_MEATBALL ) ) {
		le->refEntity.customShader = species[speciesNow].flesh;
	}
	le->endTime = cg.time + BONE_TIME + rand() % 6000;
	if ( kind >= GK_SHARD1 ) {
		le->leMarkType = LEMT_NONE;
		le->leBounceSoundType = LEBS_NONE;
	} else if ( kind == GK_MEATBALL ) {
		le->bounceFactor = 0.25f;
	}
	return le;
}

// a few of the same, in all directions
static void CG_GoreLoose( const vec3_t org, const vec3_t push, int kind, int count, float speed ) {
	vec3_t	v;

	if ( ( kind > GK_SKULLSPINE && CG_GoreIs( SPF_NOFLESH ) ) || ( kind <= GK_SKULLSPINE && CG_GoreIs( SPF_NOSKELETON ) ) ) {
		return;		// they don't have those
	}
	while ( count-- > 0 ) {
		VectorSet( v, push[0] + crandom() * speed, push[1] + crandom() * speed, push[2] + 120 + random() * speed );
		GORE_TURNMORE( v, push, org );
		CG_GoreBit( org, v, kind, qfalse );
	}
}

// a bone from a to b. "length" is how long its model is
static void CG_SkelBone( skelPart_t *part, int kind, const vec3_t a, const vec3_t b, const vec3_t side, float length ) {
	vec3_t	d;

	part->kind = kind;
	VectorSubtract( b, a, d );
	VectorMA( a, 0.5f, d, part->origin );
	part->stretch = VectorNormalize( d ) / length;
	if ( part->stretch < 0.1f ) {
		VectorSet( d, 0, 0, -1 );
		part->stretch = 0.1f;
	}
	VectorCopy( d, part->axis[0] );
	VectorMA( side, -DotProduct( side, d ), d, part->axis[1] );
	if ( VectorNormalize( part->axis[1] ) < 0.05f ) {
		PerpendicularVector( part->axis[1], d );
	}
	CrossProduct( part->axis[0], part->axis[1], part->axis[2] );
}

#ifdef GORE_GRAVITY
static void CG_GoreTurnParts( skelPart_t *parts, int down ) {
	int		i;

	for ( i = 0 ; i < SKEL_PARTS ; i++, parts++ ) {
		BG_ToWorld( down, parts->origin, parts->origin );
		BG_AxisToWorld( down, parts->axis );
	}
}
#endif

static void CG_SkelAbove( vec3_t p, float z ) {
	if ( p[2] < z ) {
		p[2] = z;
	}
}

/*
=================
CG_BuildSkeleton

All 17 parts of a skeleton with its pelvis at hips. "axis" is which way its
body faces (forward, left, up): lying on its back, up is along the floor.
Nothing goes below the floor. arms: 0 = hanging, 1 = spread out.
=================
*/
static void CG_BuildSkeleton( skelPart_t *parts, const vec3_t hips, vec3_t axis[3], const vec3_t headOrg,
							 vec3_t headAxis[3], float floorZ, float arms, float jaw ) {
	vec3_t		pelvis, chest, a, b, c, d;
	int			i;
	float		s, f;
	skelPart_t	*p;

	VectorCopy( hips, pelvis );
	CG_SkelAbove( pelvis, floorZ + 3.5f );
	VectorMA( pelvis, 13.5f, axis[2], chest );
	CG_SkelAbove( chest, floorZ + 4.5f );

	p = parts;
	p->kind = GK_PELVIS;
	p->stretch = 1;
	VectorCopy( pelvis, p->origin );
	AxisCopy( axis, p->axis );
	p++;
	p->kind = GK_RIBCAGE;
	p->stretch = 1;
	VectorCopy( chest, p->origin );
	AxisCopy( axis, p->axis );
	p++;
	p->kind = GK_SPINE;		// between those two
	p->stretch = 0.6f;
	VectorMA( pelvis, 5, axis[2], p->origin );
	VectorMA( p->origin, -2.6f, axis[0], p->origin );
	CG_SkelAbove( p->origin, floorZ + 1.5f );
	AxisCopy( axis, p->axis );
	p++;
	p->kind = GK_SKULL;
	p->stretch = 1;
	VectorCopy( headOrg, p->origin );
	CG_SkelAbove( p->origin, floorZ + 4.2f );
	AxisCopy( headAxis, p->axis );
	p++;
	p->kind = GK_JAW;		// opens by jaw degrees
	p->stretch = 1;
	s = sin( DEG2RAD( jaw ) );
	f = cos( DEG2RAD( jaw ) );
	VectorMA( p[-1].origin, 0.6f - 1.5f * s, headAxis[0], p->origin );
	VectorMA( p->origin, -5.4f - 2.6f * s, headAxis[2], p->origin );
	VectorScale( headAxis[0], f, p->axis[0] );
	VectorMA( p->axis[0], -s, headAxis[2], p->axis[0] );
	VectorCopy( headAxis[1], p->axis[1] );
	VectorScale( headAxis[2], f, p->axis[2] );
	VectorMA( p->axis[2], s, headAxis[0], p->axis[2] );
	p++;

	for ( i = 0 ; i < 2 ; i++ ) {
		s = i ? -1 : 1;
		// leg: hip, knee, ankle, toes
		VectorMA( pelvis, 3.7f * s, axis[1], a );
		VectorMA( a, -1.5f, axis[2], a );
		CG_SkelAbove( a, floorZ + 1.5f );
		VectorMA( a, -12, axis[2], b );
		VectorMA( b, ( 0.8f + 3 * arms ) * s, axis[1], b );
		VectorMA( b, 0.8f, axis[0], b );
		CG_SkelAbove( b, floorZ + 1.4f );
		VectorMA( b, -12, axis[2], c );
		VectorMA( c, 2 * arms * s, axis[1], c );
		VectorMA( c, -0.8f, axis[0], c );
		CG_SkelAbove( c, floorZ + 1.4f );
		CG_SkelBone( p++, GK_LONGBONE, a, b, axis[1], 11.5f );
		CG_SkelBone( p++, GK_LONGBONE, b, c, axis[1], 11.5f );
		VectorMA( c, 5, axis[0], d );
		VectorMA( d, 2 * s, axis[1], d );
		CG_SkelAbove( d, floorZ + 1.1f );
		CG_SkelBone( p, GK_FOOT, c, d, axis[1], 5 );
		p->stretch = 1;
		p++;

		// arm: shoulder, elbow, wrist, fingers
		VectorMA( chest, 6.8f * s, axis[1], a );
		VectorMA( a, 5.8f, axis[2], a );
		CG_SkelAbove( a, floorZ + 1.5f );
		VectorMA( a, -10 * ( 1 - 0.7f * arms ), axis[2], b );
		VectorMA( b, ( 1.5f + 8 * arms ) * s, axis[1], b );
		CG_SkelAbove( b, floorZ + 1.2f );
		VectorMA( b, -9 * ( 1 - 1.2f * arms ), axis[2], c );
		VectorMA( c, ( 0.5f + 7 * arms ) * s, axis[1], c );
		VectorMA( c, 4 * ( 1 - arms ), axis[0], c );
		CG_SkelAbove( c, floorZ + 1.2f );
		CG_SkelBone( p++, GK_LONGBONE, a, b, axis[0], 12.5f );
		CG_SkelBone( p++, GK_FOREARM, b, c, axis[0], 11 );
		VectorSubtract( c, b, d );
		VectorNormalize( d );
		VectorMA( c, 5, d, d );
		CG_SkelAbove( d, floorZ + 1.5f );
		CG_SkelBone( p, GK_HAND, c, d, axis[0], 5 );
		p->stretch = 1;
		p++;
	}
}

static void CG_DrawSkeleton( skelPart_t *parts, const vec3_t light, qhandle_t shader, int renderfx ) {
	int			i, long_axis;
	refEntity_t	re;

	for ( i = 0 ; i < SKEL_PARTS ; i++, parts++ ) {
		memset( &re, 0, sizeof( re ) );
		re.hModel = kindModel[parts->kind];
		re.customShader = shader ? shader : species[speciesNow].bone;
		re.renderfx = renderfx | RF_LIGHTING_ORIGIN;
		VectorCopy( light, re.lightingOrigin );
		VectorCopy( parts->origin, re.origin );
		VectorCopy( parts->origin, re.oldorigin );
		AxisCopy( parts->axis, re.axis );
		if ( parts->stretch != 1 ) {
			long_axis = ( parts->kind == GK_SPINE ) ? 2 : 0;
			VectorScale( re.axis[long_axis], parts->stretch, re.axis[long_axis] );
			re.nonNormalizedAxes = qtrue;
		}
		trap_R_AddRefEntityToScene( &re );
	}
}

// keep turning from how it was
static void CG_GoreSpin( localEntity_t *le, vec3_t axis[3], float speed ) {
	int		j;
	vec3_t	angles, f, r, u;

	vectoangles( axis[0], angles );
	angles[2] = 0;
	AngleVectors( angles, f, r, u );
	angles[2] = atan2( DotProduct( axis[1], u ), -DotProduct( axis[1], r ) ) * 180 / M_PI;
	VectorCopy( angles, le->angles.trBase );
	for ( j = 0 ; j < 3 ; j++ ) {
		le->angles.trDelta[j] = crandom() * speed;
	}
	AxisCopy( axis, le->refEntity.axis );
}

static void CG_GoreAway( const vec3_t org, const vec3_t middle, const vec3_t push, float speed, float up, vec3_t v ) {
	VectorSubtract( org, middle, v );
	VectorNormalize( v );
	VectorScale( v, speed * ( 0.5f + random() ), v );
	v[0] += push[0] + crandom() * speed * 0.4f;
	v[1] += push[1] + crandom() * speed * 0.4f;
	v[2] = push[2] + v[2] * 0.4f + up * ( 0.4f + random() );
	GORE_AWAY( v, push, middle, up );
}

// it comes apart: every bone flies (or just falls) on its own, but not those in `without`
static void CG_BreakSkeleton( skelPart_t *parts, const vec3_t middle, const vec3_t push, float speed, float up,
							 qboolean burnt, int without ) {
	int				i;
	vec3_t			v;
	localEntity_t	*le;

	for ( i = 0 ; i < SKEL_PARTS ; i++, parts++ ) {
		if ( without & ( 1 << i ) ) {
			continue;
		}
		CG_GoreAway( parts->origin, middle, push, speed, up, v );
		le = CG_GoreBit( parts->origin, v, parts->kind, burnt );
		CG_GoreSpin( le, parts->axis, 60 + speed * 1.5f );
	}
}

// a piece of their own body, from where it was
static void CG_GoreBodyPart( centity_t *cent, goreBody_t *body, int part, const vec3_t push, float speed, float up, qboolean burnt ) {
	clientInfo_t	*ci;
	orientation_t	home, rest;
	vec3_t			angles, axis[3], own[3], org, v;
	localEntity_t	*le;
	trace_t			tr;
	int				k;

	ci = &cgs.clientinfo[cent->currentState.clientNum];
	trap_R_LerpTag( &home, body->part[part], 0, 0, 0, "tag_home" );
	trap_R_LerpTag( &rest, body->part[part], 0, 0, 0, "tag_rest" );
	VectorSet( angles, 0, cent->lerpAngles[YAW], 0 );
	AnglesToAxis( angles, axis );
	GORE_STAND( axis, cent->lerpOrigin );
	VectorCopy( cent->lerpOrigin, org );
	for ( k = 0 ; k < 3 ; k++ ) {
		VectorMA( org, home.origin[k], axis[k], org );
	}
	CG_Trace( &tr, cent->lerpOrigin, NULL, NULL, org, -1, CONTENTS_SOLID );
	VectorCopy( tr.endpos, org );		// not through a wall
	MatrixMultiply( home.axis, axis, own );
	CG_GoreAway( org, cent->lerpOrigin, push, speed, up, v );

	le = CG_GoreGib( org, v, 0, burnt );
	le->goreKind = GK_BODY;
	le->goreRest = rest.origin[2];
	le->goreCut = species[speciesNow].blood == BLOOD_DUST ? 0 : body->cut[part];
	le->refEntity.hModel = body->part[part];
	if ( !burnt ) {
		le->refEntity.customShader = 0;
		le->refEntity.customSkin = ( part == 0 || part == 4 || part == 5 || part == 8 || part == 9 ) ? ci->torsoSkin : ci->legsSkin;
	}
	le->endTime = cg.time + BONE_TIME + rand() % 6000;
	le->bounceFactor = 0.35f;
	CG_GoreSpin( le, own, 90 + speed );
}

// a skeleton standing where this player is. z = the floor
static void CG_StandingSkeleton( skelPart_t *parts, const vec3_t floor, float yaw, float lookDown, float lookYaw,
								float sway, float arms, float jaw ) {
	vec3_t	angles, axis[3], headAxis[3], hips, head;

	VectorSet( angles, 4 + sway, yaw, sway * 0.7f );
	AnglesToAxis( angles, axis );
	VectorSet( angles, lookDown, yaw + lookYaw, sway );
	AnglesToAxis( angles, headAxis );
	VectorCopy( floor, hips );
#ifndef GORE_GRAVITY
	hips[2] += 27;
#endif
#ifdef GORE_GRAVITY
	{	// (built where up is +Z, and then turned)
		int		down = CG_GoreDown( floor );
		vec3_t	f;

		BG_ToLocal( down, floor, f );
		BG_ToLocal( down, floor, hips );
		hips[2] += 27;
		VectorMA( hips, 27.5f, axis[2], head );
		CG_BuildSkeleton( parts, hips, axis, head, headAxis, f[2], arms, jaw );
		CG_GoreTurnParts( parts, down );
	}
#else
	VectorMA( hips, 27.5f, axis[2], head );
	CG_BuildSkeleton( parts, hips, axis, head, headAxis, floor[2], arms, jaw );
#endif
}

// Somebody was just blown up: pieces of their body, and the bones of the pieces
// that aren't there any more. (Never both, so nobody has three arms.)
static void CG_GoreBones( centity_t *cent, const vec3_t push, float speed, float up, qboolean burnt, qboolean head ) {
	static skelPart_t	parts[SKEL_PARTS];
	vec3_t				floor, dir;
	goreBody_t			*body;
	int					i, without;
	qboolean			whole;

	whole = CG_GoreIs( SPF_NOSKELETON );
	without = head ? 0 : HEAD_BONES;
	body = CG_GoreClientBody( cent->currentState.clientNum );
	if ( body ) {
		for ( i = 0 ; i < BODY_PARTS ; i++ ) {
			if ( body->part[i] && ( whole || random() < ( i == 0 ? 0.35f : i == 1 ? 0.5f : 0.75f ) ) ) {
				CG_GoreBodyPart( cent, body, i, push, speed, up, burnt );
				without |= bodyPartBones[i];
			}
		}
	}
	if ( head && !burnt && ( whole || ( body && random() < 0.7f ) ) ) {
		VectorCopy( push, dir );
		VectorNormalize( dir );
		CG_GoreHead( cent->lerpOrigin, dir, cent->currentState.clientNum );
		without |= HEAD_BONES;
	}
	if ( whole ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, floor );
	GORE_SINK( floor, 23 );
	CG_StandingSkeleton( parts, floor, cent->lerpAngles[YAW], 0, 0, 0, 0.4f, 20 );
	CG_BreakSkeleton( parts, cent->lerpOrigin, push, speed, up, burnt, without );
}

// all the flesh is gone, but the skeleton is still standing there. qfalse = there's no floor
static qboolean CG_GoreStand( centity_t *cent ) {
	trace_t			tr;
	vec3_t			end;
	goreStander_t	*st;

	VectorCopy( cent->lerpOrigin, end );
	GORE_SINK( end, 60 );
	CG_Trace( &tr, cent->lerpOrigin, NULL, NULL, end, -1, CONTENTS_SOLID );
	if ( tr.startsolid || tr.fraction == 1 || GORE_UPNESS( tr.plane.normal, cent->lerpOrigin ) < 0.7f ) {
		return qfalse;
	}
	st = &standers[nextStander];
	nextStander = ( nextStander + 1 ) % MAX_STANDERS;
	VectorCopy( tr.endpos, st->org );
	st->yaw = cent->lerpAngles[YAW];
	st->startTime = cg.time;
	st->looked = qfalse;
	st->species = speciesNow;
	return qtrue;
}

static void CG_RunStanders( void ) {
	static skelPart_t	parts[SKEL_PARTS];
	int					i, age;
	goreStander_t		*st;
	float				look, sway, jaw, turn;
	vec3_t				light, zero, vel, angles;

	for ( i = 0, st = standers ; i < MAX_STANDERS ; i++, st++ ) {
		if ( !st->startTime ) {
			continue;
		}
		CG_GoreSpecies( st->species );
		age = cg.time - st->startTime;
		// looks down at itself, then up at you, and then its jaw drops
		VectorSubtract( cg.refdef.vieworg, st->org, angles );
		GORE_UNTURN( angles, st->org );
		vectoangles( angles, angles );
		turn = AngleNormalize180( angles[YAW] - st->yaw );
		if ( turn > 70 ) {
			turn = 70;
		} else if ( turn < -70 ) {
			turn = -70;
		}
		if ( age < 900 ) {
			look = 50 * sin( age * M_PI / 900 );
			turn = 0;
		} else {
			look = 0;
			if ( age < 1100 ) {
				turn *= ( age - 900 ) / 200.0f;
			}
		}
		jaw = ( age > 1200 ) ? ( age - 1200 ) * 0.3f : 4;
		if ( jaw > 32 ) {
			jaw = 32;
		}
		sway = sin( age * 0.007f ) * ( 1 + age * 0.003f );
		CG_StandingSkeleton( parts, st->org, st->yaw, look, turn, sway, 0.12f, jaw );
		VectorCopy( st->org, light );
		GORE_LIFT( light, 28 );
		if ( age >= STAND_TIME ) {
			VectorClear( zero );
			CG_BreakSkeleton( parts, light, zero, 28, 20, qfalse, 0 );
			CG_GorePool( light, POOL_RADIUS * 0.6f, 1500 );
			st->startTime = 0;
			continue;
		}
		CG_DrawSkeleton( parts, light, 0, 0 );
		if ( cg.frametime > 0 && cg.time / 40 != ( cg.time - cg.frametime ) / 40 ) {
			VectorSet( vel, crandom() * 20, crandom() * 20, 0 );
			CG_GoreDrop( parts[rand() % SKEL_PARTS].origin, vel, 0.6f + random() * 0.7f, 0 );
		}
	}
}

/*
=================
CG_GoreCorpseBones

The skeleton inside a corpse, wherever its death animation has got to. settle:
0 = where it was in the body, 1 = the body is gone and it lies on the floor
=================
*/
static void CG_GoreCorpseBones( centity_t *cent, const refEntity_t *legs, const refEntity_t *torso, const refEntity_t *head,
							   qhandle_t shader, float settle ) {
	static skelPart_t	parts[SKEL_PARTS];
	refEntity_t			t, h;
	clientInfo_t		*ci;
	vec3_t				axis[3], skull, light;
	float				floorZ;
#ifdef GORE_GRAVITY
	int					down, i;
#endif

	ci = &cgs.clientinfo[cent->currentState.clientNum];
	t = *torso;
	h = *head;
	t.hModel = ci->torsoModel;
	CG_PositionRotatedEntityOnTag( &t, legs, ci->legsModel, "tag_torso" );
	CG_PositionRotatedEntityOnTag( &h, &t, ci->torsoModel, "tag_head" );

#ifdef GORE_GRAVITY
	if ( settle > 1 ) {
		settle = 1;
	}
	down = cent->currentState.time2 % GRAV_NUM;
	BG_ToLocal( down, cent->lerpOrigin, light );
	floorZ = light[2] - 24;
	// (built where up is +Z, and then turned)
	BG_ToLocal( down, t.origin, t.origin );
	BG_ToLocal( down, h.origin, h.origin );
	for ( i = 0 ; i < 3 ; i++ ) {
		BG_ToLocal( down, t.axis[i], t.axis[i] );
		BG_ToLocal( down, h.axis[i], h.axis[i] );
	}
	t.origin[2] -= ( t.origin[2] - floorZ - 3 ) * settle;
	h.origin[2] -= ( h.origin[2] - floorZ - 3 ) * settle;
#else
	floorZ = cent->lerpOrigin[2] - 24;
	if ( settle > 1 ) {
		settle = 1;
	}
	t.origin[2] -= ( t.origin[2] - floorZ - 3 ) * settle;
	h.origin[2] -= ( h.origin[2] - floorZ - 3 ) * settle;
#endif

	// up = from the waist to the neck
	VectorSubtract( h.origin, t.origin, axis[2] );
	if ( VectorNormalize( axis[2] ) < 1 ) {
		VectorCopy( t.axis[2], axis[2] );
	}
	VectorMA( t.axis[0], -DotProduct( t.axis[0], axis[2] ), axis[2], axis[0] );
	if ( VectorNormalize( axis[0] ) < 0.05f ) {
		PerpendicularVector( axis[0], axis[2] );
	}
	CrossProduct( axis[2], axis[0], axis[1] );
	VectorMA( h.origin, 4, h.axis[2], skull );
	VectorMA( t.origin, 27, axis[2], light );
	if ( Distance( skull, light ) > 9 ) {
		VectorCopy( light, skull );		// a very short or very tall player model
	}
	CG_BuildSkeleton( parts, t.origin, axis, skull, h.axis, floorZ, 0.6f, 24 );
#ifdef GORE_GRAVITY
	CG_GoreTurnParts( parts, down );
#endif
	VectorCopy( cent->lerpOrigin, light );
	CG_DrawSkeleton( parts, light, shader, legs->renderfx & RF_THIRD_PERSON );
}

// hearts keep beating for a while, and eyes watch you
static void CG_GoreIdle( void ) {
	localEntity_t	*le;
	int				age, beat, i;
	float			f;
	vec3_t			dir;

	for ( le = cg_activeLocalEntities.next ; le != &cg_activeLocalEntities ; le = le->next ) {
		if ( le->leType != LE_FRAGMENT || !( le->leFlags & LEF_GORE ) ) {
			continue;
		}
		if ( le->goreKind == GK_EYEBALL && le->pos.trType == TR_STATIONARY ) {
			VectorSubtract( cg.refdef.vieworg, le->refEntity.origin, dir );
			vectoangles( dir, dir );
			dir[2] = 0;
			AnglesToAxis( dir, le->refEntity.axis );
		} else if ( le->goreKind == GK_HEART ) {
			age = cg.time - le->startTime;
			beat = 480 + age / 14;		// slower and slower
			f = (float)( age % beat ) / beat;
			// squeezes twice, then rests
			f = ( f < 0.15f ) ? sin( f * M_PI / 0.15f ) : ( f > 0.22f && f < 0.4f ) ? 0.6f * sin( ( f - 0.22f ) * M_PI / 0.18f ) : 0;
			le->radius = 1.35f + 0.3f * f * ( 1 - (float)age / ( BONE_TIME + 6000 ) );
			for ( i = 0 ; i < 3 ; i++ ) {
				VectorNormalize( le->refEntity.axis[i] );
			}
			CG_GoreGibScale( le );
			CG_GoreSpecies( le->goreSpecies );
			if ( f > 0.9f && age < 12000 && cg.frametime > 0 && !( rand() % 3 ) ) {
				VectorSet( dir, crandom() * 50, crandom() * 50, 90 + random() * 80 );
				GORE_TURN( dir, le->refEntity.origin );
				CG_GoreDrop( le->refEntity.origin, dir, 0.6f + random() * 0.6f, 0 );
			}
		}
	}
}

/*
=================
Intestines: a string of points that fall, bump into things and keep their distance
=================
*/
static void CG_GoreRope( const vec3_t org, float speed ) {
	goreRope_t	*r;
	int			i;
	vec3_t		dir, side;
	float		f;

	if ( bloodNow == BLOOD_DUST ) {
		return;
	}
	r = &ropes[nextRope];
	nextRope = ( nextRope + 1 ) % MAX_ROPES;
	// machines have cables in there too
	r->blood = ( CG_GoreIs( SPF_MACHINE ) && ( CG_GoreIs( SPF_NOFLESH ) || ( rand() & 1 ) ) ) ? BLOOD_OIL : bloodNow;
	r->startTime = cg.time;
	r->endTime = cg.time + ROPE_TIME;
	r->still = qfalse;
	VectorSet( dir, crandom(), crandom(), 0 );
	VectorNormalize( dir );
	VectorSet( side, -dir[1], dir[0], 0 );
	GORE_TURN( side, org );
	GORE_TURN( dir, org );
	for ( i = 0 ; i < ROPE_POINTS ; i++ ) {
		// coiled up at first; the front end is thrown the hardest
		f = (float)i / ( ROPE_POINTS - 1 );
		VectorMA( org, 3 * cos( i * 1.3f ), dir, r->p[i] );
		VectorMA( r->p[i], 3 * sin( i * 1.3f ), side, r->p[i] );
		GORE_LIFTV( r->p[i], org, 3 * f );
		VectorScale( dir, speed * f, r->v[i] );
		VectorMA( r->v[i], crandom() * 70, side, r->v[i] );
		GORE_THROW( r->v[i], org, 90 + 190 * f );
	}
}

static void CG_MoveRope( goreRope_t *r, float dt ) {
	vec3_t	old[ROPE_POINTS], d;
	int		i, k;
	float	len, moved;
	trace_t	tr;

	for ( i = 0 ; i < ROPE_POINTS ; i++ ) {
		VectorCopy( r->p[i], old[i] );
		GORE_SINKV( r->v[i], r->p[i], DROP_GRAVITY * dt );
		VectorMA( r->p[i], dt, r->v[i], r->p[i] );
	}
	for ( k = 0 ; k < 6 ; k++ ) {
		for ( i = 0 ; i < ROPE_POINTS - 1 ; i++ ) {
			VectorSubtract( r->p[i + 1], r->p[i], d );
			len = VectorLength( d );
			if ( len < 0.01f || ( len > ROPE_STEP * 0.6f && len < ROPE_STEP ) ) {
				continue;		// may be a bit squashed, not stretched
			}
			len = 0.5f * ( len - ( len < ROPE_STEP ? ROPE_STEP * 0.6f : ROPE_STEP ) ) / len;
			VectorMA( r->p[i], len, d, r->p[i] );
			VectorMA( r->p[i + 1], -len, d, r->p[i + 1] );
		}
	}
	moved = 0;
	for ( i = 0 ; i < ROPE_POINTS ; i++ ) {
		CG_Trace( &tr, old[i], NULL, NULL, r->p[i], -1, CONTENTS_SOLID );
		if ( tr.startsolid ) {
			VectorCopy( old[i], r->p[i] );
		} else if ( tr.fraction < 1 ) {
			VectorMA( tr.endpos, 1.2f, tr.plane.normal, r->p[i] );
		}
		VectorSubtract( r->p[i], old[i], d );
		moved += VectorLength( d );
		VectorScale( d, ( tr.fraction < 1 ? 0.55f : 0.995f ) / dt, r->v[i] );
	}
	if ( cg.time - r->startTime > 6000 || ( cg.time - r->startTime > 1500 && moved < 12 * ROPE_POINTS * dt ) ) {
		r->still = qtrue;
	}
}

static void CG_RunRopes( float dt ) {
	int			i, j;
	goreRope_t	*r;
	polyVert_t	v[4];
	vec3_t		ambient, directed, dir, view, side, prevSide;
	float		shade, alpha;

	for ( i = 0, r = ropes ; i < MAX_ROPES ; i++, r++ ) {
		if ( !r->endTime ) {
			continue;
		}
		if ( cg.time >= r->endTime ) {
			r->endTime = 0;
			continue;
		}
		if ( dt > 0 && !r->still ) {
			CG_MoveRope( r, dt > 0.05f ? 0.05f : dt );
			if ( cg.time - r->startTime < 900 ) {
				VectorScale( r->v[ROPE_POINTS - 1], 0.4f, dir );
				speciesNow = SP_HUMAN;
				bloodNow = r->blood;
				CG_GoreDrop( r->p[rand() % ROPE_POINTS], dir, 0.5f + random() * 0.7f, 0 );
			}
		}
		VectorSubtract( r->p[ROPE_POINTS / 2], cg.refdef.vieworg, view );
		if ( DotProduct( view, cg.refdef.viewaxis[0] ) < -80 ) {
			continue;
		}
		trap_R_LightForPoint( r->p[ROPE_POINTS / 2], ambient, directed, dir );
		shade = ( ambient[0] + ambient[1] + ambient[2] + ( directed[0] + directed[1] + directed[2] ) * 0.6f ) / 3;
		if ( shade < 60 ) {
			shade = 60;
		} else if ( shade > 255 ) {
			shade = 255;
		}
		alpha = 1;
		if ( r->endTime - cg.time < DECAL_FADE ) {
			alpha = (float)( r->endTime - cg.time ) / DECAL_FADE;
		}
		for ( j = 0 ; j < ROPE_POINTS ; j++ ) {
			// a strip that always faces you
			VectorSubtract( r->p[j < ROPE_POINTS - 1 ? j + 1 : j], r->p[j ? j - 1 : j], dir );
			VectorSubtract( r->p[j], cg.refdef.vieworg, view );
			CrossProduct( dir, view, side );
			if ( VectorNormalize( side ) < 0.01f ) {
				VectorCopy( cg.refdef.viewaxis[1], side );
			}
			if ( j ) {
				VectorMA( r->p[j - 1], -1.7f, prevSide, v[0].xyz );
				VectorMA( r->p[j - 1], 1.7f, prevSide, v[1].xyz );
				VectorMA( r->p[j], 1.7f, side, v[2].xyz );
				VectorMA( r->p[j], -1.7f, side, v[3].xyz );
				v[0].st[0] = v[1].st[0] = ( j - 1 ) * 0.5f;
				v[2].st[0] = v[3].st[0] = j * 0.5f;
				v[0].st[1] = v[3].st[1] = 0.03f;
				v[1].st[1] = v[2].st[1] = 0.97f;
				v[0].modulate[0] = v[0].modulate[1] = v[0].modulate[2] = shade;
				v[0].modulate[3] = 255 * alpha;
				if ( r->blood != BLOOD_RED ) {
					CG_BloodModulate( &v[0], r->blood, shade * ( r->blood == BLOOD_OIL ? 2.5f : 1.1f ), 255 * alpha );
				}
				memcpy( v[1].modulate, v[0].modulate, 4 );
				memcpy( v[2].modulate, v[0].modulate, 4 );
				memcpy( v[3].modulate, v[0].modulate, 4 );
				trap_R_AddPolyToScene( r->blood == BLOOD_RED ? gutShader : gutGreyShader, 4, v );
			}
			VectorCopy( side, prevSide );
		}
	}
}

/*
=================
Freeze gun: whoever dies while it's still in their bones breaks like glass
=================
*/
static void CG_GoreNoteFrozen( const entityState_t *es ) {
	if ( es->eType == ET_PLAYER && es->number < MAX_CLIENTS && ( es->powerups & ( 1 << PW_FROZEN ) ) ) {
		lastFrozen[es->number] = cg.time;
	}
}

static qboolean CG_GoreFrozen( int clientNum ) {
	return clientNum >= 0 && clientNum < MAX_CLIENTS && cg_gibs.integer && lastFrozen[clientNum]
		&& cg.time >= lastFrozen[clientNum] && cg.time - lastFrozen[clientNum] < SHATTER_TIME;
}

static void CG_GoreShatter( centity_t *cent, const vec3_t dir ) {
	int				i;
	vec3_t			push, org, v;
	localEntity_t	*le;

	lastFrozen[cent->currentState.number < MAX_CLIENTS ? cent->currentState.number : 0] = 0;
	VectorScale( dir, 130, push );
	for ( i = 0 ; i < 22 * GORE_AMOUNT ; i++ ) {
		VectorSet( org, cent->lerpOrigin[0] + crandom() * 11, cent->lerpOrigin[1] + crandom() * 11,
			cent->lerpOrigin[2] - 20 + random() * 50 );
		VectorSet( v, push[0] + crandom() * 230, push[1] + crandom() * 230, 40 + random() * 260 );
		GORE_TURNMORE( v, push, org );
		le = CG_GoreBit( org, v, ( i & 1 ) ? GK_SHARD1 : GK_SHARD2, qfalse );
		le->radius = 0.4f + random() * 0.9f;
		le->bounceFactor = 0.6f;
	}
	CG_GoreBones( cent, push, 150, 130, qfalse, qtrue );
	CG_GoreLoose( cent->lerpOrigin, push, GK_HEART, 1, 90 );
	CG_GoreLoose( cent->lerpOrigin, push, GK_EYEBALL, 2, 120 );
	// frost
	for ( i = 0 ; i < 8 ; i++ ) {
		VectorSet( org, cent->lerpOrigin[0] + crandom() * 18, cent->lerpOrigin[1] + crandom() * 18, cent->lerpOrigin[2] + crandom() * 22 );
		VectorSet( v, crandom() * 40, crandom() * 40, random() * 25 );
		GORE_TURN( v, org );
		CG_SmokePuff( org, v, 24, 0.75f, 0.9f, 1, 0.4f, 1300, cg.time, 0, 0, cgs.media.smokePuffShader );
	}
}

/*
=================
CG_GoreKick

Heads and other pieces on the floor get kicked around by whoever runs into them
=================
*/
static void CG_GoreKick( void ) {
	int				i, n, num;
	centity_t		*cent;
	localEntity_t	*le;
	vec3_t			org[MAX_CLIENTS], vel[MAX_CLIENTS], angles;

	n = 0;
	for ( i = -1 ; i < cg.snap->numEntities && n < MAX_CLIENTS ; i++ ) {
		if ( i < 0 ) {
			if ( cg.predictedPlayerState.pm_type != PM_NORMAL ) {
				continue;
			}
			VectorCopy( cg.predictedPlayerState.origin, org[n] );
			VectorCopy( cg.predictedPlayerState.velocity, vel[n] );
		} else {
			num = cg.snap->entities[i].number;
			cent = &cg_entities[num];
			if ( cent->currentState.eType != ET_PLAYER || num == cg.snap->ps.clientNum
				|| ( cent->currentState.eFlags & EF_DEAD ) ) {
				continue;
			}
			VectorCopy( cent->lerpOrigin, org[n] );
			VectorCopy( cent->currentState.pos.trDelta, vel[n] );
		}
		GORE_THROW( vel[n], org[n], 0 );
		GORE_SINK( org[n], 20 );		// feet
		if ( VectorLength( vel[n] ) > 120 ) {
			n++;
		}
	}
	for ( le = cg_activeLocalEntities.next ; le != &cg_activeLocalEntities ; le = le->next ) {
		if ( le->leType != LE_FRAGMENT || !( le->leFlags & LEF_GORE )
			|| le->fadeInTime ) {
			continue;
		}
		if ( le->pos.trType == TR_STATIONARY && ( le->leFlags & LEF_HEAD ) && ( le->leFlags & LEF_TUMBLE ) ) {
			// came to rest: stand it up, looking at somebody
			le->leFlags &= ~LEF_TUMBLE;
			VectorSet( angles, 0, random() * 360, 0 );
			AnglesToAxis( angles, le->refEntity.axis );
			GORE_STAND( le->refEntity.axis, le->refEntity.origin );
			GORE_LIFT( le->refEntity.origin, 2 );
		} else if ( le->pos.trType == TR_STATIONARY && le->goreKind && ( le->leFlags & LEF_TUMBLE ) ) {
			le->leFlags &= ~LEF_TUMBLE;
			VectorSet( angles, kindInfo[le->goreKind].pitch, random() * 360, 0 );
			if ( le->goreKind == GK_BODY ) {
				angles[YAW] = le->angles.trBase[YAW];
				GORE_LIFT( le->refEntity.origin, le->goreRest );
			}
			AnglesToAxis( angles, le->refEntity.axis );
			GORE_STAND( le->refEntity.axis, le->refEntity.origin );
			CG_GoreGibScale( le );
			GORE_LIFT( le->refEntity.origin, kindInfo[le->goreKind].height * ( le->radius ? le->radius : 1 ) );
		}
		if ( le->pos.trType != TR_STATIONARY && cg.time - le->angles.trTime < 600 ) {
			continue;		// just came off somebody, or just got kicked
		}
		for ( i = 0 ; i < n ; i++ ) {
			if ( fabs( le->refEntity.origin[2] - org[i][2] ) > 24
				|| Distance( le->refEntity.origin, org[i] ) > KICK_DIST ) {
				continue;
			}
			if ( le->goreKind == GK_EYEBALL && le->endTime > cg.time ) {
				// squish
				CG_GoreSpecies( le->goreSpecies );
				CG_GoreSpray( le->refEntity.origin, NULL, 0, 80, 260, 5 );
				CG_GoreDecal2Floor( le->refEntity.origin, 13, 0 );
				trap_S_StartSound( le->refEntity.origin, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.gibBounce1Sound );
				le->refEntity.hModel = 0;
				le->leType = LE_MARK;		// (does nothing until its time is up)
				le->endTime = cg.time;
				break;
			}
			GORE_LIFT( le->refEntity.origin, 2 );
			VectorCopy( le->refEntity.origin, le->pos.trBase );
			VectorScale( vel[i], 1.1f + random() * 0.5f, le->pos.trDelta );
			le->pos.trDelta[0] += crandom() * 60;
			le->pos.trDelta[1] += crandom() * 60;
			GORE_THROW( le->pos.trDelta, le->refEntity.origin, 130 + random() * 110 );
			le->pos.trType = TR_GRAVITY;
			le->pos.trTime = cg.time;
			le->leFlags |= LEF_TUMBLE;
			le->angles.trTime = cg.time;
			if ( le->goreKind >= GK_SHARD1 ) {
				break;
			}
			CG_GoreSpecies( le->goreSpecies );
			if ( bloodNow == BLOOD_DUST ) {
				break;
			}
			le->leBounceSoundType = LEBS_BLOOD;
			if ( !( le->leFlags & LEF_BURNT ) ) {
				CG_GoreSpray( le->refEntity.origin, NULL, 0, 40, 160, 2 );
			}
			break;
		}
	}
}

/*
=================
CG_GoreBlackHoles

Black hole BFG balls in flight pull gibs and blood along too, like they pull
players (G_BlackHolePull)
=================
*/
static float CG_HolePull( const vec3_t hole, const vec3_t org, vec3_t dir ) {
	float	dist, pull;

	VectorSubtract( hole, org, dir );
	dist = VectorNormalize( dir );
	if ( dist > BLACKHOLE_RANGE * 0.6f ) {
		return 0;
	}
	if ( dist < BLACKHOLE_MIN_DIST ) {
		dist = BLACKHOLE_MIN_DIST;
	}
	pull = BLACKHOLE_STRENGTH * 2 / ( dist * dist );	// lighter than a whole player
	return pull > BLACKHOLE_MAX_PULL ? BLACKHOLE_MAX_PULL : pull;
}

static void CG_GoreBlackHoles( float dt ) {
	int				i, j;
	entityState_t	*es;
	localEntity_t	*le;
	vec3_t			hole, dir, vel;
	float			pull;

	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		es = &cg.snap->entities[i];
		// a normal BFG ball (mm_blackhole 0) is faster and doesn't pull
		if ( es->eType != ET_MISSILE || es->weapon != WP_BFG
			|| VectorLength( es->pos.trDelta ) > BLACKHOLE_SPEED * 1.5f ) {
			continue;
		}
		VectorCopy( cg_entities[es->number].lerpOrigin, hole );
		for ( le = cg_activeLocalEntities.next ; le != &cg_activeLocalEntities ; le = le->next ) {
			if ( le->leType != LE_FRAGMENT || !( le->leFlags & LEF_GORE ) ) {
				continue;
			}
			pull = CG_HolePull( hole, le->refEntity.origin, dir );
			if ( pull < 400 ) {
				continue;		// too weak to lift it
			}
			if ( le->pos.trType == TR_STATIONARY ) {
				VectorClear( vel );
				GORE_LIFT( le->refEntity.origin, 1 );
			} else {
				BG_EvaluateTrajectoryDelta( &le->pos, cg.time, vel );
			}
			VectorMA( vel, pull * dt, dir, le->pos.trDelta );
			VectorCopy( le->refEntity.origin, le->pos.trBase );
			le->pos.trType = TR_GRAVITY;
			le->pos.trTime = cg.time;
			le->fadeInTime = 0;
		}
		for ( j = 0 ; j < MAX_DROPS ; j++ ) {
			if ( drops[j].endTime && cg.time >= drops[j].startTime ) {
				pull = CG_HolePull( hole, drops[j].org, dir );
				VectorMA( drops[j].vel, pull * dt, dir, drops[j].vel );
			}
		}
	}
}

/*
======================================================================

THE BLACK HOLE'S VICTIMS: the body is torn up, spirals into one point,
stretching as it goes, and what doesn't fit bursts back out

======================================================================
*/

static void CG_GoreImplode( const vec3_t org, int clientNum ) {
	goreImplosion_t	*im;
	int				i;

	im = &implosions[nextImplosion];
	nextImplosion = ( nextImplosion + 1 ) % MAX_IMPLOSIONS;
	VectorCopy( org, im->org );
	GORE_LIFT( im->org, 16 );
	im->clientNum = clientNum;
	im->startTime = cg.time;
	im->nextDrops = cg.time;
	for ( i = 0 ; i < IMPLODE_PIECES ; i++ ) {
		im->phase[i] = i * 2 * M_PI / IMPLODE_PIECES + crandom() * 0.3f;
		im->dist[i] = 35 + random() * 45;
		im->height[i] = crandom() * 35;
	}
}

static void CG_RunImplosions( void ) {
	int				i, k;
	goreImplosion_t	*im;
	refEntity_t		re;
	float			f, in, angle, s, c, stretch, squeeze;
	vec3_t			vel, zero;
	goreBody_t		*body;
	int				part;

	for ( k = 0, im = implosions ; k < MAX_IMPLOSIONS ; k++, im++ ) {
		if ( !im->startTime ) {
			continue;
		}
		CG_GoreSpecies( CG_GoreClientSpecies( im->clientNum ) );
		body = CG_GoreClientBody( im->clientNum );
		f = (float)( cg.time - im->startTime ) / IMPLODE_TIME;
		if ( f >= 1 ) {
			im->startTime = 0;
			VectorClear( zero );
			CG_GoreSpray( im->org, NULL, 0, 250, 750, 60 );
			// and a flat ring of it
			for ( i = 0 ; i < 60 * GORE_AMOUNT ; i++ ) {
				angle = i * 2 * M_PI / ( 60 * GORE_AMOUNT );
				VectorSet( vel, cos( angle ) * 800, sin( angle ) * 800, 90 );
				GORE_TURN( vel, im->org );
				CG_GoreDrop( im->org, vel, 1 + random() * 0.6f, 0 );
			}
			CG_GoreGibs( im->org, zero, 350, 300, 2, 0, body != NULL );
			// what's left of them, pressed into a ball
			VectorSet( vel, crandom() * 60, crandom() * 60, 120 );
			GORE_TURN( vel, im->org );
			CG_GoreBit( im->org, vel, GK_MEATBALL, qfalse );
			CG_GoreLoose( im->org, zero, GK_EYEBALL, 2, 220 );
			CG_GoreScreen( im->org, 350, 6 );
			trap_S_StartSound( im->org, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.gibSound );
			continue;
		}
		in = 1 - f * f;
		for ( i = 0 ; i < IMPLODE_PIECES ; i++ ) {
			// faster and faster towards the middle
			angle = im->phase[i] + 3 * f + 14 * f * f * f;
			c = cos( angle );
			s = sin( angle );
			memset( &re, 0, sizeof( re ) );
			re.hModel = CG_GibModel( i );
			re.customShader = species[speciesNow].flesh;
			part = i % BODY_PARTS;
			if ( body && body->part[part] ) {		// pieces of themselves
				re.hModel = body->part[part];
				re.customShader = 0;
				re.customSkin = ( part == 0 || part == 4 || part == 5 || part == 8 || part == 9 )
					? cgs.clientinfo[im->clientNum].torsoSkin : cgs.clientinfo[im->clientNum].legsSkin;
			}
			VectorSet( re.origin, im->org[0] + c * im->dist[i] * in,
				im->org[1] + s * im->dist[i] * in, im->org[2] + im->height[i] * in );
			VectorCopy( im->org, re.lightingOrigin );
			re.renderfx = RF_LIGHTING_ORIGIN;
			// long along its path, thin across it
			stretch = 1 + 3 * f * f;
			squeeze = 1 - 0.75f * f;
			VectorSet( re.axis[0], -s * stretch, c * stretch, 0 );
			VectorSet( re.axis[1], -c * squeeze, -s * squeeze, 0 );
			VectorSet( re.axis[2], 0, 0, squeeze );
			re.nonNormalizedAxes = qtrue;
			trap_R_AddRefEntityToScene( &re );

			if ( cg.time >= im->nextDrops ) {
				VectorSet( vel, -s * 180 - c * 260, c * 180 - s * 260, 120 );
				GORE_TURN( vel, im->org );
				CG_GoreDrop( re.origin, vel, 0.6f + random() * 0.8f, 0 );
			}
		}
		if ( cg.time >= im->nextDrops ) {
			im->nextDrops = cg.time + 50 / GORE_AMOUNT;
		}
		trap_R_AddLightToScene( im->org, 100 + 150 * f, 0.5f, 0.1f, 0.9f );
	}
}

/*
======================================================================

DEATHS

======================================================================
*/

typedef enum {
	GORE_BLEED,			// machine gun and anything else: a slowing heartbeat
	GORE_SHOT,			// shotgun: torn open
	GORE_RAIL,			// out the back, all over the wall
	GORE_SAW,			// gauntlet: cut artery
	GORE_BLAST,			// explosives
	GORE_CHAR,			// lightning gun
	GORE_MELT,			// plasma
	GORE_HOLE,			// black hole BFG
	GORE_SPLAT			// crushed, fell, telefragged
#ifdef GORE_LAVA
	, GORE_SLAG			// slagworks: molten metal
	, GORE_PRESS		// slagworks: below a press
#endif
} goreStyle_t;

static goreStyle_t CG_GoreStyle( int mod ) {
	switch ( mod ) {
	case MOD_SHOTGUN:
		return GORE_SHOT;
	case MOD_RAILGUN:
		return GORE_RAIL;
	case MOD_GAUNTLET:
		return GORE_SAW;
	case MOD_GRENADE:
	case MOD_GRENADE_SPLASH:
	case MOD_ROCKET:
	case MOD_ROCKET_SPLASH:
	case MOD_SPIDER:
		return GORE_BLAST;
	case MOD_LIGHTNING:
		return GORE_CHAR;
	case MOD_PLASMA:
	case MOD_PLASMA_SPLASH:
		return GORE_MELT;
	case MOD_BFG:
	case MOD_BFG_SPLASH:
		return GORE_HOLE;
#ifdef GORE_PIRATE		// broadside
	case MOD_SHARK:
	case MOD_BOARDER:
	case MOD_DOLL:
		return GORE_SAW;
	case MOD_BLUNDER:
	case MOD_MIRROR:
		return GORE_SHOT;
	case MOD_HARPOON:
		return GORE_RAIL;
	case MOD_KEG:
	case MOD_CANNON:
	case MOD_FLYING:
		return GORE_BLAST;
	case MOD_POWDER:
		return GORE_CHAR;
	case MOD_KRAKEN:
	case MOD_HUT:
		return GORE_SPLAT;
#endif
#ifdef GORE_CLOCK		// zerohour
	case MOD_SLICE:
	case MOD_COG:
		return GORE_SAW;
	case MOD_GEARS:
#endif
#ifdef GORE_LAVA
	case MOD_CRUSH:
		return GORE_PRESS;
#else
	case MOD_CRUSH:
#endif
	case MOD_FALLING:
	case MOD_TELEFRAG:
		return GORE_SPLAT;
#ifdef GORE_LAVA
	case MOD_LAVA:
	case MOD_MOLTEN:
		return GORE_SLAG;
#endif
	default:
		return GORE_BLEED;
	}
}

#ifdef GORE_LAVA
#define LAVA_SINK		4500		// ms until a body in the metal is gone

// drops of metal fly up
static void CG_GoreEmbers( const vec3_t org, float speed, int count ) {
	vec3_t	up;
	int		sp;

	sp = speciesNow;
	speciesNow = SP_HUMAN;		// (nothing mixed in)
	bloodNow = BLOOD_EMBER;
	VectorSet( up, 0, 0, 1 );
	CG_GoreSpray( org, up, 0.8f, speed * 0.3f, speed, count );
	CG_GoreSpecies( sp );
}

/*
Somebody floats in the metal: they burn down to the bones, those sink, and the last thing
you see is a hand. qtrue = nothing (else) to draw
*/
static void CG_GoreCorpseBones( centity_t *cent, const refEntity_t *legs, const refEntity_t *torso, const refEntity_t *head,
							   qhandle_t shader, float settle );
static qboolean CG_GoreSink( centity_t *cent, refEntity_t *legs, refEntity_t *torso, refEntity_t *head, float top, int age ) {
	float		f, z, old;
	refEntity_t	re;
	int			i;

	f = (float)age / LAVA_SINK;
	if ( f >= 1 ) {
		return qtrue;
	}
	// on top of it at first
	z = top - 7 - 40 * f * f + 1.5f * sin( cg.time * 0.004f );
	legs->origin[2] = z + 24;
	VectorCopy( legs->origin, legs->oldorigin );
	if ( cg_gibs.integer && !CG_GoreIs( SPF_NOSKELETON ) ) {
		if ( f > 0.3f ) {
			old = cent->lerpOrigin[2];
			cent->lerpOrigin[2] = z + 24;
			CG_GoreCorpseBones( cent, legs, torso, head, burntBoneShader, 0 );
			cent->lerpOrigin[2] = old;
		}
		if ( f > 0.5f ) {
			memset( &re, 0, sizeof( re ) );
			AnglesToAxis( cent->lerpAngles, re.axis );
			VectorCopy( re.axis[0], re.axis[2] );
			VectorSet( re.axis[0], 0, 0, 1 );
			CrossProduct( re.axis[2], re.axis[0], re.axis[1] );
			VectorCopy( cent->lerpOrigin, re.origin );
			re.origin[2] = top - 12 + 24 * sin( ( f - 0.5f ) * 2 * M_PI );
			re.customShader = burntBoneShader;
			re.renderfx = RF_MINLIGHT;
			for ( i = 0 ; i < 2 ; i++ ) {
				re.hModel = kindModel[i ? GK_HAND : GK_FOREARM];
				VectorCopy( re.origin, re.oldorigin );
				trap_R_AddRefEntityToScene( &re );
				re.origin[2] += 9;
			}
		}
		if ( f > 0.45f ) {
			return qtrue;		// no flesh left
		}
	}
	CG_SlagHeat( legs, 0.45f - f );
	CG_SlagHeat( torso, 0.45f - f );
	CG_SlagHeat( head, 0.45f - f );
	return qfalse;
}
#endif

// which way the shot was going
static void CG_GoreShotDir( const vec3_t org, int victim, int killer, vec3_t dir ) {
	if ( killer >= 0 && killer < MAX_CLIENTS && killer != victim
		&& ( cg_entities[killer].currentValid || killer == cg.snap->ps.clientNum ) ) {
		VectorSubtract( org, cg_entities[killer].lerpOrigin, dir );
		if ( VectorNormalize( dir ) > 1 ) {
			return;
		}
	}
	VectorSet( dir, crandom(), crandom(), 0.3f );
	GORE_TURN( dir, org );
	VectorNormalize( dir );
}

/*
=================
CG_GoreWound

What flies off when they die, whether or not the body stays in one piece
=================
*/
static void CG_GoreWound( const vec3_t origin, int style, const vec3_t dir ) {
	trace_t		tr;
	vec3_t		org, end, spot;
	int			i;

	VectorCopy( origin, org );
	GORE_LIFT( org, 12 );

	switch ( style ) {
	case GORE_RAIL:
		CG_GoreSpray( org, dir, 0.16f, 450, 1000, 60 );
		// and a big one straight on the wall behind them
		VectorMA( org, 450, dir, end );
		CG_Trace( &tr, org, NULL, NULL, end, -1, CONTENTS_SOLID );
		if ( tr.fraction < 1 && !tr.startsolid && !( tr.surfaceFlags & SURF_NOIMPACT ) ) {
			CG_GoreDecal( tr.endpos, tr.plane.normal, NULL, 74, 74, 150, qtrue );
			for ( i = 0 ; i < 9 * GORE_AMOUNT ; i++ ) {
				VectorSet( spot, crandom(), crandom(), crandom() );
				VectorMA( spot, -DotProduct( spot, tr.plane.normal ), tr.plane.normal, spot );
				VectorMA( tr.endpos, 32, spot, spot );
				CG_GoreDrip( spot, tr.plane.normal, 40 + random() * 90 );
			}
		}
		CG_GoreChunks( org, dir, 800, 60, 4, LEF_PINNED );	// nailed to that wall
		break;
	case GORE_SHOT:
		CG_GoreSpray( org, dir, 0.55f, 200, 650, 55 );
		CG_GoreChunks( org, dir, 420, 160, 7, 0 );
		break;
	case GORE_BLAST:
		CG_GoreSpray( org, NULL, 0, 200, 600, 60 );
		CG_GoreMist( org, 5, 34 );
		CG_GoreRain( org, 130, 45 );
		break;
	case GORE_SAW:
		CG_GoreSpray( org, NULL, 0, 100, 350, 40 );
		break;
#ifdef GORE_LAVA
	case GORE_SLAG:
		CG_GoreEmbers( org, 420, 25 );
		break;
#endif
	case GORE_CHAR:
	case GORE_MELT:
	case GORE_HOLE:
		break;		// nothing left to spray
	default:
		CG_GoreSpray( org, dir, 0.7f, 120, 400, 25 );
		break;
	}
}

// what falls out of somebody whose body stays in one piece
static void CG_GoreOrgans( const vec3_t origin, int style, const vec3_t dir ) {
	vec3_t			org, v;
	localEntity_t	*le;

	if ( !cg_gibs.integer ) {
		return;
	}
	VectorCopy( origin, org );
	GORE_LIFT( org, 10 );
	switch ( style ) {
	case GORE_RAIL:
		if ( CG_GoreIs( SPF_NOFLESH ) ) {
			break;
		}
		// shot right through the heart: it's on that wall now, still beating
		VectorScale( dir, 750, v );
		GORE_LIFTV( v, org, 60 );
		le = CG_GoreBit( org, v, GK_HEART, qfalse );
		le->leFlags |= LEF_PINNED;
		CG_GoreRope( org, 120 );
		break;
	case GORE_SHOT:
		VectorScale( dir, 220, v );
		CG_GoreLoose( org, v, GK_HEART, 1, 60 );
		// (no arm: the body still has both of them)
		CG_GoreRope( org, 220 );
		CG_GoreRope( org, 220 );
		break;
	case GORE_SAW:
		VectorScale( dir, 60, v );
		CG_GoreLoose( org, v, GK_SPINE, 1, 60 );
		CG_GoreLoose( org, v, GK_EYEBALL, 1, 120 );
		CG_GoreRope( org, 120 );
		break;
#ifdef GORE_LAVA
	case GORE_SLAG:
#endif
	case GORE_CHAR:
	case GORE_MELT:
	case GORE_HOLE:
		break;
	default:
		VectorScale( dir, 90, v );
		GORE_LIFT( org, 14 );
		CG_GoreLoose( org, v, GK_EYEBALL, 2, 100 );
		CG_GoreLoose( org, v, GK_JAW, 1, 90 );
		GORE_SINK( org, 14 );
		CG_GoreRope( org, 140 );
		break;
	}
}

// EV_DEATH*: they died and the body is still there
void CG_GoreDeath( centity_t *cent, int killer ) {
	entityState_t	*es;
	goreBleeder_t	*b;
	vec3_t			dir;

	es = &cent->currentState;
	if ( es->clientNum >= 0 && es->clientNum < MAX_CLIENTS ) {
		clientDeathTime[es->clientNum] = cg.time;
		woundedUntil[es->clientNum] = 0;
		clientShattered[es->clientNum] = qfalse;
	}
	if ( !CG_GoreOn() ) {
		return;
	}
	CG_GoreVictim( cent );
	CG_GoreShotDir( cent->lerpOrigin, es->number, killer, dir );
	if ( CG_GoreFrozen( es->clientNum ) ) {
		clientShattered[es->clientNum] = qtrue;
		CG_GoreShatter( cent, dir );
		return;
	}
	CG_GoreOrgans( cent->lerpOrigin, CG_GoreStyle( es->generic1 ), dir );
	CG_GoreWound( cent->lerpOrigin, CG_GoreStyle( es->generic1 ), dir );
	if ( CG_GoreStyle( es->generic1 ) == GORE_SAW ) {
		CG_GoreScreen( cent->lerpOrigin, 200, 7 );
		if ( cg_gibs.integer && es->clientNum >= 0 && es->clientNum < MAX_CLIENTS ) {
			CG_GoreHead( cent->lerpOrigin, dir, es->clientNum );	// (CG_GoreHeadless)
		}
	} else if ( CG_GoreStyle( es->generic1 ) != GORE_CHAR
#ifdef GORE_LAVA
		&& CG_GoreStyle( es->generic1 ) != GORE_SLAG
#endif
		) {
		CG_GoreScreen( cent->lerpOrigin, 130, 3 );
	}

	b = &bleeders[nextBleeder];
	nextBleeder = ( nextBleeder + 1 ) % MAX_BLEEDERS;
	memset( b, 0, sizeof( *b ) );
	b->entityNum = es->number;
	b->species = speciesNow;
	b->mod = es->generic1;
	b->startTime = cg.time;
	b->nextSpurt = cg.time + 150;
	b->yaw = random() * 360;
	VectorCopy( cent->lerpOrigin, b->org );
}

static void CG_GoreSparks( const vec3_t org, int count ) {
	int		sp;

	sp = speciesNow;
	speciesNow = SP_HUMAN;		// (nothing mixed in)
	bloodNow = BLOOD_SPARK;
	CG_GoreSpray( org, NULL, 0, 120, 420, count );
	CG_GoreSpecies( sp );
}

#ifdef GORE_LAVA
#define FLAT_TIME		22000		// ms a squashed body stays
#define FLAT_THICK		0.07f
#define FLAT_WIDE		1.5f
#define FLAT_DRIP		3500		// ms the press drips
#define MAX_FLAT		8

typedef struct {
	int			startTime;		// 0 = unused
	int			clientNum, species;
	int			nextDrop, lastMove;
	vec3_t		org;			// on the floor (or the belt, which takes it along)
	vec3_t		press;			// where it happened
	vec3_t		axis[3];		// on their back
} goreFlat_t;

static goreFlat_t	flats[MAX_FLAT];
static int			nextFlat;

/*
Below a press: what was in them comes out at the sides, and what's left is flat
*/
// you are the one below the press: your eyes would be inside it, so look from beside it
#define PRESS_VIEW_DIST		190
#define PRESS_VIEW_UP		110

static qboolean	pressView;
static int		pressViewFlat;
static vec3_t	pressViewDir, pressViewOrg, pressViewAt;

static void CG_GorePressViewMove( const vec3_t body ) {
	static vec3_t	mins = { -6, -6, -6 }, maxs = { 6, 6, 6 };
	vec3_t			end;
	trace_t			tr;

	VectorCopy( body, pressViewAt );
	pressViewAt[2] += 12;
	VectorMA( pressViewAt, PRESS_VIEW_DIST, pressViewDir, end );
	end[2] += PRESS_VIEW_UP;
	// only the walls: the press is around it
	trap_CM_BoxTrace( &tr, pressViewAt, end, mins, maxs, 0, CONTENTS_SOLID );
	VectorCopy( tr.endpos, pressViewOrg );
}

static void CG_GorePressViewStart( const vec3_t body ) {
	int			i;
	float		angle, score, best;
	vec3_t		bestDir, down, way;
	trace_t		tr;
	const float	*belt;

	VectorCopy( body, down );
	down[2] -= 16;
	// on a belt? (looking for it by hand: they are still inside the press)
	belt = NULL;
	for ( i = 0 ; i < cg.snap->numEntities && !belt ; i++ ) {
		belt = CG_Conveyor( cg.snap->entities[i].number );
		if ( belt ) {
			trap_CM_TransformedBoxTrace( &tr, body, down, NULL, NULL,
				trap_CM_InlineModel( cg.snap->entities[i].modelindex ), CONTENTS_SOLID,
				cg.snap->entities[i].pos.trBase, vec3_origin );
			if ( tr.fraction == 1 && !tr.startsolid ) {
				belt = NULL;
			}
		}
	}
	if ( belt ) {
		VectorNormalize2( belt, way );
	}

	best = 999999;
	VectorSet( bestDir, 1, 0, 0 );
	for ( i = 0 ; i < 16 ; i++ ) {
		angle = i * M_PI / 8;
		VectorSet( pressViewDir, cos( angle ), sin( angle ), 0 );
		CG_GorePressViewMove( body );
		// the side where they are nearest to the edge, and no wall
		CG_Trace( &tr, pressViewOrg, NULL, NULL, pressViewAt, -1, CONTENTS_SOLID );
		score = Distance( tr.endpos, pressViewAt );
		score += 3 * ( PRESS_VIEW_DIST - Distance( pressViewOrg, pressViewAt ) );
		if ( tr.startsolid ) {
			score += 9999;
		}
		if ( belt ) {
			score += 400 * fabs( DotProduct( pressViewDir, way ) );		// beside it: you ride below no press
		}
		if ( score < best ) {
			best = score;
			VectorCopy( pressViewDir, bestDir );
		}
	}
	VectorCopy( bestDir, pressViewDir );
	CG_GorePressViewMove( body );
	pressView = qtrue;
}

// CG_CalcViewValues. qfalse = no change
qboolean CG_GorePressView( vec3_t org, vec3_t angles ) {
	vec3_t	dir;

	if ( cg.predictedPlayerState.stats[STAT_HEALTH] > 0 || cg.predictedPlayerState.pm_type != PM_DEAD ) {
		pressView = qfalse;
	}
	if ( !pressView ) {
		return qfalse;
	}
	VectorCopy( pressViewOrg, org );
	VectorSubtract( pressViewAt, pressViewOrg, dir );
	vectoangles( dir, angles );
	return qtrue;
}

static void CG_GoreSquash( centity_t *cent ) {
	goreFlat_t		*f;
	vec3_t			floor, end, dir, vel, spot;
	trace_t			tr;
	int				i, count;
	float			angle;
	localEntity_t	*le;

	VectorCopy( cent->lerpOrigin, floor );
	VectorCopy( floor, end );
	end[2] -= 80;
	CG_Trace( &tr, floor, NULL, NULL, end, cent->currentState.number, CONTENTS_SOLID );
	if ( !tr.startsolid ) {
		VectorCopy( tr.endpos, floor );
	} else {
		floor[2] -= 24;
	}
	trap_S_StartSound( floor, ENTITYNUM_WORLD, CHAN_AUTO, trap_S_RegisterSound( "sound/slagworks/squish.wav", qfalse ) );

	// low and fast, from the edge of the press, in two or three gushes
	count = bloodNow == BLOOD_DUST ? 60 : 130 * GORE_AMOUNT;
	for ( i = 0 ; i < count ; i++ ) {
		angle = ( i % 11 + 0.35f * crandom() ) * 2 * M_PI / 11;		// jets
		VectorSet( dir, cos( angle ), sin( angle ), 0 );
		VectorMA( floor, 40 + random() * 45, dir, spot );
		spot[2] += 4 + random() * 8;
		VectorScale( dir, 200 + random() * 650, vel );
		vel[2] = 20 + random() * random() * 260;
		CG_GoreDrop( spot, vel, 0.8f + random() * 1.8f, ( i % 3 ) * 110 + rand() % 60 );
	}
	CG_GorePool( cent->lerpOrigin, POOL_RADIUS * 2, 200 );
	CG_GoreStreaks( cent->lerpOrigin, 5, 150 );
	CG_GoreScreen( cent->lerpOrigin, 380, 8 );

	// these pop out
	for ( i = 0 ; i < 5 ; i++ ) {
		angle = random() * 2 * M_PI;
		VectorSet( dir, cos( angle ), sin( angle ), 0 );
		VectorMA( floor, 85, dir, spot );
		spot[2] += 8;
		VectorScale( dir, 350 + random() * 300, vel );
		vel[2] = 90 + random() * 160;
		if ( CG_GoreIs( SPF_NOFLESH ) ) {
			CG_GoreScrap( spot, vel );
		} else if ( i < 2 ) {
			CG_GoreBit( spot, vel, GK_EYEBALL, qfalse );
		} else {
			le = CG_GoreGib( spot, vel, 2 + ( i & 1 ), qfalse );
			le->radius = 0.35f + random() * 0.3f;
		}
		if ( i < 2 && !CG_GoreIs( SPF_NOFLESH ) ) {
			CG_GoreRope( spot, 260 );
		}
	}

	f = &flats[nextFlat];
	nextFlat = ( nextFlat + 1 ) % MAX_FLAT;
	f->startTime = f->lastMove = cg.time;
	f->nextDrop = cg.time + 550;
	f->clientNum = cent->currentState.clientNum;
	f->species = speciesNow;
	VectorCopy( floor, f->org );
	VectorCopy( floor, f->press );
	// up = the way they looked, their head away from it
	angle = DEG2RAD( cent->lerpAngles[YAW] );
	VectorSet( f->axis[0], 0, 0, 1 );
	VectorSet( f->axis[2], -cos( angle ), -sin( angle ), 0 );
	CrossProduct( f->axis[2], f->axis[0], f->axis[1] );

	if ( cent->currentState.number == cg.snap->ps.clientNum ) {
		pressViewFlat = f - flats;
		CG_GorePressViewStart( floor );
	}
}

static void CG_GoreFlatPart( const goreFlat_t *f, refEntity_t *re, float sink ) {
	int		k;

	for ( k = 0 ; k < 3 ; k++ ) {
		re->axis[k][0] *= FLAT_WIDE;
		re->axis[k][1] *= FLAT_WIDE;
		re->axis[k][2] *= FLAT_THICK;
	}
	re->nonNormalizedAxes = qtrue;
	re->origin[0] = f->org[0] + ( re->origin[0] - f->org[0] ) * FLAT_WIDE;
	re->origin[1] = f->org[1] + ( re->origin[1] - f->org[1] ) * FLAT_WIDE;
	re->origin[2] = f->org[2] + ( re->origin[2] - f->org[2] ) * FLAT_THICK + 1.5f - sink;
	VectorCopy( re->origin, re->oldorigin );
	VectorCopy( f->org, re->lightingOrigin );
	re->lightingOrigin[2] += 24;
	re->renderfx = RF_LIGHTING_ORIGIN | RF_NOSHADOW;
	trap_R_AddRefEntityToScene( re );
}

// the whole player, on their back, and flat
static void CG_GoreFlatBody( goreFlat_t *f, float sink ) {
	clientInfo_t	*ci = &cgs.clientinfo[f->clientNum];
	refEntity_t		legs, torso, head;

	if ( !ci->infoValid || !ci->legsModel || !ci->torsoModel || !ci->headModel ) {
		return;
	}
	memset( &legs, 0, sizeof( legs ) );
	memset( &torso, 0, sizeof( torso ) );
	memset( &head, 0, sizeof( head ) );
	legs.hModel = ci->legsModel;
	legs.customSkin = ci->legsSkin;
	legs.frame = legs.oldframe = ci->animations[LEGS_IDLE].firstFrame;
	VectorCopy( f->org, legs.origin );
	AxisCopy( f->axis, legs.axis );
	torso.hModel = ci->torsoModel;
	torso.customSkin = ci->torsoSkin;
	torso.frame = torso.oldframe = ci->animations[TORSO_STAND2].firstFrame;
	AxisClear( torso.axis );
	CG_PositionRotatedEntityOnTag( &torso, &legs, ci->legsModel, "tag_torso" );
	head.hModel = ci->headModel;
	head.customSkin = ci->headSkin;
	AxisClear( head.axis );
	CG_PositionRotatedEntityOnTag( &head, &torso, ci->torsoModel, "tag_head" );

	CG_GoreFlatPart( f, &legs, sink );
	CG_GoreFlatPart( f, &torso, sink );
	CG_GoreFlatPart( f, &head, sink );
}

static void CG_RunFlats( void ) {
	int				i, age;
	goreFlat_t		*f;
	trace_t			tr;
	vec3_t			end, spot, vel;
	const float		*belt;
	float			sink;

	for ( i = 0, f = flats ; i < MAX_FLAT ; i++, f++ ) {
		if ( !f->startTime ) {
			continue;
		}
		age = cg.time - f->startTime;
		if ( age > FLAT_TIME || age < 0 ) {
			f->startTime = 0;
			continue;
		}
		CG_GoreSpecies( f->species );

		// a belt takes it into the fire
		VectorCopy( f->org, spot );
		VectorCopy( f->org, end );
		spot[2] += 1;
		end[2] -= 6;
		CG_Trace( &tr, spot, NULL, NULL, end, -1, CONTENTS_SOLID );
		if ( tr.fraction == 1 && !tr.startsolid ) {		// (startsolid: the press is still on it)
			spot[2] = f->org[2] - 60;
			if ( CG_LavaTop( spot ) != NO_LAVA ) {
				spot[2] = CG_LavaTop( spot );
				CG_LavaFlare( spot, 6 );
			}
			f->startTime = 0;
			continue;
		}
		belt = tr.startsolid ? NULL : CG_Conveyor( tr.entityNum );
		if ( belt ) {
			VectorMA( f->org, ( cg.time - f->lastMove ) * 0.001f, belt, f->org );
		}
#ifdef GORE_CLOCK
		if ( !tr.startsolid ) {
			CG_Ride( f->org, NULL, tr.entityNum, f->lastMove );
		}
#endif
		f->lastMove = cg.time;
		if ( pressView && f->clientNum == cg.snap->ps.clientNum && i == pressViewFlat ) {
			CG_GorePressViewMove( f->org );
		}

		// the press goes up again, and drips
		if ( age < FLAT_DRIP && cg.time >= f->nextDrop && bloodNow != BLOOD_DUST ) {
			f->nextDrop = cg.time + 12 + age / 40;
			VectorCopy( f->press, spot );
			spot[0] += crandom() * 42;
			spot[1] += crandom() * 42;
			spot[2] += 3 + ( age - 500 ) * 0.105f;		// (it rises at 110)
			VectorSet( vel, crandom() * 10, crandom() * 10, 0 );
			CG_GoreDrop( spot, vel, 0.8f + random() * 1.4f, 0 );
		}

		sink = age > FLAT_TIME - 2000 ? ( age - FLAT_TIME + 2000 ) * 0.003f : 0;
		CG_GoreFlatBody( f, sink );
	}
}
#endif

// EV_GIB_PLAYER. qfalse = do the normal Quake 3 gibs
qboolean CG_GoreGibPlayer( centity_t *cent, int killer ) {
	vec3_t		dir, push, org;
	int			i, style;
	goreBody_t	*body;
	qboolean	head;

	if ( !CG_GoreOn() || !cg_gibs.integer ) {
		return qfalse;
	}
	for ( i = 0 ; i < MAX_BLEEDERS ; i++ ) {
		if ( bleeders[i].entityNum == cent->currentState.number ) {
			bleeders[i].startTime = 0;		// no corpse left to bleed
		}
	}
	if ( cent->currentState.number < MAX_CLIENTS ) {
		woundedUntil[cent->currentState.number] = 0;
	}
	CG_GoreVictim( cent );
	body = CG_GoreClientBody( cent->currentState.clientNum );
	style = CG_GoreStyle( cent->currentState.generic1 );
	VectorCopy( cent->lerpOrigin, org );
	CG_GoreShotDir( org, cent->currentState.number, killer, dir );
	i = cent->currentState.number;
	if ( corpseShattered[i] && corpseSeenFrame[i] >= cg.clientFrame - 2 ) {
		return qtrue;		// nothing left of it
	}
	if ( CG_GoreFrozen( i ) ) {
		CG_GoreShatter( cent, dir );
		return qtrue;
	}

	if ( style == GORE_HOLE ) {
		CG_GoreImplode( org, cent->currentState.clientNum );
		return qtrue;
	}
#ifdef GORE_LAVA
	if ( style == GORE_PRESS ) {
		CG_GoreSquash( cent );
		return qtrue;
	}
	if ( style == GORE_SLAG ) {
		// burning pieces, and black bones
		vec3_t	was;
		float	top = CG_LavaTop( org );

		VectorCopy( cent->lerpOrigin, was );
		if ( top != NO_LAVA ) {
			org[2] = cent->lerpOrigin[2] = top + 20;
		}
		VectorClear( push );
		CG_GoreEmbers( org, 650, 60 );
		CG_LavaFlare( org, 6 );
		CG_GoreGibs( org, push, 260, 380, NUM_GIB_MODELS + 4, 1, body != NULL );
		CG_GoreBones( cent, push, 220, 320, qtrue, qtrue );
		VectorCopy( was, cent->lerpOrigin );
		return qtrue;
	}
#endif
	// the gauntlet took their head before
	head = !( style == GORE_SAW && corpseSeenFrame[i] >= cg.clientFrame - 2 );
	CG_GoreWound( org, style, dir );
	CG_GoreScreen( org, 220, 6 );
	if ( CG_GoreIs( SPF_MACHINE ) ) {
		CG_GoreSparks( org, 25 );
	}
	VectorClear( push );

	switch ( style ) {
	case GORE_BLAST:		// twice the pieces, some still burning
		CG_GoreGibs( org, push, 420, 420, NUM_GIB_MODELS * 2, 3, body != NULL );
		CG_GorePool( org, POOL_RADIUS * 1.4f, 400 );
		CG_GoreStreaks( org, 5, 70 );
		CG_GoreLoose( org, push, GK_EYEBALL, 2, 260 );
		CG_GoreLoose( org, push, GK_HEART, 1, 200 );
		CG_GoreRope( org, 260 );
		CG_GoreRope( org, 260 );
		// sometimes only the flesh is blown off
		if ( ( rand() & 1 ) || CG_GoreIs( SPF_NOSKELETON ) || !CG_GoreStand( cent ) ) {
			CG_GoreBones( cent, push, 330, 260, qfalse, qtrue );
		}
		break;
	case GORE_RAIL:			// everything follows the beam
		VectorScale( dir, 450, push );
		CG_GoreGibs( org, push, 110, 180, NUM_GIB_MODELS, 0, body != NULL );
		CG_GoreChunks( org, dir, 800, 90, 5, LEF_PINNED );
		CG_GoreBones( cent, push, 90, 120, qfalse, CG_GoreIs( SPF_NOSKELETON ) );
		// the spine is pulled out with the skull still on it
		VectorScale( dir, 700, push );
		GORE_LIFTV( push, org, 60 );
		if ( !CG_GoreIs( SPF_NOSKELETON ) ) {
			CG_GoreBit( org, push, GK_SKULLSPINE, qfalse )->leFlags |= LEF_PINNED;
		}
		CG_GoreRope( org, 200 );
		break;
	case GORE_CHAR:			// falls apart like burnt wood
		CG_GoreGibs( org, push, 130, 130, NUM_GIB_MODELS, 1, body != NULL );
		CG_GoreBones( cent, push, 110, 110, qtrue, qtrue );
		break;
	case GORE_SPLAT:		// flat
		CG_GoreGibs( org, push, 380, 60, NUM_GIB_MODELS, 0, body != NULL );
		for ( i = 0 ; i < 60 * GORE_AMOUNT ; i++ ) {
			VectorSet( dir, crandom() * 600, crandom() * 600, 20 + random() * 60 );
			GORE_TURN( dir, org );
			CG_GoreDrop( org, dir, 0.8f + random(), 0 );
		}
		CG_GorePool( org, POOL_RADIUS * 2, 250 );
		CG_GoreStreaks( org, 9, 105 );
		CG_GoreBones( cent, push, 300, 60, qfalse, qtrue );
		CG_GoreLoose( org, push, GK_EYEBALL, 2, 300 );
		CG_GoreRope( org, 260 );
		CG_GoreRope( org, 260 );
		break;
	default:
		VectorScale( dir, 150, push );
		CG_GoreGibs( org, push, 250, 330, NUM_GIB_MODELS + 4, 0, body != NULL );
		CG_GoreSpray( org, NULL, 0, 150, 450, 30 );
		CG_GorePool( org, POOL_RADIUS, 600 );
		CG_GoreBones( cent, push, 200, 220, qfalse, head );
		CG_GoreLoose( org, push, GK_EYEBALL, 1, 200 );
		CG_GoreLoose( org, push, GK_HEART, 1, 150 );
		CG_GoreRope( org, 200 );
		break;
	}
	return qtrue;
}

// somebody lost health: they leave a trail for a while (CG_GoreWounded)
void CG_GorePain( int clientNum ) {
	if ( clientNum >= 0 && clientNum < MAX_CLIENTS ) {
		woundedUntil[clientNum] = cg.time + WOUND_TIME;
	}
}

// somebody got hit but may well live
void CG_GoreHit( const vec3_t origin, int entityNum ) {
	if ( !CG_GoreOn() || ( entityNum == cg.snap->ps.clientNum && !cg.renderingThirdPerson ) ) {
		return;
	}
	CG_GoreVictim( &cg_entities[entityNum] );
	CG_GoreSpray( origin, NULL, 0, 60, 260, 4 );
	if ( CG_GoreIs( SPF_MACHINE ) ) {
		CG_GoreSparks( origin, 2 );
	}
}

// may this one bleed Quake 3's normal red puffs?
qboolean CG_GoreRed( int entityNum ) {
	if ( !CG_GoreOn() || entityNum < 0 || entityNum >= MAX_GENTITIES ) {
		return qtrue;
	}
	CG_GoreVictim( &cg_entities[entityNum] );
	return bloodNow == BLOOD_RED;
}

/*
=================
CG_RunBleeders

Corpses that just died: spurts to a slowing heartbeat, then a pool
=================
*/
// a jagged spark between two places on the body
static void CG_GoreSpark( const vec3_t org ) {
	polyVert_t	v[4];
	vec3_t		a, b, view, side;
	int			i, j;

	VectorSet( a, org[0] + crandom() * 24, org[1] + crandom() * 24, org[2] - 18 );
	GORE_TURNMORE( a, org, org );
	for ( i = 0 ; i < 5 ; i++ ) {
		VectorSet( b, a[0] + crandom() * 13, a[1] + crandom() * 13, a[2] + crandom() * 9 + 2 );
		VectorSubtract( b, a, side );
		VectorSubtract( a, cg.refdef.vieworg, view );
		CrossProduct( side, view, side );
		VectorNormalize( side );
		VectorMA( a, -0.5f, side, v[0].xyz );
		VectorMA( a, 0.5f, side, v[1].xyz );
		VectorMA( b, 0.5f, side, v[2].xyz );
		VectorMA( b, -0.5f, side, v[3].xyz );
		for ( j = 0 ; j < 4 ; j++ ) {
			v[j].st[0] = v[j].st[1] = 0;
			v[j].modulate[0] = 170;
			v[j].modulate[1] = 215;
			v[j].modulate[2] = v[j].modulate[3] = 255;
		}
		trap_R_AddPolyToScene( cgs.media.bloodDropShader, 4, v );
		VectorCopy( b, a );
	}
}

static void CG_RunBleeders( void ) {
	int				i, age, style, n;
	goreBleeder_t	*b;
	centity_t		*cent;
	vec3_t			dir, angles, up;

	for ( i = 0, b = bleeders ; i < MAX_BLEEDERS ; i++, b++ ) {
		if ( !b->startTime ) {
			continue;
		}
		age = cg.time - b->startTime;
		if ( age > 6000 ) {
			b->startTime = 0;
			continue;
		}
		cent = &cg_entities[b->entityNum];
		if ( age < 1700 && ( cent->currentState.eFlags & EF_DEAD ) ) {
			VectorCopy( cent->lerpOrigin, b->org );		// still falling
		}
		style = CG_GoreStyle( b->mod );
		CG_GoreSpecies( b->species );
		if ( CG_GoreIs( SPF_MACHINE ) && style != GORE_CHAR && age < 5000 && rand() % 1000 < cg.frametime * 4 ) {
			// short circuit
			CG_GoreSpark( b->org );
			CG_GoreSpark( b->org );
			trap_R_AddLightToScene( b->org, 70 + random() * 60, 0.5f, 0.7f, 1 );
			if ( cg.frametime > 0 && !( rand() & 3 ) ) {
				CG_GoreSparks( b->org, 3 );
			}
		}

#ifdef GORE_LAVA
		if ( style == GORE_SLAG ) {
			CG_SlagCorpse( b->org, age, &b->nextSmoke );
			if ( age < 3500 && cg.time >= b->nextSpurt ) {
				b->nextSpurt = cg.time + 250 + rand() % 400;
				VectorCopy( b->org, dir );
				if ( CG_LavaTop( dir ) != NO_LAVA ) {
					dir[2] = CG_LavaTop( dir ) + 4;
				} else {
					dir[2] -= 16;
				}
				CG_GoreEmbers( dir, 260, 3 );
			}
			continue;
		}
#endif
		if ( age > 1300 && !b->pooled ) {
			b->pooled = qtrue;
			if ( style == GORE_MELT ) {
				CG_GorePool( b->org, POOL_RADIUS * 1.5f, 4000 );
			} else if ( style != GORE_CHAR ) {
				CG_GorePool( b->org, POOL_RADIUS * ( style == GORE_SAW ? 1.4f : 1 ), 7000 );
			}
		}

		if ( style == GORE_CHAR ) {
			if ( age < 1200 && ( rand() & 1 ) ) {
				trap_R_AddLightToScene( b->org, 80 + random() * 80, 0.4f, 0.6f, 1 );
			}
			if ( age < TWITCH_TIME ) {
				CG_GoreSpark( b->org );
				CG_GoreSpark( b->org );
			}
			if ( age > ASH_START && !b->ashed ) {
				b->ashed = qtrue;
				decalAsh = qtrue;
				CG_GoreDecal2Floor( b->org, 44, ASH_TIME );
				decalAsh = qfalse;
			}
			if ( cg.time >= b->nextSmoke ) {
				b->nextSmoke = cg.time + ( ( age > ASH_START && age < ASH_START + ASH_TIME ) ? 45 : 140 / GORE_AMOUNT );
				VectorCopy( b->org, dir );
				dir[0] += crandom() * 22;
				dir[1] += crandom() * 22;
				GORE_SINK( dir, 14 );
				VectorSet( up, 0, 0, 35 + random() * 20 );
				GORE_TURN( up, b->org );
				CG_SmokePuff( dir, up, 16, 0.2f, 0.2f, 0.2f, 0.5f * ( 1 - age / 6000.0f ), 1600, cg.time, 0, 0,
					cgs.media.smokePuffShader );
			}
			continue;
		}
		if ( cg.time < b->nextSpurt || bloodNow == BLOOD_DUST ) {
			continue;
		}
		if ( style == GORE_MELT ) {
			// bubbling
			if ( age > MELT_START && age < MELT_START + MELT_TIME ) {
				b->nextSpurt = cg.time + 90 / GORE_AMOUNT;
				trap_R_AddLightToScene( b->org, 90 + random() * 50, 0.45f, 0.2f, 1 );
				if ( rand() & 1 ) {		// steam
					VectorSet( up, crandom() * 8, crandom() * 8, 40 + random() * 25 );
					GORE_TURN( up, b->org );
					CG_SmokePuff( dir, up, 9 + random() * 7, 0.75f, 0.6f, 0.8f, 0.3f, 1100, cg.time, 0, 0,
						cgs.media.smokePuffShader );
				}
				VectorCopy( b->org, dir );
				dir[0] += crandom() * 24;
				dir[1] += crandom() * 24;
				GORE_SINK( dir, 18 );
				VectorSet( up, crandom() * 30, crandom() * 30, 60 + random() * 90 );
				GORE_TURN( up, b->org );
				CG_GoreDrop( dir, up, 0.8f + random(), 0 );
			}
			continue;
		}
		// each beat weaker and later than the last
		if ( age > ( style == GORE_SAW ? 5000 : 3500 ) ) {
			continue;
		}
		b->nextSpurt = cg.time + 380 + age / 8;
		VectorSet( angles, -62 + crandom() * 6, b->yaw + age * 0.02f, 0 );
		AngleVectors( angles, dir, NULL, NULL );
		GORE_TURN( dir, b->org );
		n = ( style == GORE_SAW ) ? 26 : 12;
		n -= n * age / 6000;
		VectorCopy( b->org, up );
		GORE_SINK( up, ( age < 700 ) ? 0 : 14 );
		CG_GoreSpray( up, dir, 0.12f, 170 * ( 1 - age / 7000.0f ), ( style == GORE_SAW ? 420 : 300 ) * ( 1 - age / 7000.0f ), n );
	}
}

/*
=================
CG_GoreCorpse

Called for the legs of every player drawn, before the rest is attached to them.
How a corpse looks: burnt black and then falling to ash, or melting into the
floor. qtrue = there's nothing left of it to draw.
=================
*/
qboolean CG_GoreCorpse( centity_t *cent, refEntity_t *legs, refEntity_t *torso, refEntity_t *head ) {
	entityState_t	*es;
	int				age, style, num;
	float			f, flat, wide;

	es = &cent->currentState;
	if ( !( es->eFlags & EF_DEAD ) || !CG_GoreOn() ) {
		return qfalse;
	}
	// a corpse gets a new entity number when its player respawns: remember
	// when it died from the moment we first see it
	num = es->number;
	if ( corpseSeenFrame[num] < cg.clientFrame - 1 || corpseSeenFrame[num] > cg.clientFrame || num < MAX_CLIENTS ) {
		corpseDeathTime[num] = clientDeathTime[es->clientNum];
		corpseShattered[num] = clientShattered[es->clientNum];
	}
	corpseSeenFrame[num] = cg.clientFrame;
	if ( corpseShattered[num] ) {
		return qtrue;
	}
	style = CG_GoreStyle( es->generic1 );
#ifdef GORE_LAVA
	if ( style == GORE_SLAG ) {
		float	top = CG_LavaTop( cent->lerpOrigin );

		CG_GoreVictim( cent );
		age = cg.time - corpseDeathTime[num];
		if ( top != NO_LAVA ) {
			return CG_GoreSink( cent, legs, torso, head, top, age );
		}
		// on land: melts, and is black in the end
		f = 1.1f - age / 5000.0f;
		CG_SlagHeat( legs, f );
		CG_SlagHeat( torso, f );
		CG_SlagHeat( head, f );
	} else
#endif
	if ( style != GORE_MELT && style != GORE_CHAR ) {
		return qfalse;
	}

	CG_GoreVictim( cent );
	age = cg.time - corpseDeathTime[num];
	if ( style == GORE_CHAR && age < TWITCH_TIME && cg_gibs.integer && !CG_GoreIs( SPF_NOSKELETON ) && ( cg.time / 90 ) % 3 == 0 ) {
		CG_GoreCorpseBones( cent, legs, torso, head, xrayShader, 0 );		// you can see right through them
		return qtrue;
	}
	if ( cg_gibs.integer && !CG_GoreIs( SPF_NOSKELETON ) && age > ( style == GORE_CHAR ? ASH_START : MELT_START ) ) {
		CG_GoreCorpseBones( cent, legs, torso, head, style == GORE_CHAR
#ifdef GORE_LAVA
			|| style == GORE_SLAG
#endif
			? burntBoneShader : 0,
			style == GORE_CHAR ? (float)( age - ASH_START ) / ASH_TIME : (float)( age - MELT_START ) / MELT_TIME );
	}
	if ( style == GORE_CHAR ) {
		legs->customShader = torso->customShader = head->customShader = cgs.media.charredShader;
		if ( age < TWITCH_TIME ) {
			// the current is still in it
			f = 1 - (float)age / TWITCH_TIME;
			legs->origin[0] += crandom() * 2.5f * f;
			legs->origin[1] += crandom() * 2.5f * f;
			GORE_LIFT( legs->origin, random() * 5 * f );
			VectorCopy( legs->origin, legs->oldorigin );
			return qfalse;
		}
		if ( age < ASH_START ) {
			return qfalse;
		}
		f = (float)( age - ASH_START ) / ASH_TIME;
		if ( f >= 1 ) {
			return qtrue;		// only bones and ash are left (CG_RunBleeders)
		}
		flat = 1 - 0.95f * f;
		wide = 1 - 0.25f * f;
	} else {
		if ( age < MELT_START ) {
			return qfalse;
		}
		f = (float)( age - MELT_START ) / MELT_TIME;
		if ( f > 1 ) {
			f = 1;
		}
		flat = 1 - 0.88f * f;
		wide = 1 + 0.35f * f;
	}
	VectorScale( legs->axis[0], wide, legs->axis[0] );
	VectorScale( legs->axis[1], wide, legs->axis[1] );
	VectorScale( legs->axis[2], flat, legs->axis[2] );
	// the model's floor is 24 below its origin
	GORE_SINK( legs->origin, 24 * ( 1 - flat ) );
	VectorCopy( legs->origin, legs->oldorigin );
	legs->nonNormalizedAxes = torso->nonNormalizedAxes = head->nonNormalizedAxes = qtrue;
	return qfalse;
}

// the gauntlet took it off (CG_GoreHead)
qboolean CG_GoreHeadless( centity_t *cent ) {
	return ( cent->currentState.eFlags & EF_DEAD ) && CG_GoreOn() && cg_gibs.integer
		&& CG_GoreStyle( cent->currentState.generic1 ) == GORE_SAW;
}

/*
=================
CG_GoreWounded

Whoever got hit loses drops of blood for a few seconds: follow the trail
=================
*/
static void CG_GoreWounded( centity_t *cent ) {
	int		num;
	vec3_t	org, vel;

	num = cent->currentState.number;
	if ( cent->currentState.eType != ET_PLAYER || num >= MAX_CLIENTS || cg.time > woundedUntil[num]
		|| cg.time < nextWoundDrop[num] || ( cent->currentState.eFlags & EF_DEAD ) ) {
		return;
	}
	// slower as it stops
	nextWoundDrop[num] = cg.time + 60 + 160 * ( WOUND_TIME - ( woundedUntil[num] - cg.time ) ) / WOUND_TIME;
	VectorCopy( cent->lerpOrigin, org );
	org[0] += crandom() * 9;
	org[1] += crandom() * 9;
	VectorSet( vel, crandom() * 25, crandom() * 25, 0 );
	GORE_TURN( vel, org );
	CG_GoreVictim( cent );
	CG_GoreDrop( org, vel, 0.6f + random() * 0.8f, 0 );
}

/*
=================
CG_GoreFootprints

Step in a pool and you leave bloody footprints for a while
=================
*/
static void CG_GoreFootprint( centity_t *cent ) {
	goreShoes_t	*sh;
	vec3_t		move, right, spot, end;
	trace_t		tr;
	float		dist, size;
	int			i;

	if ( cent->currentState.eType != ET_PLAYER || cent->currentState.number >= MAX_CLIENTS
		|| ( cent->currentState.eFlags & EF_DEAD ) || cent->currentState.groundEntityNum == ENTITYNUM_NONE ) {
		return;
	}
	sh = &shoes[cent->currentState.number];
	VectorSubtract( cent->lerpOrigin, sh->lastPos, move );
	GORE_THROW( move, cent->lerpOrigin, 0 );
	dist = VectorNormalize( move );
	if ( dist < 30 ) {
		return;
	}
	VectorCopy( cent->lerpOrigin, sh->lastPos );
	for ( i = 0 ; i < MAX_POOLS ; i++ ) {
#ifdef GORE_GRAVITY
		if ( cg.time < pools[i].endTime && cg.time > pools[i].startTime + 500 ) {
			vec3_t	down;
			float	h;

			VectorSubtract( cent->lerpOrigin, pools[i].org, end );
			GORE_DOWNWARD( down, cent->lerpOrigin );
			h = DotProduct( end, down );
			if ( h > 0 || h < -44 ) {
				continue;
			}
			VectorMA( end, -h, down, end );
#else
		if ( cg.time < pools[i].endTime && cg.time > pools[i].startTime + 500
			&& fabs( cent->lerpOrigin[2] - 24 - pools[i].org[2] ) < 20 ) {
			VectorSubtract( cent->lerpOrigin, pools[i].org, end );
			end[2] = 0;
#endif
			if ( VectorLength( end ) < pools[i].radius + 8 ) {
				sh->steps = FOOTPRINTS;
				sh->blood = pools[i].blood;
				return;		// no prints inside the pool itself
			}
		}
	}
	if ( sh->steps <= 0 || dist > 120 ) {
		return;		// clean, or just teleported
	}
	GORE_RIGHT( right, move, cent->lerpOrigin );
	VectorMA( cent->lerpOrigin, ( sh->steps & 1 ) ? 7 : -7, right, spot );
	VectorCopy( spot, end );
	GORE_SINK( end, 40 );
	CG_Trace( &tr, spot, NULL, NULL, end, -1, CONTENTS_SOLID );
	if ( tr.fraction < 1 && !tr.startsolid ) {
		bloodNow = sh->blood;
		size = 0.45f + 0.55f * sh->steps / FOOTPRINTS;		// less each step
		CG_GoreDecal( tr.endpos, tr.plane.normal, move, 9 * size, 4.5f * size, 0, qfalse );	// sole
		VectorMA( tr.endpos, -9, move, spot );
		CG_GoreDecal( spot, tr.plane.normal, move, 4 * size, 3.5f * size, 0, qfalse );		// heel
	}
	sh->steps--;
}

#ifdef GORE_SHIPS
// (Broadside, see cg_local.h there) what it lies on moves: it goes along. gone = it's under water now
static qboolean CG_GoreMove( vec3_t p, int ship, const vec3_t move ) {
	if ( BG_ShipAt( p, 40 ) != ( ship < 2 ? ship : -1 ) || ( ship == 2 && !BG_OnIsle( p ) ) ) {		// (2 = the island)
		return qfalse;
	}
	VectorAdd( p, move, p );
	return qtrue;
}

void CG_GoreCarry( int ship, const vec3_t move, qboolean gone ) {
	int				i, j;
	localEntity_t	*le;

	for ( i = 0 ; i < MAX_DECALS ; i++ ) {
		if ( decals[i].endTime && CG_GoreMove( decals[i].xyz[0], ship, move ) ) {
			for ( j = 1 ; j < decals[i].numVerts ; j++ ) {
				VectorAdd( decals[i].xyz[j], move, decals[i].xyz[j] );
			}
			if ( gone ) {
				decals[i].endTime = 0;
			}
		}
	}
	for ( i = 0 ; i < MAX_DRIPS ; i++ ) {
		if ( drips[i].endTime > cg.time && CG_GoreMove( drips[i].start, ship, move ) && gone ) {
			drips[i].endTime = 0;
		}
	}
	for ( i = 0 ; i < MAX_POOLS ; i++ ) {
		if ( pools[i].endTime > cg.time && CG_GoreMove( pools[i].org, ship, move ) && gone ) {
			pools[i].endTime = 0;
		}
	}
	for ( i = 0 ; i < MAX_STANDERS ; i++ ) {
		if ( standers[i].startTime && CG_GoreMove( standers[i].org, ship, move ) && gone ) {
			standers[i].startTime = 0;
		}
	}
	for ( i = 0 ; i < MAX_ROPES ; i++ ) {
		if ( ropes[i].endTime && ropes[i].still ) {
			for ( j = 0 ; j < ROPE_POINTS ; j++ ) {
				CG_GoreMove( ropes[i].p[j], ship, move );
			}
			if ( gone ) {
				ropes[i].still = qfalse;
			}
		}
	}
	// the pieces that came to rest
	for ( le = cg_activeLocalEntities.next ; le != &cg_activeLocalEntities ; le = le->next ) {
		if ( le->leType == LE_FRAGMENT && ( le->pos.trType == TR_STATIONARY || ( ( le->leFlags & LEF_GORE ) && le->fadeInTime ) )
			&& CG_GoreMove( le->refEntity.origin, ship, move ) ) {
			VectorAdd( le->pos.trBase, move, le->pos.trBase );
			if ( gone ) {
				le->endTime = cg.time;
			}
		}
	}
}
#endif

/*
=================
CG_AddGore

Every frame, after the entities
=================
*/
void CG_AddGore( void ) {
	float	dt;
	int		i;

	if ( !CG_GoreOn() ) {
		return;
	}
	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		CG_GoreNoteFrozen( &cg.snap->entities[i] );
	}
	if ( cg.snap->ps.powerups[PW_FROZEN] > cg.time ) {
		lastFrozen[cg.snap->ps.clientNum] = cg.time;
	}
	dt = cg.frametime * 0.001f;
	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	if ( dt > 0 ) {
		CG_GoreBlackHoles( dt );
		for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
			CG_GoreFootprint( &cg_entities[cg.snap->entities[i].number] );
			CG_GoreWounded( &cg_entities[cg.snap->entities[i].number] );
		}
		CG_GoreFootprint( &cg_entities[cg.snap->ps.clientNum] );
		CG_GoreWounded( &cg_entities[cg.snap->ps.clientNum] );
		CG_GoreKick();
	}
	CG_GoreIdle();
	CG_RunStanders();
	CG_RunRopes( dt );
#ifdef GORE_LAVA
	CG_RunFlats();
#endif
	CG_RunBleeders();
	CG_RunImplosions();
	CG_RunDrops( dt );
	CG_AddDecals();
	CG_AddDrips();
}
