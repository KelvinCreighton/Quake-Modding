// zerog: gravity on the server: the zones of the map, the reactor that turns the core, and what
// happens to the players in all that. How it works is in bg_gravity.c.

#include "g_local.h"

static char		zoneText[4096];
static int		turnFrom, turnUntil, turnReady;

/*QUAKED info_gravity (.3 .3 1) (-8 -8 -8) (8 8 8)
"zone"	16 numbers, see BG_GravityParse. The first zone with somebody in it counts.
*/
void SP_info_gravity( gentity_t *ent ) {
	char	*s;

	G_SpawnString( "zone", "", &s );
	Q_strcat( zoneText, sizeof( zoneText ), s );
	Q_strcat( zoneText, sizeof( zoneText ), "\n" );
	G_FreeEntity( ent );
}

void G_GravInit( void ) {
	G_GravBotInit();
	zoneText[0] = 0;
	turnFrom = turnUntil = turnReady = 0;
	memset( bg_wells, 0, sizeof( bg_wells ) );
	BG_GravityParse( "" );
	BG_GravityTurnParse( "" );
}

// after the entities of the map are there
void G_GravReady( void ) {
	trap_SetConfigstring( CS_GRAVITY, zoneText );
	trap_SetConfigstring( CS_GRAVTURN, "" );
	BG_GravityParse( zoneText );
}

// ------------------------------------------------------------ the reactor

static qboolean G_GravTurn( int to ) {
	if ( level.time < turnReady ) {
		return qfalse;
	}
	turnFrom = level.time + TURN_WARN;
	turnUntil = turnFrom + TURN_TIME;
	turnReady = turnUntil + TURN_REST;
	trap_SetConfigstring( CS_GRAVTURN, va( "%i %i %i", turnFrom, turnUntil, to ) );
	BG_GravityTurnParse( va( "%i %i %i", turnFrom, turnUntil, to ) );
	return qtrue;
}

/*
The heart of the reactor goes through the six colours. The one you hit it on is the way the core
is going to fall.
*/
static void Reactor_Pain( gentity_t *self, gentity_t *attacker, int damage ) {
	self->health = 10000;
	if ( !attacker || !attacker->client || level.intermissiontime ) {
		return;
	}
	if ( G_GravTurn( ( level.time / REACTOR_STEP ) % GRAV_NUM ) ) {
		self->s.time = turnReady;
		self->s.otherEntityNum = attacker->s.number;
		G_LogPrintf( "Reactor: %i turned the core to %i\n", attacker->s.number, ( level.time / REACTOR_STEP ) % GRAV_NUM );
	}
}

static void Reactor_Die( gentity_t *self, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	Reactor_Pain( self, attacker, damage );
}

/*QUAKED reactor_switch (.3 .3 1) (-40 -40 -40) (40 40 40)
*/
void SP_reactor_switch( gentity_t *ent ) {
	ent->s.eType = ET_REACTOR;
	VectorSet( ent->r.mins, -36, -36, -36 );
	VectorSet( ent->r.maxs, 36, 36, 36 );
	ent->r.contents = CONTENTS_SOLID;
	ent->r.svFlags |= SVF_USE_CURRENT_ORIGIN;
	ent->takedamage = qtrue;
	ent->health = 10000;
	ent->pain = Reactor_Pain;
	ent->die = Reactor_Die;
	G_SetOrigin( ent, ent->s.origin );
	trap_LinkEntity( ent );
}

// ------------------------------------------------------------ players

void G_PlayerBox( gentity_t *ent ) {
	vec3_t	mins, maxs;

	VectorSet( mins, -15, -15, -24 );
	VectorSet( maxs, 15, 15, ent->client->ps.pm_type == PM_DEAD ? -8 : ( ent->client->ps.pm_flags & PMF_DUCKED ) ? 16 : 32 );
	BG_BoxToWorld( ent->client->ps.stats[STAT_DOWN], mins, maxs, ent->r.mins, ent->r.maxs );
}

// whoever pushed somebody into trouble gets the point for it
void G_GravBlame( gentity_t *victim, gentity_t *by ) {
	if ( victim->client && by && by->client && by != victim ) {
		victim->client->gravBy = by->s.number;
		victim->client->gravByTime = level.time;
	}
}

gentity_t *G_GravBlamed( gentity_t *victim ) {
	gentity_t	*by;

	if ( !victim->client || !victim->client->gravByTime || level.time - victim->client->gravByTime > 9000 ) {
		return NULL;
	}
	by = &g_entities[victim->client->gravBy];
	return by->inuse && by->client ? by : NULL;
}

// before every move
void G_GravClient( gentity_t *ent ) {
	gclient_t	*client = ent->client;

	client->ps.stats[STAT_FLIP] = client->flipUntil > level.time ? client->flipDown : 0;
	client->ps.stats[STAT_HEAVY] = client->heavyUntil > level.time;
	if ( client->ps.pm_type == PM_DEAD ) {
		client->ps.stats[STAT_HEAVY] = 0;
	}
}

// and after it
void G_GravClientDone( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	gravity_t	g;

	if ( client->sess.sessionTeam == TEAM_SPECTATOR || client->ps.pm_type != PM_NORMAL ) {
		client->adriftSince = 0;
		client->ps.stats[STAT_ADRIFT] = 0;
		return;
	}
	BG_GravityAt( client->ps.origin, level.time, client->ps.stats[STAT_DOWN], &g );
	if ( !( g.flags & GZF_SPACE ) ) {
		client->adriftSince = 0;
		client->ps.stats[STAT_ADRIFT] = 0;
		return;
	}
	if ( !client->adriftSince ) {
		client->adriftSince = level.time;
	}
	client->ps.stats[STAT_ADRIFT] = 1 + ( ADRIFT_TIME - ( level.time - client->adriftSince ) ) / 1000;
	if ( level.time - client->adriftSince >= ADRIFT_TIME ) {
		client->adriftSince = 0;
		client->ps.stats[STAT_ADRIFT] = 0;
		ent->flags &= ~FL_GODMODE;
		client->ps.powerups[PW_BATTLESUIT] = 0;
		G_Damage( ent, NULL, G_GravBlamed( ent ), NULL, NULL, 1000, DAMAGE_NO_PROTECTION | DAMAGE_NO_KNOCKBACK, MOD_SPACE );
	}
}

static int	watch;		// for tests

void G_GravFrame( void ) {
	if ( watch && level.time / watch != level.previousTime / watch ) {
		G_GravCommand( "gravplayers" );
	}
}

/*
For tests, on the server: "gravturn N" turns the core, "gravplayers" says where everybody is and
which way is down for them, "gravwatch MSEC" does that all the time, and "gravput PLAYER X Y Z YAW
PITCH" puts somebody somewhere (the angles are in the frame of that place).
*/
qboolean G_GravCommand( const char *cmd ) {
	char		s[16];
	int			i;
	gclient_t	*cl;
	float		v[5];

	if ( !Q_stricmp( cmd, "gravturn" ) ) {
		trap_Argv( 1, s, sizeof( s ) );
		turnReady = 0;
		G_GravTurn( atoi( s ) % GRAV_NUM );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "gravwatch" ) ) {
		trap_Argv( 1, s, sizeof( s ) );
		watch = atoi( s );
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "gravput" ) ) {
		trap_Argv( 1, s, sizeof( s ) );
		cl = &level.clients[atoi( s ) & ( MAX_CLIENTS - 1 )];
		for ( i = 0 ; i < 5 ; i++ ) {
			trap_Argv( 2 + i, s, sizeof( s ) );
			v[i] = atof( s );
		}
		if ( cl->pers.connected == CON_CONNECTED ) {
			TeleportPlayer( &g_entities[cl - level.clients], v, vec3_origin );
			VectorClear( cl->ps.velocity );
			cl->ps.pm_time = 0;
			VectorSet( v, v[4], v[3], 0 );
			SetClientViewAngle( &g_entities[cl - level.clients], v );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "gravplayers" ) ) {
		for ( i = 0 ; i < level.maxclients ; i++ ) {
			cl = &level.clients[i];
			if ( cl->pers.connected == CON_CONNECTED ) {
				G_Printf( "GRAV %i %s down %i at %i %i %i v %i %i %i yaw %i pitch %i ground %i flip %i heavy %i adrift %i hp %i t %i gun %i %s\n", i, cl->pers.netname,
					cl->ps.stats[STAT_DOWN], (int)cl->ps.origin[0], (int)cl->ps.origin[1], (int)cl->ps.origin[2],
					(int)cl->ps.velocity[0], (int)cl->ps.velocity[1], (int)cl->ps.velocity[2],
					(int)cl->ps.viewangles[YAW], (int)cl->ps.viewangles[PITCH], cl->ps.groundEntityNum, cl->ps.stats[STAT_FLIP],
					cl->ps.stats[STAT_HEAVY], cl->ps.stats[STAT_ADRIFT], cl->ps.stats[STAT_HEALTH], level.time,
					cl->ps.weapon, ( g_entities[i].r.svFlags & SVF_BOT ) ? G_GravBotSays( i ) : "" );
			}
		}
		return qtrue;
	}
	return qfalse;
}
