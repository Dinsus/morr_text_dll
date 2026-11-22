Text.dll 3.02.2 HealthEngine + SaveCleaner (2026) — универсальная сборка для русских версий Morrowind (1С)
================================================================================

Состав архива:
  text.dll              - сама DLL (класть рядом с Morrowind.exe)
  angel.ini             - настройки (рядом с Morrowind.exe, БЕЗ BOM, UTF-8; ключи ASCII)
  binkw32.dll 1.8s      - видео-библиотека (заменить старую 1.5a при наличии)
  topdata.bin           - словарь топиков для чистой M (корень игры)
  celldata.bin          - словарь ячеек для чистой M (корень игры)
  HealthEngineSystem.txt - описание мониторов Глубинного Сканера (для мододелов)
  SaveCleaner.txt       - описание очистителя сейвов (для игроков и мододелов)
  versions_RU.txt       - история версий (русский)
  versions_EN.txt       - история версий (английский)
  readme_ru.txt         - этот файл
  readme_en.txt         - то же на английском

Поддерживаемые версии (определяются автоматически по CRC exe):
  M       - Morrowind 1.2.0722 (чистая, 1С)
  MT      - Morrowind+Tribunal 1.3.1029 (1С)
  MB      - Morrowind+Bloodmoon 1.6.1820 (1С)
  MTB     - Morrowind+Tribunal+Bloodmoon 1.6.1820 (полное издание 1С (M+T+B))
  + Morrowind.exe с Morrowind Code Patch (MCP)

УСТАНОВКА — какие файлы в какую версию игры класть:
--------------------------------------------------------------------------------
Все файлы кладутся в КОРЕНЬ ИГРЫ (в папку с Morrowind.exe), кроме справки
HealthEngineSystem.txt — её можно положить куда угодно (она просто для чтения).

  Версия игры                Нужные файлы
  -------------------------- --------------------------------------------------
  M (чистая 1.2.0722)        text.dll, angel.ini, topdata.bin, celldata.bin,
                             binkw32.dll (заменить старую 1.5a)
  MT (1.3.1029)              text.dll, angel.ini, binkw32.dll (заменить 1.5a)
  MB (1.6.1820)              text.dll, angel.ini, binkw32.dll (заменить 1.5a)
  MTB (1.6.1820)        text.dll, angel.ini, binkw32.dll (заменить 1.5a)
  + MCP (патченный exe)      то же, что для своей базовой версии (M/MT/MB/MTB)

ВАЖНО:
  - topdata.bin и celldata.bin нужны ТОЛЬКО чистой M: в этой версии перевод
    работает через ванильные словари. В MT/MB/MTB вместо них используются
    файлы переводов Data Files (*.cel/*.top/*.mrk) — их text.dll подхватывает сам.
  - binkw32.dll из архива — версия 1.8s: нужна для роликов в высоком разрешении
    (HD-патч). Если в папке игры уже лежит binkw32.dll 1.5a — замените его.
  - angel.ini должен быть БЕЗ BOM в кодировке UTF-8; Version=M/MT/MB/MTB можно
    не указывать — версия определяется автоматически по CRC exe.
  - Все диагностические системы по умолчанию ВЫКЛЮЧЕНЫ — игра работает как раньше.

Что нового в 3.02.2 (SaveCleaner, 22.11.2026):
  Новый модуль SaveCleaner — сейвы чистятся прямо в игре, без внешних программ.
  После каждого сохранения (F5, меню, автосейв) text.dll проверяет файл сейва
  и удаляет «грязь», которую обычно чистят сторонними утилитами (Wrye Mash
  и т.п.): битые удаления (bad deletes), осиротевшие контейнеры (orphan
  contents), мусорные записи удалённых модов (debris records) и
  продублированные списки уровней (overriding leveled lists). Перед каждой
  перезаписью создаётся резервная копия <имя>.ess.scbak.
  Включение: секция [SaveCleaner] в angel.ini; по умолчанию ВЫКЛЮЧЕНО
  (Enabled=0). Подробности, ключи и логи — в SaveCleaner.txt.
  Алгоритмы очистки повторяют «Repair All» из Wrye Mash (Morrowind Modding
  Wiki / проект Wrye Mash) — паритет проверен на реальных сейвах.

Что нового в 3.02.1 (HealthEngine3 — финал, 22.11.2026):
  Фаза HealthEngine3 завершена (G.2-G.7): полный аудит всех мониторов против
  реальных функций движка (закрыты слепые зоны: чтение из BSA-архивов, смены
  внешних клеток, выгрузка геометрии, отпечаток MGE XE), сейв-инспектор
  (состав каждого сохранения), гигиена куч после загрузки (HeapHygiene) и
  сторож памяти (WatchdogPrivateMB) с внутриигровым предупреждением —
  ключи описаны в angel.ini.

Что нового в 3.02 (HealthEngine3, 21.11.2026):
  Все мониторы стали «глубокими» (имена файлов/текстур/звуков/скриптов/клеток,
  счётчики создано/освобождено, ТОП-списки) + три новых:
  - ObjectCollisionMonitor — коллизии предметов (позиции, сетка, ошибки);
  - CellLoadMonitor — загрузка клеток (имена, референсы, времена);
  - SaveLoadMonitor — сохранения/загрузки (имя, тип, время, размер,
    «сколько памяти НЕ вернулось после Load»).
  CrashDumpSystem активирован; ловушка «тихого» выхода.

Что нового в 3.02 (HealthEngine):
  Доведён до рабочего состояния «Глубинный Сканер» (3EngineHealthMonitorSystem):
  - логгер без аллокаций на горячем пути, буферизация (0% оверхеда по FPS-замеру);
  - CrashDumpSystem: текстовый отчёт + полный минидамп при вылете;
  - мониторы: FileSystem (CreateFileA/W, «файл не найден»), Memory (куча,
    double-free, рост памяти), Graphics (D3D8: FPS, device lost), Audio
    (DirectSound-прокси), Model (.nif), Texture (.dds), Script (VM, «бесконечный
    цикл»), Physics (коллизионная сетка, «вне мира»);
  - аналитика: PatternMatcher, TemporalAnalyzer, CorrelationEngine «Пророк»,
    ConflictReporter (conflicts_<дата>.txt), EspParser (статистика модов);
  - EventStream: ринг-буфер 8192 событий + consumer-поток (text_DLL\eventstream\);
  - ключи angel.ini: Enable / enableScanner / EnableAll (секция [DeepScanner]);
  - все движковые хуки — только после байтовой проверки (VerifyBytes),
    3 версии exe (M/MT/MB+MTB) покрыты tools\verify_layout.py;
  - долгие тесты: 4 установки × 25 мин — без утечек (WorkingSet стабилен).

Файлы диагностики (появляются только при включении):
  00_text_dll_first_light.log              - инициализация/выгрузка DLL
  savecleaner.log                          - журнал очистителя сейвов (SaveCleaner)
  Saves\*.ess.scbak                        - резервные копии сейвов перед чисткой
  log_session_crash_<дата>.txt             - отчёт о вылете
  text_DLL\CrashDumps\Morrowind_Crash_*.dmp - минидамп
  text_DLL\text_DLL_logs\log_*.txt         - логи модулей
  text_DLL\eventstream\eventstream_*.log   - поток событий
  text_DLL\reports\conflicts_<дата>.txt    - отчёт о конфликтах модов

Подробные описания всех ключей — в самом angel.ini (RU/EN).
Документация разработчика: docs\health-engine\ в репозитории.
