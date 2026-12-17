// tools/he_crash_host.cpp - тестовый хост харнесса 1.3 (HealthEngine).
// Грузит text.dll (ANGEL_TEST_BUILD-сборка ставит crash-фильтр по [Test] CrashNow=1)
// и падает ПОСЛЕ LoadLibrary. Крашить ВНУТРИ DllMain нельзя: исключение ловится SEH
// загрузчика (LdrpCallInitRoutine), LoadLibrary возвращает NULL, а наш
// UnhandledExceptionFilter не вызывается - ни отчёта, ни дампа.
#include <windows.h>
#include <stdio.h>

int main(int argc, char** argv)
{
    const char* dll = (argc > 1) ? argv[1] : "text.dll";
    HMODULE h = LoadLibraryA(dll);
    if (!h)
    {
        printf("FAIL LoadLibrary %s err=%lu\n", dll, GetLastError());
        return 6;
    }
    printf("DLL loaded, crash in 300 ms...\n");
    fflush(stdout);
    Sleep(300);
    volatile int* pNull = (volatile int*)0;
    *pNull = 0xDEAD; // намеренный Access Violation вне DllMain
    return 0;
}
