#include "raylib.h"
#include <stdarg.h>
#include "v2d_path.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static void log_msg(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

/* ---- file text helpers ---- */

void UnloadFileText(char *text)
{
    MemFree(text);
}

int FileTextFindIndex(const char *fileName, const char *search)
{
    if (!fileName || !search) return -1;
    if (!FileExists(fileName)) return -1;
    char *text = LoadFileText(fileName);
    if (!text) return -1;
    const char *ptr = strstr(text, search);
    int result = ptr ? (int)(ptr - text) : -1;
    UnloadFileText(text);
    return result;
}

int FileTextReplace(const char *fileName, const char *search, const char *replacement)
{
    if (!fileName || !search || !replacement) return -1;
    if (!FileExists(fileName)) return -1;
    char *text = LoadFileText(fileName);
    if (!text) return -1;
    char *updated = TextReplaceAlloc(text, search, replacement);
    int result = -1;
    if (updated) {
        if (SaveFileText(fileName, updated)) result = 0;
        MemFree(updated);
    }
    UnloadFileText(text);
    return result;
}

/* ---- name and path helpers ---- */

bool IsFileNameValid(const char *fileName)
{
    if (!fileName || fileName[0] == '\0') return true;
    bool valid = true;
    bool allPeriods = true;
    for (int i = 0; fileName[i] != '\0'; i++) {
        char c = fileName[i];
        if (c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' ||
            c == '|' || c == '?' || c == '*') {
            valid = false;
            break;
        }
        if ((unsigned char)c < 32) {
            valid = false;
            break;
        }
        if (c != '.') allPeriods = false;
    }
    if (allPeriods) valid = false;
    return valid;
}

bool IsFileHidden(const char *filePath)
{
    if (!filePath) return false;
    const char *base = filePath;
    for (const char *p = filePath; *p; p++) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    if (base[0] != '.') return false;
    if (strcmp(base, ".") == 0 || strcmp(base, "..") == 0) return false;
    return true;
}

const char *GetPrevDirectoryPath(const char *dirPath)
{
    static char prevDirPath[V2D_PATH_MAX];
    memset(prevDirPath, 0, sizeof(prevDirPath));
    if (!dirPath) return prevDirPath;
    int lastIndex = (int)strlen(dirPath) - 1;
    bool isFile = IsPathFile(dirPath);
    for (int i = lastIndex; i >= 0; i--) {
        if (dirPath[i] == '\\' || dirPath[i] == '/') {
            if (i == 0 || (i == 2 && dirPath[1] == ':')) i += 1;
            else if (i == lastIndex) continue;
            if (!isFile) {
                int len = i < V2D_PATH_MAX ? i : V2D_PATH_MAX - 1;
                memcpy(prevDirPath, dirPath, (size_t)len);
                prevDirPath[len] = '\0';
                break;
            }
            isFile = false;
        }
    }
    return prevDirPath;
}

const char *GetApplicationDirectory(void)
{
    static char appDir[8] = "app0:/";
    return appDir;
}

const char *GetWorkingDirectory(void)
{
    return v2d_path_get_cwd();
}

int ChangeDirectory(const char *dirPath)
{
    if (!dirPath || dirPath[0] == '\0') {
        log_msg(LOG_WARNING, "SYSTEM: ChangeDirectory: invalid path");
        return -1;
    }
    char resolved[V2D_PATH_MAX];
    const char *target = dirPath;
    if (v2d_path_is_relative(dirPath)) {
        target = v2d_path_resolve_read(dirPath, resolved, sizeof(resolved));
        if (!target) {
            log_msg(LOG_WARNING, "SYSTEM: ChangeDirectory: path too long");
            return -1;
        }
    }
    if (!DirectoryExists(target)) {
        log_msg(LOG_WARNING, "SYSTEM: Failed to change to directory: %s", dirPath);
        return -1;
    }
    if (v2d_path_set_cwd(target) != 0) {
        log_msg(LOG_WARNING, "SYSTEM: ChangeDirectory: path too long");
        return -1;
    }
    log_msg(LOG_INFO, "SYSTEM: Working Directory: %s", v2d_path_get_cwd());
    return 0;
}

/* ---- directory APIs ---- */

static const char *normalize_filter(const char *filter)
{
    if (filter && filter[0] == '\0') return NULL;
    return filter;
}

static int filter_all(const char *filter)
{
    return filter && strstr(filter, "*.*") != NULL;
}

static int filter_files(const char *filter)
{
    return filter && strstr(filter, "FILES*") != NULL;
}

static int filter_dirs(const char *filter)
{
    return filter && strstr(filter, "DIRS*") != NULL;
}

static int file_matches_filter(const char *filter, const char *displayPath)
{
    if (!filter) return 1;
    if (filter_all(filter) || filter_files(filter)) return 1;
    return IsFileExtension(displayPath, filter);
}

static int dir_matches_filter(const char *filter)
{
    if (!filter) return 0;
    return filter_all(filter) || filter_dirs(filter);
}

static void strip_trailing_sep(char *path, int keep_device_root)
{
    size_t len = strlen(path);
    while (len > 1 && (path[len - 1] == '/' || path[len - 1] == '\\')) {
        if (keep_device_root && len >= 2 && path[len - 2] == ':') break;
        path[--len] = '\0';
    }
}

static unsigned int count_directory(const char *resolvedBase, const char *filter,
                                    bool scanSubdirs, int depth)
{
    if (depth > V2D_PATH_MAX_DEPTH) return 0;
    DIR *dir = opendir(resolvedBase);
    if (!dir) return 0;
    unsigned int count = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        char child[V2D_PATH_MAX];
        if (v2d_path_join(child, sizeof(child), resolvedBase, entry->d_name) == 0) continue;
        if (IsPathFile(child)) {
            if (file_matches_filter(filter, entry->d_name)) count++;
        } else {
            if (dir_matches_filter(filter)) count++;
            if (scanSubdirs) count += count_directory(child, filter, scanSubdirs, depth + 1);
        }
    }
    closedir(dir);
    return count;
}

static int fill_directory(FilePathList *list, unsigned int capacity, const char *resolvedBase,
                          const char *displayBase, const char *filter, bool scanSubdirs,
                          int depth)
{
    if (depth > V2D_PATH_MAX_DEPTH) return 0;
    DIR *dir = opendir(resolvedBase);
    if (!dir) return 0;
    int failed = 0;
    struct dirent *entry;
    while (!failed && (entry = readdir(dir)) != NULL && list->count < capacity) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        char childResolved[V2D_PATH_MAX];
        char childDisplay[V2D_PATH_MAX];
        if (v2d_path_join(childResolved, sizeof(childResolved), resolvedBase, entry->d_name) == 0 ||
            v2d_path_join(childDisplay, sizeof(childDisplay), displayBase, entry->d_name) == 0) {
            log_msg(LOG_WARNING, "FILEIO: Path longer than %d characters (%s...)", V2D_PATH_MAX,
                     resolvedBase);
            continue;
        }
        int isFile = IsPathFile(childResolved);
        int include = isFile ? file_matches_filter(filter, childDisplay)
                             : dir_matches_filter(filter);
        if (include) {
            size_t len = strlen(childDisplay);
            char *copy = (char *)MemAlloc((unsigned int)(len + 1));
            if (!copy) {
                failed = 1;
                break;
            }
            memcpy(copy, childDisplay, len + 1);
            list->paths[list->count++] = copy;
        }
        if (!isFile && scanSubdirs && list->count < capacity) {
            if (fill_directory(list, capacity, childResolved, childDisplay, filter, scanSubdirs,
                               depth + 1)) {
                failed = 1;
            }
        }
    }
    closedir(dir);
    return failed;
}

static void free_path_list(FilePathList *list)
{
    if (list->paths) {
        for (unsigned int i = 0; i < list->count; i++) MemFree(list->paths[i]);
        MemFree(list->paths);
    }
    list->paths = NULL;
    list->count = 0;
}

FilePathList LoadDirectoryFiles(const char *dirPath)
{
    return LoadDirectoryFilesEx(dirPath, "*.*", false);
}

FilePathList LoadDirectoryFilesEx(const char *basePath, const char *filter, bool scanSubdirs)
{
    FilePathList list = { 0 };
    if (!basePath || basePath[0] == '\0') return list;
    filter = normalize_filter(filter);
    if (strlen(basePath) >= V2D_PATH_MAX) {
        log_msg(LOG_WARNING, "FILEIO: Directory path too long (%s)", basePath);
        return list;
    }
    char resolved[V2D_PATH_MAX];
    const char *rb = v2d_path_resolve_read(basePath, resolved, sizeof(resolved));
    if (!rb) {
        log_msg(LOG_WARNING, "FILEIO: Directory path too long (%s)", basePath);
        return list;
    }
    char resolvedStore[V2D_PATH_MAX];
    snprintf(resolvedStore, sizeof(resolvedStore), "%s", rb);
    strip_trailing_sep(resolvedStore, 1);
    const char *resolvedBase = resolvedStore;
    if (!DirectoryExists(resolvedBase)) {
        log_msg(LOG_WARNING, "FILEIO: Directory cannot be opened (%s)", basePath);
        return list;
    }
    char displayBase[V2D_PATH_MAX];
    snprintf(displayBase, sizeof(displayBase), "%s", basePath);
    strip_trailing_sep(displayBase, 0);
    unsigned int expected = count_directory(resolvedBase, filter, scanSubdirs, 0);
    if (expected == 0) return list;
    if (expected == 0xFFFFFFFFu) return list;
    list.paths = (char **)MemAlloc(expected * (unsigned int)sizeof(char *));
    if (!list.paths) return list;
    int failed = fill_directory(&list, expected, resolvedBase, displayBase, filter, scanSubdirs, 0);
    if (failed || list.count != expected) {
        if (!failed) {
            log_msg(LOG_WARNING, "FILEIO: Read files count (%u) does not match capacity (%u)",
                     list.count, expected);
        }
        free_path_list(&list);
        return list;
    }
    return list;
}

void UnloadDirectoryFiles(FilePathList files)
{
    if (files.paths) {
        for (unsigned int i = 0; i < files.count; i++) MemFree(files.paths[i]);
        MemFree(files.paths);
    }
}

unsigned int GetDirectoryFileCount(const char *dirPath)
{
    return GetDirectoryFileCountEx(dirPath, "*.*", false);
}

unsigned int GetDirectoryFileCountEx(const char *basePath, const char *filter, bool scanSubdirs)
{
    if (!basePath || basePath[0] == '\0') return 0;
    filter = normalize_filter(filter);
    char resolved[V2D_PATH_MAX];
    const char *rb = v2d_path_resolve_read(basePath, resolved, sizeof(resolved));
    if (!rb) return 0;
    char resolvedStore[V2D_PATH_MAX];
    snprintf(resolvedStore, sizeof(resolvedStore), "%s", rb);
    strip_trailing_sep(resolvedStore, 1);
    if (!DirectoryExists(resolvedStore)) {
        log_msg(LOG_WARNING, "FILEIO: Directory cannot be opened (%s)", basePath);
        return 0;
    }
    return count_directory(resolvedStore, filter, scanSubdirs, 0);
}

/* ---- platform-behaviour stubs ---- */

bool IsFileDropped(void)
{
    return false;
}

FilePathList LoadDroppedFiles(void)
{
    FilePathList list = { 0 };
    return list;
}

void UnloadDroppedFiles(FilePathList files)
{
    (void)files;
}

void OpenURL(const char *url)
{
    if (!url) return;
    if (strchr(url, '\'') != NULL) {
        log_msg(LOG_WARNING,
                 "SYSTEM: Provided URL could be potentially malicious, avoid ['] character");
        return;
    }
    log_msg(LOG_WARNING, "SYSTEM: OpenURL is not supported on PS Vita");
}

void SwapScreenBuffer(void)
{
    static int logged;
    if (!logged) {
        logged = 1;
        log_msg(LOG_INFO, "SYSTEM: SwapScreenBuffer is implicit in EndDrawing() and ignored");
    }
}
