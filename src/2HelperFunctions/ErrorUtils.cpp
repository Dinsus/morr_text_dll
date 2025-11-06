// src/2HelperFunctions/ErrorUtils.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_2HelperFunctions/ErrorUtils.h"
/////////////////////////////////////////////////////////////////////////////
// Вспомогательная функция для получения строки ошибки
/////////////////////////////////////////////////////////////////////////////
const char* GetLastErrorString()
{
    static char buffer[256];
    DWORD errorCode = GetLastError();
    if (FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                    NULL, errorCode, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                    buffer, sizeof(buffer), NULL) == 0)
    {
        //  БИЛИНГВАЛЬНОЕ РЕЗЕРВНОЕ СООБЩЕНИЕ
        const char* errorFormat = CONSOLE_TEXT(
            "Код ошибки: %lu",
            "Error code: %lu"
        );
        sprintf_s(buffer, sizeof(buffer), errorFormat, errorCode);
    }
    
    return buffer;
}
/////////////////////////////////////////////////////////////////////////////