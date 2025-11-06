// src/0DialogSystem/DataLoaders/MarkFileLoader.cpp
#include "stdafx.h"
#include "Headers_0DialogSystem/DataLoadersMaster.h"
#include <map>
#include <fstream>
#include <iostream>
#include <iomanip>

using namespace std;

// Зависимость от глобального словаря 'marktopic', определённого в Topic.cpp
extern map < string, string > marktopic;

static BOOL LoadMarkFile( const char *fname )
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
		map < string, string >::iterator cur = marktopic.find( eng_str );
		if ( cur != marktopic.end(  ) )
		{
			if ( ( ( *cur ).second ) != rus_str )
			{
				Problems = TRUE;
				WarningPrn( "MarkTopicdata '%s'->'%s' имеет разные переводы '%s'. Выброшено",
                        "MarkTopicdata '%s'->'%s' has different translations '%s'. Discarded",
                           eng_str.c_str(  ), rus_str.c_str(  ), ( ( *cur ).second ).c_str(  ) );
			}
		} else
			marktopic[eng_str] = rus_str;
	};
	if ( Problems )
	{
		char    tmp[100];
		const char* message = CONSOLE_TEXT("Ошибки в файле '%s'.\nПодробности в файле NewWarnings.txt", 
                                        "Errors in file '%s'.\nDetails in NewWarnings.txt file");
		const char* title = CONSOLE_TEXT("Ошибка", "Error");
		sprintf( tmp, message, fname );
		MessageBox( NULL, tmp, title, MB_OK | MB_ICONERROR );
	};
	return TRUE;
}

BOOL LoadMarkTopicData(  )
{
	int     Load4Plugins = GetPrivateProfileInt( "General", "LoadMarkTopicForPlugins", 0, ".\\Angel.ini" );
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
			fname.replace( fname.size(  ) - 4, 4, ".mrk" );
		}
		if ( !stricmp( ext.c_str(  ), ".esp" ) )
		{
			if ( 0 == Load4Plugins )
				continue;
			is_plugin = 1;
			fname.replace( fname.size(  ) - 4, 4, ".mrk" );
		}
		if ( !LoadMarkFile( fname.c_str(  ) ) && is_plugin == 0 )
		{
			WarningPrn( "Невозможно загрузить файл marktopic '%s'", 
                    "Cannot load marktopic file '%s'", fname.c_str(  ) );
		}
	}
	return TRUE;
}
/////////////////////////////////////////////////////////////////////////////////////