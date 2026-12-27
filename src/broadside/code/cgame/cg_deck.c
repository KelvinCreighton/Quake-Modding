/*
broadside: what lies on the decks: barrels and crates, powder, the treasure map.

What the server does: game/g_deck.c
*/
#include "cg_ships.h"
#include "../client/keycodes.h"

static struct {
	qhandle_t	skeleton[3], box[3], plank, splinter;
	qhandle_t	glow, puff, powder, cross, parchment, landmap[LANDS], dot;
	sfxHandle_t	smash, burn, treasure;
} dk;

static vec3_t	crossAt;
static int		crossTime;		// when we heard of it last

void CG_DeckRegister( void ) {
	dk.box[BREAK_BARREL] = MODEL( "barrel" );
	dk.box[BREAK_CRATE] = MODEL( "crate" );
	dk.box[BREAK_RED] = MODEL( "redbarrel" );
	dk.skeleton[0] = MODEL( "skeleton1" );
	dk.skeleton[1] = MODEL( "skeleton2" );
	dk.skeleton[2] = MODEL( "skeleton3" );
	dk.plank = MODEL( "plank" );
	dk.splinter = MODEL( "splinter" );
	dk.glow = SHADER( "glow" );
	dk.puff = SHADER( "puff" );
	dk.powder = SHADER( "powder" );
	dk.cross = SHADER( "cross" );
	dk.parchment = trap_R_RegisterShaderNoMip( "broadside/parchment" );
	dk.landmap[0] = trap_R_RegisterShaderNoMip( "broadside/islemap" );
	dk.landmap[LAND_CAVE] = trap_R_RegisterShaderNoMip( "broadside/cavemap" );
	dk.landmap[LAND_MIRE] = trap_R_RegisterShaderNoMip( "broadside/miremap" );
	dk.landmap[LAND_SHORE] = trap_R_RegisterShaderNoMip( "broadside/shoremap" );
	dk.dot = trap_R_RegisterShaderNoMip( "broadside/dot" );
	dk.smash = SOUND( "smash" );
	dk.burn = SOUND( "burn" );
	dk.treasure = SOUND( "treasure" );
	crossTime = -10000;
}

void CG_Breakable( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;

	if ( es->generic1 == BREAK_SPIKE ) {
		CG_Icicle( cent );
		return;
	}
	if ( es->frame || es->generic1 > BREAK_RED ) {
		return;
	}
	Model( dk.box[es->generic1], cent->lerpOrigin, cent->lerpAngles, 1 );
}

// who's been in the brig for a while
void CG_AddSkeletons( void ) {
	static const struct {
		float	x, y, yaw;
	} sits[3] = { { -202, -908, 0 }, { -84, -1011, 8 }, { 28, -1046, 90 } };		// (on a ship)
	int		ship = BG_ShipAt( cg.refdef.vieworg, 0 ), i;
	vec3_t	at, angles;

	if ( ship < 0 || bg_ships[ship].state == SHIP_LOST || cg.refdef.vieworg[2] - bg_ships[ship].org[2] > SHIP_MAIN ) {
		return;
	}
	for ( i = 0 ; i < 3 ; i++ ) {
		OnShip( ship, sits[i].x, sits[i].y, SHIP_GUN, at );
		if ( Distance( at, cg.refdef.vieworg ) > 1100 ) {
			continue;
		}
		VectorSet( angles, 0, ship ? 180 - sits[i].yaw : sits[i].yaw, 0 );
		Model( dk.skeleton[i], at, angles, 1.15f );
	}
}

void CG_Powder( centity_t *cent ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			a, b, d, side, p[4], v;
	byte			c[4];
	int				i, age = cg.time - es->time2;
	float			f;

	VectorCopy( cent->lerpOrigin, a );
	VectorAdd( a, es->origin2, b );
	VectorSubtract( b, a, d );
	VectorSet( side, -d[1], d[0], 0 );
	if ( !VectorNormalize( side ) ) {
		VectorSet( side, 1, 0, 0 );
		b[1] += 12;
	}
	a[2] += 0.6f;
	b[2] += 0.6f;
	VectorMA( a, 9, side, p[0] );
	VectorMA( b, 9, side, p[1] );
	VectorMA( b, -9, side, p[2] );
	VectorMA( a, -9, side, p[3] );
	if ( es->time2 ) {
		Colour( c, 0.25f, 0.2f, 0.2f, 0.5f );
	} else {
		Colour( c, 1, 1, 1, 1 );
	}
	Quad( dk.powder, p[0], p[1], p[2], p[3], 0, 1, c, c );
	if ( !es->time2 || age < 0 || age > POWDER_BURNS + 100 ) {
		return;
	}
	f = ( POWDER_BURNS + 100 - age ) / 700.0f;		// it burns down at the end
	f = f > 1 ? 1 : f;
	for ( i = 0 ; i < 5 ; i++ ) {
		VectorSubtract( b, a, d );
		VectorMA( a, i / 4.0f, d, v );
		v[2] += 5 + random() * 15 * f;
		Sprite( dk.glow, v, ( 9 + random() * 14 ) * ( 0.4f + 0.6f * f ), rand() % 360, 1, 0.45f + 0.35f * random(), 0.15f, 1 );
	}
	trap_R_AddLightToScene( a, ( 130 + rand() % 60 ) * f, 1, 0.55f, 0.2f );
	trap_S_AddLoopingSound( es->number, cent->lerpOrigin, vec3_origin, dk.burn );
	if ( cg.time - cent->miscTime > 90 ) {
		cent->miscTime = cg.time;
		VectorSet( v, crandom() * 14, crandom() * 14, 40 );
		a[2] += 10;
		Puff( dk.puff, a, v, 10, 0.75f, 0.73f, 0.7f, 0.5f, 1000 );
	}
}

// the map itself, on the deck, shines a little
void CG_MapLies( centity_t *cent ) {
	vec3_t	at, up;
	byte	a[4], b[4];
	float	f = 0.55f + 0.2f * sin( cg.time * 0.003f );

	VectorCopy( cent->lerpOrigin, at );
	Sprite( dk.glow, at, 60, 0, f, 0.75f * f, 0.25f * f, 1 );
	VectorCopy( at, up );
	up[2] += 420;		// (you see it from anywhere on deck)
	Colour( a, 1.2f * f, 0.85f * f, 0.25f * f, 1 );
	Colour( b, 0, 0, 0, 1 );
	Line( dk.glow, at, up, 20, 0.5f, 0.5f, a, b );
	trap_R_AddLightToScene( at, 170, 1, 0.75f, 0.3f );
}

// the X. Only you know of it, and only with the map in your hands
void CG_Treasure( centity_t *cent ) {
	vec3_t	p[4], at, up;
	byte	c[4], d[4];
	int		i;
	float	r = 36, f;

	VectorCopy( cent->lerpOrigin, crossAt );
	crossTime = cg.time;
	if ( cg.predictedPlayerState.weapon != WP_MAP ) {
		return;
	}
	f = 0.8f + 0.2f * sin( cg.time * 0.006f );
	for ( i = 0 ; i < 4 ; i++ ) {
		VectorSet( p[i], crossAt[0] + ( i == 0 || i == 3 ? -r : r ), crossAt[1] + ( i < 2 ? -r : r ), crossAt[2] + 1 );
	}
	Colour( c, 1, 1, 1, f );
	Quad( dk.cross, p[0], p[1], p[2], p[3], 0, 1, c, c );
	VectorCopy( crossAt, at );
	VectorCopy( crossAt, up );
	up[2] += 90;
	Colour( c, 0.9f * f, 0.12f * f, 0.05f * f, 1 );
	Colour( d, 0, 0, 0, 1 );
	Line( dk.glow, at, up, 20, 0.5f, 0.5f, c, d );
	trap_R_AddLightToScene( up, 160, 1, 0.3f, 0.1f );
}

qboolean CG_DeckEvent( centity_t *cent, int event, vec3_t position ) {
	entityState_t	*es = &cent->currentState;
	vec3_t			at, dir, v;
	int				i;

	VectorSet( dir, 0, 0, 1 );
	VectorCopy( position, at );
	switch ( event ) {
	case EV_BREAK:
		at[2] += 18;
		for ( i = 0 ; i < 11 ; i++ ) {
			VectorSet( v, position[0] + crandom() * 12, position[1] + crandom() * 12, position[2] + 6 + rand() % 30 );
			Junk( i % 3 ? dk.plank : dk.splinter, v, dir, 190, i % 3 ? 0.8f : 1.2f, 2600 );
		}
		for ( i = 0 ; i < 3 ; i++ ) {
			VectorSet( v, crandom() * 40, crandom() * 40, 20 );
			Puff( dk.puff, at, v, 16, 0.6f, 0.5f, 0.38f, 0.45f, 700 );
		}
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, dk.smash );
		if ( es->generic1 == BREAK_RED ) {
			Boom( at, dir, 70, 0.3f, 8 );
			trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.sfx_rockexp );
		}
		return qtrue;
	case EV_TREASURE:
		at[2] += 8;
		for ( i = 0 ; i < 16 ; i++ ) {
			Junk( i % 4 ? dk.splinter : dk.plank, at, dir, 240, 1, 2200 );
		}
		for ( i = 0 ; i < 14 ; i++ ) {
			VectorSet( v, crandom() * 90, crandom() * 90, 60 + rand() % 200 );
			Puff( dk.glow, at, v, 10, 1, 0.8f, 0.3f, 1, 900 );
		}
		trap_S_StartSound( position, ENTITYNUM_WORLD, CHAN_AUTO, dk.treasure );
		return qtrue;
	}
	return qfalse;
}

// ------------------------------------------------------------ on the screen

#define MAP_X	424
#define MAP_Y	268
#define MAP_W	208
#define MAP_H	144

// where that is on the parchment, a picture of the island (d_isle in tools/make_assets.py). Not on it: at its edge
static void OnMap( const vec3_t at, float *x, float *y ) {
	float	a = 0.5f + ( at[1] - bg_ships[2].org[1] - ISLE_Y ) / 4000, b = 0.5f + ( at[0] - bg_ships[2].org[0] ) / 2700;

	*x = MAP_X + MAP_W * ( a < 0.04f ? 0.04f : a > 0.96f ? 0.96f : a );
	*y = MAP_Y + MAP_H * ( b < 0.05f ? 0.05f : b > 0.95f ? 0.95f : b );
}

// the right mouse button, whatever it's bound to: with kegs in your hands it pours powder
void CG_PourKey( qboolean stop ) {
	static qboolean	pours;
	qboolean		want = !stop && cg.snap && !cg.demoPlayback && ( cg.snap->ps.weapon == WP_KEG || BG_HasDoll( &cg.snap->ps ) ) && cg.snap->ps.stats[STAT_HEALTH] > 0 && !( cg.snap->ps.pm_flags & PMF_FOLLOW )
						&& !trap_Key_GetCatcher() && trap_Key_IsDown( K_MOUSE2 );

	if ( !stop && cg.snap && !cg.demoPlayback && !( cg.snap->ps.pm_flags & PMF_FOLLOW ) && cg.snap->ps.stats[STAT_HEALTH] > 0
		&& cg.snap->ps.weapon == WP_KEG && cg.weaponSelect == WP_KEG && !cg.snap->ps.ammo[WP_KEG] ) {
		CG_OutOfAmmoChange();		// all poured out
	}
	if ( stop || pours != want ) {
		pours = want;
		// (and not what else it does: usually the mouse would only move you sideways)
		trap_SendConsoleCommand( want ? "+button5; -strafe; -zoom\n" : "-button5\n" );
	}
}

void CG_DrawDeck( void ) {
	vec3_t		d, me;
	float		x, y, ahead, right, len, colour[4], a, s, c;
	const char	*text;
	int			w, dist;

	CG_DrawMire();
	if ( cg.snap->ps.weapon == WP_KEG && cg.snap->ps.stats[STAT_HEALTH] > 0 && cg.time - cg.weaponSelectTime < 5000 ) {
		text = "Hold the right mouse button and walk: a trail of powder. A keg that blows up lights it";
		w = CG_DrawStrlen( text ) * 6;
		CG_DrawStringExt( 320 - w / 2, 330, text, colorYellow, qtrue, qtrue, 6, 11, 0 );
	}
	if ( cg.snap->ps.weapon == WP_KEG && cg.snap->ps.stats[STAT_HEALTH] > 0 && cg.snap->ps.ammo[WP_KEG] > 0 ) {
		// what's left in the keg in your hands
		a = 1 - cg.snap->ps.ammo[AMMO_POURED] / (float)KEG_HEAPS;
		VectorSet( colour, 0, 0, 0 );
		colour[3] = 0.5f;
		CG_FillRect( 8, 420, 92, 8, colour );
		VectorSet( colour, 1, 0.3f + 0.4f * a, 0.1f );
		colour[3] = 0.9f;
		CG_FillRect( 10, 422, 88 * a, 4, colour );
		CG_DrawStringExt( 8, 408, "Powder", colorWhite, qtrue, qtrue, 6, 10, 0 );
	}
	if ( cg.snap->ps.weapon != WP_MAP || cg.snap->ps.stats[STAT_HEALTH] <= 0 ) {
		return;
	}
	trap_R_SetColor( NULL );
	CG_DrawPic( MAP_X, MAP_Y, MAP_W, MAP_H, dk.landmap[bg_land] );
	VectorCopy( cg.predictedPlayerState.origin, me );
	if ( cg.time - crossTime > 400 ) {
		return;
	}
	// you: a dot with a nose
	OnMap( me, &x, &y );
	a = DEG2RAD( cg.predictedPlayerState.viewangles[YAW] );
	VectorSet( colour, 0.05f, 0.12f, 0.45f );
	colour[3] = 1;
	trap_R_SetColor( colour );
	CG_DrawPic( x - 4, y - 4, 8, 8, dk.dot );
	CG_DrawPic( x + sin( a ) * 6 - 2, y + cos( a ) * 6 - 2, 4, 4, dk.dot );
	CG_DrawPic( x + sin( a ) * 9 - 1.5f, y + cos( a ) * 9 - 1.5f, 3, 3, dk.dot );
	OnMap( crossAt, &x, &y );
	VectorSet( colour, 1, 1, 1 );
	colour[3] = 0.65f + 0.35f * sin( cg.time * 0.008f );
	trap_R_SetColor( colour );
	CG_DrawPic( x - 9, y - 9, 18, 18, dk.cross );
	trap_R_SetColor( NULL );

	// and in front of you: an X on it, or at the edge of the screen on that side
	VectorSubtract( crossAt, cg.refdef.vieworg, d );
	ahead = DotProduct( d, cg.refdef.viewaxis[0] );
	right = -DotProduct( d, cg.refdef.viewaxis[1] );
	len = DotProduct( d, cg.refdef.viewaxis[2] );
	s = tan( DEG2RAD( cg.refdef.fov_x * 0.5f ) );
	c = tan( DEG2RAD( cg.refdef.fov_y * 0.5f ) );
	if ( ahead > 1 && fabs( right / ahead / s ) < 0.92f && fabs( len / ahead / c ) < 0.85f ) {
		x = 320 + 320 * right / ahead / s;
		y = 240 - 240 * len / ahead / c;
	} else {
		x = right > 0 ? 612 : 28;
		y = 220;
	}
	CG_DrawPic( x - 11, y - 11, 22, 22, dk.cross );
	dist = (int)( VectorLength( d ) / 32 );
	text = va( "%i", dist );
	w = CG_DrawStrlen( text ) * 7;
	CG_DrawStringExt( x - w / 2, y + 12, text, colorWhite, qtrue, qtrue, 7, 10, 0 );

	// which way, in words
	d[2] = crossAt[2] + 24 - me[2];
	if ( bg_ships[2].state == SHIP_COMING && !BG_OnIsle( me ) ) {
		text = bg_land == LAND_CAVE ? "It's in the cave ahead" : bg_land == LAND_SHORE ? "It's on the rocky shore ahead" : bg_land == LAND_MIRE ? "It's in the swamp ahead" : "It's on the island ahead";
	} else if ( !BG_OnIsle( me ) ) {
		text = bg_land == LAND_CAVE ? "It's in the cave, on the rock" : bg_land == LAND_SHORE ? "It's on the shore" : bg_land == LAND_MIRE ? "It's in the swamp" : "It's on the island";
	} else if ( d[2] > 70 ) {
		text = "It's further up";
	} else if ( d[2] < -70 ) {
		text = "It's further down";
	} else {
		text = "It's close to this height";
	}
	w = CG_DrawStrlen( text ) * 7;
	CG_DrawStringExt( MAP_X + ( MAP_W - w ) / 2, MAP_Y - 13, text, colorYellow, qtrue, qtrue, 7, 11, 0 );
}
