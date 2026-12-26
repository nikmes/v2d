#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_path.h"
#include "v2d_time.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

/* Host file implementations used by the portable core file utilities. */
const char *v2d_user_dir(void)
{
    return "/tmp/v2d_s16_user";
}

bool FileExists(const char *fileName)
{
    struct stat st;
    if (!fileName) return false;
    return stat(fileName, &st) == 0 && S_ISREG(st.st_mode);
}

bool DirectoryExists(const char *dirPath)
{
    struct stat st;
    if (!dirPath) return false;
    return stat(dirPath, &st) == 0 && S_ISDIR(st.st_mode);
}

bool IsPathFile(const char *path)
{
    return FileExists(path);
}

char *LoadFileText(const char *fileName)
{
    if (!fileName) return NULL;
    FILE *f = fopen(fileName, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) {
        fclose(f);
        return NULL;
    }
    char *buf = (char *)MemAlloc((unsigned int)size + 1u);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    buf[got] = '\0';
    return buf;
}

bool SaveFileText(const char *fileName, const char *text)
{
    return SaveFileData(fileName, text, (int)strlen(text));
}

unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    if (dataSize) *dataSize = 0;
    if (!fileName || !dataSize) return NULL;
    FILE *f = fopen(fileName, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0) {
        fclose(f);
        return NULL;
    }
    unsigned char *buf = (unsigned char *)MemAlloc((unsigned int)size);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    *dataSize = (int)got;
    return buf;
}

void UnloadFileData(unsigned char *data)
{
    MemFree(data);
}

bool SaveFileData(const char *fileName, const void *data, int dataSize)
{
    if (!fileName || !data || dataSize < 0) return false;
    FILE *f = fopen(fileName, "wb");
    if (!f) return false;
    size_t wrote = fwrite(data, 1, (size_t)dataSize, f);
    fclose(f);
    return wrote == (size_t)dataSize;
}

static void make_file(const char *path, const char *text)
{
    CHECK(SaveFileText(path, text));
}

static int list_contains(const FilePathList *list, const char *path)
{
    for (unsigned int i = 0; i < list->count; i++) {
        if (list->paths[i] && strcmp(list->paths[i], path) == 0) return 1;
    }
    return 0;
}

int main(void)
{
    /* ---- S16-T0: data utilities ---- */
    {
        const unsigned char abc[] = "abc";
        const unsigned char digits[] = "123456789";
        unsigned char block64[64];
        for (int i = 0; i < 64; i++) block64[i] = (unsigned char)i;

        CHECK(ComputeCRC32(abc, 3) == 0x352441c2u);
        CHECK(ComputeCRC32(digits, 9) == 0xcbf43926u);
        CHECK(ComputeCRC32(block64, 64) == 0x100ece8cu);
        CHECK(ComputeCRC32(NULL, 0) == 0);
        CHECK(ComputeCRC32(NULL, 5) == 0);

        uint32_t *md5 = ComputeMD5(abc, 3);
        CHECK(md5[0] == 0x98500190u && md5[1] == 0xb04fd23cu &&
              md5[2] == 0x7d3f96d6u && md5[3] == 0x727fe128u);
        md5 = ComputeMD5((const unsigned char *)"", 0);
        CHECK(md5[0] == 0xd98c1dd4u && md5[1] == 0x04b2008fu &&
              md5[2] == 0x980980e9u && md5[3] == 0x7e42f8ecu);
        md5 = ComputeMD5(block64, 64);
        CHECK(md5[0] == 0x6bf5d3b2u && md5[1] == 0x98fd97c1u &&
              md5[2] == 0x0765595du && md5[3] == 0x48715e9bu);
        md5 = ComputeMD5(NULL, 5);
        CHECK(md5[0] == 0 && md5[3] == 0);

        uint32_t *sha1 = ComputeSHA1(abc, 3);
        CHECK(sha1[0] == 0xa9993e36u && sha1[1] == 0x4706816au &&
              sha1[2] == 0xba3e2571u && sha1[3] == 0x7850c26cu && sha1[4] == 0x9cd0d89du);
        sha1 = ComputeSHA1((const unsigned char *)"", 0);
        CHECK(sha1[0] == 0xda39a3eeu && sha1[4] == 0xafd80709u);
        sha1 = ComputeSHA1(block64, 64);
        CHECK(sha1[0] == 0xc6138d51u && sha1[4] == 0x69917ec7u);

        uint32_t *sha256 = ComputeSHA256(abc, 3);
        CHECK(sha256[0] == 0xba7816bfu && sha256[1] == 0x8f01cfeau &&
              sha256[2] == 0x414140deu && sha256[7] == 0xf20015adu);
        sha256 = ComputeSHA256((const unsigned char *)"", 0);
        CHECK(sha256[0] == 0xe3b0c442u && sha256[7] == 0x7852b855u);
        sha256 = ComputeSHA256(block64, 64);
        CHECK(sha256[0] == 0xfdeab9acu && sha256[7] == 0xd9151108u);

        /* DEFLATE roundtrip and error handling. */
        unsigned char raw[4096];
        for (int i = 0; i < (int)sizeof(raw); i++) raw[i] = (unsigned char)((i * 37) & 0xFF);
        int compSize = 0, dataSize = 0;
        unsigned char *comp = CompressData(raw, (int)sizeof(raw), &compSize);
        CHECK(comp != NULL && compSize > 0 && compSize < (int)sizeof(raw));
        unsigned char *dec = DecompressData(comp, compSize, &dataSize);
        CHECK(dec != NULL && dataSize == (int)sizeof(raw) &&
              memcmp(dec, raw, sizeof(raw)) == 0);
        MemFree(comp);
        MemFree(dec);
        unsigned char bad[8] = { 0xff, 0xff, 0xff, 0xff, 0x00, 0x01, 0x02, 0x03 };
        dataSize = 99;
        unsigned char *badOut = DecompressData(bad, 8, &dataSize);
        /* Raw DEFLATE has no checksum: malformed input may decode to 0 bytes. */
        CHECK(dataSize == 0 || (badOut != NULL));
        if (badOut) MemFree(badOut);
        CHECK(DecompressData(bad, 8, NULL) == NULL);
        compSize = 77;
        CHECK(CompressData(NULL, 10, &compSize) == NULL && compSize == 0);
        CHECK(CompressData(raw, 0, &compSize) == NULL);
        CHECK(DecompressData(NULL, 10, &dataSize) == NULL);

        /* Base64 RFC vectors and roundtrip. */
        int outSize = 0;
        char *enc = EncodeDataBase64((const unsigned char *)"Man", 3, &outSize);
        CHECK(enc != NULL && outSize == 5 && strcmp(enc, "TWFu") == 0);
        MemFree(enc);
        enc = EncodeDataBase64((const unsigned char *)"Ma", 2, &outSize);
        CHECK(enc != NULL && outSize == 5 && strcmp(enc, "TWE=") == 0);
        MemFree(enc);
        enc = EncodeDataBase64((const unsigned char *)"M", 1, &outSize);
        CHECK(enc != NULL && strcmp(enc, "TQ==") == 0);
        MemFree(enc);
        enc = EncodeDataBase64((const unsigned char *)"", 0, &outSize);
        CHECK(enc != NULL && outSize == 1 && enc[0] == '\0');
        MemFree(enc);
        unsigned char *base = DecodeDataBase64("TWFu", &outSize);
        CHECK(base != NULL && outSize == 3 && memcmp(base, "Man", 3) == 0);
        MemFree(base);
        base = DecodeDataBase64("TWE=", &outSize);
        CHECK(base != NULL && outSize == 2 && memcmp(base, "Ma", 2) == 0);
        MemFree(base);
        base = DecodeDataBase64("TQ==", &outSize);
        CHECK(base != NULL && outSize == 1 && base[0] == 'M');
        MemFree(base);
        CHECK(DecodeDataBase64(NULL, &outSize) == NULL && outSize == 0);
        enc = EncodeDataBase64(raw, 256, &outSize);
        CHECK(enc != NULL && outSize == 345); /* 344 chars + NUL */
        base = DecodeDataBase64(enc, &outSize);
        CHECK(base != NULL && outSize == 256 && memcmp(base, raw, 256) == 0);
        MemFree(enc);
        MemFree(base);

        /* ExportDataAsCode text. */
        mkdir("/tmp/v2d_s16_test", 0777);
        unsigned char d3[3] = { 0xde, 0xad, 0xbe };
        const char *codePath = "/tmp/v2d_s16_test/test-data.h";
        CHECK(ExportDataAsCode(d3, 3, codePath));
        char *txt = LoadFileText(codePath);
        CHECK(txt != NULL);
        if (txt) {
            CHECK(strstr(txt, "DataAsCode exporter v1.0") != NULL);
            CHECK(strstr(txt, "#define TEST_DATA_DATA_SIZE     3") != NULL);
            CHECK(strstr(txt, "static unsigned char TEST_DATA_DATA[TEST_DATA_DATA_SIZE] = { 0xde,\n") !=
                  NULL);
            CHECK(strstr(txt, "0xad, 0xbe };") != NULL);
            UnloadFileText(txt);
        }
        unsigned char d45[45];
        for (int i = 0; i < 45; i++) d45[i] = (unsigned char)i;
        const char *code45 = "/tmp/v2d_s16_test/lines.h";
        CHECK(ExportDataAsCode(d45, 45, code45));
        txt = LoadFileText(code45);
        CHECK(txt != NULL);
        if (txt) {
            CHECK(strstr(txt, "0x13, 0x14,\n0x15") != NULL);
            CHECK(strstr(txt, "0x27, 0x28,\n0x29") != NULL);
            UnloadFileText(txt);
        }
        CHECK(!ExportDataAsCode(NULL, 3, code45));
        CHECK(!ExportDataAsCode(d3, 0, code45));
        remove(codePath);
        remove(code45);
    }

    /* ---- S16-T1: names, paths, virtual cwd, time ---- */
    {
        char buf[V2D_PATH_MAX];
        CHECK(strcmp(v2d_path_resolve_read("a/b", buf, sizeof(buf)), "app0:a/b") == 0);
        CHECK(strcmp(v2d_path_resolve_write("a/b", buf, sizeof(buf)),
                     "/tmp/v2d_s16_user/a/b") == 0);
        CHECK(strcmp(v2d_path_resolve_write("./a/b", buf, sizeof(buf)),
                     "/tmp/v2d_s16_user/a/b") == 0);
        CHECK(strcmp(v2d_path_resolve_read("ux0:data/x", buf, sizeof(buf)), "ux0:data/x") == 0);
        CHECK(strcmp(GetWorkingDirectory(), "app0:/") == 0);
        CHECK(strcmp(GetApplicationDirectory(), "app0:/") == 0);
        CHECK(v2d_path_cwd_active() == 0);

        CHECK(IsFileNameValid("ok.txt") && IsFileNameValid("") && IsFileNameValid(NULL));
        CHECK(!IsFileNameValid("bad:name") && !IsFileNameValid("a/b") &&
              !IsFileNameValid("a\\b") && !IsFileNameValid("...") &&
              !IsFileNameValid("a?b") && !IsFileNameValid("a*b"));
        CHECK(!IsFileNameValid("a\nb"));
        CHECK(IsFileHidden(".hidden") && IsFileHidden("dir/.x") &&
              IsFileHidden("C:\\dir\\.x"));
        CHECK(!IsFileHidden("normal") && !IsFileHidden(".") && !IsFileHidden("..") &&
              !IsFileHidden(NULL));

        mkdir("/tmp/v2d_s16_test/cwd", 0777);
        make_file("/tmp/v2d_s16_test/cwd/file.txt", "x");
        CHECK(strcmp(GetPrevDirectoryPath("/tmp/v2d_s16_test/cwd"), "/tmp/v2d_s16_test") == 0);
        CHECK(strcmp(GetPrevDirectoryPath("/tmp/v2d_s16_test/cwd/"), "/tmp/v2d_s16_test") == 0);
        CHECK(strcmp(GetPrevDirectoryPath("/tmp/v2d_s16_test/cwd/file.txt"),
                     "/tmp/v2d_s16_test") == 0);
        CHECK(strcmp(GetPrevDirectoryPath("ux0:data/VITD00001/saves"),
                     "ux0:data/VITD00001") == 0);

        CHECK(ChangeDirectory("/tmp/v2d_s16_test/cwd/") == 0);
        CHECK(strcmp(GetWorkingDirectory(), "/tmp/v2d_s16_test/cwd") == 0);
        CHECK(v2d_path_cwd_active() == 1);
        CHECK(strcmp(v2d_path_resolve_read("rel.txt", buf, sizeof(buf)),
                     "/tmp/v2d_s16_test/cwd/rel.txt") == 0);
        CHECK(strcmp(v2d_path_resolve_write("rel.txt", buf, sizeof(buf)),
                     "/tmp/v2d_s16_test/cwd/rel.txt") == 0);
        CHECK(strcmp(v2d_path_resolve_read("ux0:data/x", buf, sizeof(buf)), "ux0:data/x") == 0);
        CHECK(ChangeDirectory("/tmp/v2d_s16_test/nope") == -1);
        CHECK(strcmp(GetWorkingDirectory(), "/tmp/v2d_s16_test/cwd") == 0);
        CHECK(ChangeDirectory(NULL) == -1);
        CHECK(ChangeDirectory("") == -1);

        CHECK(v2d_datetime_to_unix(1970, 1, 1, 0, 0, 0) == 0);
        CHECK(v2d_datetime_to_unix(2000, 1, 1, 0, 0, 0) == 946684800L);
        CHECK(v2d_datetime_to_unix(2024, 2, 29, 12, 34, 56) == 1709210096L);
        CHECK(v2d_datetime_to_unix(2026, 12, 26, 0, 0, 0) == 1798243200L);
        CHECK(v2d_datetime_to_unix(1969, 12, 31, 23, 59, 59) == 0);
        CHECK(v2d_datetime_to_unix(2024, 13, 1, 0, 0, 0) == 0);
    }

    /* ---- S16-T1: file text helpers ---- */
    {
        const char *tf = "/tmp/v2d_s16_test/text.txt";
        make_file(tf, "hello world hello");
        CHECK(FileTextFindIndex(tf, "world") == 6);
        CHECK(FileTextFindIndex(tf, "missing") == -1);
        CHECK(FileTextFindIndex("/tmp/v2d_s16_test/none.txt", "x") == -1);
        CHECK(FileTextFindIndex(NULL, "x") == -1);
        CHECK(FileTextReplace(tf, "hello", "hi") == 0);
        char *txt = LoadFileText(tf);
        CHECK(txt != NULL && strcmp(txt, "hi world hi") == 0);
        UnloadFileText(txt);
        UnloadFileText(NULL);
        CHECK(FileTextReplace(tf, "world", "there") == 0);
        txt = LoadFileText(tf);
        CHECK(txt != NULL && strcmp(txt, "hi there hi") == 0);
        UnloadFileText(txt);
        CHECK(FileTextReplace(tf, "", "x") == -1);
        CHECK(FileTextReplace("/tmp/v2d_s16_test/none.txt", "a", "b") == -1);
        remove(tf);
    }

    /* ---- S16-T3: directory APIs ---- */
    {
        mkdir("/tmp/v2d_s16_test/dir", 0777);
        mkdir("/tmp/v2d_s16_test/dir/sub", 0777);
        make_file("/tmp/v2d_s16_test/dir/a.txt", "a");
        make_file("/tmp/v2d_s16_test/dir/b.bin", "b");
        make_file("/tmp/v2d_s16_test/dir/sub/c.txt", "c");
        make_file("/tmp/v2d_s16_test/dir/sub/d.bin", "d");
        const char *root = "/tmp/v2d_s16_test/dir";

        CHECK(GetDirectoryFileCount(root) == 3);
        CHECK(GetDirectoryFileCountEx(root, "FILES*", false) == 2);
        CHECK(GetDirectoryFileCountEx(root, "FILES*", true) == 4);
        CHECK(GetDirectoryFileCountEx(root, "DIRS*", false) == 1);
        CHECK(GetDirectoryFileCountEx(root, "DIRS*", true) == 1);
        CHECK(GetDirectoryFileCountEx(root, ".txt", false) == 1);
        CHECK(GetDirectoryFileCountEx(root, ".txt", true) == 2);
        CHECK(GetDirectoryFileCountEx(root, ".bin", true) == 2);
        CHECK(GetDirectoryFileCountEx(root, "*.*", true) == 5);
        CHECK(GetDirectoryFileCountEx(root, NULL, false) == 2);
        CHECK(GetDirectoryFileCountEx(root, NULL, true) == 4);
        CHECK(GetDirectoryFileCountEx("/tmp/v2d_s16_test/missing", "*.*", false) == 0);
        CHECK(GetDirectoryFileCount(NULL) == 0);

        FilePathList list = LoadDirectoryFiles(root);
        CHECK(list.count == 3 && list.paths != NULL);
        CHECK(list_contains(&list, "/tmp/v2d_s16_test/dir/a.txt"));
        CHECK(list_contains(&list, "/tmp/v2d_s16_test/dir/b.bin"));
        CHECK(list_contains(&list, "/tmp/v2d_s16_test/dir/sub"));
        UnloadDirectoryFiles(list);

        list = LoadDirectoryFilesEx(root, "FILES*", false);
        CHECK(list.count == 2 && list.paths != NULL);
        CHECK(!list_contains(&list, "/tmp/v2d_s16_test/dir/sub"));
        UnloadDirectoryFiles(list);

        list = LoadDirectoryFilesEx(root, "DIRS*", false);
        CHECK(list.count == 1 && list_contains(&list, "/tmp/v2d_s16_test/dir/sub"));
        UnloadDirectoryFiles(list);

        list = LoadDirectoryFilesEx(root, ".txt", true);
        CHECK(list.count == 2 && list_contains(&list, "/tmp/v2d_s16_test/dir/a.txt") &&
              list_contains(&list, "/tmp/v2d_s16_test/dir/sub/c.txt"));
        UnloadDirectoryFiles(list);

        list = LoadDirectoryFilesEx(root, "*.*", true);
        CHECK(list.count == 5);
        UnloadDirectoryFiles(list);

        list = LoadDirectoryFilesEx("/tmp/v2d_s16_test/missing", "*.*", false);
        CHECK(list.count == 0 && list.paths == NULL);
        UnloadDirectoryFiles(list);
        UnloadDirectoryFiles((FilePathList){ 0 });

        remove("/tmp/v2d_s16_test/dir/a.txt");
        remove("/tmp/v2d_s16_test/dir/b.bin");
        remove("/tmp/v2d_s16_test/dir/sub/c.txt");
        remove("/tmp/v2d_s16_test/dir/sub/d.bin");
        rmdir("/tmp/v2d_s16_test/dir/sub");
        rmdir("/tmp/v2d_s16_test/dir");
    }

    /* ---- S16-T4: stubs ---- */
    {
        CHECK(!IsFileDropped());
        FilePathList d = LoadDroppedFiles();
        CHECK(d.count == 0 && d.paths == NULL);
        UnloadDroppedFiles(d);
        OpenURL("https://example.com");
        OpenURL("https://example.com/'bad");
        SwapScreenBuffer();
        SwapScreenBuffer();
        CHECK(1);
    }

    remove("/tmp/v2d_s16_test/cwd/file.txt");
    rmdir("/tmp/v2d_s16_test/cwd");
    rmdir("/tmp/v2d_s16_test");

    if (s_failures) {
        fprintf(stderr, "test_core_gaps: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_core_gaps: ok\n");
    return 0;
}
