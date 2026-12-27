// minimods: live updates. The server can switch to a new version of the mod in
// the middle of a match: "live_switch" (server console) writes the match to
// live.txt and loads the map again, now with the new files, and the new code
// reads the match back in. See src/server/README.md for the whole system.
//
// Everything is saved by name or number as text, not as raw memory, because the
// new version may have been built from different code. When something no longer
// fits (the map changed, say), only that thing starts fresh.
//
// Not saved: things in flight, smoke, mines, corpses, open doors' riders.

#include "g_local.h"

#define LIVE_FILE		"live.txt"
#define LIVE_VERSION	"LIVE1"
#define LIVE_MAX_AGE	60000		// a player who isn't back after this starts fresh
#define LIVE_SETTLE		200			// items and movers are ready this long after the map starts

typedef struct {
	qboolean	valid;
	int			health;
	int			mover;				// number of the platform under the player, -1 = none
	vec3_t		origin;				// from the platform if there is one
	vec3_t		velocity, angles;
	int			weapon, pmFlags;
	int			timeInGame, airLeft;
	int			hits, shots;
	int			stats[MAX_STATS];
	int			persistant[MAX_PERSISTANT];
	int			ammo[MAX_WEAPONS];
	int			powerups[MAX_POWERUPS];		// time left
	int			teamState[7];
} livePlayer_t;

/*
A mod where more goes on than doors and items (broadside: the ships, the island, the kraken) defines
LIVE_STATE and has the G_State functions (its g_local.h). The lines of G_StateSave come first in the world, so that everything else
is put into a world that's as it was.
*/
#ifndef LIVE_STATE
#define G_StateHome( ent, out )		VectorCopy( ( ent )->s.origin, out )
#endif

extern vec3_t	playerMins, playerMaxs;

static livePlayer_t	livePlayers[MAX_CLIENTS];
static char			liveText[65536];
static char			*liveWorld;			// where the items and movers start in liveText
static int			liveStart;
static fileHandle_t	liveOut;

static void Live_Put( const char *s ) {
	trap_FS_Write( s, strlen( s ), liveOut );
}

static void Live_PutInts( const int *v, int n ) {
	int		i;

	for ( i = 0 ; i < n ; i++ ) {
		Live_Put( va( " %i", v[i] ) );
	}
}

static void Live_PutVec( const vec3_t v ) {
	Live_Put( va( " %f %f %f", v[0], v[1], v[2] ) );
}

static int Live_Int( char **p ) {
	return atoi( COM_Parse( p ) );
}

static void Live_Ints( char **p, int *v, int n ) {
	int		i;

	for ( i = 0 ; i < n ; i++ ) {
		v[i] = Live_Int( p );
	}
}

static void Live_Vec( char **p, vec3_t v ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		v[i] = atof( COM_Parse( p ) );
	}
}

static qboolean Live_IsMover( gentity_t *ent ) {
#ifdef MOVER_AXLE
	if ( ent->clock ) {
		return qfalse;		// zerohour: g_clock.c knows where they are
	}
#endif
	return ent->inuse && ent->s.eType == ET_MOVER && ent->model && ent->model[0] == '*';
}

/*
Movers are recognized by their place in the list, plus what they are and where
they start, so a changed map can't mix them up.
*/
static gentity_t *Live_Mover( int number ) {
	int			i;
	gentity_t	*ent;

	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( Live_IsMover( ent ) && number-- == 0 ) {
			return ent;
		}
	}
	return NULL;
}

static int Live_MoverNumber( gentity_t *find ) {
	int			i, n;
	gentity_t	*ent;

	n = 0;
	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( Live_IsMover( ent ) ) {
			if ( ent == find ) {
				return n;
			}
			n++;
		}
	}
	return -1;
}

static void Live_SavePlayer( int num ) {
	gentity_t		*ent = &g_entities[num];
	gclient_t		*cl = ent->client;
	playerState_t	*ps = &cl->ps;
	int				i, left[MAX_POWERUPS], stats[MAX_STATS], team[7];
	int				mover;
	vec3_t			origin;

	for ( i = 0 ; i < MAX_POWERUPS ; i++ ) {
		left[i] = ps->powerups[i];
		if ( left[i] && left[i] != INT_MAX ) {
			left[i] = left[i] > level.time ? left[i] - level.time : 0;
		}
	}
	for ( i = 0 ; i < MAX_STATS ; i++ ) {
		stats[i] = ps->stats[i];
	}
	stats[STAT_ROPE] = 0;
	stats[STAT_MIRV_ACTIVE] = 0;
	stats[STAT_CLIENTS_READY] = 0;
#ifdef LIVE_STATE
	stats[STAT_HELD] = 0;		// (nothing has got them any more)
	stats[STAT_LINE] = 0;
#endif

	team[0] = cl->pers.teamState.captures;
	team[1] = cl->pers.teamState.basedefense;
	team[2] = cl->pers.teamState.carrierdefense;
	team[3] = cl->pers.teamState.flagrecovery;
	team[4] = cl->pers.teamState.fragcarrier;
	team[5] = cl->pers.teamState.assists;
	team[6] = cl->pers.voteCount;

	mover = -1;
	VectorCopy( ps->origin, origin );
	if ( ps->groundEntityNum >= MAX_CLIENTS && ps->groundEntityNum < ENTITYNUM_WORLD ) {
		mover = Live_MoverNumber( &g_entities[ps->groundEntityNum] );
		if ( mover >= 0 ) {
			VectorSubtract( origin, g_entities[ps->groundEntityNum].r.currentOrigin, origin );
		}
	}
#ifdef LIVE_STATE
	if ( mover < 0 ) {
		gentity_t	*under = G_StateUnder( ent, origin );

		if ( under && ( mover = Live_MoverNumber( under ) ) >= 0 ) {
			VectorSubtract( origin, under->r.currentOrigin, origin );
		}
	}
#endif

	Live_Put( va( "player %i %i %i", num, ent->health, mover ) );
	Live_PutVec( origin );
	Live_PutVec( ps->velocity );
	Live_PutVec( ps->viewangles );
	Live_Put( va( " %i %i %i %i %i %i", ps->weapon, ps->pm_flags & PMF_DUCKED, level.time - cl->pers.enterTime,
		cl->airOutTime - level.time, cl->accuracy_hits, cl->accuracy_shots ) );
	Live_Put( va( "\nstats %i", MAX_STATS ) );
	Live_PutInts( stats, MAX_STATS );
	Live_Put( va( "\npers %i", MAX_PERSISTANT ) );
	Live_PutInts( ps->persistant, MAX_PERSISTANT );
	Live_Put( va( "\nammo %i", MAX_WEAPONS ) );
	Live_PutInts( ps->ammo, MAX_WEAPONS );
	Live_Put( va( "\npowerups %i", MAX_POWERUPS ) );
	Live_PutInts( left, MAX_POWERUPS );
	Live_Put( "\nteam 7" );
	Live_PutInts( team, 7 );
	Live_Put( "\n" );
}

/*
============
G_LiveSwitch

Server console: live_switch. Prints one line starting with "LIVE" as the answer.
"live_switch test" only writes the match to the file.
============
*/
void G_LiveSwitch( void ) {
	int			i, n, players;
	gentity_t	*ent;
	char		map[MAX_QPATH], arg[16];
	vec3_t		home;

	if ( level.intermissiontime || level.intermissionQueued ) {
		G_Printf( "LIVE busy: the match just ended\n" );
		return;
	}
	trap_FS_FOpenFile( LIVE_FILE, &liveOut, FS_WRITE );
	if ( !liveOut ) {
		G_Printf( "LIVE failed: can't write %s\n", LIVE_FILE );
		return;
	}
	trap_Cvar_VariableStringBuffer( "mapname", map, sizeof( map ) );

	Live_Put( va( "%s %s %i %i %i %i\n", LIVE_VERSION, map, g_gametype.integer, level.time - level.startTime,
		level.teamScores[TEAM_RED], level.teamScores[TEAM_BLUE] ) );
	players = 0;
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( level.clients[i].pers.connected == CON_CONNECTED ) {
			Live_SavePlayer( i );
			players++;
		}
	}
	Live_Put( "world\n" );
#ifdef MOVER_AXLE
	Live_Put( G_ClockSave() );
#endif
#ifdef LIVE_STATE
	G_StateSave( Live_Put );
#endif
	n = 0;
	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( Live_IsMover( ent ) ) {
			Live_Put( va( "mover %i %s %s %i %i %i %i %i\n", n++, ent->classname, ent->model, ent->moverState,
				ent->s.pos.trType, level.time - ent->s.pos.trTime, level.time - ent->s.apos.trTime,
				ent->nextthink > 0 ? ent->nextthink - level.time : 0 ) );
		} else if ( ent->inuse && ent->s.eType == ET_ITEM && ent->item && !ent->freeAfterEvent ) {
#ifdef LIVE_STATE
			if ( G_StateHas( ent ) ) {
				continue;
			}
#endif
			if ( ent->flags & FL_DROPPED_ITEM ) {
				Live_Put( va( "dropped %s %i %i", ent->item->classname, ent->count, ent->nextthink - level.time ) );
				Live_PutVec( ent->r.currentOrigin );
			} else {
				Live_Put( va( "item %s %i %i", ent->item->classname, ( ent->s.eFlags & EF_NODRAW ) != 0,
					ent->nextthink > 0 ? ent->nextthink - level.time : -1 ) );
				G_StateHome( ent, home );
				Live_PutVec( home );
			}
			Live_Put( "\n" );
		}
	}
	G_BreakSave( Live_Put );
	Live_Put( "end\n" );
	trap_FS_FCloseFile( liveOut );

	G_Printf( "LIVE saved %i players at %i\n", players, level.time - level.startTime );
	trap_Argv( 1, arg, sizeof( arg ) );
	if ( !strcmp( arg, "test" ) ) {
		return;
	}
	trap_Cvar_Set( "mm_live", "1" );
	trap_SendConsoleCommand( EXEC_APPEND, va( "map %s\n", map ) );
}

/*
============
G_LiveCountdown

Server console: live_count N [text]. The players see the text, and their game
gets ready to switch without a loading screen when N is 0 (see cg_info.c).
============
*/
void G_LiveCountdown( void ) {
	char	n[16];

	trap_Argv( 1, n, sizeof( n ) );
	trap_SendServerCommand( -1, va( "live %i \"%s\"", atoi( n ), ConcatArgs( 2 ) ) );
}

/*
============
G_LiveLoad

The map just started: read the match if we're in the middle of a switch
============
*/
void G_LiveLoad( void ) {
	fileHandle_t	f;
	int				len, num, n, i;
	char			*p, *token, map[MAX_QPATH];
	livePlayer_t	*lp;

	memset( livePlayers, 0, sizeof( livePlayers ) );
	liveWorld = NULL;
	if ( !trap_Cvar_VariableIntegerValue( "mm_live" ) ) {
		return;
	}
	trap_Cvar_Set( "mm_live", "0" );

	len = trap_FS_FOpenFile( LIVE_FILE, &f, FS_READ );
	if ( !f ) {
		G_Printf( "LIVE failed: no %s\n", LIVE_FILE );
		return;
	}
	if ( len <= 0 || len >= sizeof( liveText ) ) {
		trap_FS_FCloseFile( f );
		G_Printf( "LIVE failed: %s has a strange size\n", LIVE_FILE );
		return;
	}
	trap_FS_Read( liveText, len, f );
	trap_FS_FCloseFile( f );
	liveText[len] = 0;

	p = liveText;
	trap_Cvar_VariableStringBuffer( "mapname", map, sizeof( map ) );
	token = COM_Parse( &p );
	if ( strcmp( token, LIVE_VERSION ) ) {
		G_Printf( "LIVE failed: %s is from another version\n", LIVE_FILE );
		return;
	}
	token = COM_Parse( &p );
	if ( Q_stricmp( token, map ) || Live_Int( &p ) != g_gametype.integer ) {
		G_Printf( "LIVE failed: other map or game type\n" );
		return;
	}
	liveStart = level.time;
	level.startTime = level.time - Live_Int( &p );
	level.teamScores[TEAM_RED] = Live_Int( &p );
	level.teamScores[TEAM_BLUE] = Live_Int( &p );
	trap_SetConfigstring( CS_LEVEL_START_TIME, va( "%i", level.startTime ) );

	lp = NULL;
	while ( 1 ) {
		token = COM_Parse( &p );
		if ( !token[0] ) {
			G_Printf( "LIVE failed: %s stops halfway\n", LIVE_FILE );
			memset( livePlayers, 0, sizeof( livePlayers ) );
			return;
		}
		if ( !strcmp( token, "world" ) ) {
			break;
		}
		if ( !strcmp( token, "player" ) ) {
			num = Live_Int( &p );
			if ( num < 0 || num >= MAX_CLIENTS ) {
				num = MAX_CLIENTS - 1;
			}
			lp = &livePlayers[num];
			lp->valid = qtrue;
			lp->health = Live_Int( &p );
			lp->mover = Live_Int( &p );
			Live_Vec( &p, lp->origin );
			Live_Vec( &p, lp->velocity );
			Live_Vec( &p, lp->angles );
			lp->weapon = Live_Int( &p );
			lp->pmFlags = Live_Int( &p );
			lp->timeInGame = Live_Int( &p );
			lp->airLeft = Live_Int( &p );
			lp->hits = Live_Int( &p );
			lp->shots = Live_Int( &p );
			continue;
		}
		if ( lp ) {
			int		*to, max;

			to = NULL;
			max = 0;
			if ( !strcmp( token, "stats" ) ) {
				to = lp->stats;
				max = MAX_STATS;
			} else if ( !strcmp( token, "pers" ) ) {
				to = lp->persistant;
				max = MAX_PERSISTANT;
			} else if ( !strcmp( token, "ammo" ) ) {
				to = lp->ammo;
				max = MAX_WEAPONS;
			} else if ( !strcmp( token, "powerups" ) ) {
				to = lp->powerups;
				max = MAX_POWERUPS;
			} else if ( !strcmp( token, "team" ) ) {
				to = lp->teamState;
				max = 7;
			}
			if ( to ) {
				n = Live_Int( &p );
				for ( i = 0 ; i < n ; i++ ) {
					num = Live_Int( &p );
					if ( i < max ) {
						to[i] = num;
					}
				}
			}
		}
	}
	liveWorld = p;
	G_Printf( "LIVE loaded\n" );
}

static void Live_Item( char *name, qboolean hidden, int left, vec3_t origin ) {
	int			i, j;
	gentity_t	*ent;
	vec3_t		home;

	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( !ent->inuse || ent->s.eType != ET_ITEM || !ent->item || ( ent->flags & FL_DROPPED_ITEM ) ) {
			continue;
		}
		G_StateHome( ent, home );
		if ( Distance( home, origin ) > 1 ) {
			continue;
		}
#ifdef LIVE_STATE
		if ( G_StateAway( ent ) ) {
			return;
		}
#endif
		if ( ent->numSpotGuns ) {		// this spot takes turns: same gun as before
			for ( j = 0 ; j < ent->numSpotGuns ; j++ ) {
				if ( !strcmp( ent->spotGuns[j]->classname, name ) ) {
					ent->item = ent->spotGuns[j];
					ent->classname = ent->item->classname;
					ent->s.modelindex = ent->item - bg_itemlist;
					break;
				}
			}
		} else if ( strcmp( ent->item->classname, name ) ) {
			continue;
		}
		if ( hidden ) {
			ent->s.eFlags |= EF_NODRAW;
			ent->r.svFlags |= SVF_NOCLIENT;
			ent->r.contents = 0;
			ent->think = left >= 0 ? RespawnItem : 0;
			ent->nextthink = left >= 0 ? level.time + left + 1 : 0;
		} else {
			ent->s.eFlags &= ~EF_NODRAW;
			ent->r.svFlags &= ~SVF_NOCLIENT;
			ent->r.contents = CONTENTS_TRIGGER;
			ent->nextthink = 0;
		}
		trap_LinkEntity( ent );
		return;
	}
}

/*
============
G_LiveWorld

Every frame: puts the items and platforms back once the new map has settled,
before the first player is in it
============
*/
void G_LiveWorld( void ) {
	char		*token, name[MAX_QPATH], model[MAX_QPATH];
	int			a, b, state, type, age, aage, left;
	vec3_t		v;
	gentity_t	*ent;
	gitem_t		*item;
	int			i, shift;
	static byte	placed[MAX_GENTITIES];

	if ( !liveWorld || level.time < liveStart + LIVE_SETTLE ) {
		return;
	}
	shift = 0;
	memset( placed, 0, sizeof( placed ) );
#ifdef LIVE_STATE
	G_StateBegin();
#endif
	while ( 1 ) {
		token = COM_Parse( &liveWorld );
		if ( !token[0] || !strcmp( token, "end" ) ) {
			break;
		}
#ifdef LIVE_STATE
		if ( G_StateLine( token, &liveWorld ) ) {
			continue;
		}
#endif
		if ( !strcmp( token, "item" ) ) {
			Q_strncpyz( name, COM_Parse( &liveWorld ), sizeof( name ) );
			a = Live_Int( &liveWorld );
			b = Live_Int( &liveWorld );
			Live_Vec( &liveWorld, v );
			Live_Item( name, a, b, v );
		} else if ( !strcmp( token, "dropped" ) ) {
			Q_strncpyz( name, COM_Parse( &liveWorld ), sizeof( name ) );
			a = Live_Int( &liveWorld );
			b = Live_Int( &liveWorld );
			Live_Vec( &liveWorld, v );
			for ( item = bg_itemlist + 1 ; item->classname ; item++ ) {
				if ( !strcmp( item->classname, name ) ) {
					ent = LaunchItem( item, v, vec3_origin );
					ent->count = a;
					ent->nextthink = level.time + ( b > 0 ? b : 1 );
					break;
				}
			}
#ifdef MOVER_AXLE
		} else if ( !strcmp( token, "clock" ) ) {
			a = Live_Int( &liveWorld );
			b = Live_Int( &liveWorld );
			G_ClockLoad( a, b );
#endif
		} else if ( !strcmp( token, "broken" ) ) {
			a = Live_Int( &liveWorld );
			b = Live_Int( &liveWorld );
			G_BreakLoad( a, b, COM_Parse( &liveWorld ) );
		} else if ( !strcmp( token, "mover" ) ) {
			a = Live_Int( &liveWorld );
			Q_strncpyz( name, COM_Parse( &liveWorld ), sizeof( name ) );
			Q_strncpyz( model, COM_Parse( &liveWorld ), sizeof( model ) );
			state = Live_Int( &liveWorld );
			type = Live_Int( &liveWorld );
			age = Live_Int( &liveWorld );
			aage = Live_Int( &liveWorld );
			left = Live_Int( &liveWorld );
			ent = Live_Mover( a );
			if ( !ent || strcmp( ent->classname, name ) || strcmp( ent->model, model ) ) {
				continue;
			}
			// (bobbing and swinging ones also have reached set, so check them first)
			if ( type == TR_SINE || type == TR_LINEAR ) {
				if ( type == TR_SINE ) {
					shift = level.time - age - ent->s.pos.trTime;
					placed[ent->s.number] = 1;
				}
				ent->s.pos.trTime = level.time - age;
				ent->s.apos.trTime = level.time - aage;
				BG_EvaluateTrajectory( &ent->s.pos, level.time, ent->r.currentOrigin );
				BG_EvaluateTrajectory( &ent->s.apos, level.time, ent->r.currentAngles );
				trap_LinkEntity( ent );
			} else if ( ent->s.apos.trType == TR_SINE || ent->s.apos.trType == TR_LINEAR ) {
				ent->s.apos.trTime = level.time - aage;
				BG_EvaluateTrajectory( &ent->s.apos, level.time, ent->r.currentAngles );
				trap_LinkEntity( ent );
			} else if ( ent->reached == Reached_BinaryMover ) {
				if ( state != MOVER_POS1 ) {
					if ( ent->teammaster == ent || !ent->teammaster ) {
						trap_AdjustAreaPortalState( ent, qtrue );
					}
					SetMoverState( ent, state, level.time - age );
					if ( state == MOVER_POS2 && left > 0 ) {
						ent->think = ReturnToPos1;
						ent->nextthink = level.time + left;
					}
				}
			}
		}
	}
	// platforms that are new on this map: in step with the others
	for ( i = MAX_CLIENTS, ent = g_entities + i ; i < level.num_entities ; i++, ent++ ) {
		if ( shift && Live_IsMover( ent ) && ent->s.pos.trType == TR_SINE && !placed[i] ) {
			ent->s.pos.trTime += shift;
		}
	}
	liveWorld = NULL;
#ifdef LIVE_STATE
	G_StateEnd();
#endif
	CalculateRanks();
}

// is there room for a player here?
static qboolean Live_Fits( gentity_t *ent, vec3_t origin ) {
	trace_t		tr;
#ifdef MAX_GRAV_ZONES
	vec3_t		mins, maxs;

	// zerog: they may be standing on a wall
	BG_BoxToWorld( livePlayers[ent - g_entities].stats[STAT_DOWN], playerMins, playerMaxs, mins, maxs );
	trap_Trace( &tr, origin, mins, maxs, origin, ent->s.number, MASK_PLAYERSOLID );
#else
	trap_Trace( &tr, origin, playerMins, playerMaxs, origin, ent->s.number, MASK_PLAYERSOLID );
#endif
	return !tr.startsolid && !tr.allsolid;
}

/*
============
G_LivePlayer

ClientSpawn asks: does this player continue where they were? Then this gives
the place. qfalse = a normal spawn (new here, was dead or watching, or there's
no room there any more).
============
*/
qboolean G_LivePlayer( gentity_t *ent, vec3_t origin, vec3_t angles ) {
	livePlayer_t	*lp = &livePlayers[ent - g_entities];
	gentity_t		*mover;
	vec3_t			try;
	int				i;
	static const signed char	nudge[][3] = {
		{ 0, 0, 0 }, { 0, 0, 1 }, { 0, 0, 8 }, { 32, 0, 1 }, { -32, 0, 1 }, { 0, 32, 1 }, { 0, -32, 1 },
		{ 32, 32, 1 }, { -32, 32, 1 }, { 32, -32, 1 }, { -32, -32, 1 } };

	if ( !lp->valid || lp->health <= 0 || level.time - liveStart > LIVE_MAX_AGE
		|| ent->client->sess.sessionTeam == TEAM_SPECTATOR
		|| lp->persistant[PERS_TEAM] != ent->client->sess.sessionTeam ) {
		return qfalse;
	}
	if ( lp->mover >= 0 ) {		// the platform has moved on in the meantime
#ifdef LIVE_STATE
		lp->mover = G_StateMover( lp->mover );
#endif
		mover = Live_Mover( lp->mover );
		if ( !mover ) {
			return qfalse;
		}
		VectorAdd( lp->origin, mover->r.currentOrigin, lp->origin );
		lp->mover = -1;
	}
	for ( i = 0 ; i < ARRAY_LEN( nudge ) ; i++ ) {
		VectorSet( try, lp->origin[0] + nudge[i][0], lp->origin[1] + nudge[i][1], lp->origin[2] + nudge[i][2] );
		if ( Live_Fits( ent, try ) ) {
			VectorCopy( try, origin );
			VectorCopy( lp->angles, angles );
			angles[ROLL] = 0;
			return qtrue;
		}
	}
	G_Printf( "LIVE player %i: no room at %s\n", (int)( ent - g_entities ), vtos( lp->origin ) );
	return qfalse;
}

/*
============
G_LiveScores

ClientBegin, before the player spawns: the scores count for everybody, also for
who was dead or gets a normal spawn
============
*/
qboolean G_LiveScores( gentity_t *ent ) {
	livePlayer_t	*lp = &livePlayers[ent - g_entities];
	gclient_t		*cl = ent->client;
	int				i;

	if ( !lp->valid || level.time - liveStart > LIVE_MAX_AGE ) {
		return qfalse;
	}
	for ( i = 0 ; i < MAX_PERSISTANT ; i++ ) {
		cl->ps.persistant[i] = lp->persistant[i];
	}
	cl->accuracy_hits = lp->hits;
	cl->accuracy_shots = lp->shots;
	cl->pers.enterTime = level.time - lp->timeInGame;
	cl->pers.teamState.captures = lp->teamState[0];
	cl->pers.teamState.basedefense = lp->teamState[1];
	cl->pers.teamState.carrierdefense = lp->teamState[2];
	cl->pers.teamState.flagrecovery = lp->teamState[3];
	cl->pers.teamState.fragcarrier = lp->teamState[4];
	cl->pers.teamState.assists = lp->teamState[5];
	cl->pers.voteCount = lp->teamState[6];
	return qtrue;
}

/*
============
G_LiveInventory

ClientSpawn, for a player who continues: health, guns, ammo, powerups
============
*/
void G_LiveInventory( gentity_t *ent ) {
	livePlayer_t	*lp = &livePlayers[ent - g_entities];
	playerState_t	*ps = &ent->client->ps;
	int				i, maxHealth;

	maxHealth = ps->stats[STAT_MAX_HEALTH];
	for ( i = 0 ; i < MAX_STATS ; i++ ) {
		ps->stats[i] = lp->stats[i];
	}
	ps->stats[STAT_MAX_HEALTH] = maxHealth;
	ent->health = ps->stats[STAT_HEALTH] = lp->health;
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
		ps->ammo[i] = lp->ammo[i];
	}
	for ( i = 0 ; i < MAX_POWERUPS ; i++ ) {
		ps->powerups[i] = lp->powerups[i];
		if ( ps->powerups[i] && ps->powerups[i] != INT_MAX ) {
			ps->powerups[i] += level.time;
		}
	}
	ps->weapon = lp->weapon;
	ps->weaponstate = WEAPON_READY;
	ps->pm_flags = lp->pmFlags;
	// (0 until the first move otherwise, and the view would visibly rise)
	ps->viewheight = ( ps->pm_flags & PMF_DUCKED ) ? CROUCH_VIEWHEIGHT : DEFAULT_VIEWHEIGHT;
#ifdef MAX_GRAV_ZONES
	if ( ps->stats[STAT_DOWN] ) {
		ps->viewheight = 0;		// see BG_ViewHeight
	}
#endif
	ps->pm_time = 0;
	VectorCopy( lp->velocity, ps->velocity );
	ent->client->airOutTime = level.time + lp->airLeft;
	lp->valid = qfalse;		// only once
}

// this player left, or somebody new has this place
void G_LiveForget( int clientNum ) {
	livePlayers[clientNum].valid = qfalse;
}

/*
============
G_PureCheck

A server with sv_pure 1 tells the players which .pk3 files to use, and kicks
those who report another one. After a live update players have several versions
of the mod, and Quake has a bug there: leave to the menu, and it loads the menu
from some version or other; join again, and it still reports that file, although
it plays with the right one. "Unpure client detected", though nothing is wrong.

The list of files is made while a map loads, the kicking looks at sv_pure all
the time. So on our own server it's only on while a map loads: everybody still
gets and uses exactly the server's files, and nobody is kicked.
============
*/
void G_PureCheck( qboolean shutdown ) {
	static int		mapStart;		// (statics start at 0 again with every map)
	static qboolean	done;

	if ( !g_dedicated.integer ) {
		return;
	}
	if ( shutdown ) {
		if ( trap_Cvar_VariableIntegerValue( "mm_pure" ) ) {
			trap_Cvar_Set( "sv_pure", "1" );
			trap_Cvar_Set( "mm_pure", "0" );
		}
	} else if ( !mapStart ) {
		mapStart = level.time;		// (level.startTime can be from before a live switch)
	} else if ( !done && level.time > mapStart + 600 ) {
		done = qtrue;
		if ( trap_Cvar_VariableIntegerValue( "sv_pure" ) ) {
			trap_Cvar_Set( "mm_pure", "1" );
			trap_Cvar_Set( "sv_pure", "0" );
		}
	}
}

/*
============
G_NewsJoin, G_NewsFrame

What's new in this version, in the chat: everyone who comes in gets it a moment
later, and their own game shows it if it hasn't yet (CG_News). It's in news.txt,
which update.sh writes: first the name of the version, then a line for each change.
============
*/
#define NEWS_FILE		"news.txt"
#define NEWS_WAIT		1500		// ms after they came in

static char	newsText[900];
static int	newsTime[MAX_CLIENTS];

void G_NewsJoin( int clientNum ) {
	newsTime[clientNum] = level.time + NEWS_WAIT;
}

void G_NewsLoad( void ) {
	fileHandle_t	f;
	int				len;
	char			*p;

	memset( newsTime, 0, sizeof( newsTime ) );
	newsText[0] = 0;
	len = trap_FS_FOpenFile( NEWS_FILE, &f, FS_READ );
	if ( !f ) {
		return;
	}
	if ( len >= sizeof( newsText ) ) {
		len = sizeof( newsText ) - 1;
	}
	if ( len > 0 ) {
		trap_FS_Read( newsText, len, f );
		newsText[len] = 0;
	}
	trap_FS_FCloseFile( f );
	for ( p = newsText ; *p ; p++ ) {
		if ( *p == '"' ) {
			*p = '\'';			// it goes to the players in quotes
		}
	}
}

void G_NewsFrame( void ) {
	int		i;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( newsTime[i] && level.time >= newsTime[i] ) {
			newsTime[i] = 0;
			if ( newsText[0] && level.clients[i].pers.connected == CON_CONNECTED
				&& !( g_entities[i].r.svFlags & SVF_BOT ) ) {
				trap_SendServerCommand( i, va( "news \"%s\"", newsText ) );
			}
		}
	}
}

/*
============
G_BotCommand

"addbot" and "removebot" from a player, not from the server itself (the menu sends those):
everybody may add bots and take bots out again, but not kick people
============
*/
#define MAX_ADDED_BOTS		8		// and there's always room for:
#define FREE_PLACES			4

qboolean G_BotCommand( gentity_t *ent, const char *cmd ) {
	char		name[MAX_TOKEN_CHARS], arg[MAX_TOKEN_CHARS];
	const char	*team;
	int			i, skill, delay, bots, all;

	if ( !Q_stricmp( cmd, "removebot" ) ) {
		trap_Argv( 1, arg, sizeof( arg ) );
		i = atoi( arg );
		if ( arg[0] < '0' || arg[0] > '9' || i >= level.maxclients || level.clients[i].pers.connected == CON_DISCONNECTED
			|| !( g_entities[i].r.svFlags & SVF_BOT ) ) {
			trap_SendServerCommand( ent - g_entities, "print \"Only bots can be removed.\n\"" );
			return qtrue;
		}
		trap_SendServerCommand( -1, va( "print \"%s" S_COLOR_WHITE " removed a bot\n\"", ent->client->pers.netname ) );
		trap_SendConsoleCommand( EXEC_APPEND, va( "clientkick %i\n", i ) );
		return qtrue;
	}
	if ( Q_stricmp( cmd, "addbot" ) ) {
		return qfalse;
	}
	if ( !trap_Cvar_VariableIntegerValue( "bot_enable" ) || level.intermissiontime ) {
		return qtrue;
	}
	bots = all = 0;
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( level.clients[i].pers.connected != CON_DISCONNECTED ) {
			all++;
			if ( g_entities[i].r.svFlags & SVF_BOT ) {
				bots++;
			}
		}
	}
	if ( bots >= MAX_ADDED_BOTS || all >= level.maxclients - FREE_PLACES ) {
		trap_SendServerCommand( ent - g_entities, "print \"There are enough bots. Remove one first.\n\"" );
		return qtrue;
	}
	// this goes into the console of the server, so only what a bot can really be called
	trap_Argv( 1, name, sizeof( name ) );
	for ( i = 0 ; name[i] ; i++ ) {
		if ( !( ( name[i] >= 'a' && name[i] <= 'z' ) || ( name[i] >= 'A' && name[i] <= 'Z' ) || ( name[i] >= '0' && name[i] <= '9' ) || name[i] == '_' ) ) {
			break;
		}
	}
	if ( !name[0] || name[i] || ( Q_stricmp( name, "random" ) && !G_GetBotInfoByName( name ) ) ) {
		trap_SendServerCommand( ent - g_entities, "print \"There's no bot with that name.\n\"" );
		return qtrue;
	}
	trap_Argv( 2, arg, sizeof( arg ) );
	skill = arg[0] ? atoi( arg ) : 3;
	skill = skill < 1 ? 1 : skill > 5 ? 5 : skill;
	trap_Argv( 3, arg, sizeof( arg ) );
	team = !Q_stricmp( arg, "red" ) ? "red" : !Q_stricmp( arg, "blue" ) ? "blue" : "free";
	trap_Argv( 4, arg, sizeof( arg ) );
	delay = atoi( arg );
	delay = delay < 0 ? 0 : delay > 10000 ? 10000 : delay;
	trap_SendServerCommand( -1, va( "print \"%s" S_COLOR_WHITE " added a bot\n\"", ent->client->pers.netname ) );
	trap_SendConsoleCommand( EXEC_APPEND, va( "addbot %s %i %s %i\n", name, skill, team, delay ) );
	return qtrue;
}
