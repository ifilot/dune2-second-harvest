// A match of Enhanced: the state of the battle and its rules. Nothing here
// knows of a screen, a sound or a mouse. Orders go in, match_tick makes the
// next state out of the last one, and the same start with the same orders
// always gives the same match: whole numbers only, one random generator of its
// own, and nothing taken from outside. ENHANCED.md, "Engine".
#pragma once
#include "rules.h"
#include <stddef.h>

// A tile number is y * width + x; NOWHERE is none.
enum { NOWHERE = -1, NOBODY = -1 };
// The sides of a map are multiples of 4, from MAP_LEAST on. There is no
// largest one; what a tile number can hold is far away.
enum { MAP_LEAST = 32 };

// Tile.mark: what a fight has left on it, only to be seen.
enum { MARK_NONE, MARK_CRATER, MARK_CRATER_LAST = 6, MARK_RUIN };

typedef struct {
    uint8_t image;  // of the group of the landscape in ICON.MAP, 0 to 80
    uint8_t ground; // Ground: follows from the image unless something is built on it
    uint8_t mark;
    int8_t owner;   // the player whose slab or wall it is, or NOBODY
    uint16_t seen;  // who has uncovered it, a bit for each player
    uint16_t watched; // who has somebody near enough now (match_watch)
    int32_t unit;   // the slot of the unit that has the tile, or NOWHERE
    int32_t building; // the slot of the building on it, or NOWHERE
} Tile;

// Names a unit for good: when another one gets its slot, that has another id.
// 0 is none. The same for buildings.
typedef uint32_t UnitId;
typedef uint32_t BuildingId;

// What somebody shoots at. The slot is where it was; the id tells whether it
// still is.
typedef enum { TARGET_NONE, TARGET_UNIT, TARGET_BUILDING, TARGET_WALL, TARGET_BLOOM, TARGET_WORM } TargetKind;
typedef struct {
    TargetKind kind;
    int32_t slot; // of a wall and a bloom the tile
    uint32_t id;
} Target;

typedef enum {
    MISSION_NONE,    // stands guard, or drives where it was sent
    MISSION_ATTACK,  // its target, wherever that goes
    MISSION_ADVANCE, // drives to its post, but stops to fight
    MISSION_DEFEND,  // after somebody who shot at it or at a building, not too far from its post
    MISSION_HUNT,    // an ornithopter finds its targets by itself, wherever its player has been
    MISSION_CAPTURE  // somebody on foot walks into an enemy building
} Mission;

// WORK_RETURN: on its way to a refinery or a repair facility; WORK_UNLOAD: in it.
// WORK_CARRIED: a carryall has it. Only harvesters harvest.
typedef enum { WORK_NONE, WORK_HARVEST, WORK_RETURN, WORK_ENTER, WORK_UNLOAD, WORK_CARRIED } Work;
enum { FULL_LOAD = 100 };
enum { ALARM_NONE, ALARM_TOLD, ALARM_FETCHED };

typedef struct {
    UnitId id; // 0: the slot is free
    UnitType type;
    int player;
    int hitpoints;
    int32_t x, y;                      // in 1/256 tile
    int32_t old_x, old_y;              // a tick before, for the picture
    uint8_t facing;                    // of 256
    uint8_t turn_from, turn_to;        // the same when it does not turn
    int32_t elapsed, duration;         // ticks, of the step or the turn under way
    int32_t tile;                      // the one it stands on or comes from
    int32_t next;                      // the one it is driving onto, or NOWHERE
    int32_t goal;                      // where it wants to go, or NOWHERE
    uint8_t *path;                     // directions, the last one first
    int32_t path_count, path_room;
    bool path_known;
    int32_t waited; // rounds in front of a tile that another unit has
    int32_t pause;  // rounds until it looks for a way again
    Work work;
    int32_t load;        // of spice, up to FULL_LOAD
    int32_t field;       // where it harvested last, or NOWHERE
    BuildingId dock;     // that it is on its way to, or in
    Mission mission;
    Target target;
    int32_t post;        // a tile, see Mission; an aircraft circles around it
    bool helps;          // defends a building, not itself
    bool wild;           // Fremen: nobody gives it orders, it hunts for its player
    bool halted;         // on its way to the post, to fight
    bool visits;         // a carryall that only brings something: it leaves the map after that
    uint8_t aim, aim_to; // of its weapon
    int32_t reload;      // ticks until the next shot
    bool second;         // that is the second of two
    UnitId crushes;      // somebody on foot on the tile it is driving onto
    int32_t deviation;   // seconds until it is its owner's again
    int home;            // who that is
    int32_t fuse;        // ticks until it blows itself up, or an aircraft comes down; or 0
    UnitId partner;      // of a carryall: whom it fetches or carries; and of that one: the carryall
    bool away;           // an ornithopter gets some distance before it comes back to its target
    uint8_t alarm;       // a harvester near a worm: ALARM_TOLD, or ALARM_FETCHED once it has called a carryall
    uint16_t warned;     // who has been told that this saboteur comes, a bit for each player
} Unit;

// What a building is at, as in Classic: its picture follows from it, and when a factory lets
// its unit out.
typedef enum { BUILDING_IDLE, BUILDING_BUSY, BUILDING_READY } BuildingState;

typedef struct {
    BuildingId id; // 0: the slot is free
    BuildingType type;
    int player;
    int hitpoints;
    int32_t tile; // the upper left one
    int level;    // upgrades that it has
    bool bare;    // not all of it stands on slabs: the desert wears it
    bool upgrading, repairing;
    int32_t upgrade; // steps done
    // What it makes: units, or buildings for a construction yard. The first of
    // the queue is in work.
    // For a starport: what is bought, the landed ones first.
    int32_t *queue;
    int32_t *prices; // of each in the queue, for a starport
    int32_t queue_count, queue_room;
    int32_t landed;  // so many of the queue of a starport
    int32_t due;     // seconds until its ship lands, or until a palace is ready; 0: none, or it is
    uint32_t landed_tick; // of the last ship; only to be seen
    bool repeat;      // what is finished goes to the end of the queue
    bool ready;       // the first is finished: waits for a place
    bool waiting;     // for credits
    int32_t progress; // in 1/256 of a step of work
    int32_t paid;     // for the first
    int32_t rest;     // of a credit, of the repair
    int32_t rally;    // where its units go, or NOWHERE
    UnitId inside;    // a harvester, who is repaired, or a new unit for which there is no way out
    int32_t pause;    // rounds until it takes more from it
    int32_t shut;     // rounds in which somebody could not get out
    BuildingState state;
    uint32_t state_tick; // since when
    uint8_t aim;      // of a turret, one of eight directions
    int32_t reload;   // ticks until it does something again
    uint16_t known;   // who has seen it, a bit for each player
    uint8_t maker;    // the House that built it: a factory makes the units of that one, whoever has it
} Building;

typedef enum { NOTICE_NONE, NOTICE_DELIVERY, NOTICE_PALACE, NOTICE_FREMEN, NOTICE_BEATEN, NOTICE_MISSILE, NOTICE_SABOTEUR } Notice;

// What a player has done so far, for the results; nothing in the match depends on it.
typedef struct {
    int32_t spice;           // credits that the harvesters have brought
    int32_t units, buildings; // of enemies that it destroyed
    int32_t units_lost, buildings_lost;
    int32_t worth;           // a hundredth of what those buildings cost, less that of the lost ones
} Tally;

typedef struct {
    House house;
    uint16_t allies; // its team, a bit for each player, its own too: they see the same and do not fight
    bool beaten;     // no building is left, but an ally has some
    int32_t credits;
    int32_t start_credits; // may be kept without storage until there is enough
    int32_t storage, power_made, power_used;
    uint32_t built; // types of buildings that it has, a bit for each
    Notice notice;    // the last one; only to be seen, too
    uint32_t notice_tick;
    int32_t hit;      // the tile where an enemy hit it last, or NOWHERE; only to be seen
    uint32_t hit_tick;
    Tally tally;
} Player;

typedef struct {
    ShotType type;
    int player;
    int32_t x, y;
    int32_t old_x, old_y; // a round of 3 ticks before, for the picture
    int32_t to_x, to_y;
    int32_t left;         // how far it was from there in the round before
    int32_t flight;       // rounds, see ShotRule
    bool fresh;           // it leaves in the next round
    int32_t power;        // hit points that it takes
    uint8_t heading, turn_to;
    Target source;
    Target at;            // an aircraft that a rocket steers after
} Shot;

// To be seen and heard; nothing in the match depends on it.
typedef struct {
    BlastKind kind;
    int32_t x, y;
    uint32_t tick; // when it began
    int player;
    int type; // of the building that a BLAST_RUBBLE was, or of the unit
} Blast;

// A sandworm, or the place of one that is still to come.
typedef struct {
    uint32_t id; // of the last one that was here
    bool there;
    int hitpoints;
    int hunger;           // so many more units, and it goes
    int32_t x, y, old_x, old_y, tile, next; // like those of a unit, but it keeps nobody from a tile
    int32_t goal;
    int32_t behind[2];    // the tiles that it was on before, for the picture
    int32_t elapsed, duration;
    int32_t rest;         // ticks until it does something, or until it comes
    int32_t patience;     // ticks that it stays without swallowing anybody
    int32_t full;         // ticks after a meal in which it goes for nobody
    UnitId prey;
} Worm;

// What there was to hear. Like a blast, nothing in the match depends on it.
typedef enum {
    NOISE_SHOT,          // type: ShotType; by: the type of the unit, or NOBODY for a building
    NOISE_BLAST,         // type: BlastKind
    NOISE_UNIT_LOST,     // type: UnitType; by: the player who did it, or NOBODY
    NOISE_BUILDING_LOST, // the same with BuildingType
    NOISE_CAPTURED,      // the same; player: who had it, by: who has it now
    NOISE_ATTACKED,      // a building is hit by an enemy
    NOISE_BUILT,         // a construction yard has finished a building
    NOISE_DEPLOYED,      // type: UnitType, out of a factory
    NOISE_REPAIRED,      // a unit, in a repair facility
    NOISE_LAUNCHED,      // the missile of a palace
    NOISE_WORM,          // a worm goes for a unit of the player
    NOISE_SET_DOWN,      // a carryall sets down what it carries
    NOISE_NOTICE         // type: Notice
} NoiseKind;
typedef struct {
    NoiseKind kind;
    int player, type, by;
    bool wild; // the unit was Fremen
    int32_t x, y; // of a shot, a blast and what is set down
    uint32_t tick;
} Noise;
enum { NOISES = 256 };

typedef struct Search Search; // path.c

typedef struct Match {
    int width, height; // in tiles
    uint32_t tick;
    uint32_t random;
    Tile *tiles;
    Unit *units; // slots; those with id 0 are free
    int unit_count, unit_room;
    uint32_t unit_number; // of the last id
    Building *buildings;  // slots, like the units
    int building_count, building_room;
    uint32_t building_number;
    Player *players;
    int player_count;
    Shot *shots; // all of them in flight
    int shot_count, shot_room;
    Blast *blasts; // the last ones first to go
    int blast_count, blast_room;
    Worm *worms; // none in a match without them
    int worm_count;
    Noise noises[NOISES]; // the last ones: number n is at n % NOISES
    uint32_t noise_count; // of all since the start
    uint32_t peace; // nobody shoots before this tick
    int32_t spice;  // layers below which new blooms come up; 0: none
    bool slabs; // there is one somewhere
    bool fog;   // nobody knows of what is on tiles that they have not seen
    bool fades; // nor of the units on those where nobody of theirs is near now
    // What starports have to sell, for all players together, and the number from
    // which their prices follow (build.c).
    int32_t stock[UNIT_TYPES];
    uint32_t market;
    int shooter;          // whose shot or saboteur does its damage at this moment; who fired it may be gone
    int decided;          // the slot at which the next round of decisions starts
    Search *search;
} Match;

enum { PLAYERS_MOST = 16 }; // the bits of Tile.seen

typedef struct {
    int width, height;
    uint32_t seed; // of the landscape
    const House *houses; // of the players
    int player_count;
    int32_t credits; // that each of them starts with
    // Tiles, one for each player, around which there is rock for a base and
    // spice within reach. NULL: the landscape is that of Classic.
    const int32_t *starts;
    uint32_t peace; // ticks from the start in which nobody shoots
    bool new_spice; // blooms come up when half of it is gone
    const int *teams;    // who has the same number is in one team; NULL: everybody alone
    const uint8_t *land; // the Ground of each tile, in place of the landscape of the seed; or NULL
} MatchSetup;

// Places for them, spread over the map.
void terrain_starts(int width, int height, int count, uint32_t seed, int32_t *tiles);
// NULL when the setup is not possible.
Match *match_new(const MatchSetup *setup);
void match_free(Match *m);
void match_tick(Match *m);
// A sum of everything that decides how the match goes on.
uint64_t match_sum(const Match *m);

// Puts a unit on the map; 0 when the tile is closed to it or taken.
UnitId match_place(Match *m, UnitType type, int player, int x, int y, uint8_t facing);
// One that is not on a tile yet: somebody carries it, or it flies.
Unit *match_unit_new(Match *m, UnitType type, int player, int tile, uint8_t facing);
void match_remove(Match *m, UnitId id);
Unit *match_unit(const Match *m, UnitId id); // or NULL

// The fog, as in Classic: a tile is covered until something of the player has been
// near enough, and uncovered for good after that. Without fog all of them are seen.
// With Match.fades units are seen only on tiles that are watched, and a building from
// the first time that somebody watches it.
bool tile_seen(const Match *m, int player, int tile);
bool tile_watched(const Match *m, int player, int tile); // without Match.fades the same
bool building_seen(const Match *m, int player, const Building *b); // a part of it at least
void match_see(Match *m, int player, int tile, int tiles_far);
void unit_sees(Match *m, const Unit *u); // from where it is
void match_watch(Match *m);              // who watches what, all of it again

typedef enum {
    ORDER_MOVE, // a harvester sent to spice harvests there, one sent to a refinery unloads
    ORDER_STOP,
    ORDER_ATTACK,
    ORDER_ADVANCE, // like ORDER_MOVE, but they stop to fight
    ORDER_DESTRUCT, // a devastator blows itself up
    ORDER_DEPLOY,  // an MCV becomes a construction yard
    ORDER_HUNT,    // only for ornithopters, see Mission
    ORDER_CAPTURE, // only for who is on foot, and only a building that can be captured
    ORDER_QUEUE,   // count more of a product
    ORDER_UNQUEUE, // or less: the last ones first; what is paid for them comes back
    ORDER_REPEAT,  // on or off
    ORDER_PLACE,   // the finished building of a construction yard
    ORDER_RALLY,   // NOWHERE: none
    ORDER_REPAIR,  // on or off
    ORDER_UPGRADE, // on or off
    ORDER_PALACE,  // its weapon; the tile is for a missile
    ORDERS
} OrderKind;
typedef struct {
    OrderKind kind;
    int player;   // who gives it: units and buildings of others are passed over
    int32_t tile; // of a movement, a rally point, a place or a missile
    const UnitId *units;
    int count; // of units or pieces
    BuildingId building;
    int product;
    bool on;
    Target target;
} Order;
void match_order(Match *m, const Order *order);

// build.c. A building without a yard that makes it: 0 when it cannot stand there.
BuildingId match_build(Match *m, BuildingType type, int player, int x, int y);
void match_demolish(Match *m, BuildingId id);
Building *match_building(const Match *m, BuildingId id); // or NULL
enum { NO_SITE = -1 };
bool building_tile_open(const Match *m, BuildingType type, int x, int y); // for a part of it
// How many of its tiles have no slab, or NO_SITE.
int building_site(const Match *m, BuildingType type, int player, int x, int y);
bool building_makes(const Match *m, const Building *b, int product);  // its house and its level allow it
bool building_offers(const Match *m, const Building *b, int product); // and the other buildings are there
bool building_can_upgrade(const Match *m, const Building *b);
int building_queued(const Building *b, int product);
int building_done(const Match *m, const Building *b); // of the first or the upgrade, of 256
int building_price(const Match *m, const Building *b, int product); // at a starport that of the minute
bool building_rallies(BuildingType type); // units come out of it
bool can_mend(const Match *m, const Unit *u, const Building *b); // it is damaged, and that repairs it
enum { SHIP_TIME = 30, STOCK_TIME = 1800, MINUTE_TICKS = 3600 }; // seconds; ticks from one more unit to the next

// From here on for the files of this folder.
_Noreturn void match_fail(const char *what); // no memory
void *match_room(void *old, size_t count, size_t size);
bool can_enter(const Match *m, UnitType type, int tile);
int tile_beside(const Match *m, int tile, int direction); // 0 north, clockwise; or NOWHERE
// The ticks that a unit needs for a step onto a tile of a kind of ground, and
// to turn by an angle of 256 at most 128. 0: closed.
int step_time(UnitType type, Ground ground, bool slanting, bool weak, int load);
int turn_time(UnitType type, int angle);
int speed_time(int speed, bool slanting); // of a step, by a speed of 256
int unit_goal_distance(const Match *m, int from, int to); // the larger difference and half the smaller

uint32_t match_random(Match *m); // 24 bits
void match_noise(Match *m, Noise noise); // now
void match_lost(Match *m, Noise noise);  // the same for a unit or a building that is lost: it is counted

void terrain_generate(Match *m, uint32_t seed, const int32_t *starts, int count); // terrain.c
// That of a map: sand, dunes, rock, mountains, spice and thick spice; the edges are made here.
void terrain_lay(Match *m, const uint8_t *land);
Ground terrain_ground(int image);
bool has_spice(const Match *m, int tile);
void terrain_less_spice(Match *m, int tile); // a step
void terrain_more_spice(Match *m, int tile, int radius);
int terrain_spice(const Match *m); // layers of it on the map
void terrain_new_bloom(Match *m);  // when there is too little spice
int32_t terrain_bloom(const Match *m, int player, int from); // the nearest one that the player has seen, or NOWHERE
enum { BLOOM_RADIUS = 5 }; // of the field that comes out of one, in tiles
enum { SPICE_TIME = 1200 };        // ticks from one to the next

// fight.c. Who is on a tile, or its wall or bloom, as something to shoot at for a player.
Target match_target(const Match *m, int player, int tile);
bool match_enemies(const Match *m, int player, int other);
bool target_open(const Match *m, int player, Target target); // it is there and no friend
bool target_known(const Match *m, int player, Target target); // and not in the fog
void unit_attack(Match *m, Unit *u, Target target);
// Somebody on foot goes into an enemy building and is used up. One that has less than
// a quarter of its hit points left is captured, a stronger one damaged.
bool building_weak(const Building *b);
bool unit_captures(const Match *m, const Unit *u, Target target); // it can go into that one
void unit_capture(Match *m, Unit *u, Target target);
void unit_peaceful(Unit *u); // forgets whom it fights
void fight_unit(Match *m, Unit *u); // a round of decisions
void fight_building(Match *m, Building *b);
void fight_tick(Match *m); // weapons turn, shots fly, foreign control wears off
void unit_kill(Match *m, Unit *u, bool crushed, int by); // by: a player, or NOBODY
void player_notice(Match *m, int player, Notice notice);
void palace_missile(Match *m, const Building *b, int32_t tile);
void palace_fremen(Match *m, const Building *b);
bool unit_armed(UnitType type); // it can be told to attack
void bloom_open(Match *m, int tile); // the unit on it is lost, and there is spice around it
void unit_recover(Match *m, Unit *u, int amount); // of its deviation
bool can_crush(const Match *m, const Unit *u, const Unit *other);
uint8_t heading_to(int32_t dx, int32_t dy);
void go_along(int heading, int way, int32_t *x, int32_t *y); // way: in 1/256 tile
Target choose_target(const Match *m, const Unit *u, int tiles); // the best one so near, or none
void target_place(const Match *m, Target target, int32_t *x, int32_t *y); // of one that is there
void fire(Match *m, Unit *u); // at its target
bool can_hit(const Match *m, UnitType type, Target target); // not everybody can shoot at aircraft
void show_blast(Match *m, BlastKind kind, int32_t x, int32_t y, int player, int type); // only to be seen and heard
enum { LOOK_TIME = 30, BLAST_TIME = 1200 }; // between two looks around; that a blast is kept

void build_power(Match *m, int player); // after a windtrap was hit
void build_captured(Match *m, Building *b, int player);
bool player_radar(const Match *m, int player); // an outpost and enough power: the small map shows all
void order_building(Match *m, const Order *order); // build.c
void order_deploy(Match *m, Unit *u);
void building_shows(const Match *m, Building *b); // at once, when somebody has come into it or left it
void build_round(Match *m); // finished units come out, harvesters are emptied
void build_work(Match *m);  // a step of production, upgrades and repair
void build_wear(Match *m);
void build_second(Match *m); // ships and palaces
void build_stock(Match *m);  // starports get something new
void market_open(Match *m, uint32_t seed);
void build_harvesters(Match *m);
enum { WORK_TIME = 30, WEAR_TIME = 10800, HARVESTER_TIME = 900 }; // ticks from one to the next

void harvest_unit(Match *m, Unit *u); // harvest.c: a harvester that stands still
void harvest_alarms(Match *m); // who has a worm near
int32_t harvest_field(const Match *m, const Unit *u); // where it goes next: not where a worm is
Building *refinery_for(const Match *m, const Unit *u); // or NULL
// The free tile around it that is the nearest to another one, or NOWHERE.
int building_exit(const Match *m, const Building *b, UnitType type, int toward, uint8_t *facing);

void move_unit(Match *m, Unit *u);        // move.c: a tick of its step or turn
void decide_unit(Match *m, Unit *u);      // what it does next
void unit_go(Match *m, Unit *u, int tile); // a new goal, or NOWHERE
bool unit_turn(Unit *u, uint8_t facing);  // true when it faces there already
void unit_step(Match *m, Unit *u, int next); // onto a tile beside it that nobody has
bool unit_inside(const Unit *u);             // it is in a building or a carryall and has no tile

// air.c. Aircraft are over a tile but do not have it.
void fly_unit(Match *m, Unit *u);         // a tick of its flight
void decide_aircraft(Match *m, Unit *u);  // what it does next
void aircraft_go(Match *m, Unit *const *units, int count, int tile, bool fights); // around a tile
Target thopter_prey(const Match *m, int player, int from); // what is best to attack for who is there
void aircraft_hit(Match *m, Unit *u, int by); // nothing is left of it: it comes down
Unit *carryall_brings(Match *m, UnitType type, const Building *b); // a new unit from the edge of the map into it
void carryall_frees(Match *m, UnitId id); // it comes for somebody in a building without a way out
bool carryall_near(const Match *m, const Unit *u); // the one that fetches it: it waits for that
bool carryall_call(Match *m, Unit *u, int32_t to); // somebody in a building goes on by air, if one is free

// worm.c
bool worm_ground(Ground ground); // where they live
void worms_begin(Match *m);      // from now on there are some
void worms_tick(Match *m);
void worm_hurt(Match *m, Worm *w, int power);
void worm_warn(Match *m, const Unit *u); // its player hears of the danger

// path.c. The way of a unit to its goal goes into its path. Units that stand
// still are in the way; near also those that move, within a few tiles.
typedef enum { PATH_FOUND, PATH_NONE, PATH_LATER } PathResult;
Search *search_new(const Match *m);
void search_free(Search *s);
void search_round(Match *m); // the work that may be done in one round of decisions
void search_ground_changed(Match *m);
PathResult path_find(Match *m, Unit *u, bool near);
// The nearest tile with spice that no unit has and no other harvester goes to.
PathResult search_spice(Match *m, const Unit *u, int from, int32_t *found);
// All tiles that a worm gets to in so many steps, the nearest first; and then, until
// the next search, the steps to one of them, or -1, and the first tile on the way there.
int search_sand(Match *m, int from, int steps);
int search_sand_tile(const Match *m, int number);
int search_sand_way(const Match *m, int tile);
int search_sand_step(const Match *m, int from, int tile);
int search_region(Match *m, UnitType type, int tile); // 0: closed; the same number: connected
int search_largest(Match *m); // the region of vehicles with the most tiles
// A place for each of the units around a tile (0 < count).
void search_places(Match *m, int tile, Unit *const *units, int count, int32_t *places);
