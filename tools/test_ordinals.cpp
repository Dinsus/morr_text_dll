#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int (__cdecl *Fn1)(char*, const char*);
typedef int (__cdecl *Fn2)(char*, int);
typedef int (__cdecl *Fn3)(const char*, const char*, int);
typedef char* (__cdecl *Fn4)(const char*);
typedef int (__cdecl *Fn5)(char*, const char*, const char*, DWORD, DWORD, DWORD);

static unsigned char* loadfile(const char* name, size_t* psize)
{
    FILE* f = fopen(name, "rb");
    if (!f) { printf("FAIL open %s\n", name); exit(3); }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char* p = (unsigned char*)malloc((size_t)n + 1);
    if (!p) exit(4);
    fread(p, 1, (size_t)n, f); fclose(f);
    *psize = (size_t)n;
    return p;
}

static const char* str_at(const unsigned char* top, size_t top_size, unsigned long off)
{
    if (off >= top_size) { printf("FAIL str_at OOB\n"); exit(5); }
    return (const char*)(top + off);
}

int main(int argc, char** argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 3) { printf("usage: test_ordinals.exe <dll> <ours|1c>\n"); return 2; }
    int ours = (strcmp(argv[2], "ours") == 0);
    HMODULE h = LoadLibraryA(argv[1]);
    if (!h) { printf("FAIL LoadLibrary err=%lu\n", GetLastError()); return 6; }
    Fn1 t1 = (Fn1)(void*)GetProcAddress(h, (LPCSTR)1);
    Fn2 t2 = (Fn2)(void*)GetProcAddress(h, (LPCSTR)2);
    Fn3 t3 = (Fn3)(void*)GetProcAddress(h, (LPCSTR)3);
    Fn4 t4 = (Fn4)(void*)GetProcAddress(h, (LPCSTR)4);
    Fn5 t5 = (Fn5)(void*)GetProcAddress(h, (LPCSTR)5);
    if (!t1 || !t2 || !t3 || !t4 || !t5) { printf("FAIL ordinals t1=%p t2=%p t3=%p t4=%p t5=%p\n", t1, t2, t3, t4, t5); return 7; }
    printf("ordinals OK\n");

    /* text_2 */
    char b[64];
    int r;
    r = t2(b, 0xC8); printf("t2 C8: [%s] ret=0x%02X\n", b, r);
    r = t2(b, 0xDA); printf("t2 DA: [%s] ret=0x%02X\n", b, r);
    r = t2(b, 0xC0); printf("t2 C0: [%s] ret=0x%02X\n", b, r);

    /* text_3 */
    static const char I0[2] = {(char)0xC8, 0};
    static const char I1[2] = {(char)0xC9, 0};
    static const char Ya0[2] = {(char)0xDA, 0};
    static const char Ya1[2] = {(char)0xDB, 0};
    static const char A0[2] = {(char)0xC0, 0};
    static const char A1[2] = {(char)0xC1, 0};
    static const char a0[2] = {(char)0xE0, 0};
    printf("t3 I/Ya: %d\n", t3(I0, I1, 1));
    printf("t3 Ya/Ya: %d\n", t3(Ya0, Ya1, 1));
    printf("t3 a/A: %d\n", t3(a0, A0, 1));
    printf("t3 A/B: %d\n", t3(A0, A1, 1));
    printf("t3 B/A: %d\n", t3(A1, A0, 1));
    printf("t3 abc/abd n=3: %d\n", t3("abc", "abd", 3));

    /* text_4: celldata.bin */
    size_t csz; unsigned char* cd = loadfile("celldata.bin", &csz);
    unsigned long ccnt = *(unsigned long*)(cd + 0);
    unsigned long koff = *(unsigned long*)(cd + 4 + 0);
    unsigned long voff = *(unsigned long*)(cd + 4 + 4);
    const char* ckey = str_at(cd, csz, koff);
    const char* cval = str_at(cd, csz, voff);
    printf("cell key=[%s] expected=[%s]\n", ckey, cval);
    const char* got = t4(ckey);
    printf("t4 found: [%s] match=%d\n", got, (got && strcmp(got, cval) == 0));
    const char* unk = t4("ZzzQqqXxx");
    printf("t4 unknown: [%s] same_ptr=%d\n", unk ? unk : "(null)", unk && strcmp(unk, "ZzzQqqXxx") == 0);
    const char* rus = t4(A0); /* 0xC0 first byte -> passthrough */
    printf("t4 passthrough: same_ptr=%d\n", rus == A0);

    /* text_1: topdata.bin */
    size_t tsz; unsigned char* td = loadfile("topdata.bin", &tsz);
    unsigned long nn = *(unsigned long*)(td + 0);
    unsigned long offn = *(unsigned long*)(td + 4);
    unsigned long np = *(unsigned long*)(td + 8);
    unsigned long offp = *(unsigned long*)(td + 12);
    unsigned long keyoff = *(unsigned long*)(td + offp + 0);
    unsigned long validx = *(unsigned long*)(td + offp + 4);
    const char* tkey = str_at(td, tsz, keyoff);
    const char* tval = str_at(td, tsz, *(unsigned long*)(td + offn + 4 * validx));
    printf("topic key=[%s] expected=[%s]\n", tkey, tval);
    char d1[512]; char d2[512];
    sprintf(d1, "%s#tail", tkey);
    int rr = t1(d2, d1);
    printf("t1 ret=%d dest=[%s] match=%d\n", rr, d2, strcmp(d2, tval) == 0);
    if (ours) printf("t1 ret==keylen (1C parity): %d\n", rr == (int)strlen(tkey));

    /* text_5 */
    char b5[512];
    int r5 = t5(b5, "%s|%s|%d", ckey, (DWORD)(uintptr_t)"AAA", 42, 0);
    sprintf(d1, "%s|AAA|42", cval);
    printf("t5 ret=%d [%s] expect=[%s] match=%d\n", r5, b5, d1, strcmp(b5, d1) == 0);

    free(cd); free(td);
    printf("DONE\n");
    return 0;
}
