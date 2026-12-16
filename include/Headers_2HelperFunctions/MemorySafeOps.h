// include/Headers_2HelperFunctions/MemorySafeOps.h - Главный заголовок для безопасных операций с памятью
#pragma once
#include <windows.h>

/////////////////////////////////////////////////////////////////////////////
// ОБЪЯВЛЕНИЯ ВСЕХ ФУНКЦИЙ БЕЗОПАСНЫХ ОПЕРАЦИЙ С ПАМЯТЬЮ
// --------------------------------------------------------------------------
// Центральный заголовок для всех модулей-помощников
/////////////////////////////////////////////////////////////////////////////

// Безопасное копирование памяти
VOID* PRIVATE newmemcpy(DWORD lpDest, DWORD lpSource, int len);

// Заполнение памяти байтами
VOID* PRIVATE FillBytes(DWORD lpDest, BYTE ch, int len=1);

// Запись DWORD в память
VOID* PRIVATE PutDWord(DWORD lpDest, DWORD ch);

// Запись WORD в память  
VOID* PRIVATE PutWord(DWORD lpDest, WORD ch);

// Безопасное чтение памяти с логированием
BOOL PRIVATE SafeReadMemory(DWORD address, void* buffer, int size);

// Перехват кода
BOOL PRIVATE Intercept(int instruction, DWORD lpSource, DWORD lpDest, int len);

// Замена кода
BOOL PRIVATE ReplaceCode(int instruction, DWORD lpSource, DWORD lpDest, int len);

/////////////////////////////////////////////////////////////////////////////
// КОНСТАНТЫ И СТРУКТУРЫ
// --------------------------------------------------------------------------
// Общие определения для всех модулей
/////////////////////////////////////////////////////////////////////////////

// Константы инструкций для патчинга
#define INST_JMP  0xE9    // Инструкция JMP
#define INST_CALL 0xE8    // Инструкция CALL
#define INST_NOP  0x90    // Инструкция NOP
/////////////////////////////////////////////////////////////////////////////