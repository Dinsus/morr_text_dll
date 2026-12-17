# ===============================================================================
# ||         "Атлас Сборки" для text.dll v3.01.2+ (Angel's Edition)           	||
# ===============================================================================

# --- ЭТАП 0: Автоматическая настройка генератора ---
if(NOT CMAKE_GENERATOR)
    set(CMAKE_GENERATOR "Visual Studio 17 2022" CACHE INTERNAL "")
endif()

if(NOT CMAKE_GENERATOR_PLATFORM)
    set(CMAKE_GENERATOR_PLATFORM "Win32" CACHE INTERNAL "")
endif()

# --- ЭТАП 1: Определение Проекта и Среды ---
project(morr_text_dll)
cmake_minimum_required(VERSION 2.8)
cmake_policy(SET CMP0069 NEW)  # IPO/LTCG: соблюдать INTERPROCEDURAL_OPTIMIZATION (иначе CMake молча игнорирует /GL)

# --- ЭТАП 2: Настройка Конфигураций Сборки ---
# Определяем наши кастомные конфигурации:
#   Release - для стабильной игры.
#   ReleaseProtect - специальная сборка с дополнительной защитой.
if(CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_CONFIGURATION_TYPES Debug Release ReleaseProtect CACHE STRING "Custom build configurations" FORCE)
endif()

# Устанавливаем флаги компиляции для максимальной производительности
set(CMAKE_CXX_FLAGS_RELEASE "/MT /O2 /Ob2 /D NDEBUG /D _CRT_SECURE_NO_WARNINGS /D _CRT_NONSTDC_NO_WARNINGS /D _SILENCE_STDEXT_HASH_DEPRECATION_WARNINGS /wd4102 /wd4018 /wd4996 /wd4477 /wd4008")
set(CMAKE_CXX_FLAGS_RELEASEPROTECT ${CMAKE_CXX_FLAGS_RELEASE} " /D AngelPROTECT")
set(CMAKE_SHARED_LINKER_FLAGS_RELEASEPROTECT ${CMAKE_SHARED_LINKER_FLAGS_RELEASE})
set(CMAKE_EXE_LINKER_FLAGS_RELEASEPROTECT ${CMAKE_EXE_LINKER_FLAGS_RELEASE})

# Исходники (.cpp/.h) хранятся в Windows-1251. Фиксируем кодировку явно, чтобы
# сборка не зависела от системной ANSI-кодовой страницы машины (RU/EN, CI).
if(MSVC)
    add_compile_options(/source-charset:windows-1251 /execution-charset:windows-1251)
endif()

# --- ЭТАП 3: Определение Путей к Заголовочным Файлам ---
# Указываем компилятору, где искать "нервную систему" нашего проекта (.h файлы)
include_directories(
    include                                             						# Основные заголовки (stdafx, mw_layout)
	include/Headers_0DialogSystem												# Заголовки Модульных систем диалога и локализации
    include/Headers_1ConsoleEngine                        						# Заголовки Модульной Консоли
    include/Headers_2HelperFunctions                      						# Заголовки Хелперов и Диагностики
    include/Headers_3EngineHealthMonitorSystem/Core       						# Ядро "Глубинного Сканера"
    include/Headers_3EngineHealthMonitorSystem/Modules_organs 					# "Органы чувств" Сканера
    include/Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics # "Мозг" Сканера
    include/Headers_4SaveCleaner                                              	# SaveCleaner (пост-обработка сейвов)
	include/Headers_4OverlayInjector/											# Steam Overlay
    libs/minhook/include                                						# Заголовок для MinHook
	libs/d3d8/include															# Заголовок для D3D8
)
# Указываем компилятору, где искать заголовки проекта и внешних библиотек.
include_directories(
    ${CMAKE_SOURCE_DIR}/include                                                                     # Основные заголовки (stdafx, mw_layout)
	${CMAKE_SOURCE_DIR}/include/Headers_0DialogSystem												# Заголовки Модульных систем диалога и локализации
    ${CMAKE_SOURCE_DIR}/include/Headers_1ConsoleEngine                                              # Заголовки Модульной Консоли
    ${CMAKE_SOURCE_DIR}/include/Headers_2HelperFunctions                                            # Заголовки Хелперов и Диагностики
    ${CMAKE_SOURCE_DIR}/include/Headers_3EngineHealthMonitorSystem/Core                             # Ядро "Глубинного Сканера"
    ${CMAKE_SOURCE_DIR}/include/Headers_3EngineHealthMonitorSystem/Modules_organs                   # "Органы чувств" Сканера
    ${CMAKE_SOURCE_DIR}/include/Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics # "Мозг" Сканера
    ${CMAKE_SOURCE_DIR}/include/Headers_4SaveCleaner                                                  # SaveCleaner (пост-обработка сейвов)
	${CMAKE_SOURCE_DIR}/include/Headers_4OverlayInjector/					 						# Steam Overlay
    ${CMAKE_SOURCE_DIR}/libs/minhook/include                                                        # Заголовки MinHook
    ${CMAKE_SOURCE_DIR}/libs/d3d8/include                                                           # Заголовки D3D8
)

# --- ЭТАП 4: Перечисление Всех "Органов" Проекта (.cpp файлы) ---
# Собираем в единый список все исходные файлы, которые станут "телом" нашей DLL.
set(SOURCE_DLL 
    
    # --- Ядро DLL (Главная папка) ---
    src/morr_text_dll.cpp       # Точка входа, главный "мозг" DLL
    src/crc32.cpp               # Утилита для проверки версии игры
    src/mw_layout.cpp           # "Анатом", заполняющий адреса памяти
    src/stdafx.cpp              # Технический файл для быстрой компиляции
    src/Console.cpp             # Координатор, передающий управление нашей модульной консоли

    # --- 0. Оригинальные Патчи (Наследие) ---
    src/0AngelOriginalPatches/armor_fix.cpp
    src/0AngelOriginalPatches/items_info.cpp
    src/0AngelOriginalPatches/levelup_fix.cpp
    src/0AngelOriginalPatches/mw_exepatches.cpp
    src/0AngelOriginalPatches/mw_input.cpp
    
	
	# --- 1. Локализация и система диалогов (Усовершенствованное наследие) ---
	src/0AngelOriginalPatches/0DialogSystem/DialogEngine.cpp
	src/0AngelOriginalPatches/0DialogSystem/DictStr.cpp
	src/0AngelOriginalPatches/0DialogSystem/Topic.cpp
	# 1a. Функции загрузсчики для локализация и системы диалогов (Модульная система)
	src/0AngelOriginalPatches/0DialogSystem/DataLoaders/CellDataLoader.cpp
	src/0AngelOriginalPatches/0DialogSystem/DataLoaders/FileListInitializer.cpp
	src/0AngelOriginalPatches/0DialogSystem/DataLoaders/MarkFileLoader.cpp
	src/0AngelOriginalPatches/0DialogSystem/DataLoaders/TopicFileLoader.cpp
	# 1b. Модули локализация и системы диалогов
	src/0AngelOriginalPatches/0DialogSystem/DialogEngine/AlphavitEngine.cpp
	src/0AngelOriginalPatches/0DialogSystem/DialogEngine/DialogEngineCore.cpp
	src/0AngelOriginalPatches/0DialogSystem/DialogEngine/JournalFixer.cpp
	src/0AngelOriginalPatches/0DialogSystem/DialogEngine/MemoryPatcher.cpp
	# 1c. Экспортный режим M (ванильный Morrowind 1.2.0722)
	src/0AngelOriginalPatches/0DialogSystem/VanillaExports.cpp
	src/0AngelOriginalPatches/0DialogSystem/VanillaDataLoader.cpp
    
    # --- 2. Модульная Консоль ---
    src/1ConsoleEngine/ConsoleEngine.cpp                    # Ядро-парсер консоли
    src/1ConsoleEngine/ConsoleCommand/ConsoleCommands.cpp   # Реестр всех команд
    src/1ConsoleEngine/ConsoleCommand/DumpCommand.cpp		# Команда .dump
    src/1ConsoleEngine/ConsoleCommand/FPSCommand.cpp		# Команда .fps
    src/1ConsoleEngine/ConsoleCommand/HelpCommand.cpp		# Команда .help
    src/1ConsoleEngine/ConsoleCommand/PriorityCommand.cpp	# Команда .priority
    src/1ConsoleEngine/ConsoleCommand/VersionCommand.cpp	# Команда .version
    
    # --- 3. Модульные Хелперы и Диагностика ---
    src/2HelperFunctions/AngelLogger.cpp
    src/2HelperFunctions/ByteFiller.cpp
    src/2HelperFunctions/CodeInterceptor.cpp
    src/2HelperFunctions/CodeReplacer.cpp
    src/2HelperFunctions/DWordWriter.cpp
    src/2HelperFunctions/MemoryReader.cpp
    src/2HelperFunctions/MorrowindEngineDiagnostic.cpp
    src/2HelperFunctions/MorrowindEngineNotCriticalWarnings.cpp
    src/2HelperFunctions/SafeMemCopy.cpp
    src/2HelperFunctions/WordWriter.cpp
	src/2HelperFunctions/ErrorUtils.cpp
	src/2HelperFunctions/CodeVerifier.cpp
	src/2HelperFunctions/FatalErrorReporter.cpp
	
	# --- 4. "Глубинный Сканер" (Система Мониторинга Здоровья) ---
    # 4a. Ядро Сканера
	src/3EngineHealthMonitorSystem/core/CoreScanner.cpp
	src/3EngineHealthMonitorSystem/core/EventStream.cpp
    
    # 4b. "Органы чувств" (Мониторы)
    src/3EngineHealthMonitorSystem/Modules_organs/AudioMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/CellLoadMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/FileSystemMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/GraphicsMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/ModelMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/PhysicsMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/ObjectCollisionMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/ScriptMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/SaveLoadMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/TextureMonitor.cpp
    src/3EngineHealthMonitorSystem/Modules_organs/MgeFootprintMonitor.cpp
    
    # 4c. "Мозг" (Анализ и Диагностика)
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ConflictReporter.cpp
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CorrelationEngine.cpp
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CrashDumpSystem.cpp
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/EspParser.cpp
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/IniReader.cpp
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ModConflictAnalyzer.cpp
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/PatternMatcher.cpp
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/StackTracer.cpp
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/TemporalAnalyzer.cpp
	src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/MemoryLeakAnalyzer.cpp

    # --- 5. SaveCleaner (пост-обработка сейвов, HealthEngine4) ---
    src/4SaveCleaner/SaveCleaner.cpp
    src/4SaveCleaner/EssParser.cpp
    src/4SaveCleaner/EsmReader.cpp
    src/4SaveCleaner/EsmRematch.cpp
    src/4SaveCleaner/SaveRepair.cpp
	
	
)

# --- ЭТАП 5: Создание Библиотеки ---
# Собираем "тело" (.cpp) и "кожу" (.rc) в единый организм - нашу text.dll
add_library(text SHARED ${SOURCE_DLL} ${CMAKE_SOURCE_DIR}/morr_text_dll.rc ${CMAKE_SOURCE_DIR}/morr_text_dll.def)

# --- ЭТАП 6: Подключение Внешних "Органов" (Библиотек) ---
# Указываем линковщику, где найти библиотеку MinHook
link_directories(
	${CMAKE_SOURCE_DIR}/libs/minhook/lib
	${CMAKE_SOURCE_DIR}/libs/d3d8/lib
)

# "Пришиваем" к нашей DLL необходимые системные и сторонние библиотеки
target_link_libraries(text 
    Shlwapi.lib         									# Для работы с путями файлов (используется в логгерах)
   ${CMAKE_SOURCE_DIR}/libs/minhook/lib/minhook.x86.lib     # Наш "хирургический набор" для установки хуков
    DbgHelp.lib         									# Для создания дампов и трассировки стека
    dxguid.lib          									# IID_IDirectSound* для AudioMonitor (COM-прокси)
)

set_target_properties(text PROPERTIES
    INTERPROCEDURAL_OPTIMIZATION FALSE # паритет с боевой сборкой: все релизы (3.02.1 CA2A5BDD и ранее) собирались БЕЗ /GL;/LTCG
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
)

# Специфические для цели каталоги include (предпочтительнее глобальных include_directories)
target_include_directories(text PUBLIC
    ${CMAKE_SOURCE_DIR}/include
	${CMAKE_SOURCE_DIR}/include/Headers_0DialogSystem
    ${CMAKE_SOURCE_DIR}/include/Headers_1ConsoleEngine
    ${CMAKE_SOURCE_DIR}/include/Headers_2HelperFunctions
    ${CMAKE_SOURCE_DIR}/include/Headers_3EngineHealthMonitorSystem/Core
    ${CMAKE_SOURCE_DIR}/include/Headers_3EngineHealthMonitorSystem/Modules_organs
    ${CMAKE_SOURCE_DIR}/include/Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics
    ${CMAKE_SOURCE_DIR}/include/Headers_4SaveCleaner
    ${CMAKE_SOURCE_DIR}/libs/minhook/include
    ${CMAKE_SOURCE_DIR}/libs/d3d8/include
)

# --- SaveCleaner SelfTest (консольный EXE, НЕ входит в text.dll) ---
# Проверяет РЕАЛЬНЫЙ код EssParser.cpp + SaveRepair.cpp на мутированной копии
# сейва (оригинал на диске не трогается). Сборка: --target savecleaner_selftest
# В CI собирается как compile-check; запуск требует реальный .ess и Data Files.
# Самотест опционален: если папка tools/SaveCleanerSelfTest отсутствует
# (частичный checkout, форк без tools, релизный архив без самотеста),
# цель пропускается, чтобы не валить конфигурацию text.dll.
if(EXISTS "${CMAKE_SOURCE_DIR}/tools/SaveCleanerSelfTest/main.cpp")
    add_executable(savecleaner_selftest
        tools/SaveCleanerSelfTest/main.cpp
        src/4SaveCleaner/EssParser.cpp
        src/4SaveCleaner/EsmReader.cpp
        src/4SaveCleaner/EsmRematch.cpp
        src/4SaveCleaner/SaveRepair.cpp
    )
    set_target_properties(savecleaner_selftest PROPERTIES EXCLUDE_FROM_ALL TRUE)
    target_include_directories(savecleaner_selftest PRIVATE
        ${CMAKE_SOURCE_DIR}/tools/SaveCleanerSelfTest/stub_include   # stub stdafx.h ПЕРВЫМ — не тянет ядро
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/include/Headers_4SaveCleaner
        ${CMAKE_SOURCE_DIR}/include/Headers_2HelperFunctions
    )
    set_target_properties(savecleaner_selftest PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded"
    )
    target_link_libraries(savecleaner_selftest PRIVATE Shlwapi.lib)
else()
    message(STATUS "savecleaner_selftest: tools/SaveCleanerSelfTest/main.cpp не найден — цель пропущена")
endif()