/*
broadside: The Hag's Mire (maps/lands/mire.py).

The hut stands on chicken legs. About every 25 s it gets up, walks to another place and sits down there; whoever is
in it or on it rides along, whoever is below it when it comes down is gone. Where it is depends only on how long it is
until the ship sails (BG_HutAt in bg_ships.c), so a new version during a match changes nothing. The ponds have dead hands in
them that hold you for a moment. The guns of this place: g_voodoo.c. What you see: cgame/cg_mire.c
*/
#include "g_local.h"

#define MAX_HUT_THINGS	8
#define WADE_SAFE		1500		// ms in the water before anything takes you
#define HANDS_AGAIN		6000

static gentity_t	*hut;
static int			hutPhase, hutSince, mireFrames;
static qboolean		hutThere;		// (it's where it belongs since the last frame)
static struct {
	gentity_t	*ent;
	vec3_t		home;				// when it sits where it was made
} inHut[MAX_HUT_THINGS];
static int			numInHut;
static int			riding[MAX_CLIENTS];	// (after a new version: frames they're still held in it)
static vec3_t		ridesAt[MAX_CLIENTS];
static int			wading[MAX_CLIENTS], handsUntil[MAX_CLIENTS], handsNext[MAX_CLIENTS];

void G_MireClear( void ) {
	hut = NULL;
	hutPhase = HUT_SITS;
	hutThere = qfalse;
	hutSince = mireFrames = numInHut = 0;
	bg_sails = 0;
	memset( riding, 0, sizeof( riding ) );
	memset( wading, 0, sizeof( wading ) );
	memset( handsUntil, 0, sizeof( handsUntil ) );
	memset( handsNext, 0, sizeof( handsNext ) );
}

// ------------------------------------------------------------ the hut

/*QUAKED func_hut (0 .5 .8) ?
"land" on which of the places where a ship puts in
*/
void SP_func_hut( gentity_t *ent ) {
	G_SpawnInt( "land", "3", &ent->land );
	trap_SetBrushModel( ent, ent->model );
	hut = ent;
	ent->classname = "func_hut";
	ent->s.eType = ET_MOVER;
	ent->s.generic1 = PART_HUT + 16 * ent->land;
	ent->moverState = MOVER_1TO2;
	ent->ship = 3;
	ent->shipBit = 1;						// (while it sits it's a part of the land: G_ShipTrace)
	G_SetOrigin( ent, ent->s.origin );
	VectorCopy( ent->s.origin, ent->shipOffset );
	ent->shipOffset[1] -= ent->land * LAND_APART;
	VectorCopy( ent->shipOffset, ent->pos1 );
	ent->count = ent->r.contents;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	trap_UnlinkEntity( ent );				// (not in the first frames, see LinkBit in g_ships.c)
}

void G_MireForBots( qboolean there ) {
	if ( hut ) {
		if ( there ) {
			trap_LinkEntity( hut );
		} else {
			trap_UnlinkEntity( hut );
		}
	}
}

// (from HideThings)
void G_HutHide( gentity_t *ent, qboolean hide ) {
	ent->r.contents = hide ? 0 : ent->count;
	if ( hide ) {
		ent->r.svFlags |= SVF_NOCLIENT;
		trap_UnlinkEntity( ent );
	} else {
		ent->r.svFlags &= ~SVF_NOCLIENT;
		if ( mireFrames >= 9 ) {
			trap_LinkEntity( ent );
		}
	}
	hutThere = qfalse;
}

// (from Carry) qtrue = it goes by itself just now
qboolean G_HutCarries( const gentity_t *ent ) {
	int		i;

	if ( hutPhase == HUT_SITS || !hut ) {
		return qfalse;
	}
	if ( ent == hut ) {
		return qtrue;
	}
	for ( i = 0 ; i < numInHut ; i++ ) {
		if ( inHut[i].ent == ent ) {
			return qtrue;
		}
	}
	return qfalse;
}

static qboolean InTheHut( const gentity_t *e ) {
	return e->r.currentOrigin[0] > hut->r.absmin[0] + 40 && e->r.currentOrigin[0] < hut->r.absmax[0] - 40 && e->r.currentOrigin[1] > hut->r.absmin[1] + 40
		&& e->r.currentOrigin[1] < hut->r.absmax[1] - 40 && e->r.currentOrigin[2] > hut->r.absmin[2] + 20 && e->r.currentOrigin[2] < hut->r.absmax[2];
}

// what lies in there comes along
static void Pack( void ) {
	int			i, k;
	gentity_t	*e;
	vec3_t		off;

	for ( i = k = 0 ; i < numInHut ; i++ ) {			// (what's gone since then)
		if ( inHut[i].ent->inuse && inHut[i].ent->s.eType == ET_ITEM && inHut[i].ent->ship == 3 ) {
			inHut[k++] = inHut[i];
		}
	}
	numInHut = k;
	VectorSubtract( hut->shipOffset, hut->pos1, off );
	for ( i = MAX_CLIENTS, e = g_entities + i ; i < level.num_entities ; i++, e++ ) {
		if ( !e->inuse || e->ship != 3 || ( e->s.eType != ET_ITEM && e->s.eType != ET_PLANK ) || !InTheHut( e ) || ( e->land != hut->land && !( e->flags & FL_DROPPED_ITEM ) && e->s.eType == ET_ITEM ) ) {
			continue;
		}
		if ( e->s.eType == ET_PLANK ) {
			e->nextthink = level.time + 1;
			e->s.time2 = level.time;					// (a board in its wall breaks)
			continue;
		}
		for ( k = 0 ; k < numInHut && inHut[k].ent != e ; k++ ) {
		}
		if ( k == numInHut && numInHut < MAX_HUT_THINGS ) {
			inHut[numInHut].ent = e;
			VectorSubtract( e->shipOffset, off, inHut[numInHut].home );
			numInHut++;
		}
	}
}

static void HutEvent( int kind ) {
	vec3_t		at;
	gentity_t	*te;

	VectorAdd( hut->r.absmin, hut->r.absmax, at );
	VectorScale( at, 0.5f, at );
	at[2] = hut->r.absmin[2] + 30;
	te = G_TempEntity( at, EV_HUT );
	te->s.generic1 = kind;
	te->r.svFlags |= SVF_BROADCAST;
}

// there at once: offset = so far from where it was made
static void HutPut( const vec3_t offset ) {
	int		i;

	VectorAdd( hut->pos1, offset, hut->shipOffset );
	for ( i = 0 ; i < numInHut ; i++ ) {
		if ( inHut[i].ent->inuse ) {
			VectorAdd( inHut[i].home, offset, inHut[i].ent->shipOffset );
		}
	}
}

// it moves there, with everybody who is on it
static void HutGo( const vec3_t to ) {
	gentity_t	*in;
	vec3_t		move;
	int			i;

	VectorSubtract( to, hut->r.currentOrigin, move );
	for ( i = 0 ; i < 12 ; i++ ) {
		if ( G_ShipPush( hut, move, &in ) ) {
			return;
		}
		if ( !in ) {
			break;
		}
		if ( in->client && in->health > 0 ) {
			in->client->ps.pm_flags &= ~PMF_TIME_KNOCKBACK;
			G_Damage( in, hut, NULL, NULL, NULL, 100000, DAMAGE_NO_PROTECTION, MOD_HUT );
			in->r.contents = 0;
			trap_LinkEntity( in );
		} else if ( in->client ) {
			in->r.contents = 0;
			trap_UnlinkEntity( in );
		} else if ( in->flags & FL_DROPPED_ITEM ) {
			G_FreeEntity( in );
		} else {
			break;
		}
	}
	VectorCopy( to, hut->r.currentOrigin );
	trap_LinkEntity( hut );
}

/*
Whoever rides in it while a new version begins: they have to be where it is then, and not fall through its floor before
it's there
*/
void G_MireSave( livePut_t put ) {
	int			i;
	gentity_t	*e;
	vec3_t		v;

	if ( !hut || hutPhase == HUT_SITS ) {
		return;							// (then it's land like the rest)
	}
	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( e->inuse && e->client && e->health > 0 && ( e->client->ps.groundEntityNum == hut->s.number || InTheHut( e ) ) ) {
			VectorSubtract( e->client->ps.origin, hut->r.currentOrigin, v );
			put( va( "inhut %i %f %f %f\n", i, v[0], v[1], v[2] ) );
		}
	}
}

qboolean G_MireLine( const char *token, char **p ) {
	int		i;

	if ( strcmp( token, "inhut" ) ) {
		return qfalse;
	}
	i = G_StateInt( p ) & ( MAX_CLIENTS - 1 );
	G_StateVec( p, ridesAt[i] );
	riding[i] = 3;
	return qtrue;
}

static void HoldRiders( void ) {
	int			i;
	gentity_t	*e;

	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( !riding[i] ) {
			continue;
		}
		if ( mireFrames > 200 ) {
			riding[i] = 0;
			continue;
		}
		if ( !e->inuse || !e->client || e->client->pers.connected != CON_CONNECTED || e->health <= 0 ) {
			continue;					// (not here yet)
		}
		if ( hut->r.linked && hutThere ) {
			riding[i]--;
		}
		VectorAdd( hut->r.currentOrigin, ridesAt[i], e->client->ps.origin );
		VectorClear( e->client->ps.velocity );
		if ( hut->r.linked ) {
			e->client->ps.groundEntityNum = e->s.groundEntityNum = hut->s.number;		// (it carries them from now on)
		}
		VectorCopy( e->client->ps.origin, e->r.currentOrigin );
		trap_LinkEntity( e );
	}
}

static void RunHut( void ) {
	int			i, phase, start, msec;
	vec3_t		from, to, at, base, v;
	gentity_t	*hull = G_ShipHull( 2 ), *e;

	if ( !hut || !hull || bg_land != hut->land || G_IslePhase() == ISLE_NONE || hut->shipHidden || !hut->r.contents ) {
		hutPhase = HUT_SITS;
		hutThere = qfalse;
		return;
	}
	if ( mireFrames < 9 ) {
		BG_HutAt( level.time, from, to, &start, &msec );
		VectorSubtract( to, from, v );
		VectorMA( from, start ? (float)( level.time - start ) / msec : 0, v, at );
		VectorAdd( at, hut->pos1, at );
		VectorAdd( at, bg_ships[2].org, hut->r.currentOrigin );
		return;
	}
	if ( !hut->r.linked ) {
		trap_LinkEntity( hut );
	}
	if ( !numInHut ) {
		Pack();
	}
	phase = BG_HutAt( level.time, from, to, &start, &msec );
	if ( phase == HUT_SITS ) {
		if ( hutPhase != HUT_SITS && hutThere ) {
			VectorAdd( hut->pos1, to, base );
			VectorAdd( base, bg_ships[2].org, base );
			HutGo( base );
			HutEvent( HUT_SITS );
		}
		hutPhase = HUT_SITS;
		hut->shipBit = 1;
		HutPut( to );				// (and from now on Carry holds it there)
		hutThere = qtrue;
		return;
	}
	if ( hutPhase == HUT_SITS ) {
		if ( hutThere ) {
			Pack();
			HutEvent( HUT_RISES );
		}
		hut->shipBit = 0;			// whoever stands in it stands on something that moves
	}
	VectorAdd( hut->pos1, bg_ships[2].org, base );
	VectorAdd( base, from, at );
	VectorSubtract( to, from, v );
	if ( phase != hutPhase || start != hutSince || !hutThere ) {
		hut->s.pos.trType = TR_LINEAR_STOP;
		hut->s.pos.trTime = start;
		hut->s.pos.trDuration = msec;
		VectorCopy( at, hut->s.pos.trBase );
		VectorScale( v, 1000.0f / msec, hut->s.pos.trDelta );
		hutPhase = phase;
		hutSince = start;
		HutPut( to );				// (where Carry and the next version would look for it)
	}
	BG_EvaluateTrajectory( &hut->s.pos, level.time, at );
	if ( hutThere ) {
		HutGo( at );
	} else {
		VectorCopy( at, hut->r.currentOrigin );		// (a new version began while it walks)
		trap_LinkEntity( hut );
		hutThere = qtrue;
	}
	for ( i = 0 ; i < numInHut ; i++ ) {
		e = inHut[i].ent;
		if ( !e->inuse || e->ship != 3 ) {
			continue;
		}
		e->s.pos = hut->s.pos;
		VectorAdd( e->s.pos.trBase, inHut[i].home, e->s.pos.trBase );
		VectorSubtract( e->s.pos.trBase, hut->pos1, e->s.pos.trBase );
		BG_EvaluateTrajectory( &e->s.pos, level.time, e->r.currentOrigin );
		VectorCopy( e->r.currentOrigin, e->s.origin );
		if ( e->r.linked ) {
			trap_LinkEntity( e );
		}
	}
}

// (for G_StateSave) where it was made
void G_MireHome( const gentity_t *ent, vec3_t out ) {
	int		i;

	for ( i = 0 ; i < numInHut ; i++ ) {
		if ( inHut[i].ent == ent ) {
			VectorCopy( inHut[i].home, out );
		}
	}
}

// ------------------------------------------------------------ hands in the water

// (from G_Nailed) somebody down there has your feet. You can still shoot
qboolean G_HandsHold( gentity_t *ent ) {
	int		n = ent->s.number;

	if ( !( ent->client->ps.stats[STAT_HELD] & HELD_HANDS ) ) {
		return qfalse;
	}
	if ( level.time >= handsUntil[n] || handsUntil[n] > level.time + HANDS_HOLD || ent->health <= 0 ) {
		ent->client->ps.stats[STAT_HELD] &= ~HELD_HANDS;
		return qfalse;
	}
	return qtrue;
}

static void Grab( gentity_t *ent ) {
	int			n = ent->s.number;
	gentity_t	*te;
	vec3_t		at;

	handsUntil[n] = level.time + HANDS_HOLD;
	handsNext[n] = level.time + HANDS_HOLD + HANDS_AGAIN;
	wading[n] = 0;
	VectorClear( ent->client->ps.velocity );
	ent->client->ps.stats[STAT_HELD] |= HELD_HANDS;
	VectorCopy( ent->client->ps.origin, at );
	at[2] -= 24;
	te = G_TempEntity( at, EV_HANDS );
	te->s.otherEntityNum = n;
}

static void RunHands( void ) {
	int			i;
	gentity_t	*e;

	for ( i = 0, e = g_entities ; i < level.maxclients ; i++, e++ ) {
		if ( !e->inuse || !e->client || e->client->pers.connected != CON_CONNECTED || e->health <= 0 || bg_land != LAND_MIRE || !e->waterlevel || e->waterlevel > 2
			|| e->client->ps.pm_type != PM_NORMAL || !BG_OnIsle( e->client->ps.origin ) || e->client->ps.groundEntityNum == ENTITYNUM_NONE || e->client->tentacle || e->client->cannon ) {
			wading[i] = 0;
			continue;
		}
		wading[i] += level.time - level.previousTime;
		if ( wading[i] > WADE_SAFE && level.time > handsNext[i] ) {
			wading[i] -= 500;
			if ( random() < 0.3f ) {
				Grab( e );
			}
		}
	}
}

// ------------------------------------------------------------

void G_MireFrame( void ) {
	gentity_t	*hull = G_ShipHull( 2 );

	mireFrames++;
	bg_sails = hull && G_IslePhase() == ISLE_HERE ? hull->s.time2 : 0;
	RunHut();
	if ( hut ) {
		HoldRiders();
	}
	RunHands();
}

// for the tests: shiphut = where it is. shiphands player = now
qboolean G_MireCommand( const char *cmd ) {
	char	s[32];
	vec3_t	from, to;
	int		k, start, msec;

	if ( !Q_stricmp( cmd, "shiphut" ) && hut ) {
		k = BG_HutAt( level.time, from, to, &start, &msec );
		G_Printf( "HUT phase %i (%i) sails %i at %i %i %i linked %i things %i\n", hutPhase, k, bg_sails ? bg_sails - level.time : 0, (int)( hut->r.currentOrigin[0] - hut->pos1[0] - bg_ships[2].org[0] ),
			(int)( hut->r.currentOrigin[1] - hut->pos1[1] - bg_ships[2].org[1] ), (int)( hut->r.currentOrigin[2] - hut->pos1[2] ), hut->r.linked, numInHut );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shiphands" ) ) {
		trap_Argv( 1, s, sizeof( s ) );
		Grab( &g_entities[atoi( s ) & ( MAX_CLIENTS - 1 )] );
		return qtrue;
	}
	return qfalse;
}
