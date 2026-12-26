// minimods: the breakable map, server side (see bg_break.h).
//
// The lightning gun and explosions knock pieces out of the map. What isn't
// connected to the rest any more falls down. The skulls (g_skull.c) put it back,
// piece by piece, starting mm_repairwait seconds after the last hit.

#include "g_local.h"
#include "bg_break.h"

#define BREAK_HITS			1			// shots of the lightning gun for one piece
#define BREAK_CRACK			0.6f		// chance that a piece takes a neighbour halfway with it
#define BREAK_EXTRA			4			// every piece takes this many others with it (BREAK_QUAD times as many pieces with quad damage)...
#define BREAK_SPREAD		44			// ...this close to where the beam lands
#define BREAK_SEND			6			// most config strings per frame: more at once and players lose the connection
#define BREAK_FALL_MAX		900			// bigger parts than this don't fall
#define BREAK_FALLS			8
#define BREAK_TOPPLE		1000		// ms for a pillar to fall over
#define BREAK_VOID			3000		// ms that something falls when there's no floor below
#define BREAK_FALL_DAMAGE	40			// and more for every piece
#define BREAK_HEAL			120000		// ms, on a map without skulls: then a whole section is back at once
#define BREAK_ROOM			56			// no repairs this close to a player: that would lock them in
#define BREAK_APART			160			// the skulls work at least this far from each other, if they can
#define GRAVITY				DEFAULT_GRAVITY

#define BREAK_SECOND		100			// pieces: what the lightning gun breaks in a second (20 shots of 1 + BREAK_EXTRA)
#define BLAST_PIECES		60			// most for one explosion
#define BLAST_NEAR			8			// how far an explosion reaches: this...
#define BLAST_SIZE			22			// ...and this times the cube root of the number of pieces
#define BLAST_FRAME			4			// most explosions in one frame
#define MAX_BLASTS			128

#define PAD_GRID			5			// points on a jump pad, in both directions
#define MAX_PADS			48
#define PAD_AROUND			48			// this much around a pad is repaired with it, if it needs that

#define NODE_COMP			0x10000		// a node: a piece (BRK_CODE), or this + a loose part of a whole section

typedef struct {
	int			time;					// when it lands, 0 = free
	vec3_t		mins, maxs;
	int			pieces;
	gentity_t	*attacker;
} breakFall_t;

typedef struct {
	vec3_t		origin;
	gentity_t	*attacker;
	int			pieces;
} breakBlast_t;

static breakBlast_t	blasts[MAX_BLASTS];		// a queue
static int			firstBlast, numBlasts;

static qboolean		breakable;
static gentity_t	*sections[BRK_CHUNKS];
static brkLink_t	links[BRK_LINKS];
static byte			hits[BRK_CHUNKS][BRK_PIECES];
static int			lastHit[BRK_CHUNKS];
static byte			dirty[BRK_CHUNKS];
static char			fallText[BRK_CHUNKS][80];
static int			fallTime[BRK_CHUNKS];
static int			nextDirty, fallId;
static breakFall_t	falls[BREAK_FALLS];
static qboolean		padsKnown;
static int			numPads;
static struct {
	gentity_t	*ent;
	int			num;						// how many of the points are on it
	int			lost;						// ...and are gone now
	float		z[PAD_GRID * PAD_GRID];		// how high it is there, when whole
	qboolean	used[PAD_GRID * PAD_GRID];
} pads[MAX_PADS];
static int			shotChunk, shotPiece;		// what the last trap_Trace hit, -1 = something else

static int			seenPiece[BRK_CHUNKS * BRK_PIECES], seenComp[BRK_COMPS], seenStamp;
static int			firstStamp;				// of the searches for this one hit: what they saw (and didn't fall) is held up
static qboolean		heldUp;
static int			nodes[4096], numNodes, nodePieces;

/*QUAKED func_breakchunk
A section of a breakable map, made by src/maps/breakable.py
*/
void SP_func_breakchunk( gentity_t *ent ) {
	int		n;

	n = ent->model && ent->model[0] == '*' ? atoi( ent->model + 1 ) - brk.firstModel : -1;
	trap_SetBrushModel( ent, ent->model );
	ent->s.eType = ET_GENERAL;
	trap_LinkEntity( ent );
	if ( breakable && n >= 0 && n < brk.numChunks ) {
		// the clients know where these are: no need to send them
		ent->r.svFlags |= SVF_NOCLIENT;
		sections[n] = ent;
		ent->count = n;
	}
}

// before the entities of the map
void G_BreakInit( void ) {
	char	map[MAX_QPATH];

	memset( sections, 0, sizeof( sections ) );
	memset( hits, 0, sizeof( hits ) );
	memset( dirty, 0, sizeof( dirty ) );
	memset( fallTime, 0, sizeof( fallTime ) );
	memset( falls, 0, sizeof( falls ) );
	memset( seenPiece, 0, sizeof( seenPiece ) );
	memset( seenComp, 0, sizeof( seenComp ) );
	seenStamp = nextDirty = fallId = numPads = firstBlast = numBlasts = 0;
	padsKnown = qfalse;
	shotChunk = -1;
	trap_Cvar_VariableStringBuffer( "mapname", map, sizeof( map ) );
	breakable = BG_BreakInit( map, links );
}

/*
============
trap_Trace

Everything in the game that looks for walls comes through here. The engine
doesn't know about broken sections, and for the rest of the game all sections
are just "the world".
============
*/
void trap_Trace( trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int pass, int mask ) {
	gentity_t	*ent;

	trap_EngineTrace( tr, start, mins, maxs, end, pass, mask );
	if ( !breakable ) {
		return;
	}
	shotChunk = shotPiece = -1;
	if ( tr->entityNum < ENTITYNUM_WORLD ) {
		ent = &g_entities[tr->entityNum];
		if ( ent->inuse && ent == sections[ent->count & 255] && ( ent->count & ~255 ) == 0 ) {
			shotChunk = ent->count;
			tr->entityNum = ENTITYNUM_WORLD;
		}
	}
	BG_BreakTrace( tr, start, mins, maxs, end, mask, &shotChunk, &shotPiece );
}

int trap_PointContents( const vec3_t point, int pass ) {
	int		contents;

	contents = trap_EnginePointContents( point, pass );
	if ( breakable && !( contents & CONTENTS_SOLID ) && BG_BreakInside( point ) ) {
		contents |= CONTENTS_SOLID;
	}
	return contents;
}

static void G_BreakHide( int c ) {
	if ( sections[c] ) {
		trap_UnlinkEntity( sections[c] );
	}
	dirty[c] = 1;
}

// is somebody (or something that moves) in this box?
static qboolean G_BreakBusy( int c ) {
	int			i, num, list[128];
	gentity_t	*ent;
	vec3_t		mins, maxs;

	for ( i = 0 ; i < 3 ; i++ ) {
		mins[i] = brk.chunk[c].mins[i] - 8;
		maxs[i] = brk.chunk[c].maxs[i] + 8;
	}
	num = trap_EntitiesInBox( mins, maxs, list, 128 );
	for ( i = 0 ; i < num ; i++ ) {
		ent = &g_entities[list[i]];
		if ( ent->client && ent->health > 0 && ent->client->ps.pm_type != PM_SPECTATOR && ent->client->ps.pm_type != PM_NOCLIP ) {
			return qtrue;
		}
	}
	return qfalse;
}

static void G_BreakPads( void );
static void G_BreakLearnPads( void );

static void G_BreakHeal( int c ) {
	BG_BreakClose( c, BRK_WHOLE );
	memset( hits[c], 0, BRK_PIECES );
	fallTime[c] = 0;
	dirty[c] = 1;
	if ( sections[c] ) {
		trap_LinkEntity( sections[c] );
	}
	G_BreakPads();
}

/*
============
G_BreakOpen

Make sure a section consists of pieces. When too many are broken already, the one that
was left alone for longest is repaired.
============
*/
static qboolean G_BreakOpen( int c ) {
	int		i, best, tries;

	if ( brk.state[c] == BRK_BROKEN ) {
		return qtrue;
	}
	if ( brk.state[c] == BRK_GONE ) {
		return qfalse;
	}
	G_BreakLearnPads();
	for ( tries = 0 ; tries < 20 ; tries++ ) {
		if ( BG_BreakOpen( c ) ) {
			lastHit[c] = level.time;
			memset( hits[c], 0, BRK_PIECES );
			G_BreakHide( c );
			return qtrue;
		}
		best = -1;
		for ( i = 0 ; i < brk.numChunks ; i++ ) {
			if ( brk.col[i] && i != c && level.time - lastHit[i] > 5000 && ( best < 0 || lastHit[i] < lastHit[best] )
				&& !G_BreakBusy( i ) ) {
				best = i;
			}
		}
		if ( best < 0 ) {
			return qfalse;
		}
		G_BreakHeal( best );
	}
	return qfalse;
}

// things that sat on, or stuck to, what just went away
static void G_BreakLoosen( vec3_t mins, vec3_t maxs ) {
	int			i, num, list[128];
	gentity_t	*ent;
	vec3_t		lo, hi;

	for ( i = 0 ; i < 3 ; i++ ) {
		lo[i] = mins[i] - 6;
		hi[i] = maxs[i] + 6;
	}
	num = trap_EntitiesInBox( lo, hi, list, 128 );
	for ( i = 0 ; i < num ; i++ ) {
		ent = &g_entities[list[i]];
		if ( !ent->inuse || ent->client ) {
			continue;
		}
		if ( ent->s.eType == ET_ITEM && ( ent->flags & FL_DROPPED_ITEM ) ) {
			ent->s.groundEntityNum = ENTITYNUM_NONE;	// G_RunItem lets it fall
		} else if ( ent->classname && !strcmp( ent->classname, "mine" ) && ent->takedamage && ent->die ) {
			ent->die( ent, ent, ent, 1, MOD_UNKNOWN );
		}
	}
}

// how high is the map at one of the points of a pad?
static qboolean G_BreakPadPoint( gentity_t *ent, int i, float *z ) {
	vec3_t		p, q;
	trace_t		tr;

	p[0] = ent->r.absmin[0] + ( ent->r.absmax[0] - ent->r.absmin[0] ) * ( i % PAD_GRID + 1 ) / ( PAD_GRID + 1 );
	p[1] = ent->r.absmin[1] + ( ent->r.absmax[1] - ent->r.absmin[1] ) * ( i / PAD_GRID + 1 ) / ( PAD_GRID + 1 );
	p[2] = ent->r.absmax[2] + 1;
	VectorCopy( p, q );
	q[2] = ent->r.absmin[2] - 64;
	trap_Trace( &tr, p, NULL, NULL, q, -1, CONTENTS_SOLID );
	*z = tr.endpos[2];
	return tr.fraction < 1 && !tr.startsolid;
}

// what the jump pads look like, before the first thing breaks
static void G_BreakLearnPads( void ) {
	int			i, k;
	gentity_t	*ent;

	if ( padsKnown ) {
		return;
	}
	padsKnown = qtrue;
	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities && numPads < MAX_PADS ; i++, ent++ ) {
		if ( !ent->inuse || ent->s.eType != ET_PUSH_TRIGGER ) {
			continue;
		}
		pads[numPads].ent = ent;
		pads[numPads].num = pads[numPads].lost = 0;
		for ( k = 0 ; k < PAD_GRID * PAD_GRID ; k++ ) {
			pads[numPads].used[k] = G_BreakPadPoint( ent, k, &pads[numPads].z[k] );
			pads[numPads].num += pads[numPads].used[k];
		}
		numPads++;
	}
}

/*
============
G_BreakPads

A jump pad with a third of it gone doesn't work, until it's repaired
============
*/
static void G_BreakPads( void ) {
	int			i, k, lost;
	gentity_t	*ent;
	float		z;

	for ( i = 0 ; i < numPads ; i++ ) {
		ent = pads[i].ent;
		lost = 0;
		if ( !ent->inuse || ent->s.eType != ET_PUSH_TRIGGER ) {
			pads[i].lost = 0;		// (one without a target removes itself)
			continue;
		}
		for ( k = 0 ; k < PAD_GRID * PAD_GRID ; k++ ) {
			if ( pads[i].used[k] && ( !G_BreakPadPoint( ent, k, &z ) || z < pads[i].z[k] - 4 ) ) {
				lost++;
			}
		}
		pads[i].lost = lost;
		if ( lost && lost * 3 >= pads[i].num ) {
			if ( ent->r.linked ) {
				trap_UnlinkEntity( ent );
			}
		} else if ( !ent->r.linked ) {
			trap_LinkEntity( ent );
		}
	}
}

// Add a neighbour to the list of nodes, if it's there and new
static void G_BreakVisit( int code, int comp ) {
	int		c = code >> 8, i;

	if ( brk.state[c] == BRK_GONE ) {
		return;
	}
	if ( brk.state[c] == BRK_WHOLE ) {
		i = brk.chunk[c].firstComp + comp;
		if ( seenComp[i] >= firstStamp ) {
			heldUp |= seenComp[i] != seenStamp;
			return;
		}
		seenComp[i] = seenStamp;
		nodePieces += brk.comp[i].pieces;
		code = NODE_COMP + i;
	} else {
		if ( !brk.alive[c][code & 255] ) {
			return;
		}
		if ( seenPiece[code] >= firstStamp ) {
			heldUp |= seenPiece[code] != seenStamp;
			return;
		}
		seenPiece[code] = seenStamp;
		nodePieces++;
	}
	if ( numNodes < ARRAY_LEN( nodes ) ) {
		nodes[numNodes++] = code;
	}
}

static int G_BreakCompChunk( int comp ) {
	int		c;

	for ( c = 0 ; c < brk.numChunks - 1 && comp >= brk.chunk[c + 1].firstComp ; c++ ) {
	}
	return c;
}

// how much hangs together with a section when nothing is broken
static int G_BreakIsland( int c ) {
	int		i, most = 0;

	for ( i = 0 ; i < brk.chunk[c].numComps ; i++ ) {
		if ( brk.comp[brk.chunk[c].firstComp + i].island > most ) {
			most = brk.comp[brk.chunk[c].firstComp + i].island;
		}
	}
	return most;
}

/*
============
G_BreakLoose

Everything that hangs together with this piece goes in "nodes". True if that's so
little that it should fall.
============
*/
static qboolean G_BreakLoose( int start ) {
	int			n, i, c, code, limit;
	brkCol_t	*col;
	brkPiece_t	*piece;
	brkLink_t	*l;
	unsigned short	*near;

	seenStamp++;
	numNodes = nodePieces = 0;
	heldUp = qfalse;
	limit = G_BreakIsland( start >> 8 ) / 2;
	if ( limit > BREAK_FALL_MAX ) {
		limit = BREAK_FALL_MAX;
	}
	G_BreakVisit( start, 0 );
	for ( n = 0 ; n < numNodes ; n++ ) {
		if ( nodePieces >= limit || heldUp ) {
			return qfalse;
		}
		code = nodes[n];
		if ( code >= NODE_COMP ) {
			c = G_BreakCompChunk( code - NODE_COMP );
			l = links + brk.chunk[c].firstLink;
			for ( i = 0 ; i < brk.chunk[c].numLinks ; i++, l++ ) {
				if ( l->comp == code - NODE_COMP - brk.chunk[c].firstComp ) {
					G_BreakVisit( l->other, l->otherComp );
				}
			}
			continue;
		}
		c = code >> 8;
		col = brk.col[c];
		piece = BRK_PIECE( col ) + ( code & 255 );
		near = BRK_NEAR( col ) + piece->firstNear;
		for ( i = 0 ; i < piece->numNear ; i++ ) {
			if ( near[i] >> 8 == c ) {
				G_BreakVisit( near[i], 0 );
			}
		}
		l = links + brk.chunk[c].firstLink;
		for ( i = 0 ; i < brk.chunk[c].numLinks ; i++, l++ ) {
			if ( l->piece == ( code & 255 ) ) {
				G_BreakVisit( l->other, l->otherComp );
			}
		}
	}
	return numNodes > 0 && nodePieces < limit && !heldUp;
}

/*
============
G_BreakFall

The pieces in "nodes" come down. "cut" is where they were cut off, "dir" which way the
shot went.
============
*/
static void G_BreakFall( vec3_t cut, vec3_t dir, gentity_t *attacker ) {
	int			i, k, c, duration, dist, topple;
	vec3_t		mins, maxs, lo, hi, mid, box, down, pivot, way;
	trace_t		tr;
	breakFall_t	*f;
	float		yaw, height;
	static byte	touched[BRK_CHUNKS];

	memset( touched, 0, sizeof( touched ) );
	ClearBounds( mins, maxs );
	for ( i = 0 ; i < numNodes ; i++ ) {
		c = nodes[i] >> 8;
		BG_BreakBounds( c, nodes[i] & 255, lo, hi );
		AddPointToBounds( lo, mins, maxs );
		AddPointToBounds( hi, mins, maxs );
		brk.alive[c][nodes[i] & 255] = 0;
		touched[c] = 1;
	}
	for ( k = 0 ; k < 3 ; k++ ) {
		mid[k] = ( mins[k] + maxs[k] ) * 0.5f;
		box[k] = ( maxs[k] - mins[k] ) * 0.35f;
	}

	// how far down is the floor?
	VectorCopy( mid, down );
	down[2] -= 4096;
	lo[0] = -box[0]; lo[1] = -box[1]; lo[2] = -1;
	VectorSet( hi, box[0], box[1], 1 );
	mid[2] = mins[2] + 2;
	trap_Trace( &tr, mid, lo, hi, down, ENTITYNUM_NONE, CONTENTS_SOLID );
	dist = tr.startsolid ? 0 : mid[2] - tr.endpos[2];
	if ( tr.fraction == 1 || ( tr.surfaceFlags & SURF_SKY ) ) {
		dist = 4096;
	}
	height = maxs[2] - mins[2];
	VectorSet( way, dir[0], dir[1], 0 );
	if ( VectorNormalize( way ) < 0.1f ) {
		yaw = random() * 360;
		AngleVectors( tv( 0, yaw, 0 ), way, NULL, NULL );
	} else {
		yaw = vectoyaw( way ) + crandom() * 25;
		AngleVectors( tv( 0, yaw, 0 ), way, NULL, NULL );
	}
	topple = dist < 56 && height > 28;
	VectorSet( pivot, mid[0], mid[1], mins[2] );
	if ( topple ) {
		// it tips over the far edge of what's left
		VectorMA( pivot, ( maxs[0] - mins[0] + maxs[1] - mins[1] ) * 0.15f, way, pivot );
		duration = BREAK_TOPPLE;
	} else if ( dist >= 4096 ) {
		duration = BREAK_VOID;
	} else {
		duration = 1000 * sqrt( 2.0f * dist / GRAVITY );
		if ( duration < 100 ) {
			duration = 100;
		}
	}

	fallId = ( fallId + 1 ) & 0xffff;
	for ( c = 0 ; c < brk.numChunks ; c++ ) {
		if ( !touched[c] ) {
			continue;
		}
		Com_sprintf( fallText[c], sizeof( fallText[c] ), " %i %i %i %i %i %i %i %i %i", fallId, level.time, duration,
			topple, (int)pivot[0], (int)pivot[1], (int)pivot[2], ( (int)yaw + 720 ) % 360, dist );
		fallTime[c] = level.time;
		lastHit[c] = level.time;
		dirty[c] = 1;
		for ( k = 0 ; k < brk.chunk[c].numPieces && !brk.alive[c][k] ; k++ ) {
		}
		if ( k == brk.chunk[c].numPieces ) {
			BG_BreakClose( c, BRK_GONE );
		}
	}
	G_BreakLoosen( mins, maxs );

	if ( dist >= 4096 ) {
		return;
	}
	f = &falls[0];
	for ( i = 0 ; i < BREAK_FALLS ; i++ ) {
		if ( falls[i].time < f->time ) {
			f = &falls[i];
		}
	}
	f->time = level.time + duration;
	f->pieces = nodePieces;
	f->attacker = attacker;
	VectorCopy( mins, f->mins );
	VectorCopy( maxs, f->maxs );
	f->mins[2] -= dist;
	f->maxs[2] = f->mins[2] + ( height < 64 ? height : 64 );
	if ( topple ) {
		VectorMA( pivot, height, way, down );
		VectorCopy( pivot, f->mins );
		VectorCopy( pivot, f->maxs );
		AddPointToBounds( down, f->mins, f->maxs );
		for ( k = 0 ; k < 2 ; k++ ) {
			f->mins[k] -= box[k];
			f->maxs[k] += box[k];
		}
		f->mins[2] -= dist + 8;
		f->maxs[2] = pivot[2] + 48;
	}
}

static void G_BreakLand( breakFall_t *f ) {
	int			i, num, list[128], damage;
	gentity_t	*ent, *attacker;

	f->time = 0;
	damage = BREAK_FALL_DAMAGE + f->pieces * 2;
	if ( damage > 250 ) {
		damage = 250;
	}
	attacker = f->attacker && f->attacker->inuse && f->attacker->client ? f->attacker : NULL;
	num = trap_EntitiesInBox( f->mins, f->maxs, list, 128 );
	for ( i = 0 ; i < num ; i++ ) {
		ent = &g_entities[list[i]];
		if ( ent->takedamage && ent->inuse ) {
			G_Damage( ent, attacker, attacker, NULL, NULL, damage, DAMAGE_NO_KNOCKBACK, MOD_CRUSH );
		}
	}
}

/*
============
G_BreakTake

This piece is gone. What touched it goes in "around", which holds "num" already.
============
*/
static int G_BreakTake( int c, int piece, int *around, int num, int max ) {
	vec3_t		mins, maxs;
	brkPiece_t	*p;
	brkLink_t	*l;
	int			i;
	unsigned short	*near;

	BG_BreakBounds( c, piece, mins, maxs );
	brk.alive[c][piece] = 0;
	lastHit[c] = level.time;
	dirty[c] = 1;

	// next to another section: that one has to show what's inside too
	l = links + brk.chunk[c].firstLink;
	for ( i = 0 ; i < brk.chunk[c].numLinks ; i++, l++ ) {
		if ( l->piece == piece ) {
			if ( brk.state[l->other >> 8] == BRK_WHOLE ) {
				G_BreakOpen( l->other >> 8 );
			}
			if ( num < max ) {
				around[num++] = l->other;
			}
		}
	}
	p = BRK_PIECE( brk.col[c] ) + piece;		// (opening another one doesn't move it, repairing one does)
	near = BRK_NEAR( brk.col[c] ) + p->firstNear;
	for ( i = 0 ; i < p->numNear && num < max ; i++ ) {
		if ( near[i] >> 8 == c ) {
			around[num++] = near[i];
			if ( random() < BREAK_CRACK && hits[c][near[i] & 255] < BREAK_HITS - 1 ) {
				hits[c][near[i] & 255]++;		// cracks run into the pieces around it
			}
		}
	}
	G_BreakLoosen( mins, maxs );
	return num;
}

/*
============
G_BreakRemove

These pieces are gone. Whatever they held up falls.
============
*/
static void G_BreakRemove( const int *codes, int numCodes, vec3_t dir, gentity_t *attacker ) {
	static int	around[2048];
	int			i, k, c, n, again, opened, num;
	vec3_t		mid;

	if ( !numCodes ) {
		return;
	}
	G_BreakCodeMiddle( codes[0], mid );
	for ( i = 0 ; i < numCodes ; i++ ) {
		lastHit[codes[i] >> 8] = level.time;		// so none of these is repaired to make room for another
	}
	num = 0;
	for ( i = 0 ; i < numCodes ; i++ ) {
		c = codes[i] >> 8;
		if ( brk.state[c] == BRK_BROKEN && brk.alive[c][codes[i] & 255] ) {
			num = G_BreakTake( c, codes[i] & 255, around, num, ARRAY_LEN( around ) );
		}
	}

	firstStamp = seenStamp + 1;
	for ( i = 0 ; i < num ; i++ ) {
		k = around[i];
		if ( brk.state[k >> 8] != BRK_BROKEN || !brk.alive[k >> 8][k & 255] ) {
			continue;
		}
		for ( again = 0 ; again < 40 && G_BreakLoose( k ) ; again++ ) {
			// whole sections in it have to be in pieces first: then look again
			opened = 0;
			for ( n = 0 ; n < numNodes ; n++ ) {
				if ( nodes[n] >= NODE_COMP ) {
					if ( !G_BreakOpen( G_BreakCompChunk( nodes[n] - NODE_COMP ) ) ) {
						opened = -1;
						break;
					}
					opened = 1;
				}
			}
			if ( opened < 0 ) {
				break;				// no room for it: it stays up
			}
			if ( opened ) {
				firstStamp = seenStamp + 1;
			} else {
				G_BreakFall( mid, dir, attacker );
				break;
			}
		}
	}
	G_BreakPads();
	for ( i = 0 ; i < numCodes ; i++ ) {
		if ( random() < SPIDER_CHANCE && brk.col[codes[i] >> 8] ) {
			G_BreakCodeMiddle( codes[i], mid );
			G_SpiderHole( mid, dir );
			break;
		}
	}
	for ( i = 0 ; i < numCodes ; i++ ) {
		c = codes[i] >> 8;
		if ( brk.state[c] == BRK_BROKEN ) {
			for ( k = 0 ; k < brk.chunk[c].numPieces && !brk.alive[c][k] ; k++ ) {
			}
			if ( k == brk.chunk[c].numPieces ) {
				BG_BreakClose( c, BRK_GONE );
			}
		}
	}
}

/*
============
G_BreakShot

The lightning gun hit something: call this right after the trap_Trace that found it
============
*/
void G_BreakShot( const vec3_t point, vec3_t dir, gentity_t *attacker, int power ) {
	int			c = shotChunk, piece = shotPiece, i, extra, num, codes[16];
	vec3_t		p, lo, hi;
	float		d, best, a;

	if ( !breakable || c < 0 || !mm_break.integer || !G_BreakOpen( c ) ) {
		return;
	}
	if ( piece < 0 ) {
		// the section was still whole: which piece is it?
		VectorMA( point, 3, dir, p );
		best = 1e9f;
		for ( i = 0 ; i < brk.chunk[c].numPieces ; i++ ) {
			int		k;

			BG_BreakBounds( c, i, lo, hi );
			d = 0;
			for ( k = 0 ; k < 3 ; k++ ) {
				a = p[k] < lo[k] ? lo[k] - p[k] : p[k] > hi[k] ? p[k] - hi[k] : 0;
				d += a * a * 16;
				a = p[k] - ( lo[k] + hi[k] ) * 0.5f;
				d += a * a * 0.05f;
			}
			if ( d < best ) {
				best = d;
				piece = i;
			}
		}
	}
	if ( piece < 0 || !brk.alive[c][piece] ) {
		return;
	}
	lastHit[c] = level.time;
	hits[c][piece] += power;
	if ( hits[c][piece] >= BREAK_HITS ) {
		// more, close to it: the beam makes a hole that you can walk through
		codes[0] = BRK_CODE( c, piece );
		num = 1;
		for ( extra = ( BREAK_EXTRA + 1 ) * power - 1 ; extra > 0 && num < ARRAY_LEN( codes ) ; extra-- ) {
			best = BREAK_SPREAD * BREAK_SPREAD * ( power > 1 ? 2 : 1 );
			piece = -1;
			for ( i = 0 ; i < brk.chunk[c].numPieces ; i++ ) {
				int		k;

				if ( !brk.alive[c][i] || hits[c][i] + power < BREAK_HITS ) {
					continue;
				}
				for ( k = 0 ; k < num && codes[k] != BRK_CODE( c, i ) ; k++ ) {
				}
				if ( k < num ) {
					continue;
				}
				BG_BreakBounds( c, i, lo, hi );
				d = 0;
				for ( k = 0 ; k < 3 ; k++ ) {
					a = point[k] < lo[k] ? lo[k] - point[k] : point[k] > hi[k] ? point[k] - hi[k] : 0;
					d += a * a;
				}
				if ( d < best ) {
					best = d;
					piece = i;
				}
			}
			if ( piece < 0 ) {
				break;
			}
			codes[num++] = BRK_CODE( c, piece );
		}
		G_BreakRemove( codes, num, dir, attacker );
	}
}

// ------------------------------------------------------------ explosions

/*
============
G_BreakBlast

Something exploded here. "percent" of what the lightning gun breaks in a second.
Not right away: mines can set off each other, and a MIRV has 36 explosions at once.
============
*/
void G_BreakBlast( const vec3_t origin, gentity_t *attacker, float percent ) {
	breakBlast_t	*b;
	float			pieces = percent * BREAK_SECOND / 100;

	if ( !breakable || !mm_break.integer || numBlasts == MAX_BLASTS || percent <= 0 ) {
		return;
	}
	if ( attacker && attacker->client && attacker->client->ps.powerups[PW_QUAD] > level.time ) {
		pieces *= BREAK_QUAD;
	}
	// 3.125 pieces: 3, and sometimes 4
	if ( random() < pieces - (int)pieces ) {
		pieces += 1;
	}
	if ( pieces < 1 ) {
		return;
	}
	b = &blasts[( firstBlast + numBlasts++ ) % MAX_BLASTS];
	VectorCopy( origin, b->origin );
	b->attacker = attacker && attacker->client ? attacker : NULL;
	b->pieces = pieces;
	if ( b->pieces > BLAST_PIECES ) {
		b->pieces = BLAST_PIECES;
	}
}

static void G_BreakRunBlast( breakBlast_t *b ) {
	int			codes[BLAST_PIECES];
	float		range[BLAST_PIECES];
	int			c, i, k, num;
	float		radius, d;
	vec3_t		lo, hi, mid, dir;

	// a hole of about that many pieces, and a bit more: some of it is air
	for ( radius = 1 ; radius * radius * radius < b->pieces ; radius += 0.1f ) {
	}
	radius = BLAST_NEAR + BLAST_SIZE * radius;		// (the cube root; there's no pow() in here)
	num = 0;
	for ( c = 0 ; c < brk.numChunks ; c++ ) {
		for ( i = 0 ; i < 3 ; i++ ) {
			if ( b->origin[i] + radius < brk.chunk[c].mins[i] || b->origin[i] - radius > brk.chunk[c].maxs[i] ) {
				break;
			}
		}
		if ( i < 3 || brk.state[c] == BRK_GONE ) {
			continue;
		}
		if ( brk.state[c] == BRK_WHOLE ) {
			// is it really that close, or only its box?
			for ( i = 0 ; i < 3 ; i++ ) {
				lo[i] = b->origin[i] - radius * 0.6f;
				hi[i] = b->origin[i] + radius * 0.6f;
			}
			if ( !sections[c] || !trap_EntityContact( lo, hi, sections[c] ) || !G_BreakOpen( c ) ) {
				continue;
			}
		}
		for ( i = 0 ; i < brk.chunk[c].numPieces ; i++ ) {
			if ( !brk.alive[c][i] ) {
				continue;
			}
			BG_BreakBounds( c, i, lo, hi );
			d = 0;
			for ( k = 0 ; k < 3 ; k++ ) {
				float	a = b->origin[k] < lo[k] ? lo[k] - b->origin[k] : b->origin[k] > hi[k] ? b->origin[k] - hi[k] : 0;

				d += a * a;
				mid[k] = ( lo[k] + hi[k] ) * 0.5f;
			}
			if ( d > radius * radius ) {
				continue;
			}
			d += DistanceSquared( mid, b->origin ) * 0.5f;
			if ( num == b->pieces && d >= range[num - 1] ) {
				continue;
			}
			// the closest ones, in order
			k = num < b->pieces ? num++ : num - 1;
			for ( ; k > 0 && range[k - 1] > d ; k-- ) {
				range[k] = range[k - 1];
				codes[k] = codes[k - 1];
			}
			range[k] = d;
			codes[k] = BRK_CODE( c, i );
		}
	}
	// (making room for a section can have repaired another one)
	for ( i = k = 0 ; i < num ; i++ ) {
		if ( brk.state[codes[i] >> 8] == BRK_BROKEN ) {
			codes[k++] = codes[i];
		}
	}
	if ( !k ) {
		return;
	}
	G_BreakCodeMiddle( codes[k / 2], mid );
	VectorSubtract( mid, b->origin, dir );
	VectorNormalize( dir );
	G_BreakRemove( codes, k, dir, b->attacker && b->attacker->inuse && b->attacker->client ? b->attacker : NULL );
}

// ------------------------------------------------------------ repairs (g_skull.c)

// is this piece, of any section, there?
static qboolean G_BreakThere( int code ) {
	int		c = code >> 8;

	return brk.state[c] == BRK_WHOLE || ( brk.state[c] == BRK_BROKEN && brk.alive[c][code & 255] );
}

// nobody in the way?
static qboolean G_BreakFree( int code ) {
	int			i;
	vec3_t		lo, hi;
	gentity_t	*ent;

	BG_BreakBounds( code >> 8, code & 255, lo, hi );
	for ( i = 0, ent = g_entities ; i < level.maxclients ; i++, ent++ ) {
		if ( ent->inuse && ent->r.linked && ent->health > 0 && ent->client->sess.sessionTeam != TEAM_SPECTATOR
			&& ent->r.absmin[0] < hi[0] + BREAK_ROOM && ent->r.absmax[0] > lo[0] - BREAK_ROOM
			&& ent->r.absmin[1] < hi[1] + BREAK_ROOM && ent->r.absmax[1] > lo[1] - BREAK_ROOM
			&& ent->r.absmin[2] < hi[2] + BREAK_ROOM && ent->r.absmax[2] > lo[2] - BREAK_ROOM ) {
			return qfalse;
		}
	}
	return qtrue;
}

qboolean G_BreakCanFix( int code ) {
	int		c = code >> 8;

	return breakable && mm_repairwait.integer > 0 && brk.state[c] == BRK_BROKEN && !brk.alive[c][code & 255]
		&& level.time - lastHit[c] > mm_repairwait.integer * 1000 && G_BreakFree( code );
}

void G_BreakCodeMiddle( int code, vec3_t mid ) {
	vec3_t	lo, hi;

	if ( brk.col[code >> 8] ) {
		BG_BreakBounds( code >> 8, code & 255, lo, hi );
		VectorAdd( lo, hi, mid );
		VectorScale( mid, 0.5f, mid );
	}
}

/*
============
G_BreakToFixIn

The missing piece of section c that's closest to "near" and touches something that's
still there: repairs grow, nothing hangs in the air. "loose": any missing piece will do.
"other" is where the other skull works: stay away from there ("apart"), or else take
the piece that's furthest from it. "box": only what touches that (NULL: anything).
============
*/
static int G_BreakToFixIn( int c, const vec3_t near, int avoid, const float *other, qboolean apart, qboolean loose,
						   vec3_t *box, qboolean *blocked ) {
	static byte		touches[BRK_PIECES];
	int				i, k, best;
	brkLink_t		*l;
	brkPiece_t		*piece;
	unsigned short	*n;
	vec3_t			mid, lo, hi;
	float			d, bestDist;

	memset( touches, loose, sizeof( touches ) );
	l = links + brk.chunk[c].firstLink;
	k = loose;
	for ( i = 0 ; i < brk.chunk[c].numLinks ; i++, l++ ) {
		if ( G_BreakThere( l->other ) ) {
			touches[l->piece & 255] = 1;
			k = 1;
		}
	}
	if ( brk.state[c] == BRK_GONE ) {
		// nothing of it is loaded; only do that when there's something to hold on to
		if ( !k || !BG_BreakOpen( c ) ) {
			return -1;
		}
		memset( brk.alive[c], 0, BRK_PIECES );
		memset( hits[c], 0, BRK_PIECES );
	}
	best = -1;
	bestDist = 0;
	piece = BRK_PIECE( brk.col[c] );
	for ( i = 0 ; i < brk.chunk[c].numPieces ; i++, piece++ ) {
		if ( brk.alive[c][i] || BRK_CODE( c, i ) == avoid ) {
			continue;
		}
		n = BRK_NEAR( brk.col[c] ) + piece->firstNear;
		for ( k = 0 ; k < piece->numNear && !touches[i] ; k++ ) {
			touches[i] = G_BreakThere( n[k] );
		}
		if ( !touches[i] ) {
			continue;
		}
		if ( box ) {
			BG_BreakBounds( c, i, lo, hi );
			if ( !BoundsIntersect( lo, hi, box[0], box[1] ) ) {
				continue;
			}
		}
		if ( G_SkullFixing( BRK_CODE( c, i ) ) ) {
			*blocked = qtrue;
			continue;
		}
		G_BreakCodeMiddle( BRK_CODE( c, i ), mid );
		d = DistanceSquared( mid, near );
		if ( other && apart && DistanceSquared( mid, other ) < BREAK_APART * BREAK_APART ) {
			continue;
		}
		if ( other && !apart ) {
			d = -DistanceSquared( mid, other );
		}
		if ( best >= 0 && d >= bestDist ) {
			continue;
		}
		if ( !G_BreakFree( BRK_CODE( c, i ) ) ) {
			*blocked = qtrue;
			continue;
		}
		best = i;
		bestDist = d;
	}
	return best < 0 ? -1 : BRK_CODE( c, best );
}

/*
============
G_BreakToFix

Something to repair, in the section closest to "near". "avoid" is what the other eye does,
"other" where the other skull works (NULL: nowhere).
============
*/
qboolean G_BreakToFix( const vec3_t near, int avoid, const float *other, int *code ) {
	static byte	done[BRK_CHUNKS];
	int			c, i, best, pass;
	float		d, a, bestDist;
	qboolean	blocked = qfalse;

	if ( !breakable || mm_repairwait.integer <= 0 ) {
		return qfalse;
	}
	// away from the other skull; then anywhere; then also what isn't connected to anything
	for ( pass = other ? 0 : 1 ; pass < 3 && ( pass < 2 || !blocked ) ; pass++ ) {
		memset( done, 0, sizeof( done ) );
		while ( 1 ) {
			best = -1;
			bestDist = 0;
			for ( c = 0 ; c < brk.numChunks ; c++ ) {
				if ( done[c] || brk.state[c] == BRK_WHOLE || level.time - lastHit[c] <= mm_repairwait.integer * 1000 ) {
					continue;
				}
				d = 0;
				for ( i = 0 ; i < 3 ; i++ ) {
					a = near[i] < brk.chunk[c].mins[i] ? brk.chunk[c].mins[i] - near[i]
						: near[i] > brk.chunk[c].maxs[i] ? near[i] - brk.chunk[c].maxs[i] : 0;
					d += a * a;
				}
				if ( other && pass == 1 ) {
					// nothing away from the other skull: the section that's furthest from it
					for ( i = 0, d = 0 ; i < 3 ; i++ ) {
						a = ( brk.chunk[c].mins[i] + brk.chunk[c].maxs[i] ) * 0.5f - other[i];
						d -= a * a;
					}
				}
				if ( best < 0 || d < bestDist ) {
					best = c;
					bestDist = d;
				}
			}
			if ( best < 0 ) {
				break;
			}
			done[best] = 1;
			i = G_BreakToFixIn( best, near, avoid, other, pass == 0, pass == 2, NULL, &blocked );
			if ( i >= 0 ) {
				*code = i;
				return qtrue;
			}
		}
	}
	return qfalse;
}

// the surface of a jump pad
static void G_BreakPadBox( int pad, vec3_t *box ) {
	int		k;
	float	z;

	VectorCopy( pads[pad].ent->r.absmin, box[0] );
	VectorCopy( pads[pad].ent->r.absmax, box[1] );
	box[0][2] = 99999;
	box[1][2] = -99999;
	for ( k = 0 ; k < PAD_GRID * PAD_GRID ; k++ ) {
		if ( pads[pad].used[k] ) {
			z = pads[pad].z[k];
			box[0][2] = z - 2 < box[0][2] ? z - 2 : box[0][2];
			box[1][2] = z + 1 > box[1][2] ? z + 1 : box[1][2];
		}
	}
}

// is a skull repairing something in this box?
static qboolean G_BreakTaken( vec3_t *box ) {
	int			i, k, c, num;
	vec3_t		lo, hi;
	byte		near[BRK_CHUNKS];

	num = BG_BreakNear( box[0], box[1], near );
	for ( i = 0 ; i < num ; i++ ) {
		c = near[i];
		for ( k = 0 ; brk.state[c] == BRK_BROKEN && k < brk.chunk[c].numPieces ; k++ ) {
			if ( !brk.alive[c][k] && G_SkullFixing( BRK_CODE( c, k ) ) ) {
				BG_BreakBounds( c, k, lo, hi );
				if ( BoundsIntersect( lo, hi, box[0], box[1] ) ) {
					return qtrue;
				}
			}
		}
	}
	return qfalse;
}

// The best missing piece in this box
static int G_BreakToFixBox( vec3_t *box, const vec3_t mid, int avoid, qboolean loose, qboolean *blocked ) {
	int			i, c, num, code;
	byte		near[BRK_CHUNKS];

	num = BG_BreakNear( box[0], box[1], near );
	for ( i = 0 ; i < num ; i++ ) {
		c = near[i];
		if ( brk.state[c] == BRK_WHOLE || level.time - lastHit[c] <= mm_repairwait.integer * 1000 ) {
			continue;
		}
		code = G_BreakToFixIn( c, mid, avoid, NULL, qfalse, loose, box, blocked );
		if ( code >= 0 ) {
			return code;
		}
	}
	return -1;
}

// Something to repair for this pad. -1: nothing, or it has to wait
static int G_BreakToFixPad( int pad, int avoid ) {
	int			code, i;
	qboolean	blocked = qfalse, ignore = qfalse;
	vec3_t		box[2], around[2], mid;

	G_BreakPadBox( pad, box );
	VectorAdd( box[0], box[1], mid );
	VectorScale( mid, 0.5f, mid );
	code = G_BreakToFixBox( box, mid, avoid, qfalse, &blocked );
	if ( code >= 0 || !pads[pad].lost || ( blocked && !G_BreakTaken( box ) ) ) {
		return code;			// (only its edge, or someone stands there: do something else)
	}
	// Nothing there to hold on to, or the other lasers do all that can be done now: what's
	// right around it, and if that doesn't help just put it back
	for ( i = 0 ; i < 3 ; i++ ) {
		around[0][i] = box[0][i] - PAD_AROUND;
		around[1][i] = box[1][i] + PAD_AROUND;
	}
	code = G_BreakToFixBox( around, mid, avoid, qfalse, &ignore );
	if ( code < 0 ) {
		code = G_BreakToFixBox( box, mid, avoid, qtrue, &ignore );
	}
	return code;
}

/*
============
G_BreakToFixPads

Jump pads go first: those that don't work, then those with some of it gone, then the
closest to "near". The pad that the other skull works on ("otherPad") only when it's the
only one. Returns the pad, -1 = none has something to do.
============
*/
int G_BreakToFixPads( const vec3_t near, int otherPad, int *codes ) {
	static byte	done[MAX_PADS];
	int			i, best;
	float		d, bestDist;
	vec3_t		mid;

	if ( !breakable || mm_repairwait.integer <= 0 ) {
		return -1;
	}
	memset( done, 0, sizeof( done ) );
	while ( 1 ) {
		best = -1;
		bestDist = 0;
		for ( i = 0 ; i < numPads ; i++ ) {
			if ( done[i] || !pads[i].num || !pads[i].ent->inuse ) {
				continue;
			}
			VectorAdd( pads[i].ent->r.absmin, pads[i].ent->r.absmax, mid );
			VectorScale( mid, 0.5f, mid );
			d = Distance( mid, near );
			if ( pads[i].ent->r.linked ) {
				d += pads[i].lost ? 100000 : 400000;	// (400000: at most a bit of its edge)
			}
			if ( i == otherPad ) {
				d += 200000;
			}
			if ( best < 0 || d < bestDist ) {
				best = i;
				bestDist = d;
			}
		}
		if ( best < 0 ) {
			return -1;
		}
		done[best] = 1;
		codes[0] = G_BreakToFixPad( best, -1 );
		if ( codes[0] >= 0 ) {
			codes[1] = G_BreakToFixPad( best, codes[0] );
			return best;
		}
	}
	return -1;
}

// a piece is back
void G_BreakFix( int code ) {
	int		c = code >> 8;

	brk.alive[c][code & 255] = 1;
	hits[c][code & 255] = 0;
	dirty[c] = 1;
	G_BreakPads();
}

// Sections with all their pieces can be whole again, once what's next to them is there
// too (until then you can see their sides)
static void G_BreakTidy( void ) {
	int			c, i;
	brkLink_t	*l;

	for ( c = 0 ; c < brk.numChunks ; c++ ) {
		if ( brk.state[c] != BRK_BROKEN || level.time - lastHit[c] < 1000 ) {
			continue;
		}
		for ( i = 0 ; i < brk.chunk[c].numPieces && brk.alive[c][i] ; i++ ) {
		}
		if ( i < brk.chunk[c].numPieces ) {
			continue;
		}
		l = links + brk.chunk[c].firstLink;
		for ( i = 0 ; i < brk.chunk[c].numLinks && G_BreakThere( l->other ) ; i++, l++ ) {
		}
		if ( i == brk.chunk[c].numLinks ) {
			G_BreakHeal( c );
		}
	}
}

/*
============
G_BreakFrame
============
*/
void G_BreakFrame( void ) {
	int			i, c, sent, best;
	char		text[256];
	static int	nextHeal;

	if ( !breakable ) {
		return;
	}
	for ( i = 0 ; i < BREAK_FALLS ; i++ ) {
		if ( falls[i].time && level.time >= falls[i].time ) {
			G_BreakLand( &falls[i] );
		}
	}
	for ( i = 0 ; i < BLAST_FRAME && numBlasts > 0 ; i++ ) {
		breakBlast_t	b = blasts[firstBlast];

		firstBlast = ( firstBlast + 1 ) % MAX_BLASTS;
		numBlasts--;
		G_BreakRunBlast( &b );
	}
	if ( level.time >= nextHeal || nextHeal > level.time + 1000 ) {
		nextHeal = level.time + 250;
		G_BreakTidy();
		// without skulls: what has been left alone long enough, the lowest first
		best = -1;
		for ( c = 0 ; c < brk.numChunks && !G_SkullCount() ; c++ ) {
			if ( brk.state[c] != BRK_WHOLE && level.time - lastHit[c] > BREAK_HEAL
				&& ( best < 0 || brk.chunk[c].mins[2] < brk.chunk[best].mins[2] ) && !G_BreakBusy( c ) ) {
				best = c;
			}
		}
		if ( best >= 0 ) {
			G_BreakHeal( best );
		}
	}
	// tell the players
	for ( i = sent = 0 ; i < brk.numChunks && sent < BREAK_SEND ; i++ ) {
		c = ( nextDirty + i ) % brk.numChunks;
		if ( fallTime[c] && level.time - fallTime[c] > 2000 ) {
			fallTime[c] = 0;		// (no need to send that again)
		}
		if ( !dirty[c] ) {
			continue;
		}
		dirty[c] = 0;
		BG_BreakWrite( c, text );
		if ( fallTime[c] && text[0] ) {
			Q_strcat( text, sizeof( text ), fallText[c] );
		}
		trap_SetConfigstring( CS_BREAK + c, text );
		sent++;
	}
	if ( brk.numChunks ) {
		nextDirty = ( nextDirty + i ) % brk.numChunks;
	}
}

// For the live switch: what's broken stays broken (only if the map itself is the same)
void G_BreakSave( void (*put)( const char *text ) ) {
	int		c;
	char	text[256];

	for ( c = 0 ; breakable && c < brk.numChunks ; c++ ) {
		BG_BreakWrite( c, text );
		if ( text[0] ) {
			put( va( "broken %i %i %s\n", brk.numPieces, c, text ) );
		}
	}
}

void G_BreakLoad( int pieces, int c, const char *text ) {
	static byte	alive[BRK_PIECES];

	if ( !breakable || pieces != brk.numPieces || c < 0 || c >= brk.numChunks ) {
		return;
	}
	G_BreakLearnPads();
	if ( !BG_BreakOpen( c ) ) {
		return;
	}
	lastHit[c] = level.time;
	if ( BG_BreakParse( c, text, alive ) == BRK_GONE ) {
		BG_BreakClose( c, BRK_GONE );
	} else {
		memcpy( brk.alive[c], alive, BRK_PIECES );
	}
	G_BreakHide( c );
	G_BreakPads();
}
