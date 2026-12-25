#include "raylib.h"

#include <float.h>
#include <math.h>

bool CheckCollisionPointRec(Vector2 point, Rectangle rec)
{
    return (point.x >= rec.x) && (point.x < (rec.x + rec.width)) &&
           (point.y >= rec.y) && (point.y < (rec.y + rec.height));
}

bool CheckCollisionPointCircle(Vector2 point, Vector2 center, float radius)
{
    float dx = point.x - center.x;
    float dy = point.y - center.y;
    return (dx * dx + dy * dy) <= radius * radius;
}

bool CheckCollisionPointTriangle(Vector2 point, Vector2 p1, Vector2 p2, Vector2 p3)
{
    float alpha = ((p2.y - p3.y) * (point.x - p3.x) + (p3.x - p2.x) * (point.y - p3.y)) /
                  ((p2.y - p3.y) * (p1.x - p3.x) + (p3.x - p2.x) * (p1.y - p3.y));
    float beta = ((p3.y - p1.y) * (point.x - p3.x) + (p1.x - p3.x) * (point.y - p3.y)) /
                 ((p2.y - p3.y) * (p1.x - p3.x) + (p3.x - p2.x) * (p1.y - p3.y));
    float gamma = 1.0f - alpha - beta;
    return (alpha > 0.0f) && (beta > 0.0f) && (gamma > 0.0f);
}

bool CheckCollisionPointPoly(Vector2 point, const Vector2 *points, int pointCount)
{
    bool collision = false;
    if (pointCount > 2) {
        for (int i = 0, j = pointCount - 1; i < pointCount; j = i++) {
            if ((points[i].y > point.y) != (points[j].y > point.y) &&
                (point.x < (points[j].x - points[i].x) * (point.y - points[i].y) /
                                   (points[j].y - points[i].y) +
                               points[i].x)) {
                collision = !collision;
            }
        }
    }
    return collision;
}

bool CheckCollisionRecs(Rectangle rec1, Rectangle rec2)
{
    return (rec1.x < (rec2.x + rec2.width) && (rec1.x + rec1.width) > rec2.x) &&
           (rec1.y < (rec2.y + rec2.height) && (rec1.y + rec1.height) > rec2.y);
}

bool CheckCollisionCircles(Vector2 center1, float radius1, Vector2 center2, float radius2)
{
    float dx = center2.x - center1.x;
    float dy = center2.y - center1.y;
    float radiusSum = radius1 + radius2;
    return (dx * dx + dy * dy) <= (radiusSum * radiusSum);
}

bool CheckCollisionCircleRec(Vector2 center, float radius, Rectangle rec)
{
    float recCenterX = rec.x + rec.width / 2.0f;
    float recCenterY = rec.y + rec.height / 2.0f;
    float dx = fabsf(center.x - recCenterX);
    float dy = fabsf(center.y - recCenterY);

    if ((dx <= (rec.width / 2.0f + radius)) && (dy <= (rec.height / 2.0f + radius))) {
        if (dx <= (rec.width / 2.0f)) return true;
        if (dy <= (rec.height / 2.0f)) return true;
        float cornerDistanceSq = (dx - rec.width / 2.0f) * (dx - rec.width / 2.0f) +
                                 (dy - rec.height / 2.0f) * (dy - rec.height / 2.0f);
        return cornerDistanceSq <= (radius * radius);
    }
    return false;
}

bool CheckCollisionLines(Vector2 startPos1, Vector2 endPos1, Vector2 startPos2, Vector2 endPos2,
                         Vector2 *collisionPoint)
{
    float rx = endPos1.x - startPos1.x;
    float ry = endPos1.y - startPos1.y;
    float sx = endPos2.x - startPos2.x;
    float sy = endPos2.y - startPos2.y;
    float div = rx * sy - ry * sx;

    if (fabsf(div) >= FLT_EPSILON) {
        float s12x = startPos2.x - startPos1.x;
        float s12y = startPos2.y - startPos1.y;
        float t = (s12x * sy - s12y * sx) / div;
        float u = (s12x * ry - s12y * rx) / div;
        if ((0.0f <= t) && (t <= 1.0f) && (0.0f <= u) && (u <= 1.0f)) {
            if (collisionPoint) {
                collisionPoint->x = startPos1.x + t * rx;
                collisionPoint->y = startPos1.y + t * ry;
            }
            return true;
        }
    }
    return false;
}

bool CheckCollisionPointLine(Vector2 point, Vector2 p1, Vector2 p2, int threshold)
{
    float dxc = point.x - p1.x;
    float dyc = point.y - p1.y;
    float dxl = p2.x - p1.x;
    float dyl = p2.y - p1.y;
    float cross = dxc * dyl - dyc * dxl;

    if (fabsf(cross) < (threshold * fmaxf(fabsf(dxl), fabsf(dyl)))) {
        if (fabsf(dxl) >= fabsf(dyl)) {
            return (dxl > 0.0f) ? ((p1.x <= point.x) && (point.x <= p2.x))
                                : ((p2.x <= point.x) && (point.x <= p1.x));
        }
        return (dyl > 0.0f) ? ((p1.y <= point.y) && (point.y <= p2.y))
                            : ((p2.y <= point.y) && (point.y <= p1.y));
    }
    return false;
}

bool CheckCollisionCircleLine(Vector2 center, float radius, Vector2 p1, Vector2 p2)
{
    float dx = p1.x - p2.x;
    float dy = p1.y - p2.y;

    if ((fabsf(dx) + fabsf(dy)) <= FLT_EPSILON) {
        return CheckCollisionCircles(p1, 0.0f, center, radius);
    }
    float lengthSQ = dx * dx + dy * dy;
    float dotProduct = (((center.x - p1.x) * (p2.x - p1.x)) +
                        ((center.y - p1.y) * (p2.y - p1.y))) / lengthSQ;
    if (dotProduct > 1.0f) dotProduct = 1.0f;
    else if (dotProduct < 0.0f) dotProduct = 0.0f;
    float dx2 = (p1.x - (dotProduct * dx)) - center.x;
    float dy2 = (p1.y - (dotProduct * dy)) - center.y;
    return (dx2 * dx2 + dy2 * dy2) <= radius * radius;
}

Rectangle GetCollisionRec(Rectangle rec1, Rectangle rec2)
{
    Rectangle overlap = { 0 };
    float left = (rec1.x > rec2.x) ? rec1.x : rec2.x;
    float right1 = rec1.x + rec1.width;
    float right2 = rec2.x + rec2.width;
    float right = (right1 < right2) ? right1 : right2;
    float top = (rec1.y > rec2.y) ? rec1.y : rec2.y;
    float bottom1 = rec1.y + rec1.height;
    float bottom2 = rec2.y + rec2.height;
    float bottom = (bottom1 < bottom2) ? bottom1 : bottom2;

    if ((left < right) && (top < bottom)) {
        overlap.x = left;
        overlap.y = top;
        overlap.width = right - left;
        overlap.height = bottom - top;
    }
    return overlap;
}
