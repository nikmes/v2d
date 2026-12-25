#include "raylib.h"

#include <math.h>

float Clamp(float value, float min, float max)
{
    if (value < min) return min;
    if (value > max) return max;
    return value;
}

float Lerp(float start, float end, float amount)
{
    return start + (end - start) * amount;
}

Vector2 Vector2Add(Vector2 v1, Vector2 v2)
{
    return (Vector2){ v1.x + v2.x, v1.y + v2.y };
}

Vector2 Vector2AddValue(Vector2 v, float add)
{
    return (Vector2){ v.x + add, v.y + add };
}

Vector2 Vector2Subtract(Vector2 v1, Vector2 v2)
{
    return (Vector2){ v1.x - v2.x, v1.y - v2.y };
}

Vector2 Vector2SubtractValue(Vector2 v, float sub)
{
    return (Vector2){ v.x - sub, v.y - sub };
}

float Vector2Length(Vector2 v)
{
    return sqrtf(v.x * v.x + v.y * v.y);
}

float Vector2LengthSqr(Vector2 v)
{
    return v.x * v.x + v.y * v.y;
}

float Vector2DotProduct(Vector2 v1, Vector2 v2)
{
    return v1.x * v2.x + v1.y * v2.y;
}

float Vector2Distance(Vector2 v1, Vector2 v2)
{
    return sqrtf((v1.x - v2.x) * (v1.x - v2.x) + (v1.y - v2.y) * (v1.y - v2.y));
}

float Vector2DistanceSqr(Vector2 v1, Vector2 v2)
{
    return (v1.x - v2.x) * (v1.x - v2.x) + (v1.y - v2.y) * (v1.y - v2.y);
}

Vector2 Vector2Scale(Vector2 v, float scale)
{
    return (Vector2){ v.x * scale, v.y * scale };
}

Vector2 Vector2Multiply(Vector2 v1, Vector2 v2)
{
    return (Vector2){ v1.x * v2.x, v1.y * v2.y };
}

Vector2 Vector2Negate(Vector2 v)
{
    return (Vector2){ -v.x, -v.y };
}

Vector2 Vector2Divide(Vector2 v1, Vector2 v2)
{
    return (Vector2){ v1.x / v2.x, v1.y / v2.y };
}

Vector2 Vector2Normalize(Vector2 v)
{
    float length = Vector2Length(v);
    if (length > 0.0f) {
        return (Vector2){ v.x / length, v.y / length };
    }
    return (Vector2){ 0.0f, 0.0f };
}

Vector2 Vector2Rotate(Vector2 v, float angle)
{
    float result = cosf(angle) * v.x - sinf(angle) * v.y;
    float resultY = sinf(angle) * v.x + cosf(angle) * v.y;
    return (Vector2){ result, resultY };
}

Vector2 Vector2Lerp(Vector2 v1, Vector2 v2, float amount)
{
    return (Vector2){ v1.x + (v2.x - v1.x) * amount, v1.y + (v2.y - v1.y) * amount };
}

Vector2 Vector2Min(Vector2 v1, Vector2 v2)
{
    return (Vector2){ v1.x < v2.x ? v1.x : v2.x, v1.y < v2.y ? v1.y : v2.y };
}

Vector2 Vector2Max(Vector2 v1, Vector2 v2)
{
    return (Vector2){ v1.x > v2.x ? v1.x : v2.x, v1.y > v2.y ? v1.y : v2.y };
}

Vector2 Vector2Invert(Vector2 v)
{
    return (Vector2){ 1.0f / v.x, 1.0f / v.y };
}

Vector2 Vector2MoveTowards(Vector2 v, Vector2 target, float maxDistance)
{
    Vector2 diff = { target.x - v.x, target.y - v.y };
    float length = sqrtf(diff.x * diff.x + diff.y * diff.y);
    if (length <= maxDistance || length < 1e-6f) return target;
    return (Vector2){ v.x + diff.x / length * maxDistance, v.y + diff.y / length * maxDistance };
}
