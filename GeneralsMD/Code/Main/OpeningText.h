/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
// FILE: OpeningText.h /////////////////////////////////////////////////////////////////////////////
//
// The three lines on the picture the game loads under, in the languages it ships.  They are the game's
// own (GUI:LoadProgress, GUI:LoadReady, GUI:EACopyright) and stand here because the picture is up
// before the text system is.  folder is the language's directory under Data, "" for English, which is
// also what an unknown language gets.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _OPENINGTEXT_H_
#define _OPENINGTEXT_H_

struct OpeningText
{
	const char *folder;
	const wchar_t *loading;			///< a format, with the percentage
	const wchar_t *ready;
	const wchar_t *copyright;
	bool rightToLeft;
};

const OpeningText OPENING_TEXTS[] =
{
	{ "", L"Loading %d%%", L"READY",
		L"\x00A9" L" 2003 ELECTRONIC ARTS INC. ALL RIGHTS RESERVED", false },	// en
	{ "Turkish", L"Y\x00FC" L"kleniyor %%%d", L"HAZIR",
		L"\x00A9" L" 2003 ELECTRONIC ARTS INC. T\x00DC" L"M HAKLARI SAKLIDIR", false },	// tr
	{ "German", L"L\x00E4" L"dt %d%%", L"BEREIT",
		L"\x00A9" L" 2003 ELECTRONIC ARTS INC. ALLE RECHTE VORBEHALTEN", false },	// de
	{ "French", L"Chargement %d%%", L"PR\x00CA" L"T",
		L"\x00A9" L" 2003 ELECTRONIC ARTS INC. TOUS DROITS RESERVES.", false },	// fr
	{ "Russian", L"\x0417" L"\x0430" L"\x0433" L"\x0440" L"\x0443" L"\x0437" L"\x043A" L"\x0430" L" %d%%", L"\x0413" L"\x041E" L"\x0422" L"\x041E" L"\x0412" L"",
		L"\x00A9" L" 2003 ELECTRONIC ARTS INC. ALL RIGHTS RESERVED", false },	// ru
	{ "Ukrainian", L"\x0417" L"\x0430" L"\x0432" L"\x0430" L"\x043D" L"\x0442" L"\x0430" L"\x0436" L"\x0435" L"\x043D" L"\x043D" L"\x044F" L" %d%%", L"\x0413" L"\x041E" L"\x0422" L"\x041E" L"\x0412" L"\x0418" L"\x0419" L"",
		L"\x00A9" L" 2003 ELECTRONIC ARTS INC. ALL RIGHTS RESERVED", false },	// uk
	{ "Arabic", L"\x062C" L"\x0627" L"\x0631" L"\x064D" L" \x0627" L"\x0644" L"\x062A" L"\x062D" L"\x0645" L"\x064A" L"\x0644" L" %d%%", L"\x062C" L"\x0627" L"\x0647" L"\x0632" L"",
		L"\x00A9" L" 2003 ELECTRONIC ARTS INC. \x062C" L"\x0645" L"\x064A" L"\x0639" L" \x0627" L"\x0644" L"\x062D" L"\x0642" L"\x0648" L"\x0642" L" \x0645" L"\x062D" L"\x0641" L"\x0648" L"\x0638" L"\x0629" L"", true },	// ar
	{ "Persian", L"\x0628" L"\x0627" L"\x0631" L"\x06AF" L"\x0630" L"\x0627" L"\x0631" L"\x06CC" L" %d%%", L"\x0622" L"\x0645" L"\x0627" L"\x062F" L"\x0647" L"",
		L"\x00A9" L" 2003 ELECTRONIC ARTS INC. ALL RIGHTS RESERVED", true },	// fa
};

#endif // _OPENINGTEXT_H_
