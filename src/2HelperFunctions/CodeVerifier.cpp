// src/2HelperFunctions/CodeVerifier.cpp - проверка байтов Morrowind.exe
#include "stdafx.h"
#include "Headers_2HelperFunctions/CodeVerifier.h"
#include <windows.h>
#include <string.h>

static BOOL IsReadableProtect( DWORD protect )
{
	if ( protect & PAGE_GUARD ) return FALSE;
	DWORD base = protect & 0xFF;
	return base == PAGE_READONLY || base == PAGE_READWRITE ||
		   base == PAGE_EXECUTE_READ || base == PAGE_EXECUTE_READWRITE ||
		   base == PAGE_WRITECOPY || base == PAGE_EXECUTE_WRITECOPY;
}

BOOL PRIVATE ReadProcessBytes( DWORD address, BYTE* buffer, int length )
{
	if ( !address || !buffer || length <= 0 || length > 4096 )
		return FALSE;

	MEMORY_BASIC_INFORMATION memInfo;
	if ( !VirtualQuery( (void*)address, &memInfo, sizeof( memInfo ) ) )
		return FALSE;
	if ( memInfo.State != MEM_COMMIT )
		return FALSE;
	if ( !IsReadableProtect( memInfo.Protect ) )
		return FALSE;

	DWORD regionStart = (DWORD)memInfo.BaseAddress;
	DWORD regionSize  = (DWORD)memInfo.RegionSize;
	if ( regionStart + regionSize < address + (DWORD)length )
		return FALSE;

	SIZE_T read = 0;
	if ( !ReadProcessMemory( GetCurrentProcess(), (LPCVOID)address, buffer, (SIZE_T)length, &read ) )
		return FALSE;
	return read == (SIZE_T)length;
}

BOOL PRIVATE IsAddressInsideMainImage( DWORD address )
{
	HMODULE module = GetModuleHandleA( NULL );
	if ( !module ) return FALSE;

	PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)module;
	if ( dos->e_magic != IMAGE_DOS_SIGNATURE ) return FALSE;

	PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)( (BYTE*)module + dos->e_lfanew );
	if ( nt->Signature != IMAGE_NT_SIGNATURE ) return FALSE;

	DWORD imageBase = nt->OptionalHeader.ImageBase;
	DWORD imageSize = nt->OptionalHeader.SizeOfImage;
	return address >= imageBase && address < imageBase + imageSize;
}

BOOL PRIVATE IsAddressExecutable( DWORD address )
{
	MEMORY_BASIC_INFORMATION memInfo;
	if ( !VirtualQuery( (void*)address, &memInfo, sizeof( memInfo ) ) )
		return FALSE;
	if ( memInfo.State != MEM_COMMIT ) return FALSE;
	if ( memInfo.Protect & PAGE_GUARD ) return FALSE;

	DWORD base = memInfo.Protect & 0xFF;
	return base == PAGE_EXECUTE || base == PAGE_EXECUTE_READ ||
		   base == PAGE_EXECUTE_READWRITE || base == PAGE_EXECUTE_WRITECOPY;
}

BOOL PRIVATE VerifyBytes( DWORD address, const BYTE* expected, int length )
{
	if ( !expected || length <= 0 || length > 64 )
		return FALSE;

	BYTE actual[64];
	if ( !ReadProcessBytes( address, actual, length ) )
		return FALSE;

	return memcmp( actual, expected, (size_t)length ) == 0;
}

static void FormatByteDump( const BYTE* bytes, int length, char* out, size_t outSize )
{
	out[0] = 0;
	for ( int i = 0; i < length; i++ )
	{
		char item[8];
		sprintf_s( item, sizeof( item ), "%02X ", bytes[i] );
		strcat_s( out, outSize, item );
	}
}

void PRIVATE LogSignatureMismatch( const CodeSignature& signature )
{
	BYTE actual[64];
	memset( actual, 0, sizeof( actual ) );
	char expectedDump[256];
	char actualDump[256];
	int len = signature.length;
	if (len < 0) len = 0;
	if (len > (int)sizeof(actual)) len = (int)sizeof(actual);

	ReadProcessBytes( signature.address, actual, len );
	FormatByteDump( signature.expected, len, expectedDump, sizeof( expectedDump ) );
	FormatByteDump( actual, len, actualDump, sizeof( actualDump ) );

	ANGEL_LOG( TEXT_RUEN( "VERIFY: сигнатура '%s' (0x%08X) не совпала. Ожидалось: %s| Получено: %s",
						  "VERIFY: signature '%s' (0x%08X) mismatch. Expected: %s| Got: %s" ),
			   signature.name, signature.address, expectedDump, actualDump );
}

BOOL PRIVATE VerifySignature( const CodeSignature& signature )
{
	if ( VerifyBytes( signature.address, signature.expected, signature.length ) )
		return TRUE;

	LogSignatureMismatch( signature );
	return FALSE;
}

int PRIVATE CountMatchedSignatures( const CodeSignature* signatures, int count )
{
	if ( !signatures || count <= 0 )
		return 0;

	int matched = 0;
	for ( int i = 0; i < count; i++ )
	{
		if ( VerifyBytes( signatures[i].address, signatures[i].expected, signatures[i].length ) )
			matched++;
	}
	return matched;
}
/////////////////////////////////////////////////////////////////////////////
