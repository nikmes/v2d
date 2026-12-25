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

static int nearf(float a, float b)
{
    float d = a - b;
    if (d < 0) d = -d;
    return d < 1e-4f;
}

int main(void)
{
    CHECK(Clamp(5.0f, 0.0f, 10.0f) == 5.0f);
    CHECK(Clamp(-1.0f, 0.0f, 10.0f) == 0.0f);
    CHECK(Clamp(11.0f, 0.0f, 10.0f) == 10.0f);
    CHECK(Lerp(10.0f, 20.0f, 0.25f) == 12.5f);

    Vector2 a = { 3.0f, 4.0f };
    Vector2 b = { 1.0f, 2.0f };
    Vector2 sum = Vector2Add(a, b);
    CHECK(sum.x == 4.0f && sum.y == 6.0f);
    Vector2 sub = Vector2Subtract(a, b);
    CHECK(sub.x == 2.0f && sub.y == 2.0f);
    CHECK(nearf(Vector2Length(a), 5.0f));
    CHECK(Vector2LengthSqr(a) == 25.0f);
    CHECK(Vector2DotProduct(a, b) == 11.0f);
    CHECK(nearf(Vector2Distance(a, b), sqrtf(8.0f)));
    Vector2 sc = Vector2Scale(a, 2.0f);
    CHECK(sc.x == 6.0f && sc.y == 8.0f);
    Vector2 norm = Vector2Normalize(a);
    CHECK(nearf(norm.x, 0.6f) && nearf(norm.y, 0.8f));
    Vector2 rot = Vector2Rotate((Vector2){ 1.0f, 0.0f }, PI * 0.5f);
    CHECK(nearf(rot.x, 0.0f) && nearf(rot.y, 1.0f));
    Vector2 lerp = Vector2Lerp(a, b, 0.5f);
    CHECK(lerp.x == 2.0f && lerp.y == 3.0f);
    Vector2 mn = Vector2Min(a, b);
    CHECK(mn.x == 1.0f && mn.y == 2.0f);
    Vector2 mx = Vector2Max(a, b);
    CHECK(mx.x == 3.0f && mx.y == 4.0f);
    Vector2 neg = Vector2Negate(a);
    CHECK(neg.x == -3.0f && neg.y == -4.0f);
    Vector2 div = Vector2Divide((Vector2){ 6.0f, 8.0f }, (Vector2){ 2.0f, 4.0f });
    CHECK(div.x == 3.0f && div.y == 2.0f);
    Vector2 mul = Vector2Multiply((Vector2){ 2.0f, 3.0f }, (Vector2){ 4.0f, 5.0f });
    CHECK(mul.x == 8.0f && mul.y == 15.0f);
    Vector2 inv = Vector2Invert((Vector2){ 2.0f, 4.0f });
    CHECK(inv.x == 0.5f && inv.y == 0.25f);
    Vector2 moved = Vector2MoveTowards((Vector2){ 0.0f, 0.0f }, (Vector2){ 10.0f, 0.0f }, 2.0f);
    CHECK(nearf(moved.x, 2.0f) && nearf(moved.y, 0.0f));
    Vector2 moved2 = Vector2MoveTowards((Vector2){ 0.0f, 0.0f }, (Vector2){ 1.0f, 0.0f }, 2.0f);
    CHECK(moved2.x == 1.0f && moved2.y == 0.0f);

    Color c = { 230, 41, 55, 255 };
    Color f = Fade(c, 0.5f);
    CHECK(f.r == 230 && f.g == 41 && f.b == 55 && f.a == 127);
    Color fa = ColorAlpha(c, 2.0f);
    CHECK(fa.a == 255);
    Color fa0 = ColorAlpha(c, -1.0f);
    CHECK(fa0.a == 0);

    Color br = ColorBrightness((Color){ 100, 150, 200, 255 }, 0.5f);
    CHECK(br.r == 177 && br.g == 202 && br.b == 227 && br.a == 255);
    Color brn = ColorBrightness((Color){ 200, 100, 0, 255 }, -0.5f);
    CHECK(brn.r == 100 && brn.g == 50 && brn.b == 0);

    Color red = ColorFromHSV(0.0f, 1.0f, 1.0f);
    CHECK(red.r == 255 && red.g == 0 && red.b == 0 && red.a == 255);
    Color green = ColorFromHSV(120.0f, 1.0f, 1.0f);
    CHECK(green.r == 0 && green.g == 255 && green.b == 0);
    Color blue = ColorFromHSV(240.0f, 1.0f, 1.0f);
    CHECK(blue.r == 0 && blue.g == 0 && blue.b == 255);
    Color white = ColorFromHSV(0.0f, 0.0f, 1.0f);
    CHECK(white.r == 255 && white.g == 255 && white.b == 255);

    Vector3 hsv = ColorToHSV((Color){ 255, 0, 0, 255 });
    CHECK(nearf(hsv.x, 0.0f) && nearf(hsv.y, 1.0f) && nearf(hsv.z, 1.0f));
    Vector3 hsv2 = ColorToHSV(ColorFromHSV(90.0f, 0.5f, 0.8f));
    CHECK(nearf(hsv2.x, 90.0f) && nearf(hsv2.y, 0.5f) && nearf(hsv2.z, 0.8f));

    /* raylib 6.2 truncates HSV channels (no rounding); black maps to hue 0. */
    Color hsvc = ColorFromHSV(30.0f, 0.3f, 0.7f);
    CHECK(hsvc.r == 178 && hsvc.g == 151 && hsvc.b == 124 && hsvc.a == 255);
    Vector3 black = ColorToHSV((Color){ 0, 0, 0, 255 });
    CHECK(black.x == 0.0f && black.y == 0.0f && black.z == 0.0f);

    if (s_failures) {
        fprintf(stderr, "test_math_color: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_math_color: ok\n");
    return 0;
}
