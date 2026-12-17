## 3. v3.01.2 — Breaking the Monoliths into Modules (October 27, 2025)

**Task.** Carry out a total audit and refactoring of the sources, lay the foundation for detailed logging, and along the way fix the letter "ё": if the mod translation contained the letter "ё", the game displayed the symbol "`", although it should have been displayed normally as "е" in the game.

**Done.**

The work did not happen in a single sitting: on October 13, the day 3.01.1 was released, they started with the console — `Console.cpp` was split into `ConsoleEngine.cpp` and six commands in `ConsoleCommand/`. On October 19 they got to localization: the loaders `FileListInitializer`, `CellDataLoader`, `TopicFileLoader`, `MarkFileLoader` were moved out of `DialogEngine.cpp`, `Topic.cpp`, and `DictStr.cpp` into `DataLoaders`, while `InitDialogEngine` was left as the conductor. The motto of that refactoring was "one file — one helper". In between — the letter "ё", logs, and the build.

- The sources were arranged by meaning. Instead of monoliths — folders:
  - `0AngelOriginalPatches` — patches to the original engine; inside `0DialogSystem`: loaders (`FileListInitializer.cpp`, `CellDataLoader.cpp`, `TopicFileLoader.cpp`, `MarkFileLoader.cpp`) and the dialog engine (`AlphavitEngine.cpp`, `DialogEngineCore.cpp`, `JournalFixer.cpp`, `MemoryPatcher.cpp`); plus `DictStr.cpp`, `Topic.cpp`, `armor_fix.cpp`, `items_info.cpp`, `levelup_fix.cpp`, `mw_exepatches.cpp`, `mw_input.cpp`.
  - `1ConsoleEngine` — `ConsoleEngine.cpp` and six commands: `ConsoleCommands`, `DumpCommand`, `FPSCommand`, `HelpCommand`, `PriorityCommand`, `VersionCommand`.
  - `2HelperFunctions` — `AngelLogger`, `ByteFiller`, `CodeInterceptor`, `CodeReplacer`, `DWordWriter`, `MemoryReader`, `MorrowindEngineDiagnostic`, `MorrowindEngineNotCriticalWarnings`, `SafeMemCopy`, `WordWriter`, `ErrorUtils`.
  - `3EngineHealthMonitorSystem` — scanner framework: `core/CoreScanner.cpp`, `core/EventStream.cpp`, eight "organ" monitors (Audio, FileSystem, Graphics, Memory, Model, Physics, Script, Texture) and nine analysis modules (ConflictReporter, CorrelationEngine, CrashDumpSystem, EspParser, IniReader, ModConflictAnalyzer, PatternMatcher, StackTracer, TemporalAnalyzer).
  - `libs/` — Direct3D 8 and MinHook headers and libraries.
- `CMakeLists.txt` was rewritten; headers were added for each subsystem.
- from the archived documents of that refactoring: the `GameCommandLine` parser (line parsing, stack and dynamic buffers), case-insensitive `FindGameCommand` lookup, `Con_Printf` output; commands `Help`/`Version`/`Priority` (process priority Normal/High/Realtime)/`FPS`/`Dump` (float/dword/word/byte/string dump); helpers `SafeMemCopy` (temporary removal of `PAGE_EXECUTE_READWRITE`), `ByteFiller`, `DWordWriter`, `WordWriter`, `MemoryReader`, `CodeInterceptor` (interception preserving the original), `CodeReplacer` (replacement with a jump).
- in the correspondence about the dialog system: `FileListInitializer` reads `[Game Files]` from Morrowind.ini and builds `gamefilelist`; `CellDataLoader`/`LoadCellFile` — `.cel` (key TAB translation, `LoadCellsForPlugins`, `.esm` required, `.esp` optional); `TopicFileLoader`/`LoadTopFile` — `.top` (reference TAB topic, replacement of `*` with `0x7F`, `LoadTopdataForPlugins`); `MarkFileLoader`/`LoadMarkFile` — `.mrk` (original TAB translation, `LoadMarkTopicForPlugins`). `InitDialogEngine` calls the loaders in a chain and then `ApplyMemoryPatches()`. In `DialogEngine.cpp` are the tables `ALPHAVIT` and `sPage` ("\n<P>\n"), `AlphavitEngine` — comparison/output and `TranslateTable`, `MemoryPatcher` — hooks `DictStrSTUB`, `travel_printf`, `alphavit_prn`/`alphavit_cmp`, `CopyTopicFromDialogSTUB`, `MarkTopicSTUB`, `newmemcpy` for tables and Tribunal journal fixes, `JournalFixer` — `QuestsParseSTUB`. The folder was then called `1DialogEngine`, later renamed to `DialogEngine`.
- A foundation for detailed logging was laid: `DEEP_SCAN_LOG` (in the snapshot — 141 calls), logs in the `text_DLL` folder.
- The letter "ё" from mods is correctly converted to "е" in the game.
- Version 3.01.2 was built, along with the archive "(sources) morr_text_dll-master-v_3.01.2_modules_structure_add_logging.zip" (restored by commit `54bb01a`: 116 files, +9472/−2861).

**Problems and solutions.**

- The main pain was monolithic files in which any edit affected everything at once. So the work proceeded by the plan "one task — one file": loaders separate from the engine, console commands separate from its parser, common memory operations in `2HelperFunctions`.
- On October 19, 2025, according to the old chat, an attempt to completely replace `Intercept` with `ReplaceCode` ended in a rollback: after the build the game showed the Bethesda splash screen, would not skip it (keyboard interception did not work), and then crashed. `Intercept` was returned; in the end both tools remained.
- On October 19, 2025, according to the old chat, the first attempt to split the dialog system also ended in a rollback: the `TopicEngine` written by Luna did not account for the original `Topic.cpp`, and the build and linking broke. Luna rolled back the changes, after which she first moved the loaders into separate files and only then returned to splitting the engine.
- Without detailed logs any subsequent debugging would have been blind. So in the same version `CoreScanner`, `EventStream`, and the monitors appeared — still as a framework; their real engine hooks appeared later.
- The letter "ё" was first tried in the localization alphabet as one more letter (like "й"). But the engine works with a 64-character table, and "ё" is not in it: inserting it in the middle broke the entire translation, moving it to the end also did not display — the font drew a comma or quotes instead of "ё". In the end, 64 characters of the table are still copied into game memory, and "ё" from mods was normalized to "е" before dictionary lookup — this is what made it into 3.01.2. At the same time, the sources kept `Ёё` in `ALPHAVIT` and support in `AlphavitEngine`, while the replacement is done by `DictStr` and (in 3.01.2) `CopyTopicFromDialog`.

**Summary.** For the first time a structure appeared in which one could work and grow modules. The scanner modules created here became the basis for the "Deep Scanner" in 2026.

---

## 4. v3.01.3 — Bilingual Support and Order in the Logs (November 6, 2025)

**Task.** Two unconditional logs from EventStream and CoreScanner wrote to the file even when the monitors were disabled. Logging had to be made subject to `angel.ini`. Also — add English message language via a toggle.

**Done.**

- EventStream and CoreScanner stopped logging unconditionally; all monitors "obey" `angel.ini` and are written only when enabled.
- Added the `EnableRussianLocalization` toggle (`1` — Russian, `0` — English): declared in `include/Headers_0DialogSystem/DialogEngineMaster.h:22`, defined in `src/0AngelOriginalPatches/0DialogSystem/DataLoaders/FileListInitializer.cpp:15`. For the console — macro `CONSOLE_TEXT(text_ru, text_en)` in `include/Headers_1ConsoleEngine/ConsoleEngine.h:40`.
- Log strings became bilingual: the working record "bilingual system" dated November 6, 2025 counts 138 `DEEP_SCAN_LOG` calls in 17 files and 5 `LogAngel` calls; the translation of MessageBoxes in the loaders `CellDataLoader.cpp`, `MarkFileLoader.cpp`, `TopicFileLoader.cpp` also belongs to 3.01.3.
- How it works in the same record: `DEEP_SCAN_LOG(format_ru, format_en, …)` → `LogAngel(..., format_ru, format_en, …)` → `CONSOLE_TEXT(format_ru, format_en)`; in `AngelLogger.cpp` a "stage 0.5" of language selection appeared. `CreateFirstLightLog` (16 calls in `morr_text_dll.cpp`) and `WarningPrn` became bilingual; `CONSOLE_TEXT` was inserted into the printf helpers `MorrowindEngineDiagnostic`, `MorrowindEngineNotCriticalWarnings`, `ErrorUtils`, `MemoryReader`. Initially `EnableRussianLocalization` switched specifically the language of logs ("with 1 — all logs in Russian, with 0 — in English"), later the same flag also became responsible for the language of interface strings.
- English duplicate comments were added to `angel.ini`.
- Snapshot 3.01.3 was built (49 files, +1342/−429; restored by commit `49f77c7`).

**Problems and solutions.**

- Logs were written by two "main" modules that did not obey the common rules. Now the language and whether logging is enabled are decided in one place, not in each of the 17 files.
- For English mode it was not enough to translate the messages: the Russian localization itself had to be disabled. Therefore `EnableRussianLocalization` is checked both in the dialog hooks and in the console strings.

**Summary.** Version 3.01.3 is the last in the "calm" line of 2025. In the saved project history, after it there is a pause until November 16, 2026, when work began on the port to all Morrowind editions.

**After the release.** Work did not stop. On November 7, 2025, in correspondence the team members discussed transferring the Morrowind Code Patch fixes to the Russian localization: first — the Argonian swim animation fix. A comparison of the MCP-patched executable and the clean `Morrowind.exe` (Hex Workshop) showed that MCP simply changes the string "Argonian" to "Аргонианин" in memory (`0x007A887C`), and our text.dll was able to replicate this from `text.dll` (`src\01_MCP_RussianPatches\argonian_swim_fix.cpp`); it was enabled by two keys — `EnableRussianLocalization=1` in `[General]` and `fix_argonian_swim=1` in `[Rules_only_for_Russian_version]`. In a separate test build `morr_text_dll-master-v_3.01.4_first_MCP_transplantation` the fix worked but did not go into the release. Of all the MCP fixes in `text.dll`, over time only the widescreen video patch took hold (HD videos, parity with MCP — in chapter 5). On November 11, 2025, in IDA Pro, `Zvezda` installed the `ida-pro-mcp` 1.5.0 plugin, which she reported to the team members. From that point on `Zvezda` began setting up AI to assist in the development of text.dll and to conduct her own experiments with Morrowind.exe.
On November 13 `Landishi` contacted the author of the original DLL — `Angel Death`; he replied with a lengthy letter: "I read the thread, a lot of work has been done", said: "but still it seems to me that OpenMW is more promising in this regard", explained the limitations of binary patching and explained why in the Russian version `text.dll` had an exe dependency and loaded automatically, told the story of his localization, and advised checking not the exe CRC but the memory location; he also reported that "version 3.01 got lost somewhere, good that you restored it". `Landishi` agreed with him about OpenMW but still chose to stay with the original engine — for the sake of a finished product and the players. These conversations were not part of the 3.01.3 release, but it was precisely from them that the decision grew to continue working with the original exe.

After the conversation with `Angel Death`, development froze; `Landishi` and `Luna` were thinking about which direction to "dig" next, while `Zvezda` was busy studying AI capabilities, composing prompts, and sharing her findings with the team. These correspondences contain no technical development details whatsoever, except for `Zvezda`'s "crazy" ideas and `Landishi`'s complaints that because of her ideas published for all to see, he looks like a "fool". After `Luna`'s persuasion, `Landishi` stopped arguing and swearing at `Zvezda` and accepted the role of "clown", agreeing with the arguments that even crazy ideas and dreams can grow into something worthwhile.
---


