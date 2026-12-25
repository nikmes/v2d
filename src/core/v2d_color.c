#include "raylib.h"

#include <math.h>

static unsigned char clamp_color(float value)
{
    if (value < 0.0f) return 0;
    if (value > 255.0f) return 255;
    return (unsigned char)value;
}

Color Fade(Color color, float alpha)
{
    return ColorAlpha(color, alpha);
}

Color ColorAlpha(Color color, float alpha)
{
    Color result = color;
    if (alpha < 0.0f) alpha = 0.0f;
    else if (alpha > 1.0f) alpha = 1.0f;
    result.a = (unsigned char)(255.0f * alpha);
    return result;
}

Color ColorBrightness(Color color, float factor)
{
    Color result = color;
    if (factor > 1.0f) factor = 1.0f;
    else if (factor < -1.0f) factor = -1.0f;

    float red = (float)color.r;
    float green = (float)color.g;
    float blue = (float)color.b;

    if (factor < 0.0f) {
        factor = 1.0f + factor;
        red *= factor;
        green *= factor;
        blue *= factor;
    } else {
        red = (255.0f - red) * factor + red;
        green = (255.0f - green) * factor + green;
        blue = (255.0f - blue) * factor + blue;
    }

    result.r = clamp_color(red);
    result.g = clamp_color(green);
    result.b = clamp_color(blue);
    return result;
}

Vector3 ColorToHSV(Color color)
{
    Vector3 hsv = { 0.0f, 0.0f, 0.0f };
    Vector3 rgb = { (float)color.r / 255.0f, (float)color.g / 255.0f, (float)color.b / 255.0f };

    float min = rgb.x < rgb.y ? rgb.x : rgb.y;
    min = min < rgb.z ? min : rgb.z;
    float max = rgb.x > rgb.y ? rgb.x : rgb.y;
    max = max > rgb.z ? max : rgb.z;

    hsv.z = max;
    float delta = max - min;
    if (delta < 0.00001f) {
        hsv.y = 0.0f;
        hsv.x = 0.0f;
        return hsv;
    }
    if (max > 0.0f) {
        hsv.y = delta / max;
    } else {
        hsv.y = 0.0f;
        hsv.x = 0.0f;
        return hsv;
    }

    if (rgb.x >= max) hsv.x = (rgb.y - rgb.z) / delta;
    else if (rgb.y >= max) hsv.x = 2.0f + (rgb.z - rgb.x) / delta;
    else hsv.x = 4.0f + (rgb.x - rgb.y) / delta;

    hsv.x *= 60.0f;
    if (hsv.x < 0.0f) hsv.x += 360.0f;
    return hsv;
}

Color ColorFromHSV(float hue, float saturation, float value)
{
    Color color = { 0, 0, 0, 255 };

    float k = fmodf((5.0f + hue / 60.0f), 6.0f);
    float t = 4.0f - k;
    k = t < k ? t : k;
    k = k < 1.0f ? k : 1.0f;
    k = k > 0.0f ? k : 0.0f;
    color.r = clamp_color((value - value * saturation * k) * 255.0f + 0.5f);

    k = fmodf((3.0f + hue / 60.0f), 6.0f);
    t = 4.0f - k;
    k = t < k ? t : k;
    k = k < 1.0f ? k : 1.0f;
    k = k > 0.0f ? k : 0.0f;
    color.g = clamp_color((value - value * saturation * k) * 255.0f + 0.5f);

    k = fmodf((1.0f + hue / 60.0f), 6.0f);
    t = 4.0f - k;
    k = t < k ? t : k;
    k = k < 1.0f ? k : 1.0f;
    k = k > 0.0f ? k : 0.0f;
    color.b = clamp_color((value - value * saturation * k) * 255.0f + 0.5f);

    return color;
}
