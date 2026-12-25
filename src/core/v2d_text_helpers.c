#include "raylib.h"

#include <stdlib.h>
#include <string.h>

#define MAX_TEXT_BUFFER_LENGTH 1024
#define MAX_TEXTSPLIT_COUNT 128

unsigned int TextLength(const char *text)
{
    unsigned int length = 0;
    if (text != NULL) {
        while (text[length] != '\0') length++;
    }
    return length;
}

int TextCopy(char *dst, const char *src)
{
    int bytes = 0;
    if ((src != NULL) && (dst != NULL)) {
        while (*src != '\0') {
            *dst = *src;
            dst++;
            src++;
            bytes++;
        }
        *dst = '\0';
    }
    return bytes;
}

bool TextIsEqual(const char *text1, const char *text2)
{
    if (!text1 || !text2) return false;
    return strcmp(text1, text2) == 0;
}

int TextFindIndex(const char *text, const char *search)
{
    if (!text || !search) return -1;
    const char *ptr = strstr(text, search);
    return ptr ? (int)(ptr - text) : -1;
}

const char *TextSubtext(const char *text, int position, int length)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (text != NULL && position >= 0 && length > 0) {
        int textLength = (int)TextLength(text);
        if (position < textLength) {
            int maxLength = textLength - position;
            if (length > maxLength) length = maxLength;
            if (length >= MAX_TEXT_BUFFER_LENGTH) length = MAX_TEXT_BUFFER_LENGTH - 1;
            for (int c = 0; c < length; c++) buffer[c] = text[position + c];
            buffer[length] = '\0';
        }
    }
    return buffer;
}

const char *TextRemoveSpaces(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (text != NULL) {
        for (int i = 0, j = 0; (i < MAX_TEXT_BUFFER_LENGTH - 1) && (text[i] != '\0'); i++) {
            if (text[i] != ' ') buffer[j++] = text[i];
        }
    }
    return buffer;
}

char *GetTextBetween(const char *text, const char *begin, const char *end)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (!text || !begin || !end) return buffer;
    int beginIndex = TextFindIndex(text, begin);
    if (beginIndex > -1) {
        int beginLen = (int)TextLength(begin);
        int endIndex = TextFindIndex(text + beginIndex + beginLen, end);
        if (endIndex > -1) {
            endIndex += beginIndex + beginLen;
            int len = endIndex - beginIndex - beginLen;
            if (len < MAX_TEXT_BUFFER_LENGTH - 1) memcpy(buffer, text + beginIndex + beginLen, (size_t)len);
            else memcpy(buffer, text + beginIndex + beginLen, MAX_TEXT_BUFFER_LENGTH - 1);
        }
    }
    return buffer;
}

char *TextReplace(const char *text, const char *search, const char *replacement)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (!text || !search || search[0] == '\0') return buffer;
    if (!replacement) replacement = "";
    int textLen = (int)TextLength(text);
    int searchLen = (int)TextLength(search);
    int replaceLen = (int)TextLength(replacement);
    int count = 0;
    const char *p = text;
    const char *hit;
    while ((hit = strstr(p, search)) != NULL) {
        count++;
        p = hit + searchLen;
    }
    if ((textLen + count * (replaceLen - searchLen)) < (MAX_TEXT_BUFFER_LENGTH - 1)) {
        char *out = buffer;
        const char *src = text;
        while (count > 0) {
            hit = strstr(src, search);
            int lastPos = (int)(hit - src);
            memcpy(out, src, (size_t)lastPos);
            out += lastPos;
            if (replaceLen > 0) {
                memcpy(out, replacement, (size_t)replaceLen);
                out += replaceLen;
            }
            src += lastPos + searchLen;
            count--;
        }
        memcpy(out, src, TextLength(src));
    }
    return buffer;
}

char *TextReplaceAlloc(const char *text, const char *search, const char *replacement)
{
    if (!text || !search || search[0] == '\0') return NULL;
    if (!replacement) replacement = "";
    int textLen = (int)TextLength(text);
    int searchLen = (int)TextLength(search);
    int replaceLen = (int)TextLength(replacement);
    int count = 0;
    const char *p = text;
    const char *hit;
    while ((hit = strstr(p, search)) != NULL) {
        count++;
        p = hit + searchLen;
    }
    char *result = (char *)MemAlloc((unsigned int)(textLen + count * (replaceLen - searchLen) + 1));
    if (!result) return NULL;
    char *out = result;
    const char *src = text;
    while (count > 0) {
        hit = strstr(src, search);
        int lastPos = (int)(hit - src);
        memcpy(out, src, (size_t)lastPos);
        out += lastPos;
        memcpy(out, replacement, (size_t)replaceLen);
        out += replaceLen;
        src += lastPos + searchLen;
        count--;
    }
    TextCopy(out, src);
    return result;
}

char *TextReplaceBetween(const char *text, const char *begin, const char *end,
                         const char *replacement)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (!text || !begin || !end) return buffer;
    int beginIndex = TextFindIndex(text, begin);
    if (beginIndex > -1) {
        int beginLen = (int)TextLength(begin);
        int endIndex = TextFindIndex(text + beginIndex + beginLen, end);
        if (endIndex > -1) {
            endIndex += beginIndex + beginLen;
            int textLen = (int)TextLength(text);
            int replaceLen = replacement ? (int)TextLength(replacement) : 0;
            if ((beginIndex + beginLen + replaceLen + (textLen - endIndex)) <
                (MAX_TEXT_BUFFER_LENGTH - 1)) {
                memcpy(buffer, text, (size_t)(beginIndex + beginLen));
                if (replacement) memcpy(buffer + beginIndex + beginLen, replacement, (size_t)replaceLen);
                memcpy(buffer + beginIndex + beginLen + replaceLen, text + endIndex,
                       (size_t)(textLen - endIndex));
            }
        }
    }
    return buffer;
}

char *TextReplaceBetweenAlloc(const char *text, const char *begin, const char *end,
                              const char *replacement)
{
    if (!text || !begin || !end) return NULL;
    int beginIndex = TextFindIndex(text, begin);
    if (beginIndex < 0) return NULL;
    int beginLen = (int)TextLength(begin);
    int endIndex = TextFindIndex(text + beginIndex + beginLen, end);
    if (endIndex < 0) return NULL;
    endIndex += beginIndex + beginLen;
    int textLen = (int)TextLength(text);
    int replaceLen = replacement ? (int)TextLength(replacement) : 0;
    int toreplaceLen = endIndex - beginIndex - beginLen;
    char *result = (char *)MemAlloc((unsigned int)(textLen + replaceLen - toreplaceLen + 1));
    if (!result) return NULL;
    memcpy(result, text, (size_t)(beginIndex + beginLen));
    if (replacement) memcpy(result + beginIndex + beginLen, replacement, (size_t)replaceLen);
    memcpy(result + beginIndex + beginLen + replaceLen, text + endIndex,
           (size_t)(textLen - endIndex));
    return result;
}

char *TextInsert(const char *text, const char *insert, int position)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (!text || !insert || position < 0) return buffer;
    int textLen = (int)TextLength(text);
    if (position > textLen) position = textLen;
    int insertLen = (int)TextLength(insert);
    if ((textLen + insertLen) < (MAX_TEXT_BUFFER_LENGTH - 1)) {
        memcpy(buffer, text, (size_t)position);
        memcpy(buffer + position, insert, (size_t)insertLen);
        memcpy(buffer + position + insertLen, text + position, (size_t)(textLen - position));
        buffer[textLen + insertLen] = '\0';
    }
    return buffer;
}

char *TextInsertAlloc(const char *text, const char *insert, int position)
{
    if (!text || !insert || position < 0) return NULL;
    int textLen = (int)TextLength(text);
    if (position > textLen) position = textLen;
    int insertLen = (int)TextLength(insert);
    char *result = (char *)MemAlloc((unsigned int)(textLen + insertLen + 1));
    if (!result) return NULL;
    memcpy(result, text, (size_t)position);
    memcpy(result + position, insert, (size_t)insertLen);
    memcpy(result + position + insertLen, text + position, (size_t)(textLen - position));
    return result;
}

char *TextJoin(char **textList, int count, const char *delimiter)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (!textList || count <= 0) return buffer;
    int delimiterLen = delimiter ? (int)TextLength(delimiter) : 0;
    char *out = buffer;
    int total = 0;
    for (int i = 0; i < count; i++) {
        if (!textList[i]) continue;
        int textLen = (int)TextLength(textList[i]);
        if ((total + textLen + delimiterLen) < MAX_TEXT_BUFFER_LENGTH) {
            memcpy(out, textList[i], (size_t)textLen);
            total += textLen;
            out += textLen;
            if (delimiterLen > 0 && i < count - 1) {
                memcpy(out, delimiter, (size_t)delimiterLen);
                total += delimiterLen;
                out += delimiterLen;
            }
        }
    }
    return buffer;
}

char **TextSplit(const char *text, char delimiter, int *count)
{
    static char *buffers[MAX_TEXTSPLIT_COUNT];
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    buffers[0] = buffer;
    int counter = 0;
    if (text != NULL) {
        counter = 1;
        for (int i = 0; i < MAX_TEXT_BUFFER_LENGTH - 1; i++) {
            buffer[i] = text[i];
            if (buffer[i] == '\0') break;
            if (buffer[i] == delimiter) {
                buffer[i] = '\0';
                buffers[counter++] = buffer + i + 1;
                if (counter == MAX_TEXTSPLIT_COUNT) break;
            }
        }
    }
    if (count) *count = counter;
    return buffers;
}

void TextAppend(char *text, const char *append, int *position)
{
    if (text && append && position) {
        TextCopy(text + *position, append);
        *position += (int)TextLength(append);
    }
}

char *TextToUpper(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (text) {
        for (int i = 0; (i < MAX_TEXT_BUFFER_LENGTH - 1) && text[i]; i++) {
            buffer[i] = (text[i] >= 'a' && text[i] <= 'z') ? (char)(text[i] - 32) : text[i];
        }
    }
    return buffer;
}

char *TextToLower(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (text) {
        for (int i = 0; (i < MAX_TEXT_BUFFER_LENGTH - 1) && text[i]; i++) {
            buffer[i] = (text[i] >= 'A' && text[i] <= 'Z') ? (char)(text[i] + 32) : text[i];
        }
    }
    return buffer;
}

char *TextToPascal(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (text && text[0] != '\0') {
        buffer[0] = (text[0] >= 'a' && text[0] <= 'z') ? (char)(text[0] - 32) : text[0];
        for (int i = 1, j = 1; (i < MAX_TEXT_BUFFER_LENGTH - 1) && text[j]; i++, j++) {
            if (text[j] != '_') {
                buffer[i] = text[j];
            } else {
                while (text[j] == '_') j++;
                if (text[j] == '\0') break;
                buffer[i] = (text[j] >= 'a' && text[j] <= 'z') ? (char)(text[j] - 32) : text[j];
            }
        }
    }
    return buffer;
}

char *TextToCamel(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (text && text[0] != '\0') {
        buffer[0] = (text[0] >= 'A' && text[0] <= 'Z') ? (char)(text[0] + 32) : text[0];
        for (int i = 1, j = 1; (i < MAX_TEXT_BUFFER_LENGTH - 1) && text[j]; i++, j++) {
            if (text[j] != '_') {
                buffer[i] = text[j];
            } else {
                while (text[j] == '_') j++;
                if (text[j] == '\0') break;
                buffer[i] = (text[j] >= 'a' && text[j] <= 'z') ? (char)(text[j] - 32) : text[j];
            }
        }
    }
    return buffer;
}

char *TextToSnake(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH];
    memset(buffer, 0, sizeof(buffer));
    if (text) {
        for (int i = 0, j = 0; (i < MAX_TEXT_BUFFER_LENGTH - 1) && text[j]; j++) {
            if (text[j] == ' ') {
                if (i > 0 && buffer[i - 1] != '_') buffer[i++] = '_';
            } else if (text[j] >= 'A' && text[j] <= 'Z') {
                if (i > 0 && buffer[i - 1] != '_') {
                    char prev = text[j - 1];
                    char next = text[j + 1];
                    if (((prev >= 'a' && prev <= 'z') ||
                         ((prev >= 'A' && prev <= 'Z') && (next >= 'a' && next <= 'z'))) &&
                        i < MAX_TEXT_BUFFER_LENGTH - 2) {
                        buffer[i++] = '_';
                    }
                }
                buffer[i++] = (char)(text[j] + 32);
            } else {
                buffer[i++] = text[j];
            }
        }
    }
    return buffer;
}

int TextToInteger(const char *text)
{
    int value = 0;
    int sign = 1;
    if (text) {
        if (text[0] == '+' || text[0] == '-') {
            if (text[0] == '-') sign = -1;
            text++;
        }
        for (int i = 0; text[i] >= '0' && text[i] <= '9'; i++) value = value * 10 + (text[i] - '0');
    }
    return value * sign;
}

float TextToFloat(const char *text)
{
    float value = 0.0f;
    float sign = 1.0f;
    if (text) {
        if (text[0] == '+' || text[0] == '-') {
            if (text[0] == '-') sign = -1.0f;
            text++;
        }
        int i = 0;
        for (; text[i] >= '0' && text[i] <= '9'; i++) value = value * 10.0f + (float)(text[i] - '0');
        if (text[i++] == '.') {
            float divisor = 10.0f;
            for (; text[i] >= '0' && text[i] <= '9'; i++) {
                value += (float)(text[i] - '0') / divisor;
                divisor *= 10.0f;
            }
        }
    }
    return value * sign;
}

/* ---- UTF-8 / codepoints ---- */

int GetCodepointNext(const char *text, int *codepointSize)
{
    const char *ptr = text;
    int codepoint = 0x3f;
    if (codepointSize) *codepointSize = 1;
    if (!text) return codepoint;

    if (0xf0 == (0xf8 & ptr[0])) {
        if (((ptr[1] & 0xC0) ^ 0x80) || ((ptr[2] & 0xC0) ^ 0x80) || ((ptr[3] & 0xC0) ^ 0x80))
            return codepoint;
        codepoint = ((0x07 & ptr[0]) << 18) | ((0x3f & ptr[1]) << 12) | ((0x3f & ptr[2]) << 6) |
                    (0x3f & ptr[3]);
        if (codepointSize) *codepointSize = 4;
    } else if (0xe0 == (0xf0 & ptr[0])) {
        if (((ptr[1] & 0xC0) ^ 0x80) || ((ptr[2] & 0xC0) ^ 0x80)) return codepoint;
        codepoint = ((0x0f & ptr[0]) << 12) | ((0x3f & ptr[1]) << 6) | (0x3f & ptr[2]);
        if (codepointSize) *codepointSize = 3;
    } else if (0xc0 == (0xe0 & ptr[0])) {
        if ((ptr[1] & 0xC0) ^ 0x80) return codepoint;
        codepoint = ((0x1f & ptr[0]) << 6) | (0x3f & ptr[1]);
        if (codepointSize) *codepointSize = 2;
    } else if (0x00 == (0x80 & ptr[0])) {
        codepoint = ptr[0];
        if (codepointSize) *codepointSize = 1;
    }
    return codepoint;
}

int GetCodepoint(const char *text, int *codepointSize)
{
    return GetCodepointNext(text, codepointSize);
}

int GetCodepointCount(const char *text)
{
    unsigned int length = 0;
    const char *ptr = text;
    if (ptr) {
        while (*ptr != '\0') {
            int next = 0;
            GetCodepointNext(ptr, &next);
            ptr += next;
            length++;
        }
    }
    return (int)length;
}

int GetCodepointPrevious(const char *text, int *codepointSize)
{
    const char *ptr = text;
    int codepoint = 0x3f;
    if (codepointSize) *codepointSize = 1;
    if (!text) return codepoint;
    do ptr--;
    while (((0x80 & ptr[0]) != 0) && ((0xc0 & ptr[0]) == 0x80));
    int cpSize = 0;
    codepoint = GetCodepointNext(ptr, &cpSize);
    if (codepoint != 0 && codepointSize) *codepointSize = cpSize;
    return codepoint;
}

const char *CodepointToUTF8(int codepoint, int *utf8Size)
{
    static char utf8[6];
    memset(utf8, 0, sizeof(utf8));
    int size = 0;
    if (codepoint <= 0x7f) {
        utf8[0] = (char)codepoint;
        size = 1;
    } else if (codepoint <= 0x7ff) {
        utf8[0] = (char)(((codepoint >> 6) & 0x1f) | 0xc0);
        utf8[1] = (char)((codepoint & 0x3f) | 0x80);
        size = 2;
    } else if (codepoint <= 0xffff) {
        utf8[0] = (char)(((codepoint >> 12) & 0x0f) | 0xe0);
        utf8[1] = (char)(((codepoint >> 6) & 0x3f) | 0x80);
        utf8[2] = (char)((codepoint & 0x3f) | 0x80);
        size = 3;
    } else if (codepoint <= 0x10ffff) {
        utf8[0] = (char)(((codepoint >> 18) & 0x07) | 0xf0);
        utf8[1] = (char)(((codepoint >> 12) & 0x3f) | 0x80);
        utf8[2] = (char)(((codepoint >> 6) & 0x3f) | 0x80);
        utf8[3] = (char)((codepoint & 0x3f) | 0x80);
        size = 4;
    }
    if (utf8Size) *utf8Size = size;
    return utf8;
}

int *LoadCodepoints(const char *text, int *count)
{
    int *codepoints = NULL;
    int codepointCount = 0;
    if (text) {
        int textLength = (int)TextLength(text);
        codepoints = (int *)MemAlloc((unsigned int)(textLength * (int)sizeof(int)));
        int codepointSize = 0;
        for (int i = 0; i < textLength; codepointCount++) {
            int cp = 0;
            cp = GetCodepointNext(text + i, &codepointSize);
            codepoints[codepointCount] = cp;
            i += codepointSize;
        }
        int *trimmed = (int *)MemAlloc((unsigned int)(codepointCount * (int)sizeof(int)));
        for (int i = 0; i < codepointCount; i++) trimmed[i] = codepoints[i];
        MemFree(codepoints);
        codepoints = trimmed;
    }
    if (count) *count = codepointCount;
    return codepoints;
}

void UnloadCodepoints(int *codepoints)
{
    MemFree(codepoints);
}

char *LoadUTF8(const int *codepoints, int length)
{
    if (!codepoints || length <= 0) return NULL;
    char *text = (char *)MemAlloc((unsigned int)(length * 5));
    int size = 0;
    for (int i = 0; i < length; i++) {
        int bytes = 0;
        const char *utf8 = CodepointToUTF8(codepoints[i], &bytes);
        memcpy(text + size, utf8, (size_t)bytes);
        size += bytes;
    }
    char *trimmed = (char *)MemAlloc((unsigned int)(size + 1));
    memcpy(trimmed, text, (size_t)size);
    MemFree(text);
    return trimmed;
}

void UnloadUTF8(char *text)
{
    MemFree(text);
}

char **LoadTextLines(const char *text, int *count)
{
    char **lines = NULL;
    int lineCount = 0;
    if (text) {
        int textLength = (int)TextLength(text);
        lineCount = 1;
        for (int i = 0; i < textLength; i++) {
            if (text[i] == '\n') lineCount++;
        }
        lines = (char **)MemAlloc((unsigned int)(lineCount * (int)sizeof(char *)));
        for (int i = 0, l = 0, lineLen = 0; i <= textLength; i++) {
            if (text[i] == '\n' || text[i] == '\0') {
                lines[l] = (char *)MemAlloc((unsigned int)(lineLen + 1));
                if (lineLen > 0) memcpy(lines[l], &text[i - lineLen], (size_t)lineLen);
                lines[l][lineLen] = '\0';
                lineLen = 0;
                l++;
            } else {
                lineLen++;
            }
        }
    }
    if (count) *count = lineCount;
    return lines;
}

void UnloadTextLines(char **text, int lineCount)
{
    if (!text) return;
    for (int i = 0; i < lineCount; i++) MemFree(text[i]);
    MemFree(text);
}

/* ---- glyph queries (single-page / page-0 limitation documented) ---- */

int GetGlyphIndex(Font font, int codepoint)
{
    if (!IsFontValid(font) || !font.glyphs || font.glyphCount <= 0) return 0;
    int index = 0;
    int fallbackIndex = 0;
    for (int i = 0; i < font.glyphCount; i++) {
        if (font.glyphs[i].value == 63) fallbackIndex = i;
        if (font.glyphs[i].value == codepoint) {
            index = i;
            break;
        }
    }
    if (index == 0 && font.glyphs[0].value != codepoint) index = fallbackIndex;
    return index;
}

GlyphInfo GetGlyphInfo(Font font, int codepoint)
{
    GlyphInfo info = { 0 };
    if (!IsFontValid(font) || !font.glyphs || font.glyphCount <= 0) return info;
    return font.glyphs[GetGlyphIndex(font, codepoint)];
}

Rectangle GetGlyphAtlasRec(Font font, int codepoint)
{
    Rectangle rec = { 0 };
    if (!IsFontValid(font) || !font.recs || font.glyphCount <= 0) return rec;
    return font.recs[GetGlyphIndex(font, codepoint)];
}
