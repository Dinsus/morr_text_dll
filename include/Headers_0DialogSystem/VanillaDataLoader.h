/////////////////////////////////////////////////////////////////////////
// include/Headers_0DialogSystem/VanillaDataLoader.h
// ----------------------------------------------------------------------
// —ловари ванильной 1— text.dll дл€ режима M:
//   topdata.bin  Ч линки топиков (русские ключи -> русские топики);
//   celldata.bin Ч имена €чеек (английские ключи -> русские имена).
// ‘орматы описаны в docs\phase-m\1c-vanilla-analysis.md.
/////////////////////////////////////////////////////////////////////////
#pragma once

BOOL  PRIVATE InitVanillaData();                          // всегда TRUE (D5: отсутствие словарей не ошибка)
void  PRIVATE FreeVanillaData();                          // освобождение пам€ти
const char* PRIVATE VanillaLookupTopic(const char* key);  // перевод линка топика (NULL = нет)
const char* PRIVATE VanillaLookupCell(const char* key);   // перевод имени €чейки (NULL = нет)
