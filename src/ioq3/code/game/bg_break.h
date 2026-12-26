// minimods: the breakable map (lightning gun). Shared by the game and cgame.
//
// src/maps/breakable.py divides the map into sections (func_breakchunk) and
// src/tools/shatter.cpp works out which pieces every section can break into. A
// section is whole, broken (some of its pieces are gone), or gone completely.
// The server decides; clients get the state of each section in a config string.
// The structs are what's in the files: keep them the same as in shatter.cpp.

#define BRK_MAGIC		0x314b5242
#define BRK_CHUNKS		224				// sections (config strings: CS_BREAK)
#define BRK_PIECES		256				// in one section
#define BRK_COMPS		640
#define BRK_LINKS		80000
#define BRK_LOADED		72				// sections that can be broken at the same time
#define BRK_COL_POOL	( 2432 * 1024 )	// bytes for what those need: to bump into...
#define BRK_VIS_POOL	( 5632 * 1024 )	// ...and to draw (only cgame has that)

typedef struct {
	float	mins[3], maxs[3];
	int		numPieces;
	int		firstComp, numComps;		// loose parts of it (brkComp_t)
	int		firstLink, numLinks;		// where it touches other sections
	int		firstMark, numMarks;		// triangles in marks.dat
	int		colSize, visSize;			// of its files
} brkChunk_t;

typedef struct {
	int		pieces;
	int		island;						// pieces in everything it's connected to
} brkComp_t;

typedef struct {
	short			piece, comp;
	unsigned short	other;				// section << 8 | piece
	short			otherComp;
} brkLink_t;

typedef struct {
	short			mins[3], maxs[3];	// in 1/8 units
	unsigned short	firstPlane, numPlanes;
	unsigned short	firstNear, numNear;	// the pieces it touches
} brkPiece_t;

typedef struct {
	int			numPieces, numPlanes, numNear, pad;
} brkCol_t;								// then the pieces, planes (4 floats) and near (shorts)

typedef enum { BRK_WHOLE, BRK_BROKEN, BRK_GONE } brkState_t;

typedef struct {
	int			numChunks, firstModel, numComps, numLinks, numMarks, numNames, numPieces;
	brkChunk_t	chunk[BRK_CHUNKS];
	brkComp_t	comp[BRK_COMPS];

	byte		state[BRK_CHUNKS];
	byte		alive[BRK_CHUNKS][BRK_PIECES];
	brkCol_t	*col[BRK_CHUNKS];		// NULL: not loaded
	int			numLoaded, colUsed, visUsed;
} breakMap_t;

extern breakMap_t	brk;

#define BRK_CODE( chunk, piece )	( ( chunk ) << 8 | ( piece ) )
#define BRK_PIECE( col )			( (brkPiece_t *)( ( col ) + 1 ) )
#define BRK_PLANES( col )			( (float *)( BRK_PIECE( col ) + ( col )->numPieces ) )
#define BRK_NEAR( col )				( (unsigned short *)( BRK_PLANES( col ) + 4 * ( col )->numPlanes ) )

qboolean	BG_BreakInit( const char *map, brkLink_t *links );
int			BG_BreakRead( const char *file, void *to, int size );
int			BG_BreakNear( const vec3_t lo, const vec3_t hi, byte *list );	// sections that may touch this box
qboolean	BG_BreakOpen( int chunk );			// load it; all its pieces are there
void		BG_BreakClose( int chunk, int state );
void		BG_BreakTrace( trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs,
				const vec3_t end, int mask, int *chunk, int *piece );
qboolean	BG_BreakInside( const vec3_t point );
void		BG_BreakBounds( int chunk, int piece, vec3_t mins, vec3_t maxs );
void		BG_BreakWrite( int chunk, char *text );		// at least BRK_PIECES / 6 + 2 long
int			BG_BreakParse( int chunk, const char *text, byte *alive );	// -> state (brkState_t)
