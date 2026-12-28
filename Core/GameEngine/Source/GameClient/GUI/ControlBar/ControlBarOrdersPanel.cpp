/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 Electronic Arts Inc.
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

// Orders panel. A drawer at the right edge of the command bar with the battle stance of the selected
// units and the reverse move order. Its handle opens and closes it. Under the Pro art it wears the
// bar's own frame, slides out to the right and is as tall as the bar, so more buttons fit below. The
// Classic bar leaves no room there, so the drawer sits on top of that bar and slides out to the left.
// The stance button brings out a list of all stances above the drawer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if RTS_ZEROHOUR

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/OptionPreferences.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"

#include <Utility/algorithm_adapter.h>

enum { ORDERS_STANCE, ORDERS_REVERSE_MOVE };

// the pictures' sizes, in pixels of a 1920 by 1080 screen
static const Int ORDERS_BUTTON_WIDTH = 44;
static const Int ORDERS_BUTTON_HEIGHT = 26;
static const Int ORDERS_HANDLE_WIDTH = 16;
static const Int ORDERS_HANDLE_HEIGHT = 128;
static const Int ORDERS_SHORT_HANDLE_WIDTH = 18;	// on the Classic bar, as high as a button
// from the top of the bar's stone line down to its first command row
static const Int ORDERS_FIRST_BUTTON = 22;
static const Int ORDERS_BUTTON_GAP = 4;
static const Int ORDERS_PLAIN_INSET = 4;
// from the Classic power bar up to the top of the rail it lies in
static const Int ORDERS_RAIL_HEIGHT = 10;

static const UnsignedInt ORDERS_SLIDE_TIME = 140;
// how long a stance just clicked shows before the logic has to agree
static const UnsignedInt ORDERS_STANCE_WAIT = 1500;

static const Color ORDERS_PLAIN_COLOR = GameMakeColor( 12, 13, 15, 235 );
static const Color ORDERS_PLAIN_BORDER = GameMakeColor( 74, 78, 84, 255 );

//-------------------------------------------------------------------------------------------------
static WindowMsgHandledType OrdersPanelSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if( msg != GBM_SELECTED && msg != GBM_SELECTED_RIGHT )
	{
		return MSG_IGNORED;
	}
	TheControlBar->processOrdersPanelClick( (GameWindow *)mData1, msg == GBM_SELECTED_RIGHT );
	return MSG_HANDLED;
}

//-------------------------------------------------------------------------------------------------
static void OrdersPanelDraw( GameWindow *window, WinInstanceData *instData )
{
	TheControlBar->drawOrdersPanel( window );
}

//-------------------------------------------------------------------------------------------------
static void OrdersPanelTooltip( GameWindow *window, WinInstanceData *instData, UnsignedInt mouse )
{
	TheControlBar->showOrdersTooltip( window, instData->m_tooltipDelay );
}

//-------------------------------------------------------------------------------------------------
static Int scaleX( Int pixels )
{
	return std::max<Int>( 1, REAL_TO_INT( pixels * (Int)TheDisplay->getWidth() / 1920.0f + 0.5f ) );
}

//-------------------------------------------------------------------------------------------------
static Int scaleY( Int pixels )
{
	return std::max<Int>( 1, REAL_TO_INT( pixels * (Int)TheDisplay->getHeight() / 1080.0f + 0.5f ) );
}

//-------------------------------------------------------------------------------------------------
static const Image *findOrdersImage( const char *army, const char *picture, const char *state, const Image *fallback )
{
	AsciiString name;
	name.format( "OrdersPanel%s%s%s", army, picture, state );
	const Image *image = TheMappedImageCollection->findImageByName( name );
	return image ? image : fallback;
}

//-------------------------------------------------------------------------------------------------
static void setOrdersPicture( GameWindow *button, const char *army, const char *picture, Bool enable, Bool held )
{
	// older art lacks some states, and a button without a picture would vanish
	const Image *image = findOrdersImage( army, picture, "", nullptr );
	const Image *hiliteImage = findOrdersImage( army, picture, "H", image );
	const Image *pressedImage = findOrdersImage( army, picture, "P", hiliteImage );
	const Image *disabledImage = findOrdersImage( army, picture, "D", image );

	button->winEnable( enable );
	GadgetButtonSetDisabledImage( button, disabledImage );
	GadgetButtonSetDisabledSelectedImage( button, disabledImage );

	GadgetButtonSetEnabledImage( button, held ? pressedImage : image );
	GadgetButtonSetHiliteImage( button, held ? pressedImage : hiliteImage );
	GadgetButtonSetHiliteSelectedImage( button, pressedImage );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
GameWindow *ControlBar::createOrdersBox( Int slotCount, GameWindow **buttons )
{
	ICoord2D size;
	size.x = scaleX( ORDERS_BUTTON_WIDTH );
	size.y = scaleY( ORDERS_BUTTON_HEIGHT );
	GameWindow *box = createCameoRow( OrdersPanelSystem, slotCount, TRUE, size, buttons );
	if( box == nullptr )
	{
		return nullptr;
	}

	// the box draws its frame itself and keeps clicks on it off the world
	box->winClearStatus( WIN_STATUS_SEE_THRU );
	box->winSetInputFunc( GameWinBlockInput );
	box->winSetDrawFunc( OrdersPanelDraw );
	for( Int i = 0; i < slotCount; ++i )
	{
		if( buttons[ i ] )
		{
			// the overlays are plain boxes, and these pictures have a shape and states of their own
			buttons[ i ]->winClearStatus( WIN_STATUS_USE_OVERLAY_STATES );
			buttons[ i ]->winSetDrawFunc( TheWindowManager->getPushButtonImageDrawFunc() );
			buttons[ i ]->winSetTooltipFunc( OrdersPanelTooltip );
			buttons[ i ]->winHide( FALSE );
		}
	}
	return box;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::initOrdersPanel()
{
	m_ordersPanel = createOrdersBox( MAX_ORDERS_PANEL_BUTTONS, m_ordersButtons );
	m_ordersHandleBox = createOrdersBox( 1, &m_ordersHandle );
	m_stanceList = createOrdersBox( BattleStance_Count, m_stanceButtons );
	m_stanceListOpen = FALSE;
	m_stanceListShown = 0.0f;
	m_ordersShown = TheGlobalData->m_ordersPanelOpen ? 1.0f : 0.0f;
	m_ordersSlideTime = timeGetTime();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::destroyOrdersPanel()
{
	if( m_ordersPanel )
	{
		TheWindowManager->winDestroy( m_ordersPanel );
	}
	if( m_ordersHandleBox )
	{
		TheWindowManager->winDestroy( m_ordersHandleBox );
	}
	if( m_stanceList )
	{
		TheWindowManager->winDestroy( m_stanceList );
	}
	m_ordersPanel = nullptr;
	m_ordersHandleBox = nullptr;
	m_ordersHandle = nullptr;
	m_stanceList = nullptr;
	for( Int i = 0; i < MAX_ORDERS_PANEL_BUTTONS; ++i )
	{
		m_ordersButtons[ i ] = nullptr;
	}
	for( Int i = 0; i < BattleStance_Count; ++i )
	{
		m_stanceButtons[ i ] = nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
static Real slideTo( Bool out, Real shown, Real step )
{
	return out ? std::min( 1.0f, shown + step ) : std::max( 0.0f, shown - step );
}

//-------------------------------------------------------------------------------------------------
/** A press anywhere but on the stance list or its button. The press itself still does its usual job. */
//-------------------------------------------------------------------------------------------------
Bool ControlBar::isPressBesideStanceList() const
{
	const MouseIO *mouse = TheMouse->getMouseStatus();
	if( mouse->leftState == MBS_Up && mouse->rightState == MBS_Up )
	{
		return FALSE;
	}
	GameWindow *stanceButton = m_ordersButtons[ ORDERS_STANCE ];
	return !m_stanceList->winPointInWindow( mouse->pos.x, mouse->pos.y ) &&
		!( stanceButton && stanceButton->winPointInWindow( mouse->pos.x, mouse->pos.y ) );
}

//-------------------------------------------------------------------------------------------------
/** Every frame, since the control bar slides, hides and changes its scheme on its own schedule. */
//-------------------------------------------------------------------------------------------------
void ControlBar::updateOrdersPanel()
{
	if( m_ordersPanel == nullptr || m_ordersHandle == nullptr || m_stanceList == nullptr )
	{
		return;
	}

	const UnsignedInt now = timeGetTime();
	const Real step = (Real)( now - m_ordersSlideTime ) / ORDERS_SLIDE_TIME;
	m_ordersSlideTime = now;
	m_ordersShown = slideTo( TheGlobalData->m_ordersPanelOpen, m_ordersShown, step );

	// an observer gives no orders, and a game folder without the pictures has no panel
	const char *army = getSchemeArmy();
	AsciiString name;
	name.format( "OrdersPanel%sOpen", army );
	GameWindow *master = m_contextParent[ CP_MASTER ];
	const Bool show = master && !master->winIsHidden() && !m_isObserverCommandBar && TheMappedImageCollection->findImageByName( name ) != nullptr;
	if( m_ordersHandleBox->winIsHidden() == show )
	{
		m_ordersHandleBox->winHide( !show );
	}
	const Bool showPanel = show && m_ordersShown > 0.0f;
	if( m_ordersPanel->winIsHidden() == showPanel )
	{
		m_ordersPanel->winHide( !showPanel );
	}

	if( !show || !TheGlobalData->m_ordersPanelOpen )
	{
		m_stanceListOpen = FALSE;
		m_stanceListShown = 0.0f;
	}
	else if( m_stanceListOpen && isPressBesideStanceList() )
	{
		m_stanceListOpen = FALSE;
	}
	m_stanceListShown = slideTo( m_stanceListOpen, m_stanceListShown, step );
	const Bool showList = m_stanceListShown > 0.0f;
	if( m_stanceList->winIsHidden() == showList )
	{
		m_stanceList->winHide( !showList );
	}
	if( !show )
	{
		return;
	}

	layoutOrdersPanel();
	refreshOrdersPanel( army );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::layoutOrdersPanel()
{
	const Int buttonWidth = scaleX( ORDERS_BUTTON_WIDTH );
	const Int buttonHeight = scaleY( ORDERS_BUTTON_HEIGHT );
	ICoord2D inset, handleInset;
	IRegion2D edge;
	const Bool framed = getCameoFrameInset( &inset, 100 ) && getBarRightEdge( &edge );
	const Int handleWidth = scaleX( framed ? ORDERS_HANDLE_WIDTH : ORDERS_SHORT_HANDLE_WIDTH );
	const Int handleHeight = framed ? scaleY( ORDERS_HANDLE_HEIGHT ) : buttonHeight;
	if( framed )
	{
		handleInset.x = 0;
		handleInset.y = 0;
	}
	else
	{
		inset.x = scaleX( ORDERS_PLAIN_INSET );
		inset.y = scaleY( ORDERS_PLAIN_INSET );
		handleInset = inset;
	}

	const Int columns = framed ? 1 : MAX_ORDERS_PANEL_BUTTONS;
	const Int rows = MAX_ORDERS_PANEL_BUTTONS / columns;
	const Int strideX = buttonWidth + scaleX( ORDERS_BUTTON_GAP );
	const Int strideY = buttonHeight + scaleY( ORDERS_BUTTON_GAP );
	const Int width = columns * strideX - scaleX( ORDERS_BUTTON_GAP ) + 2 * inset.x;
	const Int height = framed ? edge.hi.y - edge.lo.y : rows * strideY - scaleY( ORDERS_BUTTON_GAP ) + 2 * inset.y;
	const Int firstButton = framed ? scaleY( ORDERS_FIRST_BUTTON ) : inset.y;
	const Int shownWidth = REAL_TO_INT( width * m_ordersShown );
	const Int handleBoxWidth = handleWidth + 2 * handleInset.x;
	const Int handleBoxHeight = handleHeight + 2 * handleInset.y;

	ICoord2D panelPos, handlePos;
	if( framed )
	{
		panelPos = edge.lo;
		handlePos.x = std::max( edge.hi.x, edge.lo.x + shownWidth );
		handlePos.y = edge.lo.y + ( height - handleBoxHeight ) / 2;
	}
	else
	{
		Int right = 0;
		for( Int i = 0; i < MAX_COMMANDS_PER_SET; ++i )
		{
			if( m_commandWindows[ i ] )
			{
				ICoord2D pos, size;
				m_commandWindows[ i ]->winGetScreenPosition( &pos.x, &pos.y );
				m_commandWindows[ i ]->winGetSize( &size.x, &size.y );
				right = std::max( right, pos.x + size.x );
			}
		}

		Int bottom = getCameoRowLayout().restBottom;
		if( m_smartSelectionPowerWindow )
		{
			// the power bar lies in the rail along the bar's top, above the clock and the money
			ICoord2D powerPos;
			m_smartSelectionPowerWindow->winGetScreenPosition( &powerPos.x, &powerPos.y );
			bottom = std::min( bottom, powerPos.y - scaleY( ORDERS_RAIL_HEIGHT ) );
		}
		if( m_smartSelectionParent && !m_smartSelectionParent->winIsHidden() )
		{
			// a long row of selected types reaches this far, so the drawer goes above it
			ICoord2D rowPos, rowSize;
			m_smartSelectionParent->winGetScreenPosition( &rowPos.x, &rowPos.y );
			m_smartSelectionParent->winGetSize( &rowSize.x, &rowSize.y );
			if( rowPos.x + rowSize.x > right - handleBoxWidth - width )
			{
				bottom = rowPos.y - CAMEO_ROW_GAP;
			}
		}
		handlePos.x = right - handleBoxWidth;
		handlePos.y = bottom - handleBoxHeight;
		panelPos.x = handlePos.x - shownWidth;
		panelPos.y = bottom - height;
	}

	m_ordersHandleBox->winSetPosition( handlePos.x, handlePos.y );
	m_ordersHandleBox->winSetSize( handleBoxWidth, handleBoxHeight );
	m_ordersHandle->winSetPosition( handleInset.x, handleInset.y );
	m_ordersHandle->winSetSize( handleWidth, handleHeight );

	m_ordersPanel->winSetPosition( panelPos.x, panelPos.y );
	m_ordersPanel->winSetSize( shownWidth, height );
	for( Int i = 0; i < MAX_ORDERS_PANEL_BUTTONS; ++i )
	{
		GameWindow *button = m_ordersButtons[ i ];
		if( button == nullptr )
		{
			continue;
		}
		const Bool hide = m_ordersShown < 1.0f;
		if( button->winIsHidden() != hide )
		{
			button->winHide( hide );
		}
		button->winSetPosition( inset.x + i % columns * strideX, firstButton + i / columns * strideY );
	}

	// the list grows up from the drawer's top, in line with the stance button, and spreads its buttons as it goes
	const Int listTravel = REAL_TO_INT( ( BattleStance_Count - 1 ) * strideY * m_stanceListShown );
	const Int listHeight = buttonHeight + listTravel + 2 * inset.y;
	m_stanceList->winSetPosition( panelPos.x, panelPos.y - listHeight );
	m_stanceList->winSetSize( buttonWidth + 2 * inset.x, listHeight );
	for( Int i = 0; i < BattleStance_Count; ++i )
	{
		if( m_stanceButtons[ i ] )
		{
			m_stanceButtons[ i ]->winSetPosition( inset.x, inset.y + listTravel * i / ( BattleStance_Count - 1 ) );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** The stance of the first selected unit that takes one, or BattleStance_Unset without such a unit. */
//-------------------------------------------------------------------------------------------------
BattleStance ControlBar::getSelectedStance( Bool *mixed, ObjectID *leaderID )
{
	*mixed = FALSE;
	ObjectID leader = INVALID_ID;
	BattleStance stance = BattleStance_Unset;

	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
	{
		const Object *obj = ( *it )->getObject();
		const AIUpdateInterface *ai = obj ? obj->getAI() : nullptr;
		if( ai == nullptr || !obj->isLocallyControlled() || !isSmartSelectionFocused( obj ) || !ai->canTakeBattleStance() )
		{
			continue;
		}
		if( leader == INVALID_ID )
		{
			leader = obj->getID();
			stance = ai->getBattleStance();
		}
		else if( ai->getBattleStance() != stance )
		{
			*mixed = TRUE;
		}
	}

	*leaderID = leader;

	// the logic answers a click some frames later, and a second click must step on from the first
	if( leader == INVALID_ID || leader != m_ordersStanceLeader || timeGetTime() - m_ordersStanceTime > ORDERS_STANCE_WAIT ||
			( stance == m_ordersStanceSent && !*mixed ) )
	{
		m_ordersStanceLeader = INVALID_ID;
	}
	else
	{
		*mixed = FALSE;
		stance = m_ordersStanceSent;
	}
	return stance;
}

//-------------------------------------------------------------------------------------------------
static Bool canSelectionReverse()
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
	{
		const Object *obj = ( *it )->getObject();
		const AIUpdateInterface *ai = obj ? obj->getAI() : nullptr;
		const Locomotor *locomotor = ai ? ai->getCurLocomotor() : nullptr;
		if( locomotor && locomotor->canMoveBackwards() && obj->isLocallyControlled() )
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::refreshOrdersPanel( const char *army )
{
	const Bool open = TheGlobalData->m_ordersPanelOpen;
	IRegion2D edge;
	if( getBarRightEdge( &edge ) )
	{
		setOrdersPicture( m_ordersHandle, army, open ? "Close" : "Open", TRUE, FALSE );
	}
	else
	{
		setOrdersPicture( m_ordersHandle, army, open ? "CloseShort" : "OpenShort", TRUE, FALSE );
	}
	if( m_ordersShown <= 0.0f )
	{
		return;
	}

	Bool mixed;
	ObjectID leader;
	const BattleStance selectedStance = getSelectedStance( &mixed, &leader );
	const Bool hasStance = selectedStance != BattleStance_Unset;
	const BattleStance stance = hasStance ? selectedStance : (BattleStance)TheGlobalData->m_defaultBattleStance;

	GameWindow *stanceButton = m_ordersButtons[ ORDERS_STANCE ];
	GameWindow *reverseButton = m_ordersButtons[ ORDERS_REVERSE_MOVE ];
	if( stanceButton == nullptr || reverseButton == nullptr )
	{
		return;
	}

	if( !hasStance )
	{
		m_stanceListOpen = FALSE;
	}
	setOrdersPicture( stanceButton, army, OptionPreferences::getBattleStanceName( stance ), hasStance, m_stanceListOpen );
	const UnicodeString mark = mixed ? UnicodeString( L"+" ) : UnicodeString::TheEmptyString;
	if( mark != stanceButton->winGetText() )
	{
		GadgetButtonSetText( stanceButton, mark );
	}

	setOrdersPicture( reverseButton, army, "ReverseMove", canSelectionReverse(), TheInGameUI->isInReverseMoveToMode() );

	m_ordersStanceShown = stance;

	if( m_stanceListShown <= 0.0f )
	{
		return;
	}
	for( Int i = 0; i < BattleStance_Count; ++i )
	{
		if( m_stanceButtons[ i ] )
		{
			setOrdersPicture( m_stanceButtons[ i ], army, OptionPreferences::getBattleStanceName( (BattleStance)i ), TRUE, !mixed && i == stance );
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::showOrdersTooltip( GameWindow *button, Int delay ) const
{
	AsciiString label( "TOOLTIP:OrdersPanel" );
	GameMessage::Type meta = GameMessage::MSG_INVALID;
	if( button == m_ordersButtons[ ORDERS_STANCE ] )
	{
		label.format( "TOOLTIP:BattleStance%d", (Int)m_ordersStanceShown );
		meta = GameMessage::MSG_META_NEXT_BATTLE_STANCE;
	}
	else if( button == m_ordersButtons[ ORDERS_REVERSE_MOVE ] )
	{
		label = "TOOLTIP:ReverseMove";
		meta = GameMessage::MSG_META_TOGGLE_REVERSEMOVE;
	}
	for( Int i = 0; i < BattleStance_Count; ++i )
	{
		if( button == m_stanceButtons[ i ] )
		{
			label.format( "TOOLTIP:BattleStance%d", i );
		}
	}

	Int keyFirst, keyCount;
	TheMouse->setCursorTooltip( HotkeysMenuAddKey( TheGameText->fetch( label ), meta, &keyFirst, &keyCount ), delay );
	TheMouse->setTooltipHighlight( keyFirst, keyCount );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::orderSelectedStance( BattleStance stance )
{
	Bool mixed;
	ObjectID leader;
	if( getSelectedStance( &mixed, &leader ) == BattleStance_Unset )
	{
		return;
	}
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_SET_BATTLE_STANCE );
	msg->appendIntegerArgument( stance );

	m_ordersStanceSent = stance;
	m_ordersStanceTime = timeGetTime();
	m_ordersStanceLeader = leader;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::stepSelectedStance()
{
	Bool mixed;
	ObjectID leader;
	const BattleStance stance = getSelectedStance( &mixed, &leader );
	if( stance == BattleStance_Unset )
	{
		return;
	}
	const BattleStance next = (BattleStance)( ( stance + 1 ) % BattleStance_Count );
	orderSelectedStance( next );

	AsciiString label;
	label.format( "GUI:DefaultStance%d", (Int)next );
	TheInGameUI->message( UnicodeString( L"%ls" ), TheGameText->fetch( label ).str() );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::processOrdersPanelClick( GameWindow *button, Bool rightClick )
{
	if( button == m_ordersHandle )
	{
		const Bool open = !TheGlobalData->m_ordersPanelOpen;
		GlobalData::setInAllOverrides( &GlobalData::m_ordersPanelOpen, open );

		OptionPreferences pref;
		pref[ "OrdersPanelOpen" ] = open ? "yes" : "no";
		pref.write();
	}
	else if( button == m_ordersButtons[ ORDERS_REVERSE_MOVE ] )
	{
		if( !rightClick )
		{
			TheInGameUI->setGUICommand( nullptr );
			TheInGameUI->toggleReverseMoveToMode();
		}
	}
	else if( button == m_ordersButtons[ ORDERS_STANCE ] )
	{
		m_stanceListOpen = !m_stanceListOpen;
	}
	else
	{
		for( Int i = 0; i < BattleStance_Count; ++i )
		{
			if( button == m_stanceButtons[ i ] )
			{
				orderSelectedStance( (BattleStance)i );
				m_stanceListOpen = FALSE;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::drawOrdersPanel( GameWindow *box )
{
	IRegion2D rect;
	ICoord2D size, inset;
	box->winGetScreenPosition( &rect.lo.x, &rect.lo.y );
	box->winGetSize( &size.x, &size.y );
	if( getCameoFrameInset( &inset, 100 ) )
	{
		// the handle's picture has its own rim
		if( box != m_ordersHandleBox && size.x > 2 * inset.x )
		{
			rect.hi.x = rect.lo.x + size.x;
			rect.hi.y = rect.lo.y + size.y;
			drawCameoFrame( rect, 100 );
		}
		return;
	}
	TheDisplay->drawFillRect( rect.lo.x, rect.lo.y, size.x, size.y, ORDERS_PLAIN_COLOR );
	TheDisplay->drawOpenRect( rect.lo.x, rect.lo.y, size.x, size.y, 1.0f, ORDERS_PLAIN_BORDER );
}

#endif // RTS_ZEROHOUR
