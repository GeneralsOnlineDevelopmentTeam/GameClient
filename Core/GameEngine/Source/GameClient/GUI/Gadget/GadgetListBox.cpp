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

// FILE: GadgetListBox.cpp ////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: ListBox.cpp
//
// Created:   Dean Iverson, March 1998
//						Colin Day, June 2001
//
// Desc:      ListBox GUI control
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/Language.h"
#include "Common/Debug.h"
#include "Common/GameAudio.h"
#if defined(GENONLINE)
#include "Common/GOUIColors.h"
#include "GameClient/Display.h"
#endif
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameWindowManager.h"
#if defined(GENONLINE)
#include "GameClient/GadgetComboBox.h"
#endif
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetSlider.h"
#if defined(GENONLINE)
#include "GameClient/GadgetTextEntry.h"
#endif
#include "GameClient/GameWindowGlobal.h"
#if defined(GENONLINE)
#include "GameClient/GenOnlineMenus.h"
#include "GameClient/GenOnlineUIKit.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/Image.h"
#endif
#include "GameClient/Keyboard.h"


// DEFINES ////////////////////////////////////////////////////////////////////
// Sets up the user's OS set doubleclick time so if they don't like it... they can
// change it in their OS.
static UnsignedInt doubleClickTime = GetDoubleClickTime();

// PRIVATE TYPES //////////////////////////////////////////////////////////////
typedef struct _AddMessageStruct
{
	Int row;			// The row to add the data to
	Int column;		// The column to add the data to
	const void *data;		// void pointer, can be either an DisplayString or an Image
	Int type;			// Can either be set to LISTBOX_TEXT or LISTBOX_IMAGE
	Bool overwrite;	// Do we overwrite existing data?
	Int width;			// set to -1 if we want the defaults
	Int height;			// set to -1 if we want the defaults
} AddMessageStruct;


typedef struct _TextAndColor
{
	UnicodeString string;			// Holds a unicode String
	Color color;							// holds a text's color
} TextAndColor;

///////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#if defined(GENONLINE)
// Listbox inside a Begin/EndBatchAdd bracket; layout recompute is skipped until End.
static GameWindow *s_batchAddListbox = nullptr;

static inline Bool listboxLayoutDeferred( GameWindow *window )
{
	return s_batchAddListbox != nullptr && s_batchAddListbox == window;
}

// GenOnline @feature arcticdolphin 08/11/2026 Kit list scroll bar art: a flush column with a rounded track, a pill thumb and arrow cells.
static const char *const s_kitScrollImageNames[KIT_SCROLL_IMAGE_COUNT] =
{
	"GOScrollTrackTop",
	"GOScrollTrackCenter",
	"GOScrollTrackBottom",
	"GOScrollThumbTop",
	"GOScrollThumbCenter",
	"GOScrollThumbBottom",
	"GOScrollThumbHiliteTop",
	"GOScrollThumbHiliteCenter",
	"GOScrollThumbHiliteBottom",
	"GOScrollThumbDisabledTop",
	"GOScrollThumbDisabledCenter",
	"GOScrollThumbDisabledBottom",
	"GOScrollUp",
	"GOScrollUpHilite",
	"GOScrollUpPushed",
	"GOScrollUpDisabled",
	"GOScrollDown",
	"GOScrollDownHilite",
	"GOScrollDownPushed",
	"GOScrollDownDisabled",
	"GOScrollLine",
	"GOScrollCell",
	"GOScrollCellHilite",
	"GOScrollCellPushed",
	"GOScrollCellDisabled"
};

static const Image *s_kitScrollImages[KIT_SCROLL_IMAGE_COUNT];

// GenOnline @tweak arcticdolphin 09/12/2026 The kit scroll column has the retail width in screen pixels at every resolution, with square arrow boxes.
static const Int KIT_SCROLL_COLUMN_WIDTH = 21;
// shortest kit thumb in screen pixels, the retail GADGET_SIZE thumb
static const Int KIT_SCROLL_THUMB_MIN_HEIGHT = 22;
// GenOnline @tweak arcticdolphin 08/11/2026 The kit pill fills its channel, like the kit slider fill.
static const Int KIT_SCROLL_CHANNEL_WIDTH = 5;
// GenOnline @tweak arcticdolphin 09/12/2026 The solid scroll arrow takes the share of its cell that the retail arrow takes.
static const Real KIT_SCROLL_CHEVRON_SHARE = 0.44f;
// GenOnline @tweak arcticdolphin 08/11/2026 Compact kit combo drop-down rows trim an eighth of the font height off their blank top.
static const Int KIT_COMBO_ROW_TRIM_DIVISOR = 8;
// rows of a colour drawn list start this far into it (W3DGadgetListBoxDraw)
static const Int KIT_COMBO_TEXT_TOP = 4;
// GenOnline @bugfix arcticdolphin 09/11/2026 Kit frame colours compare without alpha.
static Bool sameKitFrameRGB( Color a, Color b )
{
	return (a & 0x00FFFFFF) == (b & 0x00FFFFFF);
}

static void getScrollbarGaps( Int &edgeGap, Int &sliderGap )
{
	if( GadgetListBoxHasKitScrollBar() )
	{
		edgeGap = 0;
		// GenOnline @tweak arcticdolphin 09/12/2026 The thumb stops as far from the arrow cells as it sits from the column sides.
		sliderGap = 1;
	}
	else
	{
		edgeGap = GameWindowManager::winScaleLayoutSize( 2 );
		sliderGap = GameWindowManager::winScaleLayoutSize( 3 );
	}
}

static Int getKitThumbHeight( const ListboxData *list, Int trackHeight )
{
	Int visible = list->displayHeight - TOTAL_OUTLINE_HEIGHT;
	Int thumbHeight = trackHeight;
	if( list->totalHeight > visible && list->totalHeight > 0 && visible > 0 )
		thumbHeight = REAL_TO_INT( (Real)trackHeight * (Real)visible / (Real)list->totalHeight + 0.5f );

	Int minHeight = KIT_SCROLL_THUMB_MIN_HEIGHT;
	if( thumbHeight < minHeight )
		thumbHeight = minHeight;
	if( thumbHeight > trackHeight )
		thumbHeight = trackHeight;
	if( thumbHeight < 1 )
		thumbHeight = 1;
	return thumbHeight;
}

#endif
static void doAudioFeedback(GameWindow *window)
{
	if (!window)
		return;

	ListboxData *lData = (ListboxData *)window->winGetUserData();
	if (!lData)
		return;

	if (lData->audioFeedback)
	{
		AudioEventRTS buttonClick("GUIComboBoxClick");

		if( TheAudio )
		{
			TheAudio->addAudioEvent( &buttonClick );
		}
	}
}

#if defined(GENONLINE)
// GenOnline @bugfix arcticdolphin 20/12/2026 Rows are drawn this far below the list top, so clicks and hovers find the row from the same place.
static const Int LISTBOX_TEXT_TOP = 4;
#endif

static Int getListboxEntryBasedOnCoord(GameWindow *window, Int x, Int y, Int &row, Int &column)
{
	Int pos;
	Int winx, winy, i;
	WinInstanceData *instData = window->winGetInstanceData();
	ListboxData *list = (ListboxData *)window->winGetUserData();

	window->winGetScreenPosition( &winx, &winy );

	// Adjust for title if present
	if( instData->getTextLength() )
		winy += TheWindowManager->winFontHeight( instData->getFont() ) + 1;
#if defined(GENONLINE)
	winy += LISTBOX_TEXT_TOP;
#endif

	pos = -2;

	for( i=0; ; i++ )
	{
		if( i > 0 )
			if( list->listData[ i - 1 ].listHeight >
					(list->displayPos + list->displayHeight ) )
			{
				pos = -1;
				break;
			}

		if( i == list->endPos )
		{
			pos = -1;
			break;
		}

		if( list->listData[i].listHeight > (y - winy + list->displayPos) )
			break;
	}

	column = -1;
	if( pos == -2 )
	{
		pos = i;
		Int total = 0;
		for( i = 0; i < list->columns ;i++)
		{
			total += list->columnWidth[i];
			if(x - winx < total)
			{
				column = i;
				break;
			}
		}
	}
	row = pos;
	return pos;
}

Int GadgetListBoxGetEntryBasedOnXY( GameWindow *listbox, Int x, Int y, Int &row, Int &column)
{
	return getListboxEntryBasedOnCoord( listbox, x, y, row, column  );

}

// getListboxTopEntry =========================================================
//=============================================================================
static Int getListboxTopEntry( ListboxData *list )
{
	Int entry;

	// determine which entry is at the top of the display area
	for( entry=0; ; entry++ )
	{
		if( list->listData[entry].listHeight > list->displayPos )
			return entry;

		if( entry >= list->endPos )
			return 0;
	}

	return 0;
}

// getListboxTopEntry =========================================================
//=============================================================================
static Int getListboxBottomEntry( ListboxData *list )
{
	Int entry;

#if defined(GENONLINE)
	// Safety checks to prevent access violations during screen transitions
	if( list == NULL )
		return 0;
	if( list->listData == NULL )
		return 0;
	if( list->endPos <= 0 )
		return 0;

#endif
	// determine which entry is at the top of the display area
	for( entry=list->endPos - 1; ; entry-- )
	{
		if( entry < 0 )
			return 0;
		if( list->listData[entry].listHeight == list->displayPos + list->displayHeight )
			return entry;
		if( list->listData[entry].listHeight < list->displayPos + list->displayHeight && entry != list->endPos - 1)
			return entry + 1;
		if( list->listData[entry].listHeight < list->displayPos + list->displayHeight)
			return entry;
	}

	return 0;
}


// removeSelection ============================================================
/** Remove Selection from a multiple selection list */
//=============================================================================
static void removeSelection( ListboxData *list, Int i )
{
	memmove( &list->selections[i], &list->selections[(i+1)],
						((list->listLength - i - 1) * sizeof(Int)) );

	// put -1 at end of list just for safety
	list->selections[(list->listLength - 1)] = -1;
}

// adjustDisplay ==============================================================
/** Update Display List information including scrollbar */
//=============================================================================
static void adjustDisplay( GameWindow *window, Int adjustment,
													 Bool updateSlider )
{
	Int entry;
	SliderData *sData;
	ListboxData *list = (ListboxData *)window->winGetUserData();

	// determine which entry is at the top of the display area
	entry = getListboxTopEntry( list ) + adjustment;

	if( entry < 0 )
		entry = 0;
	else if( entry >= list->endPos )
		entry = list->endPos - 1;

	if( updateSlider )
	{
		if( entry > 0 )
			list->displayPos = list->listData[(entry - 1)].listHeight + 1;
		else
			list->displayPos = 0;
	}

	if( list->slider != nullptr )
	{
		ICoord2D sliderSize, sliderChildSize;
		GameWindow *child;

		sData = (SliderData *)list->slider->winGetUserData();
#if defined(GENONLINE)
		
		// Safety check: ensure slider data is valid before accessing it
		if( sData == NULL )
			return;
		
#endif
		list->slider->winGetSize( &sliderSize.x, &sliderSize.y );
		// Take into account that there is a line-drawn outline surrounding listbox
		sData->maxVal = list->totalHeight - ( list->displayHeight - TOTAL_OUTLINE_HEIGHT ) + 1;

		if( sData->maxVal < 0 )
		{
			sData->maxVal = 0;
		}

		child = list->slider->winGetChild();
#if defined(GENONLINE)
		if( child == NULL )
		{
			// Slider thumb button is missing - cannot adjust display properly
			DEBUG_LOG(( "adjustDisplay: slider child is NULL, skipping slider adjustment" ));
			return;
		}
#endif
		child->winGetSize( &sliderChildSize.x, &sliderChildSize.y );
#if defined(GENONLINE)
		// GenOnline @feature arcticdolphin 08/11/2026 The kit thumb length follows the visible part of the list.
		Bool kitScrollBar = GadgetListBoxHasKitScrollBar();
		if( kitScrollBar )
		{
			Int thumbHeight = getKitThumbHeight( list, sliderSize.y );
			if( thumbHeight != sliderChildSize.y )
			{
				child->winSetSize( sliderChildSize.x, thumbHeight );
				sliderChildSize.y = thumbHeight;
			}
		}
		// a kit thumb filling the track has no travel
		if( kitScrollBar && sliderChildSize.y >= sliderSize.y )
			sData->numTicks = 0.0f;
		else
			sData->numTicks = (float)((sliderSize.y - sliderChildSize.y) / (float)sData->maxVal);
#else
		sData->numTicks = (float)((sliderSize.y - sliderChildSize.y) / (float)sData->maxVal);
#endif

		if( updateSlider )
			TheWindowManager->winSendSystemMsg( list->slider,
																					GSM_SET_SLIDER,
																					(sData->maxVal - list->displayPos),
																					0 );
	}

}

// computeTotalHeight =========================================================
/** Compute Total Height and fill in listHeight values */
//=============================================================================
static void computeTotalHeight( GameWindow *window )
{
	Int i, height = 0;
	Int tempHeight;
	ListboxData *list = (ListboxData *)window->winGetUserData();
	WinInstanceData *instData = window->winGetInstanceData();
#if defined(GENONLINE)
	const Int textTrim = GadgetListBoxGetKitComboRowTrim( window );
#endif

	for( i=0; i<list->endPos; i++ )
	{

		if(!list->listData[i].cell)
			continue;
		tempHeight = 0;

		for (Int j = 0; j < list->columns; j++)
		{
			Int cellHeight = 0;
			if(list->listData[i].cell[j].cellType == LISTBOX_TEXT)
			{
				if( BitIsSet( window->winGetStatus(), WIN_STATUS_ONE_LINE ) == TRUE )
				{
					cellHeight = TheWindowManager->winFontHeight( instData->getFont() );
				}
				else
				{
					DisplayString *displayString = (DisplayString *)list->listData[i].cell[j].data;
					if(displayString)
						displayString->getSize( nullptr, &cellHeight );
				}
#if defined(GENONLINE)
				cellHeight -= textTrim;
#endif
			}
			else if(list->listData[i].cell[j].cellType == LISTBOX_IMAGE)
			{
				if(list->listData[i].cell[j].height > 0)
					cellHeight = list->listData[i].cell[j].height + 1;
				else
					cellHeight = TheWindowManager->winFontHeight( instData->getFont() );
			}
			if(cellHeight > tempHeight)
				tempHeight = cellHeight;
		}
		list->listData[i].height = tempHeight;
		height += (list->listData[i].height + 1);
		list->listData[i].listHeight = height;
	}

	list->totalHeight = height;

	adjustDisplay( window, 0, TRUE );
}

// addImageEntry ==============================================================
/** Add Images to position and column. Row and Column are both based from starting
		Position 0 */
//=============================================================================
static Int addImageEntry( const Image *image, Color color, Int row, Int column, GameWindow *window, Bool overwrite, Int width, Int height )
{
//	WinInstanceData *instData = window->winGetInstanceData();
	ListboxData *list = (ListboxData *)window->winGetUserData();

	if( column >= list->columns  || row >= list->listLength )
	{
		DEBUG_CRASH(("Tried to add Image to Listbox at invalid position"));
		return -1;
	}

	// If we want to just add an entry to the bottom, set the defaults
	if (row == -1)
	{
		row = list->insertPos;
		list->insertPos++;
		list->endPos++;
	}
	if( column == -1 )
		column = 0;

	ListEntryRow *listRow = &list->listData[row];

	// Check and see if we have allocated cells for that row yet, if not, allocate them
	if(!listRow->cell)
	{
		listRow->cell = NEW ListEntryCell[list->columns];
		memset(listRow->cell,0,list->columns * sizeof(ListEntryCell));
	}
	// if we're copying over strings, then lets first deallocate them.
	if(listRow->cell[column].cellType == LISTBOX_TEXT)
	{
		TheDisplayStringManager->freeDisplayString((DisplayString *)listRow->cell[column].data);

	}
	//add Image to selected row/cell
	listRow->cell[column].cellType = LISTBOX_IMAGE;
	listRow->cell[column].data = (void *)image;
	listRow->cell[column].color = color;
	listRow->cell[column].height = height;
	listRow->cell[column].width = width;

#if defined(GENONLINE)
	if( !listboxLayoutDeferred( window ) )
		computeTotalHeight( window );
#else
	computeTotalHeight( window );
#endif

	return (row);

}

// startingRow will get moved to startingRow+1, etc.  This assumes there is space!!!!!
static Int moveRowsDown(ListboxData *list, Int startingRow)
{
	//
	// copy the cells down
	//
	Int copyLen = (list->endPos - startingRow) * sizeof(ListEntryRow);
	char *buf = NEW char[copyLen];
	memcpy(buf, list->listData + startingRow, copyLen);
	memcpy(list->listData + startingRow + 1, buf, copyLen );
	delete[] buf;

	list->endPos ++;
	list->insertPos = list->endPos;

	//
	// remove the display or links to images after the shift
	//
	list->listData[startingRow].cell = nullptr;
	list->listData[startingRow].height = 0;
	list->listData[startingRow].listHeight = 0;

	if( list->multiSelect )
	{
		Int i = 0;

		while( list->selections[i] >= 0 )
		{
			if( startingRow <= list->selections[i] )
				list->selections[i]++;
			i++;
		}
	}
	else
	{
		if( list->selectPos >= startingRow )
			list->selectPos++;
	}

	/*
	if( list->displayPos > 0 )
		adjustDisplay( window, (-1 * mData1), TRUE );

	computeTotalHeight( window );
	*/

	return 1;
}

// addEntry ===================================================================
/** Add and process one string at insertPos */
//=============================================================================
static Int addEntry( UnicodeString *string, Int color, Int row, Int column, GameWindow *window, Bool overwrite )
{
//	WinInstanceData *instData = window->winGetInstanceData();
	ListboxData *list = (ListboxData *)window->winGetUserData();
	Int width;
	DisplayString *displayString;

	// make sure our params are good
	if( column >= list->columns  || row >= list->listLength )
	{
		DEBUG_CRASH(("Tried to add text to Listbox at invalid position"));
		return -1;
	}

	// If we want to just add an entry to the bottom, set the defaults
	if (row == -1)
	{
		row = list->insertPos;
		list->insertPos++;
		list->endPos++;
	}
	if( column == -1 )
		column = 0;

#if defined(GENONLINE)
	// GenOnline @tweak arcticdolphin 08/11/2026 The text margin scales with the screen height.
	width = list->columnWidth[column] - GameWindowManager::winScaleLayoutSize( TEXT_WIDTH_OFFSET );
#else
	width = list->columnWidth[column] - TEXT_WIDTH_OFFSET;
#endif

	Int rowsAdded = 0;

	ListEntryRow *listRow = &list->listData[row];
	// Here I've decided to just overwrite what's in the row, if that's not what we want, change it here
	// Check and see if we have allocated cells for that row yet, if not, allocate them
	if(!listRow->cell)
	{
		listRow->cell = NEW ListEntryCell[list->columns];
		memset(listRow->cell,0,list->columns * sizeof(ListEntryCell));
		rowsAdded = 1;
	}
	else if (!overwrite)
	{
		// Shove things down
		moveRowsDown(list, row);
		listRow->cell = NEW ListEntryCell[list->columns];
		memset(listRow->cell,0,list->columns * sizeof(ListEntryCell));
		rowsAdded = 1;
	}

	//add Image to selected row/cell
	listRow->cell[column].cellType = LISTBOX_TEXT;

	// assign the color to the list data element
	listRow->cell[column].color = color;

	// copy text
	if( !listRow->cell[column].data )
		listRow->cell[column].data = (void *) TheDisplayStringManager->newDisplayString();
	displayString = (DisplayString *) listRow->cell[column].data;
	if ( BitIsSet( window->winGetStatus(), WIN_STATUS_ONE_LINE ) == FALSE )
		displayString->setWordWrap( width );
	displayString->setText( *string );

	/** @todo we need for formalize this, but for now just set the font
	of this listbox entry to the font of the window */
	displayString->setFont( window->winGetFont() );

	if (overwrite)
	{
		Int oldRowHeight = listRow->height;
		Int oldTotalHeight = listRow->listHeight;
		Int rowHeight;
		Int totalHeight;

		if (!oldTotalHeight && row)
		{
			oldTotalHeight = list->listData[row-1].listHeight;
		}

		displayString->getSize( nullptr, &rowHeight );
#if defined(GENONLINE)
		rowHeight -= GadgetListBoxGetKitComboRowTrim( window );
#endif
		if (rowHeight > oldRowHeight)
		{
			totalHeight = oldTotalHeight + (rowHeight - oldRowHeight);
			listRow->height = rowHeight;
			listRow->listHeight = totalHeight + rowsAdded;
			list->totalHeight += (rowHeight - oldRowHeight) + rowsAdded;
#if defined(GENONLINE)
			if( !listboxLayoutDeferred( window ) )
				adjustDisplay( window, 0, TRUE );
#else
			adjustDisplay( window, 0, TRUE );
#endif
		}
#if defined(GENONLINE)
		// GenOnline @feature arcticdolphin 03/12/2026 A row overwritten with shorter text, such as a deleted chat message, shrinks again.
		else if (rowHeight < oldRowHeight && !listboxLayoutDeferred( window ))
		{
			computeTotalHeight( window );
		}
#endif
	}
	else
	{
#if defined(GENONLINE)
		if( !listboxLayoutDeferred( window ) )
			computeTotalHeight( window );
#else
		computeTotalHeight( window );
#endif
	}

	return (row);
}

// PUBLIC DATA ////////////////////////////////////////////////////////////////

// PRIVATE PROTOTYPES /////////////////////////////////////////////////////////

// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

// GadgetListBoxInput =========================================================
/** Handle input for list box */
//=============================================================================
WindowMsgHandledType GadgetListBoxInput( GameWindow *window, UnsignedInt msg,
												 WindowMsgData mData1, WindowMsgData mData2 )
{
	ListboxData *list = (ListboxData *)window->winGetUserData();
	WinInstanceData *instData = window->winGetInstanceData();

	switch (msg)
	{

		// ------------------------------------------------------------------------
		case GWM_CHAR:
		{

			switch (mData1)
			{

				// --------------------------------------------------------------------
				case KEY_ENTER:
				case KEY_SPACE:
				{

					if( BitIsSet( mData2, KEY_STATE_UP ) )
					{
						doAudioFeedback(window);

						TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																								GLM_DOUBLE_CLICKED,
																								(WindowMsgData)window,
																								list->selectPos );
					}

					break;

				}

				// --------------------------------------------------------------------
				case KEY_DOWN:
				{

					if( BitIsSet( mData2, KEY_STATE_DOWN ) )
					{

						if( list->selectPos == -1 )
						{
							list->selectPos = 0;
							adjustDisplay( window, 0, TRUE );
						}
						else if( list->selectPos < list->endPos - 1 )
						{

							list->selectPos++;

							while (1)
							{
								Int cellBottom = list->listData[list->selectPos].listHeight;
								Int cellTop = cellBottom - list->listData[list->selectPos].height;
								Int displayTop = list->displayPos;
								Int displayBottom = list->displayPos + list->displayHeight - 1; // account for the border

								if ( cellTop < displayTop )
								{
									adjustDisplay(window, -1, TRUE );
								}
								else if ( cellBottom < displayBottom )
								{
									adjustDisplay(window, 0, TRUE );
									break;
								}
								else
								{
									adjustDisplay(window, 1, TRUE );
								}
							}

						}

						TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																								GLM_SELECTED,
																								(WindowMsgData)window,
																								list->selectPos );
					}

					break;

				}

				// --------------------------------------------------------------------
				case KEY_UP:
				{

					if( BitIsSet( mData2, KEY_STATE_DOWN ) )
					{

						if( list->selectPos == -1 )
						{
							list->selectPos = 0;
							adjustDisplay( window, 0, TRUE );
						}
						else if( list->selectPos > 0 )
						{

							list->selectPos--;

							while (1)
							{
								if( list->listData[list->selectPos].listHeight - list->listData[list->selectPos].height < list->displayPos )
								{
									list->displayPos = list->listData[list->selectPos].listHeight +1;
									adjustDisplay( window, -1, TRUE );
								}
								else if( list->listData[list->selectPos].listHeight > list->displayPos  + list->displayHeight)
								{
									list->displayPos = list->listData[list->selectPos].listHeight - list->displayHeight;
									adjustDisplay(window, 1, TRUE);
								}
								else
								{
									adjustDisplay(window, 0, TRUE);
									break;
								}
							}
						}

						TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																								GLM_SELECTED,
																								(WindowMsgData)window,
																								list->selectPos );
					}

					break;

				}

				// --------------------------------------------------------------------
				case KEY_RIGHT:
				case KEY_TAB:

					if( BitIsSet( mData2, KEY_STATE_DOWN ) )
						TheWindowManager->winNextTab(window);
					break;

				// --------------------------------------------------------------------
				case KEY_LEFT:

					if( BitIsSet( mData2, KEY_STATE_DOWN ) )
						TheWindowManager->winPrevTab(window);
					break;

				// --------------------------------------------------------------------
				default:
					{
						Bool foundIt = false;
						if( BitIsSet( mData2, KEY_STATE_DOWN ) )
						{
							// set the position to start looking for the line of text with this character
							Int position = list->selectPos;
							// only search the max number of times so that we're not looping over and over
							for(Int i = 0; i < list->endPos; ++i)
							{
								// start at the next position
								++position;
								// if we've reached the end of the list, start at the beginning
								if( position >= list->endPos)
									position = 0;

								ListEntryCell *cell = nullptr;
								// go through the columns until we find a column with text
								Int j = 0;
								for(; j < list->columns; ++j)
								{
									cell = &list->listData[position].cell[j];
									if(cell && cell->cellType == LISTBOX_TEXT && cell->data)
									{
										break;
									}
								}
								if(!cell || cell->cellType != LISTBOX_TEXT)
									continue;
								DisplayString *dString = (DisplayString *)cell->data;
								if(!dString)
									continue;
								for(j = 0; j < TheKeyboard->MAX_KEY_STATES; ++j)
								{
									if(dString->getText().getCharAt(0) == TheKeyboard->getPrintableKey((KeyDefType)mData1, j))
									{
										list->selectPos = position;
										Int prevPos = getListboxTopEntry(list);
										//list->displayPos = list->listData[position].listHeight - list->displayHeight;
										adjustDisplay(window, position - prevPos, TRUE);
										foundIt = TRUE;
										break;
									}
								}
								if(foundIt)
								{
									doAudioFeedback(window);
									break;
								}

							}


						}

						if (!foundIt)
							return MSG_IGNORED;
					}

			}

			break;

		}

		// ------------------------------------------------------------------------
		case GWM_WHEEL_DOWN:
		{
			if( list->endPos <= 0)
				break;

			if (list->listData[list->endPos - 1].listHeight > list->displayHeight + list->displayPos)
				adjustDisplay( window, 1, TRUE );

			break;

		}

		// ------------------------------------------------------------------------
		case GWM_WHEEL_UP:
		{
			if( list->endPos <= 0)
			 break;

			adjustDisplay( window, -1, TRUE );
			break;

		}

		// ------------------------------------------------------------------------
		case GWM_LEFT_UP:
		{
			TheWindowManager->winSetFocus( window );
//			Int mousex = mData1 & 0xFFFF;
			Int mousey = mData1 >> 16;
			Int x, y, i;
			Int oldPos = list->selectPos;

			window->winGetScreenPosition( &x, &y );

			// Adjust for title if present
			if( instData->getTextLength() )
				y += TheWindowManager->winFontHeight( instData->getFont() ) + 1;
#if defined(GENONLINE)
			y += LISTBOX_TEXT_TOP;
#endif

			list->selectPos = -2;

			for( i=0; ; i++ )
			{

				if( i > 0 )
					if( list->listData[ i - 1 ].listHeight >
							(list->displayPos + list->displayHeight) )
					{
						list->selectPos = -1;
						break;
					}

				if( i == list->endPos )
				{
					list->selectPos = -1;
					break;
				}

				if( list->listData[i].listHeight > (mousey - y + list->displayPos) )
					break;
			}

			//Bool dblClicked = FALSE;
			if( list->doubleClickTime + doubleClickTime > timeGetTime() &&
					(i == oldPos || (oldPos == -1 && ( i>=0 && i<list->endPos ) )) )
			{
				int temp;
				list->doubleClickTime = 0;
				if( oldPos == -1 )
					temp = i;
				else
					temp = oldPos;
				TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																					GLM_DOUBLE_CLICKED,
																					(WindowMsgData)window,
																					temp );
				//break;
			}
			if( (i == oldPos) && (list->forceSelect == FALSE) )
			{
				list->selectPos = -1;
			}

			if( (list->selectPos == -2) && (i < list->endPos) )
			{
				list->selectPos = i;
			}

			if( (list->selectPos < 0) && (list->forceSelect) )
			{
				list->selectPos = oldPos;
			}
			list->doubleClickTime = timeGetTime();
			TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																					GLM_SELECTED,
																					(WindowMsgData)window,
																					list->selectPos );

			break;

		}

		// ------------------------------------------------------------------------
		case GWM_RIGHT_DOWN:
			doAudioFeedback(window);
			break;  // if we're in game, we want to eat this message because we're right clicking on a listbox
		case GWM_RIGHT_UP:
		{
			TheWindowManager->winSetFocus( window );
			Int pos;
			Int mousex = mData1 & 0xFFFF;
			Int mousey = mData1 >> 16;
			Int x, y, i;
			RightClickStruct rc;

			window->winGetScreenPosition( &x, &y );

			// Adjust for title if present
			if( instData->getTextLength() )
				y += TheWindowManager->winFontHeight( instData->getFont() ) + 1;
#if defined(GENONLINE)
			y += LISTBOX_TEXT_TOP;
#endif

			pos = -2;

			for( i=0; ; i++ )
			{
				if( i > 0 )
					if( list->listData[ i - 1 ].listHeight >
							(list->displayPos + list->displayHeight ) )
					{
						pos = -1;
						break;
					}

				if( i == list->endPos )
				{
					pos = -1;
					break;
				}

				if( list->listData[i].listHeight > (mousey - y + list->displayPos) )
					break;
			}

			if( pos == -2 )
				pos = i;

			rc.pos = pos;
			rc.mouseX = mousex;
			rc.mouseY = mousey;
			TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																					GLM_RIGHT_CLICKED,
																					(WindowMsgData)window,
																					(WindowMsgData)&rc );
			break;

		}

		// ------------------------------------------------------------------------
		case GWM_MOUSE_ENTERING:
		{

			if( BitIsSet( instData->getStyle(), GWS_MOUSE_TRACK ) )
			{

				BitSet( instData->m_state, WIN_STATE_HILITED );
				TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																						GBM_MOUSE_ENTERING,
																						(WindowMsgData)window,
																						0 );
				//TheWindowManager->winSetFocus( window );

			}

			break;

		}

		// ------------------------------------------------------------------------
		case GWM_MOUSE_LEAVING:
		{

			if( BitIsSet( instData->getStyle(), GWS_MOUSE_TRACK ))
			{

				BitClear( instData->m_state, WIN_STATE_HILITED );
				TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																						GBM_MOUSE_LEAVING,
																						(WindowMsgData)window,
																						0 );
			}

			break;

		}

		// ------------------------------------------------------------------------
		case GWM_LEFT_DRAG:

			if (BitIsSet( instData->getStyle(), GWS_MOUSE_TRACK ) )
				TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																						GGM_LEFT_DRAG,
																						(WindowMsgData)window,
																						0 );
			break;

		// ------------------------------------------------------------------------
		case GWM_LEFT_DOWN:
			doAudioFeedback(window);
			// we want to eat the down... so we may receive the up.
			return MSG_HANDLED;

		//-------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}

	return MSG_HANDLED;

}

// GadgetListBoxMultiInput ====================================================
/** Handle input for multiple selection list box */
//=============================================================================
WindowMsgHandledType GadgetListBoxMultiInput( GameWindow *window, UnsignedInt msg,
															WindowMsgData mData1, WindowMsgData mData2 )
{
	ListboxData *list = (ListboxData *)window->winGetUserData();
	WinInstanceData *instData = window->winGetInstanceData();

	switch( msg )
	{
		// ------------------------------------------------------------------------
		case GWM_CHAR:
		{

			switch( mData1 )
			{

				// --------------------------------------------------------------------
				case KEY_TAB:
					if( BitIsSet( mData2, KEY_STATE_DOWN ) )
						window->winNextTab();
					break;

				// --------------------------------------------------------------------
				default:
					return MSG_IGNORED;
			}
			break;

		}

		// ------------------------------------------------------------------------
		case GWM_LEFT_UP:
		//case GWM_LEFT_CLICK:
		{
			TheWindowManager->winSetFocus( window );
//			Int *selections = list->selections;
			Int selectPos = -2;
//			Int mousex = mData1 & 0xFFFF;
			Int mousey = mData1 >> 16;
			Int x, y, i;
			Bool removed = FALSE;

			window->winGetScreenPosition( &x, &y );

			// Adjust for title if present
			if( instData->getTextLength() )
				y += TheWindowManager->winFontHeight( instData->getFont() ) + 1;
#if defined(GENONLINE)
			y += LISTBOX_TEXT_TOP;
#endif

			for( i = 0; ; i++ )
			{

				if( i > 0 )
					if( list->listData[ i - 1 ].listHeight >
							(list->displayPos + list->displayHeight ) )
					{
						selectPos = -1;
						break;
					}

				if( i == list->endPos )
				{
					selectPos = -1;
					break;
				}

				if( list->listData[i].listHeight > (mousey - y + list->displayPos) )
					break;
			}

			if( selectPos == -2 )
				selectPos = i;

			i = 0;
			while( list->selections[i] >= 0 )
			{
				if( list->selections[i] == selectPos )
				{
					removeSelection( list, i );
					removed = TRUE;
					break;
				}

				i++;
			}

			if( removed == FALSE )
			{
				list->selections[ i] = selectPos;
				list->selections[ i + 1 ] = -1;
			}

			TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																					GLM_SELECTED,
																					(WindowMsgData)window,
																					selectPos );
			break;

		}

		// ------------------------------------------------------------------------
		case GWM_RIGHT_UP:
		{
/*
			Int selectPos = -2;
//			Int mousex = mData1 & 0xFFFF;
			Int mousey = mData1 >> 16;
			Int x, y, i;

			window->winGetScreenPosition( &x, &y );

			// Adjust for title if present
			if( instData->getTextLength() )
				y += TheWindowManager->winFontHeight( instData->getFont() ) + 1;
#if defined(GENONLINE)
			y += LISTBOX_TEXT_TOP;
#endif

			for( i = 0; ; i++ )
			{
				if( i > 0 )
					if( list->listData[ i - 1 ].listHeight >
							(list->displayPos + list->displayHeight ) )
					{
						selectPos = -1;
						break;
					}

				if( i == list->endPos )
				{
					selectPos = -1;
					break;
				}

				if( list->listData[i].listHeight > (mousey - y + list->displayPos) )
					break;
			}

			if( selectPos == -2 )
				selectPos = i;

			TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																					GLM_RIGHT_CLICKED,
																					(WindowMsgData)window,
																					selectPos );*/
			TheWindowManager->winSetFocus( window );
			Int pos;
			Int mousex = mData1 & 0xFFFF;
			Int mousey = mData1 >> 16;
			Int x, y, i;
			RightClickStruct rc;

			window->winGetScreenPosition( &x, &y );

			// Adjust for title if present
			if( instData->getTextLength() )
				y += TheWindowManager->winFontHeight( instData->getFont() ) + 1;
#if defined(GENONLINE)
			y += LISTBOX_TEXT_TOP;
#endif

			pos = -2;

			for( i=0; ; i++ )
			{
				if( i > 0 )
					if( list->listData[ i - 1 ].listHeight >
							(list->displayPos + list->displayHeight ) )
					{
						pos = -1;
						break;
					}

				if( i == list->endPos )
				{
					pos = -1;
					break;
				}

				if( list->listData[i].listHeight > (mousey - y + list->displayPos) )
					break;
			}

			if( pos == -2 )
				pos = i;

			rc.pos = pos;
			rc.mouseX = mousex;
			rc.mouseY = mousey;
			TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																					GLM_RIGHT_CLICKED,
																					(WindowMsgData)window,
																					(WindowMsgData)&rc );
			break;

		}

		// ------------------------------------------------------------------------
		case GWM_WHEEL_DOWN:

			// Simulate the down button if it exists
			if( list->downButton )
			{
				if( list->displayPos + list->displayHeight <= list->totalHeight )
					adjustDisplay( window, 1, TRUE );
			}
			break;

		// ------------------------------------------------------------------------
		case GWM_WHEEL_UP:

			// Simulate the up button if it exists
			if( list->upButton )
			{
				if( list->displayPos > 0 )
					adjustDisplay( window, -1, TRUE );
			}
			break;

		// ------------------------------------------------------------------------
		case GWM_MOUSE_ENTERING:
		{

			if( BitIsSet( instData->getStyle(), GWS_MOUSE_TRACK ) )
			{

				BitSet( instData->m_state, WIN_STATE_HILITED );
				TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																						GBM_MOUSE_ENTERING,
																						(WindowMsgData)window,
																						0 );
				//TheWindowManager->winSetFocus( window );

			}

			break;

		}

		// ------------------------------------------------------------------------
		case GWM_MOUSE_LEAVING:
		{

			if( BitIsSet( instData->getStyle(), GWS_MOUSE_TRACK ))
			{

				BitClear( instData->m_state, WIN_STATE_HILITED );
				TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																						GBM_MOUSE_LEAVING,
																						(WindowMsgData)window,
																						0 );
			}

			break;

		}

		// ------------------------------------------------------------------------
		case GWM_LEFT_DRAG:

			if (BitIsSet( instData->getStyle(), GWS_MOUSE_TRACK ) )
				TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																						GGM_LEFT_DRAG,
																						(WindowMsgData)window,
																						0 );
			break;

		// ------------------------------------------------------------------------
		case GWM_LEFT_DOWN:
			doAudioFeedback(window);
			// we want to eat the down... so we may receive the up.
			return MSG_HANDLED;

		// ------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}

	return MSG_HANDLED;

}

// GadgetListBoxSystem ========================================================
/** Handle system messages for list box */
//=============================================================================
WindowMsgHandledType GadgetListBoxSystem( GameWindow *window, UnsignedInt msg,
													WindowMsgData mData1, WindowMsgData mData2 )
{
	ListboxData *list = (ListboxData *)window->winGetUserData();
	WinInstanceData *instData = window->winGetInstanceData();
	ICoord2D *pos;

	switch( msg )
	{
		// ------------------------------------------------------------------------
		case GGM_SET_LABEL:
		{
			instData->setText(*(UnicodeString*)mData1);
			break;

		}

		// ------------------------------------------------------------------------
		case GLM_GET_TEXT:
		{
			pos = (ICoord2D *)mData1;
			TextAndColor *tAndC = (TextAndColor *)mData2;

			if(pos->x >= list->columns || pos->y >= list->listLength ||
					list->listData[pos->y].cell[pos->x].cellType != LISTBOX_TEXT)
			{
				tAndC->string = UnicodeString::TheEmptyString;
				tAndC->color = 0;
			}
			else
			{
				tAndC->string = ((DisplayString *)list->listData[ pos->y ].cell[pos->x].data)->getText();
				tAndC->color = list->listData[ pos->y ].cell[pos->x].color;
			}
		break;
		}

		// ------------------------------------------------------------------------
		case GBM_SELECTED:
		{

			// See if the up button was selected
			if( (GameWindow *)mData1 == list->upButton )
			{
				if( list->displayPos > 0 )
					adjustDisplay( window, -1, TRUE );
			}
			else if( (GameWindow *)mData1 == list->downButton )
			{
				if( list->displayPos + list->displayHeight <= list->totalHeight )
					adjustDisplay( window, 1, TRUE );
			}

			break;

		}

		// ------------------------------------------------------------------------
		case GGM_LEFT_DRAG:
		{

			if( (GameWindow *)mData1 == list->upButton )
			{
				if( list->displayPos > 0 )
					adjustDisplay( window, -1, TRUE );
			}
			else if( (GameWindow *)mData1 == list->downButton )
			{
				if( list->displayPos + list->displayHeight <= list->totalHeight )
					adjustDisplay( window, 1, TRUE );
			}

			break;

		}

		// ------------------------------------------------------------------------
		case GLM_DEL_ALL:
		{

			//
			// Reset the listbox by freeing all the display string stuff and setting
			// everything else to zero
			//
			// Loop through and destroy any display strings we've allocated that aren't used
			for( Int i = 0; i < list->listLength; i++ )
			{
				// Loop though
				ListEntryCell *cells = list->listData[i].cell;
				for (int j = list->columns - 1; j >=0; j-- )
				{
					if(!cells)
						break;
					if( cells[j].cellType == LISTBOX_TEXT )
					{
						if ( cells[j].data )
						{
							TheDisplayStringManager->freeDisplayString((DisplayString *) cells[j].data );
						}
					}

					cells[j].userData = nullptr;
					cells[j].data = nullptr;
				}
				delete[](list->listData[i].cell);
				list->listData[i].cell = nullptr;
			}
			//zero out the header structure
			memset(list->listData,0,list->listLength * sizeof(ListEntryRow));

			if( mData1 != GP_DONT_UPDATE )
			{
				list->displayPos = 0;
			}

			if( list->multiSelect )
				memset( list->selections, -1, list->listLength * sizeof( Int ) );
			else
				list->selectPos = -1;

			list->insertPos = 0;
			list->endPos = 0;

			list->totalHeight = 0;

			adjustDisplay( window, 0, TRUE );
			break;

		}

		// ------------------------------------------------------------------------
		case GLM_DEL_ENTRY:
		{
			Int i;

			if( list->endPos <= (Int)mData1 )
				break;

			ListEntryCell *cells = list->listData[mData1].cell;
			if(cells)
#if defined(GENONLINE)
				// GenOnline @bugfix arcticdolphin 23/11/2026 The cell array holds columns entries, so the last column is columns - 1.
				for( i = 0; i < list->columns; i ++ )
#else
				for( i = 0; i <= list->columns; i ++ )
#endif
				{
					if( cells[i].cellType == LISTBOX_TEXT && cells[i].data )
						TheDisplayStringManager->freeDisplayString((DisplayString *) cells[i].data );
					cells[i].data = nullptr;
					cells[i].userData = nullptr;
				}

			delete[](list->listData[mData1].cell);
			list->listData[mData1].cell = nullptr;

#if defined(GENONLINE)
			// GenOnline @bugfix arcticdolphin 23/11/2026 The rows overlap, and the vacated last row is cleared so that no two rows share a cell array that the destroy and reset paths delete.
			memmove( &list->listData[mData1], &list->listData[(mData1+1)],
							(list->endPos - mData1 - 1) * sizeof(ListEntryRow) );
#else
			memmove( &list->listData[mData1], &list->listData[(mData1+1)],
							(list->endPos - mData1 - 1) * sizeof(ListEntryRow) );
#endif
#if defined(GENONLINE)
			memset( &list->listData[(list->endPos - 1)], 0, sizeof(ListEntryRow) );
#endif

			list->endPos--;
			list->insertPos = list->endPos;

			if( list->multiSelect )
			{
				i = 0;

				while( list->selections[i] >= 0 )
				{
					if( (Int)mData1 < list->selections[i] )
						list->selections[i]--;
					else if ( (Int)mData1 == list->selections[i] )
					{
						removeSelection( list, i );
						i--;									// compensate for lost entry
					}

					i++;
				}
			}
			else
			{
				if( (Int)mData1 < list->selectPos )
					list->selectPos--;
				else if ( (Int)mData1 == list->selectPos )
					list->selectPos = -1;
			}

			computeTotalHeight( window );
#if defined(GENONLINE)
			// GenOnline @bugfix arcticdolphin 24/11/2026 A list scrolled to its end follows the shorter list, so no empty space shows below the last row.
			if( list->displayPos > 0 && list->displayPos + list->displayHeight > list->totalHeight + 1 )
			{
				list->displayPos = (std::max)( 0, list->totalHeight - list->displayHeight + 1 );
				adjustDisplay( window, 0, TRUE );
			}
#endif
			break;

		}

		// ------------------------------------------------------------------------
		case GLM_ADD_ENTRY:
		{
			Bool success = TRUE;
			Int addedIndex = -1;
			AddMessageStruct *addInfo = (AddMessageStruct*)mData1;
			if (addInfo->row >= list->insertPos)
				addInfo->row = -1;

			Int row = addInfo->row;
			// Special case, we're just appending and we've reached the end.
			if( addInfo->row == -1 && list->insertPos == list->listLength )
			{
				row = list->insertPos;
				// Check to see if we've filled our buffer and need to scroll the window
				if( list->insertPos == list->listLength )
				{
					if( list->autoPurge )
						TheWindowManager->winSendSystemMsg( window, GLM_SCROLL_BUFFER, 1, 0 );
					else
						success = FALSE;
				}
			}
			else if (addInfo->row != -1 && !addInfo->overwrite && list->insertPos == list->listLength)
			{
				// We're inserting into the middle with no space - see if we can scroll the window
				if( list->autoPurge )
					TheWindowManager->winSendSystemMsg( window, GLM_SCROLL_BUFFER, 1, 0 );
				else
					success = FALSE;
			}

			if(success)
			{
				if( addInfo->type == LISTBOX_TEXT )
				{
					addedIndex = addEntry( (UnicodeString *)addInfo->data, mData2, addInfo->row, addInfo->column, window, addInfo->overwrite );
				}
				else if ( addInfo->type == LISTBOX_IMAGE )
				{
					addedIndex = addImageEntry( (const Image *)addInfo->data, mData2, addInfo->row, addInfo->column, window, addInfo->overwrite,addInfo->width, addInfo->height );
				}
				else
					success = FALSE;
			}

			if( success )
			{

#if defined(GENONLINE)
				if( list->autoScroll && !listboxLayoutDeferred( window ) )
#else
				if( list->autoScroll )
#endif
				{

					while( TRUE )
					{
						// If off bottom of screen, scroll and try again.
						// we use -1 because insertPos was increased in addEntry
						if( row == -1 )
						{
							if( list->listData[(list->insertPos - 1)].listHeight >=
									(list->displayPos + list->displayHeight) )
								adjustDisplay( window, 1, TRUE );
							else
								break;
						}
						else
						{
							if( list->listData[( row )].listHeight >=
									(list->displayPos + list->displayHeight) )
								adjustDisplay( window, 1, TRUE );
							else
								break;
						}
					}

				}

				if( list->multiSelect )
				{
					Int i = 0;

					while( list->selections[i] >= 0 )
					{

						if( (row = list->selections[i]) != 0 )
							list->selections[i] = -1;

						i++;

					}

				}
				else
				{
					if( row == list->selectPos )
						list->selectPos = -1;
				}

			}

			return((WindowMsgHandledType) addedIndex );

		}

		// ------------------------------------------------------------------------
		case GLM_TOGGLE_MULTI_SELECTION:
		{

			if( (Int)mData1 < 0 )
			{
				// a negative number will purge the entire list.
				if( list->multiSelect )
					memset( list->selections, -1, list->listLength * sizeof(Int) );
				else
				{
					// this message has no effect in a non-multi listbox
				}

				break;
			}

			// if there is no cells we shouldn't be selecting this entry
			if( !list->listData[ mData1 ].cell )
				break;

			if( list->multiSelect )
			{
				Int i = 0;
				Bool removed = FALSE;

				while( list->selections[i] >= 0 )
				{
					if( list->selections[i] == (Int)mData1 )
					{
						removeSelection( list, i );
						removed = TRUE;
						break;
					}

					i++;
				}

				if( removed == FALSE )
				{
					list->selections[i] = (Int)mData1;
					list->selections[i+1] = -1;
				}
			}
			else
			{
				// this message has no effect in a non-multi listbox
			}

			break;

		}

		// ------------------------------------------------------------------------
		case GLM_SET_SELECTION:
		{
			const Int *selectList = (const Int *)mData1;
			Int selectCount = (Int)mData2;
			DEBUG_ASSERTCRASH( list->multiSelect || selectCount == 1, ("Bad selection size"));

			if( selectList[0] < 0 || list->listLength <= selectList[0] )
			{

				if( list->multiSelect )
					memset( list->selections, -1, list->listLength * sizeof(Int) );
				else
					list->selectPos = -1;

				TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																						GLM_SELECTED,
																						(WindowMsgData)window,
																						list->selectPos );

				break;

			}

			if( list->multiSelect )
			{
				// forced selections override the entire selection list.
				Int i=0;
				for (; i<selectCount && i<list->endPos; ++i)
				{
					// don't select off the end
					if (list->listLength <= selectList[i])
					{
						break;
					}

					// if there is no cells we shouldn't be selecting this entry
					if( !list->listData[ selectList[i] ].cell )
					{
						break;
					}

					list->selections[i] = selectList[i];
				}
				list->selections[i] = -1;
			}
			else
			{
				// if there is no cells we shouldn't be selecting this entry
				if( !list->listData[ selectList[0] ].cell )
				{
					break;
				}

				list->selectPos = selectList[0];
				GameWindow *parent = window->winGetParent();
				if( parent && BitIsSet( parent->winGetStyle(), GWS_COMBO_BOX ) )
				{
					TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																						GLM_SELECTED,
																						(WindowMsgData)window,
																						list->selectPos );
					break;
				}
				if( list->listData[list->selectPos].listHeight < list->displayPos )
				{

					TheWindowManager->winSendSystemMsg( window, GLM_UPDATE_DISPLAY,
																							list->selectPos, 0 );
				}
				else if( list->listData[list->selectPos].listHeight >
								 (list->displayPos + list->displayHeight) )
				{

					if( list->selectPos > 0 )
						list->displayPos =
							list->listData[list->selectPos].listHeight - list->displayHeight;
					else
						list->displayPos = 0;

					adjustDisplay( window, 0, TRUE );

				}

			}

			TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																					GLM_SELECTED,
																					(WindowMsgData)window,
																					list->selectPos );
			break;

		}

		// ------------------------------------------------------------------------
		case GLM_SCROLL_BUFFER:
		{

			if( list->endPos < (Int)mData1 )
				break;

			//
			// scroll buffer literally scrolls the entire list data buffer
			// up one entry, effectively removing the top entry.
			//

			//
			// Loop through and remove all the entries from the top up until we reach
			// the position mData1 contains
			//
			ListEntryCell *cells = nullptr;
			Int i = 0;
			for (; i < (Int)mData1; i++)
			{
				cells = list->listData[i].cell;

				if(cells)
					for( Int j = 0; j < list->columns; j++ )
					{
						if( cells[j].cellType == LISTBOX_TEXT && cells[j].data )
							TheDisplayStringManager->freeDisplayString((DisplayString *) cells[j].data );

//						free(cells[i].userData);
						cells[j].data = nullptr;
						cells[j].userData = nullptr;
						cells[j].color = 0;
						cells[j].cellType = 0;
					}

				delete[](list->listData[i].cell);
				list->listData[i].cell = nullptr;
			}


			//
			// copy the cells up
			//
			memmove(list->listData, &list->listData[mData1],
						(list->endPos - mData1) * sizeof(ListEntryRow) );

			list->endPos -= mData1;
			list->insertPos = list->endPos;

			//
			// remove the display or links to images after the shift
			//
			for(i = 0; i < (Int)mData1; i ++)
			{
				list->listData[list->endPos + i].cell = nullptr;
			}


			if( list->multiSelect )
			{
				Int i = 0;

				while( list->selections[i] >= 0 )
				{
					if( (Int)mData1 >= list->selections[i] )
						list->selections[i] -= (Int)mData1;
					else
					{
						removeSelection( list, i );
						i--;									// compensate for lost entry
					}

					i++;
				}
			}
			else
			{
				if( list->selectPos > 0 )
					list->selectPos -= mData1;
			}

			if( list->displayPos > 0 )
				adjustDisplay( window, (-1 * mData1), TRUE );

			computeTotalHeight( window );

			break;

		}

		// ------------------------------------------------------------------------
		case GLM_GET_SELECTION:
		{

			if( list->multiSelect )
				*(Int**)mData2 = list->selections;
			else
				*(Int*)mData2 = list->selectPos;

			break;

		}

		// ------------------------------------------------------------------------
		case GLM_SET_UP_BUTTON:
			list->upButton = (GameWindow *)mData1;
			break;

		// ------------------------------------------------------------------------
		case GLM_SET_DOWN_BUTTON:
			list->downButton = (GameWindow *)mData1;
			break;

		// ------------------------------------------------------------------------
		case GLM_SET_SLIDER:
			list->slider = (GameWindow *)mData1;
			break;

		// ------------------------------------------------------------------------
		case GWM_CREATE:
			break;

		// ------------------------------------------------------------------------
		case GGM_RESIZED:
		{
			Int width = (Int)mData1;
			Int height = (Int)mData2;
			ICoord2D downSize = {0, 0};
			ICoord2D upSize = {0, 0};
			ICoord2D sliderSize = {0, 0};
			GameWindow *child = nullptr;
			ICoord2D sliderChildSize = {0, 0};
#if defined(GENONLINE)
			Int edgeGap, sliderGap;
			getScrollbarGaps( edgeGap, sliderGap );
			const Int comboFrame = GadgetListBoxGetKitComboFrame( window );
#endif

			// get needed window sizes
			if (list->downButton)
				list->downButton->winGetSize( &downSize.x, &downSize.y );
			if (list->upButton)
				list->upButton->winGetSize( &upSize.x, &upSize.y );
			if (list->slider)
			{
				list->slider->winGetSize( &sliderSize.x, &sliderSize.y );
				child = list->slider->winGetChild();
				if (child)
					child->winGetSize( &sliderChildSize.x, &sliderChildSize.y );
			}

			if( list->upButton )
			{

#if defined(GENONLINE)
				list->upButton->winSetPosition( width - upSize.x - edgeGap, edgeGap );
#else
				list->upButton->winSetPosition( width - upSize.x - 2, 2 );
#endif

			}

			if( list->downButton )
			{

#if defined(GENONLINE)
				list->downButton->winSetPosition( width - downSize.x - edgeGap,
																					height - downSize.y - edgeGap );
#else
				list->downButton->winSetPosition( width - downSize.x - 2,
																					height - downSize.y - 2 );
#endif

			}

			if( list->slider )
			{
#if defined(GENONLINE)
				list->slider->winSetSize( sliderSize.x,
																	height - (2 * upSize.y) - (2 * sliderGap) );
				list->slider->winSetPosition( width - sliderSize.x - edgeGap, upSize.y + sliderGap );
#else
				list->slider->winSetSize( sliderSize.x,
																	height - (2 * upSize.y) -6 );
				list->slider->winSetPosition( width - sliderSize.x -2, upSize.y + 3 );
#endif

			}

			list->displayHeight = height;
			// store display height
			if( instData->getTextLength() )
			{
				list->displayHeight -= TheWindowManager->winFontHeight( instData->getFont() );
			}
#if defined(GENONLINE)
			// GenOnline @bugfix arcticdolphin 08/11/2026 A kit combo drop-down scrolls its last row fully above the bottom frame line.
			if( comboFrame > 0 )
				list->displayHeight -= KIT_COMBO_TEXT_TOP + comboFrame - TOTAL_OUTLINE_HEIGHT;
#endif
#if defined(GENONLINE)
			// GenOnline @bugfix arcticdolphin 22/11/2026 The last row stays inside the area the list text is drawn in.
			list->displayHeight -= GadgetListBoxGetTextInset( window );
#endif

			//
			// Setup listbox Columns
			//
			if( list->columns == 1 )
			{
				list->columnWidth[0] = width;
				if( list->slider )
				{
					ICoord2D sliderSize;

					list->slider->winGetSize( &sliderSize.x, &sliderSize.y );
					list->columnWidth[0] -= sliderSize.x;

				}
			}
			else
			{
				if( !list->columnWidthPercentage )
					break;
				if(!list->columnWidth)
					break;

				Int totalWidth = width;
				if( list->slider )
				{
					ICoord2D sliderSize;

					list->slider->winGetSize( &sliderSize.x, &sliderSize.y );
					totalWidth -= sliderSize.x;

				}
				for(Int i = 0; i < list->columns; i++ )
				{
					list->columnWidth[i] = list->columnWidthPercentage[i] * totalWidth / 100;
				}
			}
				//reset the total height
				computeTotalHeight(window);
			break;

		}

		// ------------------------------------------------------------------------
		case GLM_UPDATE_DISPLAY:
		{

			if( mData1 > 0 )
				// set the display to the top of a specific entry
				// which is the previous listHeight + 1
				list->displayPos = list->listData[(mData1 - 1)].listHeight + 1;
			else
				list->displayPos = 0;

			if( list->displayPos + list->displayHeight >= list->totalHeight )
			{
				list->displayPos = list->totalHeight - list->displayHeight;
			}
			adjustDisplay( window, 0, TRUE );
			break;

		}

		// ------------------------------------------------------------------------
		case GWM_DESTROY:
		{
			Int i;

			// Loop through and destroy any display strings we've allocated
			for( i = 0; i < list->listLength; i++ )
			{
				//We're now onto a row of cells we are not using anymore Pull off the cells and loop through them
				ListEntryCell *cells = list->listData[i].cell;
				for (int j = list->columns - 1; j >=0; j-- )
				{
					if(!cells)
						break;
					if( cells[j].cellType == LISTBOX_TEXT )
					{
						// If we can delete the stuff that won't be showing up in the new listData structure
						if ( cells[j].data )
						{
							TheDisplayStringManager->freeDisplayString((DisplayString *) cells[j].data );
						}
					}
//					free(cells[j].userData);

					// Null out the data pointers so they're not destroyed when we free up this listdata
					cells[j].userData = nullptr;
					cells[j].data = nullptr;
				}
				delete[](list->listData[i].cell);
				list->listData[i].cell = nullptr;
			}

			delete[]( list->listData );
			delete[]( list->columnWidth );
			delete[]( list->columnWidthPercentage );
			if( list->multiSelect )
				delete[]( list->selections );

#if defined(GENONLINE)
			// Clear child window pointers to prevent dangling pointer access
			list->slider = NULL;
			list->upButton = NULL;
			list->downButton = NULL;

#endif
			delete (ListboxData *)window->winGetUserData();
			window->winSetUserData( nullptr );
			list = nullptr;

			break;

		}

		// ------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{

			// If we're losing focus
			if( mData1 == FALSE )
			{
				BitClear( instData->m_state, WIN_STATE_HILITED );
			}
			else
			{
				BitSet( instData->m_state, WIN_STATE_HILITED );
			}

			TheWindowManager->winSendSystemMsg( window->winGetOwner(),
																					GGM_FOCUS_CHANGE,
																					mData1,
																					window->winGetWindowId() );

			*(Bool*)mData2 = TRUE;
			break;

		}
		// ------------------------------------------------------------------------
		case GSM_SLIDER_TRACK:
		{
			SliderData *sData = (SliderData *)list->slider->winGetUserData();
			list->displayPos = sData->maxVal - mData2;

			if( list->displayPos > (list->totalHeight - list->displayHeight + 1) )
				list->displayPos = (list->totalHeight - list->displayHeight + 1);

			if( list->displayPos < 0)
				list->displayPos = 0;

			adjustDisplay( window, 0, FALSE );
			break;

		}
		// ------------------------------------------------------------------------
		case GLM_SET_ITEM_DATA:
		{
			void *data = (void *)mData2;
			pos = (ICoord2D *)mData1;

			if (pos->y >= 0 && pos->y < list->endPos && list->listData[pos->y].cell)
				list->listData[pos->y].cell[pos->x].userData = data;

			break;
		}
		// ------------------------------------------------------------------------
		case GLM_GET_ITEM_DATA:
		{
			pos = (ICoord2D *)mData1;
			void **data = (void **)mData2;

			*data = nullptr;  // initialize to nullptr
			if (pos->y >= 0 && pos->y < list->endPos && list->listData[pos->y].cell)
				*data = list->listData[pos->y].cell[pos->x].userData;

			break;
		}


		default:
			return MSG_IGNORED;

	}

	return MSG_HANDLED;

}

// GadgetListBoxSetColors =====================================================
/** Set the colors for a list box, note that this will also automatically
	* change the colors of any attached slider, slider thumb, and slider
	* buttons */
//=============================================================================
void GadgetListBoxSetColors( GameWindow *listbox,
														 Color enabledColor,
														 Color enabledBorderColor,
														 Color enabledSelectedItemColor,
														 Color enabledSelectedItemBorderColor,
														 Color disabledColor,
														 Color disabledBorderColor,
														 Color disabledSelectedItemColor,
														 Color disabledSelectedItemBorderColor,
														 Color hiliteColor,
														 Color hiliteBorderColor,
														 Color hiliteSelectedItemColor,
														 Color hiliteSelectedItemBorderColor )
{
	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();

	// enabled
	GadgetListBoxSetEnabledColor( listbox, enabledColor );
	GadgetListBoxSetEnabledBorderColor( listbox, enabledBorderColor );
	GadgetListBoxSetEnabledSelectedItemColor( listbox, enabledSelectedItemColor );
	GadgetListBoxSetEnabledSelectedItemBorderColor( listbox, enabledSelectedItemBorderColor );

	// disabled
	GadgetListBoxSetDisabledColor( listbox, disabledColor );
	GadgetListBoxSetDisabledBorderColor( listbox, disabledBorderColor );
	GadgetListBoxSetDisabledSelectedItemColor( listbox, disabledSelectedItemColor );
	GadgetListBoxSetDisabledSelectedItemBorderColor( listbox, disabledSelectedItemBorderColor );

	// hilited
	GadgetListBoxSetHiliteColor( listbox, hiliteColor );
	GadgetListBoxSetHiliteBorderColor( listbox, hiliteBorderColor );
	GadgetListBoxSetHiliteSelectedItemColor( listbox, hiliteSelectedItemColor );
	GadgetListBoxSetHiliteSelectedItemBorderColor( listbox, hiliteSelectedItemBorderColor );

	// assign default slider colors and images as part of the list box
	GameWindow *slider = listboxData->slider;
	if( slider )
	{
		GameWindow *upButton = listboxData->upButton;
		GameWindow *downButton = listboxData->downButton;

		// slider and slider thumb ----------------------------------------------

		// enabled
		GadgetSliderSetEnabledColor( slider, GadgetListBoxGetEnabledColor( listbox ) );
		GadgetSliderSetEnabledBorderColor( slider, GadgetListBoxGetEnabledBorderColor( listbox ) );

		// Disabled
		GadgetSliderSetDisabledColor( slider, GadgetListBoxGetDisabledColor( listbox ) );
		GadgetSliderSetDisabledBorderColor( slider, GadgetListBoxGetDisabledBorderColor( listbox ) );

		// Hilite
		GadgetSliderSetHiliteColor( slider, GadgetListBoxGetHiliteColor( listbox ) );
		GadgetSliderSetHiliteBorderColor( slider, GadgetListBoxGetHiliteBorderColor( listbox ) );

		// up button ------------------------------------------------------------

		// enabled
		GadgetButtonSetEnabledColor( upButton, GadgetSliderGetEnabledColor( slider ) );
		GadgetButtonSetEnabledBorderColor( upButton, GadgetSliderGetEnabledBorderColor( slider ) );
		GadgetButtonSetEnabledSelectedColor( upButton, GadgetSliderGetEnabledSelectedThumbColor( slider ) );
		GadgetButtonSetEnabledSelectedBorderColor( upButton, GadgetSliderGetEnabledSelectedThumbBorderColor( slider ) );

		// disabled
		GadgetButtonSetDisabledColor( upButton, GadgetSliderGetDisabledColor( slider ) );
		GadgetButtonSetDisabledBorderColor( upButton, GadgetSliderGetDisabledBorderColor( slider ) );
		GadgetButtonSetDisabledSelectedColor( upButton, GadgetSliderGetDisabledSelectedThumbColor( slider ) );
		GadgetButtonSetDisabledSelectedBorderColor( upButton, GadgetSliderGetDisabledSelectedThumbBorderColor( slider ) );

		// hilite
		GadgetButtonSetHiliteColor( upButton, GadgetSliderGetHiliteColor( slider ) );
		GadgetButtonSetHiliteBorderColor( upButton, GadgetSliderGetHiliteBorderColor( slider ) );
		GadgetButtonSetHiliteSelectedColor( upButton, GadgetSliderGetHiliteSelectedThumbColor( slider ) );
		GadgetButtonSetHiliteSelectedBorderColor( upButton, GadgetSliderGetHiliteSelectedThumbBorderColor( slider ) );

		// down button ----------------------------------------------------------

		// enabled
		GadgetButtonSetEnabledColor( downButton, GadgetSliderGetEnabledColor( slider ) );
		GadgetButtonSetEnabledBorderColor( downButton, GadgetSliderGetEnabledBorderColor( slider ) );
		GadgetButtonSetEnabledSelectedColor( downButton, GadgetSliderGetEnabledSelectedThumbColor( slider ) );
		GadgetButtonSetEnabledSelectedBorderColor( downButton, GadgetSliderGetEnabledSelectedThumbBorderColor( slider ) );

		// disabled
		GadgetButtonSetDisabledColor( downButton, GadgetSliderGetDisabledColor( slider ) );
		GadgetButtonSetDisabledBorderColor( downButton, GadgetSliderGetDisabledBorderColor( slider ) );
		GadgetButtonSetDisabledSelectedColor( downButton, GadgetSliderGetDisabledSelectedThumbColor( slider ) );
		GadgetButtonSetDisabledSelectedBorderColor( downButton, GadgetSliderGetDisabledSelectedThumbBorderColor( slider ) );

		// hilite
		GadgetButtonSetHiliteColor( downButton, GadgetSliderGetHiliteColor( slider ) );
		GadgetButtonSetHiliteBorderColor( downButton, GadgetSliderGetHiliteBorderColor( slider ) );
		GadgetButtonSetHiliteSelectedColor( downButton, GadgetSliderGetHiliteSelectedThumbColor( slider ) );
		GadgetButtonSetHiliteSelectedBorderColor( downButton, GadgetSliderGetHiliteSelectedThumbBorderColor( slider ) );

	}

}

// GadgetListBoxGetText =======================================================
/** Get the text for a list box entry */
//=============================================================================
UnicodeString GadgetListBoxGetText( GameWindow *listbox, Int row, Int column)
{
	Color color;
	return GadgetListBoxGetTextAndColor( listbox,&color,row,column );
}

// GadgetListBoxGetText =======================================================
/** Get the text for a list box entry */
//=============================================================================
UnicodeString GadgetListBoxGetTextAndColor( GameWindow *listbox, Color *color, Int row, Int column)
{
	*color = 0;
	// sanity
	if( listbox == nullptr  || row == -1 || column == -1)
		return UnicodeString::TheEmptyString;

	// verify that this is a list box
	if( BitIsSet( listbox->winGetStyle(), GWS_SCROLL_LISTBOX ) == FALSE )
		return UnicodeString::TheEmptyString;
	TextAndColor tAndC;
	//UnicodeString result;
	ICoord2D pos;
	pos.x = column;
	pos.y = row;
	TheWindowManager->winSendSystemMsg( listbox, GLM_GET_TEXT, (WindowMsgData)&pos, (WindowMsgData)&tAndC );


		*color = tAndC.color;
		return tAndC.string;

	//return UnicodeString::TheEmptyString;

}

// GadgetListBoxAddEntryText ==================================================
/** Add a new string entry into the listbox at the insert position */
//=============================================================================
Int GadgetListBoxAddEntryText( GameWindow *listbox,
														UnicodeString text,
														Color color, Int row, Int column, Bool overwrite )
{
	if (!listbox)
		return -1;
	if (text.isEmpty())
		text = L" ";
	Int index;
	AddMessageStruct addInfo;
	addInfo.row = row;
	addInfo.column = column;
	addInfo.type = LISTBOX_TEXT;
	addInfo.data = &text;
	addInfo.overwrite = overwrite;
	addInfo.height = -1;
	addInfo.width = -1;

	ListboxData *listData = (ListboxData *)listbox->winGetUserData();
	if (listData == nullptr)
		return -1;
	Bool wasFull = (listData->listLength <= listData->endPos);
	Int newEntryOffset = (wasFull)?0:1;
	Int oldBottomIndex = GadgetListBoxGetBottomVisibleEntry(listbox);

	/// @TODO: Don't do this type cast!
	index = (Int) TheWindowManager->winSendSystemMsg( listbox, GLM_ADD_ENTRY, (WindowMsgData)&addInfo, color );

	//DEBUG_ASSERTLOG(!listData->scrollIfAtEnd, ("Adding line %d (orig end was %d, newEntryOffset is %d, (%d-%d)?=%d, isFull=%d/%d ll=%d, end=%d",
		//index, oldBottomIndex, newEntryOffset, index, oldBottomIndex, newEntryOffset, wasFull, GadgetListBoxIsFull(listbox), listData->listLength, listData->endPos));
	if(listData->scrollIfAtEnd && index - oldBottomIndex == newEntryOffset && GadgetListBoxIsFull(listbox))
	{
	  GadgetListBoxSetBottomVisibleEntry( listbox, index );
	}

	return (index);
}

// GadgetListBoxAddEntryImage =================================================
/** Add a new string entry into the listbox at the insert position */
//=============================================================================
Int GadgetListBoxAddEntryImage( GameWindow *listbox, const Image *image,
															 Int row, Int column,
															 Int hight, Int width,
															 Bool overwrite, Color color )
{
	Int index;
	AddMessageStruct addInfo;
	addInfo.row = row;
	addInfo.column = column;
	addInfo.type = LISTBOX_IMAGE;
	addInfo.data = image;
	addInfo.overwrite = overwrite;
	addInfo.height = hight;
	addInfo.width = width;
	/// @TODO: Don't do this type cast!
	index = (Int) TheWindowManager->winSendSystemMsg( listbox, GLM_ADD_ENTRY, (WindowMsgData)&addInfo, color );
	return (index);
}

Int GadgetListBoxAddEntryImage( GameWindow *listbox, const Image *image,
															 Int row, Int column,
															 Bool overwrite, Color color )
{
	return GadgetListBoxAddEntryImage(listbox, image, row, column,  -1, -1, overwrite, color);
}

// GadgetListBoxSetFont =======================================================
/** Set the font for a listbox control, we need to set the window
	* text font, the tooltip font, and the edit text display strings for
	* the text data itself and the secret text */
//=============================================================================
void GadgetListBoxSetFont( GameWindow *g, GameFont *font )
{
	ListboxData *listData = (ListboxData *)g->winGetUserData();
	DisplayString *dString;

	// set the font for the display strings all windows have
	dString = g->winGetInstanceData()->getTextDisplayString();
	if( dString )
		dString->setFont( font );
	dString = g->winGetInstanceData()->getTooltipDisplayString();
	if( dString )
		dString->setFont( font );

	// listbox specific
	if( listData )
		for( Int i = 0; i < listData->listLength; i++ )
		{
			if(listData->listData[i].cell)
				for( Int j = 0; j < listData->columns; j++ )
				{
					if( listData->listData[i].cell[j].cellType == LISTBOX_TEXT && listData->listData[i].cell[j].data )
					{
						dString = (DisplayString *)listData->listData[i].cell[j].data;
						dString->setFont( font );
					}
				}
		}

}

// GadgetListboxCreateScrollbar ===============================================
/** Create the scroll bar using a slider and two buttons for a listbox */
//=============================================================================
void GadgetListboxCreateScrollbar( GameWindow *listbox )
{
	ListboxData *listData = (ListboxData *)listbox->winGetUserData();
	WinInstanceData winInstData;
	SliderData sData = { 0 };
	Int buttonWidth, buttonHeight;
	Int sliderButtonWidth, sliderButtonHeight;
#if defined(GENONLINE)
	Int edgeGap, sliderGap;
#endif
	Int fontHeight;
	Int top;
	Int bottom;
	UnsignedInt status = listbox->winGetStatus();
	Bool title = FALSE;
	Int width, height;

	// get width and height of listbox
	listbox->winGetSize( &width, &height );

	// do we have a title
	if( listbox->winGetTextLength() )
		title = TRUE;

	// remove unwanted status bits.
	status &= ~(WIN_STATUS_BORDER | WIN_STATUS_HIDDEN | WIN_STATUS_NO_INPUT);

	fontHeight = TheWindowManager->winFontHeight( listbox->winGetFont() );
	top = title ? (fontHeight + 1):0;
	bottom = title ? (height - (fontHeight + 1)):height;

	// initialize instData
	winInstData.init();

	// size of button
	buttonWidth = 21;//GADGET_SIZE;
	buttonHeight = 22;//GADGET_SIZE;
#if defined(GENONLINE)
	// GenOnline @tweak arcticdolphin 08/11/2026 The scroll bar parts scale with the screen height and keep their shape.
	buttonWidth = GameWindowManager::winScaleLayoutSize( buttonWidth );
	buttonHeight = GameWindowManager::winScaleLayoutSize( buttonHeight );
	getScrollbarGaps( edgeGap, sliderGap );
	if( GadgetListBoxHasKitScrollBar() )
	{
		buttonWidth = KIT_SCROLL_COLUMN_WIDTH;
		buttonHeight = buttonWidth;
	}
#endif

	// ----------------------------------------------------------------------
	// Create Top Button
	// ----------------------------------------------------------------------
	status |= WIN_STATUS_IMAGE;

	winInstData.m_owner = listbox;
	winInstData.m_style = GWS_PUSH_BUTTON;

	// if listbox tracks, so will this sub control
	if( BitIsSet( listbox->winGetStyle(), GWS_MOUSE_TRACK ) )
		BitSet( winInstData.m_style, GWS_MOUSE_TRACK );

	listData->upButton =
#if defined(GENONLINE)
		 TheWindowManager->gogoGadgetPushButton( listbox,
																						 status | WIN_STATUS_ACTIVE | WIN_STATUS_ENABLED,
																						 width - buttonWidth - edgeGap, top + edgeGap,
																						 buttonWidth, buttonHeight,
																						 &winInstData, nullptr, TRUE );
#else
		 TheWindowManager->gogoGadgetPushButton( listbox,
																						 status | WIN_STATUS_ACTIVE | WIN_STATUS_ENABLED,
																						 width - buttonWidth -2, top+2,
																						 buttonWidth, buttonHeight,
																						 &winInstData, nullptr, TRUE );
#endif

	// ----------------------------------------------------------------------
	// Create Bottom Button
	// ----------------------------------------------------------------------

	winInstData.init();
	winInstData.m_style = GWS_PUSH_BUTTON;
	winInstData.m_owner = listbox;

	// if listbox tracks, so will this sub control
	if( BitIsSet( listbox->winGetStyle(), GWS_MOUSE_TRACK ) )
		BitSet( winInstData.m_style, GWS_MOUSE_TRACK );

	listData->downButton =
#if defined(GENONLINE)
			 TheWindowManager->gogoGadgetPushButton( listbox,
																							 status | WIN_STATUS_ACTIVE | WIN_STATUS_ENABLED,
																							 width - buttonWidth - edgeGap,
																							 (top + bottom - buttonHeight - edgeGap),
																							 buttonWidth, buttonHeight,
																							 &winInstData, nullptr, TRUE );
#else
			 TheWindowManager->gogoGadgetPushButton( listbox,
																							 status | WIN_STATUS_ACTIVE | WIN_STATUS_ENABLED,
																							 width - buttonWidth -2,
																							 (top + bottom - buttonHeight -2),
																							 buttonWidth, buttonHeight,
																							 &winInstData, nullptr, TRUE );
#endif

	// ----------------------------------------------------------------------
	// create the slider
	// ----------------------------------------------------------------------

	// size of button
	sliderButtonWidth = buttonWidth;//GADGET_SIZE;
#if defined(GENONLINE)
	sliderButtonHeight = GameWindowManager::winScaleLayoutSize( GADGET_SIZE );
#else
	sliderButtonHeight = GADGET_SIZE;
#endif

	// initialize instData
	winInstData.init();
	winInstData.m_style = GWS_VERT_SLIDER;
	winInstData.m_owner = listbox;

	// if listbox tracks, so will this sub control
	if( BitIsSet( listbox->winGetStyle(), GWS_MOUSE_TRACK ) )
		BitSet( winInstData.m_style, GWS_MOUSE_TRACK );

	// initialize sData
	memset( &sData, 0, sizeof(SliderData) );

	// Create Slider
	listData->slider =
#if defined(GENONLINE)
			TheWindowManager->gogoGadgetSlider( listbox,
																					status | WIN_STATUS_ACTIVE | WIN_STATUS_ENABLED,
																					width - sliderButtonWidth - edgeGap,
																					(top + buttonHeight + sliderGap),
																					sliderButtonWidth, bottom - (2 * buttonHeight) - (2 * sliderGap),
																					&winInstData, &sData, nullptr, TRUE );
#else
			TheWindowManager->gogoGadgetSlider( listbox,
																					status | WIN_STATUS_ACTIVE | WIN_STATUS_ENABLED,
																					width - sliderButtonWidth - 2,
																					(top + buttonHeight + 3),
																					sliderButtonWidth, bottom - (2 * buttonHeight) - 6,
																					&winInstData, &sData, nullptr, TRUE );
#endif

	// we now have all the scrollbar parts, this better be set :)
	listData->scrollBar = TRUE;

}

#if defined(GENONLINE)
//=============================================================================
Bool GadgetListBoxHasKitScrollBar( void )
{
	if( TheMappedImageCollection == nullptr )
		return FALSE;

	Int i;
	for( i = 0; i < KIT_SCROLL_IMAGE_COUNT; ++i )
	{
		if( s_kitScrollImages[i] == nullptr )
			s_kitScrollImages[i] = TheMappedImageCollection->findImageByName( s_kitScrollImageNames[i] );

		if( s_kitScrollImages[i] == nullptr )
			return FALSE;
	}
	return TRUE;
}

//=============================================================================
const Image *GadgetListBoxGetKitScrollImage( KitScrollImage which )
{
	if( which < 0 || which >= KIT_SCROLL_IMAGE_COUNT || GadgetListBoxHasKitScrollBar() == FALSE )
		return nullptr;

	return s_kitScrollImages[which];
}

//=============================================================================
// GenOnline @tweak arcticdolphin 08/11/2026 Kit lists with a layout border draw it at the kit line weight.
// Kit frame of a colour drawn list: the combo field border for drop-downs, the kit line for bordered lists, else 0
Int GadgetListBoxGetKitListFrame( GameWindow *window )
{
	if( BitIsSet( window->winGetStatus(), WIN_STATUS_IMAGE ) )
		return 0;

	Int comboFrame = GadgetListBoxGetKitComboFrame( window );
	if( comboFrame > 0 )
		return comboFrame;

	Color border = GadgetListBoxGetEnabledBorderColor( window );
	if( border == WIN_COLOR_UNDEFINED )
		return 0;

	UnsignedByte red, green, blue, alpha;
	GameGetColorComponents( border, &red, &green, &blue, &alpha );
	if( alpha == 0 )
		return 0;

	return GadgetListBoxGetKitScrollLineWidth();
}

// GenOnline @bugfix arcticdolphin 22/11/2026 The list text draws below a 4 unit top inset and above the kit frame, so the display height loses both.
Int GadgetListBoxGetTextInset( GameWindow *listbox )
{
	if( GadgetListBoxGetKitComboFrame( listbox ) > 0 )
		return 0;

	return 4 + GadgetListBoxGetKitListFrame( listbox );
}

//=============================================================================
// GenOnline @tweak arcticdolphin 08/11/2026 The kit scroll column has one separator line like the combo arrow join.
Int GadgetListBoxGetKitScrollLineWidth( void )
{
	const Image *line = GadgetListBoxGetKitScrollImage( KIT_SCROLL_LINE );
	if( line == nullptr || TheDisplay == nullptr )
		return 0;

	Real layoutScale = (Real)TheDisplay->getHeight() / 600.0f;
	Int width = REAL_TO_INT_CEIL( line->getBorder() * layoutScale - 0.01f );
	if( width < 1 )
		width = 1;
	return width;
}

//=============================================================================
// GenOnline @bugfix arcticdolphin 08/11/2026 The kit scroll chevrons, track and thumb share one centre line at every scale.
void GadgetListBoxGetKitScrollSpan( KitScrollSpan which, Int columnX, Int columnWidth, Int *spanX, Int *spanWidth )
{
	Int separator = GadgetListBoxGetKitScrollLineWidth();
	if( separator > columnWidth / 2 )
		separator = 0;
	Int contentWidth = columnWidth - separator;
	if( contentWidth < 1 )
		contentWidth = 1;

	Int width = contentWidth;
	// GenOnline @tweak arcticdolphin 09/12/2026 The thumb box spans the column like the arrow cells.
	if( which != KIT_SCROLL_SPAN_CONTENT && which != KIT_SCROLL_SPAN_THUMB )
	{
		width = GameWindowManager::winScaleLayoutSize( KIT_SCROLL_CHANNEL_WIDTH );
		if( which == KIT_SCROLL_SPAN_CHEVRON )
		{
			Int chevronWidth = REAL_TO_INT_FLOOR( contentWidth * KIT_SCROLL_CHEVRON_SHARE + 0.5f );
			if( chevronWidth > width )
				width = chevronWidth;
		}

		Int widest = contentWidth - 2 * separator;
		if( widest < 1 )
			widest = contentWidth;
		if( width > widest )
			width = widest;
		if( width < 1 )
			width = 1;
		// same parity as the column, so every span centres on the same line without rounding
		if( (contentWidth - width) % 2 != 0 )
			width += 1;
	}

	// GenOnline @tweak arcticdolphin 08/11/2026 Centred left of the list frame on the right, as thick as the separator, like the arrow chevrons.
	*spanX = columnX + (contentWidth - width) / 2;
	*spanWidth = width;
}

//=============================================================================
// GenOnline @tweak arcticdolphin 08/12/2026 A list that fits shows no scroll thumb and greys its arrows.
Bool GadgetListBoxKitScrollHasTravel( GameWindow *slider )
{
	GameWindow *thumb = slider ? slider->winGetChild() : nullptr;
	if( thumb == nullptr )
		return FALSE;

	ICoord2D trackSize, thumbSize;
	slider->winGetSize( &trackSize.x, &trackSize.y );
	thumb->winGetSize( &thumbSize.x, &thumbSize.y );
	return thumbSize.y < trackSize.y;
}

//=============================================================================
// GenOnline @bugfix arcticdolphin 09/12/2026 The hidden thumb fills the scroll gutter of a list that fits, so a press there must not sound like a button.
Bool GadgetListBoxIsIdleKitScrollPart( GameWindow *button )
{
	if( button == nullptr || GadgetListBoxHasKitScrollBar() == FALSE )
		return FALSE;

	GameWindow *listbox = button->winGetParent();
	if( listbox && BitIsSet( listbox->winGetStyle(), GWS_VERT_SLIDER ) )
		listbox = listbox->winGetParent();
	if( listbox == nullptr || BitIsSet( listbox->winGetStyle(), GWS_SCROLL_LISTBOX ) == FALSE )
		return FALSE;

	GameWindow *slider = GadgetListBoxGetSlider( listbox );
	if( slider == nullptr )
		return FALSE;
	if( button != slider->winGetChild() && button != GadgetListBoxGetUpButton( listbox ) && button != GadgetListBoxGetDownButton( listbox ) )
		return FALSE;

	return GadgetListBoxKitScrollHasTravel( slider ) == FALSE;
}

//=============================================================================
// GenOnline @tweak arcticdolphin 08/11/2026 Kit list frames, scroll cells and the separator share one line weight.
void GadgetListBoxDrawKitLines( Int x, Int y, Int width, Int height,
																Bool left, Bool top, Bool right, Bool bottom )
{
	const Image *line = GadgetListBoxGetKitScrollImage( KIT_SCROLL_LINE );
	Int thickness = GadgetListBoxGetKitScrollLineWidth();
	if( line == nullptr || thickness <= 0 || width <= 0 || height <= 0 )
		return;

	Int across = thickness;
	if( across > width )
		across = width;
	Int down = thickness;
	if( down > height )
		down = height;

	if( top )
		TheWindowManager->winDrawImage( line, x, y, x + width, y + down );
	if( bottom )
		TheWindowManager->winDrawImage( line, x, y + height - down, x + width, y + height );
	if( left )
		TheWindowManager->winDrawImage( line, x, y, x + across, y + height );
	if( right )
		TheWindowManager->winDrawImage( line, x + width - across, y, x + width, y + height );
}

//=============================================================================
// GenOnline @tweak arcticdolphin 26/11/2026 Every sortable list header cell fills the same dark strip with a muted label, the active sort label is white with a chevron.
void GadgetListBoxDrawHeaderCell( GameWindow *cell, WinInstanceData *instData, Int labelInset, Int sort,
																	Bool left, Bool right )
{
	Int x, y, width, height, textWidth, textHeight;
	cell->winGetScreenPosition( &x, &y );
	cell->winGetSize( &width, &height );

	TheWindowManager->winFillRect( GOUIColor( GOUICOLOR_FIELD_FILL, GameMakeColor( 5, 7, 15, 255 ) ), 1.0f, x, y, x + width, y + height );
	// The list frame below draws the line that separates the header, so the strip only adds the top and the outer sides.
	GadgetListBoxDrawKitLines( x, y, width, height, left, TRUE, right, FALSE );

	DisplayString *text = instData->getTextDisplayString();
	if( text == nullptr || text->getTextLength() == 0 )
		return;
	GameFont *font = TheHeaderTemplateManager->getFontFromTemplate( "GOLabelSmall" );
	if( font == nullptr )
		font = cell->winGetFont();
	if( text->getFont() != font )
		text->setFont( font );
	text->setWordWrap( 0 );

	// GenOnline @tweak arcticdolphin 01/12/2026 A sortable header under the mouse lights in the kit hover colour like every other clickable label.
	const Bool hovered = BitIsSet( instData->getState(), WIN_STATE_HILITED );
	Color textColor = GOUIColor( GOUICOLOR_MUTED, GameMakeColor( 154, 163, 199, 255 ) );
	if( hovered )
		textColor = GenOnlineKitTextColor( TRUE );
	else if( sort != 0 )
		textColor = GameMakeColor( 255, 255, 255, 255 );

	text->getSize( &textWidth, &textHeight );
	IRegion2D clipRegion;
	clipRegion.lo.x = x;
	clipRegion.lo.y = y;
	clipRegion.hi.x = x + width;
	clipRegion.hi.y = y + height;
	text->setClipRegion( &clipRegion );
	const Int textX = x + labelInset + GameWindowManager::winScaleLayoutSize( TEXT_X_OFFSET );
	// GenOnline @bugfix arcticdolphin 02/12/2026 The capitals of the label and the chevron centre on the middle of the cell, the line height adds leading below them.
	const Int middle = y + height / 2;
	const Int textY = font->capHeight > 0 ? middle - font->capTop - font->capHeight / 2 : y + (height - textHeight) / 2;
	text->draw( textX, textY, textColor, GameMakeColor( 0, 0, 0, 255 ) );
	if( sort == 0 )
		return;

	// GenOnline @tweak arcticdolphin 01/12/2026 The sort direction is the kit chevron after the label, pointing down for a descending sort.
	const Int size = textHeight;
	GenOnlineDrawDockIcon( sort == 2 ? "GODockChevronDown" : "GenOnlineDockChevronUp", hovered,
		textX + textWidth + GameWindowManager::winScaleLayoutSize( 2 ), middle - size / 2, size );
}

//=============================================================================
// GenOnline @tweak arcticdolphin 08/11/2026 Window frames drawn from the layout border colour use the kit line weight.
Bool GadgetListBoxGetKitFrameColor( Color layoutBorder, Color *frameColor )
{
	if( layoutBorder == WIN_COLOR_UNDEFINED || GadgetListBoxGetKitScrollLineWidth() <= 0 )
		return FALSE;

	UnsignedByte red, green, blue, alpha;
	GameGetColorComponents( layoutBorder, &red, &green, &blue, &alpha );
	if( alpha == 0 )
		return FALSE;

	// GenOnline @tweak arcticdolphin 27/11/2026 A layout border in the control edge or the accent colour of the kit takes that colour of the theme.
	const Bool isEdge = red == 98 && green == 109 && blue == 250;
	if( isEdge || (red == 186 && green == 255 && blue == 12) )
	{
		Color themed;
		if( GOUIColorFind( isEdge ? GOUICOLOR_LINE_HILITE : GOUICOLOR_HILITE, &themed ) )
		{
			*frameColor = (themed & 0x00FFFFFF) | (layoutBorder & 0xFF000000);
			return TRUE;
		}
		*frameColor = layoutBorder;
		return TRUE;
	}

	// older retail blues left in the layouts take the kit line colour
	if( red < 64 && green < 64 && blue >= 150 )
	{
		Color themed;
		if( GOUIColorFind( GOUICOLOR_LINE, &themed ) )
		{
			*frameColor = (themed & 0x00FFFFFF) | (layoutBorder & 0xFF000000);
			return TRUE;
		}
		*frameColor = GameMakeColor( 47, 55, 168, alpha );
		return TRUE;
	}

	// GenOnline @bugfix arcticdolphin 09/11/2026 A border in the palette line or hilite colour keeps its colour at the kit line weight.
	Color paletteLine;
	Color paletteHilite;
	if( (GOUIColorFind( GOUICOLOR_LINE, &paletteLine ) && sameKitFrameRGB( layoutBorder, paletteLine ))
		|| (GOUIColorFind( GOUICOLOR_HILITE, &paletteHilite ) && sameKitFrameRGB( layoutBorder, paletteHilite )) )
	{
		*frameColor = layoutBorder;
		return TRUE;
	}

	return FALSE;
}

//=============================================================================
void GadgetListBoxDrawKitFrame( Color color, Int x, Int y, Int width, Int height )
{
	Int thickness = GadgetListBoxGetKitScrollLineWidth();
	if( thickness <= 0 )
		return;

	if( height < 2 * thickness + 1 && width >= height )
	{
		Int top = y + height / 2 - thickness / 2;
		TheWindowManager->winFillRect( color, 1.0f, x, top, x + width, top + thickness );
		return;
	}

	if( width < 2 * thickness + 1 )
	{
		Int left = x + width / 2 - thickness / 2;
		TheWindowManager->winFillRect( color, 1.0f, left, y, left + thickness, y + height );
		return;
	}

	TheWindowManager->winFillRect( color, 1.0f, x, y, x + width, y + thickness );
	TheWindowManager->winFillRect( color, 1.0f, x, y + height - thickness, x + width, y + height );
	TheWindowManager->winFillRect( color, 1.0f, x, y + thickness, x + thickness, y + height - thickness );
	TheWindowManager->winFillRect( color, 1.0f, x + width - thickness, y + thickness, x + width, y + height - thickness );
}

//=============================================================================
Int GadgetListBoxGetKitComboFrame( GameWindow *listbox )
{
	if( listbox == nullptr || TheDisplay == nullptr || GadgetListBoxHasKitScrollBar() == FALSE )
		return 0;

	GameWindow *combo = listbox->winGetParent();
	if( combo == nullptr || BitIsSet( combo->winGetStyle(), GWS_COMBO_BOX ) == FALSE ||
			GadgetComboBoxGetListBox( combo ) != listbox )
		return 0;

	GameWindow *editBox = GadgetComboBoxGetEditBox( combo );
	if( editBox == nullptr )
		return 0;

	// the field art must carry border rows, like the bordered three piece draw
	const Image *left = GadgetTextEntryGetEnabledImageLeft( editBox );
	const Image *center = GadgetTextEntryGetEnabledImageCenter( editBox );
	const Image *right = GadgetTextEntryGetEnabledImageRight( editBox );
	if( left == nullptr || center == nullptr || right == nullptr ||
			left->getBorder() <= 0.0f || center->getBorder() <= 0.0f || right->getBorder() <= 0.0f )
		return 0;

	Real layoutScale = (Real)TheDisplay->getHeight() / 600.0f;
	Int frame = REAL_TO_INT_CEIL( left->getBorder() * layoutScale - 0.01f );
	if( frame < 1 )
		frame = 1;
	return frame;
}

//=============================================================================
Int GadgetListBoxGetKitComboRowTrim( GameWindow *listbox )
{
	if( GadgetListBoxGetKitComboFrame( listbox ) <= 0 )
		return 0;

	// the UI fonts leave a quarter of their height blank above the capitals
	return TheWindowManager->winFontHeight( listbox->winGetFont() ) / KIT_COMBO_ROW_TRIM_DIVISOR;
}

//=============================================================================
Int GadgetListBoxGetKitComboHeight( GameWindow *listbox, Int rows )
{
	Int frame = GadgetListBoxGetKitComboFrame( listbox );
	if( frame <= 0 )
		return 0;

	Int pitch = TheWindowManager->winFontHeight( listbox->winGetFont() ) + 1 - GadgetListBoxGetKitComboRowTrim( listbox );
	return KIT_COMBO_TEXT_TOP + rows * pitch + frame;
}

#endif
// GadgetListBoxAddMultiSelect ================================================
/** Enable multi selections for a listbox
	*
	* ASSUMPTION: The listLength must already be set at this time so
	* that we can make enough space to hold all the selection data, if you
	* change the list length you must also change the selection array
	* for multi select listboxes
	*/
//=============================================================================
void GadgetListBoxAddMultiSelect( GameWindow *listbox )
{
	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();

	DEBUG_ASSERTCRASH(listboxData && listboxData->selections == nullptr, ("selections is not null"));
	listboxData->selections = NEW Int [listboxData->listLength];
	DEBUG_LOG(( "Enable list box multi select: listLength (select) = %d * %d = %d bytes;",
					 listboxData->listLength, sizeof(Int),
					 listboxData->listLength *sizeof(Int) ));

	if( listboxData->selections == nullptr )
	{

		delete[]( listboxData->listData );
		listboxData->listData = nullptr;
		return;

	}

	memset( listboxData->selections, -1,
		      listboxData->listLength * sizeof(Int) );

	// set mutliselect flag
	listboxData->multiSelect = TRUE;

	// adjust the input procedure for the listbox
	listbox->winSetInputFunc( GadgetListBoxMultiInput );

}

// GadgetListBoxRemoveMultiSelect =============================================
/** Remove multi select capability from a listbox */
//=============================================================================
void GadgetListBoxRemoveMultiSelect( GameWindow *listbox )
{
	ListboxData *listData = (ListboxData *)listbox->winGetUserData();

	delete[]( listData->selections );
	listData->selections = nullptr;

	listData->multiSelect = FALSE;

	// adjust the input procedure for the listbox
	listbox->winSetInputFunc( GadgetListBoxInput );

}

// GadgetListBoxSetListLength =================================================
/** Set OR reset the list length data contained in the listboxData
	* parameter.  When adjusting the size of lists we also have to
	* adjust multiselection lists if present and any display
	* strings present */
//=============================================================================
void GadgetListBoxSetListLength( GameWindow *listbox, Int newLength )
{
	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();


//	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();
//	ListEntry *newData = (ListEntry *)malloc(newLength * sizeof(ListEntry));
	DEBUG_ASSERTCRASH(listboxData, ("We don't have our needed listboxData!"));
	if( !listboxData )
		return;
	DEBUG_ASSERTCRASH(listboxData->columns > 0,("We need at least one Column in the listbox"));
	if( listboxData->columns < 1 )
		return;

  Int columns = listboxData->columns;
	ListEntryRow *newData = NEW ListEntryRow[ newLength ];
	DEBUG_ASSERTCRASH(newData, ("Unable to allocate new data structures for the Listbox"));
	if( !newData )
		return;
	Int i;
  // zero out the new Data structure
	memset( newData, 0, newLength  * sizeof( ListEntryRow ) );

	// we want to copy over different amounts of data depending on if we're adding
	// to the list box or removing from the listbox
	if(newLength >= listboxData->listLength)
	{
		memcpy(newData,listboxData->listData,listboxData->listLength * sizeof( ListEntryRow ) );
	}
	else
	{
		// If we're removing entries from the listbox, we need to reset the length,
		// position, and selection to their new places
		if( listboxData->displayPos >newLength)
			listboxData->displayPos = newLength;
		//if we're multiselect, just select no position
		if(listboxData->selectPos > newLength || listboxData->multiSelect)
			listboxData->selectPos = -1;
    if(listboxData->insertPos > newLength)
			listboxData->insertPos = newLength;

#if defined(GENONLINE)
    // GenOnline @bugfix arcticdolphin 08/11/2026 Keep the end of a shorter or empty list in place because appends past it read beyond the rows.
    if( listboxData->endPos > newLength )
    	listboxData->endPos = newLength;
#else
    listboxData->endPos = newLength;
#endif
		//copy only the data that we'll be needing.
		memcpy(newData,listboxData->listData,newLength * sizeof( ListEntryRow ) );
	}

	// Loop through and destroy any display strings we've allocated that aren't used
	for( i = 0; i < listboxData->listLength; i++ )
	{
		//We're now onto a row of cells we are not using anymore Pull off the cells and loop through them
		ListEntryCell *cells = listboxData->listData[i].cell;
		for (int j = columns - 1; j >=0; j-- )
		{
			if(!cells)
				break;
			if ( i >= newLength )
			{
				if( cells[j].cellType == LISTBOX_TEXT  && i >= newLength)
				{
					// If we can delete the stuff that won't be showing up in the new listData structure
					if ( cells[j].data )
					{
						TheDisplayStringManager->freeDisplayString((DisplayString *) cells[j].data );
					}
				}
//				free(cells[j].userData);
			}
		}
		if (i >= newLength) {
			delete[](listboxData->listData[i].cell);
			listboxData->listData[i].cell = nullptr;
		}
	}

	listboxData->listLength = newLength;

	delete[]( listboxData->listData );
	listboxData->listData = newData;

	//reset the total height
	computeTotalHeight(listbox);

  // Sanity check that everything was created properly
	if( listboxData->listData == nullptr )
	{

		DEBUG_LOG(( "Unable to allocate listbox data pointer" ));
		assert( 0 );
		return;

	}

	// adjust the selection array for multi select listboxes
	if( listboxData->multiSelect )
	{

		GadgetListBoxRemoveMultiSelect( listbox );
		GadgetListBoxAddMultiSelect( listbox );

	}

}

//=============================================================================
Int GadgetListBoxGetListLength( GameWindow *listbox )
{
	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();
	if (listboxData)
		return listboxData->listLength;

	return 0;
}

//=============================================================================
Int GadgetListBoxGetMaxSelectedLength( GameWindow *listbox )
{
	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();
	if (listboxData)
		return listboxData->multiSelect ? listboxData->listLength : 1;

	return 0;
}

// GadgetListBoxGetNumEntries =================================================
/** Get the list length data contained in the listboxData
	* parameter. */
//=============================================================================
Int GadgetListBoxGetNumEntries( GameWindow *listbox )
{
	if (!listbox)
		return 0;

	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();
	if (listboxData)
		return listboxData->endPos;

	return 0;
}

//-------------------------------------------------------------------------------------------------
/** Get the selected item(s) of a listbox.  For a single select listbox the parameter
	* should be a single integer pointer.  For a multi select listbox the parameter
	* should be an (Int *), this array returned will be an array of indices of the selected items
	* of the list box.  An entry of -1 in this array is the "end" of the selected list,
	* and this list will never be larger than the max items in the list box */
//-------------------------------------------------------------------------------------------------
void GadgetListBoxGetSelected( GameWindow *listbox, Int *selectList )
{

	// sanity
	if( listbox == nullptr )
		return;

	// get selected indices via system message
	TheWindowManager->winSendSystemMsg( listbox, GLM_GET_SELECTION, 0, (WindowMsgData)selectList );

}

//-------------------------------------------------------------------------------------------------
/** Set the selected item of a listbox.  The parameter is a single integer.  If
  * the selected index is less than 0, nothing is selected. */
//-------------------------------------------------------------------------------------------------
void GadgetListBoxSetSelected( GameWindow *listbox, Int selectIndex )
{

	// sanity
	if( listbox == nullptr )
		return;

	// set selected index via system message
	TheWindowManager->winSendSystemMsg( listbox, GLM_SET_SELECTION, (WindowMsgData)(&selectIndex), 1 );

}

//-------------------------------------------------------------------------------------------------
/** Set the selected item of a listbox. */
//-------------------------------------------------------------------------------------------------
void GadgetListBoxSetSelected( GameWindow *listbox, const Int *selectList, Int selectCount )
{
	// sanity
	if( listbox == nullptr )
		return;
	// set selected index via system message
	TheWindowManager->winSendSystemMsg( listbox, GLM_SET_SELECTION, (WindowMsgData)selectList, selectCount );
}

//-------------------------------------------------------------------------------------------------
/** Reset the content of the listbox */
//-------------------------------------------------------------------------------------------------
void GadgetListBoxReset( GameWindow *listbox )
{

	// sanity
	if( listbox == nullptr )
		return;

	// reset via system message
	TheWindowManager->winSendSystemMsg( listbox, GLM_DEL_ALL, 0, 0 );

}

#if defined(GENONLINE)
//-------------------------------------------------------------------------------------------------
/** Suppress per-entry height/scrollbar recompute until GadgetListBoxEndBatchAdd. */
//-------------------------------------------------------------------------------------------------
void GadgetListBoxBeginBatchAdd( GameWindow *listbox )
{
	DEBUG_ASSERTCRASH( s_batchAddListbox == nullptr,
		("GadgetListBoxBeginBatchAdd: a batch is already open - nesting is not supported") );

	s_batchAddListbox = listbox;
}

//-------------------------------------------------------------------------------------------------
/** End the batch and recompute layout once. */
//-------------------------------------------------------------------------------------------------
void GadgetListBoxEndBatchAdd( GameWindow *listbox )
{
	if( s_batchAddListbox == listbox )
		s_batchAddListbox = nullptr;

	if( listbox != nullptr && listbox->winGetUserData() != nullptr )
		computeTotalHeight( listbox );
}

#endif
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void GadgetListBoxSetItemData( GameWindow *listbox, void *data, Int row, Int column )
{
	ICoord2D pos;
	pos.x = column;
	pos.y = row;

	if (listbox)
		TheWindowManager->winSendSystemMsg( listbox, GLM_SET_ITEM_DATA, (WindowMsgData)&pos, (WindowMsgData)data);

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void *GadgetListBoxGetItemData( GameWindow *listbox, Int row, Int column)
{
	void *data = nullptr;
	ICoord2D pos;
	pos.x = column;
	pos.y = row;

	if (listbox)
	{
		TheWindowManager->winSendSystemMsg( listbox, GLM_GET_ITEM_DATA, (WindowMsgData)&pos, (WindowMsgData)&data);
	}
	return (data);

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Int GadgetListBoxGetBottomVisibleEntry( GameWindow *window )
{
	if (!window)
		return 0;

	ListboxData *listData = (ListboxData *)window->winGetUserData();
	if (!listData)
		return 0;

	return getListboxBottomEntry(listData);

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
bool GadgetListBoxIsFull(GameWindow *window)
{
	if (!window)
		return FALSE;
	ListboxData *listData = (ListboxData *)window->winGetUserData();
	if (!listData)
		return FALSE;

	Int entry = getListboxBottomEntry(listData);
	if(listData->listData[entry].listHeight >= listData->displayPos + listData->displayHeight - 5)
		return TRUE;
	else
		return FALSE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void GadgetListBoxSetBottomVisibleEntry( GameWindow *window, Int newPos )
{
	if (!window)
		return;

	ListboxData *listData = (ListboxData *)window->winGetUserData();
	if (!listData)
		return;

#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 22/11/2026 Scrolling to the last entry moves the top by the height of that entry, so a wrapped last entry is not clipped.
	if( newPos == listData->endPos - 1 && newPos > 0 )
	{
		Int top = 0;
		while( top < newPos && listData->listData[newPos].listHeight > ( top > 0 ? listData->listData[top - 1].listHeight + 1 : 0 ) + listData->displayHeight )
			++top;

		adjustDisplay( window, top - getListboxTopEntry( listData ), true );
		return;
	}
#endif
#if defined(GENONLINE)

#endif
	int prevPos = GadgetListBoxGetBottomVisibleEntry( window );

	adjustDisplay(window, newPos - prevPos + 1, true);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Int GadgetListBoxGetTopVisibleEntry( GameWindow *window )
{
	if (!window)
		return 0;

	ListboxData *listData = (ListboxData *)window->winGetUserData();
	if (!listData)
		return 0;

	return getListboxTopEntry(listData);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void GadgetListBoxSetTopVisibleEntry( GameWindow *window, Int newPos )
{
	if (!window)
		return;

	ListboxData *listData = (ListboxData *)window->winGetUserData();
	if (!listData)
		return;

	int prevPos = GadgetListBoxGetTopVisibleEntry( window );

	adjustDisplay(window, newPos - prevPos, true);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void GadgetListBoxSetAudioFeedback( GameWindow *listbox, Bool enable )
{
	if (!listbox)
		return;
	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();
	if (!listboxData)
		return;

	listboxData->audioFeedback = enable;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Int GadgetListBoxGetNumColumns( GameWindow *listbox )
{
	if (!listbox)
		return 0;
	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();
	if (!listboxData)
		return 0;

	return listboxData->columns;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Int GadgetListBoxGetColumnWidth( GameWindow *listbox, Int column )
{
	if (!listbox)
		return 0;
	ListboxData *listboxData = (ListboxData *)listbox->winGetUserData();
	if (!listboxData)
		return 0;
	if (listboxData->columns <= column || column < 0)
		return 0;

	return listboxData->columnWidth[column];
}

#if defined(GENONLINE)
//=============================================================================
// ListBox row entry animation
// each listbox must opt in by calling SetListBoxRowAnimMode.
// Only a row that is new, or that moves to another position, is animated. A row that scrolls into view and a list
// that opens again are drawn in place.
//=============================================================================
struct RowAnimState
{
	Real        offset;         // rows between where the row is drawn and where it belongs, eases to zero
	Real        lastIndex;      // the row position at the last draw
	UnsignedInt lastUpdateTime; // last time this row was drawn
};

struct ListAnimState
{
	ListRowAnimMode mode;
	UnsignedInt frameTime;      // the time of the draw pass in progress
	Int count;                  // entries in the list in this draw pass
	Int previousCount;          // entries in the list in the draw pass before
	Bool reopened;              // this draw pass follows a pause, so nothing in it counts as new
	std::map<Int, RowAnimState> rows;
};

static std::map<GameWindow*, ListAnimState> theListAnimState;

static const UnsignedInt ROW_ANIM_PAUSE_MS = 100;  // a longer gap between draws means the row or the list was out of sight
static const Real ROW_ANIM_ENTRY_OFFSET = 0.5f;    // a new row starts this many rows below its place
static const Real ROW_ANIM_RATE = 18.0f;           // the share of the remaining offset that is closed per second, as an exponent
static const Real ROW_ANIM_SNAP = 0.02f;           // an offset below this many rows is drawn in place

void SetListBoxRowAnimMode(GameWindow *window, ListRowAnimMode mode)
{
	if (!window)
		return;

	// A new window can reuse the address of a destroyed one, so its state starts empty.
	ListAnimState &list = theListAnimState[window];
	list = ListAnimState();
	list.mode = mode;
}

void ApplyListBoxRowAnimation(GameWindow *window, Int rowIndex, Int rowHeight, Int &drawY)
{
	if (!window)
		return;

	// only animate listboxes that have explicitly opted in
	std::map<GameWindow*, ListAnimState>::iterator it = theListAnimState.find(window);
	if (it == theListAnimState.end())
		return;

	ListAnimState &list = it->second;
	const UnsignedInt now = timeGetTime();
	if (now != list.frameTime)
	{
		const Int count = GadgetListBoxGetNumEntries(window);
		list.reopened = list.frameTime == 0 || now - list.frameTime > ROW_ANIM_PAUSE_MS;
		list.previousCount = (list.reopened || count < list.count) ? count : list.count;
		list.count = count;
		list.frameTime = now;
	}

	Int key = rowIndex;
	if (list.mode == LIST_ROW_ANIM_ID)
	{
		// GenOnline @fix bobtista 03/12/2026 The item data holds an Int, which a 64-bit pointer narrows to through intptr_t.
		key = (Int)(intptr_t)GadgetListBoxGetItemData(window, rowIndex);
		if (key <= 0)
			return;
	}

	const Real rowPos = (Real)rowIndex;
	std::map<Int, RowAnimState>::iterator rowIt = list.rows.find(key);
	if (rowIt == list.rows.end())
	{
		// An append only list knows a new row by its index. A keyed list knows it by an unseen key while the list grows,
		// which leaves out a row that only scrolls into view.
		const Bool isNew = !list.reopened && (list.mode == LIST_ROW_ANIM_ID ? list.count > list.previousCount : rowIndex >= list.previousCount);
		RowAnimState state;
		state.offset = isNew ? ROW_ANIM_ENTRY_OFFSET : 0.0f;
		state.lastIndex = rowPos;
		state.lastUpdateTime = now;
		rowIt = list.rows.insert(std::make_pair(key, state)).first;
	}

	RowAnimState &row = rowIt->second;
	const UnsignedInt elapsedMs = now - row.lastUpdateTime;
	row.lastUpdateTime = now;
	if (list.reopened || elapsedMs > ROW_ANIM_PAUSE_MS)
	{
		row.offset = 0.0f;
	}
	else
	{
		// A keyed row that changed position keeps its place on screen and glides to the new one.
		if (list.mode == LIST_ROW_ANIM_ID)
			row.offset += row.lastIndex - rowPos;
		row.offset *= (Real)exp(-ROW_ANIM_RATE * (elapsedMs / (Real)MSEC_PER_SECOND));
		if (fabs(row.offset) < ROW_ANIM_SNAP)
			row.offset = 0.0f;
	}
	row.lastIndex = rowPos;

	drawY += (Int)floor(row.offset * (Real)rowHeight + 0.5f);
}
#endif
