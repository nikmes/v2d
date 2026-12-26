#include "v2d_gestures.h"

#include "raylib.h"

#include <math.h>
#include <string.h>

#define MIN_TAP_TIME         0.3f
#define MIN_HOLD_TIME        0.6f
#define MAX_DOUBLETAP_RANGE  0.03f
#define MIN_DRAG_TIME        0.3f
#define MIN_DRAG_MOVEMENT    0.005f
#define MIN_DRAG_DISTANCE    0.015f
#define MIN_SWIPE_FORCE      0.2f
#define MIN_PINCH_DISTANCE   0.005f

static struct {
    unsigned int current;
    unsigned int enabledFlags;
    struct {
        int pointCount;
        double eventTime;
        Vector2 upPosition;
        Vector2 downPositionA;
        Vector2 downPositionB;
        Vector2 downDragPosition;
        Vector2 moveDownPositionA;
        Vector2 moveDownPositionB;
        Vector2 previousPositionA;
        Vector2 previousPositionB;
        int tapCounter;
        Vector2 position[2];
    } touch;
    struct {
        double timeDuration;
    } hold;
    struct {
        Vector2 vector;
        float angle;
        float distance;
        float intensity;
    } drag;
    struct {
        double startTime;
    } swipe;
    struct {
        Vector2 vector;
        float angle;
        float distance;
    } pinch;
} g;

static float vec2_angle(Vector2 v1, Vector2 v2)
{
    float angle = atan2f(v2.y - v1.y, v2.x - v1.x) * (180.0f / 3.14159265358979323846f);
    if (angle < 0.0f) angle += 360.0f;
    return angle;
}

static float vec2_distance(Vector2 v1, Vector2 v2)
{
    float dx = v2.x - v1.x;
    float dy = v2.y - v1.y;
    return sqrtf(dx * dx + dy * dy);
}

void v2d__gestures_init(void)
{
    memset(&g, 0, sizeof(g));
    g.current = GESTURE_NONE;
    g.enabledFlags = 0x3FFu;
}

void v2d__gestures_update(int pointCount, const float *x, const float *y, double currentTime)
{
    if ((g.current == GESTURE_TAP) || (g.current == GESTURE_DOUBLETAP) ||
        (g.current == GESTURE_SWIPE_RIGHT) || (g.current == GESTURE_SWIPE_UP) ||
        (g.current == GESTURE_SWIPE_LEFT) || (g.current == GESTURE_SWIPE_DOWN)) {
        g.current = GESTURE_NONE;
    }

    int count = pointCount;
    if (count > 2) count = 2;
    if (count < 0) count = 0;
    for (int i = 0; i < count && i < 2; i++) {
        if (x && y) {
            g.touch.position[i].x = x[i] / 960.0f;
            g.touch.position[i].y = y[i] / 544.0f;
        }
    }

    int previousPointCount = g.touch.pointCount;
    g.touch.pointCount = count;

    if (count > 0 && previousPointCount == 0) {
        if (g.touch.tapCounter >= 1 && (currentTime - g.touch.eventTime) < MIN_TAP_TIME &&
            vec2_distance(g.touch.downPositionA, g.touch.position[0]) < MAX_DOUBLETAP_RANGE) {
            g.touch.tapCounter = 2;
        } else {
            g.touch.tapCounter = 1;
        }
        g.touch.downPositionA = g.touch.position[0];
        g.touch.downDragPosition = g.touch.position[0];
        g.touch.eventTime = currentTime;
        g.swipe.startTime = currentTime;
        g.drag.vector = (Vector2){ 0.0f, 0.0f };
        g.hold.timeDuration = 0.0;
    }

    if (count > 0) {
        g.touch.moveDownPositionA = g.touch.position[0];
        g.drag.vector.x = g.touch.moveDownPositionA.x - g.touch.downDragPosition.x;
        g.drag.vector.y = g.touch.moveDownPositionA.y - g.touch.downDragPosition.y;
        g.drag.distance = vec2_distance(g.touch.downDragPosition, g.touch.moveDownPositionA);
        g.drag.angle = 360.0f - vec2_angle(g.touch.downDragPosition, g.touch.moveDownPositionA);
        double downTime = currentTime - g.touch.eventTime;

        if (count >= 2) {
            g.touch.moveDownPositionB = g.touch.position[1];
            if (previousPointCount < 2) {
                g.touch.downPositionB = g.touch.moveDownPositionB;
                g.touch.previousPositionA = g.touch.moveDownPositionA;
                g.touch.previousPositionB = g.touch.moveDownPositionB;
            }
            float startDistance =
                vec2_distance(g.touch.previousPositionA, g.touch.previousPositionB);
            g.pinch.distance = vec2_distance(g.touch.moveDownPositionA, g.touch.moveDownPositionB);
            g.pinch.vector.x = g.touch.moveDownPositionB.x - g.touch.moveDownPositionA.x;
            g.pinch.vector.y = g.touch.moveDownPositionB.y - g.touch.moveDownPositionA.y;
            g.pinch.angle = 360.0f - vec2_angle(g.touch.moveDownPositionA, g.touch.moveDownPositionB);
            if (vec2_distance(g.touch.previousPositionA, g.touch.moveDownPositionA) >=
                    MIN_PINCH_DISTANCE ||
                vec2_distance(g.touch.previousPositionB, g.touch.moveDownPositionB) >=
                    MIN_PINCH_DISTANCE) {
                if (startDistance > g.pinch.distance) g.current = GESTURE_PINCH_IN;
                else g.current = GESTURE_PINCH_OUT;
            }
        } else if ((g.current == GESTURE_DRAG) || (g.current == GESTURE_PINCH_IN) ||
                   (g.current == GESTURE_PINCH_OUT)) {
            /* keep drag/pinch until touch up */
        } else if (g.drag.distance >= MIN_DRAG_MOVEMENT && downTime > MIN_DRAG_TIME) {
            g.current = GESTURE_DRAG;
        } else if (downTime > MIN_HOLD_TIME) {
            g.current = GESTURE_HOLD;
        }
        if (g.current == GESTURE_HOLD) g.hold.timeDuration = downTime;
    } else if (previousPointCount > 0) {
        g.touch.upPosition = g.touch.position[0];
        g.drag.distance = vec2_distance(g.touch.downPositionA, g.touch.upPosition);
        double elapsed = currentTime - g.swipe.startTime;
        g.drag.intensity = (elapsed > 0.0) ? (float)(g.drag.distance / elapsed) : 0.0f;
        if ((g.current == GESTURE_DRAG) || (g.current == GESTURE_HOLD) ||
            (g.current == GESTURE_PINCH_IN) || (g.current == GESTURE_PINCH_OUT)) {
            g.touch.tapCounter = 0;
            g.current = GESTURE_NONE;
        } else if (g.drag.distance >= MIN_DRAG_DISTANCE) {
            g.touch.tapCounter = 0;
            if (g.drag.intensity > MIN_SWIPE_FORCE) {
                g.drag.angle = 360.0f - vec2_angle(g.touch.downPositionA, g.touch.upPosition);
                if (g.drag.angle < 30.0f || g.drag.angle > 330.0f) {
                    g.current = GESTURE_SWIPE_RIGHT;
                } else if (g.drag.angle >= 30.0f && g.drag.angle <= 150.0f) {
                    g.current = GESTURE_SWIPE_UP;
                } else if (g.drag.angle > 150.0f && g.drag.angle < 210.0f) {
                    g.current = GESTURE_SWIPE_LEFT;
                } else if (g.drag.angle >= 210.0f && g.drag.angle <= 330.0f) {
                    g.current = GESTURE_SWIPE_DOWN;
                } else {
                    g.current = GESTURE_NONE;
                }
            } else {
                g.current = GESTURE_NONE;
            }
        } else if (g.touch.tapCounter >= 2) {
            g.touch.tapCounter = 0;
            g.current = GESTURE_DOUBLETAP;
        } else {
            g.current = GESTURE_TAP;
        }
        g.touch.downDragPosition = (Vector2){ 0.0f, 0.0f };
        g.pinch.distance = 0.0f;
        g.pinch.angle = 0.0f;
        g.pinch.vector = (Vector2){ 0.0f, 0.0f };
    }
}

void SetGesturesEnabled(unsigned int flags)
{
    g.enabledFlags = flags;
}

bool IsGestureDetected(unsigned int gesture)
{
    return ((g.enabledFlags & g.current) == gesture);
}

int GetGestureDetected(void)
{
    return (int)(g.enabledFlags & g.current);
}

float GetGestureHoldDuration(void)
{
    double time = 0.0;
    if (g.current == GESTURE_HOLD) time = g.hold.timeDuration;
    return (float)time;
}

Vector2 GetGestureDragVector(void)
{
    return g.drag.vector;
}

float GetGestureDragAngle(void)
{
    return g.drag.angle;
}

Vector2 GetGesturePinchVector(void)
{
    return g.pinch.vector;
}

float GetGesturePinchAngle(void)
{
    return g.pinch.angle;
}
