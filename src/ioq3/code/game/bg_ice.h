// bg_ice.h -- minimods: where there is ice on the map (freeze gun)
//
// The server (you slip on it) and the players' games (they draw it) both keep this list.
// They fill it from the same shots, so it's the same everywhere without sending it.

#define ICE_SPOTS		128
#define ICE_TIME		20000	// ms ice stays after the last hit
#define ICE_MELT		4000	// the last part of that: it gets smaller
#define ICE_CREEP		1600	// ms to creep to its new size
#define ICE_FIRST		10.0f	// radius right after the hit...
#define ICE_RADIUS		46.0f	// ...and what one pellet grows to
#define ICE_MORE		4.0f	// every other pellet that hits the same patch makes it this much wider
#define ICE_MAX			108.0f
#define ICE_SAME		32.0f	// this close to the middle is the same patch
#define ICE_SLIP		0.85f	// how much of the radius is slippery (the edge has gaps)

typedef struct {
	int			hit;			// time of the last hit, 0 = unused
	int			change;			// it creeps from one size to another from here
	int			id;				// another one each time the place in the list is used
	int			entity;			// what it's on: origin is from the origin of that
	float		from, to;
	vec3_t		origin, normal;
} iceSpot_t;

extern iceSpot_t	bg_ice[ICE_SPOTS];

void		BG_IceClear( void );
int			BG_IceHit( const vec3_t origin, const vec3_t normal, int entity, int time );
float		BG_IceRadius( iceSpot_t *spot, int time );
qboolean	BG_IceUnder( const vec3_t feet, int entity, int time );
