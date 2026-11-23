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

	if ( InterlockedIncrement( &g_FatalErrorCount ) == 1 )
	{
		strcpy_s( g_FatalMessage, sizeof( g_FatalMessage ), tmp );
	}
	else if ( strlen( g_FatalMessage ) + strlen( tmp ) + 3 < sizeof( g_FatalMessage ) )
	{
		strcat_s( g_FatalMessage, sizeof( g_FatalMessage ), "\r\n" );
		strcat_s( g_FatalMessage, sizeof( g_FatalMessage ), tmp );
	}

	AppendErrorLog( tmp );
	OutputDebugStringA( "text.dll: " );
	OutputDebugStringA( tmp );
	OutputDebugStringA( "\n" );
}

BOOL PRIVATE HasFatalError( void )
{
	return g_FatalErrorCount != 0;
}

static DWORD WINAPI FatalMessageThreadProc( LPVOID )
{
	// Даём загрузчику Windows выйти из DllMain, чтобы окно не висело
	// под loader lock.
	Sleep( 350 );
	MessageBoxA( NULL, g_FatalMessage, TEXT_RUEN( "Text.dll: ошибка инициализации", "Text.dll: initialization error" ),
				 MB_OK | MB_ICONERROR | MB_TASKMODAL );
	TerminateProcess( GetCurrentProcess(), 1 );
	return 0;
}

void PRIVATE ShowFatalErrorDeferred( void )
{
	if ( !g_FatalMessage[0] ) return;
	if ( InterlockedCompareExchange( &g_FatalShown, 1, 0 ) != 0 ) return;

	HANDLE hThread = CreateThread( NULL, 0, FatalMessageThreadProc, NULL, 0, NULL );
	if ( hThread )
	{
		CloseHandle( hThread );
		return;
	}

	// Поток создать не удалось — показываем синхронно. Лучше так, чем молчание.
	MessageBoxA( NULL, g_FatalMessage, TEXT_RUEN( "Text.dll: ошибка инициализации", "Text.dll: initialization error" ),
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
