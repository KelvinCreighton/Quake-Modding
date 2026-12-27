// broadside: what cg_ships.c, cg_deck.c and cg_kraken.c share
#include "cg_local.h"

#define MODEL( n )		trap_R_RegisterModel( "models/broadside/" n ".md3" )
#define SHADER( n )		trap_R_RegisterShader( "broadside/" n )
#define SOUND( n )		trap_S_RegisterSound( "sound/broadside/" n ".wav", qfalse )

void		Colour( byte *c, float r, float g, float b, float a );
void		Sprite( qhandle_t shader, const vec3_t at, float radius, float turn, float r, float g, float b, float a );
void		Quad( qhandle_t shader, const vec3_t a, const vec3_t b, const vec3_t c, const vec3_t d, float s1, float s2, const byte *near, const byte *far );
void		Line( qhandle_t shader, const vec3_t a, const vec3_t b, float wide, float s1, float s2, const byte *ca, const byte *cb );
void		Rope( const vec3_t a, const vec3_t b, float sag, float wide );
void		Model( qhandle_t model, const vec3_t at, const vec3_t angles, float scale );
void		Puff( qhandle_t shader, const vec3_t at, const vec3_t vel, float radius, float r, float g, float b, float a, int msec );
void		Junk( qhandle_t model, const vec3_t at, const vec3_t dir, float speed, float scale, int msec );
void		Boom( vec3_t at, vec3_t dir, float size, float dark, int planks );
void		Splash( const vec3_t at, float size );
void		OnShip( int ship, float x, float y, float z, vec3_t out );
// cg_deck.c
void		CG_DeckRegister( void );
qboolean	CG_DeckEvent( centity_t *cent, int event, vec3_t position );
void		CG_AddSkeletons( void );
void		CG_DrawDeck( void );
// cg_ghosts.c
void		CG_GhostsRegister( void );
qboolean	CG_GhostEvent( centity_t *cent, int event, vec3_t position );
void		CG_BoardersRegister( void );
qboolean	CG_BoardEvent( centity_t *cent, int event, vec3_t position );
void		CG_AddBoarders( void );
// cg_crows.c
void		CG_CrowsRegister( void );
qboolean	CG_CrowEvent( centity_t *cent, int event, vec3_t position );
// cg_trident.c
void		CG_TridentRegister( void );
qboolean	CG_TridentEvent( centity_t *cent, int event, vec3_t position );
void		CG_AddBolts( void );
// cg_cave.c
void		CG_CaveRegister( void );
qboolean	CG_CaveEvent( centity_t *cent, int event, vec3_t position );
qboolean	CG_CaveMissile( centity_t *cent );
qboolean	CG_CaveSound( void );
void		CG_SkullEyes( const vec3_t at, float size );
void		CG_Dimmed( byte *rgba );
void		CG_Icicle( centity_t *cent );
// cg_shore.c
void		CG_ShoreRegister( void );
void		CG_ShoreGunRegister( weaponInfo_t *w, int weaponNum );
void		CG_AddShore( void );
void		CG_AddWhips( void );
float		CG_Storm( void );
qboolean	CG_StormSound( void );
qboolean	CG_ShoreMissile( centity_t *cent );
qboolean	CG_ShoreEvent( centity_t *cent, int event, vec3_t position );
void		CG_PieceFlies( qhandle_t model, const vec3_t org );
void		CG_ShipHand( int clientNum, vec3_t out );
void		CG_BigBolt( const vec3_t from, const vec3_t to, float wide, float f, int seed );
void		CG_KrakenArm( vec3_t *at, int num, float thick, const vec3_t light );
// cg_mire.c
void		CG_MireRegister( void );
void		CG_MireGunRegister( weaponInfo_t *w, int weaponNum );
float		CG_Mire( void );
qboolean	CG_MireSound( void );
void		CG_HutIs( int num );
qboolean	CG_HutWalks( const entityState_t *es );
void		CG_NeedleHand( const playerState_t *ps, refEntity_t *hand, float f );
void		CG_DrawMire( void );
qboolean	CG_MireMissile( centity_t *cent );
qboolean	CG_MireEvent( centity_t *cent, int event, vec3_t position );
void		CG_AddMire( void );
// cg_kraken.c
void		CG_StartShake( float how );
void		CG_KrakenRegister( void );
qboolean	CG_KrakenEvent( centity_t *cent, int event, vec3_t position );
void		CG_KrakenBlood( const vec3_t at, int num );
void		CG_AddKraken( void );
