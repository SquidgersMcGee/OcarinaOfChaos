#ifndef SURVIVORS_AI_H
#define SURVIVORS_AI_H

#include <stddef.h>
#include <stdint.h>

#define AI_N 512          // points a side of the level's grid
#define AI_NAME 64
#define AI_PLACES 4096    // Matches ED_ACTORS in survivors_editor.c
#define AI_LIVE 3000      // models a level may have; past ED_LIVE (800) they show after the next load, from the level's Banc
#define AI_FEATURES 256
#define AI_POINTS 64

enum { AI_J_NULL, AI_J_BOOL, AI_J_NUM, AI_J_STR, AI_J_ARR, AI_J_OBJ };
typedef struct { int type; const char *key; const char *s; double num; int first, next; } AiJNode;
typedef struct { AiJNode *n; int count, cap; char *text; } AiJDoc;
int ai_j_parse(AiJDoc *d, const char *text, size_t len, char *err, int errn);
void ai_j_free(AiJDoc *d);
int ai_j_get(const AiJDoc *d, int obj, const char *key);   // -1: none
int ai_j_len(const AiJDoc *d, int arr);
int ai_j_at(const AiJDoc *d, int arr, int i);
double ai_j_num(const AiJDoc *d, int node, double otherwise);
const char *ai_j_str(const AiJDoc *d, int node, const char *otherwise);

typedef struct { char *p; size_t n, cap; int failed; } AiBuf;
void ai_buf_printf(AiBuf *b, const char *fmt, ...);
void ai_buf_str(AiBuf *b, const char *s);   // a JSON string, quoted and escaped
void ai_buf_free(AiBuf *b);
int survivors_request_json(AiBuf *b, float box[4]);   // the editor's Design view (survivors_sketch.inc): 0 none sent, 1 box set, 2 no ground boxed; the object left open
void survivors_sketch_inbox(AiBuf *b);   // Send to AI: once true after a press
int survivors_request_ready(void);

#define AI_EDGE 12
#define AI_MOUNT_OUT 32.0f    // metres from a floor: the rock face of the mountain side ends
#define AI_MOUNT_UNDER 7.0f   // metres the ground stays under the rock tops of that face
#define AI_ROW 8.0f           // metres from one row of cliff pieces to the next one behind it
#define AI_NO_TOP -30000
enum { AI_WALL, AI_BLOCK, AI_ROCK, AI_PEBBLE, AI_PROP, AI_TREE, AI_MASS, AI_GROUPS };
typedef struct {
    char name[AI_NAME];
    int group, rises, scatter, count;
    float size[3], lo[3], hi[3];            // metres, the model's own box
    float bottom, top, tilt, edge;          // medians where it really stands: metres against the floor, degrees, metres from the walk edge
    int relief_w, relief_d;                 // 1 m cells of its box from lo, along x and z
    int16_t *rim;                           // points on its open edges: x y z in turn, decimetres from its origin
    int rim_n;
    int16_t *under;                         // its lowest point in each cell, the same way
    int16_t *relief;                        // its highest point in each cell, decimetres over its origin; AI_NO_TOP where it has none
    float open_side, open_at;               // the share of its faces that one side lacks; that side, degrees from the model's +z toward +x
} AiKitModel;
typedef struct {
    float per_m;        // pieces a metre of floor edge
    float gap;          // metres between neighbours
    float overlap;      // fraction of a wall's width under its neighbour
    float turn;         // degrees between neighbouring walls
    float band;         // metres from the floor edge
    float scale[2];
} AiKitGroup;
typedef struct { char kind[32]; float per_m2; float band; } AiKitFoliage;
typedef struct {
    char zone[32];
    AiKitModel *models;
    int model_n;
    AiKitGroup group[AI_GROUPS];
    AiKitFoliage foliage[8];
    int foliage_n;
    float path_real, path_build;            // metres
    uint8_t id_floor[4], id_edge[2], id_steep;
    int edge_n;
    float edge_out[AI_EDGE], edge_ground[AI_EDGE], edge_top[AI_EDGE];   // metres out from a rising floor edge; the ground and the highest model there, metres over the floor
    float edge_cover;                       // the share of that ground under a model
} AiKit;
float ai_kit_edge(const AiKit *k, const float *v, float out);
float ai_kit_mount(const AiKit *k, float out);
int ai_kit_load(const char *path, AiKit *k, char *err, int errn);
void ai_kit_free(AiKit *k);
const AiKitModel *ai_kit_find(const AiKit *k, const char *name);

enum { AI_FLOOR, AI_PATH, AI_RAMP, AI_DROP, AI_LANDMARK, AI_GATE };
enum { AI_POLY, AI_DISC, AI_RING };
typedef struct {
    int type, shape, point_n, walls;        // walls: 1 the rules place them (the default), 0 none
    char name[AI_NAME], model[AI_NAME];
    float pt[AI_POINTS][4];                 // floor: x, z; path: x, z, height, width; ramp: 2 points of x, z, height
    float h, width, depth, r0, r1, yaw, scale, ragged;
    float opens;                            // gate: seconds into a 10-minute run
} AiFeature;
typedef struct {
    AiFeature f[AI_FEATURES];
    int n;
    uint32_t seed;
    float start[2];
    int slope;       // 1: "ground": "slope", the land rises with the floors and the paths cut into it
    int rocks;       // 1: "rocks": true, wall and rock models at the walk areas' edges; 0: landmarks only
    float view[2];   // the play camera's level direction, x and z, from the camera to what it shows; 0 0 when not known
    float cam[3];    // the play camera's metres up and back from Link's feet, and tan of its half height view; 0 when not known
    float density;   // dress: times the kit's models per metre (dress "density"); 0 means 1
} AiLayout;
int ai_layout_parse(const char *json, size_t len, AiLayout *l, char *err, int errn);
void ai_layout_box(float low, float period);
void ai_layout_json(const AiLayout *l, AiBuf *out);

enum { AI_ROCKY = 0, AI_WALK = 1, AI_RAMPED = 2, AI_FALL = 3 };
typedef struct {
    float period, low;                      // the box: low .. low + period in x and z; point i at low + (i + 0.5) * period / AI_N
    float *h;                               // AI_N * AI_N metres, rows z
    uint8_t *part;                          // AI_N * AI_N of AI_ROCKY ..
    int16_t *feature;                       // AI_N * AI_N: the feature under the point, -1 none
    uint8_t *id;                            // AI_N * AI_N * 2 ground ids
    uint8_t *weight;                        // AI_N * AI_N: the second id's weight, 0 .. 255
} AiGrid;
int ai_grid_new(AiGrid *g, float period, float low);
void ai_grid_free(AiGrid *g);
float ai_grid_at(const AiGrid *g, float x, float z);   // bilinear
int ai_layout_shape(const AiLayout *l, const AiKit *k, float h_lo, float h_hi, AiGrid *g, char *err, int errn);

enum { AI_OWNER_NONE, AI_OWNER_SHAPE, AI_OWNER_DRESS };
typedef struct { char name[AI_NAME]; float pos[3], rot[3], scale; uint8_t owner, solid, painted, fixed; } AiPlace;   // fixed: never listed, moved or removed
typedef struct { char kind[32]; float x, z; int count; float radius; } AiClump;
int ai_walls(const AiLayout *l, const AiGrid *g, const AiKit *k, AiPlace *out, int cap);
int ai_dress(const AiLayout *l, const AiGrid *g, const AiKit *k, const AiPlace *walls, int wall_n, const float box[4],
             AiPlace *out, int cap, AiClump *clumps, int clump_cap, int *clump_n);

typedef struct { int unreachable, steps, walls_on_floor, on_path, floating, narrow, open_sides, models, cap; } AiCheck;
void ai_check(const AiLayout *l, const AiGrid *g, const AiKit *k, const AiPlace *p, int n, AiCheck *out, AiBuf *report);

#endif
