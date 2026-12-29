// See SkinCover.h.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/SkinCover.h"

#include "Common/GameEngine.h"
#include "GameClient/CaptureLook.h"
#include "GameClient/Drawable.h"
#include "GameClient/TankSkin.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "WW3D2/skinshader.h"

namespace
{

const Real NO_END = FLT_MAX;
const Real EASE_IN_SECONDS = 0.3f;
const Real EASE_OUT_SECONDS = 0.5f;

UnsignedInt s_updatedFrame = 0;		// the client's own, written at the sync point only

Real secondsSince( Real start, Real frame ) { return ( frame - start ) / (Real)LOGICFRAMES_PER_SECOND; }

Bool builds( Int look ) { return SkinCover_Builds( (SkinCoverLook)look ); }

}  // namespace

//-------------------------------------------------------------------------------------------------
SkinCover::SkinCover( void ) : m_standing(), m_played(), m_takenFrame( 0 )
{
}

//-------------------------------------------------------------------------------------------------
void SkinCover::play( Int look, Real seconds, Real delay, Color color, UnsignedInt frame )
{
	m_played.look = look;
	m_played.color = color;
	m_played.seconds = seconds;
	m_played.from = (Real)frame + delay * LOGICFRAMES_PER_SECOND;
}

//-------------------------------------------------------------------------------------------------
void SkinCover::take( const TankSkinCover *wanted, Real work, UnsignedInt frame )
{
	if( frame == m_takenFrame )
		return;
	m_takenFrame = frame;
	m_standing.workBefore = m_standing.work;
	if( wanted )
		stand( *wanted, work, frame );
	else if( isStanding() && m_standing.until == NO_END )
		m_standing.until = (Real)frame;
	else if( secondsSince( m_standing.until, (Real)frame ) > EASE_OUT_SECONDS )
		m_standing.look = SKIN_COVER_NONE;
}

//-------------------------------------------------------------------------------------------------
void SkinCover::stand( const TankSkinCover &wanted, Real work, UnsignedInt frame )
{
	if( m_standing.look != wanted.look || m_standing.seconds != wanted.seconds )
	{
		m_standing.look = wanted.look;
		m_standing.seconds = wanted.seconds;
		m_standing.from = (Real)frame;
		m_standing.workBefore = work;
	}
	m_standing.rest = wanted.rest;
	m_standing.color = wanted.color;
	m_standing.until = NO_END;
	m_standing.work = work;
}

//-------------------------------------------------------------------------------------------------
Bool SkinCover::at( Real frame, SkinCoverForDraw &shown ) const
{
	return playedAt( frame, shown ) || standingAt( frame, shown );
}

//-------------------------------------------------------------------------------------------------
Bool SkinCover::playedAt( Real frame, SkinCoverForDraw &shown ) const
{
	const Real elapsed = secondsSince( m_played.from, frame );
	if( m_played.look == SKIN_COVER_NONE || elapsed >= m_played.seconds )
		return FALSE;
	shown.look = m_played.look;
	shown.gone = max( 0.0f, elapsed / m_played.seconds );
	shown.strength = 1.0f;
	shown.color = m_played.color;
	shown.isPlayed = TRUE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool SkinCover::standingAt( Real frame, SkinCoverForDraw &shown ) const
{
	if( !isStanding() )
		return FALSE;
	const Real elapsed = max( 0.0f, secondsSince( m_standing.from, frame ) );
	const Real left = secondsSince( m_standing.until, frame );
	if( m_standing.seconds > 0.0f )
	{
		const Real inTurn = m_standing.rest > 0.0f ? (Real)fmod( elapsed, m_standing.seconds + m_standing.rest ) : elapsed;
		if( m_standing.rest > 0.0f && inTurn >= m_standing.seconds )
			return FALSE;
		shown.gone = min( 1.0f, inTurn / m_standing.seconds );
	}
	else
	{
		const Real tickShare = clamp( 0.0f, frame - ( (Real)m_takenFrame - 1.0f ), 1.0f );
		shown.gone = m_standing.workBefore + ( m_standing.work - m_standing.workBefore ) * tickShare;
	}
	if( builds( m_standing.look ) )
		shown.strength = left > 0.0f ? 0.0f : 1.0f;
	else
		shown.strength = min( min( 1.0f, elapsed / EASE_IN_SECONDS ), 1.0f - max( 0.0f, left ) / EASE_OUT_SECONDS );
	shown.look = m_standing.look;
	shown.color = m_standing.color;
	shown.isPlayed = FALSE;
	return shown.strength > 0.0f;
}

//-------------------------------------------------------------------------------------------------
void SkinCover_update( void )
{
	s_updatedFrame = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
Bool SkinCover_getForDraw( const Drawable *draw, SkinCoverForDraw &shown )
{
	const Real frame = (Real)s_updatedFrame - 1.0f + clamp( 0.0f, GameEngine_logicTickFraction(), 1.0f );
	if( !CaptureLook_replacesFlash() || !draw->getSkinCover().at( frame, shown ) )
		return FALSE;
	if( shown.color == 0 )
		shown.color = draw->getObjectForDraw().playerColor;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool SkinCover_builds( const Drawable *draw, SkinCoverForDraw &shown )
{
	return SkinCover_getForDraw( draw, shown ) && builds( shown.look );
}

//-------------------------------------------------------------------------------------------------
Bool SkinCover_hidesBody( const Drawable *draw )
{
	SkinCoverForDraw shown;
	return SkinCover_getForDraw( draw, shown ) && SkinCover_Cuts( (SkinCoverLook)shown.look ) && shown.gone < SKIN_COVER_HALF_THERE;
}

//-------------------------------------------------------------------------------------------------
Real SkinCover_unbuiltHeight( const Drawable *draw )
{
	SkinCoverForDraw shown;
	if( !SkinCover_builds( draw, shown ) || SkinCover_Shrinks( (SkinCoverLook)shown.look ) || draw->getObject() == NULL )
		return 0.0f;
	return ( 1.0f - shown.gone ) * draw->getObject()->getGeometryInfo().getMaxHeightAbovePosition();
}
