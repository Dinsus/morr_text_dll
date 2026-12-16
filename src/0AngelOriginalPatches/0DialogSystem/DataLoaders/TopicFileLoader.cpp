// src/0DialogSystem/DataLoaders/TopicFileLoader.cpp
#include "stdafx.h"
#include "Headers_0DialogSystem/DataLoadersMaster.h"
#include <map>
#include <fstream>
#include <iostream>
#include <iomanip>

using namespace std;

// Зависимость от глобального словаря 'top_data', определённого в Topic.cpp
extern map < string, string > top_data;

static BOOL LoadTopFile( const char *fname )
{
	BOOL    Problems = FALSE;
	string  line;
	string  link_str, topic_str;
	string::size_type pos;
	ifstream infile( fname );
	if ( 0 == infile.is_open(  ) )
		return FALSE;
	for ( int i = 1; getline( infile, line, '\n' ); i++ )
	{
		pos = line.find( '\t' );
		if ( pos == string::npos )
		{
			WarningPrn( TEXT_RUEN( "Отсутсвует символ табуляции в строке %5d файла '%s'", "No tab character in line %5d of file '%s'" ), i, fname );
			Problems = TRUE;
			continue;
		};
		link_str = line.substr( 0, pos );
		topic_str = line.substr( pos + 1, line.size(  ) - pos - 1 );
		pos = 0;
		while ( ( pos = link_str.find( '*', pos ) ) != string::npos )
			link_str[pos] = 0x7F;
		pos = 0;
		while ( ( pos = topic_str.find( '*', pos ) ) != string::npos )
			topic_str[pos] = 0x7F;
		if ( topic_str.find( '\t' ) != string::npos )
		{
			WarningPrn( TEXT_RUEN( "Два символа табуляции в строке %5d файла '%s'", "Two tab characters in line %5d of file '%s'" ), i, fname );
			Problems = TRUE;
		};
		map < string, string >::iterator cur = top_data.find( link_str );
		if ( cur != top_data.end(  ) )
		{
			Problems = TRUE;
			WarningPrn( TEXT_RUEN( "Линк'%s' уже существует. Файл '%s' строка %d.", "Link '%s' already exists. File '%s' line %d." ), link_str.c_str(  ), fname, i );
			continue;
		};
		top_data[link_str] = topic_str;
	};
	if ( Problems )
	{
		QueueUserMessage( TEXT_RUEN( "Ошибки в файле '%s'.\nПодробности в файле NewWarnings.txt", "Errors in file '%s'.\nSee NewWarnings.txt for details" ), fname );
	};
	return TRUE;
}

BOOL LoadTopicData( void )
{
	int     Load4Plugins = GetPrivateProfileInt( "General", "LoadTopdataForPlugins", 0, ".\\Angel.ini" );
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
			fname.replace( fname.size(  ) - 4, 4, ".top" );
		}
		if ( !stricmp( ext.c_str(  ), ".esp" ) )
		{
			if ( 0 == Load4Plugins )
				continue;
			is_plugin = 1;
			fname.replace( fname.size(  ) - 4, 4, ".top" );
		}
		if ( !LoadTopFile( fname.c_str(  ) ) && is_plugin == 0 )
		{
			if ( g_FileLoadersStrict )
			{
				WarningPrn( TEXT_RUEN( "Невозможно загрузить topdata '%s'", "Cannot load topdata '%s'" ), fname.c_str(  ) );
				ReportFatalError( TEXT_RUEN( "Невозможно загрузить topdata-файл '%s'.\nПроверьте Morrowind.ini и целостность Data Files.", "Cannot load topdata file '%s'.\nCheck Morrowind.ini and the integrity of Data Files." ), fname.c_str(  ) );
				return FALSE;
			}
			WarningPrn( TEXT_RUEN( "Невозможно загрузить topdata '%s' (soft mode: skipped)", "Cannot load topdata '%s' (soft mode: skipped)" ), fname.c_str(  ) );
		}
	}
	return TRUE;
}
/////////////////////////////////////////////////////////////////////////////////////
