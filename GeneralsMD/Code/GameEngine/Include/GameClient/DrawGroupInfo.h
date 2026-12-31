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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: DrawGroupInfo.h //////////////////////////////////////////////////////////////////////////
// AudioEventRTS structure
// Author: John K. McDonald, March 2002

#pragma once
#ifndef _H_DRAWGROUPINFO_
#define _H_DRAWGROUPINFO_

struct DrawGroupInfo
{
	AsciiString m_fontName;
	Int m_fontSize;
	Bool m_fontIsBold;

	Bool m_usePlayerColor;
	Color m_colorForText;
	Color m_colorForTextDropShadow;

	Int m_dropShadowOffsetX;
	Int m_dropShadowOffsetY;

	union 
	{
		Int m_pixelOffsetX;
		Real m_percentOffsetX;
	};
	Bool m_usingPixelOffsetX;

	union 
	{
		Int m_pixelOffsetY;
		Real m_percentOffsetY;
	};
	Bool m_usingPixelOffsetY;

	DrawGroupInfo();

	/** The control group digit's point size on this screen: the INI's m_fontSize grown as every other
		* HUD font grows (GlobalLanguage::adjustFontSize).  The INI's size is the 800x600 one, and drawn
		* as it stood the digit was 10 points at 2560x1600 too, a speck beside a health bar three times
		* its 2003 width. */
	Int scaledFontSize( void ) const;

	/** An INI pixel offset (the digit's place, its drop shadow) grown by the same ratio as the font,
		* so a bigger digit still clears the bar it stands over.  Never shrinks a non-zero offset to 0. */
	Int scaledPixels( Int pixels ) const;
	
	static const FieldParse s_fieldParseTable[];		///< the parse table for INI definition
	const FieldParse *getFieldParse( void ) const { return s_fieldParseTable; }
};

extern DrawGroupInfo *TheDrawGroupInfo;

#endif /* _H_DRAWGROUPINFO */