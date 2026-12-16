// include/Headers_2HelperFunctions/CodeVerifier.h
// Проверка подлинности кода и данных Morrowind.exe перед патчингом.
#pragma once
#include <windows.h>
/////////////////////////////////////////////////////////////////////////////
// ЗАЧЕМ ЭТО НУЖНО
// --------------------------------------------------------------------------
// Адреса хуков в этой программе абсолютные. Если Morrowind.exe окажется
// другой сборки (иная версия, сильный сторонний патч, "оптимизатор"),
// запись по старым адресам испортит чужой код. Перед каждым патчем
// сверяем реальные байты с эталоном.
/////////////////////////////////////////////////////////////////////////////

struct CodeSignature
{
	const char*	name;		// Имя для журнала
	DWORD		address;	// Абсолютный адрес в образе Morrowind.exe
	const BYTE*	expected;	// Ожидаемые байты
	int			length;		// Сколько байт сверять
};

// Чтение памяти текущего процесса с проверкой региона
BOOL PRIVATE ReadProcessBytes(DWORD address, BYTE* buffer, int length);

// Адрес принадлежит образу основного исполняемого файла (Morrowind.exe)
BOOL PRIVATE IsAddressInsideMainImage(DWORD address);

// Страница памяти исполняемая (туда можно ставить хук)
BOOL PRIVATE IsAddressExecutable(DWORD address);

// Сверка байтов по адресу с образцом
BOOL PRIVATE VerifyBytes(DWORD address, const BYTE* expected, int length);

// Сверка сигнатуры с записью несовпадения в журнал
BOOL PRIVATE VerifySignature(const CodeSignature& signature);

// Сколько сигнатур из таблицы совпало
int PRIVATE CountMatchedSignatures(const CodeSignature* signatures, int count);

// Подробный лог несовпадения (ожидаемые и реальные байты)
void PRIVATE LogSignatureMismatch(const CodeSignature& signature);
/////////////////////////////////////////////////////////////////////////////
