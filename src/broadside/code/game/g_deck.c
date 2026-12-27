/*
broadside: what lies around on the decks. Barrels and crates that break (maps/broadside.py puts them
there), powder that burns along, and the treasure map.

There are two treasure maps for each island, with the same X. When somebody has seen land they turn up on the
ship that goes there. Whoever has one in their hands sees an X on the island. Close to that X, with the map in their hands,
the quad damage comes up. What you see of all
this: cgame/cg_deck.c
*/
#include "g_local.h"

#define MAX_POWDER		120
#define POWDER_STAYS	300000
#define BREAK_BACK		40000
#define MAPS			2
#define MAP_AFTER		2500		// ms after "land ho"
#define MAP_LOST		5000		// one fell into the sea: another one
#define MAP_LIES		180000		// so long it stays where somebody died with it

static gentity_t	*powder[MAX_POWDER];
static gentity_t	*spots[32], *cross[MAPS];
static int			numSpots, target = -1, nextMap;
static qboolean		mapUsed, barrelBlast;		// used: there's one for each island

// ------------------------------------------------------------ barrels and crates

static void Break_Back( gentity_t *ent ) {
	int			list[8], i, num;
	vec3_t		mins, maxs;

	VectorAdd( ent->r.currentOrigin, ent->r.mins, mins );
	VectorAdd( ent->r.currentOrigin, ent->r.maxs, maxs );
	num = trap_EntitiesInBox( mins, maxs, list, 8 );
	for ( i = 0 ; i < num ; i++ ) {
		if ( g_entities[list[i]].client || g_entities[list[i]].s.eType == ET_MISSILE ) {
			ent->nextthink = level.time + 1000;		// somebody stands there
			return;
		}
	}
	ent->s.frame = 0;
	ent->r.svFlags &= ~SVF_NOCLIENT;
	ent->r.contents = CONTENTS_SOLID;
	ent->takedamage = qtrue;
	ent->health = ent->s.generic1 == BREAK_CRATE ? 35 : 25;
	ent->nextthink = 0;
	trap_LinkEntity( ent );
}

// what was in there, one time out of three
static void Loot( gentity_t *ent ) {
	static const char	*what[] = { "item_health", "item_health", "item_health_large", "item_armor_shard", "item_armor_shard", "ammo_bullets",
		"ammo_blunderbuss", "ammo_blunderbuss", "ammo_rockets", "ammo_kegs", "ammo_harpoon" };
	vec3_t		at, v;
	gitem_t		*item;
	int			i;

	if ( rand() % 3 ) {
		return;
	}
	i = rand() % ARRAY_LEN( what );
	for ( item = bg_itemlist + 1 ; item->classname && Q_stricmp( item->classname, what[i] ) ; item++ ) {
	}
	if ( !item->classname ) {
		return;
	}
	VectorCopy( ent->r.currentOrigin, at );
	at[2] += 20;
	VectorSet( v, crandom() * 60, crandom() * 60, 190 );
	LaunchItem( item, at, v );
}

static void Break_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	gentity_t	*te;
	vec3_t		at;

	ent->takedamage = qfalse;
	ent->r.contents = 0;
	ent->s.frame = 1;
	ent->r.svFlags |= SVF_NOCLIENT;
	ent->think = Break_Back;
	ent->nextthink = level.time + BREAK_BACK + rand() % 8000;
	trap_LinkEntity( ent );
	te = G_TempEntity( ent->r.currentOrigin, EV_BREAK );
	te->s.generic1 = ent->s.generic1;
	if ( ent->s.generic1 == BREAK_RED ) {
		VectorCopy( ent->r.currentOrigin, at );
		at[2] += 18;
		barrelBlast = qtrue;
		G_RadiusDamage( at, attacker && attacker->client ? attacker : ent, 120, 185, ent, MOD_KEG );
		barrelBlast = qfalse;
	} else {
		Loot( ent );
	}
}

/*QUAKED misc_breakable (0 .5 .8) (-16 -16 0) (16 16 40)
"kind"	barrel, crate, or red (powder in it)
*/
void SP_misc_breakable( gentity_t *ent ) {
	char	*kind;
	int		ship;

	G_SpawnString( "kind", "barrel", &kind );
	G_SpawnInt( "ship", "0", &ship );
	ent->s.eType = ET_BREAKABLE;
	ent->s.generic1 = !Q_stricmp( kind, "crate" ) ? BREAK_CRATE : !Q_stricmp( kind, "red" ) ? BREAK_RED : BREAK_BARREL;
	ent->ship = ship + 1;
	VectorCopy( ent->s.origin, ent->shipOffset );
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	if ( ent->s.generic1 == BREAK_CRATE ) {
		VectorSet( ent->r.mins, -20, -20, 0 );
		VectorSet( ent->r.maxs, 20, 20, 40 );
	} else {
		VectorSet( ent->r.mins, -15, -15, 0 );
		VectorSet( ent->r.maxs, 15, 15, 42 );
	}
	ent->die = Break_Die;
	ent->s.apos.trBase[YAW] = ent->s.angles[YAW];
	G_SetOrigin( ent, ent->s.origin );
	ent->r.contents = CONTENTS_SOLID;
	ent->clipmask = 0;
	ent->takedamage = qtrue;
	ent->health = 25;
	trap_LinkEntity( ent );
}

// its ship is gone, or there again
void G_DeckHide( gentity_t *ent, qboolean hide ) {
	if ( hide ) {
		ent->s.frame = 1;
		ent->r.svFlags |= SVF_NOCLIENT;
		ent->r.contents = 0;
		ent->takedamage = qfalse;
		ent->nextthink = 0;
		trap_LinkEntity( ent );
	} else {
		Break_Back( ent );
		if ( ent->s.frame ) {
			ent->think = Break_Back;
		}
	}
}

// ------------------------------------------------------------ powder

static void Powder_Burn( gentity_t *p ) {
	int			i;
	gentity_t	*e;
	vec3_t		d;

	if ( level.time - p->s.time2 > POWDER_BURNS ) {
		G_FreeEntity( p );
		return;
	}
	p->nextthink = level.time + 50;
	if ( level.time - p->s.time2 >= 80 ) {
		for ( i = 0 ; i < MAX_POWDER ; i++ ) {
			e = powder[i];
			if ( e && e->inuse && e->s.eType == ET_POWDER && !e->s.time2 && Distance( e->r.currentOrigin, p->r.currentOrigin ) < 85 ) {
				e->s.time2 = level.time;
				e->parent = p->parent;
				e->think = Powder_Burn;
				e->nextthink = level.time + 50;
			}
		}
	}
	for ( i = 0, e = g_entities ; i < level.num_entities ; i++, e++ ) {
		if ( !e->inuse || !e->takedamage || !( e->client || e->s.eType == ET_BOARDER || ( e->s.eType == ET_MISSILE && e->s.weapon == WP_KEG && e->s.time2 ) || ( e->s.eType == ET_BREAKABLE && e->s.generic1 == BREAK_RED ) ) ) {
			continue;
		}
		VectorSubtract( e->r.currentOrigin, p->r.currentOrigin, d );
		if ( d[0] * d[0] + d[1] * d[1] > 48 * 48 || d[2] < -50 || d[2] > 60 ) {
			continue;
		}
		if ( e->s.eType == ET_BOARDER ) {
			if ( level.time - e->pain_debounce_time > 300 ) {
				G_Damage( e, p, p->parent, NULL, NULL, 36, 0, MOD_POWDER );
			}
		} else if ( !e->client ) {
			if ( e->s.eType == ET_BREAKABLE ) {
				G_Damage( e, p, p->parent, NULL, NULL, 100, 0, MOD_POWDER );
			} else {
				G_KegLight( e, p->parent, 250 );
			}
		} else if ( e->health > 0 && level.time - e->client->powderTime > 300 ) {
			e->client->powderTime = level.time;
			G_Damage( e, p, p->parent, NULL, NULL, 36, 0, MOD_POWDER );
		}
	}
}

static void Powder_Light( gentity_t *p, gentity_t *by ) {
	if ( p->s.time2 ) {
		return;
	}
	if ( by && by->client ) {
		p->parent = by;
	}
	p->s.time2 = level.time;
	p->think = Powder_Burn;
	p->nextthink = level.time + 50;
}

// from a to b
void G_DeckPowder( gentity_t *by, const vec3_t a, const vec3_t b ) {
	int			i, old = 0;
	gentity_t	*p;

	if ( BG_ShipAt( b, 0 ) < 0 && !BG_OnIsle( b ) ) {
		return;
	}
	for ( i = 0 ; i < MAX_POWDER ; i++ ) {
		if ( !powder[i] || !powder[i]->inuse || powder[i]->s.eType != ET_POWDER ) {
			old = i;
			break;
		}
		if ( powder[i]->s.time < powder[old]->s.time ) {
			old = i;
		}
	}
	if ( i == MAX_POWDER ) {
		G_FreeEntity( powder[old] );
	}
	p = powder[old] = G_ShipSpawnOn( b, -1, "powder", ET_POWDER );
	VectorSubtract( a, b, p->s.origin2 );		// (relative: it goes along)
	p->s.time = level.time;
	p->parent = by;
	p->think = G_FreeEntity;
	p->nextthink = level.time + POWDER_STAYS;
	trap_LinkEntity( p );
}

// a keg blew up. (Nothing else lights it)
void G_DeckBlast( const vec3_t at, float radius, gentity_t *attacker ) {
	int			i;
	gentity_t	*e;

	if ( barrelBlast ) {
		return;
	}
	for ( i = 0 ; i < MAX_POWDER ; i++ ) {
		e = powder[i];
		if ( e && e->inuse && e->s.eType == ET_POWDER && Distance( e->r.currentOrigin, at ) < ( radius > 130 ? 130 : radius ) ) {
			Powder_Light( e, attacker );
		}
	}
}

// ------------------------------------------------------------ the treasure map

/*QUAKED info_treasure (.3 .3 1) (-8 -8 0) (8 8 8)
where the map can lie, and on the island where the X can be
*/
void SP_info_treasure( gentity_t *ent ) {
	int		ship;

	G_SpawnInt( "ship", "0", &ship );
	if ( numSpots >= ARRAY_LEN( spots ) ) {
		G_FreeEntity( ent );
		return;
	}
	ent->ship = ship + 1;
	VectorCopy( ent->s.origin, ent->shipOffset );
	spots[numSpots++] = ent;
}

static qboolean SpotGood( int i ) {
	int		ship = spots[i]->ship - 1;

	if ( ship == 2 ) {
		return bg_ships[2].state != SHIP_LOST;
	}
	return bg_ships[ship].state == SHIP_AFLOAT && spots[i]->shipOffset[2] + bg_ships[ship].org[2] > bg_ships[ship].flood + 4;
}

static int PickSpot( qboolean ashore ) {
	int		i, k;

	for ( i = 0, k = rand() ; i < numSpots * 3 ; i++, k = rand() ) {
		k %= numSpots;
		if ( ( spots[k]->ship == 3 ) == ashore && SpotGood( k ) ) {
			return k;
		}
	}
	return -1;
}

static void SpotAt( int i, vec3_t out ) {
	VectorAdd( spots[i]->shipOffset, bg_ships[spots[i]->ship - 1].org, out );
}

// (for the bots) where is it?
qboolean G_TreasureSpot( vec3_t out ) {
	if ( target < 0 ) {
		return qfalse;
	}
	SpotAt( target, out );
	return qtrue;
}

// they die, and had it in their pocket
void G_TreasureDrop( gentity_t *ent ) {
	if ( ent->client->ps.stats[STAT_WEAPONS] & ( 1 << WP_MAP ) ) {
		Drop_Item( ent, BG_FindItemForWeapon( WP_MAP ), 90 )->nextthink = level.time + MAP_LIES;
	}
}

// one more of them, not where another one lies
static qboolean PlaceMap( void ) {
	int			i, k, n;
	vec3_t		at;
	gentity_t	*map, *e;

	for ( n = 0 ; n < 20 ; n++ ) {
		i = PickSpot( qfalse );
		if ( i < 0 ) {
			return qfalse;
		}
		SpotAt( i, at );
		at[2] += 24;
		for ( k = 0, e = g_entities ; k < level.num_entities ; k++, e++ ) {
			if ( e->inuse && e->s.eType == ET_ITEM && e->item && e->item->giType == IT_WEAPON && e->item->giTag == WP_MAP && Distance( e->r.currentOrigin, at ) < 200 ) {
				break;
			}
		}
		if ( k == level.num_entities ) {
			break;
		}
	}
	map = LaunchItem( BG_FindItemForWeapon( WP_MAP ), at, vec3_origin );
	map->nextthink = 0;			// it stays until somebody finds it
	G_LogPrintf( "TreasureMap: at %i, X at %i\n", i, target );
	return qtrue;
}

static void NewMaps( void ) {
	int		i;

	target = PickSpot( qtrue );
	if ( target < 0 || !PlaceMap() ) {
		target = -1;
		nextMap = level.time + 3000;
		return;
	}
	for ( i = 1 ; i < MAPS ; i++ ) {
		PlaceMap();
	}
	nextMap = 0;
	trap_SendServerCommand( -1, "cp \"^3Two treasure maps are somewhere on the ship!\n^7Both show the same X on the island\n\"" );
}

static void MapGone( gclient_t *cl ) {
	int		i;

	cl->ps.stats[STAT_WEAPONS] &= ~( 1 << WP_MAP );
	cl->ps.ammo[WP_MAP] = 0;
	if ( cl->ps.weapon != WP_MAP ) {
		return;
	}
	cl->ps.weapon = WP_GAUNTLET;
	for ( i = WP_MACHINEGUN ; i < WP_NUM_WEAPONS ; i++ ) {
		if ( ( cl->ps.stats[STAT_WEAPONS] & ( 1 << i ) ) && cl->ps.ammo[i] ) {
			cl->ps.weapon = i;
		}
	}
	cl->ps.weaponstate = WEAPON_RAISING;
	cl->ps.weaponTime = 250;
}

static void DigUp( gentity_t *who ) {
	vec3_t		at, v;
	gentity_t	*te;
	gclient_t	*cl = who->client;

	SpotAt( target, at );
	te = G_TempEntity( at, EV_TREASURE );
	te->r.svFlags |= SVF_BROADCAST;
	at[2] += 20;
	VectorSet( v, 60, 0, 330 );
	LaunchItem( BG_FindItemForPowerup( PW_QUAD ), at, v );
	// ... and a mega health, that jumps out on the other side
	v[0] = -60;
	LaunchItem( BG_FindItem( "Mega Health" ), at, v );
	MapGone( cl );
	target = -1;
	mapUsed = qtrue;
	G_ShipSay( va( "%s" S_COLOR_WHITE " found the treasure!", cl->pers.netname ) );
	G_LogPrintf( "Treasure: %i\n", who->s.number );
}

static void RunTreasure( void ) {
	int			i, holders = 0, lie = 0;
	gentity_t	*e, *holder[MAPS];
	vec3_t		at, d;

	if ( !numSpots || level.intermissiontime ) {
		return;
	}
	i = G_IslePhase();
	if ( i != ISLE_NEAR && i != ISLE_HERE ) {
		if ( target >= 0 ) {
			G_ShipSay( "The treasure stays on the island" );
		}
		target = -1;
		mapUsed = qfalse;
		nextMap = level.time + MAP_AFTER;
	}
	for ( i = 0, e = g_entities ; i < level.num_entities ; i++, e++ ) {
		if ( !e->inuse ) {
			continue;
		}
		if ( e->client && e->client->pers.connected == CON_CONNECTED ) {
			if ( e->client->ps.stats[STAT_WEAPONS] & ( 1 << WP_MAP ) ) {
				if ( target < 0 || holders == MAPS ) {
					MapGone( e->client );
				} else if ( e->health > 0 ) {
					holder[holders++] = e;
				}
			}
		} else if ( e->s.eType == ET_ITEM && e->item && e->item->giType == IT_WEAPON && e->item->giTag == WP_MAP ) {
			if ( target < 0 || e->r.currentOrigin[2] < SHIP_KEEL ) {
				G_FreeEntity( e );		// in the sea
				continue;
			}
			lie++;
		}
	}
	for ( i = target < 0 ? 0 : holders ; i < MAPS ; i++ ) {
		if ( cross[i] ) {
			G_FreeEntity( cross[i] );
			cross[i] = NULL;
		}
	}
	if ( target < 0 ) {
		if ( !mapUsed && level.time >= nextMap && level.numPlayingClients > 0 ) {
			NewMaps();
		}
		return;
	}
	if ( holders + lie >= MAPS ) {
		nextMap = 0;
	} else if ( !nextMap ) {
		nextMap = level.time + MAP_LOST;
	} else if ( level.time >= nextMap ) {
		PlaceMap();
		nextMap = 0;
	}
	SpotAt( target, at );
	for ( i = 0 ; i < holders ; i++ ) {
		// (each of them has their own X, that nobody else sees)
		if ( !cross[i] ) {
			cross[i] = G_Spawn();
			cross[i]->classname = "treasure_x";
			cross[i]->s.eType = ET_TREASURE;
		}
		cross[i]->r.svFlags = SVF_USE_CURRENT_ORIGIN | SVF_BROADCAST | SVF_SINGLECLIENT;
		cross[i]->r.singleClient = holder[i]->s.number;
		G_SetOrigin( cross[i], at );
		trap_LinkEntity( cross[i] );
	}
	for ( i = 0 ; i < holders ; i++ ) {
		if ( holder[i]->client->ps.weapon == WP_MAP && holder[i]->client->ps.pm_type == PM_NORMAL ) {
			VectorSubtract( holder[i]->client->ps.origin, at, d );
			if ( d[0] * d[0] + d[1] * d[1] < MAP_REACH * MAP_REACH && d[2] > -20 && d[2] < 70 ) {
				DigUp( holder[i] );
				return;		// (first come, first served)
			}
		}
	}
}

// ------------------------------------------------------------

void G_DeckClear( void ) {
	memset( powder, 0, sizeof( powder ) );
	memset( cross, 0, sizeof( cross ) );
	numSpots = 0;
	target = -1;
	mapUsed = barrelBlast = qfalse;
}

void G_DeckFrame( void ) {
	RunTreasure();
}

void G_DeckPrecache( void ) {
	static const char	*names[] = { "item_health", "item_health_large", "item_armor_shard", "item_quad", "item_health_mega", "weapon_map", "ammo_bullets", "ammo_blunderbuss",
		"ammo_rockets", "ammo_kegs", "ammo_harpoon", "ammo_slugs", "weapon_blunderbuss", "weapon_harpoon", "weapon_kegs", "weapon_railgun", "weapon_rocketlauncher" };
	int			i;
	gitem_t		*item;

	for ( i = 0 ; i < ARRAY_LEN( names ) ; i++ ) {
		for ( item = bg_itemlist + 1 ; item->classname && Q_stricmp( item->classname, names[i] ) ; item++ ) {
		}
		if ( item->classname ) {
			RegisterItem( item );
		}
	}
}

// for tests: shipmap = a map comes now, shipgive player gun, shipspace player = they press jump
qboolean G_DeckCommand( const char *cmd ) {
	char	s[32];
	int		i, w;

	if ( !Q_stricmp( cmd, "shipmap" ) ) {
		nextMap = level.time;
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipspace" ) ) {
		trap_Argv( 1, s, sizeof( s ) );
		level.clients[atoi( s ) & ( MAX_CLIENTS - 1 )].spaceTime = level.time;
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipgive" ) ) {
		trap_Argv( 1, s, sizeof( s ) );
		i = atoi( s ) & ( MAX_CLIENTS - 1 );
		trap_Argv( 2, s, sizeof( s ) );
		w = atoi( s ) & 15;
		if ( w == WP_MAP && target < 0 ) {
			target = PickSpot( -1 );
		}
		level.clients[i].ps.stats[STAT_WEAPONS] |= 1 << w;
		if ( g_entities[i].r.svFlags & SVF_BOT ) {
			level.clients[i].ps.weapon = w;
		}
		level.clients[i].ps.ammo[w] = w == WP_MAP || w == WP_GAUNTLET ? -1 : 50;
		if ( target >= 0 ) {
			vec3_t	at;

			SpotAt( target, at );
			G_Printf( "X %i %i %i\n", (int)at[0], (int)at[1], (int)at[2] );
		}
		return qtrue;
	}
	return qfalse;
}
