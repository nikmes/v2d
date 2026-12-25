#include "raylib.h"

#include <math.h>

static unsigned char clamp_byte(float v)
{
    if (v < 0.0f) return 0;
    if (v > 255.0f) return 255;
    return (unsigned char)v;
}

Vector4 ColorNormalize(Color color)
{
    return (Vector4){ (float)color.r / 255.0f, (float)color.g / 255.0f,
                      (float)color.b / 255.0f, (float)color.a / 255.0f };
}

Color ColorFromNormalized(Vector4 normalized)
{
    return (Color){ (unsigned char)(normalized.x * 255.0f), (unsigned char)(normalized.y * 255.0f),
                    (unsigned char)(normalized.z * 255.0f),
                    (unsigned char)(normalized.w * 255.0f) };
}

Color ColorContrast(Color color, float contrast)
{
    if (contrast < -1.0f) contrast = -1.0f;
    else if (contrast > 1.0f) contrast = 1.0f;
    contrast = 1.0f + contrast;
    contrast *= contrast;
    float r = (float)color.r / 255.0f;
    float g = (float)color.g / 255.0f;
    float b = (float)color.b / 255.0f;
    r = ((r - 0.5f) * contrast + 0.5f) * 255.0f;
    g = ((g - 0.5f) * contrast + 0.5f) * 255.0f;
    b = ((b - 0.5f) * contrast + 0.5f) * 255.0f;
    return (Color){ clamp_byte(r), clamp_byte(g), clamp_byte(b), color.a };
}

Color ColorTint(Color color, Color tint)
{
    return (Color){ (unsigned char)(((int)color.r * (int)tint.r) / 255),
                    (unsigned char)(((int)color.g * (int)tint.g) / 255),
                    (unsigned char)(((int)color.b * (int)tint.b) / 255),
                    (unsigned char)(((int)color.a * (int)tint.a) / 255) };
}

bool ColorIsEqual(Color col1, Color col2)
{
    return col1.r == col2.r && col1.g == col2.g && col1.b == col2.b && col1.a == col2.a;
}

int ColorToInt(Color color)
{
    return (int)(((unsigned int)color.r << 24) | ((unsigned int)color.g << 16) |
                 ((unsigned int)color.b << 8) | (unsigned int)color.a);
}

Color ColorLerp(Color color1, Color color2, float factor)
{
    if (factor < 0.0f) factor = 0.0f;
    else if (factor > 1.0f) factor = 1.0f;
    return (Color){ (unsigned char)((1.0f - factor) * color1.r + factor * color2.r),
                    (unsigned char)((1.0f - factor) * color1.g + factor * color2.g),
                    (unsigned char)((1.0f - factor) * color1.b + factor * color2.b),
                    (unsigned char)((1.0f - factor) * color1.a + factor * color2.a) };
}

Color ColorAlphaBlend(Color dst, Color src, Color tint)
{
    Color result = WHITE;
    src.r = (unsigned char)(((unsigned int)src.r * ((unsigned int)tint.r + 1)) >> 8);
    src.g = (unsigned char)(((unsigned int)src.g * ((unsigned int)tint.g + 1)) >> 8);
    src.b = (unsigned char)(((unsigned int)src.b * ((unsigned int)tint.b + 1)) >> 8);
    src.a = (unsigned char)(((unsigned int)src.a * ((unsigned int)tint.a + 1)) >> 8);

    if (src.a == 0) return dst;
    if (src.a == 255) return src;
    unsigned int alpha = (unsigned int)src.a + 1;
    result.a = (unsigned char)((alpha * 256 + (unsigned int)dst.a * (256 - alpha)) >> 8);
    if (result.a > 0) {
        result.r = (unsigned char)((((unsigned int)src.r * alpha * 256 +
                                    (unsigned int)dst.r * (unsigned int)dst.a * (256 - alpha)) /
                                   result.a) >> 8);
        result.g = (unsigned char)((((unsigned int)src.g * alpha * 256 +
                                    (unsigned int)dst.g * (unsigned int)dst.a * (256 - alpha)) /
                                   result.a) >> 8);
        result.b = (unsigned char)((((unsigned int)src.b * alpha * 256 +
                                    (unsigned int)dst.b * (unsigned int)dst.a * (256 - alpha)) /
                                   result.a) >> 8);
    }
    return result;
}

Color GetColor(unsigned int hexValue)
{
    Color color;
    color.r = (unsigned char)((hexValue >> 24) & 0xff);
    color.g = (unsigned char)((hexValue >> 16) & 0xff);
    color.b = (unsigned char)((hexValue >> 8) & 0xff);
    color.a = (unsigned char)(hexValue & 0xff);
    return color;
}
