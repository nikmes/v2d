#include "raylib.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define V2D_CLIPBOARD_TEXT_MAX (64u * 1024u)
#define V2D_CLIPBOARD_IMAGE_MAX (16u * 1024u * 1024u)

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static void clipboard_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

static char *s_text;
static size_t s_text_len;
static Image s_image;
static int s_image_valid;

void SetClipboardText(const char *text)
{
    if (s_text) {
        MemFree(s_text);
        s_text = NULL;
        s_text_len = 0;
    }
    if (!text || text[0] == '\0') return;
    size_t len = strlen(text);
    if (len > V2D_CLIPBOARD_TEXT_MAX) {
        clipboard_log(LOG_WARNING, "CLIPBOARD: text truncated to %u bytes",
                      (unsigned)V2D_CLIPBOARD_TEXT_MAX);
        len = V2D_CLIPBOARD_TEXT_MAX;
    }
    char *copy = (char *)MemAlloc((unsigned int)(len + 1));
    if (!copy) return;
    memcpy(copy, text, len);
    copy[len] = '\0';
    s_text = copy;
    s_text_len = len;
}

const char *GetClipboardText(void)
{
    return s_text ? s_text : "";
}

bool SetClipboardImage(Image image)
{
    if (!IsImageValid(image)) {
        clipboard_log(LOG_WARNING, "CLIPBOARD: SetClipboardImage: invalid image");
        return false;
    }
    int bytes = GetPixelDataSize(image.width, image.height, image.format);
    if (bytes <= 0 || (unsigned int)bytes > V2D_CLIPBOARD_IMAGE_MAX) {
        clipboard_log(LOG_WARNING, "CLIPBOARD: SetClipboardImage: image too large (%d bytes)",
                      bytes);
        return false;
    }
    Image copy = ImageCopy(image);
    if (!copy.data) {
        clipboard_log(LOG_WARNING, "CLIPBOARD: SetClipboardImage: allocation failed");
        return false;
    }
    if (s_image_valid) UnloadImage(s_image);
    s_image = copy;
    s_image_valid = 1;
    return true;
}

Image GetClipboardImage(void)
{
    Image out;
    memset(&out, 0, sizeof(out));
    if (!s_image_valid) return out;
    return ImageCopy(s_image);
}
