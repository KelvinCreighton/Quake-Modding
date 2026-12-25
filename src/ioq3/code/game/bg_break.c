// minimods: the breakable map, see bg_break.h

#include "../qcommon/q_shared.h"
#include "bg_public.h"
#include "bg_break.h"

// both the game and cgame have these
int		trap_FS_FOpenFile( const char *qpath, fileHandle_t *f, fsMode_t mode );
void	trap_FS_Read( void *buffer, int len, fileHandle_t f );
void	trap_FS_FCloseFile( fileHandle_t f );

#define SURFACE_CLIP_EPSILON	0.125f		// like the engine

breakMap_t	brk;

static int	colPool[BRK_COL_POOL / 4];
static char	brkFolder[MAX_QPATH];

// a file of this map, into "to". Returns its size, 0 if that didn't work
int BG_BreakRead( const char *file, void *to, int size ) {
	fileHandle_t	f;
	int				len;

	len = trap_FS_FOpenFile( va( "%s/%s", brkFolder, file ), &f, FS_READ );
	if ( !f ) {
		return 0;
	}
	if ( len > 0 && len <= size ) {
		trap_FS_Read( to, len, f );
	} else {
		len = 0;
	}
	trap_FS_FCloseFile( f );
	return len;
}

/*
============
BG_BreakInit

Every map: is this one breakable? "links" (BRK_LINKS of them) only for the server
============
*/
qboolean BG_BreakInit( const char *map, brkLink_t *links ) {
	int				*head, *p, len;

	memset( &brk, 0, sizeof( brk ) );
	Com_sprintf( brkFolder, sizeof( brkFolder ), "break/%s", map );
	len = BG_BreakRead( "index.dat", colPool, sizeof( colPool ) );
	head = colPool;
	if ( len < 32 || head[0] != BRK_MAGIC ) {
		return qfalse;
	}
	if ( head[1] > BRK_CHUNKS || head[3] > BRK_COMPS || head[4] > BRK_LINKS
		|| len != 32 + head[1] * sizeof( brkChunk_t ) + head[3] * sizeof( brkComp_t ) + head[4] * sizeof( brkLink_t ) ) {
		Com_Printf( S_COLOR_YELLOW "break: %s doesn't fit this version\n", brkFolder );
		return qfalse;
	}
	p = head + 8;
	memcpy( brk.chunk, p, head[1] * sizeof( brkChunk_t ) );
	p += head[1] * sizeof( brkChunk_t ) / 4;
	memcpy( brk.comp, p, head[3] * sizeof( brkComp_t ) );
	p += head[3] * sizeof( brkComp_t ) / 4;
	if ( links ) {
		memcpy( links, p, head[4] * sizeof( brkLink_t ) );
	}
	brk.firstModel = head[2];
	brk.numComps = head[3];
	brk.numLinks = head[4];
	brk.numMarks = head[5];
	brk.numNames = head[6];
	brk.numPieces = head[7];
	brk.numChunks = head[1];
	return qtrue;
}

qboolean BG_BreakOpen( int chunk ) {
	int		size = brk.chunk[chunk].colSize;

	if ( !brk.col[chunk] ) {
		if ( brk.numLoaded >= BRK_LOADED || brk.colUsed + size > sizeof( colPool )
			|| brk.visUsed + brk.chunk[chunk].visSize > BRK_VIS_POOL
			|| BG_BreakRead( va( "%03i.col", chunk ), (byte *)colPool + brk.colUsed, size ) != size ) {
			return qfalse;
		}
		brk.col[chunk] = (brkCol_t *)( (byte *)colPool + brk.colUsed );
		brk.colUsed += size;
		brk.visUsed += brk.chunk[chunk].visSize;
		brk.numLoaded++;
	}
	brk.state[chunk] = BRK_BROKEN;
	memset( brk.alive[chunk], 0, BRK_PIECES );
	memset( brk.alive[chunk], 1, brk.chunk[chunk].numPieces );
	return qtrue;
}

// it's whole again, or gone: its data isn't needed
void BG_BreakClose( int chunk, int state ) {
	int		i, size;
	byte	*p, *next;

	brk.state[chunk] = state;
	memset( brk.alive[chunk], 0, BRK_PIECES );
	if ( !brk.col[chunk] ) {
		return;
	}
	size = brk.chunk[chunk].colSize;
	p = (byte *)brk.col[chunk];
	next = p + size;
	memmove( p, next, (byte *)colPool + brk.colUsed - next );
	brk.colUsed -= size;
	brk.visUsed -= brk.chunk[chunk].visSize;
	brk.numLoaded--;
	brk.col[chunk] = NULL;
	for ( i = 0 ; i < brk.numChunks ; i++ ) {
		if ( brk.col[i] && (byte *)brk.col[i] > p ) {
			brk.col[i] = (brkCol_t *)( (byte *)brk.col[i] - size );
		}
	}
}

void BG_BreakBounds( int chunk, int piece, vec3_t mins, vec3_t maxs ) {
	brkPiece_t	*p = BRK_PIECE( brk.col[chunk] ) + piece;
	int			i;

	for ( i = 0 ; i < 3 ; i++ ) {
		mins[i] = p->mins[i] * 0.125f;
		maxs[i] = p->maxs[i] * 0.125f;
	}
}

/*
============
BG_BreakTrace

Move a box from start to end through the pieces of the broken sections. "tr" is
what the engine found (it doesn't know about them); changed if a piece is closer.
============
*/
void BG_BreakTrace( trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs,
		const vec3_t end, int mask, int *hitChunk, int *hitPiece ) {
	int			c, i, j, k;
	vec3_t		lo, hi, d, smin, smax, normal, best;
	float		bestDist, dist, f, d1, d2, enter, leave, enterDist;
	float		*plane, *planes;
	brkPiece_t	*piece;
	brkCol_t	*col;
	qboolean	startOut, getOut, hit;
	int			imin[3], imax[3];

	if ( !brk.numLoaded || !( mask & CONTENTS_SOLID ) || tr->allsolid ) {
		return;
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		smin[i] = mins ? mins[i] : 0;
		smax[i] = maxs ? maxs[i] : 0;
		d[i] = end[i] - start[i];
		f = start[i] + d[i] * tr->fraction;
		lo[i] = ( start[i] < f ? start[i] : f ) + smin[i] - 1;
		hi[i] = ( start[i] > f ? start[i] : f ) + smax[i] + 1;
		imin[i] = (int)( lo[i] * 8 ) - 1;
		imax[i] = (int)( hi[i] * 8 ) + 1;
	}
	hit = qfalse;
	bestDist = 0;
	VectorClear( best );
	for ( c = 0 ; c < brk.numChunks ; c++ ) {
		col = brk.col[c];
		if ( !col || lo[0] > brk.chunk[c].maxs[0] || hi[0] < brk.chunk[c].mins[0]
			|| lo[1] > brk.chunk[c].maxs[1] || hi[1] < brk.chunk[c].mins[1]
			|| lo[2] > brk.chunk[c].maxs[2] || hi[2] < brk.chunk[c].mins[2] ) {
			continue;
		}
		planes = BRK_PLANES( col );
		piece = BRK_PIECE( col );
		for ( i = 0 ; i < col->numPieces ; i++, piece++ ) {
			if ( !brk.alive[c][i] || imin[0] > piece->maxs[0] || imax[0] < piece->mins[0]
				|| imin[1] > piece->maxs[1] || imax[1] < piece->mins[1]
				|| imin[2] > piece->maxs[2] || imax[2] < piece->mins[2] ) {
				continue;
			}
			enter = -1;
			leave = 1;
			enterDist = 0;
			startOut = getOut = qfalse;
			// its box first (that also keeps players from catching on sharp edges), then its sides
			plane = planes + 4 * piece->firstPlane;
			for ( j = -6 ; j < piece->numPlanes ; j++ ) {
				if ( j < 0 ) {
					k = ( j + 6 ) >> 1;
					if ( j & 1 ) {
						dist = piece->maxs[k] * 0.125f - smin[k];
						d1 = start[k] - dist;
						d2 = end[k] - dist;
					} else {
						dist = -piece->mins[k] * 0.125f + smax[k];
						d1 = -start[k] - dist;
						d2 = -end[k] - dist;
					}
				} else {
					dist = plane[3]
						- plane[0] * ( plane[0] < 0 ? smax[0] : smin[0] )
						- plane[1] * ( plane[1] < 0 ? smax[1] : smin[1] )
						- plane[2] * ( plane[2] < 0 ? smax[2] : smin[2] );
					d1 = DotProduct( start, plane ) - dist;
					d2 = DotProduct( end, plane ) - dist;
				}
				if ( d2 > 0 ) {
					getOut = qtrue;
				}
				if ( d1 > 0 ) {
					startOut = qtrue;
				}
				if ( d1 > 0 && ( d2 >= SURFACE_CLIP_EPSILON || d2 >= d1 ) ) {
					break;				// never gets behind this side
				}
				if ( d1 > 0 || d2 > 0 ) {
					if ( d1 > d2 ) {
						f = ( d1 - SURFACE_CLIP_EPSILON ) / ( d1 - d2 );
						if ( f < 0 ) {
							f = 0;
						}
						if ( f > enter ) {
							enter = f;
							if ( j < 0 ) {
								VectorClear( normal );
								normal[( j + 6 ) >> 1] = ( j & 1 ) ? 1 : -1;
								enterDist = ( j & 1 ) ? piece->maxs[k] * 0.125f : -piece->mins[k] * 0.125f;
							} else {
								VectorCopy( plane, normal );
								enterDist = plane[3];
							}
						}
					} else {
						f = ( d1 + SURFACE_CLIP_EPSILON ) / ( d1 - d2 );
						if ( f > 1 ) {
							f = 1;
						}
						if ( f < leave ) {
							leave = f;
						}
					}
				}
				if ( j >= 0 ) {
					plane += 4;
				}
			}
			if ( j < piece->numPlanes ) {
				continue;
			}
			if ( !startOut ) {
				tr->startsolid = qtrue;
				if ( hitChunk && !hit ) {
					*hitChunk = c;
					*hitPiece = i;
				}
				if ( !getOut ) {
					tr->allsolid = qtrue;
					tr->fraction = 0;
					tr->contents = CONTENTS_SOLID;
					tr->entityNum = ENTITYNUM_WORLD;
					VectorCopy( start, tr->endpos );
					return;
				}
				continue;
			}
			if ( enter < leave && enter > -1 && enter < tr->fraction ) {
				tr->fraction = enter;
				VectorCopy( normal, best );
				bestDist = enterDist;
				hit = qtrue;
				if ( hitChunk ) {
					*hitChunk = c;
					*hitPiece = i;
				}
			}
		}
	}
	if ( hit ) {
		VectorCopy( best, tr->plane.normal );
		tr->plane.dist = bestDist;
		tr->plane.type = PlaneTypeForNormal( best );
		tr->plane.signbits = ( best[0] < 0 ) | ( best[1] < 0 ) << 1 | ( best[2] < 0 ) << 2;
		tr->contents = CONTENTS_SOLID;
		tr->surfaceFlags = 0;
		tr->entityNum = ENTITYNUM_WORLD;
		VectorMA( start, tr->fraction, d, tr->endpos );
	}
}

qboolean BG_BreakInside( const vec3_t point ) {
	trace_t		tr;

	memset( &tr, 0, sizeof( tr ) );
	tr.fraction = 1;
	BG_BreakTrace( &tr, point, NULL, NULL, point, CONTENTS_SOLID, NULL, NULL );
	return tr.startsolid;
}

// The state of a section as text: "" whole, "-" gone, else 6 pieces in every letter
static const char	brkLetters[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_.";

void BG_BreakWrite( int chunk, char *text ) {
	int		i, k, v, n = brk.chunk[chunk].numPieces;

	if ( brk.state[chunk] != BRK_BROKEN ) {
		strcpy( text, brk.state[chunk] == BRK_GONE ? "-" : "" );
		return;
	}
	for ( i = 0 ; i < n ; i += 6 ) {
		for ( k = v = 0 ; k < 6 && i + k < n ; k++ ) {
			if ( brk.alive[chunk][i + k] ) {
				v |= 1 << k;
			}
		}
		*text++ = brkLetters[v];
	}
	*text = 0;
}

int BG_BreakParse( int chunk, const char *text, byte *alive ) {
	int			i, v, n = brk.chunk[chunk].numPieces;
	const char	*p;

	memset( alive, 0, BRK_PIECES );
	if ( !text[0] ) {
		return BRK_WHOLE;
	}
	if ( text[0] == '-' ) {
		return BRK_GONE;
	}
	v = 0;
	for ( i = 0 ; i < n ; i++ ) {
		if ( i % 6 == 0 ) {
			p = *text ? strchr( brkLetters, *text ) : NULL;
			if ( !p ) {
				break;
			}
			text++;
			v = p - brkLetters;
		}
		alive[i] = ( v >> ( i % 6 ) ) & 1;
	}
	return BRK_BROKEN;
}
