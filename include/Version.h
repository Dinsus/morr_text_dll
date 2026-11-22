// include/Version.h
#pragma once
///////////////////////////////////////////////////////
// ���������� ������ TEXT.DLL - 3.02 � ��������� ������������!
// MAKELONG(low, high) ��� low = 2, high = 3 | ������ 3.02
// MAKELONG(low, high) ������ DWORD �� ���� WORD , 
// high = 3 ������� ����� ������ (3.xx) , low = 2 ? ������� ����� ������ (xx.02), ������: MAKELONG(minor, major) ��� minor = 2 ? ������ 3.02
///////////////////////////////////////////////////////
const DWORD TEXT_DLL_VERSION = MAKELONG(0x0201, 03);  // 3.02.1 (major 3, minor 2, patch 1)
///////////////////////////////////////////////////////