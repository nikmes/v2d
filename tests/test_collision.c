#include <math.h>
#include <stdio.h>

#include "raylib.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

int main(void)
{
    Rectangle r1 = { 0, 0, 10, 10 };
    Rectangle r2 = { 10, 0, 10, 10 };
    Rectangle r3 = { 9, 9, 10, 10 };
    CHECK(!CheckCollisionRecs(r1, r2));
    CHECK(CheckCollisionRecs(r1, r3));
    Rectangle overlap = GetCollisionRec(r1, r3);
    CHECK(overlap.x == 9 && overlap.y == 9 && overlap.width == 1 && overlap.height == 1);
    overlap = GetCollisionRec(r1, r2);
    CHECK(overlap.width == 0 && overlap.height == 0);

    CHECK(CheckCollisionPointRec((Vector2){ 0, 0 }, r1));
    CHECK(!CheckCollisionPointRec((Vector2){ 10, 5 }, r1));
    CHECK(!CheckCollisionPointRec((Vector2){ 5, 10 }, r1));

    CHECK(CheckCollisionPointCircle((Vector2){ 3, 0 }, (Vector2){ 0, 0 }, 3.0f));
    CHECK(!CheckCollisionPointCircle((Vector2){ 3.01f, 0 }, (Vector2){ 0, 0 }, 3.0f));

    CHECK(CheckCollisionCircles((Vector2){ 0, 0 }, 5.0f, (Vector2){ 10, 0 }, 5.0f));
    CHECK(!CheckCollisionCircles((Vector2){ 0, 0 }, 5.0f, (Vector2){ 10.01f, 0 }, 5.0f));

    CHECK(CheckCollisionCircleRec((Vector2){ 1, 1 }, 2.0f, (Rectangle){ 2, 2, 10, 10 }));
    CHECK(!CheckCollisionCircleRec((Vector2){ 0, 0 }, 2.0f, (Rectangle){ 2.01f, 2.01f, 10, 10 }));
    CHECK(CheckCollisionCircleRec((Vector2){ 5, 5 }, 1.0f, (Rectangle){ 0, 0, 10, 10 }));

    Vector2 hit = { 0 };
    CHECK(CheckCollisionLines((Vector2){ 0, 0 }, (Vector2){ 10, 10 }, (Vector2){ 0, 10 },
                              (Vector2){ 10, 0 }, &hit));
    CHECK(fabsf(hit.x - 5.0f) < 1e-4f && fabsf(hit.y - 5.0f) < 1e-4f);
    CHECK(!CheckCollisionLines((Vector2){ 0, 0 }, (Vector2){ 10, 10 }, (Vector2){ 0, 1 },
                               (Vector2){ 10, 11 }, &hit));
    CHECK(!CheckCollisionLines((Vector2){ 0, 0 }, (Vector2){ 10, 10 }, (Vector2){ 0, 10 },
                               (Vector2){ 10, 20 }, &hit));

    CHECK(CheckCollisionPointLine((Vector2){ 5, 1 }, (Vector2){ 0, 0 }, (Vector2){ 10, 0 }, 2));
    CHECK(!CheckCollisionPointLine((Vector2){ 5, 3 }, (Vector2){ 0, 0 }, (Vector2){ 10, 0 }, 2));
    CHECK(!CheckCollisionPointLine((Vector2){ 11, 0 }, (Vector2){ 0, 0 }, (Vector2){ 10, 0 }, 2));

    CHECK(CheckCollisionCircleLine((Vector2){ 5, 1 }, 1.5f, (Vector2){ 0, 0 }, (Vector2){ 10, 0 }));
    CHECK(!CheckCollisionCircleLine((Vector2){ 5, 2 }, 1.5f, (Vector2){ 0, 0 }, (Vector2){ 10, 0 }));
    CHECK(CheckCollisionCircleLine((Vector2){ 0.25f, 0 }, 0.5f, (Vector2){ 0, 0 }, (Vector2){ 0, 0 }));

    CHECK(CheckCollisionPointTriangle((Vector2){ 1, 1 }, (Vector2){ 0, 0 }, (Vector2){ 4, 0 },
                                      (Vector2){ 0, 4 }));
    CHECK(!CheckCollisionPointTriangle((Vector2){ 3, 3 }, (Vector2){ 0, 0 }, (Vector2){ 4, 0 },
                                       (Vector2){ 0, 4 }));
    CHECK(!CheckCollisionPointTriangle((Vector2){ 0, 0 }, (Vector2){ 0, 0 }, (Vector2){ 4, 0 },
                                       (Vector2){ 0, 4 }));

    Vector2 poly[4] = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
    CHECK(CheckCollisionPointPoly((Vector2){ 5, 5 }, poly, 4));
    CHECK(!CheckCollisionPointPoly((Vector2){ 15, 5 }, poly, 4));
    CHECK(!CheckCollisionPointPoly((Vector2){ 5, 5 }, poly, 2));

    if (s_failures) {
        fprintf(stderr, "test_collision: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_collision: ok\n");
    return 0;
}
