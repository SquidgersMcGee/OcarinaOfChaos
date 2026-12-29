#pragma once
#include <stddef.h>
#include <stdint.h>

#define SVM_FLOORS 4   // floors kept a sample, highest first

typedef struct {
    int n;
    double x0, z0, step;
    float *floor;   // n * n * SVM_FLOORS, NAN where none
    float *top;     // n * n, NAN where nothing
    float *under;   // n * n: the top solid's underside (the first face down below the top), NAN where none
} SvmPlaces;

int survivors_places_dict(const char *zsdic_pack, char *msg, int msgn);
int survivors_places_bounds(const char *path, float lo[3], float hi[3]);
int survivors_places_build(const char *const *paths, int np, double x0, double z0, int n, double step, SvmPlaces *out, char *msg, int msgn);
void survivors_places_free(SvmPlaces *p);
int survivors_places_walk(const SvmPlaces *p, const float link[3], float climb, uint8_t *walk, float *floor_h, int *queue);
// kind: 1 walk (a floor at low or above), 2 nothing there, 0 else; under: the top solid's underside, -1e30 where none
void survivors_places_heights(const SvmPlaces *p, const uint8_t *walk, const float *floor_h, float low, float *h, uint8_t *kind, float *under);
