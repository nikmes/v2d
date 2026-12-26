#include <raylib.h>
#include <v2d.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>

unsigned int _newlib_heap_size_user = 64u * 1024u * 1024u;
const unsigned int sceUserMainThreadStackSize = 1u * 1024u * 1024u;

static int g_pass;
static int g_fail;

static void check(const char *name, int ok)
{
    if (ok) {
        g_pass++;
        TraceLog(LOG_INFO, "COREGAPS PASS %s", name);
    } else {
        g_fail++;
        TraceLog(LOG_ERROR, "COREGAPS FAIL %s", name);
    }
}

static int list_contains(const FilePathList *list, const char *path)
{
    for (unsigned int i = 0; i < list->count; i++) {
        if (list->paths[i] && strcmp(list->paths[i], path) == 0) return 1;
    }
    return 0;
}

/* ---- S16-T2 callback stubs ---- */
static unsigned char s_cb_payload[4] = { 1, 2, 3, 4 };
static unsigned char s_cb_saved[4];
static char s_cb_saved_text[32];
static int s_cb_load_data_calls;
static int s_cb_save_data_calls;
static int s_cb_load_text_calls;
static int s_cb_save_text_calls;

static unsigned char *cb_load_data(const char *fileName, int *dataSize)
{
    (void)fileName;
    s_cb_load_data_calls++;
    if (dataSize) *dataSize = 4;
    unsigned char *p = (unsigned char *)MemAlloc(4);
    if (p) memcpy(p, s_cb_payload, 4);
    return p;
}

static bool cb_save_data(const char *fileName, const void *data, int dataSize)
{
    (void)fileName;
    s_cb_save_data_calls++;
    if (dataSize == 4 && data) memcpy(s_cb_saved, data, 4);
    return dataSize == 4;
}

static char *cb_load_text(const char *fileName)
{
    (void)fileName;
    s_cb_load_text_calls++;
    char *p = (char *)MemAlloc(7);
    if (p) memcpy(p, "cbtext", 7);
    return p;
}

static bool cb_save_text(const char *fileName, const char *text)
{
    (void)fileName;
    s_cb_save_text_calls++;
    snprintf(s_cb_saved_text, sizeof(s_cb_saved_text), "%s", text ? text : "");
    return true;
}

int main(void)
{
    InitWindow(960, 544, "v2d raylib_core_gaps");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    const char *dir = v2d_user_dir();
    char path[256];

    /* ---- S16-T0: data utilities ---- */
    {
        const unsigned char abc[] = "abc";
        const unsigned char digits[] = "123456789";
        check("crc32", ComputeCRC32(digits, 9) == 0xcbf43926u &&
                           ComputeCRC32(abc, 3) == 0x352441c2u);
        uint32_t *md5 = ComputeMD5(abc, 3);
        check("md5", md5[0] == 0x98500190u && md5[1] == 0xb04fd23cu &&
                         md5[2] == 0x7d3f96d6u && md5[3] == 0x727fe128u);
        uint32_t *sha1 = ComputeSHA1(abc, 3);
        check("sha1", sha1[0] == 0xa9993e36u && sha1[4] == 0x9cd0d89du);
        uint32_t *sha256 = ComputeSHA256(abc, 3);
        check("sha256", sha256[0] == 0xba7816bfu && sha256[7] == 0xf20015adu);

        unsigned char raw[2048];
        for (int i = 0; i < (int)sizeof(raw); i++) raw[i] = (unsigned char)((i * 37) & 0xFF);
        int compSize = 0, decSize = 0;
        unsigned char *comp = CompressData(raw, (int)sizeof(raw), &compSize);
        unsigned char *dec = comp ? DecompressData(comp, compSize, &decSize) : NULL;
        check("deflate_roundtrip", comp != NULL && compSize > 0 && dec != NULL &&
                                       decSize == (int)sizeof(raw) &&
                                       memcmp(dec, raw, sizeof(raw)) == 0);
        if (comp) MemFree(comp);
        if (dec) MemFree(dec);

        int outSize = 0;
        char *enc = EncodeDataBase64((const unsigned char *)"Man", 3, &outSize);
        unsigned char *base = DecodeDataBase64("TWFu", &outSize);
        check("base64", enc != NULL && strcmp(enc, "TWFu") == 0 && base != NULL &&
                            outSize == 3 && memcmp(base, "Man", 3) == 0);
        if (enc) MemFree(enc);
        if (base) MemFree(base);

        unsigned char d3[3] = { 0xde, 0xad, 0xbe };
        snprintf(path, sizeof(path), "%s/core_data.h", dir);
        check("export_data_code", ExportDataAsCode(d3, 3, path));
        char *txt = LoadFileText(path);
        check("export_data_code_readback",
              txt != NULL && strstr(txt, "DataAsCode exporter v1.0") != NULL &&
                  strstr(txt, "#define CORE_DATA_DATA_SIZE     3") != NULL);
        UnloadFileText(txt);
    }

    /* ---- S16-T1: file text, names, paths, modtime ---- */
    {
        snprintf(path, sizeof(path), "%s/s16_text.txt", dir);
        check("save_text", SaveFileText(path, "hello world hello"));
        check("text_find", FileTextFindIndex(path, "world") == 6 &&
                               FileTextFindIndex(path, "missing") == -1);
        check("text_replace", FileTextReplace(path, "hello", "hi") == 0);
        char *txt = LoadFileText(path);
        check("text_replace_readback", txt != NULL && strcmp(txt, "hi world hi") == 0);
        UnloadFileText(txt);

        check("filename_valid", IsFileNameValid("ok.txt") && !IsFileNameValid("bad:name") &&
                                    !IsFileNameValid("...") && IsFileNameValid(""));
        check("file_hidden", IsFileHidden(".hidden") && IsFileHidden("dir/.x") &&
                                 !IsFileHidden("normal") && !IsFileHidden(".."));
        check("prev_dir", strcmp(GetPrevDirectoryPath(dir), "ux0:data") == 0);
        check("app_dir", strcmp(GetApplicationDirectory(), "app0:/") == 0);
        check("working_dir_default", strcmp(GetWorkingDirectory(), "app0:/") == 0);

        unsigned char payload[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
        snprintf(path, sizeof(path), "%s/s16_mtime.bin", dir);
        check("modtime_save", SaveFileData(path, payload, (int)sizeof(payload)));
        long mt = GetFileModTime(path);
        check("modtime_value", mt > 0);
        check("modtime_missing", GetFileModTime("ux0:data/VITD00001/no_such_file_xyz") == 0);

        /* ---- S16-T2: file I/O callbacks ---- */
        SetLoadFileDataCallback(cb_load_data);
        SetSaveFileDataCallback(cb_save_data);
        SetLoadFileTextCallback(cb_load_text);
        SetSaveFileTextCallback(cb_save_text);
        int cbsz = 0;
        unsigned char *cbd = LoadFileData("virtual.bin", &cbsz);
        check("callback_load_data", cbd != NULL && cbsz == 4 && memcmp(cbd, s_cb_payload, 4) == 0);
        UnloadFileData(cbd);
        check("callback_save_data", SaveFileData("virtual.bin", payload, 4) &&
                                        s_cb_save_data_calls == 1 &&
                                        memcmp(s_cb_saved, payload, 4) == 0);
        char *cbt = LoadFileText("virtual.txt");
        check("callback_load_text", cbt != NULL && strcmp(cbt, "cbtext") == 0);
        UnloadFileText(cbt);
        check("callback_save_text", SaveFileText("virtual.txt", "hello") &&
                                        strcmp(s_cb_saved_text, "hello") == 0);
        SetLoadFileDataCallback(NULL);
        SetSaveFileDataCallback(NULL);
        SetLoadFileTextCallback(NULL);
        SetSaveFileTextCallback(NULL);
        check("callback_clear", s_cb_load_data_calls == 1 && s_cb_load_text_calls == 1);
        int builtinSize = 0;
        unsigned char *builtin = LoadFileData("core_gaps/a.bin", &builtinSize);
        check("callback_cleared_builtin", builtin != NULL && builtinSize > 0);
        UnloadFileData(builtin);
    }

    /* ---- S16-T3: directories (app0 and ux0) ---- */
    {
        check("dir_count_app0", GetDirectoryFileCount("core_gaps") == 2);
        FilePathList list = LoadDirectoryFiles("core_gaps");
        check("dir_list_app0", list.count == 2 && list.paths != NULL &&
                                   list_contains(&list, "core_gaps/a.bin") &&
                                   list_contains(&list, "core_gaps/b.gif"));
        UnloadDirectoryFiles(list);

        char listDir[256], subDir[256], fileA[256], fileB[256], fileC[256];
        snprintf(listDir, sizeof(listDir), "%s/s16_list", dir);
        snprintf(subDir, sizeof(subDir), "%s/s16_list/sub", dir);
        snprintf(fileA, sizeof(fileA), "%s/s16_list/a.txt", dir);
        snprintf(fileB, sizeof(fileB), "%s/s16_list/b.bin", dir);
        snprintf(fileC, sizeof(fileC), "%s/s16_list/sub/c.txt", dir);
        check("mkdir_list", MakeDirectory(listDir) == 0 && MakeDirectory(subDir) == 0);
        check("files_create", SaveFileText(fileA, "a") && SaveFileData(fileB, "bb", 2) &&
                                  SaveFileText(fileC, "c"));
        check("dir_count_ux0", GetDirectoryFileCount(listDir) == 3);
        check("dir_count_files", GetDirectoryFileCountEx(listDir, "FILES*", false) == 2);
        check("dir_count_dirs", GetDirectoryFileCountEx(listDir, "DIRS*", false) == 1);
        check("dir_count_ext", GetDirectoryFileCountEx(listDir, ".txt", false) == 1 &&
                                   GetDirectoryFileCountEx(listDir, ".txt", true) == 2 &&
                                   GetDirectoryFileCountEx(listDir, "*.*", true) == 4);
        list = LoadDirectoryFilesEx(listDir, ".txt", true);
        check("dir_list_recursive", list.count == 2 && list_contains(&list, fileA) &&
                                        list_contains(&list, fileC));
        UnloadDirectoryFiles(list);
        list = LoadDirectoryFilesEx(listDir, "DIRS*", false);
        check("dir_list_dirs", list.count == 1 && list_contains(&list, subDir));
        UnloadDirectoryFiles(list);
        check("dir_missing", GetDirectoryFileCount("ux0:data/VITD00001/no_such_dir") == 0);
        list = LoadDirectoryFiles("ux0:data/VITD00001/no_such_dir");
        check("dir_missing_list", list.count == 0 && list.paths == NULL);
        UnloadDirectoryFiles(list);
    }

    /* ---- S16-T1: ChangeDirectory (virtual cwd) ---- */
    {
        char cwdDir[256], relBin[256], absBin[256], relTxt[256];
        snprintf(cwdDir, sizeof(cwdDir), "%s/s16_cwd", dir);
        snprintf(relBin, sizeof(relBin), "%s/s16_cwd/rel.bin", dir);
        snprintf(absBin, sizeof(absBin), "%s/s16_cwd/rel.bin", dir);
        snprintf(relTxt, sizeof(relTxt), "%s/s16_cwd/rel.txt", dir);
        check("mkdir_cwd", MakeDirectory(cwdDir) == 0);
        check("cd_valid", ChangeDirectory(cwdDir) == 0);
        check("cd_working_dir", strcmp(GetWorkingDirectory(), cwdDir) == 0);
        unsigned char payload[4] = { 9, 8, 7, 6 };
        check("cd_relative_save", SaveFileData("rel.bin", payload, 4));
        check("cd_relative_exists", FileExists(relBin) && absBin[0] != '\0');
        int sz = 0;
        unsigned char *data = LoadFileData("rel.bin", &sz);
        check("cd_relative_load", data != NULL && sz == 4 && memcmp(data, payload, 4) == 0);
        UnloadFileData(data);
        check("cd_relative_text", SaveFileText("rel.txt", "cwd text"));
        char *txt = LoadFileText("rel.txt");
        check("cd_relative_text_read", txt != NULL && strcmp(txt, "cwd text") == 0 &&
                                           FileExists(relTxt));
        UnloadFileText(txt);
        check("cd_missing_fails", ChangeDirectory("ux0:data/VITD00001/no_such_dir") == -1);
        check("cd_unchanged", strcmp(GetWorkingDirectory(), cwdDir) == 0);
    }

    /* ---- S16-T4: platform stubs ---- */
    {
        check("dropped_files", !IsFileDropped());
        FilePathList d = LoadDroppedFiles();
        check("dropped_list", d.count == 0 && d.paths == NULL);
        UnloadDroppedFiles(d);
        OpenURL("https://example.com");
        SwapScreenBuffer();
        check("platform_stubs", 1);
    }

    for (int frame = 0; frame < 120 && !WindowShouldClose(); frame++) {
        if (frame == 10) TakeScreenshot("core_gaps.png");
        BeginDrawing();
        ClearBackground((Color){ 16, 16, 24, 255 });
        DrawText("v2d S16 CORE / FILES / SYSTEM GAPS", 24, 28, 30, RAYWHITE);
        DrawText(TextFormat("PASS %d  FAIL %d", g_pass, g_fail), 24, 84, 24,
                 g_fail ? RED : GREEN);
        DrawText("hash | deflate | base64 | data-code | text | cwd | callbacks | dirs | stubs",
                 24, 140, 18, SKYBLUE);
        DrawText("exports: core_data.h | s16_text.txt | s16_list/ | s16_cwd/ | core_gaps.png",
                 24, 178, 18, LIGHTGRAY);
        EndDrawing();
    }

    TraceLog(LOG_INFO, "COREGAPS SUMMARY pass=%d fail=%d", g_pass, g_fail);
    v2d_request_close();
    CloseWindow();
    TraceLog(LOG_INFO, "COREGAPS shutdown complete");
    return g_fail ? 1 : 0;
}
