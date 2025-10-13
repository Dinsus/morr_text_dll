/*

Copyright (C) 2004-2005 Angel Death 

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the included (LICENSE.txt) GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
*/

#include "stdafx.h"

void FixLevelUpMessages(void)
{
    // ¬ременна€ реализаци€ - примен€ем патч без проверки версии
    // TODO: ƒобавить правильную проверку версии когда разберемс€: нужна ли она вообще и что это за проверка?
    
    FillBytes(0x5d9281, 0xb8, 1);
    FillBytes(0x5d9282, 0x38, 1);
    FillBytes(0x5d9283, 0x0e, 1);
    FillBytes(0x5d9284, 0x7a, 1);
    FillBytes(0x5d9285, 0x00, 1);
    FillBytes(0x5d9286, 0x90, 1);
    FillBytes(0x5d9287, 0x90, 1);
    FillBytes(0x5d9288, 0x90, 1);
    FillBytes(0x5d9289, 0x90, 1);
    FillBytes(0x5d928a, 0x90, 1);
    FillBytes(0x5d929d, 0xb8, 1);
    FillBytes(0x5d929e, 0x7c, 1);
    FillBytes(0x5d929f, 0x35, 1);
    FillBytes(0x5d92a0, 0x79, 1);
    FillBytes(0x5d92a1, 0x00, 1);
    FillBytes(0x5d92a2, 0x90, 1);
    FillBytes(0x5d92a3, 0x90, 1);
    FillBytes(0x5d92a4, 0x90, 1);
    FillBytes(0x5d92a5, 0x90, 1);
    FillBytes(0x5d92a6, 0x90, 1);
}
