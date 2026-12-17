// tools/he_load_host.cpp - стенд проверки text.dll без Morrowind.exe.
// Фаза 2.2: хост грузит test-сборку text.dll (ANGEL_TEST_BUILD) с [Test] ScannerRun=1,
// ждёт N секунд и корректно выгружает DLL -> Unload() -> ShutdownCoreScanner() ->
// итоги сессии мониторов попадают в логи. В отличие от Stop-Process -Force,
// выгрузка происходит штатно, поэтому итоги можно проверять автоматически.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        printf("usage: he_load_host.exe <text.dll> [seconds]\n");
        return 2;
    }
    DWORD seconds = (argc >= 3) ? (DWORD)atoi(argv[2]) : 10;

    HMODULE hDll = LoadLibraryA(argv[1]);
    if (hDll == NULL)
    {
        printf("FAIL LoadLibrary, GetLastError=%lu\n", GetLastError());
        return 6;
    }
    printf("DLL loaded, waiting %lu sec...\n", seconds);
    Sleep(seconds * 1000);

    // Фаза 5.4: режим 'exit' воспроизводит штатный выход ИГРЫ (WM_CLOSE -> exit ->
    // ExitProcess): выходим из процесса БЕЗ FreeLibrary. DLL_PROCESS_DETACH при
    // ExitProcess приходит так же, но потоки-аналитики к этому моменту уже убиты,
    // поэтому итоги сессии могут не дописаться (баг «итогов при штатном выходе»).
    if (argc >= 3 && strcmp(argv[2], "exit") == 0)
    {
        printf("exit mode: calling ExitProcess(0) WITHOUT FreeLibrary...\n");
        ExitProcess(0);
    }

    if (!FreeLibrary(hDll))
    {
        printf("FAIL FreeLibrary, GetLastError=%lu\n", GetLastError());
        return 7;
    }
    Sleep(1000); // даём финальному флашу логов дописаться
    printf("OK: DLL unloaded cleanly.\n");
    return 0;
}