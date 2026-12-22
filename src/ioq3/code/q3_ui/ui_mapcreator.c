// ui_mapcreator.c -- minimods Map Creator menus
//
//	MAP CREATOR (main menu): list of your maps, NEW MAP / BUILD / PLAY / DELETE
//	NEW MAP: type a name, CREATE starts building it
//	inventory (E while building, console command mc_inventory): pick
//	textures, shapes, sizes, block types, items and spawn points for the
//	hotbar slots (cvars mc_slot1..9, mc_cur)

#include "ui_local.h"

#define ART_BACK0			"menu/art/back_0"
#define ART_BACK1			"menu/art/back_1"
#define ART_FRAMEL			"menu/art/frame2_l"
#define ART_FRAMER			"menu/art/frame1_r"

#define MC_MAX_MAPS			256
#define MC_NAMEBUF			( MC_MAX_MAPS * ( MC_MAX_NAME + 8 ) )

/*
===============================================================================

LAUNCHING

===============================================================================
*/

static void MC_Launch( const char *name, qboolean edit ) {
	char	cmd[512];

	trap_Cvar_Set( "mc_map", name );
	trap_Cvar_Set( "mc_edit", edit ? "1" : "0" );
	trap_Cvar_SetValue( "g_gametype", GT_FFA );
	trap_Cvar_Set( "sv_pure", "0" );		// the map file is on disk, not in a pk3
	cmd[0] = 0;
	// lots of blocks need more polygons than Quake 3 allows by default
	if ( trap_Cvar_VariableValue( "r_maxpolys" ) < 16384 || trap_Cvar_VariableValue( "r_maxpolyverts" ) < 65536 ) {
		Q_strcat( cmd, sizeof( cmd ), "seta r_maxpolys 16384; seta r_maxpolyverts 65536; vid_restart; " );
	}
	Q_strcat( cmd, sizeof( cmd ), va( "map %s\n", MC_MAPNAME ) );
	UI_ForceMenuOff();
	trap_Cmd_ExecuteText( EXEC_APPEND, cmd );
}

// a map file that exists and isn't empty (DELETE empties it: the game
// can't remove files)
static qboolean MC_MapExists( const char *name ) {
	fileHandle_t	f;
	int				len;

	len = trap_FS_FOpenFile( va( "%s/%s.%s", MC_DIR, name, MC_EXT ), &f, FS_READ );
	if ( f ) {
		trap_FS_FCloseFile( f );
	}
	return f && len > 0;
}

static void MC_CleanName( const char *in, char *out, int size ) {
	int		n;

	n = 0;
	for ( ; *in && n < size - 1 ; in++ ) {
		if ( ( *in >= 'a' && *in <= 'z' ) || ( *in >= 'A' && *in <= 'Z' ) || ( *in >= '0' && *in <= '9' )
			|| *in == '_' || *in == '-' ) {
			out[n++] = *in;
		} else if ( *in == ' ' && n > 0 ) {
			out[n++] = '_';
		}
	}
	out[n] = 0;
}

/*
===============================================================================

NEW MAP

===============================================================================
*/

#define ID_NEW_NAME		20
#define ID_NEW_CREATE	21
#define ID_NEW_BACK		22

typedef struct {
	menuframework_s	menu;
	menutext_s		banner;
	menufield_s		name;
	menutext_s		create;
	menubitmap_s	back;
	char			error[128];
} mcNew_t;

static mcNew_t	s_mcnew;

static void MC_New_Create( void ) {
	char	name[MC_MAX_NAME];

	MC_CleanName( s_mcnew.name.field.buffer, name, sizeof( name ) );
	if ( !name[0] ) {
		Q_strncpyz( s_mcnew.error, "Type a name first (letters, numbers, - and _)", sizeof( s_mcnew.error ) );
		return;
	}
	if ( MC_MapExists( name ) ) {
		Q_strncpyz( s_mcnew.error, va( "There's already a map called %s", name ), sizeof( s_mcnew.error ) );
		return;
	}
	MC_Launch( name, qtrue );
}

static void MC_New_Event( void *ptr, int event ) {
	if ( event != QM_ACTIVATED ) {
		return;
	}
	switch ( ( (menucommon_s *)ptr )->id ) {
	case ID_NEW_CREATE:
		MC_New_Create();
		break;
	case ID_NEW_BACK:
		UI_PopMenu();
		break;
	}
}

static sfxHandle_t MC_New_Key( int key ) {
	if ( key == K_ENTER || key == K_KP_ENTER ) {
		MC_New_Create();
		return menu_in_sound;
	}
	return Menu_DefaultKey( &s_mcnew.menu, key );
}

static void MC_New_Draw( void ) {
	UI_DrawString( 320, 150, "Give your map a name:", UI_CENTER | UI_SMALLFONT, color_white );
	UI_DrawString( 320, 290, "A new map starts as a floor floating in the sky.", UI_CENTER | UI_SMALLFONT, menu_text_color );
	UI_DrawString( 320, 310, "It saves by itself while you build.", UI_CENTER | UI_SMALLFONT, menu_text_color );
	if ( s_mcnew.error[0] ) {
		UI_DrawString( 320, 340, s_mcnew.error, UI_CENTER | UI_SMALLFONT, color_red );
	}
	Menu_Draw( &s_mcnew.menu );
}

static void UI_MCNewMenu( void ) {
	memset( &s_mcnew, 0, sizeof( s_mcnew ) );
	s_mcnew.menu.fullscreen = qtrue;
	s_mcnew.menu.wrapAround = qtrue;
	s_mcnew.menu.draw = MC_New_Draw;
	s_mcnew.menu.key = MC_New_Key;

	s_mcnew.banner.generic.type = MTYPE_BTEXT;
	s_mcnew.banner.generic.x = 320;
	s_mcnew.banner.generic.y = 16;
	s_mcnew.banner.string = "NEW MAP";
	s_mcnew.banner.color = color_white;
	s_mcnew.banner.style = UI_CENTER;

	s_mcnew.name.generic.type = MTYPE_FIELD;
	s_mcnew.name.generic.name = "Name:";
	s_mcnew.name.generic.flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT;
	s_mcnew.name.generic.id = ID_NEW_NAME;
	s_mcnew.name.generic.x = 250;
	s_mcnew.name.generic.y = 190;
	s_mcnew.name.field.widthInChars = 24;
	s_mcnew.name.field.maxchars = MC_MAX_NAME - 1;

	s_mcnew.create.generic.type = MTYPE_PTEXT;
	s_mcnew.create.generic.flags = QMF_CENTER_JUSTIFY | QMF_PULSEIFFOCUS;
	s_mcnew.create.generic.id = ID_NEW_CREATE;
	s_mcnew.create.generic.callback = MC_New_Event;
	s_mcnew.create.generic.x = 320;
	s_mcnew.create.generic.y = 230;
	s_mcnew.create.string = "CREATE";
	s_mcnew.create.color = color_red;
	s_mcnew.create.style = UI_CENTER;

	s_mcnew.back.generic.type = MTYPE_BITMAP;
	s_mcnew.back.generic.name = ART_BACK0;
	s_mcnew.back.generic.flags = QMF_LEFT_JUSTIFY | QMF_PULSEIFFOCUS;
	s_mcnew.back.generic.id = ID_NEW_BACK;
	s_mcnew.back.generic.callback = MC_New_Event;
	s_mcnew.back.generic.x = 0;
	s_mcnew.back.generic.y = 480 - 64;
	s_mcnew.back.width = 128;
	s_mcnew.back.height = 64;
	s_mcnew.back.focuspic = ART_BACK1;

	Menu_AddItem( &s_mcnew.menu, &s_mcnew.banner );
	Menu_AddItem( &s_mcnew.menu, &s_mcnew.name );
	Menu_AddItem( &s_mcnew.menu, &s_mcnew.create );
	Menu_AddItem( &s_mcnew.menu, &s_mcnew.back );
	UI_PushMenu( &s_mcnew.menu );
}

/*
===============================================================================

MAP LIST

===============================================================================
*/

#define ID_LIST_LIST	30
#define ID_LIST_NEW		31
#define ID_LIST_BUILD	32
#define ID_LIST_PLAY	33
#define ID_LIST_DELETE	34
#define ID_LIST_BACK	35

typedef struct {
	menuframework_s	menu;
	menutext_s		banner;
	menubitmap_s	framel;
	menubitmap_s	framer;
	menulist_s		list;
	menutext_s		newMap;
	menutext_s		build;
	menutext_s		play;
	menutext_s		del;
	menubitmap_s	back;

	int				numMaps;
	char			names[MC_NAMEBUF];
	char			*maps[MC_MAX_MAPS];
} mcList_t;

static mcList_t	s_mclist;

static void MC_List_Fill( void ) {
	static char	files[MC_NAMEBUF];
	char		*f, *out;
	int			i, n, len;

	s_mcnew.error[0] = 0;
	n = trap_FS_GetFileList( MC_DIR, "." MC_EXT, files, sizeof( files ) );
	s_mclist.numMaps = 0;
	out = s_mclist.names;
	for ( i = 0, f = files ; i < n && s_mclist.numMaps < MC_MAX_MAPS ; i++, f += len + 1 ) {
		len = strlen( f );
		if ( len <= 4 || out + len >= s_mclist.names + sizeof( s_mclist.names ) ) {
			continue;
		}
		Q_strncpyz( out, f, len - 3 );		// without ".mcm"
		if ( !MC_MapExists( out ) ) {
			continue;		// deleted
		}
		s_mclist.maps[s_mclist.numMaps++] = out;
		out += strlen( out ) + 1;
	}
	s_mclist.list.itemnames = (const char **)s_mclist.maps;
	s_mclist.list.numitems = s_mclist.numMaps;
	if ( s_mclist.list.curvalue >= s_mclist.numMaps ) {
		s_mclist.list.curvalue = 0;
	}
	s_mclist.list.top = 0;
	if ( !s_mclist.numMaps ) {
		s_mclist.maps[0] = "No maps yet: make one with NEW MAP";
		s_mclist.list.numitems = 1;
		s_mclist.list.generic.flags |= QMF_INACTIVE;
		s_mclist.build.generic.flags |= QMF_GRAYED;
		s_mclist.play.generic.flags |= QMF_GRAYED;
		s_mclist.del.generic.flags |= QMF_GRAYED;
	} else {
		s_mclist.list.generic.flags &= ~QMF_INACTIVE;
		s_mclist.build.generic.flags &= ~QMF_GRAYED;
		s_mclist.play.generic.flags &= ~QMF_GRAYED;
		s_mclist.del.generic.flags &= ~QMF_GRAYED;
	}
}

static const char *MC_List_Selected( void ) {
	if ( !s_mclist.numMaps ) {
		return NULL;
	}
	return s_mclist.maps[s_mclist.list.curvalue];
}

static void MC_List_DeleteAction( qboolean result ) {
	fileHandle_t	f;
	const char		*name;

	name = MC_List_Selected();
	if ( !result || !name ) {
		return;
	}
	trap_FS_FOpenFile( va( "%s/%s.%s", MC_DIR, name, MC_EXT ), &f, FS_WRITE );
	if ( f ) {
		trap_FS_FCloseFile( f );		// an empty file counts as deleted
	}
	MC_List_Fill();
}

static void MC_List_Event( void *ptr, int event ) {
	const char	*name;

	if ( event != QM_ACTIVATED ) {
		return;
	}
	name = MC_List_Selected();
	switch ( ( (menucommon_s *)ptr )->id ) {
	case ID_LIST_NEW:
		UI_MCNewMenu();
		break;
	case ID_LIST_BUILD:
		if ( name ) {
			MC_Launch( name, qtrue );
		}
		break;
	case ID_LIST_PLAY:
		if ( name ) {
			MC_Launch( name, qfalse );
		}
		break;
	case ID_LIST_DELETE:
		if ( name ) {
			static char	question[64];	// the confirm menu keeps the pointer

			Com_sprintf( question, sizeof( question ), "DELETE %s?", name );
			UI_ConfirmMenu( question, NULL, MC_List_DeleteAction );
		}
		break;
	case ID_LIST_BACK:
		UI_PopMenu();
		break;
	}
}

static void MC_List_Draw( void ) {
	menucommon_s	*item;
	const char		*help;

	Menu_Draw( &s_mclist.menu );

	help = "Build your own maps from blocks, like in a building game.";
	item = Menu_ItemAtCursor( &s_mclist.menu );
	if ( item == &s_mclist.newMap.generic ) {
		help = "Start a new map";
	} else if ( item == &s_mclist.build.generic ) {
		help = "Build: fly around and place blocks, items and spawn points";
	} else if ( item == &s_mclist.play.generic ) {
		help = "Play it with weapons. Friends on your network can join";
	} else if ( item == &s_mclist.del.generic ) {
		help = "Delete the selected map";
	}
	UI_DrawString( 320, 382, help, UI_CENTER | UI_SMALLFONT, menu_text_color );
	UI_DrawString( 320, 400, "Maps are saved in home/minimods/creator/", UI_CENTER | UI_SMALLFONT, menu_dim_color );
}

static void MC_ListText( menutext_s *t, int id, int y, const char *s ) {
	t->generic.type = MTYPE_PTEXT;
	t->generic.flags = QMF_CENTER_JUSTIFY | QMF_PULSEIFFOCUS;
	t->generic.id = id;
	t->generic.callback = MC_List_Event;
	t->generic.x = 500;
	t->generic.y = y;
	t->string = (char *)s;
	t->color = color_red;
	t->style = UI_CENTER;
}

void UI_MapCreatorMenu( void ) {
	memset( &s_mclist, 0, sizeof( s_mclist ) );
	s_mclist.menu.fullscreen = qtrue;
	s_mclist.menu.wrapAround = qtrue;
	s_mclist.menu.draw = MC_List_Draw;

	s_mclist.banner.generic.type = MTYPE_BTEXT;
	s_mclist.banner.generic.x = 320;
	s_mclist.banner.generic.y = 16;
	s_mclist.banner.string = "MAP CREATOR";
	s_mclist.banner.color = color_white;
	s_mclist.banner.style = UI_CENTER;

	s_mclist.framel.generic.type = MTYPE_BITMAP;
	s_mclist.framel.generic.name = ART_FRAMEL;
	s_mclist.framel.generic.flags = QMF_INACTIVE;
	s_mclist.framel.generic.x = 0;
	s_mclist.framel.generic.y = 78;
	s_mclist.framel.width = 256;
	s_mclist.framel.height = 329;

	s_mclist.framer.generic.type = MTYPE_BITMAP;
	s_mclist.framer.generic.name = ART_FRAMER;
	s_mclist.framer.generic.flags = QMF_INACTIVE;
	s_mclist.framer.generic.x = 376;
	s_mclist.framer.generic.y = 76;
	s_mclist.framer.width = 256;
	s_mclist.framer.height = 334;

	s_mclist.list.generic.type = MTYPE_SCROLLLIST;
	s_mclist.list.generic.flags = QMF_PULSEIFFOCUS;
	s_mclist.list.generic.callback = MC_List_Event;
	s_mclist.list.generic.id = ID_LIST_LIST;
	s_mclist.list.generic.x = 80;
	s_mclist.list.generic.y = 110;
	s_mclist.list.width = 34;
	s_mclist.list.height = 15;
	s_mclist.list.columns = 1;

	MC_ListText( &s_mclist.newMap, ID_LIST_NEW, 130, "NEW MAP" );
	MC_ListText( &s_mclist.build, ID_LIST_BUILD, 180, "BUILD" );
	MC_ListText( &s_mclist.play, ID_LIST_PLAY, 220, "PLAY" );
	MC_ListText( &s_mclist.del, ID_LIST_DELETE, 280, "DELETE" );

	s_mclist.back.generic.type = MTYPE_BITMAP;
	s_mclist.back.generic.name = ART_BACK0;
	s_mclist.back.generic.flags = QMF_LEFT_JUSTIFY | QMF_PULSEIFFOCUS;
	s_mclist.back.generic.id = ID_LIST_BACK;
	s_mclist.back.generic.callback = MC_List_Event;
	s_mclist.back.generic.x = 0;
	s_mclist.back.generic.y = 480 - 64;
	s_mclist.back.width = 128;
	s_mclist.back.height = 64;
	s_mclist.back.focuspic = ART_BACK1;

	MC_List_Fill();

	Menu_AddItem( &s_mclist.menu, &s_mclist.banner );
	Menu_AddItem( &s_mclist.menu, &s_mclist.framel );
	Menu_AddItem( &s_mclist.menu, &s_mclist.framer );
	Menu_AddItem( &s_mclist.menu, &s_mclist.list );
	Menu_AddItem( &s_mclist.menu, &s_mclist.newMap );
	Menu_AddItem( &s_mclist.menu, &s_mclist.build );
	Menu_AddItem( &s_mclist.menu, &s_mclist.play );
	Menu_AddItem( &s_mclist.menu, &s_mclist.del );
	Menu_AddItem( &s_mclist.menu, &s_mclist.back );
	UI_PushMenu( &s_mclist.menu );
	if ( !s_mclist.numMaps ) {
		Menu_SetCursorToItem( &s_mclist.menu, &s_mclist.newMap );
	}
}

/*
===============================================================================

INVENTORY (in game, while building)

===============================================================================
*/

#define MAX_INV_ITEMS	40

#define ID_INV_TABBLOCKS	100
#define ID_INV_TABITEMS		101
#define ID_INV_TEX			200		// + texture
#define ID_INV_SHAPE		300		// + shape
#define ID_INV_SIZE			400		// + axis * 2 + (0 smaller, 1 bigger)
#define ID_INV_KIND			500
#define ID_INV_ITEM			600		// + palette index (MAX_INV_ITEMS = spawn point)
#define ID_INV_SLOT			700		// + slot
#define ID_INV_CLEAR		800
#define ID_INV_DONE			801

#define INV_TILE			40
#define INV_GAP				6
#define INV_TEX_COLS		10
#define INV_TEX_X			( 320 - ( INV_TEX_COLS * ( INV_TILE + INV_GAP ) - INV_GAP ) / 2 )
#define INV_TEX_Y			72
#define INV_ITEM_COLS		9
#define INV_ITEM_X			( 320 - ( INV_ITEM_COLS * ( INV_TILE + INV_GAP ) - INV_GAP ) / 2 )
#define INV_SLOT_Y			404

typedef struct {
	menuframework_s	menu;
	menutext_s		tabBlocks, tabItems;
	menubitmap_s	tex[64];
	menubitmap_s	shapes[16];
	menutext_s		size[6];
	menulist_s		kind;
	menubitmap_s	items[MAX_INV_ITEMS + 1];
	menubitmap_s	slots[MC_NUM_SLOTS];
	menutext_s		clear, done;

	int				numItems;
	int				itemNums[MAX_INV_ITEMS];	// bg_itemlist index per tile
	qhandle_t		texShaders[64];
	qhandle_t		itemIcons[MAX_INV_ITEMS];
	qboolean		itemsTab;
	int				lastTex;
	const char		*kindNames[MC_NUM_KINDS + 1];
} mcInv_t;

static mcInv_t	s_mcinv;

static int MC_Inv_CurSlotNum( void ) {
	int		n;

	n = (int)trap_Cvar_VariableValue( "mc_cur" );
	if ( n < 1 || n > MC_NUM_SLOTS ) {
		n = 1;
	}
	return n;
}

static void MC_Inv_GetSlot( int n, mcSlot_t *slot ) {
	char	buf[MAX_STRING_CHARS];

	trap_Cvar_VariableStringBuffer( va( "mc_slot%i", n ), buf, sizeof( buf ) );
	BG_MC_ParseSlot( buf, slot );
}

static void MC_Inv_SetSlot( const mcSlot_t *slot ) {
	char	buf[MAX_STRING_CHARS];

	BG_MC_SlotString( slot, buf, sizeof( buf ) );
	trap_Cvar_Set( va( "mc_slot%i", MC_Inv_CurSlotNum() ), buf );
}

// the selected slot as a block (keeping what it had if it was one)
static void MC_Inv_SlotAsBlock( mcSlot_t *slot ) {
	MC_Inv_GetSlot( MC_Inv_CurSlotNum(), slot );
	if ( slot->type != MC_SLOT_BLOCK ) {
		slot->type = MC_SLOT_BLOCK;
		slot->tex = s_mcinv.lastTex;
		slot->kind = MC_KIND_NORMAL;
		VectorSet( slot->size, 64, 64, 64 );
	}
}

static void MC_Inv_Sync( void ) {
	mcSlot_t	slot;

	MC_Inv_GetSlot( MC_Inv_CurSlotNum(), &slot );
	if ( slot.type == MC_SLOT_BLOCK ) {
		s_mcinv.kind.curvalue = slot.kind;
		s_mcinv.lastTex = slot.tex;
	}
}

static void MC_Inv_ShowTab( qboolean items ) {
	int		i;
	unsigned int	off;

	s_mcinv.itemsTab = items;
	off = QMF_HIDDEN | QMF_INACTIVE;
	for ( i = 0 ; i < mcNumTextures ; i++ ) {
		s_mcinv.tex[i].generic.flags = items ? ( s_mcinv.tex[i].generic.flags | off ) : ( s_mcinv.tex[i].generic.flags & ~off );
	}
	for ( i = 0 ; i < mcNumShapes ; i++ ) {
		s_mcinv.shapes[i].generic.flags = items ? ( s_mcinv.shapes[i].generic.flags | off ) : ( s_mcinv.shapes[i].generic.flags & ~off );
	}
	for ( i = 0 ; i < 6 ; i++ ) {
		s_mcinv.size[i].generic.flags = items ? ( s_mcinv.size[i].generic.flags | off ) : ( s_mcinv.size[i].generic.flags & ~off );
	}
	s_mcinv.kind.generic.flags = items ? ( s_mcinv.kind.generic.flags | off ) : ( s_mcinv.kind.generic.flags & ~off );
	for ( i = 0 ; i <= s_mcinv.numItems ; i++ ) {
		s_mcinv.items[i].generic.flags = items ? ( s_mcinv.items[i].generic.flags & ~off ) : ( s_mcinv.items[i].generic.flags | off );
	}
	s_mcinv.tabBlocks.color = items ? color_red : color_white;
	s_mcinv.tabItems.color = items ? color_white : color_red;
}

static void MC_Inv_Event( void *ptr, int event ) {
	int			id, n;
	mcSlot_t	slot;

	if ( event != QM_ACTIVATED ) {
		return;
	}
	id = ( (menucommon_s *)ptr )->id;

	if ( id == ID_INV_TABBLOCKS || id == ID_INV_TABITEMS ) {
		MC_Inv_ShowTab( id == ID_INV_TABITEMS );
		return;
	}
	if ( id == ID_INV_DONE ) {
		UI_PopMenu();
		return;
	}
	if ( id == ID_INV_CLEAR ) {
		memset( &slot, 0, sizeof( slot ) );
		MC_Inv_SetSlot( &slot );
		return;
	}
	if ( id >= ID_INV_SLOT && id < ID_INV_SLOT + MC_NUM_SLOTS ) {
		trap_Cvar_Set( "mc_cur", va( "%i", id - ID_INV_SLOT + 1 ) );
		MC_Inv_Sync();
		return;
	}
	if ( id >= ID_INV_TEX && id < ID_INV_TEX + mcNumTextures ) {
		MC_Inv_SlotAsBlock( &slot );
		slot.tex = s_mcinv.lastTex = id - ID_INV_TEX;
		MC_Inv_SetSlot( &slot );
		return;
	}
	if ( id >= ID_INV_SHAPE && id < ID_INV_SHAPE + mcNumShapes ) {
		MC_Inv_SlotAsBlock( &slot );
		VectorCopy( mcShapes[id - ID_INV_SHAPE].size, slot.size );
		MC_Inv_SetSlot( &slot );
		return;
	}
	if ( id >= ID_INV_SIZE && id < ID_INV_SIZE + 6 ) {
		MC_Inv_SlotAsBlock( &slot );
		n = ( id - ID_INV_SIZE ) / 2;
		slot.size[n] = BG_MC_NextSize( slot.size[n], ( ( id - ID_INV_SIZE ) & 1 ) ? 1 : -1 );
		MC_Inv_SetSlot( &slot );
		return;
	}
	if ( id == ID_INV_KIND ) {
		MC_Inv_SlotAsBlock( &slot );
		slot.kind = s_mcinv.kind.curvalue;
		MC_Inv_SetSlot( &slot );
		return;
	}
	if ( id >= ID_INV_ITEM && id <= ID_INV_ITEM + MAX_INV_ITEMS ) {
		memset( &slot, 0, sizeof( slot ) );
		n = id - ID_INV_ITEM;
		if ( n >= s_mcinv.numItems ) {
			slot.type = MC_SLOT_SPAWN;
		} else {
			slot.type = MC_SLOT_ITEM;
			slot.item = s_mcinv.itemNums[n];
		}
		MC_Inv_SetSlot( &slot );
		return;
	}
}

static qboolean MC_Inv_HasFocus( void *self ) {
	return Menu_ItemAtCursor( &s_mcinv.menu ) == self;
}

static void MC_Inv_DrawSlotIcon( const mcSlot_t *slot, float x, float y, float size ) {
	vec4_t	color;
	int		i;

	switch ( slot->type ) {
	case MC_SLOT_BLOCK:
		for ( i = 0 ; i < 3 ; i++ ) {
			color[i] = mcTextures[slot->tex].tint[i] * mcKinds[slot->kind].tint[i];
		}
		color[3] = 1;
		UI_SetColor( color );
		UI_DrawHandlePic( x, y, size, size, s_mcinv.texShaders[slot->tex] );
		UI_SetColor( NULL );
		break;
	case MC_SLOT_ITEM:
		UI_DrawHandlePic( x, y, size, size, trap_R_RegisterShaderNoMip( bg_itemlist[slot->item].icon ) );
		break;
	case MC_SLOT_SPAWN:
		UI_FillRect( x, y, size, size, color_dim );
		UI_DrawString( x + size / 2, y + size / 2 - 8, "S", UI_CENTER | UI_SMALLFONT, color_white );
		break;
	default:
		break;
	}
}

static void MC_Inv_DrawFrame( menucommon_s *g, qboolean selected ) {
	vec4_t	hilite = { 1, 0.85f, 0.2f, 1 };

	if ( MC_Inv_HasFocus( g ) ) {
		UI_DrawRect( g->x - 2, g->y - 2, INV_TILE + 4, INV_TILE + 4, hilite );
		UI_DrawRect( g->x - 3, g->y - 3, INV_TILE + 6, INV_TILE + 6, hilite );
	} else if ( selected ) {
		UI_DrawRect( g->x - 2, g->y - 2, INV_TILE + 4, INV_TILE + 4, color_white );
	}
}

static void MC_Inv_DrawTex( void *self ) {
	menucommon_s	*g = (menucommon_s *)self;
	mcSlot_t		slot;
	int				t;

	t = g->id - ID_INV_TEX;
	UI_SetColor( mcTextures[t].tint );
	UI_DrawHandlePic( g->x, g->y, INV_TILE, INV_TILE, s_mcinv.texShaders[t] );
	UI_SetColor( NULL );
	MC_Inv_GetSlot( MC_Inv_CurSlotNum(), &slot );
	MC_Inv_DrawFrame( g, slot.type == MC_SLOT_BLOCK && slot.tex == t );
}

static void MC_Inv_DrawItem( void *self ) {
	menucommon_s	*g = (menucommon_s *)self;
	mcSlot_t		slot, me;
	int				n;

	n = g->id - ID_INV_ITEM;
	memset( &me, 0, sizeof( me ) );
	UI_FillRect( g->x, g->y, INV_TILE, INV_TILE, color_dim );
	if ( n >= s_mcinv.numItems ) {
		me.type = MC_SLOT_SPAWN;
	} else {
		me.type = MC_SLOT_ITEM;
		me.item = s_mcinv.itemNums[n];
	}
	MC_Inv_DrawSlotIcon( &me, g->x + 2, g->y + 2, INV_TILE - 4 );
	MC_Inv_GetSlot( MC_Inv_CurSlotNum(), &slot );
	MC_Inv_DrawFrame( g, slot.type == me.type && slot.item == me.item );
}

static void MC_Inv_DrawSlot( void *self ) {
	menucommon_s	*g = (menucommon_s *)self;
	mcSlot_t		slot;
	int				n;
	vec4_t			back = { 0, 0, 0, 0.6f };

	n = g->id - ID_INV_SLOT + 1;
	UI_FillRect( g->x, g->y, INV_TILE, INV_TILE, back );
	MC_Inv_GetSlot( n, &slot );
	MC_Inv_DrawSlotIcon( &slot, g->x + 3, g->y + 3, INV_TILE - 6 );
	UI_DrawString( g->x + 2, g->y + 1, va( "%i", n ), UI_LEFT | UI_SMALLFONT, color_white );
	MC_Inv_DrawFrame( g, n == MC_Inv_CurSlotNum() );
}

static void MC_Inv_Draw( void ) {
	vec4_t			shade = { 0, 0, 0, 0.72f };
	mcSlot_t		slot;
	char			label[128];
	menucommon_s	*item;
	int				i, n;
	static const char *axes[3] = { "WIDTH", "DEPTH", "HEIGHT" };

	UI_FillRect( 0, 0, 640, 480, shade );
	UI_DrawProportionalString( 320, 6, "MAP CREATOR - INVENTORY", UI_CENTER | UI_SMALLFONT, color_white );

	n = MC_Inv_CurSlotNum();
	MC_Inv_GetSlot( n, &slot );

	if ( !s_mcinv.itemsTab ) {
		UI_DrawString( 40, 256, "SHAPE", UI_LEFT | UI_SMALLFONT, color_yellow );
		UI_DrawString( 40, 322, "SIZE", UI_LEFT | UI_SMALLFONT, color_yellow );
		for ( i = 0 ; i < 3 ; i++ ) {
			UI_DrawString( 150 + i * 170, 318, axes[i], UI_CENTER | UI_SMALLFONT, menu_text_color );
			UI_DrawString( 150 + i * 170, 336, slot.type == MC_SLOT_BLOCK ? va( "%i", slot.size[i] ) : "-",
				UI_CENTER | UI_SMALLFONT, color_white );
		}
	}

	Menu_Draw( &s_mcinv.menu );

	// name of what's under the cursor, else of the selected slot
	label[0] = 0;
	item = Menu_ItemAtCursor( &s_mcinv.menu );
	if ( item && item->id >= ID_INV_TEX && item->id < ID_INV_TEX + mcNumTextures ) {
		Q_strncpyz( label, mcTextures[item->id - ID_INV_TEX].label, sizeof( label ) );
	} else if ( item && item->id >= ID_INV_ITEM && item->id <= ID_INV_ITEM + MAX_INV_ITEMS ) {
		i = item->id - ID_INV_ITEM;
		Q_strncpyz( label, i >= s_mcinv.numItems ? "Spawn point (players start here)"
			: bg_itemlist[s_mcinv.itemNums[i]].pickup_name, sizeof( label ) );
	}
	if ( !label[0] ) {
		BG_MC_SlotLabel( &slot, label, sizeof( label ) );
		Q_strncpyz( label, va( "Slot %i: %s", n, label ), sizeof( label ) );
	}
	UI_DrawString( 320, INV_SLOT_Y - 20, label, UI_CENTER | UI_SMALLFONT, color_white );
	UI_DrawString( 320, 462, "Pick a slot below, then click what to put in it.  E or Esc: close",
		UI_CENTER | UI_SMALLFONT, menu_dim_color );
}

static sfxHandle_t MC_Inv_Key( int key ) {
	if ( key == 'e' || key == 'E' || key == K_ESCAPE || key == K_MOUSE2 ) {
		UI_PopMenu();
		return menu_out_sound;
	}
	if ( key >= '1' && key <= '9' ) {
		trap_Cvar_Set( "mc_cur", va( "%i", key - '0' ) );
		MC_Inv_Sync();
		return menu_move_sound;
	}
	return Menu_DefaultKey( &s_mcinv.menu, key );
}

// a shape button: small text in a box
static void MC_Inv_DrawShape( void *self ) {
	menubitmap_s	*b = (menubitmap_s *)self;
	int				i = b->generic.id - ID_INV_SHAPE;
	qboolean		focus = ( Menu_ItemAtCursor( b->generic.parent ) == b );
	static vec4_t	bg = { 0.15f, 0.05f, 0.05f, 0.8f };
	static vec4_t	bgFocus = { 0.5f, 0.12f, 0.08f, 0.9f };

	UI_FillRect( b->generic.x, b->generic.y, b->width, b->height, focus ? bgFocus : bg );
	UI_DrawRect( b->generic.x, b->generic.y, b->width, b->height, focus ? color_yellow : color_red );
	UI_DrawString( b->generic.x + b->width / 2, b->generic.y + 1, mcShapes[i].label,
		UI_CENTER | UI_SMALLFONT, focus ? color_yellow : color_white );
}

static void MC_Inv_Tile( menubitmap_s *b, int id, int x, int y, void (*draw)( void * ) ) {
	b->generic.type = MTYPE_BITMAP;
	b->generic.flags = QMF_LEFT_JUSTIFY | QMF_SILENT;
	b->generic.id = id;
	b->generic.callback = MC_Inv_Event;
	b->generic.ownerdraw = draw;
	b->generic.x = x;
	b->generic.y = y;
	b->width = INV_TILE;
	b->height = INV_TILE;
}

static void MC_Inv_Text( menutext_s *t, int id, int x, int y, const char *s ) {
	t->generic.type = MTYPE_PTEXT;
	t->generic.flags = QMF_CENTER_JUSTIFY | QMF_PULSEIFFOCUS;
	t->generic.id = id;
	t->generic.callback = MC_Inv_Event;
	t->generic.x = x;
	t->generic.y = y;
	t->string = (char *)s;
	t->color = color_red;
	t->style = UI_CENTER | UI_SMALLFONT;
}

void UI_MCInventoryMenu( void ) {
	int		i, n, x, y;
	uiClientState_t	cs;

	trap_GetClientState( &cs );
	if ( cs.connState != CA_ACTIVE ) {
		return;
	}

	memset( &s_mcinv, 0, sizeof( s_mcinv ) );
	s_mcinv.menu.fullscreen = qfalse;
	s_mcinv.menu.wrapAround = qtrue;
	s_mcinv.menu.draw = MC_Inv_Draw;
	s_mcinv.menu.key = MC_Inv_Key;

	for ( i = 0 ; i < mcNumTextures ; i++ ) {
		s_mcinv.texShaders[i] = trap_R_RegisterShaderNoMip( mcTextures[i].shader );
	}

	MC_Inv_Text( &s_mcinv.tabBlocks, ID_INV_TABBLOCKS, 240, 36, "BLOCKS" );
	MC_Inv_Text( &s_mcinv.tabItems, ID_INV_TABITEMS, 400, 36, "ITEMS" );
	Menu_AddItem( &s_mcinv.menu, &s_mcinv.tabBlocks );
	Menu_AddItem( &s_mcinv.menu, &s_mcinv.tabItems );

	// blocks tab: textures
	for ( i = 0 ; i < mcNumTextures ; i++ ) {
		x = INV_TEX_X + ( i % INV_TEX_COLS ) * ( INV_TILE + INV_GAP );
		y = INV_TEX_Y + ( i / INV_TEX_COLS ) * ( INV_TILE + INV_GAP );
		MC_Inv_Tile( &s_mcinv.tex[i], ID_INV_TEX + i, x, y, MC_Inv_DrawTex );
		Menu_AddItem( &s_mcinv.menu, &s_mcinv.tex[i] );
	}
	// shapes, rows of 6
	for ( i = 0 ; i < mcNumShapes ; i++ ) {
		MC_Inv_Tile( &s_mcinv.shapes[i], ID_INV_SHAPE + i, 96 + ( i % 6 ) * 90, 250 + ( i / 6 ) * 22, MC_Inv_DrawShape );
		s_mcinv.shapes[i].width = 86;
		s_mcinv.shapes[i].height = 18;
		Menu_AddItem( &s_mcinv.menu, &s_mcinv.shapes[i] );
	}
	// sizes: - and + for each axis
	for ( i = 0 ; i < 6 ; i++ ) {
		MC_Inv_Text( &s_mcinv.size[i], ID_INV_SIZE + i, 150 + ( i / 2 ) * 170 + ( ( i & 1 ) ? 40 : -40 ), 332,
			( i & 1 ) ? "+" : "-" );
		Menu_AddItem( &s_mcinv.menu, &s_mcinv.size[i] );
	}
	// block type
	for ( i = 0 ; i < MC_NUM_KINDS ; i++ ) {
		s_mcinv.kindNames[i] = mcKinds[i].label;
	}
	s_mcinv.kindNames[MC_NUM_KINDS] = NULL;
	s_mcinv.kind.generic.type = MTYPE_SPINCONTROL;
	s_mcinv.kind.generic.name = "Type:";
	s_mcinv.kind.generic.flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT;
	s_mcinv.kind.generic.id = ID_INV_KIND;
	s_mcinv.kind.generic.callback = MC_Inv_Event;
	s_mcinv.kind.generic.x = 300;
	s_mcinv.kind.generic.y = 358;
	s_mcinv.kind.itemnames = s_mcinv.kindNames;
	Menu_AddItem( &s_mcinv.menu, &s_mcinv.kind );

	// items tab: every placeable item, then the spawn point
	n = 0;
	for ( i = 0 ; mcPaletteItems[i] && n < MAX_INV_ITEMS ; i++ ) {
		s_mcinv.itemNums[n] = BG_MC_ItemForClassname( mcPaletteItems[i] );
		if ( s_mcinv.itemNums[n] ) {
			n++;
		}
	}
	s_mcinv.numItems = n;
	for ( i = 0 ; i <= n ; i++ ) {
		x = INV_ITEM_X + ( i % INV_ITEM_COLS ) * ( INV_TILE + INV_GAP );
		y = INV_TEX_Y + ( i / INV_ITEM_COLS ) * ( INV_TILE + INV_GAP );
		MC_Inv_Tile( &s_mcinv.items[i], ID_INV_ITEM + i, x, y, MC_Inv_DrawItem );
		Menu_AddItem( &s_mcinv.menu, &s_mcinv.items[i] );
	}

	// hotbar
	x = 320 - ( MC_NUM_SLOTS * ( INV_TILE + 4 ) - 4 ) / 2;
	for ( i = 0 ; i < MC_NUM_SLOTS ; i++ ) {
		MC_Inv_Tile( &s_mcinv.slots[i], ID_INV_SLOT + i, x + i * ( INV_TILE + 4 ), INV_SLOT_Y, MC_Inv_DrawSlot );
		Menu_AddItem( &s_mcinv.menu, &s_mcinv.slots[i] );
	}

	MC_Inv_Text( &s_mcinv.clear, ID_INV_CLEAR, 70, INV_SLOT_Y + 12, "CLEAR" );
	MC_Inv_Text( &s_mcinv.done, ID_INV_DONE, 580, INV_SLOT_Y + 12, "DONE" );
	Menu_AddItem( &s_mcinv.menu, &s_mcinv.clear );
	Menu_AddItem( &s_mcinv.menu, &s_mcinv.done );

	MC_Inv_ShowTab( qfalse );
	MC_Inv_Sync();

	trap_Key_SetCatcher( KEYCATCH_UI );
	uis.menusp = 0;
	UI_PushMenu( &s_mcinv.menu );
	Menu_SetCursorToItem( &s_mcinv.menu, &s_mcinv.slots[MC_Inv_CurSlotNum() - 1] );
}
