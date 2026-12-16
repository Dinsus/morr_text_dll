// src/2HelperFunctions/FatalErrorReporter.cpp - отложенные сообщения об ошибках
#include "stdafx.h"
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include "Headers_2HelperFunctions/FatalErrorReporter.h"

static char				g_FatalMessage[4096] = { 0 };
static char				g_UserMessage[2048]  = { 0 };
static volatile LONG	g_FatalErrorCount    = 0;
static volatile LONG	g_FatalShown         = 0;
static volatile LONG	g_UserMessageQueued  = 0;
static SRWLOCK			g_FatalMessageLock = SRWLOCK_INIT;

static void AppendErrorLog( const char* message )
{
	if ( !message ) return;

	FILE* f = fopen( "00_text_dll_error.log", "at" );
	if ( !f ) return;

	time_t rawtime;
	time( &rawtime );
	struct tm timeinfo;
	localtime_s( &timeinfo, &rawtime );
	char timeBuffer[64];
	strftime( timeBuffer, sizeof( timeBuffer ), "%Y-%m-%d %H:%M:%S", &timeinfo );

	fprintf( f, "[%s] %s\n", timeBuffer, message );
	fclose( f );
}

void PRIVATE ReportFatalError( const char* format, ... )
{
	if ( !format ) return;

	char tmp[2048];
	va_list args;
	va_start( args, format );
	_vsnprintf_s( tmp, sizeof( tmp ), _TRUNCATE, format, args );
	va_end( args );

	InterlockedIncrement( &g_FatalErrorCount );

	// G.10.6: сборка текста под замком — иначе несколько потоков одновременно
	// читают strlen(g_FatalMessage) и дописывают strcat_s, портя сообщение.
	AcquireSRWLockExclusive( &g_FatalMessageLock );
	if ( g_FatalMessage[0] == '\0' )
	{
		strcpy_s( g_FatalMessage, sizeof( g_FatalMessage ), tmp );
	}
	else if ( strlen( g_FatalMessage ) + strlen( tmp ) + 3 < sizeof( g_FatalMessage ) )
	{
		strcat_s( g_FatalMessage, sizeof( g_FatalMessage ), "\r\n" );
		strcat_s( g_FatalMessage, sizeof( g_FatalMessage ), tmp );
	}
	ReleaseSRWLockExclusive( &g_FatalMessageLock );

	AppendErrorLog( tmp );
	OutputDebugStringA( "text.dll: " );
	OutputDebugStringA( tmp );
	OutputDebugStringA( "\n" );
}

BOOL PRIVATE HasFatalError( void )
{
	return g_FatalErrorCount != 0;
}

static void CopyFatalMessage( char* dst, size_t dstSize )
{
	AcquireSRWLockShared( &g_FatalMessageLock );
	strcpy_s( dst, dstSize, g_FatalMessage );
	ReleaseSRWLockShared( &g_FatalMessageLock );
}

static DWORD WINAPI FatalMessageThreadProc( LPVOID )
{
	char message[sizeof( g_FatalMessage )];
	// Даём загрузчику Windows выйти из DllMain, чтобы окно не висело
	// под loader lock.
	Sleep( 350 );
	CopyFatalMessage( message, sizeof( message ) );
	MessageBoxA( NULL, message, TEXT_RUEN( "Text.dll: ошибка инициализации", "Text.dll: initialization error" ),
				 MB_OK | MB_ICONERROR | MB_TASKMODAL );
	TerminateProcess( GetCurrentProcess(), 1 );
	return 0;
}

void PRIVATE ShowFatalErrorDeferred( void )
{
	char message[sizeof( g_FatalMessage )];
	CopyFatalMessage( message, sizeof( message ) );
	if ( !message[0] ) return;
	if ( InterlockedCompareExchange( &g_FatalShown, 1, 0 ) != 0 ) return;

	HANDLE hThread = CreateThread( NULL, 0, FatalMessageThreadProc, NULL, 0, NULL );
	if ( hThread )
	{
		CloseHandle( hThread );
		return;
	}

	// Поток создать не удалось — показываем синхронно. Лучше так, чем молчание.
	MessageBoxA( NULL, message, TEXT_RUEN( "Text.dll: ошибка инициализации", "Text.dll: initialization error" ),
				 MB_OK | MB_ICONERROR | MB_TASKMODAL );
	TerminateProcess( GetCurrentProcess(), 1 );
}

static DWORD WINAPI UserMessageThreadProc( LPVOID )
{
	Sleep( 1200 );
	MessageBoxA( NULL, g_UserMessage, "Text.dll", MB_OK | MB_ICONWARNING | MB_TASKMODAL );
	return 0;
}

void PRIVATE QueueUserMessage( const char* format, ... )
{
	if ( !format ) return;
	if ( InterlockedCompareExchange( &g_UserMessageQueued, 1, 0 ) != 0 ) return;

	va_list args;
	va_start( args, format );
	_vsnprintf_s( g_UserMessage, sizeof( g_UserMessage ), _TRUNCATE, format, args );
	va_end( args );

	AppendErrorLog( g_UserMessage );

	HANDLE hThread = CreateThread( NULL, 0, UserMessageThreadProc, NULL, 0, NULL );
	if ( hThread )
		CloseHandle( hThread );
}
/////////////////////////////////////////////////////////////////////////////
