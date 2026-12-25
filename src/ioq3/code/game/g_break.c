// minimods: the breakable map, server side (see bg_break.h).
//
// The lightning gun knocks pieces out of the map where it hits. What isn't
// connected to the rest any more falls down. A section that nobody hits for
// mm_breakheal seconds is whole again, once nobody is in the way.

#include "g_local.h"
#include "bg_break.h"

#define BREAK_HITS			2			// shots of the lightning gun for one piece
#define BREAK_CRACK			0.6f		// chance that a piece takes a neighbour halfway with it
#define BREAK_SPREAD		13			// the beam also hits pieces this close to where it lands
#define BREAK_SEND			6			// most config strings per frame: more at once and players lose the connection
#define BREAK_FALL_MAX		900			// bigger parts than this don't fall
#define BREAK_FALLS			8
#define BREAK_TOPPLE		1000		// ms for a pillar to fall over
#define BREAK_VOID			3000		// ms that something falls when there's no floor below
#define BREAK_FALL_DAMAGE	40			// and more for every piece
#define GRAVITY				DEFAULT_GRAVITY

#define NODE_COMP			0x10000		// a node: a piece (BRK_CODE), or this + a loose part of a whole section

typedef struct {
	int			time;					// when it lands, 0 = free
	vec3_t		mins, maxs;
	int			pieces;
	gentity_t	*attacker;
} breakFall_t;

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
	seenStamp = nextDirty = fallId = 0;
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

/*
============
G_BreakPads

Jump pads without a floor under them don't work
============
*/
static void G_BreakPads( void ) {
	int			i;
	gentity_t	*ent;
	vec3_t		p, q;
	trace_t		tr;

	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( !ent->inuse || ent->s.eType != ET_PUSH_TRIGGER ) {
			continue;
		}
		p[0] = ( ent->r.absmin[0] + ent->r.absmax[0] ) * 0.5f;
		p[1] = ( ent->r.absmin[1] + ent->r.absmax[1] ) * 0.5f;
		p[2] = ent->r.absmax[2] + 1;
		VectorCopy( p, q );
		q[2] = ent->r.absmin[2] - 40;
		trap_Trace( &tr, p, NULL, NULL, q, -1, MASK_SOLID );
		if ( tr.fraction == 1 && !tr.startsolid ) {
			if ( ent->r.linked ) {
				ent->s.generic1 = 1;
				trap_UnlinkEntity( ent );
			}
		} else if ( ent->s.generic1 && !ent->r.linked ) {
			ent->s.generic1 = 0;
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
G_BreakRemove

This piece is gone. Whatever it held up falls.
============
*/
static void G_BreakRemove( int c, int piece, vec3_t dir, gentity_t *attacker ) {
	vec3_t		mins, maxs, mid;
	brkPiece_t	*p;
	brkLink_t	*l;
	int			i, k, again, num, list[64];
	unsigned short	*near;

	BG_BreakBounds( c, piece, mins, maxs );
	for ( k = 0 ; k < 3 ; k++ ) {
		mid[k] = ( mins[k] + maxs[k] ) * 0.5f;
	}
	brk.alive[c][piece] = 0;
	lastHit[c] = level.time;
	dirty[c] = 1;

	// next to another section: that one has to show what's inside too
	l = links + brk.chunk[c].firstLink;
	num = 0;
	for ( i = 0 ; i < brk.chunk[c].numLinks ; i++, l++ ) {
		if ( l->piece == piece ) {
			if ( brk.state[l->other >> 8] == BRK_WHOLE ) {
				G_BreakOpen( l->other >> 8 );
			}
			if ( num < ARRAY_LEN( list ) ) {
				list[num++] = l->other;
			}
		}
	}
	p = BRK_PIECE( brk.col[c] ) + piece;		// (opening another one doesn't move it, repairing one does)
	near = BRK_NEAR( brk.col[c] ) + p->firstNear;
	for ( i = 0 ; i < p->numNear && num < ARRAY_LEN( list ) ; i++ ) {
		if ( near[i] >> 8 == c ) {
			list[num++] = near[i];
			if ( random() < BREAK_CRACK && hits[c][near[i] & 255] < BREAK_HITS - 1 ) {
				hits[c][near[i] & 255]++;		// cracks run into the pieces around it
			}
		}
	}
	G_BreakLoosen( mins, maxs );

	firstStamp = seenStamp + 1;
	for ( i = 0 ; i < num ; i++ ) {
		k = list[i];
		if ( brk.state[k >> 8] != BRK_BROKEN || !brk.alive[k >> 8][k & 255] ) {
			continue;
		}
		for ( again = 0 ; again < 40 && G_BreakLoose( k ) ; again++ ) {
			// whole sections in it have to be in pieces first: then look again
			int		n, opened = 0;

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
			}
			if ( !opened ) {
				G_BreakFall( mid, dir, attacker );
				break;
			}
		}
	}
	G_BreakPads();
	if ( brk.state[c] == BRK_BROKEN ) {
		for ( k = 0 ; k < brk.chunk[c].numPieces && !brk.alive[c][k] ; k++ ) {
		}
		if ( k == brk.chunk[c].numPieces ) {
			BG_BreakClose( c, BRK_GONE );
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
	int			c = shotChunk, piece = shotPiece, i;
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
		G_BreakRemove( c, piece, dir, attacker );
		// one more, close to it: a beam makes a hole that you can see through
		best = BREAK_SPREAD * BREAK_SPREAD;
		piece = -1;
		for ( i = 0 ; brk.state[c] == BRK_BROKEN && i < brk.chunk[c].numPieces ; i++ ) {
			int		k;

			if ( !brk.alive[c][i] || hits[c][i] + power < BREAK_HITS ) {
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
		if ( piece >= 0 ) {
			G_BreakRemove( c, piece, dir, attacker );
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
	// what has been left alone long enough: the lowest first, so that nothing hangs in the air
	if ( mm_breakheal.integer > 0 && ( level.time >= nextHeal || nextHeal > level.time + 1000 ) ) {
		nextHeal = level.time + 250;
		best = -1;
		for ( c = 0 ; c < brk.numChunks ; c++ ) {
			if ( brk.state[c] != BRK_WHOLE && level.time - lastHit[c] > mm_breakheal.integer * 1000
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

	if ( !breakable || pieces != brk.numPieces || c < 0 || c >= brk.numChunks || !BG_BreakOpen( c ) ) {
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
