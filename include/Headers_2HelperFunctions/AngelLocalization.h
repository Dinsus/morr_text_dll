// include/Headers_2HelperFunctions/AngelLocalization.h
// Билингвальный стандарт Text.dll (см. UNIVERSAL_BilingualPlan.md)
#pragma once

// ЕДИНЫЙ ФЛАГ ЯЗЫКА ДЛЯ ВСЕХ МОДУЛЕЙ text.dll
// Каноническое объявление: include\Headers_0DialogSystem\DialogEngineMaster.h (extern bool g_EnableRussianLocalization;)
// Тело переменной: src\0AngelOriginalPatches\0DialogSystem\DataLoaders\FileListInitializer.cpp
// Объявление продублировано здесь (как в ConsoleEngine.h), чтобы заголовок оставался самодостаточным
// и не тянул зависимости диалоговой системы (savecleaner_selftest собирается без неё).
extern bool g_EnableRussianLocalization;

// Универсальный выбор пользовательской строки: TEXT_RUEN("Русский текст", "English text")
// Тернарник над готовыми литералами: нулевой оверхед, ini в горячих путях не читается.
// Применение: game_popup_print, MessageBox, Con_Printf, форматные строки логов (выбор ДО подстановки аргументов).
#define TEXT_RUEN(text_ru, text_en) (g_EnableRussianLocalization ? (text_ru) : (text_en))
