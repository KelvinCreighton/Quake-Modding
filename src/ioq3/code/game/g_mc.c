// g_mc.c -- minimods Map Creator, server side
//
// On the map mm_creator (an empty sky box) the game loads a Map Creator map
// file, creator/<mc_map>.mcm, with blocks, items and spawn points:
//	- blocks are solid boxes that are not entities: they live in mc.blocks,
//	  are added to every trace (trap_Trace below) and are sent to the clients
//	  in configstrings (CS_MC_BLOCKS), so the client can draw them and predict
//	  movement against them
//	- items and spawn points are normal entities
// With mc_edit 1, players build in "creative" mode: they fly, can't be hurt
// and their mouse buttons place and remove things (sent by the client as
// mc_place / mc_del commands). Every change is saved to the file a second
// later.

#include "g_local.h"

#define MC_FILE_MAX		( 112 * 1024 )
#define MC_UNDO			256
#define MC_SAVE_DELAY	1000
#define MC_GAMESTATE_LIMIT	12500	// keep the gamestate well below MAX_GAMESTATE_CHARS (16000)
#define MC_JUMP_DOUBLE_TAP	350

static const vec3_t mcSpawnMins = { -16, -16, -24 };
static const vec3_t mcSpawnMaxs = { 16, 16, 32 };

typedef struct {
	int			item;			// bg_itemlist index
	vec3_t		origin;
	gentity_t	*ent;
} mcItem_t;

typedef struct {
	vec3_t		origin;
	float		yaw;
	gentity_t	*ent;
} mcSpawn_t;

typedef enum {
	MC_THING_BLOCK,
	MC_THING_ITEM,
	MC_THING_SPAWN
} mcThing_t;

typedef struct {
	qboolean	removed;		// qtrue: the action removed it, so undo adds it back
	int			thing;			// mcThing_t
	mcBlock_t	block;
	int			item;
	vec3_t		origin;
	float		yaw;
} mcUndo_t;

static struct {
	qboolean	active;			// this is a Map Creator map
	qboolean	edit;			// building (mc_edit 1), not just playing
	char		name[MC_MAX_NAME];

	mcBlock_t	blocks[MC_MAX_BLOCKS];
	int			numBlocks;
	mcItem_t	items[MC_MAX_ITEMS];
	int			numItems;
	mcSpawn_t	spawns[MC_MAX_SPAWNS];
	int			numSpawns;
	gentity_t	*defaultSpawn;	// the spawn point in the .bsp, used until the map has its own

	int			dirtyChunks;	// bit per CS_MC_BLOCKS configstring that must be sent again
	qboolean	spawnsDirty;
	int			saveTime;		// level.time to save the file at, 0 = saved

	mcUndo_t	undo[MC_UNDO];
	int			undoHead;		// next free entry
	int			numUndo;
} mc;

static char mcFileBuf[MC_FILE_MAX];

qboolean G_MC_Active( void ) {
	return mc.active;
}

qboolean G_MC_Editing( void ) {
	return mc.active && mc.edit;
}

qboolean G_MC_IsCreative( gentity_t *ent ) {
	return ent->client && ( ent->client->ps.stats[STAT_MC] & MC_CREATIVE );
}

/*
==================
Collision: every trace the game makes also hits the blocks. These replace
the engine calls (renamed trap_EngineTrace / trap_EnginePointContents in
g_syscalls.asm and g_syscalls.c), so all game code gets it automatically.
==================
*/
void trap_Trace( trace_t *results, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int passEntityNum, int contentmask ) {
	trap_EngineTrace( results, start, mins, maxs, end, passEntityNum, contentmask );
	if ( mc.numBlocks ) {
		BG_MC_Trace( results, start, mins, maxs, end, contentmask, mc.blocks, mc.numBlocks );
	}
}

int trap_PointContents( const vec3_t point, int passEntityNum ) {
	int		contents;

	contents = trap_EnginePointContents( point, passEntityNum );
	if ( mc.numBlocks && BG_MC_PointBlock( point, mc.blocks, mc.numBlocks ) >= 0 ) {
		contents |= CONTENTS_SOLID;
	}
	return contents;
}

static void G_MC_Message( gentity_t *ent, const char *msg ) {
	if ( ent && ent->client ) {
		trap_SendServerCommand( ent - g_entities, va( "mcmsg \"%s\"", msg ) );
	}
}

static void G_MC_Changed( void ) {
	if ( mc.edit ) {
		mc.saveTime = level.time + MC_SAVE_DELAY;
	}
}

/*
==================
Configstrings
==================
*/
static void G_MC_SendChunk( int chunk ) {
	char	buf[MC_CHUNK_BLOCKS * MC_BLOCK_CHARS + 1];
	int		i, n;

	n = 0;
	for ( i = chunk * MC_CHUNK_BLOCKS ; i < mc.numBlocks && i < ( chunk + 1 ) * MC_CHUNK_BLOCKS ; i++ ) {
		BG_MC_EncodeBlock( &mc.blocks[i], buf + n );
		n += MC_BLOCK_CHARS;
	}
	buf[n] = 0;
	trap_SetConfigstring( CS_MC_BLOCKS + chunk, buf );
}

static void G_MC_SendSpawns( void ) {
	char	buf[MAX_STRING_CHARS];
	int		i;

	buf[0] = 0;
	// players only need to see the spawn points while building
	if ( mc.edit ) {
		for ( i = 0 ; i < mc.numSpawns ; i++ ) {
			Q_strcat( buf, sizeof( buf ), va( "%i %i %i %i;", (int)mc.spawns[i].origin[0],
				(int)mc.spawns[i].origin[1], (int)mc.spawns[i].origin[2], (int)mc.spawns[i].yaw ) );
		}
	}
	trap_SetConfigstring( CS_MC_SPAWNS, buf );
}

// total size of all configstrings, as the client counts it for its gamestate
static int G_MC_GamestateSize( void ) {
	char	buf[MAX_STRING_CHARS];
	int		i, total;

	total = 1;
	for ( i = 0 ; i < MAX_CONFIGSTRINGS ; i++ ) {
		trap_GetConfigstring( i, buf, sizeof( buf ) );
		if ( buf[0] ) {
			total += strlen( buf ) + 1;
		}
	}
	return total;
}

/*
==================
Blocks, items and spawn points
==================
*/
static int G_MC_FindBlock( const int *origin, const int *size ) {
	int		i;

	for ( i = 0 ; i < mc.numBlocks ; i++ ) {
		if ( mc.blocks[i].origin[0] == origin[0] && mc.blocks[i].origin[1] == origin[1]
			&& mc.blocks[i].origin[2] == origin[2] && mc.blocks[i].size[0] == size[0]
			&& mc.blocks[i].size[1] == size[1] && mc.blocks[i].size[2] == size[2] ) {
			return i;
		}
	}
	return -1;
}

static void G_MC_AddBlock( const mcBlock_t *b ) {
	mc.blocks[mc.numBlocks] = *b;
	BG_MC_SetBounds( &mc.blocks[mc.numBlocks] );
	mc.dirtyChunks |= 1 << ( mc.numBlocks / MC_CHUNK_BLOCKS );
	mc.numBlocks++;
	G_MC_Changed();
}

static void G_MC_RemoveBlock( int i ) {
	int		last;

	last = mc.numBlocks - 1;
	if ( i != last ) {
		mc.blocks[i] = mc.blocks[last];		// keep the list packed
	}
	mc.dirtyChunks |= ( 1 << ( i / MC_CHUNK_BLOCKS ) ) | ( 1 << ( last / MC_CHUNK_BLOCKS ) );
	mc.numBlocks--;
	G_MC_Changed();
}

// NULL if the block can go there, else why not
static const char *G_MC_CantPlaceBlock( const mcBlock_t *b ) {
	int			i;
	gentity_t	*ent;
	vec3_t		mins, maxs;

	if ( !BG_MC_ValidBlock( b ) ) {
		return "That's outside the building area";
	}
	if ( mc.numBlocks >= MC_MAX_BLOCKS ) {
		return va( "Block limit reached (%i)", MC_MAX_BLOCKS );
	}
	for ( i = 0 ; i < mc.numBlocks ; i++ ) {
		if ( BG_MC_BlocksOverlap( b, &mc.blocks[i] ) ) {
			return "Another block is in the way";
		}
	}
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		ent = &g_entities[i];
		if ( !ent->inuse || !ent->client || ent->client->pers.connected != CON_CONNECTED
			|| ent->client->sess.sessionTeam == TEAM_SPECTATOR || ent->health <= 0 ) {
			continue;
		}
		VectorAdd( ent->client->ps.origin, ent->r.mins, mins );
		VectorAdd( ent->client->ps.origin, ent->r.maxs, maxs );
		if ( BG_MC_BoxOverlapsBlock( mins, maxs, b ) ) {
			return "A player is in the way";
		}
	}
	if ( mc.numBlocks > 200 && G_MC_GamestateSize() + MC_BLOCK_CHARS > MC_GAMESTATE_LIMIT ) {
		return "This map is full";
	}
	return NULL;
}

static qboolean G_MC_InArea( const vec3_t origin ) {
	return origin[0] >= MC_MIN_XY && origin[0] <= MC_MAX_XY && origin[1] >= MC_MIN_XY
		&& origin[1] <= MC_MAX_XY && origin[2] >= MC_MIN_Z && origin[2] <= MC_MAX_Z;
}

static void G_MC_AddItem( int item, const vec3_t origin ) {
	gentity_t	*ent;

	ent = G_Spawn();
	ent->classname = bg_itemlist[item].classname;
	VectorCopy( origin, ent->s.origin );
	ent->spawnflags = 1;			// suspended: stays exactly where it was put
	level.numSpawnVars = 0;			// G_SpawnItem reads spawn keys: there are none
	G_SpawnItem( ent, &bg_itemlist[item] );

	mc.items[mc.numItems].item = item;
	VectorCopy( origin, mc.items[mc.numItems].origin );
	mc.items[mc.numItems].ent = ent;
	mc.numItems++;
	G_MC_Changed();
}

static void G_MC_RemoveItem( int i ) {
	if ( mc.items[i].ent && mc.items[i].ent->inuse ) {
		G_FreeEntity( mc.items[i].ent );
	}
	mc.items[i] = mc.items[mc.numItems - 1];
	mc.numItems--;
	G_MC_Changed();
}

// the .bsp's own spawn point is only used while the map has none
static void G_MC_UpdateDefaultSpawn( void ) {
	if ( mc.defaultSpawn ) {
		mc.defaultSpawn->classname = mc.numSpawns ? "mc_unused_spawn" : "info_player_deathmatch";
	}
}

static void G_MC_AddSpawn( const vec3_t origin, float yaw ) {
	gentity_t	*ent;
	mcSpawn_t	*sp;

	ent = G_Spawn();
	ent->classname = "info_player_deathmatch";
	VectorCopy( origin, ent->s.origin );
	VectorSet( ent->s.angles, 0, yaw, 0 );
	G_SetOrigin( ent, ent->s.origin );

	sp = &mc.spawns[mc.numSpawns++];
	VectorCopy( origin, sp->origin );
	sp->yaw = yaw;
	sp->ent = ent;
	G_MC_UpdateDefaultSpawn();
	mc.spawnsDirty = qtrue;
	G_MC_Changed();
}

static void G_MC_RemoveSpawn( int i ) {
	G_FreeEntity( mc.spawns[i].ent );
	mc.spawns[i] = mc.spawns[mc.numSpawns - 1];
	mc.numSpawns--;
	G_MC_UpdateDefaultSpawn();
	mc.spawnsDirty = qtrue;
	G_MC_Changed();
}

static int G_MC_FindSpawn( const vec3_t origin ) {
	int		i;

	for ( i = 0 ; i < mc.numSpawns ; i++ ) {
		if ( Distance( mc.spawns[i].origin, origin ) < 4 ) {
			return i;
		}
	}
	return -1;
}

static int G_MC_FindItemAt( int item, const vec3_t origin ) {
	int		i;

	for ( i = 0 ; i < mc.numItems ; i++ ) {
		if ( mc.items[i].item == item && Distance( mc.items[i].origin, origin ) < 4 ) {
			return i;
		}
	}
	return -1;
}

/*
==================
Undo
==================
*/
static mcUndo_t *G_MC_PushUndo( qboolean removed, int thing ) {
	mcUndo_t	*u;

	u = &mc.undo[mc.undoHead];
	memset( u, 0, sizeof( *u ) );
	u->removed = removed;
	u->thing = thing;
	mc.undoHead = ( mc.undoHead + 1 ) % MC_UNDO;
	if ( mc.numUndo < MC_UNDO ) {
		mc.numUndo++;
	}
	return u;
}

static void G_MC_Undo( gentity_t *ent ) {
	mcUndo_t	*u;
	const char	*err;
	int			i;

	if ( !mc.numUndo ) {
		G_MC_Message( ent, "Nothing to undo" );
		return;
	}
	mc.undoHead = ( mc.undoHead + MC_UNDO - 1 ) % MC_UNDO;
	mc.numUndo--;
	u = &mc.undo[mc.undoHead];

	switch ( u->thing ) {
	case MC_THING_BLOCK:
		if ( u->removed ) {
			err = G_MC_CantPlaceBlock( &u->block );
			if ( err ) {
				G_MC_Message( ent, va( "Can't undo: %s", err ) );
				return;
			}
			G_MC_AddBlock( &u->block );
		} else {
			i = G_MC_FindBlock( u->block.origin, u->block.size );
			if ( i >= 0 ) {
				G_MC_RemoveBlock( i );
			}
		}
		break;
	case MC_THING_ITEM:
		if ( u->removed ) {
			if ( mc.numItems < MC_MAX_ITEMS ) {
				G_MC_AddItem( u->item, u->origin );
			}
		} else {
			i = G_MC_FindItemAt( u->item, u->origin );
			if ( i >= 0 ) {
				G_MC_RemoveItem( i );
			}
		}
		break;
	case MC_THING_SPAWN:
		if ( u->removed ) {
			if ( mc.numSpawns < MC_MAX_SPAWNS ) {
				G_MC_AddSpawn( u->origin, u->yaw );
			}
		} else {
			i = G_MC_FindSpawn( u->origin );
			if ( i >= 0 ) {
				G_MC_RemoveSpawn( i );
			}
		}
		break;
	}
	G_MC_Message( ent, "Undone" );
}

/*
==================
Map files
==================
*/
static void G_MC_Path( char *path, int size ) {
	Com_sprintf( path, size, "%s/%s.%s", MC_DIR, mc.name, MC_EXT );
}

static void G_MC_Save( void ) {
	char			path[MAX_QPATH];
	fileHandle_t	f;
	char			*p, *end;
	int				i;
	mcBlock_t		*b;

	mc.saveTime = 0;
	p = mcFileBuf;
	end = mcFileBuf + sizeof( mcFileBuf );
	Com_sprintf( p, end - p, "// Map Creator map \"%s\" (minimods). Made in the game: MAP CREATOR in the main menu.\n"
		"// block <texture> <kind> <x> <y> <z> <x size> <y size> <z size>   (x y z = lowest corner)\n"
		"// item <classname> <x> <y> <z>\n// spawn <x> <y> <z> <facing angle>\nversion 1\n", mc.name );
	p += strlen( p );
	for ( i = 0, b = mc.blocks ; i < mc.numBlocks && end - p > 128 ; i++, b++ ) {
		Com_sprintf( p, end - p, "block %s %s %i %i %i %i %i %i\n", mcTextures[b->tex].key, mcKinds[b->kind].key,
			b->origin[0], b->origin[1], b->origin[2], b->size[0], b->size[1], b->size[2] );
		p += strlen( p );
	}
	for ( i = 0 ; i < mc.numItems && end - p > 128 ; i++ ) {
		Com_sprintf( p, end - p, "item %s %i %i %i\n", bg_itemlist[mc.items[i].item].classname,
			(int)mc.items[i].origin[0], (int)mc.items[i].origin[1], (int)mc.items[i].origin[2] );
		p += strlen( p );
	}
	for ( i = 0 ; i < mc.numSpawns && end - p > 128 ; i++ ) {
		Com_sprintf( p, end - p, "spawn %i %i %i %i\n", (int)mc.spawns[i].origin[0],
			(int)mc.spawns[i].origin[1], (int)mc.spawns[i].origin[2], (int)mc.spawns[i].yaw );
		p += strlen( p );
	}

	G_MC_Path( path, sizeof( path ) );
	trap_FS_FOpenFile( path, &f, FS_WRITE );
	if ( !f ) {
		G_Printf( S_COLOR_RED "Map Creator: couldn't write %s\n", path );
		return;
	}
	trap_FS_Write( mcFileBuf, p - mcFileBuf, f );
	trap_FS_FCloseFile( f );
}

static int G_MC_ParseInt( char **p ) {
	return atoi( COM_ParseExt( p, qfalse ) );
}

static qboolean G_MC_Load( void ) {
	char			path[MAX_QPATH];
	fileHandle_t	f;
	int				len, item, skipped;
	char			*p, *tok;
	mcBlock_t		b;
	vec3_t			origin;
	float			yaw;

	skipped = 0;
	G_MC_Path( path, sizeof( path ) );
	len = trap_FS_FOpenFile( path, &f, FS_READ );
	if ( !f ) {
		return qfalse;
	}
	if ( len <= 0 ) {			// a deleted map: start again
		trap_FS_FCloseFile( f );
		return qfalse;
	}
	if ( len >= sizeof( mcFileBuf ) ) {
		G_Printf( S_COLOR_YELLOW "Map Creator: %s is too big, only the start is loaded\n", path );
		len = sizeof( mcFileBuf ) - 1;
	}
	trap_FS_Read( mcFileBuf, len, f );
	trap_FS_FCloseFile( f );
	mcFileBuf[len] = 0;

	p = mcFileBuf;
	while ( 1 ) {
		tok = COM_ParseExt( &p, qtrue );
		if ( !tok[0] ) {
			break;
		}
		if ( !Q_stricmp( tok, "block" ) ) {
			memset( &b, 0, sizeof( b ) );
			b.tex = BG_MC_TextureForKey( COM_ParseExt( &p, qfalse ) );
			b.kind = BG_MC_KindForKey( COM_ParseExt( &p, qfalse ) );
			b.origin[0] = G_MC_ParseInt( &p );
			b.origin[1] = G_MC_ParseInt( &p );
			b.origin[2] = G_MC_ParseInt( &p );
			b.size[0] = G_MC_ParseInt( &p );
			b.size[1] = G_MC_ParseInt( &p );
			b.size[2] = G_MC_ParseInt( &p );
			if ( b.tex < 0 ) {
				b.tex = 0;
			}
			if ( b.kind < 0 ) {
				b.kind = MC_KIND_NORMAL;
			}
			if ( BG_MC_ValidBlock( &b ) && mc.numBlocks < MC_MAX_BLOCKS ) {
				G_MC_AddBlock( &b );
			} else {
				skipped++;
			}
		} else if ( !Q_stricmp( tok, "item" ) ) {
			item = BG_MC_ItemForClassname( COM_ParseExt( &p, qfalse ) );
			origin[0] = G_MC_ParseInt( &p );
			origin[1] = G_MC_ParseInt( &p );
			origin[2] = G_MC_ParseInt( &p );
			if ( item && mc.numItems < MC_MAX_ITEMS && G_MC_InArea( origin ) ) {
				G_MC_AddItem( item, origin );
			} else {
				skipped++;
			}
		} else if ( !Q_stricmp( tok, "spawn" ) ) {
			origin[0] = G_MC_ParseInt( &p );
			origin[1] = G_MC_ParseInt( &p );
			origin[2] = G_MC_ParseInt( &p );
			yaw = G_MC_ParseInt( &p );
			if ( mc.numSpawns < MC_MAX_SPAWNS && G_MC_InArea( origin ) ) {
				G_MC_AddSpawn( origin, yaw );
			} else {
				skipped++;
			}
		}
		SkipRestOfLine( &p );
	}
	if ( skipped ) {
		// probably edited by hand: keep the file as it was before the first save changes it
		G_Printf( S_COLOR_YELLOW "Map Creator: %i lines of %s couldn't be used (not on the 8 unit grid, "
			"outside the area or over a limit); the old file is kept as %s.bak\n", skipped, path, path );
		mcFileBuf[len] = 0;
		trap_FS_FOpenFile( va( "%s.bak", path ), &f, FS_WRITE );
		if ( f ) {
			trap_FS_Write( mcFileBuf, len, f );
			trap_FS_FCloseFile( f );
		}
	}
	mc.saveTime = 0;			// loading isn't a change
	return qtrue;
}

// a new map starts with a floor to stand on
static void G_MC_NewMap( void ) {
	mcBlock_t	b;

	memset( &b, 0, sizeof( b ) );
	b.tex = BG_MC_TextureForKey( "gray" );
	b.kind = MC_KIND_NORMAL;
	VectorSet( b.origin, -512, -512, -16 );
	VectorSet( b.size, 1024, 1024, 16 );
	G_MC_AddBlock( &b );
}

static void G_MC_CleanName( const char *in, char *out, int size ) {
	int		n;

	n = 0;
	for ( ; *in && n < size - 1 ; in++ ) {
		if ( ( *in >= 'a' && *in <= 'z' ) || ( *in >= 'A' && *in <= 'Z' ) || ( *in >= '0' && *in <= '9' )
			|| *in == '_' || *in == '-' ) {
			out[n++] = *in;
		}
	}
	out[n] = 0;
	if ( !n ) {
		Q_strncpyz( out, "untitled", size );
	}
}

/*
==================
G_MC_Init

Called from G_InitGame after the map's own entities are spawned, before
the list of used items is sent to the clients.
==================
*/
void G_MC_Init( void ) {
	char		buf[MAX_QPATH];
	vmCvar_t	cv;
	int			i, item;

	memset( &mc, 0, sizeof( mc ) );
	trap_Cvar_Register( &cv, "mc_map", "", 0 );
	trap_Cvar_Register( &cv, "mc_edit", "0", 0 );

	trap_Cvar_VariableStringBuffer( "mapname", buf, sizeof( buf ) );
	if ( Q_stricmp( buf, MC_MAPNAME ) ) {
		return;
	}
	mc.active = qtrue;
	mc.edit = trap_Cvar_VariableIntegerValue( "mc_edit" ) != 0;
	trap_Cvar_VariableStringBuffer( "mc_map", buf, sizeof( buf ) );
	G_MC_CleanName( buf, mc.name, sizeof( mc.name ) );

	mc.defaultSpawn = G_Find( NULL, FOFS( classname ), "info_player_deathmatch" );

	if ( !G_MC_Load() ) {
		G_MC_NewMap();
		if ( mc.edit ) {
			G_MC_Save();		// so the new map shows up in the menu straight away
		}
	}
	G_MC_UpdateDefaultSpawn();

	// while building, every item can be placed: load them all now
	if ( mc.edit ) {
		for ( i = 0 ; mcPaletteItems[i] ; i++ ) {
			item = BG_MC_ItemForClassname( mcPaletteItems[i] );
			if ( item ) {
				RegisterItem( &bg_itemlist[item] );
			}
		}
	}

	trap_SetConfigstring( CS_MC_INFO, va( "\\e\\%i\\n\\%s", mc.edit, mc.name ) );
	for ( i = 0 ; i < MC_NUM_CHUNKS ; i++ ) {
		G_MC_SendChunk( i );
	}
	mc.dirtyChunks = 0;
	G_MC_SendSpawns();
	mc.spawnsDirty = qfalse;

	G_Printf( "Map Creator: %s \"%s\": %i blocks, %i items, %i spawn points\n",
		mc.edit ? "building" : "playing", mc.name, mc.numBlocks, mc.numItems, mc.numSpawns );
}

void G_MC_Shutdown( void ) {
	if ( mc.active && mc.saveTime ) {
		G_MC_Save();
	}
}

void G_MC_RunFrame( void ) {
	int		i;

	if ( !mc.active ) {
		return;
	}
	for ( i = 0 ; i < MC_NUM_CHUNKS ; i++ ) {
		if ( mc.dirtyChunks & ( 1 << i ) ) {
			G_MC_SendChunk( i );
		}
	}
	mc.dirtyChunks = 0;
	if ( mc.spawnsDirty ) {
		G_MC_SendSpawns();
		mc.spawnsDirty = qfalse;
	}
	if ( mc.saveTime && level.time >= mc.saveTime ) {
		G_MC_Save();
	}
}

/*
==================
Creative mode
==================
*/
static void G_MC_MakeCreative( gentity_t *ent ) {
	gclient_t	*client;
	int			i;

	client = ent->client;
	client->ps.stats[STAT_MC] = MC_CREATIVE;
	client->ps.stats[STAT_WEAPONS] = 0;
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
		client->ps.ammo[i] = 0;
	}
	for ( i = 0 ; i < MAX_POWERUPS ; i++ ) {
		client->ps.powerups[i] = 0;
	}
	client->ps.weapon = WP_NONE;
	client->ps.weaponstate = WEAPON_READY;
	client->ps.weaponTime = 0;
	client->ps.stats[STAT_HOLDABLE_ITEM] = 0;
	client->ps.stats[STAT_TELEPORTS] = 0;
	client->ps.stats[STAT_ARMOR] = 0;
	ent->health = client->ps.stats[STAT_HEALTH] = 100;
	ent->s.eFlags &= ~EF_FIRING;
	client->ps.eFlags &= ~EF_FIRING;
}

// end of ClientSpawn: while building, players spawn in creative mode
void G_MC_ClientSpawn( gentity_t *ent ) {
	if ( !G_MC_Editing() || ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
		return;
	}
	if ( !ent->client->pers.mcTest ) {
		G_MC_MakeCreative( ent );
	}
}

// before each move: double tap jump to fly
void G_MC_ClientThink( gentity_t *ent, usercmd_t *ucmd ) {
	gclient_t	*client;
	qboolean	jump;

	client = ent->client;
	if ( !( client->ps.stats[STAT_MC] & MC_CREATIVE ) ) {
		return;
	}
	jump = ucmd->upmove > 0;
	if ( jump && !client->mcJumpHeld ) {
		if ( client->mcLastJump && ucmd->serverTime - client->mcLastJump < MC_JUMP_DOUBLE_TAP ) {
			client->ps.stats[STAT_MC] ^= MC_FLYING;
			client->mcLastJump = 0;
		} else {
			client->mcLastJump = ucmd->serverTime;
		}
	}
	client->mcJumpHeld = jump;
	if ( client->ps.stats[STAT_HEALTH] < 100 && client->ps.stats[STAT_HEALTH] > 0 ) {
		ent->health = client->ps.stats[STAT_HEALTH] = 100;
	}
}

/*
==================
Commands from the client
==================
*/
static void G_MC_Place( gentity_t *ent ) {
	char		arg[MAX_TOKEN_CHARS];
	mcBlock_t	b;
	vec3_t		origin, mins, maxs;
	const char	*err;
	int			i, item;
	mcUndo_t	*u;

	trap_Argv( 1, arg, sizeof( arg ) );
	if ( !Q_stricmp( arg, "b" ) ) {
		// mc_place b <texture> <kind> <x> <y> <z> <x size> <y size> <z size>
		memset( &b, 0, sizeof( b ) );
		trap_Argv( 2, arg, sizeof( arg ) );
		b.tex = BG_MC_TextureForKey( arg );
		trap_Argv( 3, arg, sizeof( arg ) );
		b.kind = BG_MC_KindForKey( arg );
		for ( i = 0 ; i < 3 ; i++ ) {
			trap_Argv( 4 + i, arg, sizeof( arg ) );
			b.origin[i] = atoi( arg );
			trap_Argv( 7 + i, arg, sizeof( arg ) );
			b.size[i] = atoi( arg );
		}
		BG_MC_SetBounds( &b );
		err = G_MC_CantPlaceBlock( &b );
		if ( err ) {
			G_MC_Message( ent, err );
			return;
		}
		G_MC_AddBlock( &b );
		u = G_MC_PushUndo( qfalse, MC_THING_BLOCK );
		u->block = b;
		return;
	}

	for ( i = 0 ; i < 3 ; i++ ) {
		trap_Argv( 3 + i, arg, sizeof( arg ) );
		origin[i] = atoi( arg );
	}
	if ( !G_MC_InArea( origin ) ) {
		G_MC_Message( ent, "That's outside the building area" );
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );
	if ( !Q_stricmp( arg, "i" ) ) {
		// mc_place i <classname> <x> <y> <z>
		trap_Argv( 2, arg, sizeof( arg ) );
		item = BG_MC_ItemForClassname( arg );
		if ( !item ) {
			return;
		}
		if ( mc.numItems >= MC_MAX_ITEMS ) {
			G_MC_Message( ent, va( "Item limit reached (%i)", MC_MAX_ITEMS ) );
			return;
		}
		if ( BG_MC_PointBlock( origin, mc.blocks, mc.numBlocks ) >= 0 ) {
			G_MC_Message( ent, "A block is in the way" );
			return;
		}
		G_MC_AddItem( item, origin );
		u = G_MC_PushUndo( qfalse, MC_THING_ITEM );
		u->item = item;
		VectorCopy( origin, u->origin );
	} else if ( !Q_stricmp( arg, "s" ) ) {
		// mc_place s <x> <y> <z> <facing angle>
		trap_Argv( 2, arg, sizeof( arg ) );
		if ( mc.numSpawns >= MC_MAX_SPAWNS ) {
			G_MC_Message( ent, va( "Spawn point limit reached (%i)", MC_MAX_SPAWNS ) );
			return;
		}
		VectorAdd( origin, mcSpawnMins, mins );
		VectorAdd( origin, mcSpawnMaxs, maxs );
		for ( i = 0 ; i < mc.numBlocks ; i++ ) {
			if ( BG_MC_BoxOverlapsBlock( mins, maxs, &mc.blocks[i] ) ) {
				G_MC_Message( ent, "A block is in the way" );
				return;
			}
		}
		trap_Argv( 6, arg, sizeof( arg ) );
		G_MC_AddSpawn( origin, atoi( arg ) );
		u = G_MC_PushUndo( qfalse, MC_THING_SPAWN );
		VectorCopy( origin, u->origin );
		u->yaw = atoi( arg );
	}
}

static void G_MC_Delete( gentity_t *ent ) {
	char		arg[MAX_TOKEN_CHARS];
	int			origin[3], size[3];
	vec3_t		v;
	int			i, num;
	mcUndo_t	*u;

	trap_Argv( 1, arg, sizeof( arg ) );
	if ( !Q_stricmp( arg, "b" ) ) {
		// mc_del b <x> <y> <z> <x size> <y size> <z size>
		for ( i = 0 ; i < 3 ; i++ ) {
			trap_Argv( 2 + i, arg, sizeof( arg ) );
			origin[i] = atoi( arg );
			trap_Argv( 5 + i, arg, sizeof( arg ) );
			size[i] = atoi( arg );
		}
		num = G_MC_FindBlock( origin, size );
		if ( num < 0 ) {
			return;
		}
		u = G_MC_PushUndo( qtrue, MC_THING_BLOCK );
		u->block = mc.blocks[num];
		G_MC_RemoveBlock( num );
	} else if ( !Q_stricmp( arg, "i" ) ) {
		// mc_del i <entity number>
		trap_Argv( 2, arg, sizeof( arg ) );
		num = atoi( arg );
		for ( i = 0 ; i < mc.numItems ; i++ ) {
			if ( mc.items[i].ent - g_entities == num ) {
				u = G_MC_PushUndo( qtrue, MC_THING_ITEM );
				u->item = mc.items[i].item;
				VectorCopy( mc.items[i].origin, u->origin );
				G_MC_RemoveItem( i );
				return;
			}
		}
	} else if ( !Q_stricmp( arg, "s" ) ) {
		// mc_del s <x> <y> <z>
		for ( i = 0 ; i < 3 ; i++ ) {
			trap_Argv( 2 + i, arg, sizeof( arg ) );
			v[i] = atoi( arg );
		}
		num = G_MC_FindSpawn( v );
		if ( num < 0 ) {
			return;
		}
		u = G_MC_PushUndo( qtrue, MC_THING_SPAWN );
		VectorCopy( mc.spawns[num].origin, u->origin );
		u->yaw = mc.spawns[num].yaw;
		G_MC_RemoveSpawn( num );
	}
}

// switch between building (creative) and test playing with weapons
static void G_MC_Mode( gentity_t *ent ) {
	gclient_t	*client;

	client = ent->client;
	if ( client->sess.sessionTeam == TEAM_SPECTATOR ) {
		return;
	}
	if ( client->ps.stats[STAT_MC] & MC_CREATIVE ) {
		client->pers.mcTest = qtrue;
		ClientSpawn( ent );
		G_MC_Message( ent, "Test play: P to go back to building" );
	} else {
		client->pers.mcTest = qfalse;
		if ( ent->health <= 0 ) {
			ClientSpawn( ent );
		} else {
			G_MC_MakeCreative( ent );
		}
		G_MC_Message( ent, "Building" );
	}
}

qboolean G_MC_Command( gentity_t *ent, const char *cmd ) {
	if ( Q_stricmpn( cmd, "mc_", 3 ) ) {
		return qfalse;
	}
	if ( !G_MC_Editing() ) {
		G_MC_Message( ent, "Only while building a Map Creator map" );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "mc_mode" ) ) {
		G_MC_Mode( ent );
		return qtrue;
	}
	if ( !G_MC_IsCreative( ent ) ) {
		G_MC_Message( ent, "Press P to go back to building first" );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "mc_place" ) ) {
		G_MC_Place( ent );
	} else if ( !Q_stricmp( cmd, "mc_del" ) ) {
		G_MC_Delete( ent );
	} else if ( !Q_stricmp( cmd, "mc_undo" ) ) {
		G_MC_Undo( ent );
	} else if ( !Q_stricmp( cmd, "mc_fly" ) ) {
		ent->client->ps.stats[STAT_MC] ^= MC_FLYING;
	} else {
		return qfalse;
	}
	return qtrue;
}
