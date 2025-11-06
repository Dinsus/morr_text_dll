// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/StackTracer.cpp
#include "stdafx.h"
#include <windows.h>
#include <dbghelp.h>
#include <sstream> // Для удобного формирования строки
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/StackTracer.h"
#pragma comment(lib, "dbghelp.lib") // Указываем линковщику использовать dbghelp.lib
/////////////////////////////////////////////////////////////////////////////
// GetStackTrace
// --------------------------------------------------------------------------
// "Нейросканер": читает цепочку мыслей (стек вызовов) в момент сбоя.
/////////////////////////////////////////////////////////////////////////////
std::string GetStackTrace(PCONTEXT pContext)
{
    std::stringstream ss; // Будем собирать результат здесь
    HANDLE process = GetCurrentProcess();
    HANDLE thread = GetCurrentThread();
    // Инициализируем "переводчик" адресов в имена.
    // TRUE - значит, что он попытается загрузить все доступные символы.
    if (!SymInitialize(process, NULL, TRUE))
    {
        return CONSOLE_TEXT(
            "[Ошибка: не удалось инициализировать SymInitialize]",
            "[Error: Failed to initialize SymInitialize]"
        );
    }
    STACKFRAME64 stackFrame = {};
    stackFrame.AddrPC.Offset = pContext->Eip;
    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrStack.Offset = pContext->Esp;
    stackFrame.AddrStack.Mode = AddrModeFlat;
    stackFrame.AddrFrame.Offset = pContext->Ebp;
    stackFrame.AddrFrame.Mode = AddrModeFlat;
    ss << "\n--- " << CONSOLE_TEXT(
        "Трассировка Стека Вызовов (Цепочка событий)",
        "Call Stack Trace (Event Chain)"
    ) << " ---\n";
    // Проходим по стеку вверх, кадр за кадром
    for (ULONG frame = 0; frame < 100; frame++) // Ограничимся 100 кадрами для безопасности
    {
        if (!StackWalk64(IMAGE_FILE_MACHINE_I386, process, thread, &stackFrame, pContext, NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL))
        {
            break; // Стек закончился или произошла ошибка
        }
        // --- Получаем имя функции из адреса ---
        DWORD64 displacement = 0;
        char buffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME * sizeof(TCHAR)];
        PSYMBOL_INFO pSymbol = (PSYMBOL_INFO)buffer;
        pSymbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        pSymbol->MaxNameLen = MAX_SYM_NAME;
        if (SymFromAddr(process, stackFrame.AddrPC.Offset, &displacement, pSymbol))
        {
            ss << "  [" << frame << "] " << pSymbol->Name << "() +0x" << std::hex << displacement << std::dec;
        }
        else
        {
            ss << "  [" << frame << "] 0x" << std::hex << stackFrame.AddrPC.Offset << std::dec << CONSOLE_TEXT(
                    " (неизвестная функция)",
                    " (unknown function)"
            );
        }
        // --- Получаем имя файла и номер строки (если доступны символы .pdb) ---
        IMAGEHLP_LINE64 line;
        line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
        DWORD lineDisplacement = 0;
        if (SymGetLineFromAddr64(process, stackFrame.AddrPC.Offset, &lineDisplacement, &line))
        {
            ss << CONSOLE_TEXT(
                " в ",
                " at "
            ) << line.FileName << ":" << line.LineNumber;
        }
        ss << "\n";
    }
    SymCleanup(process); // Освобождаем ресурсы "переводчика"
    return ss.str();
}
/////////////////////////////////////////////////////////////////////////////