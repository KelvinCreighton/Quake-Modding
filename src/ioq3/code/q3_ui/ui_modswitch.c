// minimods and slagworks share this file (src/build.sh).
//
// Every map belongs to a mod: "mod" in its scripts/MAP.arena. The Create Server menu of
// each mod lists the maps of the others too, and starting one of those changes to that mod.

#include "ui_local.h"

// Changing to another mod puts these back to normal, so set them again after it: what was
// just chosen in the menu, and who you are
static const char	*keep[] = {
	"sv_maxclients", "dedicated", "timelimit", "fraglimit", "capturelimit", "g_friendlyfire",
	"sv_pure", "sv_hostname", "g_gametype", "g_spSkill",
	"ui_ffa_fraglimit", "ui_ffa_timelimit", "ui_tourney_fraglimit", "ui_tourney_timelimit",
	"ui_team_fraglimit", "ui_team_timelimit", "ui_team_friendly",
	"ui_ctf_capturelimit", "ui_ctf_timelimit", "ui_ctf_friendly",
	"name", "model", "headmodel", "team_model", "team_headmodel", "color1", "color2", "handicap",
	"ui_browserMaster", "sensitivity", "s_volume", "s_musicvolume", "cl_allowDownload", "sv_allowDownload", "sv_dlRate"
};

// Is this mod on this computer? A map of a mod that isn't there stays out of the menu
qboolean UI_ModInstalled( const char *mod ) {
	static char	list[2048];
	char		now[MAX_QPATH], *name;
	int			i, num;

	trap_Cvar_VariableStringBuffer( "fs_game", now, sizeof( now ) );
	if ( !mod[0] || !Q_stricmp( mod, now ) ) {
		return qtrue;
	}
	// a name, what it's called, the next name...
	num = trap_FS_GetFileList( "$modlist", "", list, sizeof( list ) );
	for ( i = 0, name = list ; i < num ; i++ ) {
		if ( !Q_stricmp( name, mod ) ) {
			return qtrue;
		}
		name += strlen( name ) + 1;
		name += strlen( name ) + 1;
	}
	return qfalse;
}

/*
=================
UI_SwitchMod

Change to the mod a map belongs to, if that's another one. What the menu does next
(starting the map, adding the bots) goes after it, in the same list of commands.
=================
*/
void UI_SwitchMod( const char *mod ) {
	char	now[MAX_QPATH], value[MAX_STRING_CHARS], *c;
	int		i;

	trap_Cvar_VariableStringBuffer( "fs_game", now, sizeof( now ) );
	if ( !mod[0] || !Q_stricmp( mod, now ) ) {
		return;
	}
	trap_Cmd_ExecuteText( EXEC_APPEND, va( "game_restart %s\n", mod ) );
	// While it changes, the engine reads the settings of that mod, up to three files. After each
	// it runs everything that waits, which is too early for us: a "wait" stops that once
	for ( i = 0 ; i < 8 ; i++ ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, "wait\n" );
	}
	for ( i = 0 ; i < ARRAY_LEN( keep ) ; i++ ) {
		trap_Cvar_VariableStringBuffer( keep[i], value, sizeof( value ) );
		for ( c = value ; *c ; c++ ) {
			if ( *c == '"' || *c == '\n' || *c == '\r' ) {
				*c = '\'';
			}
		}
		if ( value[0] ) {
			trap_Cmd_ExecuteText( EXEC_APPEND, va( "set %s \"%s\"\n", keep[i], value ) );
		}
	}
}

// "picture" in the .arena: another one than levelshots/MAP
void UI_MapPicture( const char *info, char *picture, int size ) {
	const char	*s = Info_ValueForKey( info, "picture" );

	if ( s[0] ) {
		Q_strncpyz( picture, s, size );
	} else {
		Com_sprintf( picture, size, "levelshots/%s", Info_ValueForKey( info, "map" ) );
	}
}
