// cg_mc.c -- minimods Map Creator, client side
//
//	- decodes the blocks the server sends in configstrings (CS_MC_BLOCKS)
//	- draws them as textured polygons (they aren't in the .bsp)
//	- adds them to client traces, so movement prediction matches the server
//	- while building (creative mode): aims, shows where the next block goes,
//	  reads the mouse buttons and keys, and sends mc_place / mc_del commands
//	- draws the hotbar and help text

#include "cg_local.h"
#include "../client/keycodes.h"

#define MC_REACH			768		// how far away you can place and remove things
#define MC_AIR_DIST			96		// nothing aimed at: blocks go this far in front of you
#define MC_CMD_BACKUP		64		// usercmds the client keeps (CMD_BACKUP in qcommon.h)
#define MC_MAX_FACE_VERTS	( MC_MAX_BLOCKS * 3 * 4 )	// at most 3 faces of a box face the camera

static const vec3_t mcPlayerMins = { -15, -15, -24 };
static const vec3_t mcPlayerMaxs = { 15, 15, 32 };
static const vec3_t mcSpawnMins = { -16, -16, -24 };
static const vec3_t mcSpawnMaxs = { 16, 16, 32 };
static const vec3_t mcItemMins = { -16, -16, -16 };
static const vec3_t mcItemMaxs = { 16, 16, 16 };

// faces: +x -x +y -y +z -z
static const float mcFaceShade[6] = { 0.82f, 0.82f, 0.68f, 0.68f, 1.0f, 0.5f };

typedef enum {
	MC_TARGET_NONE,
	MC_TARGET_BLOCK,
	MC_TARGET_ITEM,
	MC_TARGET_SPAWN
} mcTargetType_t;

typedef enum {
	MC_KEY_PLACE,
	MC_KEY_REMOVE,
	MC_KEY_PICK,
	MC_KEY_INVENTORY,
	MC_KEY_ROTATE,
	MC_KEY_UNDO,
	MC_KEY_FINE,
	MC_KEY_FLY,
	MC_KEY_MODE,
	MC_NUM_KEYS
} mcKey_t;

static const int mcKeyCodes[MC_NUM_KEYS] = { K_MOUSE1, K_MOUSE2, K_MOUSE3, 'e', 'r', 'z', 'x', 'f', 'p' };

static struct {
	qboolean	active;			// on a Map Creator map
	qboolean	edit;			// building
	char		name[MC_MAX_NAME];

	mcBlock_t	chunkBlocks[MC_MAX_BLOCKS];		// as received: chunk c holds chunkCount[c] blocks
	int			chunkCount[MC_NUM_CHUNKS];
	qboolean	dirty;			// blocks changed: rebuild the lists below

	mcBlock_t	blocks[MC_MAX_BLOCKS];			// packed, for traces and drawing
	int			numBlocks;
	byte		hidden[MC_MAX_BLOCKS];			// bit per face covered by another block
	int			texOrder[MC_MAX_BLOCKS];		// block numbers sorted by texture
	int			texStart[64], texCount[64];

	vec3_t		spawns[MC_MAX_SPAWNS];
	int			spawnYaw[MC_MAX_SPAWNS];
	int			numSpawns;

	qhandle_t	texShaders[64];
	qhandle_t	ghostShader, padShader, bounceShader;

	vmCvar_t	slots[MC_NUM_SLOTS];
	vmCvar_t	cur;
	vmCvar_t	fine;

	// input
	qboolean	keyDown[MC_NUM_KEYS];
	int			keyRepeat[MC_NUM_KEYS];
	int			lastCmd;		// last usercmd looked at for the attack button
	qboolean	attackHeld;
	qboolean	attackPressed;	// went down since the last frame (even a very short click)

	// what the crosshair is on
	int			targetType;
	int			targetNum;		// block index, entity number or spawn index
	vec3_t		targetMins, targetMaxs;

	// where the selected slot would go
	qboolean	hasGhost;
	qboolean	ghostOk;
	const char	*ghostWhy;		// why it can't go there
	mcBlock_t	ghostBlock;
	vec3_t		ghostOrigin;	// items and spawn points
	int			ghostYaw;

	char		msg[128];
	int			msgTime;
} cmc;

static polyVert_t	mcVerts[MC_MAX_FACE_VERTS];
static polyVert_t	mcOverlayVerts[2][MC_MAX_BLOCKS * 4];

/*
==================
Setup and configstrings
==================
*/
static void CG_MC_ParseInfo( void ) {
	const char	*info;

	info = CG_ConfigString( CS_MC_INFO );
	cmc.active = info[0] != 0;
	cmc.edit = atoi( Info_ValueForKey( info, "e" ) ) != 0;
	Q_strncpyz( cmc.name, Info_ValueForKey( info, "n" ), sizeof( cmc.name ) );
}

static void CG_MC_ParseChunk( int chunk ) {
	const char	*s;
	int			n, len;

	s = CG_ConfigString( CS_MC_BLOCKS + chunk );
	len = strlen( s );
	n = 0;
	while ( len >= MC_BLOCK_CHARS && n < MC_CHUNK_BLOCKS ) {
		if ( BG_MC_DecodeBlock( s, &cmc.chunkBlocks[chunk * MC_CHUNK_BLOCKS + n] ) ) {
			n++;
		}
		s += MC_BLOCK_CHARS;
		len -= MC_BLOCK_CHARS;
	}
	cmc.chunkCount[chunk] = n;
	cmc.dirty = qtrue;
}

static void CG_MC_ParseSpawns( void ) {
	char	buf[MAX_STRING_CHARS];
	char	*p, *tok;

	Q_strncpyz( buf, CG_ConfigString( CS_MC_SPAWNS ), sizeof( buf ) );
	cmc.numSpawns = 0;
	p = buf;
	while ( cmc.numSpawns < MC_MAX_SPAWNS ) {
		tok = COM_Parse( &p );
		if ( !tok[0] ) {
			break;
		}
		cmc.spawns[cmc.numSpawns][0] = atoi( tok );
		cmc.spawns[cmc.numSpawns][1] = atoi( COM_Parse( &p ) );
		cmc.spawns[cmc.numSpawns][2] = atoi( COM_Parse( &p ) );
		cmc.spawnYaw[cmc.numSpawns] = atoi( COM_Parse( &p ) );	// ends with ';'
		cmc.numSpawns++;
	}
}

void CG_MC_Init( void ) {
	int		i;

	memset( &cmc, 0, sizeof( cmc ) );
	for ( i = 0 ; i < MC_NUM_SLOTS ; i++ ) {
		trap_Cvar_Register( &cmc.slots[i], va( "mc_slot%i", i + 1 ), mcDefaultSlots[i], CVAR_ARCHIVE );
	}
	trap_Cvar_Register( &cmc.cur, "mc_cur", "1", CVAR_ARCHIVE );
	trap_Cvar_Register( &cmc.fine, "mc_fine", "0", CVAR_ARCHIVE );

	CG_MC_ParseInfo();
	if ( !cmc.active ) {
		return;
	}
	for ( i = 0 ; i < mcNumTextures ; i++ ) {
		cmc.texShaders[i] = trap_R_RegisterShader( mcTextures[i].shader );
	}
	cmc.ghostShader = trap_R_RegisterShader( "minimods/mc_ghost" );
	cmc.padShader = trap_R_RegisterShader( "minimods/mc_pad" );
	cmc.bounceShader = trap_R_RegisterShader( "minimods/mc_bounce" );
	for ( i = 0 ; i < MC_NUM_CHUNKS ; i++ ) {
		CG_MC_ParseChunk( i );
	}
	CG_MC_ParseSpawns();

	// lots of blocks need more polygons than Quake 3 allows by default
	{
		char	buf[32];

		trap_Cvar_VariableStringBuffer( "r_maxpolys", buf, sizeof( buf ) );
		i = atoi( buf );
	}
	if ( i < 16384 ) {
		trap_Cvar_Set( "r_maxpolys", "16384" );
		trap_Cvar_Set( "r_maxpolyverts", "65536" );
		CG_Printf( S_COLOR_YELLOW "Map Creator: r_maxpolys raised; it takes effect after vid_restart\n" );
	}
}

void CG_MC_ConfigStringModified( int num ) {
	if ( num == CS_MC_INFO ) {
		CG_MC_ParseInfo();
	} else if ( num == CS_MC_SPAWNS ) {
		CG_MC_ParseSpawns();
	} else if ( num >= CS_MC_BLOCKS && num < CS_MC_END ) {
		CG_MC_ParseChunk( num - CS_MC_BLOCKS );
	}
}

void CG_MC_Message( const char *msg ) {
	Q_strncpyz( cmc.msg, msg, sizeof( cmc.msg ) );
	cmc.msgTime = cg.time;
}

/*
==================
Rebuild the packed block list, hidden faces and texture order
==================
*/
static void CG_MC_Rebuild( void ) {
	int			c, i, j, a, u, v, f;
	mcBlock_t	*A, *B;

	cmc.dirty = qfalse;
	cmc.numBlocks = 0;
	for ( c = 0 ; c < MC_NUM_CHUNKS ; c++ ) {
		for ( i = 0 ; i < cmc.chunkCount[c] ; i++ ) {
			cmc.blocks[cmc.numBlocks++] = cmc.chunkBlocks[c * MC_CHUNK_BLOCKS + i];
		}
	}

	// a face is hidden when another block covers all of it
	for ( i = 0 ; i < cmc.numBlocks ; i++ ) {
		A = &cmc.blocks[i];
		cmc.hidden[i] = 0;
		for ( j = 0 ; j < cmc.numBlocks ; j++ ) {
			B = &cmc.blocks[j];
			if ( i == j || B->origin[0] > A->origin[0] + A->size[0] || B->origin[0] + B->size[0] < A->origin[0]
				|| B->origin[1] > A->origin[1] + A->size[1] || B->origin[1] + B->size[1] < A->origin[1]
				|| B->origin[2] > A->origin[2] + A->size[2] || B->origin[2] + B->size[2] < A->origin[2] ) {
				continue;
			}
			for ( f = 0 ; f < 6 ; f++ ) {
				a = f >> 1;
				u = ( a + 1 ) % 3;
				v = ( a + 2 ) % 3;
				if ( f & 1 ) {
					if ( B->origin[a] + B->size[a] != A->origin[a] ) {
						continue;
					}
				} else if ( B->origin[a] != A->origin[a] + A->size[a] ) {
					continue;
				}
				if ( B->origin[u] <= A->origin[u] && B->origin[u] + B->size[u] >= A->origin[u] + A->size[u]
					&& B->origin[v] <= A->origin[v] && B->origin[v] + B->size[v] >= A->origin[v] + A->size[v] ) {
					cmc.hidden[i] |= 1 << f;
				}
			}
		}
	}

	// draw order: grouped by texture
	memset( cmc.texCount, 0, sizeof( cmc.texCount ) );
	for ( i = 0 ; i < cmc.numBlocks ; i++ ) {
		cmc.texCount[cmc.blocks[i].tex]++;
	}
	for ( c = 0, j = 0 ; c < mcNumTextures ; c++ ) {
		cmc.texStart[c] = j;
		j += cmc.texCount[c];
		cmc.texCount[c] = 0;
	}
	for ( i = 0 ; i < cmc.numBlocks ; i++ ) {
		c = cmc.blocks[i].tex;
		cmc.texOrder[cmc.texStart[c] + cmc.texCount[c]++] = i;
	}
}

/*
==================
Collision (called from CG_Trace / CG_PointContents)
==================
*/
void CG_MC_Trace( trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int mask ) {
	if ( cmc.dirty ) {
		CG_MC_Rebuild();
	}
	BG_MC_Trace( tr, start, mins, maxs, end, mask, cmc.blocks, cmc.numBlocks );
}

int CG_MC_PointContents( const vec3_t point ) {
	if ( cmc.dirty ) {
		CG_MC_Rebuild();
	}
	if ( cmc.numBlocks && BG_MC_PointBlock( point, cmc.blocks, cmc.numBlocks ) >= 0 ) {
		return CONTENTS_SOLID;
	}
	return 0;
}

/*
==================
Drawing
==================
*/
static vec3_t	mcFrustum[4];
static float	mcFrustumDist[4];

static void CG_MC_SetupFrustum( void ) {
	float	xs, xc, ang;
	int		i;

	ang = cg.refdef.fov_x / 180 * M_PI * 0.5f;
	xs = sin( ang );
	xc = cos( ang );
	VectorScale( cg.refdef.viewaxis[0], xs, mcFrustum[0] );
	VectorMA( mcFrustum[0], xc, cg.refdef.viewaxis[1], mcFrustum[0] );
	VectorScale( cg.refdef.viewaxis[0], xs, mcFrustum[1] );
	VectorMA( mcFrustum[1], -xc, cg.refdef.viewaxis[1], mcFrustum[1] );

	ang = cg.refdef.fov_y / 180 * M_PI * 0.5f;
	xs = sin( ang );
	xc = cos( ang );
	VectorScale( cg.refdef.viewaxis[0], xs, mcFrustum[2] );
	VectorMA( mcFrustum[2], xc, cg.refdef.viewaxis[2], mcFrustum[2] );
	VectorScale( cg.refdef.viewaxis[0], xs, mcFrustum[3] );
	VectorMA( mcFrustum[3], -xc, cg.refdef.viewaxis[2], mcFrustum[3] );

	for ( i = 0 ; i < 4 ; i++ ) {
		mcFrustumDist[i] = DotProduct( cg.refdef.vieworg, mcFrustum[i] );
	}
}

static qboolean CG_MC_BoxVisible( const vec3_t mins, const vec3_t maxs ) {
	int		i, j;
	vec3_t	p;

	for ( i = 0 ; i < 4 ; i++ ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			p[j] = mcFrustum[i][j] >= 0 ? maxs[j] : mins[j];
		}
		if ( DotProduct( p, mcFrustum[i] ) < mcFrustumDist[i] ) {
			return qfalse;
		}
	}
	return qtrue;
}

// the 4 corners of face f of a box, and world aligned texture coordinates
static void CG_MC_Face( polyVert_t *v, const vec3_t mins, const vec3_t maxs, int f, float repeat,
						const byte *rgba, float offset ) {
	int		a, u, w, i;
	float	c;
	static const float corner[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

	a = f >> 1;
	if ( a == 0 ) {
		u = 1; w = 2;
	} else if ( a == 1 ) {
		u = 0; w = 2;
	} else {
		u = 0; w = 1;
	}
	c = ( f & 1 ) ? mins[a] - offset : maxs[a] + offset;
	for ( i = 0 ; i < 4 ; i++ ) {
		v[i].xyz[a] = c;
		v[i].xyz[u] = corner[i][0] ? maxs[u] : mins[u];
		v[i].xyz[w] = corner[i][1] ? maxs[w] : mins[w];
		v[i].st[0] = v[i].xyz[u] / repeat;
		v[i].st[1] = -v[i].xyz[w] / repeat;
		v[i].modulate[0] = rgba[0];
		v[i].modulate[1] = rgba[1];
		v[i].modulate[2] = rgba[2];
		v[i].modulate[3] = rgba[3];
	}
}

static qboolean CG_MC_FaceTowardsView( const vec3_t mins, const vec3_t maxs, int f ) {
	int		a;

	a = f >> 1;
	if ( f & 1 ) {
		return cg.refdef.vieworg[a] < mins[a];
	}
	return cg.refdef.vieworg[a] > maxs[a];
}

static void CG_MC_DrawBlocks( void ) {
	int			t, k, i, f, c, numVerts, numPad, numBounce;
	mcBlock_t	*b;
	byte		rgba[4];
	const float	*tint, *ktint;
	static const byte white[4] = { 255, 255, 255, 255 };

	CG_MC_SetupFrustum();
	numPad = numBounce = 0;
	for ( t = 0 ; t < mcNumTextures ; t++ ) {
		numVerts = 0;
		for ( k = 0 ; k < cmc.texCount[t] ; k++ ) {
			i = cmc.texOrder[cmc.texStart[t] + k];
			b = &cmc.blocks[i];
			if ( !CG_MC_BoxVisible( b->mins, b->maxs ) ) {
				continue;
			}
			tint = mcTextures[t].tint;
			ktint = mcKinds[b->kind].tint;
			for ( f = 0 ; f < 6 ; f++ ) {
				if ( ( cmc.hidden[i] & ( 1 << f ) ) || !CG_MC_FaceTowardsView( b->mins, b->maxs, f ) ) {
					continue;
				}
				if ( numVerts + 4 > MC_MAX_FACE_VERTS ) {
					break;
				}
				for ( c = 0 ; c < 3 ; c++ ) {
					rgba[c] = (byte)( 255 * tint[c] * ktint[c] * mcFaceShade[f] );
				}
				rgba[3] = 255;
				CG_MC_Face( &mcVerts[numVerts], b->mins, b->maxs, f, mcTextures[t].repeat, rgba, 0 );
				numVerts += 4;

				// jump pads and no-fall-damage pads glow on top
				if ( f == 4 && b->kind >= MC_KIND_PAD_LOW && numPad < MC_MAX_BLOCKS ) {
					CG_MC_Face( &mcOverlayVerts[0][numPad * 4], b->mins, b->maxs, f, 64, white, 0.5f );
					numPad++;
				} else if ( f == 4 && b->kind == MC_KIND_BOUNCE && numBounce < MC_MAX_BLOCKS ) {
					CG_MC_Face( &mcOverlayVerts[1][numBounce * 4], b->mins, b->maxs, f, 128, white, 0.5f );
					numBounce++;
				}
			}
		}
		if ( numVerts ) {
			trap_R_AddPolysToScene( cmc.texShaders[t], 4, mcVerts, numVerts / 4 );
		}
	}
	if ( numPad ) {
		trap_R_AddPolysToScene( cmc.padShader, 4, mcOverlayVerts[0], numPad );
	}
	if ( numBounce ) {
		trap_R_AddPolysToScene( cmc.bounceShader, 4, mcOverlayVerts[1], numBounce );
	}
}

// see-through box (ghost of the next block, target highlight, spawn points)
static void CG_MC_DrawBox( const vec3_t mins, const vec3_t maxs, float grow, const byte *rgba ) {
	polyVert_t	v[24];
	vec3_t		lo, hi;
	int			f;

	VectorSet( lo, mins[0] - grow, mins[1] - grow, mins[2] - grow );
	VectorSet( hi, maxs[0] + grow, maxs[1] + grow, maxs[2] + grow );
	for ( f = 0 ; f < 6 ; f++ ) {
		CG_MC_Face( &v[f * 4], lo, hi, f, 64, rgba, 0 );
	}
	trap_R_AddPolysToScene( cmc.ghostShader, 4, v, 6 );
}

static void CG_MC_DrawSpawns( void ) {
	int		i;
	vec3_t	mins, maxs, dir, p;
	static const byte green[4] = { 60, 255, 90, 70 };
	static const byte arrow[4] = { 60, 255, 90, 160 };

	for ( i = 0 ; i < cmc.numSpawns ; i++ ) {
		VectorAdd( cmc.spawns[i], mcSpawnMins, mins );
		VectorAdd( cmc.spawns[i], mcSpawnMaxs, maxs );
		if ( cg.refdef.vieworg[0] > mins[0] - 8 && cg.refdef.vieworg[0] < maxs[0] + 8
			&& cg.refdef.vieworg[1] > mins[1] - 8 && cg.refdef.vieworg[1] < maxs[1] + 8
			&& cg.refdef.vieworg[2] > mins[2] - 8 && cg.refdef.vieworg[2] < maxs[2] + 8 ) {
			continue;	// standing in it: it would tint the whole view
		}
		CG_MC_DrawBox( mins, maxs, 0, green );
		// a small cube in front shows which way players face
		dir[0] = cos( DEG2RAD( cmc.spawnYaw[i] ) );
		dir[1] = sin( DEG2RAD( cmc.spawnYaw[i] ) );
		dir[2] = 0;
		VectorMA( cmc.spawns[i], 26, dir, p );
		p[2] += 20;
		VectorSet( mins, p[0] - 5, p[1] - 5, p[2] - 5 );
		VectorSet( maxs, p[0] + 5, p[1] + 5, p[2] + 5 );
		CG_MC_DrawBox( mins, maxs, 0, arrow );
	}
}

/*
==================
Aiming and placing
==================
*/
static qboolean CG_MC_Creative( void ) {
	return cmc.active && cmc.edit && cg.snap && cg.snap->ps.clientNum == cg.clientNum
		&& ( cg.predictedPlayerState.stats[STAT_MC] & MC_CREATIVE )
		&& cg.predictedPlayerState.pm_type == PM_NORMAL;
}

static void CG_MC_CurrentSlot( mcSlot_t *slot ) {
	int		n;

	n = cmc.cur.integer;
	if ( n < 1 || n > MC_NUM_SLOTS ) {
		n = 1;
	}
	BG_MC_ParseSlot( cmc.slots[n - 1].string, slot );
}

static void CG_MC_SetCurrentSlot( const mcSlot_t *slot ) {
	char	buf[MAX_STRING_CHARS];
	int		n;

	n = cmc.cur.integer;
	if ( n < 1 || n > MC_NUM_SLOTS ) {
		n = 1;
	}
	BG_MC_SlotString( slot, buf, sizeof( buf ) );
	trap_Cvar_Set( va( "mc_slot%i", n ), buf );
	trap_Cvar_Update( &cmc.slots[n - 1] );
}

// ray against a box: fraction or 2 if missed
static float CG_MC_RayBox( const vec3_t start, const vec3_t end, const vec3_t mins, const vec3_t maxs ) {
	mcBlock_t	b;
	float		frac;
	vec3_t		normal;

	VectorCopy( mins, b.mins );
	VectorCopy( maxs, b.maxs );
	if ( BG_MC_RayBlock( start, end, &b, 1, &frac, normal ) < 0 ) {
		return 2;
	}
	return frac;
}

static int CG_MC_Snap( float v, int step ) {
	return (int)floor( v / step ) * step;
}

static int CG_MC_Round8( float v ) {
	return (int)floor( v / MC_GRID + 0.5f ) * MC_GRID;
}

// why the ghost block can't be placed, or NULL
static const char *CG_MC_BlockProblem( const mcBlock_t *b ) {
	int			i;
	vec3_t		mins, maxs;
	centity_t	*cent;

	if ( !BG_MC_ValidBlock( b ) ) {
		return "That's outside the building area";
	}
	if ( cmc.numBlocks >= MC_MAX_BLOCKS ) {
		return "Block limit reached";
	}
	for ( i = 0 ; i < cmc.numBlocks ; i++ ) {
		if ( BG_MC_BlocksOverlap( b, &cmc.blocks[i] ) ) {
			return "Another block is in the way";
		}
	}
	VectorAdd( cg.predictedPlayerState.origin, mcPlayerMins, mins );
	VectorAdd( cg.predictedPlayerState.origin, mcPlayerMaxs, maxs );
	if ( BG_MC_BoxOverlapsBlock( mins, maxs, b ) ) {
		return "You're in the way";
	}
	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[cg.snap->entities[i].number];
		if ( cent->currentState.eType != ET_PLAYER || cent->currentState.number == cg.clientNum
			|| ( cent->currentState.eFlags & EF_DEAD ) ) {
			continue;
		}
		VectorAdd( cent->lerpOrigin, mcPlayerMins, mins );
		VectorAdd( cent->lerpOrigin, mcPlayerMaxs, maxs );
		if ( BG_MC_BoxOverlapsBlock( mins, maxs, b ) ) {
			return "A player is in the way";
		}
	}
	return NULL;
}

static qboolean CG_MC_InArea( const vec3_t p ) {
	return p[0] >= MC_MIN_XY && p[0] <= MC_MAX_XY && p[1] >= MC_MIN_XY && p[1] <= MC_MAX_XY
		&& p[2] >= MC_MIN_Z && p[2] <= MC_MAX_Z;
}

static void CG_MC_Aim( void ) {
	vec3_t		start, end, normal, hit, mins, maxs, center;
	float		frac, f, dist;
	int			i, num, a, u, step, maxSize;
	centity_t	*cent;
	mcBlock_t	*t;
	mcSlot_t	slot;

	cmc.targetType = MC_TARGET_NONE;
	cmc.hasGhost = qfalse;
	cmc.ghostOk = qfalse;
	cmc.ghostWhy = NULL;

	VectorCopy( cg.refdef.vieworg, start );
	VectorMA( start, MC_REACH, cg.refdef.viewaxis[0], end );

	// blocks
	frac = 1;
	num = BG_MC_RayBlock( start, end, cmc.blocks, cmc.numBlocks, &frac, normal );
	if ( num >= 0 ) {
		cmc.targetType = MC_TARGET_BLOCK;
		cmc.targetNum = num;
		VectorCopy( cmc.blocks[num].mins, cmc.targetMins );
		VectorCopy( cmc.blocks[num].maxs, cmc.targetMaxs );
	}
	// items
	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[cg.snap->entities[i].number];
		if ( cent->currentState.eType != ET_ITEM || ( cent->currentState.eFlags & EF_NODRAW )
			|| cent->currentState.modelindex2 ) {		// modelindex2: dropped, not placed
			continue;
		}
		VectorAdd( cent->lerpOrigin, mcItemMins, mins );
		VectorAdd( cent->lerpOrigin, mcItemMaxs, maxs );
		f = CG_MC_RayBox( start, end, mins, maxs );
		if ( f < frac ) {
			frac = f;
			cmc.targetType = MC_TARGET_ITEM;
			cmc.targetNum = cent->currentState.number;
			VectorCopy( mins, cmc.targetMins );
			VectorCopy( maxs, cmc.targetMaxs );
		}
	}
	// spawn points
	for ( i = 0 ; i < cmc.numSpawns ; i++ ) {
		VectorAdd( cmc.spawns[i], mcSpawnMins, mins );
		VectorAdd( cmc.spawns[i], mcSpawnMaxs, maxs );
		f = CG_MC_RayBox( start, end, mins, maxs );
		if ( f < frac ) {
			frac = f;
			cmc.targetType = MC_TARGET_SPAWN;
			cmc.targetNum = i;
			VectorCopy( mins, cmc.targetMins );
			VectorCopy( maxs, cmc.targetMaxs );
		}
	}

	CG_MC_CurrentSlot( &slot );
	if ( slot.type == MC_SLOT_EMPTY ) {
		return;
	}
	cmc.hasGhost = qtrue;
	VectorMA( start, frac * MC_REACH, cg.refdef.viewaxis[0], hit );

	if ( slot.type == MC_SLOT_BLOCK ) {
		mcBlock_t	*g = &cmc.ghostBlock;

		memset( g, 0, sizeof( *g ) );
		g->tex = slot.tex;
		g->kind = slot.kind;
		VectorCopy( slot.size, g->size );
		maxSize = g->size[0];
		if ( g->size[1] > maxSize ) {
			maxSize = g->size[1];
		}
		if ( g->size[2] > maxSize ) {
			maxSize = g->size[2];
		}

		if ( cmc.targetType == MC_TARGET_BLOCK ) {
			// against the face we're looking at, lined up with that block
			t = &cmc.blocks[cmc.targetNum];
			for ( a = 0 ; a < 3 && !normal[a] ; a++ ) {
			}
			if ( a == 3 ) {
				a = 2;
			}
			g->origin[a] = normal[a] > 0 ? t->origin[a] + t->size[a] : t->origin[a] - g->size[a];
			for ( u = 0 ; u < 3 ; u++ ) {
				if ( u == a ) {
					continue;
				}
				if ( cmc.fine.integer ) {
					g->origin[u] = CG_MC_Round8( hit[u] - g->size[u] * 0.5f );
				} else {
					step = g->size[u];
					g->origin[u] = t->origin[u] + CG_MC_Snap( hit[u] - t->origin[u], step );
				}
			}
		} else {
			// in the air in front of you, on a world grid
			dist = MC_AIR_DIST + maxSize * 0.5f;
			if ( dist > 600 ) {
				dist = 600;
			}
			if ( cmc.targetType != MC_TARGET_NONE && frac * MC_REACH < dist ) {
				dist = frac * MC_REACH;
			}
			VectorMA( start, dist, cg.refdef.viewaxis[0], center );
			for ( u = 0 ; u < 3 ; u++ ) {
				if ( cmc.fine.integer ) {
					g->origin[u] = CG_MC_Round8( center[u] - g->size[u] * 0.5f );
				} else {
					step = g->size[u] < 64 ? g->size[u] : 64;
					g->origin[u] = CG_MC_Snap( center[u] - g->size[u] * 0.5f + step * 0.5f, step );
				}
			}
		}
		BG_MC_SetBounds( g );
		cmc.ghostWhy = CG_MC_BlockProblem( g );
		cmc.ghostOk = !cmc.ghostWhy;
		return;
	}

	// items and spawn points: on the surface we're looking at, or in the air
	if ( cmc.targetType == MC_TARGET_BLOCK ) {
		if ( normal[2] > 0.5f ) {
			VectorSet( cmc.ghostOrigin, CG_MC_Round8( hit[0] ), CG_MC_Round8( hit[1] ),
				hit[2] + ( slot.type == MC_SLOT_SPAWN ? 25 : 16 ) );
		} else {
			for ( u = 0 ; u < 3 ; u++ ) {
				cmc.ghostOrigin[u] = CG_MC_Round8( hit[u] + normal[u] * 24 );
			}
		}
	} else {
		dist = 128;
		if ( cmc.targetType != MC_TARGET_NONE && frac * MC_REACH < dist + 32 ) {
			dist = frac * MC_REACH - 32;
		}
		VectorMA( start, dist, cg.refdef.viewaxis[0], center );
		for ( u = 0 ; u < 3 ; u++ ) {
			cmc.ghostOrigin[u] = CG_MC_Round8( center[u] );
		}
	}
	for ( u = 0 ; u < 3 ; u++ ) {
		cmc.ghostOrigin[u] = (int)cmc.ghostOrigin[u];
	}
	cmc.ghostYaw = (int)( floor( AngleNormalize360( cg.refdefViewAngles[YAW] ) / 45 + 0.5f ) * 45 ) % 360;

	if ( !CG_MC_InArea( cmc.ghostOrigin ) ) {
		cmc.ghostWhy = "That's outside the building area";
	} else if ( slot.type == MC_SLOT_SPAWN ) {
		VectorAdd( cmc.ghostOrigin, mcSpawnMins, mins );
		VectorAdd( cmc.ghostOrigin, mcSpawnMaxs, maxs );
		for ( i = 0 ; i < cmc.numBlocks ; i++ ) {
			if ( BG_MC_BoxOverlapsBlock( mins, maxs, &cmc.blocks[i] ) ) {
				cmc.ghostWhy = "A block is in the way";
				break;
			}
		}
	} else if ( BG_MC_PointBlock( cmc.ghostOrigin, cmc.blocks, cmc.numBlocks ) >= 0 ) {
		cmc.ghostWhy = "A block is in the way";
	}
	cmc.ghostOk = !cmc.ghostWhy;
}

static void CG_MC_Place( void ) {
	mcSlot_t	slot;
	mcBlock_t	*g;

	if ( !cmc.hasGhost ) {
		return;
	}
	if ( !cmc.ghostOk ) {
		if ( cmc.ghostWhy ) {
			CG_MC_Message( cmc.ghostWhy );
		}
		return;
	}
	CG_MC_CurrentSlot( &slot );
	g = &cmc.ghostBlock;
	if ( slot.type == MC_SLOT_BLOCK ) {
		trap_SendClientCommand( va( "mc_place b %s %s %i %i %i %i %i %i", mcTextures[g->tex].key, mcKinds[g->kind].key,
			g->origin[0], g->origin[1], g->origin[2], g->size[0], g->size[1], g->size[2] ) );
	} else if ( slot.type == MC_SLOT_ITEM ) {
		trap_SendClientCommand( va( "mc_place i %s %i %i %i", bg_itemlist[slot.item].classname,
			(int)cmc.ghostOrigin[0], (int)cmc.ghostOrigin[1], (int)cmc.ghostOrigin[2] ) );
	} else if ( slot.type == MC_SLOT_SPAWN ) {
		trap_SendClientCommand( va( "mc_place s %i %i %i %i", (int)cmc.ghostOrigin[0],
			(int)cmc.ghostOrigin[1], (int)cmc.ghostOrigin[2], cmc.ghostYaw ) );
	}
	trap_S_StartLocalSound( cgs.media.talkSound, CHAN_LOCAL_SOUND );
}

static void CG_MC_Remove( void ) {
	mcBlock_t	*b;

	switch ( cmc.targetType ) {
	case MC_TARGET_BLOCK:
		b = &cmc.blocks[cmc.targetNum];
		trap_SendClientCommand( va( "mc_del b %i %i %i %i %i %i", b->origin[0], b->origin[1], b->origin[2],
			b->size[0], b->size[1], b->size[2] ) );
		break;
	case MC_TARGET_ITEM:
		trap_SendClientCommand( va( "mc_del i %i", cmc.targetNum ) );
		break;
	case MC_TARGET_SPAWN:
		trap_SendClientCommand( va( "mc_del s %i %i %i", (int)cmc.spawns[cmc.targetNum][0],
			(int)cmc.spawns[cmc.targetNum][1], (int)cmc.spawns[cmc.targetNum][2] ) );
		break;
	default:
		return;
	}
	trap_S_StartLocalSound( cgs.media.selectSound, CHAN_LOCAL_SOUND );
}

// middle mouse: put what you're looking at into the selected slot
static void CG_MC_Pick( void ) {
	mcSlot_t	slot;
	mcBlock_t	*b;

	memset( &slot, 0, sizeof( slot ) );
	switch ( cmc.targetType ) {
	case MC_TARGET_BLOCK:
		b = &cmc.blocks[cmc.targetNum];
		slot.type = MC_SLOT_BLOCK;
		slot.tex = b->tex;
		slot.kind = b->kind;
		VectorCopy( b->size, slot.size );
		break;
	case MC_TARGET_ITEM:
		slot.type = MC_SLOT_ITEM;
		slot.item = cg_entities[cmc.targetNum].currentState.modelindex;
		break;
	case MC_TARGET_SPAWN:
		slot.type = MC_SLOT_SPAWN;
		break;
	default:
		return;
	}
	CG_MC_SetCurrentSlot( &slot );
}

// placing uses the attack button (whatever key fires), read from the usercmds
// so even a click shorter than a frame counts
static void CG_MC_ReadAttack( void ) {
	usercmd_t	cmd;
	int			cur, n;

	cmc.attackPressed = qfalse;
	cur = trap_GetCurrentCmdNumber();
	n = cmc.lastCmd + 1;
	if ( n < cur - MC_CMD_BACKUP + 2 ) {
		n = cur - MC_CMD_BACKUP + 2;
	}
	for ( ; n <= cur ; n++ ) {
		if ( !trap_GetUserCmd( n, &cmd ) ) {
			continue;
		}
		if ( ( cmd.buttons & BUTTON_ATTACK ) && !cmc.attackHeld ) {
			cmc.attackPressed = qtrue;
		}
		cmc.attackHeld = ( cmd.buttons & BUTTON_ATTACK ) != 0;
	}
	cmc.lastCmd = cur;
}

static qboolean CG_MC_KeyPressed( int k, qboolean repeat ) {
	qboolean	down, fire;

	if ( k == MC_KEY_PLACE ) {
		down = cmc.attackHeld || cmc.attackPressed;
	} else {
		down = trap_Key_IsDown( mcKeyCodes[k] );
	}
	fire = qfalse;
	if ( ( k == MC_KEY_PLACE && cmc.attackPressed ) || ( down && !cmc.keyDown[k] ) ) {
		fire = qtrue;
		cmc.keyRepeat[k] = cg.time + 350;
	} else if ( down && repeat && cg.time >= cmc.keyRepeat[k] ) {
		fire = qtrue;
		cmc.keyRepeat[k] = cg.time + 150;
	}
	cmc.keyDown[k] = down;
	return fire;
}

static void CG_MC_Input( void ) {
	int			k;
	mcSlot_t	slot;

	CG_MC_ReadAttack();

	// typing in the console / chat or using a menu: keys must come up first
	if ( trap_Key_GetCatcher() || cg.showScores ) {
		for ( k = 0 ; k < MC_NUM_KEYS ; k++ ) {
			cmc.keyDown[k] = qtrue;
		}
		cmc.attackPressed = qfalse;
		return;
	}

	if ( !CG_MC_Creative() ) {
		// test playing: only P (back to building) does something
		for ( k = 0 ; k < MC_NUM_KEYS ; k++ ) {
			if ( k == MC_KEY_MODE ) {
				if ( CG_MC_KeyPressed( k, qfalse ) && cmc.edit && cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR ) {
					trap_SendClientCommand( "mc_mode" );
				}
			} else {
				cmc.keyDown[k] = trap_Key_IsDown( mcKeyCodes[k] );
			}
		}
		return;
	}

	if ( CG_MC_KeyPressed( MC_KEY_PLACE, qtrue ) ) {
		CG_MC_Place();
	}
	if ( CG_MC_KeyPressed( MC_KEY_REMOVE, qtrue ) ) {
		CG_MC_Remove();
	}
	if ( CG_MC_KeyPressed( MC_KEY_PICK, qfalse ) ) {
		CG_MC_Pick();
	}
	if ( CG_MC_KeyPressed( MC_KEY_INVENTORY, qfalse ) ) {
		trap_SendConsoleCommand( "mc_inventory\n" );
	}
	if ( CG_MC_KeyPressed( MC_KEY_ROTATE, qfalse ) ) {
		CG_MC_CurrentSlot( &slot );
		if ( slot.type == MC_SLOT_BLOCK ) {
			k = slot.size[0];
			slot.size[0] = slot.size[1];
			slot.size[1] = k;
			CG_MC_SetCurrentSlot( &slot );
		}
	}
	if ( CG_MC_KeyPressed( MC_KEY_UNDO, qtrue ) ) {
		trap_SendClientCommand( "mc_undo" );
	}
	if ( CG_MC_KeyPressed( MC_KEY_FINE, qfalse ) ) {
		trap_Cvar_Set( "mc_fine", cmc.fine.integer ? "0" : "1" );
		CG_MC_Message( cmc.fine.integer ? "Lined up with blocks" : "Fine placement (8 unit grid)" );
	}
	if ( CG_MC_KeyPressed( MC_KEY_FLY, qfalse ) ) {
		trap_SendClientCommand( "mc_fly" );
	}
	if ( CG_MC_KeyPressed( MC_KEY_MODE, qfalse ) ) {
		trap_SendClientCommand( "mc_mode" );
	}
}

/*
==================
CG_MC_AddToScene

Every frame, after the view is set up.
==================
*/
void CG_MC_AddToScene( void ) {
	int		i;
	static const byte ghostOk[4] = { 120, 255, 140, 60 };
	static const byte ghostBad[4] = { 255, 60, 60, 60 };
	static const byte target[4] = { 255, 255, 255, 45 };
	static const byte itemOk[4] = { 255, 220, 60, 70 };
	vec3_t	mins, maxs;
	mcSlot_t slot;

	for ( i = 0 ; i < MC_NUM_SLOTS ; i++ ) {
		trap_Cvar_Update( &cmc.slots[i] );
	}
	trap_Cvar_Update( &cmc.cur );
	trap_Cvar_Update( &cmc.fine );

	if ( !cmc.active ) {
		return;
	}
	if ( cmc.dirty ) {
		CG_MC_Rebuild();
	}
	CG_MC_DrawBlocks();
	if ( !cmc.edit ) {
		return;
	}
	CG_MC_DrawSpawns();

	if ( !cg.snap ) {
		return;
	}
	CG_MC_Input();
	if ( !CG_MC_Creative() ) {
		return;
	}
	CG_MC_Aim();

	if ( cmc.targetType != MC_TARGET_NONE ) {
		CG_MC_DrawBox( cmc.targetMins, cmc.targetMaxs, 0.6f, target );
	}
	if ( cmc.hasGhost ) {
		CG_MC_CurrentSlot( &slot );
		if ( slot.type == MC_SLOT_BLOCK ) {
			CG_MC_DrawBox( cmc.ghostBlock.mins, cmc.ghostBlock.maxs, 0.3f, cmc.ghostOk ? ghostOk : ghostBad );
		} else {
			if ( slot.type == MC_SLOT_SPAWN ) {
				VectorAdd( cmc.ghostOrigin, mcSpawnMins, mins );
				VectorAdd( cmc.ghostOrigin, mcSpawnMaxs, maxs );
			} else {
				VectorAdd( cmc.ghostOrigin, mcItemMins, mins );
				VectorAdd( cmc.ghostOrigin, mcItemMaxs, maxs );
			}
			CG_MC_DrawBox( mins, maxs, 0, cmc.ghostOk ? ( slot.type == MC_SLOT_SPAWN ? ghostOk : itemOk ) : ghostBad );
		}
	}
}

/*
==================
Hotbar slots: mouse wheel and number keys (from CG_NextWeapon_f etc.)
==================
*/
qboolean CG_MC_Scroll( int dir ) {
	mcSlot_t	slot;
	int			n;

	if ( !CG_MC_Creative() ) {
		return qfalse;
	}
	if ( trap_Key_IsDown( K_SHIFT ) ) {
		// shift + wheel: taller / shorter block (wheel up = taller)
		CG_MC_CurrentSlot( &slot );
		if ( slot.type == MC_SLOT_BLOCK ) {
			slot.size[2] = BG_MC_NextSize( slot.size[2], -dir );
			CG_MC_SetCurrentSlot( &slot );
		}
		return qtrue;
	}
	n = cmc.cur.integer + dir;
	if ( n < 1 ) {
		n = MC_NUM_SLOTS;
	} else if ( n > MC_NUM_SLOTS ) {
		n = 1;
	}
	trap_Cvar_Set( "mc_cur", va( "%i", n ) );
	trap_Cvar_Update( &cmc.cur );
	return qtrue;
}

qboolean CG_MC_SelectSlot( int n ) {
	if ( !CG_MC_Creative() ) {
		return qfalse;
	}
	if ( n >= 1 && n <= MC_NUM_SLOTS ) {
		trap_Cvar_Set( "mc_cur", va( "%i", n ) );
		trap_Cvar_Update( &cmc.cur );
	}
	return qtrue;
}

qboolean CG_MC_IsCreative( void ) {
	return CG_MC_Creative();
}

/*
==================
CG_MC_Draw2D: hotbar, help and messages
==================
*/
#define HOTBAR_SIZE		40
#define HOTBAR_GAP		4
#define HOTBAR_Y		384

static void CG_MC_DrawSlotIcon( const mcSlot_t *slot, float x, float y, float size ) {
	vec4_t		color;
	int			i;
	const char	*tag;

	switch ( slot->type ) {
	case MC_SLOT_BLOCK:
		for ( i = 0 ; i < 3 ; i++ ) {
			color[i] = mcTextures[slot->tex].tint[i] * mcKinds[slot->kind].tint[i];
		}
		color[3] = 1;
		trap_R_SetColor( color );
		CG_DrawPic( x, y, size, size, cmc.texShaders[slot->tex] );
		trap_R_SetColor( NULL );
		tag = NULL;
		if ( slot->kind == MC_KIND_ICE ) {
			tag = "ICE";
		} else if ( slot->kind == MC_KIND_BOUNCE ) {
			tag = "SOFT";
		} else if ( slot->kind >= MC_KIND_PAD_LOW ) {
			tag = "JUMP";
		}
		if ( tag ) {
			CG_DrawStringExt( x + 1, y + size - 9, tag, colorWhite, qtrue, qtrue, 6, 8, 0 );
		}
		break;
	case MC_SLOT_ITEM:
		if ( cg_items[slot->item].icon ) {
			CG_DrawPic( x, y, size, size, cg_items[slot->item].icon );
		} else {
			CG_DrawPic( x, y, size, size, trap_R_RegisterShaderNoMip( bg_itemlist[slot->item].icon ) );
		}
		break;
	case MC_SLOT_SPAWN:
		if ( cgs.clientinfo[cg.clientNum].modelIcon ) {
			CG_DrawPic( x, y, size, size, cgs.clientinfo[cg.clientNum].modelIcon );
		}
		CG_DrawStringExt( x + 1, y + size - 9, "SPAWN", colorGreen, qtrue, qtrue, 6, 8, 0 );
		break;
	default:
		break;
	}
}

void CG_MC_Draw2D( void ) {
	int			i, x, cur, w;
	mcSlot_t	slot;
	char		label[128];
	vec4_t		back = { 0, 0, 0, 0.45f };
	vec4_t		frame = { 0.5f, 0.5f, 0.5f, 0.8f };
	vec4_t		sel = { 1, 0.85f, 0.2f, 1 };
	vec4_t		help = { 0.85f, 0.85f, 0.85f, 0.9f };
	vec4_t		msgColor = { 1, 1, 0.6f, 1 };
	float		fade;

	if ( !cmc.active || ( trap_Key_GetCatcher() & KEYCATCH_UI ) ) {
		return;		// (the inventory menu is open)
	}

	// messages from the server or the editor
	if ( cmc.msg[0] && cg.time - cmc.msgTime < 2500 ) {
		fade = 1.0f - ( cg.time - cmc.msgTime - 1800 ) / 700.0f;
		msgColor[3] = fade > 1 ? 1 : fade;
		w = CG_DrawStrlen( cmc.msg ) * SMALLCHAR_WIDTH;
		CG_DrawStringExt( 320 - w / 2, HOTBAR_Y - 44, cmc.msg, msgColor, qfalse, qtrue,
			SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
	}

	if ( !cmc.edit ) {
		return;
	}

	if ( !CG_MC_Creative() ) {
		if ( cg.snap && cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR ) {
			CG_DrawStringExt( 8, 8, "TEST PLAY - press P to go back to building", help, qfalse, qtrue,
				SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		}
		return;
	}

	// info and help, top left
	CG_DrawStringExt( 8, 8, va( "MAP CREATOR: ^3%s^7   blocks %i/%i",
		cmc.name, cmc.numBlocks, MC_MAX_BLOCKS ), help, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
	CG_DrawStringExt( 8, 28, "Left click: place   Right click: remove   Middle click: copy   E: inventory",
		help, qfalse, qtrue, 6, 10, 0 );
	CG_DrawStringExt( 8, 40, va( "Wheel/1-9: slot   Shift+wheel: height   R: rotate   Z: undo   X: grid (%s)",
		cmc.fine.integer ? "fine" : "blocks" ), help, qfalse, qtrue, 6, 10, 0 );
	CG_DrawStringExt( 8, 52, va( "F or double jump: fly (%s)   P: test play",
		( cg.predictedPlayerState.stats[STAT_MC] & MC_FLYING ) ? "on" : "off" ), help, qfalse, qtrue, 6, 10, 0 );

	// hotbar
	cur = cmc.cur.integer;
	if ( cur < 1 || cur > MC_NUM_SLOTS ) {
		cur = 1;
	}
	x = 320 - ( MC_NUM_SLOTS * ( HOTBAR_SIZE + HOTBAR_GAP ) - HOTBAR_GAP ) / 2;
	for ( i = 0 ; i < MC_NUM_SLOTS ; i++, x += HOTBAR_SIZE + HOTBAR_GAP ) {
		BG_MC_ParseSlot( cmc.slots[i].string, &slot );
		CG_FillRect( x, HOTBAR_Y, HOTBAR_SIZE, HOTBAR_SIZE, back );
		CG_MC_DrawSlotIcon( &slot, x + 4, HOTBAR_Y + 4, HOTBAR_SIZE - 8 );
		if ( i + 1 == cur ) {
			CG_DrawRect( x - 2, HOTBAR_Y - 2, HOTBAR_SIZE + 4, HOTBAR_SIZE + 4, 3, sel );
		} else {
			CG_DrawRect( x, HOTBAR_Y, HOTBAR_SIZE, HOTBAR_SIZE, 1, frame );
		}
		CG_DrawStringExt( x + 2, HOTBAR_Y + 2, va( "%i", i + 1 ), help, qfalse, qtrue, 6, 8, 0 );
	}

	// what's selected
	BG_MC_ParseSlot( cmc.slots[cur - 1].string, &slot );
	BG_MC_SlotLabel( &slot, label, sizeof( label ) );
	w = CG_DrawStrlen( label ) * SMALLCHAR_WIDTH;
	CG_DrawStringExt( 320 - w / 2, HOTBAR_Y - 20, label, colorWhite, qfalse, qtrue,
		SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
}
