// slagworks: the machines of the foundry.
//
// func_conveyor	carries whoever stands on it (PM_Conveyor in bg_pmove.c does the moving,
//					so it's predicted). "speed", "angle".
// func_press		waits, slams down, and goes up again, for ever.
// func_pour		a ladle that opens now and then, and lets molten metal down.

#include "g_local.h"

/*QUAKED func_conveyor (0 .5 .8) ?
"speed"		units per second (100)
"angle"		where to
*/
void SP_func_conveyor( gentity_t *ent ) {
	vec3_t	dir;

	trap_SetBrushModel( ent, ent->model );
	AngleVectors( ent->s.angles, dir, NULL, NULL );
	VectorClear( ent->s.angles );
	if ( !ent->speed ) {
		ent->speed = 100;
	}
	VectorCopy( ent->s.origin, ent->pos1 );
	VectorCopy( ent->pos1, ent->pos2 );
	InitMover( ent );
	ent->use = NULL;
	ent->reached = NULL;
	VectorCopy( ent->s.origin, ent->s.pos.trBase );
	VectorCopy( ent->s.origin, ent->r.currentOrigin );
	VectorClear( ent->s.pos.trDelta );
	VectorScale( dir, ent->speed, ent->s.origin2 );
	SnapVector( ent->s.origin2 );
	ent->s.generic1 = MOVER_CONVEYOR;
	trap_LinkEntity( ent );
}

// how fast does this carry you? NULL = it doesn't
const float *G_Conveyor( int entityNum ) {
	if ( entityNum < MAX_CLIENTS || entityNum >= ENTITYNUM_WORLD ) {
		return NULL;
	}
	if ( g_entities[entityNum].s.eType != ET_MOVER || g_entities[entityNum].s.generic1 != MOVER_CONVEYOR ) {
		return NULL;
	}
	return g_entities[entityNum].s.origin2;
}

/*
================
G_RideConveyor

Corpses and dropped things that lie on a belt go with it (G_RunItem calls this).
qtrue = that was it for this frame
================
*/
qboolean G_RideConveyor( gentity_t *ent ) {
	const float	*belt = G_Conveyor( ent->s.groundEntityNum );
	vec3_t		dest, below;
	trace_t		tr;
	int			mask = ent->clipmask ? ent->clipmask : ( MASK_PLAYERSOLID & ~CONTENTS_BODY );

	if ( !belt || ( ent->s.eType == ET_ITEM && !( ent->flags & FL_DROPPED_ITEM ) ) ) {
		return qfalse;		// (what the map puts on a belt stays there)
	}
	VectorMA( ent->r.currentOrigin, ( level.time - level.previousTime ) * 0.001f, belt, dest );
	trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, dest, ent->s.number, mask );
	if ( !tr.startsolid ) {
		VectorCopy( tr.endpos, ent->r.currentOrigin );
	}
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	VectorCopy( belt, ent->s.pos.trDelta );
	ent->s.pos.trTime = level.time;
	ent->s.pos.trType = tr.startsolid || tr.fraction < 1 ? TR_STATIONARY : TR_LINEAR;

	VectorCopy( ent->r.currentOrigin, below );
	below[2] -= 4;
	trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, below, ent->s.number, mask );
	if ( tr.fraction == 1 ) {
		// over the edge
		ent->s.groundEntityNum = ENTITYNUM_NONE;
		ent->s.pos.trType = TR_GRAVITY;
	} else if ( !tr.startsolid && !G_Conveyor( tr.entityNum ) ) {
		G_SetOrigin( ent, ent->r.currentOrigin );
		ent->s.groundEntityNum = tr.entityNum;
	}
	trap_LinkEntity( ent );
	G_RunThink( ent );
	return qtrue;
}

// ------------------------------------------------------------ presses

static void Press_Go( gentity_t *ent, moverState_t state, float speed ) {
	ent->s.pos.trDuration = ent->pos1[2] == ent->pos2[2] ? 1 : ( ent->pos1[2] - ent->pos2[2] ) * 1000 / speed;
	if ( ent->s.pos.trDuration < 1 ) {
		ent->s.pos.trDuration = 1;
	}
	SetMoverState( ent, state, level.time );
}

static void Press_Rise( gentity_t *ent ) {
	Press_Go( ent, MOVER_2TO1, ent->random );
}

static void Press_Drop( gentity_t *ent ) {
	Press_Go( ent, MOVER_1TO2, ent->speed );
	G_AddEvent( ent, EV_GENERAL_SOUND, ent->sound1to2 );
}

static void Press_Reached( gentity_t *ent ) {
	if ( ent->moverState == MOVER_1TO2 ) {
		SetMoverState( ent, MOVER_POS2, level.time );
		G_AddEvent( ent, EV_GENERAL_SOUND, ent->soundPos2 );
		ent->think = Press_Rise;
		ent->nextthink = level.time + 500;
	} else {
		SetMoverState( ent, MOVER_POS1, level.time );
		ent->think = Press_Drop;
		ent->nextthink = level.time + ent->wait * 1000;
	}
}

static void Press_Blocked( gentity_t *ent, gentity_t *other ) {
	if ( !other->client && !other->takedamage ) {
		if ( other->s.eType == ET_ITEM && other->item->giType == IT_TEAM ) {
			Team_DroppedFlagThink( other );
			return;
		}
		if ( other->itemAway ) {		// a magnet pulled it here
			G_ItemHome( other );
			return;
		}
		G_TempEntity( other->s.origin, EV_ITEM_POP );
		G_FreeEntity( other );
		return;
	}
	G_Damage( other, ent, ent, NULL, NULL, ent->damage, DAMAGE_NO_PROTECTION, MOD_CRUSH );
}

/*QUAKED func_press (0 .5 .8) ?
Drawn where it is when it's up.
"height"	how far it comes down (128)
"speed"		how fast (900)
"random"	and how fast up again (110)
"wait"		seconds up there (3)
"phase"		seconds before the first time
"dmg"		(1000)
*/
void SP_func_press( gentity_t *ent ) {
	float	height, phase;

	G_SpawnFloat( "height", "128", &height );
	G_SpawnFloat( "phase", "0", &phase );
	G_SpawnInt( "dmg", "1000", &ent->damage );
	if ( !ent->speed ) {
		ent->speed = 900;
	}
	if ( !ent->random ) {
		ent->random = 110;
	}
	if ( !ent->wait ) {
		ent->wait = 3;
	}
	ent->sound1to2 = G_SoundIndex( "sound/movers/doors/dr1_strt.wav" );
	ent->soundPos2 = G_SoundIndex( "sound/slagworks/slam.wav" );
	trap_SetBrushModel( ent, ent->model );
	VectorCopy( ent->s.origin, ent->pos1 );
	VectorCopy( ent->pos1, ent->pos2 );
	ent->pos2[2] -= height;
	InitMover( ent );
	ent->use = NULL;
	ent->reached = Press_Reached;
	ent->blocked = Press_Blocked;
	ent->think = Press_Drop;
	ent->nextthink = level.time + 1000 + phase * 1000;
}

// ------------------------------------------------------------ molten metal from above

#define POUR_STEP		100			// ms

/*
s.origin = where it lands, s.origin2 = radius, 0, height of the ladle. It pours from s.time
to s.time2. The flaps open POUR_WARN before that. The clients draw it all: CG_Pour
*/
static void Pour_Think( gentity_t *ent );

static void Pour_Warn( gentity_t *ent ) {
	gentity_t	*te;
	vec3_t		mid;

	ent->s.time = level.time + POUR_WARN;
	ent->s.time2 = ent->s.time + ent->random * 1000;
	VectorCopy( ent->s.origin, mid );
	mid[2] += 60;
	te = G_TempEntity( mid, EV_GENERAL_SOUND );
	te->s.eventParm = ent->sound1to2;
	ent->think = Pour_Think;
	ent->nextthink = ent->s.time;
}

static void Pour_Think( gentity_t *ent ) {
	int			i, num, list[MAX_GENTITIES];
	gentity_t	*other;
	vec3_t		lo, hi;
	float		sec, r = ent->s.origin2[0] * 0.9f;

	// the part of the way down where there's metal now
	VectorCopy( ent->s.origin, lo );
	VectorCopy( ent->s.origin, hi );
	lo[0] -= r;
	lo[1] -= r;
	hi[0] += r;
	hi[1] += r;
	sec = ( level.time - ent->s.time ) * 0.001f;
	lo[2] = ent->s.origin2[2] - POUR_FALL( sec );
	if ( lo[2] <= ent->s.origin[2] ) {
		lo[2] = ent->s.origin[2];
		ent->s.loopSound = ent->soundLoop;
	}
	hi[2] = ent->s.origin2[2];
	if ( level.time > ent->s.time2 ) {
		sec = ( level.time - ent->s.time2 ) * 0.001f;
		hi[2] -= POUR_FALL( sec );
	}
	if ( hi[2] <= ent->s.origin[2] ) {
		ent->s.loopSound = 0;
		ent->think = Pour_Warn;
		ent->nextthink = level.time + ent->wait * 1000;
		return;
	}
	num = trap_EntitiesInBox( lo, hi, list, MAX_GENTITIES );
	for ( i = 0 ; i < num ; i++ ) {
		other = &g_entities[list[i]];
		if ( other->inuse && other->takedamage && other != ent ) {
			G_Damage( other, NULL, NULL, NULL, NULL, ent->damage, 0, MOD_LAVA );
		}
	}
	ent->nextthink = level.time + POUR_STEP;
}

/*QUAKED func_pour (0 .5 .8) (-26 -26 0) (26 26 64)
Where the metal lands.
"height"	of the ladle above it
"radius"	of the stream (26)
"wait"		seconds between two (7)
"random"	seconds it lasts (2)
"phase"		seconds before the first time
"dmg"		every tenth of a second (25)
*/
void SP_func_pour( gentity_t *ent ) {
	float	phase, height, radius;

	G_SpawnFloat( "phase", "0", &phase );
	G_SpawnFloat( "height", "400", &height );
	G_SpawnFloat( "radius", "26", &radius );
	G_SpawnInt( "dmg", "25", &ent->damage );
	if ( !ent->wait ) {
		ent->wait = 7;
	}
	if ( !ent->random ) {
		ent->random = 2;
	}
	ent->sound1to2 = G_SoundIndex( "sound/slagworks/hiss.wav" );
	ent->soundLoop = G_SoundIndex( "sound/world/lava1.wav" );
	ent->s.eType = ET_POUR;
	G_SetOrigin( ent, ent->s.origin );
	VectorSet( ent->s.origin2, radius, 0, ent->s.origin[2] + height );
	VectorSet( ent->r.mins, -48, -48, 0 );
	VectorSet( ent->r.maxs, 48, 48, height );
	trap_LinkEntity( ent );
	ent->think = Pour_Warn;
	ent->nextthink = level.time + 1000 + phase * 1000;
}
