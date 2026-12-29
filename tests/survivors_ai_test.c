#include "survivors_ai.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const char KIT[] =
    "{\"version\":1,\"zone\":\"test\",\"path\":{\"real\":5,\"build\":10.5},"
    "\"ids\":{\"floor\":[43,41,42,40],\"edge\":[42,41],\"steep\":42},"
    "\"groups\":{\"wall\":{\"per_m\":0.1,\"gap\":4,\"overlap\":0.58,\"turn\":10,\"band\":0,\"scale\":[1,1]},"
    "\"block\":{\"per_m\":0.3,\"gap\":3,\"overlap\":0,\"turn\":0,\"band\":1.8,\"scale\":[0.8,1.1]},"
    "\"rock\":{\"per_m\":0.8,\"gap\":2.2,\"overlap\":0,\"turn\":0,\"band\":1.5,\"scale\":[0.7,1.2]},"
    "\"pebble\":{\"per_m\":0.5,\"gap\":1.5,\"overlap\":0,\"turn\":0,\"band\":1.5,\"scale\":[1,1]},"
    "\"prop\":{\"per_m\":0.03,\"gap\":12,\"overlap\":0,\"turn\":0,\"band\":1.2,\"scale\":[1,1]},"
    "\"tree\":{\"per_m\":0.05,\"gap\":0,\"overlap\":0,\"turn\":0,\"band\":0,\"scale\":[1,1]}},"
    "\"foliage\":[{\"kind\":\"Turf\",\"per_m2\":0.05,\"band\":2.5}],"
    "\"models\":["
    "{\"name\":\"WallA\",\"group\":\"wall\",\"rises\":1,\"scatter\":1,\"count\":14,\"size\":[10,12,4],\"lo\":[-5,0,-2],\"hi\":[5,12,2],\"bottom\":-2,\"top\":10,\"tilt\":3,\"edge\":0},"
    "{\"name\":\"WallB\",\"group\":\"wall\",\"rises\":1,\"scatter\":1,\"count\":6,\"size\":[6,9,3],\"lo\":[-3,0,-1.5],\"hi\":[3,9,1.5],\"bottom\":-1,\"top\":8,\"tilt\":3,\"edge\":0},"
    "{\"name\":\"WallF\",\"group\":\"wall\",\"rises\":0,\"scatter\":1,\"count\":8,\"size\":[8,10,4],\"lo\":[-4,0,-2],\"hi\":[4,10,2],\"bottom\":-12,\"top\":-2,\"tilt\":3,\"edge\":0},"
    "{\"name\":\"Huge\",\"group\":\"wall\",\"rises\":1,\"scatter\":0,\"count\":1,\"size\":[200,90,200],\"lo\":[-100,0,-100],\"hi\":[100,90,100],\"bottom\":0,\"top\":90,\"tilt\":0,\"edge\":0},"
    "{\"name\":\"BlockA\",\"group\":\"block\",\"rises\":0,\"scatter\":1,\"count\":5,\"size\":[3,2.5,3],\"lo\":[-1.5,0,-1.5],\"hi\":[1.5,2.5,1.5],\"bottom\":-1.2,\"top\":1.3,\"tilt\":10,\"edge\":1},"
    "{\"name\":\"RockA\",\"group\":\"rock\",\"rises\":0,\"scatter\":1,\"count\":9,\"size\":[1,0.8,1],\"lo\":[-0.5,0,-0.5],\"hi\":[0.5,0.8,0.5],\"bottom\":-0.3,\"top\":0.5,\"tilt\":20,\"edge\":1},"
    "{\"name\":\"PebA\",\"group\":\"pebble\",\"rises\":0,\"scatter\":1,\"count\":9,\"size\":[0.4,0.3,0.4],\"lo\":[-0.2,0,-0.2],\"hi\":[0.2,0.3,0.2],\"bottom\":-0.1,\"top\":0.2,\"tilt\":20,\"edge\":1},"
    "{\"name\":\"PropA\",\"group\":\"prop\",\"rises\":0,\"scatter\":1,\"count\":2,\"size\":[1,1.5,1],\"lo\":[-0.5,0,-0.5],\"hi\":[0.5,1.5,0.5],\"bottom\":-0.05,\"top\":1.45,\"tilt\":0,\"edge\":1},"
    "{\"name\":\"TreeA\",\"group\":\"tree\",\"rises\":0,\"scatter\":1,\"count\":2,\"size\":[2,6,2],\"lo\":[-1,0,-1],\"hi\":[1,6,1],\"bottom\":5,\"top\":11,\"tilt\":60,\"edge\":0}]}";

static const char LAYOUT[] =
    "{\"seed\":7,\"rocks\":true,\"start\":[-60,-40],\"features\":["
    "{\"type\":\"floor\",\"name\":\"low\",\"h\":10,\"disc\":[-60,-40,25]},"
    "{\"type\":\"floor\",\"name\":\"high\",\"h\":22,\"poly\":[[40,20],[80,20],[80,60],[40,60]]},"
    "{\"type\":\"floor\",\"name\":\"shelf\",\"h\":14,\"disc\":[60,-35,15]},"
    "{\"type\":\"floor\",\"name\":\"island\",\"h\":30,\"disc\":[-60,70,12]},"
    "{\"type\":\"path\",\"name\":\"climb\",\"points\":[[-60,-40,10,12],[-36,-22,10,12],[0,10,16,12],[36,34,22,12],[60,40,22,12]],\"ragged\":1},"
    "{\"type\":\"ramp\",\"name\":\"down\",\"from\":[60,22,22],\"to\":[60,-22,14],\"width\":8},"
    "{\"type\":\"drop\",\"name\":\"pit\",\"depth\":30,\"disc\":[-100,-40,20]},"
    "{\"type\":\"landmark\",\"model\":\"Huge\",\"at\":[100,-100],\"yaw\":90,\"scale\":0.1}]}";

static int rejects(const char *json, const char *word, AiLayout *l) {
    char err[200] = "";
    const int ok = ai_layout_parse(json, strlen(json), l, err, sizeof err);
    if (ok || !strstr(err, word)) printf("  got ok=%d err=\"%s\", wanted \"%s\"\n", ok, err, word);
    return !ok && strstr(err, word) != NULL;
}

static int walks(const AiGrid *g, int c) { return g->part[c] == AI_WALK || g->part[c] == AI_RAMPED; }

int main(int argc, char **argv) {
    char path[1024], err[200] = "";
    snprintf(path, sizeof path, "%s/kit.json", argc > 1 ? argv[1] : ".");
    FILE *f = fopen(path, "wb");
    if (!f) return printf("FAIL: cannot write %s\n", path), 1;
    fwrite(KIT, 1, sizeof KIT - 1, f);
    fclose(f);

    AiKit kit;
    CHECK(ai_kit_load(path, &kit, err, sizeof err), "kit: %s", err);
    CHECK(kit.model_n == 9 && kit.foliage_n == 1 && kit.id_floor[0] == 43 && kit.path_build == 10.5f, "kit fields");
    CHECK(ai_kit_find(&kit, "RockA") && ai_kit_find(&kit, "RockA")->group == AI_ROCK && !ai_kit_find(&kit, "None"), "kit find");
    CHECK(kit.group[AI_ROCK].gap == 2.2f && kit.group[AI_BLOCK].scale[1] == 1.1f, "kit groups");

    AiLayout *l = (AiLayout *)malloc(sizeof(AiLayout)), *l2 = (AiLayout *)malloc(sizeof(AiLayout));
    CHECK(rejects("{\"start\":[0,0],\"features\":[{\"type\":\"lake\",\"name\":\"a\"}]}", "unknown type", l), "unknown type");
    CHECK(rejects("{\"start\":[0,0],\"features\":[{\"type\":\"floor\",\"name\":\"a\",\"h\":1,\"poly\":[[0,0],[200,0],[0,9]]}]}", "outside the box", l), "outside the box");
    CHECK(rejects("{\"start\":[0,0],\"features\":[{\"type\":\"floor\",\"name\":\"a\",\"disc\":[0,0,5]}]}", "number h", l), "missing number");
    CHECK(rejects("{\"start\":[0,0],\"features\":[{\"type\":\"ramp\",\"name\":\"a\",\"from\":[0,0,1],\"to\":[9,9,2]}]}", "width", l), "missing width");
    CHECK(rejects("{\"start\":[0,0],\"features\":[", "json", l), "broken json");
    CHECK(rejects("{\"start\":[0,0],\"features\":[{\"type\":\"landmark\",\"model\":\"m\",\"at\":[0,0],\"scale\":0}]}", "scale", l), "landmark scale 0");
    CHECK(rejects("{\"start\":[0,0],\"features\":[{\"type\":\"path\",\"name\":\"a\",\"points\":[[0,0,1,5],[0,9,\"x\",5]]}]}", "path point 1", l), "path point not a number");
    {
        AiBuf b = {0};
        ai_buf_printf(&b, "{\"start\":[0,0],\"features\":[{\"type\":\"floor\",\"name\":\"a\",\"h\":1,\"poly\":[");
        for (int i = 0; i <= AI_POINTS; i++) ai_buf_printf(&b, "%s[%d,%d]", i ? "," : "", i, i * i % 50);
        ai_buf_printf(&b, "]}]}");
        CHECK(rejects(b.p, "the most is", l), "too many points");
        b.n = 0;
        ai_buf_printf(&b, "{\"start\":[0,0],\"features\":[");
        for (int i = 0; i <= AI_FEATURES; i++) ai_buf_printf(&b, "%s{\"type\":\"floor\",\"name\":\"a\",\"h\":1,\"disc\":[0,0,5]}", i ? "," : "");
        ai_buf_printf(&b, "]}");
        CHECK(rejects(b.p, "the most is", l), "too many features");
        ai_buf_free(&b);
    }

    CHECK(ai_layout_parse(LAYOUT, sizeof LAYOUT - 1, l, err, sizeof err), "layout: %s", err);
    CHECK(l->n == 8 && l->seed == 7 && l->f[4].type == AI_PATH && l->f[4].point_n == 5 && l->f[7].scale == 0.1f, "layout fields");
    {
        AiBuf b = {0};
        ai_layout_json(l, &b);
        CHECK(!b.failed && ai_layout_parse(b.p, b.n, l2, err, sizeof err) && !memcmp(l, l2, sizeof *l), "layout json round trip: %s", err);
        ai_buf_free(&b);
    }

    AiGrid g;
    CHECK(ai_grid_new(&g, 250.0f, -125.0f), "grid");
    const clock_t t0 = clock();
    const int shaped = ai_layout_shape(l, &kit, -50.0f, 200.0f, &g, err, sizeof err);
    const double ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
    CHECK(shaped, "shape: %s", err);
    CHECK(ms < 1000.0, "one shape took %.0f ms", ms);
    printf("shape: %.0f ms\n", ms);

    const float step = 250.0f / AI_N;
    int seen[4] = {0, 0, 0, 0}, wrong = 0, steep = 0, bad_id = 0, falls = 0;
    for (int i = 0; i < AI_N; i++)
        for (int j = 0; j < AI_N; j++) {
            const int c = i * AI_N + j, fi = g.feature[c];
            if (fi >= 0 && fi < 4 && g.part[c] == AI_WALK) seen[fi]++, wrong += g.h[c] != l->f[fi].h;
            falls += g.part[c] == AI_FALL;
            bad_id += g.id[c * 2] == 170 || g.id[c * 2] == 174 || g.id[c * 2 + 1] == 170 || g.id[c * 2 + 1] == 174 || !g.id[c * 2];
            for (int q = 0; q < 4; q++) {
                const int ni = i + (q == 3 ? 0 : 1), nj = j + (q == 0 ? -1 : q == 1 ? 0 : 1);
                if (ni >= AI_N || nj < 0 || nj >= AI_N) continue;
                const int m = ni * AI_N + nj;
                if (walks(&g, c) && walks(&g, m)) continue;
                steep += fabsf(g.h[c] - g.h[m]) > 3.5f * step * (q == 1 || q == 3 ? 1.0f : 1.41421356f) + 0.01f;
            }
        }
    CHECK(seen[0] > 5000 && seen[1] > 5000 && seen[2] > 2000 && seen[3] > 1000, "floors painted: %d %d %d %d", seen[0], seen[1], seen[2], seen[3]);
    CHECK(!wrong, "%d floor points are not at the floor's height", wrong);
    CHECK(!steep, "%d steps over 3.5 m a metre", steep);
    CHECK(!bad_id, "%d points with a bad ground id", bad_id);
    CHECK(falls > 500, "drop points: %d", falls);
    CHECK(fabsf(ai_grid_at(&g, 60.0f, 40.0f) - 22.0f) < 0.01f && fabsf(ai_grid_at(&g, 60.0f, 0.0f) - 18.0f) < 0.3f, "heights on the floor and the ramp");
    CHECK(ai_grid_at(&g, -100.0f, -40.0f) < -5.0f, "the drop's bottom is %g", ai_grid_at(&g, -100.0f, -40.0f));
    {
        AiKit bad = kit;
        bad.id_steep = 170;
        CHECK(!ai_layout_shape(l, &bad, -50.0f, 200.0f, &g, err, sizeof err) && strstr(err, "170"), "kit id 170 is refused");
        CHECK(!ai_layout_shape(l, &kit, -50.0f, 20.0f, &g, err, sizeof err) && strstr(err, "outside"), "a floor over the top is refused");
        CHECK(ai_layout_shape(l, &kit, -50.0f, 200.0f, &g, err, sizeof err), "shape again: %s", err);
    }

    AiPlace *a = (AiPlace *)calloc(AI_PLACES, sizeof(AiPlace)), *b = (AiPlace *)calloc(AI_PLACES, sizeof(AiPlace));
    AiClump *ca = (AiClump *)calloc(4096, sizeof(AiClump)), *cb = (AiClump *)calloc(4096, sizeof(AiClump));
    const clock_t t1 = clock();
    const int wall_n = ai_walls(l, &g, &kit, a, AI_PLACES);
    int clump_n = 0, clump_n2 = 0;
    const int all_n = wall_n + ai_dress(l, &g, &kit, a, wall_n, NULL, a + wall_n, AI_PLACES - wall_n, ca, 4096, &clump_n);
    printf("walls and dress: %.0f ms, %d walls, %d dress models, %d clumps\n", 1000.0 * (double)(clock() - t1) / CLOCKS_PER_SEC, wall_n, all_n - wall_n, clump_n);
    int rise = 0, fall = 0, mark = 0, kinds[AI_GROUPS] = {0}, bad_flag = 0, in_clear = 0;
    for (int i = 0; i < all_n; i++) {
        const AiKitModel *m = ai_kit_find(&kit, a[i].name);
        if (i < wall_n) {
            rise += !strcmp(a[i].name, "WallA") || !strcmp(a[i].name, "WallB"), fall += !strcmp(a[i].name, "WallF"), mark += !strcmp(a[i].name, "Huge");
            bad_flag += a[i].owner != AI_OWNER_SHAPE || !a[i].solid || a[i].painted;
        } else {
            kinds[m->group]++;
            bad_flag += a[i].owner != AI_OWNER_DRESS || a[i].painted || (a[i].solid && m->group != AI_BLOCK);
            in_clear += hypotf(a[i].pos[0] + 60.0f, a[i].pos[2] + 40.0f) <= 5.0f;
        }
    }
    CHECK(rise > 20 && fall > 2 && mark == 1, "walls: %d rising, %d falling, %d landmarks", rise, fall, mark);
    CHECK(kinds[AI_BLOCK] > 20 && kinds[AI_ROCK] > 50 && kinds[AI_PEBBLE] > 30 && kinds[AI_PROP] > 0, "dress: %d blocks, %d rocks, %d pebbles, %d props, %d trees",
          kinds[AI_BLOCK], kinds[AI_ROCK], kinds[AI_PEBBLE], kinds[AI_PROP], kinds[AI_TREE]);
    CHECK(!bad_flag, "%d places with a wrong owner, solid or painted", bad_flag);
    CHECK(!in_clear, "%d dress models in the start's clear circle", in_clear);
    CHECK(clump_n > 20, "clumps: %d", clump_n);

    AiCheck ck;
    AiBuf report = {0};
    ai_check(l, &g, &kit, a, all_n, &ck, &report);
    CHECK(ck.unreachable == 1 && report.p && strstr(report.p, "\"unreachable\",") && strstr(report.p, "\"island\""), "the island: %d unreachable, %s", ck.unreachable, report.p ? report.p : "");
    CHECK(ck.walls_on_floor == 0, "%d walls cover a floor", ck.walls_on_floor);
    CHECK(ck.on_path == 0, "%d models on the path's middle", ck.on_path);
    CHECK(ck.floating == 0, "%d models float or are sunk: %s", ck.floating, report.p ? report.p : "");
    CHECK(ck.steps == 0 && ck.narrow == 0 && ck.models == all_n && ck.cap == AI_LIVE, "steps %d narrow %d models %d cap %d", ck.steps, ck.narrow, ck.models, ck.cap);
    {
        AiJDoc d;
        CHECK(ai_j_parse(&d, report.p, report.n, err, sizeof err) && ai_j_len(&d, ai_j_get(&d, 0, "places")) == 1, "the report is JSON with 1 place: %s", err);
        ai_j_free(&d);
    }
    ai_buf_free(&report);

    AiPlace odd[3];
    memset(odd, 0, sizeof odd);
    snprintf(odd[0].name, AI_NAME, "WallA"), odd[0].pos[0] = 72, odd[0].pos[1] = 22, odd[0].pos[2] = 52, odd[0].scale = 1;
    snprintf(odd[1].name, AI_NAME, "RockA"), odd[1].pos[0] = 0, odd[1].pos[1] = 15.7f, odd[1].pos[2] = 10, odd[1].scale = 1;
    snprintf(odd[2].name, AI_NAME, "RockA"), odd[2].pos[0] = 70, odd[2].pos[1] = 30, odd[2].pos[2] = 50, odd[2].scale = 1;
    l->f[4].pt[2][3] = 6;
    ai_check(l, &g, &kit, odd, 3, &ck, NULL);
    l->f[4].pt[2][3] = 12;
    CHECK(ck.walls_on_floor == 1 && ck.on_path == 1 && ck.floating == 1 && ck.narrow == 1, "faults put in: wall %d, path %d, floating %d, narrow %d", ck.walls_on_floor, ck.on_path, ck.floating, ck.narrow);

    CHECK(ai_layout_shape(l, &kit, -50.0f, 200.0f, &g, err, sizeof err), "shape for the second run: %s", err);
    const int wall_n2 = ai_walls(l, &g, &kit, b, AI_PLACES);
    const int all_n2 = wall_n2 + ai_dress(l, &g, &kit, b, wall_n2, NULL, b + wall_n2, AI_PLACES - wall_n2, cb, 4096, &clump_n2);
    CHECK(all_n2 == all_n && clump_n2 == clump_n && !memcmp(a, b, sizeof(AiPlace) * (size_t)all_n) && !memcmp(ca, cb, sizeof(AiClump) * (size_t)clump_n), "the same seed gives other places");
    l->seed = 8;
    const int wall_n3 = ai_walls(l, &g, &kit, b, AI_PLACES);
    CHECK(wall_n3 != wall_n || memcmp(a, b, sizeof(AiPlace) * (size_t)wall_n), "another seed gives the same walls");
    l->seed = 7;
    const float box[4] = {30.0f, 10.0f, 90.0f, 70.0f};
    const int boxed = ai_dress(l, &g, &kit, a, wall_n, box, b, AI_PLACES, cb, 4096, &clump_n2);
    int outside = 0;
    for (int i = 0; i < boxed; i++) outside += b[i].pos[0] < 30.0f || b[i].pos[0] > 90.0f || b[i].pos[2] < 10.0f || b[i].pos[2] > 70.0f;
    CHECK(boxed > 10 && boxed < all_n - wall_n && !outside, "a dress in a box: %d models, %d outside", boxed, outside);
    CHECK(ai_dress(l, &g, &kit, a, wall_n, NULL, b, 5, NULL, 0, NULL) == 5, "the dress stops at its cap");

    free(a), free(b), free(ca), free(cb), free(l), free(l2);
    ai_grid_free(&g);
    ai_kit_free(&kit);
    if (failures) return printf("%d failed\n", failures), 1;
    printf("all passed\n");
    return 0;
}
