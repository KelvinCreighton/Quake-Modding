/*
broadside: what lies around on the decks. Barrels and crates that break (maps/broadside.py puts them
there), powder that burns along, and the treasure map.

There are two treasure maps for each island, and each has its own X. When somebody has seen land they turn up on
the ship that goes there. Whoever has one in their hands sees its X on the island. Close to that X, with the map in
their hands, one of the two big guns of that place comes up. What you see of all
this: cgame/cg_deck.c
*/
#include "g_local.h"

#define MAX_POWDER		120
#define POWDER_STAYS	300000
#define BREAK_BACK		40000
#define MAPS			2
#define CROSS_APART		900			// so far from one X to the other
#define MAP_AFTER		2500		// ms after "land ho"
#define MAP_LOST		5000		// one fell into the sea: another one
#define MAP_LIES		300000		// so long it stays where somebody died with it

static gentity_t	*powder[MAX_POWDER];
static gentity_t	*spots[96], *cross[MAPS];
static int			numSpots, target[MAPS] = { -1, -1 }, nextMap[MAPS];	// target = the spot of its X, -1 = there's no such map now
static int			mapOf[MAX_CLIENTS];		// which one they have
static qboolean		mapUsed[MAPS], barrelBlast;	// used: there's one for each island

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
	ent->s.time2 = 0;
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
		"ammo_blunderbuss", "ammo_blunderbuss", "ammo_rockets", "ammo_kegs", "ammo_bullets" };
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

// a stone icicle has come down
static void Spike_Lands( gentity_t *ent ) {
	gentity_t	*te;
	vec3_t		at;

	VectorCopy( ent->r.currentOrigin, at );
	at[2] -= ent->s.origin2[2] - 30;
	te = G_TempEntity( at, EV_BREAK );
	te->s.generic1 = BREAK_SPIKE;
	G_RadiusDamage( at, ent->parent && ent->parent->client ? ent->parent : ent, 220, 170, ent, MOD_ICICLE );
	ent->s.frame = 1;
	ent->r.svFlags |= SVF_NOCLIENT;
	ent->think = Break_Back;
	ent->nextthink = level.time + BREAK_BACK + rand() % 8000;
	trap_LinkEntity( ent );
}

static void Break_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	gentity_t	*te;
	vec3_t		at;

	ent->takedamage = qfalse;
	ent->r.contents = 0;
	if ( ent->s.generic1 == BREAK_SPIKE ) {
		ent->parent = attacker;
		ent->s.time2 = level.time;
		ent->think = Spike_Lands;
		ent->nextthink = level.time + SPIKE_HANGS + (int)( 1000 * sqrt( 2 * ent->s.origin2[2] / SPIKE_GRAVITY ) );
		te = G_TempEntity( ent->r.currentOrigin, EV_CRYSTAL );
		te->s.generic1 = 2;
		trap_LinkEntity( ent );
		return;
	}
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
"kind"	barrel, crate, red (powder in it), or spike (hangs from the roof of the cave, "drop" units over the ground)
*/
void SP_misc_breakable( gentity_t *ent ) {
	char	*kind;
	int		ship;

	G_SpawnString( "kind", "barrel", &kind );
	G_SpawnInt( "ship", "0", &ship );
	ent->s.eType = ET_BREAKABLE;
	ent->s.generic1 = !Q_stricmp( kind, "crate" ) ? BREAK_CRATE : !Q_stricmp( kind, "red" ) ? BREAK_RED : !Q_stricmp( kind, "spike" ) ? BREAK_SPIKE : BREAK_BARREL;
	ent->ship = ship + 1;
	VectorCopy( ent->s.origin, ent->shipOffset );
	G_SpawnInt( "land", "0", &ent->land );
	ent->shipOffset[1] -= ent->land * LAND_APART;
	ent->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	if ( ent->s.generic1 == BREAK_SPIKE ) {
		VectorSet( ent->r.mins, -28, -28, -150 );
		VectorSet( ent->r.maxs, 28, 28, 0 );
		G_SpawnFloat( "drop", "800", &ent->s.origin2[2] );
	} else if ( ent->s.generic1 == BREAK_CRATE ) {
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

// the kraken whip took it
void G_DeckTake( gentity_t *ent ) {
	ent->takedamage = qfalse;
	ent->r.contents = 0;
	ent->s.frame = 1;
	ent->r.svFlags |= SVF_NOCLIENT;
	ent->think = Break_Back;
	ent->nextthink = level.time + BREAK_BACK + rand() % 8000;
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
		if ( !e->inuse || !e->takedamage || !( e->client || e->s.eType == ET_BOARDER || e->s.eType == ET_MIRROR || ( e->s.eType == ET_MISSILE && e->s.weapon == WP_KEG && e->s.time2 ) || ( e->s.eType == ET_BREAKABLE && e->s.generic1 == BREAK_RED ) ) ) {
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
	G_SpawnInt( "land", "0", &ent->land );
	ent->shipOffset[1] -= ent->land * LAND_APART;
	spots[numSpots++] = ent;
}

static qboolean SpotGood( int i ) {
	int		ship = spots[i]->ship - 1;

	if ( ship == 2 ) {
		return bg_ships[2].state != SHIP_LOST && spots[i]->land == bg_land;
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

// (for the bots) where is theirs?
qboolean G_TreasureSpot( gentity_t *ent, vec3_t out ) {
	int		k = mapOf[ent->s.number];

	if ( target[k] < 0 ) {
		return qfalse;
	}
	SpotAt( target[k], out );
	return qtrue;
}

// they picked one up
void G_MapTaken( gentity_t *ent, gentity_t *item ) {
	mapOf[ent->s.number] = item->mapNum % MAPS;
}

// a hook took it
void G_MapStolen( gentity_t *ent, gentity_t *from ) {
	mapOf[ent->s.number] = mapOf[from->s.number];
}

// they die with it in their pocket, or take a big gun
void G_TreasureDrop( gentity_t *ent ) {
	gentity_t	*map;

	if ( ent->client->ps.stats[STAT_WEAPONS] & ( 1 << WP_MAP ) ) {
		map = Drop_Item( ent, BG_FindItemForWeapon( WP_MAP ), 90 );
		VectorSet( map->s.pos.trDelta, 0, 0, 120 );		// (right here: thrown aside it went over the rail)
		map->nextthink = level.time + MAP_LIES;
		map->mapNum = mapOf[ent->s.number];
	}
}

/*
Where whoever has map k stood last. When it's lost with them (in the sea, under the hut) it lies there, or as close to it as
there's room. Not in a new version that just began: then they aren't back yet, and still have it
*/
static vec3_t	stood[MAPS];
static int		backNext[MAPS];
static int		stoodOn[MAPS];		// 0 = we don't know, 1 = the world, 2 - 4 = that ship or the land (and stood[] goes with it)

static void MapStands( int k, const gentity_t *e ) {
	int		g = e->client->ps.groundEntityNum, s;

	if ( g == ENTITYNUM_NONE || e->waterlevel > 1 || e->client->ps.pm_type != PM_NORMAL ) {
		return;
	}
	s = g_entities[g].ship;
	VectorCopy( e->client->ps.origin, stood[k] );
	if ( s > 0 ) {
		VectorSubtract( stood[k], bg_ships[s - 1].org, stood[k] );
	}
	stoodOn[k] = 1 + s;
}

static qboolean MapBack( int k ) {
	vec3_t		mins = { -ITEM_RADIUS, -ITEM_RADIUS, -ITEM_RADIUS }, maxs = { ITEM_RADIUS, ITEM_RADIUS, ITEM_RADIUS }, mid, at, down;
	int			i, s = stoodOn[k] - 2;
	float		r;
	trace_t		tr;
	gentity_t	*map;

	if ( !stoodOn[k] ) {
		return qfalse;
	}
	VectorCopy( stood[k], mid );
	if ( s >= 0 ) {
		if ( bg_ships[s].state != ( s == 2 ? bg_ships[2].state : SHIP_AFLOAT ) ) {
			return qfalse;			// it's going down
		}
		VectorAdd( mid, bg_ships[s].org, mid );
	}
	for ( i = 0 ; i < 33 ; i++ ) {
		r = i ? 70 * ( 1 + ( i - 1 ) / 8 ) : 0;
		VectorSet( at, mid[0] + r * cos( i * M_PI / 4 ), mid[1] + r * sin( i * M_PI / 4 ), mid[2] + 6 );
		VectorCopy( at, down );
		down[2] -= 110;
		trap_Trace( &tr, at, mins, maxs, down, ENTITYNUM_NONE, MASK_PLAYERSOLID & ~CONTENTS_BODY );
		if ( tr.startsolid || tr.fraction == 1 || ( G_ShipsPointContents( tr.endpos, -1 ) & CONTENTS_WATER ) ) {
			continue;
		}
		map = LaunchItem( BG_FindItemForWeapon( WP_MAP ), at, vec3_origin );
		map->nextthink = level.time + MAP_LIES;
		map->mapNum = k;
		return qtrue;
	}
	return qfalse;
}

// map k turns up, not where the other one lies
static qboolean PlaceMap( int k ) {
	int			i = -1, m, n;
	vec3_t		at;
	gentity_t	*map, *e;

	for ( n = 0 ; n < 20 ; n++ ) {
		// anywhere on the open decks of the ship that's there
		if ( !G_ShipTopPlace( bg_ships[0].state != SHIP_AFLOAT, at ) ) {
			i = PickSpot( qfalse );
			if ( i < 0 ) {
				return qfalse;
			}
			SpotAt( i, at );
		}
		at[2] += 24;
		for ( m = 0, e = g_entities ; m < level.num_entities ; m++, e++ ) {
			if ( e->inuse && e->s.eType == ET_ITEM && e->item && e->item->giType == IT_WEAPON && e->item->giTag == WP_MAP && Distance( e->r.currentOrigin, at ) < 200 ) {
				break;
			}
		}
		if ( m == level.num_entities ) {
			break;
		}
	}
	map = LaunchItem( BG_FindItemForWeapon( WP_MAP ), at, vec3_origin );
	map->nextthink = 0;			// it stays until somebody finds it
	map->mapNum = k;
	G_LogPrintf( "TreasureMap: %i at %i %i %i, X at %i\n", k, (int)at[0], (int)at[1], (int)at[2], target[k] );
	return qtrue;
}

// a place for the X of map k, far from the other one
static int PickCross( int k ) {
	int		n, i, m;

	for ( n = 0 ; n < 40 ; n++ ) {
		i = PickSpot( qtrue );
		if ( i < 0 ) {
			break;
		}
		for ( m = 0 ; m < MAPS ; m++ ) {
			if ( m != k && target[m] >= 0 && Distance( spots[i]->shipOffset, spots[target[m]]->shipOffset ) < CROSS_APART ) {
				break;
			}
		}
		if ( m == MAPS ) {
			return i;
		}
	}
	return -1;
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

// what lies under the X of map k: each has one of the two big guns of this place
static const int	buried[LANDS][MAPS] = { { WP_BFG, WP_TRIDENT }, { WP_CONCH, WP_GEODE }, { WP_PLANK, WP_WHIP }, { WP_DOLL, WP_MIRROR } };

/*
There's only one of each. While the ship is there they lie where they are until somebody takes them, and one that
fell into the sea comes up again on land. After that they're gone in half a minute, like everything else
*/
static void KeepGun( gentity_t *e ) {
	vec3_t		at, v;
	int			i;

	if ( G_IslePhase() != ISLE_HERE ) {
		return;
	}
	e->nextthink = level.time + 30000;
	if ( e->r.currentOrigin[2] < SHIP_KEEL || ( e->s.pos.trType == TR_STATIONARY && ( G_ShipsPointContents( e->r.currentOrigin, -1 ) & CONTENTS_WATER ) ) ) {
		i = PickCross( 0 );
		if ( i >= 0 ) {
			SpotAt( i, at );
			at[2] += 20;
			VectorSet( v, 0, 0, 200 );
			LaunchItem( e->item, at, v )->count = e->count;
			G_FreeEntity( e );
		}
	}
}

static void DigUp( gentity_t *who ) {
	vec3_t		at, v;
	gentity_t	*te;
	int			k = mapOf[who->s.number];

	stoodOn[k] = 0;
	SpotAt( target[k], at );
	te = G_TempEntity( at, EV_TREASURE );
	te->r.svFlags |= SVF_BROADCAST;
	at[2] += 20;
	VectorSet( v, 60, 0, 330 );
	LaunchItem( BG_FindItemForWeapon( buried[bg_land][k] ), at, v );
	// ... and a mega health, that jumps out on the other side
	v[0] = -60;
	LaunchItem( BG_FindItem( "Mega Health" ), at, v );
	MapGone( who->client );
	target[k] = -1;
	mapUsed[k] = qtrue;
	G_ShipSay( va( "%s" S_COLOR_WHITE " found a treasure!", who->client->pers.netname ) );
	G_LogPrintf( "Treasure: %i\n", who->s.number );
}

static void RunTreasure( void ) {
	int			i, k;
	gentity_t	*e, *holder[MAPS];
	qboolean	lies[MAPS];
	vec3_t		at, d;

	if ( !numSpots || level.intermissiontime ) {
		return;
	}
	i = G_IslePhase();
	for ( k = 0 ; k < MAPS ; k++ ) {
		holder[k] = NULL;
		lies[k] = qfalse;
		if ( i != ISLE_NEAR && i != ISLE_HERE ) {
			target[k] = -1;
			mapUsed[k] = qfalse;
			stoodOn[k] = 0;
			nextMap[k] = level.time + MAP_AFTER;
		}
	}
	for ( i = 0, e = g_entities ; i < level.num_entities ; i++, e++ ) {
		if ( !e->inuse ) {
			continue;
		}
		if ( e->client && e->client->pers.connected == CON_CONNECTED ) {
			if ( e->client->ps.stats[STAT_WEAPONS] & ( 1 << WP_MAP ) ) {
				k = mapOf[i];
				if ( target[k] < 0 || holder[k] ) {
					MapGone( e->client );
				} else if ( e->health > 0 ) {
					holder[k] = e;
					MapStands( k, e );
				}
			}
		} else if ( e->s.eType == ET_ITEM && e->item && e->item->giType == IT_WEAPON && e->item->giTag == WP_MAP ) {
			k = e->mapNum % MAPS;
			if ( target[k] < 0 || e->r.currentOrigin[2] < SHIP_KEEL || ( stoodOn[k] && e->r.currentOrigin[2] < -40 && ( G_ShipsPointContents( e->r.currentOrigin, -1 ) & CONTENTS_WATER ) ) ) {
				G_FreeEntity( e );		// in the sea
				continue;
			}
			lies[k] = qtrue;
		} else if ( e->s.eType == ET_ITEM && e->item && e->item->giType == IT_WEAPON && G_BigGun( e->item->giTag ) && ( e->flags & FL_DROPPED_ITEM ) ) {
			KeepGun( e );
		}
	}
	for ( k = 0 ; k < MAPS ; k++ ) {
		if ( cross[k] && !holder[k] ) {
			G_FreeEntity( cross[k] );
			cross[k] = NULL;
		}
		if ( target[k] < 0 ) {
			if ( !mapUsed[k] && level.time >= nextMap[k] && level.numPlayingClients > 0 ) {
				target[k] = PickCross( k );
				if ( target[k] < 0 || !PlaceMap( k ) ) {
					target[k] = -1;
					nextMap[k] = level.time + 3000;
				} else {
					nextMap[k] = 0;
				}
			}
			continue;
		}
		if ( !holder[k] ) {
			if ( lies[k] ) {
				nextMap[k] = 0;
			} else if ( !nextMap[k] ) {
				nextMap[k] = level.time + MAP_LOST;
				backNext[k] = level.time + 250;
			} else if ( level.time < nextMap[k] && stoodOn[k] ) {
				// (the hut may stand there just now: again and again)
				if ( level.time >= backNext[k] ) {
					backNext[k] = level.time + 250;
					MapBack( k );
				}
			} else if ( level.time >= nextMap[k] ) {
				PlaceMap( k );
				nextMap[k] = 0;
			}
			continue;
		}
		nextMap[k] = 0;
		// (each of them has their own X, that nobody else sees)
		SpotAt( target[k], at );
		if ( !cross[k] ) {
			cross[k] = G_Spawn();
			cross[k]->classname = "treasure_x";
			cross[k]->s.eType = ET_TREASURE;
		}
		cross[k]->r.svFlags = SVF_USE_CURRENT_ORIGIN | SVF_BROADCAST | SVF_SINGLECLIENT;
		cross[k]->r.singleClient = holder[k]->s.number;
		G_SetOrigin( cross[k], at );
		trap_LinkEntity( cross[k] );
		if ( holder[k]->client->ps.weapon == WP_MAP && holder[k]->client->ps.pm_type == PM_NORMAL ) {
			VectorSubtract( holder[k]->client->ps.origin, at, d );
			if ( d[0] * d[0] + d[1] * d[1] < MAP_REACH * MAP_REACH && d[2] > -20 && d[2] < 70 ) {
				DigUp( holder[k] );
			}
		}
	}
}

// ------------------------------------------------------------ a new version during a match (g_ships.c)

void G_DeckSave( livePut_t put ) {
	int			i;
	gentity_t	*e;
	vec3_t		at;

	for ( i = 0 ; i < MAPS ; i++ ) {
		put( va( "treasure %i %i %i %i\n", i, target[i], mapUsed[i], nextMap[i] ? nextMap[i] - level.time : 0 ) );
	}
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( mapOf[i] ) {
			put( va( "treasureof %i %i\n", i, mapOf[i] ) );
		}
	}
	for ( i = MAX_CLIENTS, e = g_entities + i ; i < level.num_entities ; i++, e++ ) {
		if ( !e->inuse ) {
			continue;
		}
		if ( e->s.eType == ET_BREAKABLE && !e->takedamage && e->nextthink > 0 ) {
			G_StateHome( e, at );
			put( va( "smashed %i %f %f %f\n", e->nextthink - level.time, at[0], at[1], at[2] ) );
		} else if ( e->s.eType == ET_ITEM && e->item && !e->freeAfterEvent && G_StateHas( e ) ) {
			put( va( "treasuremap %i %i %f %f %f\n", e->mapNum, e->nextthink > 0 ? e->nextthink - level.time : 0,
				e->r.currentOrigin[0], e->r.currentOrigin[1], e->r.currentOrigin[2] ) );
		}
	}
}

qboolean G_DeckLine( const char *token, char **p ) {
	int			i, k, n;
	gentity_t	*e;
	vec3_t		at, home;

	if ( !strcmp( token, "treasure" ) ) {
		k = G_StateInt( p );
		k = k < 0 || k >= MAPS ? 0 : k;
		i = G_StateInt( p );
		target[k] = i >= 0 && i < numSpots && spots[i]->ship == 3 && spots[i]->land == bg_land ? i : -1;
		mapUsed[k] = G_StateInt( p );
		n = G_StateInt( p );
		nextMap[k] = n ? level.time + n : 0;
		return qtrue;
	}
	if ( !strcmp( token, "treasureof" ) ) {
		i = G_StateInt( p ) & ( MAX_CLIENTS - 1 );
		k = G_StateInt( p );
		mapOf[i] = k < 0 || k >= MAPS ? 0 : k;
		return qtrue;
	}
	if ( !strcmp( token, "treasuremap" ) ) {
		k = G_StateInt( p );
		n = G_StateInt( p );
		G_StateVec( p, at );
		e = LaunchItem( BG_FindItemForWeapon( WP_MAP ), at, vec3_origin );
		e->mapNum = k < 0 || k >= MAPS ? 0 : k;
		e->nextthink = n > 0 ? level.time + n : 0;
		return qtrue;
	}
	if ( strcmp( token, "smashed" ) ) {
		return qfalse;
	}
	n = G_StateInt( p );
	G_StateVec( p, at );
	for ( i = MAX_CLIENTS, e = g_entities + i ; i < level.num_entities ; i++, e++ ) {
		if ( e->inuse && e->s.eType == ET_BREAKABLE && e->takedamage ) {
			G_StateHome( e, home );
			if ( Distance( home, at ) < 1 ) {
				G_DeckHide( e, qtrue );
				e->think = Break_Back;
				e->nextthink = level.time + ( n > 0 ? n : 1 );
				break;
			}
		}
	}
	return qtrue;
}

// ------------------------------------------------------------

void G_DeckClear( void ) {
	memset( stoodOn, 0, sizeof( stoodOn ) );
	memset( powder, 0, sizeof( powder ) );
	memset( cross, 0, sizeof( cross ) );
	numSpots = 0;
	target[0] = target[1] = -1;
	memset( mapUsed, 0, sizeof( mapUsed ) );
	memset( mapOf, 0, sizeof( mapOf ) );
	barrelBlast = qfalse;
}

void G_DeckFrame( void ) {
	RunTreasure();
}

void G_DeckPrecache( void ) {
	static const char	*names[] = { "item_health", "item_health_large", "item_armor_shard", "item_quad", "item_health_mega", "weapon_map", "ammo_bullets", "ammo_blunderbuss",
		"ammo_rockets", "ammo_kegs", "ammo_harpoon", "ammo_slugs", "weapon_blunderbuss", "weapon_harpoon", "weapon_kegs", "weapon_railgun", "weapon_rocketlauncher", "weapon_bfg", "weapon_trident", "weapon_conch", "weapon_geode", "weapon_plank", "weapon_whip", "weapon_doll", "weapon_mirror" };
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

	if ( !Q_stricmp( cmd, "shipmapspots" ) ) {	// where a treasure map could lie, on both ships
		vec3_t	at;

		for ( i = 0 ; i < 60 ; i++ ) {
			if ( G_ShipTopPlace( i & 1, at ) ) {
				G_Printf( "MAPSPOT %i %i %i %i\n", i & 1, (int)( at[0] - bg_ships[i & 1].org[0] ), (int)( at[1] - bg_ships[i & 1].org[1] ), (int)( at[2] - bg_ships[i & 1].org[2] ) );
			}
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipsteal" ) ) {		// thief victim: as if their hook had hit
		trap_Argv( 1, s, sizeof( s ) );
		i = atoi( s ) & ( MAX_CLIENTS - 1 );
		trap_Argv( 2, s, sizeof( s ) );
		G_Printf( "STEAL %i\n", G_HookSteal( &g_entities[i], &g_entities[atoi( s ) & ( MAX_CLIENTS - 1 )] ) );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipkill" ) ) {		// player
		gentity_t	*who;

		trap_Argv( 1, s, sizeof( s ) );
		who = &g_entities[atoi( s ) & ( MAX_CLIENTS - 1 )];
		if ( who->client && who->health > 0 ) {
			G_Damage( who, NULL, NULL, NULL, NULL, 100000, DAMAGE_NO_PROTECTION, MOD_FALLING );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "shipmap" ) ) {
		nextMap[0] = nextMap[1] = level.time;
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
		w = atoi( s ) & 31;
		if ( G_GunSlot( w ) == WP_DOLL ) {
			G_GunIs( &g_entities[i], w );
		}
		w = G_GunSlot( w ) & 15;
		if ( w == WP_MAP ) {
			mapOf[i] = i % MAPS;
			if ( target[i % MAPS] < 0 ) {
				target[i % MAPS] = PickCross( i % MAPS );
			}
		}
		level.clients[i].ps.stats[STAT_WEAPONS] |= 1 << w;
		if ( g_entities[i].r.svFlags & SVF_BOT ) {
			level.clients[i].ps.weapon = w;
		}
		level.clients[i].ps.ammo[w] = w == WP_MAP || w == WP_GAUNTLET ? -1 : 50;
		if ( target[mapOf[i]] >= 0 ) {
			vec3_t	at;

			SpotAt( target[mapOf[i]], at );
			G_Printf( "X %i %i %i\n", (int)at[0], (int)at[1], (int)at[2] );
		}
		return qtrue;
	}
	return qfalse;
}
