// bg_mc.c -- minimods Map Creator: tables, block encoding and block
// collision, shared by the game, cgame and ui modules (see bg_mc.h)

#include "../qcommon/q_shared.h"
#include "bg_public.h"

// same as the engine's collision code (cm_local.h), so blocks feel like walls
#define MC_SURFACE_CLIP_EPSILON	( 0.125f )

const mcKindInfo_t mcKinds[MC_NUM_KINDS] = {
	{ "normal",	"Normal",				0,					{ 1.0f, 1.0f, 1.0f },		0 },
	{ "ice",	"Ice (slippery)",		SURF_SLICK,			{ 0.70f, 0.86f, 1.0f },	0 },
	{ "bounce",	"No fall damage",		SURF_NODAMAGE,		{ 1.0f, 0.62f, 0.88f },	0 },
	{ "pad1",	"Jump pad (low)",		MC_SURF_PAD_LOW,	{ 0.75f, 1.0f, 0.65f },	550 },
	{ "pad2",	"Jump pad (medium)",	MC_SURF_PAD_MED,	{ 0.75f, 1.0f, 0.65f },	800 },
	{ "pad3",	"Jump pad (high)",		MC_SURF_PAD_HIGH,	{ 0.75f, 1.0f, 0.65f },	1100 },
};

// Textures are Quake 3's own (from pak0.pk3), used by name, plus a plain
// tile of our own (textures/minimods/mc_tile.tga) in several colours.
// Each one has a shader minimods/mc_<key> in scripts/minimods.shader.
#define WHITE { 1.0f, 1.0f, 1.0f }
const mcTexture_t mcTextures[] = {
	{ "white",		"White",			"minimods/mc_tile",			64,	{ 1.0f, 1.0f, 1.0f },		0 },
	{ "gray",		"Gray",				"minimods/mc_tile",			64,	{ 0.58f, 0.58f, 0.6f },	0 },
	{ "black",		"Black",			"minimods/mc_tile",			64,	{ 0.2f, 0.2f, 0.22f },		0 },
	{ "red",		"Red",				"minimods/mc_tile",			64,	{ 0.9f, 0.18f, 0.16f },	0 },
	{ "orange",		"Orange",			"minimods/mc_tile",			64,	{ 1.0f, 0.55f, 0.12f },	0 },
	{ "yellow",		"Yellow",			"minimods/mc_tile",			64,	{ 1.0f, 0.88f, 0.2f },		0 },
	{ "green",		"Green",			"minimods/mc_tile",			64,	{ 0.3f, 0.78f, 0.28f },	0 },
	{ "cyan",		"Cyan",				"minimods/mc_tile",			64,	{ 0.25f, 0.82f, 0.86f },	0 },
	{ "blue",		"Blue",				"minimods/mc_tile",			64,	{ 0.24f, 0.36f, 0.92f },	0 },
	{ "purple",		"Purple",			"minimods/mc_tile",			64,	{ 0.6f, 0.28f, 0.86f },	0 },
	{ "pink",		"Pink",				"minimods/mc_tile",			64,	{ 1.0f, 0.42f, 0.78f },	0 },
	{ "concrete",	"Concrete",			"minimods/mc_concrete",		64,	WHITE,	0 },
	{ "metalfloor",	"Metal floor",		"minimods/mc_metalfloor",	64,	WHITE,	SURF_METALSTEPS },
	{ "diamond",	"Diamond plate",	"minimods/mc_diamond",		128,	WHITE,	SURF_METALSTEPS },
	{ "tiles",		"Dark tiles",		"minimods/mc_tiles",		64,	WHITE,	0 },
	{ "steel",		"Steel",			"minimods/mc_steel",		32,	WHITE,	SURF_METALSTEPS },
	{ "grate",		"Grate",			"minimods/mc_grate",		64,	WHITE,	SURF_METALSTEPS },
	{ "techpanel",	"Tech panel",		"minimods/mc_techpanel",	128,	WHITE,	0 },
	{ "bluemetal",	"Blue metal",		"minimods/mc_bluemetal",	128,	WHITE,	SURF_METALSTEPS },
	{ "machinery",	"Machinery",		"minimods/mc_machinery",	128,	WHITE,	0 },
	{ "pewter",		"Pewter",			"minimods/mc_pewter",		64,	WHITE,	SURF_METALSTEPS },
	{ "rust",		"Rust",				"minimods/mc_rust",			64,	WHITE,	SURF_METALSTEPS },
	{ "rivets",		"Riveted metal",	"minimods/mc_rivets",		32,	WHITE,	SURF_METALSTEPS },
	{ "panel",		"Armor panel",		"minimods/mc_panel",		64,	WHITE,	SURF_METALSTEPS },
	{ "circuits",	"Red circuits",		"minimods/mc_circuits",		128,	WHITE,	SURF_METALSTEPS },
	{ "bridge",		"Bridge metal",		"minimods/mc_bridge",		128,	WHITE,	SURF_METALSTEPS },
	{ "gothicmetal","Gothic metal",		"minimods/mc_gothicmetal",	128,	WHITE,	SURF_METALSTEPS },
	{ "iron",		"Iron",				"minimods/mc_iron",			128,	WHITE,	SURF_METALSTEPS },
	{ "stoneblocks","Stone blocks",		"minimods/mc_stoneblocks",	128,	WHITE,	0 },
	{ "darkstone",	"Dark stone",		"minimods/mc_darkstone",	128,	WHITE,	0 },
	{ "castle",		"Castle stone",		"minimods/mc_castle",		128,	WHITE,	0 },
	{ "bigstone",	"Big stone",		"minimods/mc_bigstone",		256,	WHITE,	0 },
	{ "goldbrick",	"Gold brick",		"minimods/mc_goldbrick",	64,	WHITE,	0 },
	{ "purpletile",	"Purple tile",		"minimods/mc_purpletile",	64,	WHITE,	0 },
	{ "rock",		"Rock",				"minimods/mc_rock",			128,	WHITE,	0 },
	{ "grass",		"Grass",			"minimods/mc_grass",		64,	WHITE,	0 },
	{ "dirt",		"Dirt",				"minimods/mc_dirt",			64,	WHITE,	0 },
	{ "wood",		"Wood",				"minimods/mc_wood",			128,	WHITE,	0 },
};
const int mcNumTextures = ARRAY_LEN( mcTextures );

const mcShape_t mcShapes[] = {
	{ "Cube 32",		{ 32, 32, 32 } },
	{ "Cube 64",		{ 64, 64, 64 } },
	{ "Cube 128",		{ 128, 128, 128 } },
	{ "Step",			{ 64, 64, 8 } },
	{ "Slab 128",		{ 128, 128, 16 } },
	{ "Floor 256",		{ 256, 256, 16 } },
	{ "Floor 512",		{ 512, 512, 16 } },
	{ "Floor 1024",		{ 1024, 1024, 16 } },
	{ "Wall 128",		{ 128, 16, 128 } },
	{ "Wall 256",		{ 256, 16, 128 } },
	{ "Pillar",			{ 32, 32, 128 } },
	{ "Beam",			{ 256, 16, 16 } },
};
const int mcNumShapes = ARRAY_LEN( mcShapes );

const int mcSizeSteps[] = { 8, 16, 24, 32, 48, 64, 96, 128, 192, 256, 384, 512, 768, 1024 };
const int mcNumSizeSteps = ARRAY_LEN( mcSizeSteps );

const char *mcPaletteItems[] = {
	"weapon_machinegun", "weapon_shotgun", "weapon_grenadelauncher", "weapon_rocketlauncher",
	"weapon_lightning", "weapon_railgun", "weapon_plasmagun", "weapon_bfg",
	"weapon_mines", "weapon_mirv", "weapon_swapgun", "weapon_freezegun",
	"weapon_smokelauncher",
	"ammo_bullets", "ammo_shells", "ammo_grenades", "ammo_rockets",
	"ammo_lightning", "ammo_slugs", "ammo_cells", "ammo_bfg",
	"item_health_small", "item_health", "item_health_large", "item_health_mega",
	"item_armor_shard", "item_armor_combat", "item_armor_body",
	"item_quad", "item_enviro", "item_haste", "item_invis", "item_regen", "item_flight",
	"holdable_teleporter", "holdable_medkit",
	NULL
};

const char *mcDefaultSlots[MC_NUM_SLOTS] = {
	"b gray 64 64 64 normal",
	"b concrete 256 256 16 normal",
	"b bluemetal 128 16 128 normal",
	"b red 64 64 64 normal",
	"b metalfloor 64 64 16 pad2",
	"i weapon_rocketlauncher",
	"i item_health",
	"i item_armor_combat",
	"s",
};

int BG_MC_TextureForKey( const char *key ) {
	int		i;

	for ( i = 0 ; i < mcNumTextures ; i++ ) {
		if ( !Q_stricmp( key, mcTextures[i].key ) ) {
			return i;
		}
	}
	return -1;
}

int BG_MC_KindForKey( const char *key ) {
	int		i;

	for ( i = 0 ; i < MC_NUM_KINDS ; i++ ) {
		if ( !Q_stricmp( key, mcKinds[i].key ) ) {
			return i;
		}
	}
	return -1;
}

int BG_MC_ItemForClassname( const char *classname ) {
	int		i;

	for ( i = 1 ; i < bg_numItems ; i++ ) {
		if ( bg_itemlist[i].classname && !Q_stricmp( classname, bg_itemlist[i].classname ) ) {
			return i;
		}
	}
	return 0;
}

// next bigger (dir > 0) or smaller (dir < 0) size from mcSizeSteps
int BG_MC_NextSize( int size, int dir ) {
	int		i;

	if ( dir > 0 ) {
		for ( i = 0 ; i < mcNumSizeSteps ; i++ ) {
			if ( mcSizeSteps[i] > size ) {
				return mcSizeSteps[i];
			}
		}
		return mcSizeSteps[mcNumSizeSteps - 1];
	}
	for ( i = mcNumSizeSteps - 1 ; i >= 0 ; i-- ) {
		if ( mcSizeSteps[i] < size ) {
			return mcSizeSteps[i];
		}
	}
	return mcSizeSteps[0];
}

static int MC_ClampSize( int s ) {
	s = ( s / MC_GRID ) * MC_GRID;
	if ( s < MC_GRID ) {
		s = MC_GRID;
	}
	if ( s > MC_MAX_SIZE ) {
		s = MC_MAX_SIZE;
	}
	return s;
}

/*
Hotbar slot strings:
	"b <texture> <x size> <y size> <z size> <kind>"		block
	"i <classname>"										item
	"s"													spawn point
	""													empty
*/
void BG_MC_ParseSlot( const char *s, mcSlot_t *slot ) {
	char	buf[MAX_STRING_CHARS];
	char	*p, *tok;
	int		i;

	memset( slot, 0, sizeof( *slot ) );
	Q_strncpyz( buf, s, sizeof( buf ) );
	p = buf;
	tok = COM_Parse( &p );
	if ( !Q_stricmp( tok, "b" ) ) {
		slot->tex = BG_MC_TextureForKey( COM_Parse( &p ) );
		if ( slot->tex < 0 ) {
			slot->tex = 0;
		}
		for ( i = 0 ; i < 3 ; i++ ) {
			slot->size[i] = MC_ClampSize( atoi( COM_Parse( &p ) ) );
		}
		slot->kind = BG_MC_KindForKey( COM_Parse( &p ) );
		if ( slot->kind < 0 ) {
			slot->kind = MC_KIND_NORMAL;
		}
		slot->type = MC_SLOT_BLOCK;
	} else if ( !Q_stricmp( tok, "i" ) ) {
		slot->item = BG_MC_ItemForClassname( COM_Parse( &p ) );
		if ( slot->item ) {
			slot->type = MC_SLOT_ITEM;
		}
	} else if ( !Q_stricmp( tok, "s" ) ) {
		slot->type = MC_SLOT_SPAWN;
	}
}

void BG_MC_SlotString( const mcSlot_t *slot, char *buf, int size ) {
	switch ( slot->type ) {
	case MC_SLOT_BLOCK:
		Com_sprintf( buf, size, "b %s %i %i %i %s", mcTextures[slot->tex].key,
			slot->size[0], slot->size[1], slot->size[2], mcKinds[slot->kind].key );
		break;
	case MC_SLOT_ITEM:
		Com_sprintf( buf, size, "i %s", bg_itemlist[slot->item].classname );
		break;
	case MC_SLOT_SPAWN:
		Q_strncpyz( buf, "s", size );
		break;
	default:
		Q_strncpyz( buf, "", size );
		break;
	}
}

void BG_MC_SlotLabel( const mcSlot_t *slot, char *buf, int size ) {
	switch ( slot->type ) {
	case MC_SLOT_BLOCK:
		if ( slot->kind != MC_KIND_NORMAL ) {
			Com_sprintf( buf, size, "%s %ix%ix%i - %s", mcTextures[slot->tex].label,
				slot->size[0], slot->size[1], slot->size[2], mcKinds[slot->kind].label );
		} else {
			Com_sprintf( buf, size, "%s %ix%ix%i", mcTextures[slot->tex].label,
				slot->size[0], slot->size[1], slot->size[2] );
		}
		break;
	case MC_SLOT_ITEM:
		Q_strncpyz( buf, bg_itemlist[slot->item].pickup_name, size );
		break;
	case MC_SLOT_SPAWN:
		Q_strncpyz( buf, "Spawn point", size );
		break;
	default:
		Q_strncpyz( buf, "Empty", size );
		break;
	}
}

void BG_MC_SetBounds( mcBlock_t *b ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		b->mins[i] = b->origin[i];
		b->maxs[i] = b->origin[i] + b->size[i];
	}
}

qboolean BG_MC_ValidBlock( const mcBlock_t *b ) {
	int		i, lo, hi;

	for ( i = 0 ; i < 3 ; i++ ) {
		lo = ( i == 2 ) ? MC_MIN_Z : MC_MIN_XY;
		hi = ( i == 2 ) ? MC_MAX_Z : MC_MAX_XY;
		if ( b->origin[i] % MC_GRID || b->size[i] % MC_GRID ) {
			return qfalse;
		}
		if ( b->size[i] < MC_GRID || b->size[i] > MC_MAX_SIZE ) {
			return qfalse;
		}
		if ( b->origin[i] < lo || b->origin[i] + b->size[i] > hi ) {
			return qfalse;
		}
	}
	if ( b->tex < 0 || b->tex >= mcNumTextures || b->kind < 0 || b->kind >= MC_NUM_KINDS ) {
		return qfalse;
	}
	return qtrue;
}

// true if the blocks share some volume (touching faces don't count)
qboolean BG_MC_BlocksOverlap( const mcBlock_t *a, const mcBlock_t *b ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		if ( a->origin[i] >= b->origin[i] + b->size[i] || b->origin[i] >= a->origin[i] + a->size[i] ) {
			return qfalse;
		}
	}
	return qtrue;
}

qboolean BG_MC_BoxOverlapsBlock( const vec3_t mins, const vec3_t maxs, const mcBlock_t *b ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		if ( mins[i] >= b->maxs[i] || maxs[i] <= b->mins[i] ) {
			return qfalse;
		}
	}
	return qtrue;
}

int BG_MC_SurfaceFlags( const mcBlock_t *b ) {
	return mcTextures[b->tex].surfaceFlags | mcKinds[b->kind].surfaceFlags;
}

/*
Block encoding: 60 bits in 10 characters of 6 bits each.
	x, y (10 bits each): origin / 8 + 512
	z (10 bits): origin / 8 + 128
	size x, y, z (7 bits each): size / 8 - 1
	texture (6 bits), kind (3 bits)
*/
static const char mcDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static const int mcFieldBits[8] = { 10, 10, 10, 7, 7, 7, 6, 3 };

static int MC_DigitValue( int c ) {
	if ( c >= 'A' && c <= 'Z' ) {
		return c - 'A';
	}
	if ( c >= 'a' && c <= 'z' ) {
		return c - 'a' + 26;
	}
	if ( c >= '0' && c <= '9' ) {
		return c - '0' + 52;
	}
	if ( c == '-' ) {
		return 62;
	}
	if ( c == '_' ) {
		return 63;
	}
	return -1;
}

void BG_MC_EncodeBlock( const mcBlock_t *b, char *out ) {
	int		vals[8];
	int		i, bit, acc, nacc, pos;

	vals[0] = b->origin[0] / MC_GRID + 512;
	vals[1] = b->origin[1] / MC_GRID + 512;
	vals[2] = b->origin[2] / MC_GRID + 128;
	vals[3] = b->size[0] / MC_GRID - 1;
	vals[4] = b->size[1] / MC_GRID - 1;
	vals[5] = b->size[2] / MC_GRID - 1;
	vals[6] = b->tex;
	vals[7] = b->kind;

	acc = nacc = pos = 0;
	for ( i = 0 ; i < 8 ; i++ ) {
		for ( bit = mcFieldBits[i] - 1 ; bit >= 0 ; bit-- ) {
			acc = ( acc << 1 ) | ( ( vals[i] >> bit ) & 1 );
			if ( ++nacc == 6 ) {
				out[pos++] = mcDigits[acc];
				acc = nacc = 0;
			}
		}
	}
}

qboolean BG_MC_DecodeBlock( const char *in, mcBlock_t *b ) {
	int		vals[8];
	int		i, bit, digit, nbits, pos;

	memset( vals, 0, sizeof( vals ) );
	digit = 0;
	nbits = 0;
	pos = 0;
	for ( i = 0 ; i < 8 ; i++ ) {
		for ( bit = 0 ; bit < mcFieldBits[i] ; bit++ ) {
			if ( nbits == 0 ) {
				digit = MC_DigitValue( in[pos++] );
				if ( digit < 0 ) {
					return qfalse;
				}
				nbits = 6;
			}
			nbits--;
			vals[i] = ( vals[i] << 1 ) | ( ( digit >> nbits ) & 1 );
		}
	}
	b->origin[0] = ( vals[0] - 512 ) * MC_GRID;
	b->origin[1] = ( vals[1] - 512 ) * MC_GRID;
	b->origin[2] = ( vals[2] - 128 ) * MC_GRID;
	b->size[0] = ( vals[3] + 1 ) * MC_GRID;
	b->size[1] = ( vals[4] + 1 ) * MC_GRID;
	b->size[2] = ( vals[5] + 1 ) * MC_GRID;
	b->tex = vals[6];
	b->kind = vals[7];
	BG_MC_SetBounds( b );
	return BG_MC_ValidBlock( b );
}

/*
MC_ClipToBlock

The engine's CM_TraceThroughBrush for a box brush: the moving box
(mins/maxs) is swept from start to end against the block grown by the
box size.
*/
static void MC_ClipToBlock( trace_t *tr, const mcBlock_t *b, const vec3_t start, const vec3_t end,
							const vec3_t mins, const vec3_t maxs ) {
	int			i, side, clipAxis, clipSide;
	float		dist, d1, d2, f;
	float		enterFrac, leaveFrac;
	qboolean	getout, startout;

	enterFrac = -1;
	leaveFrac = 1;
	getout = startout = qfalse;
	clipAxis = -1;
	clipSide = 0;

	for ( i = 0 ; i < 3 ; i++ ) {
		for ( side = 0 ; side < 2 ; side++ ) {
			if ( side == 0 ) {		// face pointing +axis
				dist = b->maxs[i] - mins[i];
				d1 = start[i] - dist;
				d2 = end[i] - dist;
			} else {				// face pointing -axis
				dist = b->mins[i] - maxs[i];
				d1 = dist - start[i];
				d2 = dist - end[i];
			}

			if ( d2 > 0 ) {
				getout = qtrue;		// endpoint is not in solid
			}
			if ( d1 > 0 ) {
				startout = qtrue;
			}

			// if completely in front of face, no intersection with the entire block
			if ( d1 > 0 && ( d2 >= MC_SURFACE_CLIP_EPSILON || d2 >= d1 ) ) {
				return;
			}

			// if it doesn't cross the plane, the plane isn't relevant
			if ( d1 <= 0 && d2 <= 0 ) {
				continue;
			}

			// crosses face
			if ( d1 > d2 ) {	// enter
				f = ( d1 - MC_SURFACE_CLIP_EPSILON ) / ( d1 - d2 );
				if ( f < 0 ) {
					f = 0;
				}
				if ( f > enterFrac ) {
					enterFrac = f;
					clipAxis = i;
					clipSide = side;
				}
			} else {			// leave
				f = ( d1 + MC_SURFACE_CLIP_EPSILON ) / ( d1 - d2 );
				if ( f > 1 ) {
					f = 1;
				}
				if ( f < leaveFrac ) {
					leaveFrac = f;
				}
			}
		}
	}

	// all faces have been checked, and the trace was not completely outside the block
	if ( !startout ) {
		tr->startsolid = qtrue;
		if ( !getout ) {
			tr->allsolid = qtrue;
			tr->fraction = 0;
			tr->contents = CONTENTS_SOLID;
		}
		return;
	}

	if ( enterFrac < leaveFrac && enterFrac > -1 && enterFrac < tr->fraction && clipAxis >= 0 ) {
		if ( enterFrac < 0 ) {
			enterFrac = 0;
		}
		tr->fraction = enterFrac;
		VectorClear( tr->plane.normal );
		if ( clipSide == 0 ) {
			tr->plane.normal[clipAxis] = 1;
			tr->plane.dist = b->maxs[clipAxis];
			tr->plane.signbits = 0;
		} else {
			tr->plane.normal[clipAxis] = -1;
			tr->plane.dist = -b->mins[clipAxis];
			tr->plane.signbits = 1 << clipAxis;
		}
		tr->plane.type = clipAxis;
		tr->surfaceFlags = BG_MC_SurfaceFlags( b );
		tr->contents = CONTENTS_SOLID;
		tr->entityNum = ENTITYNUM_WORLD;
	}
}

void BG_MC_Trace( trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs,
				const vec3_t end, int contentmask, const mcBlock_t *blocks, int numBlocks ) {
	vec3_t		lo, hi, bmins, bmaxs;
	float		oldFrac;
	int			i;
	const mcBlock_t	*b;

	if ( !numBlocks || !( contentmask & CONTENTS_SOLID ) || tr->allsolid ) {
		return;
	}
	if ( mins ) {
		VectorCopy( mins, bmins );
	} else {
		VectorClear( bmins );
	}
	if ( maxs ) {
		VectorCopy( maxs, bmaxs );
	} else {
		VectorClear( bmaxs );
	}

	// area the trace sweeps through
	for ( i = 0 ; i < 3 ; i++ ) {
		if ( start[i] < end[i] ) {
			lo[i] = start[i] + bmins[i] - 1;
			hi[i] = end[i] + bmaxs[i] + 1;
		} else {
			lo[i] = end[i] + bmins[i] - 1;
			hi[i] = start[i] + bmaxs[i] + 1;
		}
	}

	oldFrac = tr->fraction;
	for ( i = 0, b = blocks ; i < numBlocks ; i++, b++ ) {
		if ( lo[0] > b->maxs[0] || hi[0] < b->mins[0] || lo[1] > b->maxs[1] || hi[1] < b->mins[1]
			|| lo[2] > b->maxs[2] || hi[2] < b->mins[2] ) {
			continue;
		}
		MC_ClipToBlock( tr, b, start, end, bmins, bmaxs );
		if ( tr->allsolid ) {
			tr->entityNum = ENTITYNUM_WORLD;
			break;
		}
	}

	if ( tr->fraction != oldFrac ) {
		for ( i = 0 ; i < 3 ; i++ ) {
			tr->endpos[i] = start[i] + tr->fraction * ( end[i] - start[i] );
		}
	}
}

int BG_MC_PointBlock( const vec3_t point, const mcBlock_t *blocks, int numBlocks ) {
	int		i;

	for ( i = 0 ; i < numBlocks ; i++ ) {
		if ( point[0] >= blocks[i].mins[0] && point[0] <= blocks[i].maxs[0]
			&& point[1] >= blocks[i].mins[1] && point[1] <= blocks[i].maxs[1]
			&& point[2] >= blocks[i].mins[2] && point[2] <= blocks[i].maxs[2] ) {
			return i;
		}
	}
	return -1;
}

int BG_MC_RayBlock( const vec3_t start, const vec3_t end, const mcBlock_t *blocks, int numBlocks,
				float *frac, vec3_t normal ) {
	int		i, j, axis, best, bestAxis;
	float	tmin, tmax, t1, t2, t, d, sign, bestSign, bestFrac;

	best = -1;
	bestFrac = 1;
	bestAxis = 0;
	bestSign = 1;
	for ( i = 0 ; i < numBlocks ; i++ ) {
		tmin = 0;
		tmax = 1;
		axis = -1;
		sign = 1;
		for ( j = 0 ; j < 3 ; j++ ) {
			d = end[j] - start[j];
			if ( d > -0.0001f && d < 0.0001f ) {
				if ( start[j] < blocks[i].mins[j] || start[j] > blocks[i].maxs[j] ) {
					break;
				}
				continue;
			}
			t1 = ( blocks[i].mins[j] - start[j] ) / d;
			t2 = ( blocks[i].maxs[j] - start[j] ) / d;
			if ( t1 < t2 ) {			// moving +axis: enter through the -axis face
				if ( t1 > tmin ) {
					tmin = t1;
					axis = j;
					sign = -1;
				}
				t = t2;
			} else {					// moving -axis: enter through the +axis face
				if ( t2 > tmin ) {
					tmin = t2;
					axis = j;
					sign = 1;
				}
				t = t1;
			}
			if ( t < tmax ) {
				tmax = t;
			}
			if ( tmin > tmax ) {
				break;
			}
		}
		if ( j < 3 || axis < 0 ) {
			continue;		// missed, or the ray starts inside this block
		}
		if ( tmin < bestFrac ) {
			bestFrac = tmin;
			best = i;
			bestAxis = axis;
			bestSign = sign;
		}
	}
	*frac = bestFrac;
	VectorClear( normal );
	if ( best >= 0 ) {
		normal[bestAxis] = bestSign;
	}
	return best;
}
