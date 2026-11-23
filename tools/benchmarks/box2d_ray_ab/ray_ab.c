#include "box2d/box2d.h"
#include "box2d/math_functions.h"
#include "box2d/collision.h"
#include <stdio.h>
#include <time.h>
#include <stdint.h>
static uint32_t s = 8642u;
static float rnd(void) { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(void) {
    b2WorldDef wd = b2DefaultWorldDef();
    wd.gravity = (b2Vec2){ 0.0f, -10.0f };
    b2WorldId w = b2CreateWorld(&wd);
    b2BodyDef gd = b2DefaultBodyDef();
    b2BodyId ground = b2CreateBody(w, &gd);
    b2ShapeDef sd = b2DefaultShapeDef();
    b2Polygon floor = b2MakeBox(20.0f, 1.0f);
    b2CreatePolygonShape(ground, &sd, &floor);
    b2Polygon wallL = b2MakeOffsetBox(1.0f, 20.0f, (b2Vec2){ -12.0f, 10.0f }, b2MakeRot(0));
    b2Polygon wallR = b2MakeOffsetBox(1.0f, 20.0f, (b2Vec2){ 12.0f, 10.0f }, b2MakeRot(0));
    b2CreatePolygonShape(ground, &sd, &wallL);
    b2CreatePolygonShape(ground, &sd, &wallR);
    for (int i = 0; i < 400; ++i) {
        b2BodyDef bd = b2DefaultBodyDef();
        bd.type = b2_staticBody;
        bd.position = (b2Vec2){ (rnd() - 0.5f) * 18.0f, 2.0f + (float)(i / 20) * 1.2f };
        b2BodyId b = b2CreateBody(w, &bd);
        b2ShapeDef d = b2DefaultShapeDef();
        if (i % 2) { b2Polygon box = b2MakeBox(0.4f, 0.4f); b2CreatePolygonShape(b, &d, &box); }
        else { b2Circle c = { { 0, 0 }, 0.4f }; b2CreateCircleShape(b, &d, &c); }
    }
    b2World_Step(w, 1.0f / 60.0f, 4);
    b2QueryFilter f = b2DefaultQueryFilter();
    double best = 1e30; double sum = 0;
    for (int rep = 0; rep < 200; ++rep) {
        s = 99u; sum = 0;
        double t0 = now();
        for (int i = 0; i < 1000; ++i) {
            b2Vec2 from = { (rnd() - 0.5f) * 20.0f, 30.0f };
            b2Vec2 tr = { (rnd() - 0.5f) * 12.0f, -32.0f };
            b2RayResult r = b2World_CastRayClosest(w, from, tr, f);
            if (r.hit) sum += r.fraction;
        }
        double ms = now() - t0;
        if (ms < best) best = ms;
    }
    printf("1000 ray casts: best %.4f ms (sum %.4f)\n", best, sum);
    return 0;
}
