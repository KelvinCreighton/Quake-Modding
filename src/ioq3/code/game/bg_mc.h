// bg_mc.h -- minimods Map Creator: definitions shared by the game (server),
// cgame (client) and ui modules. Included at the end of bg_public.h.
//
// A Map Creator map is the empty sky box maps/mm_creator.bsp plus a list of
// blocks (solid axis-aligned boxes), items and spawn points that the game
// loads from creator/<name>.mcm. Blocks are not entities: the server sends
// them to every client in configstrings, and both sides add them to every
// collision trace (BG_MC_Trace), so they behave like real map walls.

#ifndef BG_MC_H
#define BG_MC_H

#define MC_MAPNAME			"mm_creator"
#define MC_DIR				"creator"		// map files: <homepath>/minimods/creator/<name>.mcm
#define MC_EXT				"mcm"
#define MC_MAX_NAME			32

// building area (the sky box is a little bigger)
#define MC_GRID				8			// every block corner and size is a multiple of this
#define MC_MIN_XY			-4096
#define MC_MAX_XY			4096
#define MC_MIN_Z			-1024
#define MC_MAX_Z			3072
#define MC_MAX_SIZE			1024		// largest block side

#define MC_MAX_BLOCKS		1024
#define MC_CHUNK_BLOCKS		64			// blocks per configstring
#define MC_NUM_CHUNKS		( MC_MAX_BLOCKS / MC_CHUNK_BLOCKS )
#define MC_BLOCK_CHARS		10			// characters per block in a configstring
#define MC_MAX_ITEMS		128
#define MC_MAX_SPAWNS		32

// configstrings (after the ones Quake 3 uses)
#define CS_MC_INFO			( CS_MAX )			// "\e\<1 = editing>\n\<map name>"
#define CS_MC_SPAWNS		( CS_MAX + 1 )		// "x y z yaw;x y z yaw;..."
#define CS_MC_BLOCKS		( CS_MAX + 2 )		// MC_NUM_CHUNKS strings of encoded blocks
#define CS_MC_END			( CS_MC_BLOCKS + MC_NUM_CHUNKS )
#if CS_MC_END > MAX_CONFIGSTRINGS
#error Map Creator configstrings overflow
#endif

// ps->stats[STAT_MC] bits
#define MC_CREATIVE			1			// building: flying allowed, no weapons, no damage
#define MC_FLYING			2

// block kinds (what the block does, not how it looks)
typedef enum {
	MC_KIND_NORMAL,
	MC_KIND_ICE,			// slippery
	MC_KIND_BOUNCE,			// pink: no fall damage when landing on it
	MC_KIND_PAD_LOW,		// jump pads: launch you straight up when you step on them
	MC_KIND_PAD_MED,
	MC_KIND_PAD_HIGH,
	MC_NUM_KINDS
} mcKind_t;

// surface flags the block kinds give to traces (above the id ones)
#define MC_SURF_PAD_LOW		0x100000
#define MC_SURF_PAD_MED		0x200000
#define MC_SURF_PAD_HIGH	0x400000
#define MC_SURF_PADS		( MC_SURF_PAD_LOW | MC_SURF_PAD_MED | MC_SURF_PAD_HIGH )

typedef struct {
	const char	*key;		// name in map files
	const char	*label;		// name shown in the game
	int			surfaceFlags;
	float		tint[3];	// drawn colour multiplier
	int			padSpeed;	// jump pads: upward speed
} mcKindInfo_t;

typedef struct {
	const char	*key;		// name in map files and hotbar slots
	const char	*label;
	const char	*shader;	// shader the blocks are drawn with
	int			repeat;		// texture repeats every this many units
	float		tint[3];
	int			surfaceFlags;
} mcTexture_t;

typedef struct {
	const char	*label;
	int			size[3];
} mcShape_t;

typedef struct {
	int		origin[3];		// lowest corner, world units
	int		size[3];		// world units
	int		tex;			// mcTextures index
	int		kind;			// mcKind_t
	vec3_t	mins, maxs;		// float copies of the bounds, for traces
} mcBlock_t;

typedef enum {
	MC_SLOT_EMPTY,
	MC_SLOT_BLOCK,
	MC_SLOT_ITEM,
	MC_SLOT_SPAWN
} mcSlotType_t;

// one hotbar slot (cvars mc_slot1 .. mc_slot9)
typedef struct {
	int		type;			// mcSlotType_t
	int		tex, kind;
	int		size[3];
	int		item;			// bg_itemlist index
} mcSlot_t;

#define MC_NUM_SLOTS		9

extern const mcKindInfo_t	mcKinds[MC_NUM_KINDS];
extern const mcTexture_t	mcTextures[];
extern const int			mcNumTextures;
extern const mcShape_t		mcShapes[];
extern const int			mcNumShapes;
extern const int			mcSizeSteps[];
extern const int			mcNumSizeSteps;
extern const char			*mcPaletteItems[];		// classnames, NULL terminated
extern const char			*mcDefaultSlots[MC_NUM_SLOTS];

int		BG_MC_TextureForKey( const char *key );
int		BG_MC_KindForKey( const char *key );
int		BG_MC_ItemForClassname( const char *classname );
int		BG_MC_NextSize( int size, int dir );

void	BG_MC_ParseSlot( const char *s, mcSlot_t *slot );
void	BG_MC_SlotString( const mcSlot_t *slot, char *buf, int size );
void	BG_MC_SlotLabel( const mcSlot_t *slot, char *buf, int size );

void	BG_MC_SetBounds( mcBlock_t *b );
qboolean BG_MC_ValidBlock( const mcBlock_t *b );
qboolean BG_MC_BlocksOverlap( const mcBlock_t *a, const mcBlock_t *b );
qboolean BG_MC_BoxOverlapsBlock( const vec3_t mins, const vec3_t maxs, const mcBlock_t *b );
int		BG_MC_SurfaceFlags( const mcBlock_t *b );

void	BG_MC_EncodeBlock( const mcBlock_t *b, char *out );		// writes MC_BLOCK_CHARS chars, no terminator
qboolean BG_MC_DecodeBlock( const char *in, mcBlock_t *b );

// clip a trace against the blocks (call after the normal world/entity trace)
void	BG_MC_Trace( trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs,
				const vec3_t end, int contentmask, const mcBlock_t *blocks, int numBlocks );
// index of the block containing point, or -1
int		BG_MC_PointBlock( const vec3_t point, const mcBlock_t *blocks, int numBlocks );
// first block hit by the ray start->end: returns its index (or -1) and sets
// *frac and the hit face normal
int		BG_MC_RayBlock( const vec3_t start, const vec3_t end, const mcBlock_t *blocks, int numBlocks,
				float *frac, vec3_t normal );

#endif
