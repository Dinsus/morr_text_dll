// src/0DialogSystem/DataLoaders/CellDataLoader.cpp
#include "stdafx.h"
#include "Headers_0DialogSystem/DataLoadersMaster.h"
#include <map>
#include <fstream>
#include <iostream>
#include <iomanip>

using namespace std;

// Зависимость от глобального словаря 'cells', определённого в DictStr.cpp
extern map < string, string > cells;

// Эта функция-помощник теперь является статической и видна только внутри этого файла.
static BOOL LoadCellFile( const char *fname )
{
	BOOL    Problems = FALSE;
	string  line;
	string  eng_str, rus_str;
	string::size_type pos;
	ifstream infile( fname );
	if ( 0 == infile.is_open(  ) )
		return FALSE;
	for ( int i = 1; getline( infile, line, '\n' ); i++ )
	{
		pos = line.find( '\t' );
		if ( pos == string::npos )
		{
			WarningPrn( "Отсутствует символ табуляции в строке %5d файла '%s'", 
                    "Missing tab character in line %5d of file '%s'", i, fname );
			Problems = TRUE;
			continue;
		};
		eng_str = line.substr( 0, pos );
		rus_str = line.substr( pos + 1, line.size(  ) - pos - 1 );
		if ( rus_str.find( '\t' ) != string::npos )
		{
			WarningPrn( "Два символа табуляции в строке %5d файла '%s'", 
                    "Two tab characters in line %5d of file '%s'", i, fname );
			Problems = TRUE;
		};
		map < string, string >::iterator cur = cells.find( eng_str );
		if ( cur != cells.end(  ) )
		{
			Problems = TRUE;
			if ( ( ( *cur ).second ) == rus_str )
				WarningPrn( "Celldata '%s'->'%s' уже существует. Выброшено", 
                        "Celldata '%s'->'%s' already exists. Discarded",
                        eng_str.c_str(  ), rus_str.c_str(  ) );
			else
				WarningPrn( "Celldata '%s'->'%s' имеет разные переводы '%s'. Выброшено",
                        "Celldata '%s'->'%s' has different translations '%s'. Discarded",
                        eng_str.c_str(  ), rus_str.c_str(  ), ( ( *cur ).second ).c_str(  ) );
		} else
			cells[eng_str] = rus_str;
	}
	if ( Problems )
	{
		char    tmp[100];
		// Билингвальное сообщение для MessageBox
		const char* message = CONSOLE_TEXT("Ошибки в файле '%s'.\nПодробности в файле NewWarnings.txt", 
                                        "Errors in file '%s'.\nDetails in NewWarnings.txt file");
		sprintf( tmp, message, fname );
		const char* title = CONSOLE_TEXT("Ошибка", "Error"); 
    	sprintf( tmp, message, fname );
    	MessageBox( NULL, tmp, title, MB_OK | MB_ICONERROR ); 
	}
	return TRUE;
}

// Реализация функции, перенесённой из DictStr.cpp
BOOL LoadCellData(  )
{
#ifdef _ANGEL_LOG_DICT
	remove( "angel.log" );
#endif
	int     LoadCells4Plugins = GetPrivateProfileInt( "General", "LoadCellsForPlugins", 0, ".\\Angel.ini" );
	string  fname, ext;
	int     is_plugin = 0;
	for ( size_t i = 0; i < gamefilelist.size(  ); i++ )
	{
		fname = "Data Files\\" + gamefilelist[i];
		ext = fname.substr( fname.size(  ) - 4, 4 );
		if ( ext[0] != '.' )
			continue;
		if ( !stricmp( ext.c_str(  ), ".esm" ) )
		{
			is_plugin = 0;
			fname.replace( fname.size(  ) - 4, 4, ".cel" );
		}
		if ( !stricmp( ext.c_str(  ), ".esp" ) )
		{
			if ( 0 == LoadCells4Plugins )
				continue;
			is_plugin = 1;
			fname.replace( fname.size(  ) - 4, 4, ".cel" );
		}
		if ( !LoadCellFile( fname.c_str(  ) ) && is_plugin == 0 )
		{
			WarningPrn( "Не удалось загрузить файл celldata '%s'", 
                    "Cannot load celldata file '%s'", fname.c_str(  ) );
			char    tmp[100];
			const char* message = CONSOLE_TEXT("Не удалось загрузить файл celldata '%s'", 
											"Cannot load celldata file '%s'");
			const char* title = CONSOLE_TEXT("Ошибка", "Error");
			sprintf( tmp, message, fname.c_str(  ) );
			MessageBox( NULL, tmp, title, MB_OK | MB_ICONERROR );
			return FALSE;
		}
	}
	return TRUE;
}
/////////////////////////////////////////////////////////////////////////////////////