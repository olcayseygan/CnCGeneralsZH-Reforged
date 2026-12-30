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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

//----------------------------------------------------------------------------
//                                                                          
//                       Westwood Studios Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2001 - All Rights Reserved                  
//                                                                          
//----------------------------------------------------------------------------
//
// Project:   Generals
//
// Module:    VideoDevice
//
// File name: BinkDevice.cpp
//
// Created:   10/22/01	TR
//
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Includes                                                      
//----------------------------------------------------------------------------

#include "Lib/BaseType.h"
#include "VideoDevice/Bink/BinkVideoPlayer.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/AudioAffect.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/GameMemory.h"
#include "Common/GlobalData.h"
#include "Common/Registry.h"
#include "installfallback.h"
#if defined(_WIN32)
#include <windows.h>
#endif

//----------------------------------------------------------------------------
//         Externals                                                     
//----------------------------------------------------------------------------


 
//----------------------------------------------------------------------------
//         Defines                                                         
//----------------------------------------------------------------------------
#define VIDEO_LANG_PATH_FORMAT "Data/%s/Movies/%s.%s"
#define VIDEO_PATH	"Data\\Movies"
#define VIDEO_EXT		"bik"
#define FORK_VIDEO_EXT	"ivf"		///< the fork's own films, VP9: nothing free writes a .bik



//----------------------------------------------------------------------------
//         Private Types                                                     
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Data                                                     
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Data                                                      
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Prototypes                                               
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Functions
//----------------------------------------------------------------------------

/* One machine sent about thirty 0xC0000374 crashes with no stack during the EA logo, the sizzle
	 or the shell map's load right after; one had a memory pool node overwritten with FF000000FF000000,
	 opaque black pixels, and report 3866 a video surface locked at pitch 16 with its object written
	 over the same way.  The process heap is walked before each frame's lock and after its unlock, and
	 the first walk that finds it broken says which frame of which movie, at what pitch.  Capped so
	 the in-match cameo videos stop paying once the startup movies are past; once broken, no more. */
#if defined(_WIN32)
static Int s_movieHeapChecks = 0;
static Bool s_movieHeapBroken = FALSE;
static const Int MOVIE_HEAP_CHECK_CAP = 4000;
#endif

static void movieHeapCheck( const char *when, Int frame, const AsciiString &name, Int width, Int height,
	UnsignedInt pitch, UnsignedInt destWidth, UnsignedInt destHeight )
{
#if defined(_WIN32)
	if ( s_movieHeapBroken || s_movieHeapChecks >= MOVIE_HEAP_CHECK_CAP )
		return;
	++s_movieHeapChecks;
	if ( !HeapValidate( GetProcessHeap(), 0, NULL ) )
	{
		s_movieHeapBroken = TRUE;
		DEBUG_LOG(( "HEAPCHECK corrupt %s movie frame %d (%s, %dx%d, locked pitch %u, dest %ux%u)\n",
			when, frame, name.str(), width, height, pitch, destWidth, destHeight ));
	}
#endif
}



//----------------------------------------------------------------------------
//         Public Functions                                                
//----------------------------------------------------------------------------


//============================================================================
// BinkVideoPlayer::BinkVideoPlayer
//============================================================================

BinkVideoPlayer::BinkVideoPlayer()
{

}

//============================================================================
// BinkVideoPlayer::~BinkVideoPlayer
//============================================================================

BinkVideoPlayer::~BinkVideoPlayer()
{
	deinit();
}

//============================================================================
// BinkVideoPlayer::init
//============================================================================

void	BinkVideoPlayer::init( void )
{
	// Need to load the stuff from the ini file.
	VideoPlayer::init();

	initializeBinkWithMiles();
}

//============================================================================
// BinkVideoPlayer::deinit
//============================================================================

void BinkVideoPlayer::deinit( void )
{
	TheAudio->releaseHandleForBink();
	VideoPlayer::deinit();
}

//============================================================================
// BinkVideoPlayer::reset
//============================================================================

void	BinkVideoPlayer::reset( void )
{
	VideoPlayer::reset();
}

//============================================================================
// BinkVideoPlayer::update
//============================================================================

void	BinkVideoPlayer::update( void )
{
	VideoPlayer::update();

}

//============================================================================
// BinkVideoPlayer::loseFocus
//============================================================================

void	BinkVideoPlayer::loseFocus( void )
{
	VideoPlayer::loseFocus();
}

//============================================================================
// BinkVideoPlayer::regainFocus
//============================================================================

void	BinkVideoPlayer::regainFocus( void )
{
	VideoPlayer::regainFocus();
}

//============================================================================
// BinkVideoPlayer::createStream
//============================================================================

VideoStreamInterface* BinkVideoPlayer::createStream( HBINK handle )
{

	if ( handle == NULL )
	{
		return NULL;
	}

	BinkVideoStream *stream = NEW BinkVideoStream;

	if ( stream )
	{

		stream->m_handle = handle;
		stream->m_next = m_firstStream;
		stream->m_player = this;
		m_firstStream = stream;

		// Bink drops a volume set before its first BinkWait, so without this every movie played at
		// full level whatever the speech slider said.
		BinkWait( stream->m_handle );
		BinkSetVolume( stream->m_handle, 0, movieAudioVolume( TheAudio->getVolume(AudioAffect_Speech) ) );
	}

	return stream;
}

//============================================================================
// BinkVideoPlayer::movieAudioVolume
//============================================================================

Int BinkVideoPlayer::movieAudioVolume( Real volume )
{
	// never let volume go to 0, as Bink will interpret that as "play at full volume".
	Int mod = (Int) ((volume * 0.8f) * 100) + 1;
	return (32768*mod)/100;
}

//============================================================================
// BinkVideoPlayer::setVolume
//============================================================================

void BinkVideoPlayer::setVolume( Real volume )
{
	// Movie audio goes out through Bink, not through the Miles mixer, so a slider change made while
	// a movie is open has to be handed to each stream.
	Int binkVolume = movieAudioVolume( volume );
	for ( VideoStreamInterface* stream = firstStream(); stream != NULL; stream = stream->next() )
	{
		BinkSetVolume( static_cast<BinkVideoStream*>( stream )->m_handle, 0, binkVolume );
	}
}

/// BinkOpen of a movie the exe's folder may not have: a build outside the player's Zero Hour reads its
/// Data\Movies there (installfallback.h); anywhere else the path is opened as it is
static HBINK openBinkFile( const char *path )
{
	return BinkOpen( InstallFallback_Resolve( path ).c_str(), BINKPRELOADALL );
}

/// the movie out of a -mod folder; most mods put theirs under Data\English\Movies, whatever the player's language
static HBINK openInMod( const AsciiString &folder, const AsciiString &movie )
{
	static const char MOD_LANGUAGE[] = "English";
	if (!folder.endsWith( "\\" ) && !folder.endsWith( "/" ))
		return NULL;
	AsciiString spoken, dubbed, plain;
	spoken.format( "%s" VIDEO_LANG_PATH_FORMAT, folder.str(), GetRegistryLanguage().str(), movie.str(), VIDEO_EXT );
	dubbed.format( "%s" VIDEO_LANG_PATH_FORMAT, folder.str(), MOD_LANGUAGE, movie.str(), VIDEO_EXT );
	plain.format( "%s%s\\%s.%s", folder.str(), VIDEO_PATH, movie.str(), VIDEO_EXT );
	for (const AsciiString *path : { &spoken, &dubbed, &plain })
	{
		if (HBINK handle = openBinkFile( path->str() ))
		{
			DEBUG_LOG(("opened a mod's bink file %s\n", path->str()));
			return handle;
		}
	}
	return NULL;
}

/// the mod's copy of the movie: with -modfactions only that of the mod "M<n>~title" names, else the last -mod's that has it
static HBINK openModMovie( const AsciiString &title, const AsciiString &movie )
{
	const std::vector<AsciiString> &mods = TheGlobalData->m_mods;
	Int mod;
	AsciiString bare;
	if (TheGlobalData->m_modFactions)
		return FileSystem::splitModName( title, &mod, &bare ) ? openInMod( mods[ mod ], movie ) : NULL;
	HBINK handle = NULL;
	for (size_t i = mods.size(); i-- > 0 && handle == NULL; )
		handle = openInMod( mods[ i ], movie );
	return handle;
}

//============================================================================
// BinkVideoPlayer::open
//============================================================================

VideoStreamInterface*	BinkVideoPlayer::open( AsciiString movieTitle )
{
	VideoStreamInterface*	stream = NULL;

	//
	// VideoOn is what -headless and -novideo turn off, and nothing had ever read it: a run with no
	// picture still opened the file, decoded every frame of it and played its audio.  Every caller
	// already copes with a NULL stream - that is what a missing movie file gives them - so this is
	// the one place the switch has to be honoured.
	//
	if (TheGlobalData && !TheGlobalData->m_videoOn)
		return NULL;

	const Video* pVideo = getVideo(movieTitle);
	if (pVideo) {
		DEBUG_LOG(("BinkVideoPlayer::createStream() - About to open bink file\n"));
		
		HBINK handle = openModMovie( movieTitle, pVideo->m_filename );
		char localizedFilePath[ _MAX_PATH ];
		sprintf( localizedFilePath, VIDEO_LANG_PATH_FORMAT, GetRegistryLanguage().str(), pVideo->m_filename.str(), VIDEO_EXT );
		if (!handle)
		{
			handle = openBinkFile( localizedFilePath );
			DEBUG_ASSERTLOG(!handle, ("opened localized bink file %s\n", localizedFilePath));
		}
		if (!handle)
		{
			char filePath[ _MAX_PATH ];
			snprintf( filePath, ARRAY_SIZE(filePath), "%s\\%s.%s", VIDEO_PATH, pVideo->m_filename.str(), VIDEO_EXT );
			handle = openBinkFile( filePath );
			DEBUG_ASSERTLOG(!handle, ("opened bink file %s\n", localizedFilePath));
		}

		// the original Generals campaign movies stay loose in the base game's own folder (Steam's
		// ZH_Generals\Data\Movies), which none of the paths above reach
		const AsciiString &baseDir = TheArchiveFileSystem->m_baseGameDirectory;
		if (!handle && baseDir.isNotEmpty())
		{
			char filePath[ _MAX_PATH ];
			snprintf( filePath, ARRAY_SIZE(filePath), "%s" VIDEO_LANG_PATH_FORMAT, baseDir.str(), GetRegistryLanguage().str(), pVideo->m_filename.str(), VIDEO_EXT );
			handle = openBinkFile( filePath );
			if (!handle)
			{
				snprintf( filePath, ARRAY_SIZE(filePath), "%s%s\\%s.%s", baseDir.str(), VIDEO_PATH, pVideo->m_filename.str(), VIDEO_EXT );
				handle = openBinkFile( filePath );
			}
			DEBUG_ASSERTLOG(!handle, ("opened bink file %s\n", filePath));
		}
		if (!handle)
		{
			AsciiString filePath;
			filePath.format( "%s\\%s.%s", VIDEO_PATH, pVideo->m_filename.str(), FORK_VIDEO_EXT );
			handle = BinkOpen(filePath.str() , BINKPRELOADALL );
		}

		DEBUG_LOG(("BinkVideoPlayer::createStream() - About to create stream\n"));
		stream = createStream( handle );
		if ( stream )
			static_cast<BinkVideoStream*>( stream )->m_name = movieTitle;
	}

	return stream;	
}

//============================================================================
// BinkVideoPlayer::load
//============================================================================

VideoStreamInterface*	BinkVideoPlayer::load( AsciiString movieTitle )
{
	return open(movieTitle); // load() used to have the same body as open(), so I'm combining them.  Munkee.
}

//============================================================================
//============================================================================
void BinkVideoPlayer::notifyVideoPlayerOfNewProvider( Bool nowHasValid )
{
	if (!nowHasValid) {
		TheAudio->releaseHandleForBink();
		BinkSetSoundTrack(0, 0);
	} else {
		initializeBinkWithMiles();
	}
}

//============================================================================
//============================================================================
void BinkVideoPlayer::initializeBinkWithMiles()
{
	Int retVal = 0;
	void *driver = TheAudio->getHandleForBink();	
	
	if ( driver )
	{
		retVal = BinkSoundUseDirectSound(driver);
	}
	if( !driver || retVal == 0)
	{
		BinkSetSoundTrack ( 0,0 );
	}
}

//============================================================================
// BinkVideoStream::BinkVideoStream
//============================================================================

BinkVideoStream::BinkVideoStream()
: m_handle(NULL),
	m_surfaceLogged(FALSE)
{

}

//============================================================================
// BinkVideoStream::~BinkVideoStream
//============================================================================

BinkVideoStream::~BinkVideoStream()
{
	if ( m_handle != NULL )
	{
		BinkClose( m_handle );
		m_handle = NULL;
	}
}

//============================================================================
// BinkVideoStream::update
//============================================================================

void BinkVideoStream::update( void )
{
	BinkWait( m_handle );
}

//============================================================================
// BinkVideoStream::isFrameReady
//============================================================================

Bool BinkVideoStream::isFrameReady( void )
{
	return !BinkWait( m_handle );
}

//============================================================================
// BinkVideoStream::frameDecompress
//============================================================================

void BinkVideoStream::frameDecompress( void )
{
		BinkDoFrame( m_handle );
}

//============================================================================
// BinkVideoStream::frameRender
//============================================================================

void BinkVideoStream::frameRender( VideoBuffer *buffer )
{
	if ( buffer )
	{
		const Int frame = (Int)m_handle->FrameNum;
		const Int movieWidth = (Int)m_handle->Width;
		const Int movieHeight = (Int)m_handle->Height;
		movieHeapCheck( "before", frame, m_name, movieWidth, movieHeight, buffer->pitch(), buffer->width(), buffer->height() );

		void *mem = buffer->lock();

		if ( !m_surfaceLogged )
		{
			m_surfaceLogged = TRUE;
			DEBUG_LOG(( "BinkVideoStream::frameRender - %s %dx%d locked pitch %u, dest %ux%u at %u,%u, texture %ux%u, format %d%s\n",
				m_name.str(), movieWidth, movieHeight, buffer->pitch(), buffer->width(), buffer->height(),
				buffer->xPos(), buffer->yPos(), buffer->textureWidth(), buffer->textureHeight(), (Int)buffer->format(),
				mem == NULL ? ", lock refused" : "" ));
		}

		u32 flags;

		switch ( buffer->format())
		{
			case VideoBuffer::TYPE_X8R8G8B8:
				flags = BINKSURFACE32;
				break;

			case VideoBuffer::TYPE_R8G8B8:
				flags = BINKSURFACE24;
				break;

			case VideoBuffer::TYPE_R5G6B5:
				flags = BINKSURFACE565;
				break;

			case VideoBuffer::TYPE_X1R5G5B5:
				flags = BINKSURFACE555;
				break;

			default:
				if ( mem != NULL )
					buffer->unlock();
				return;
		}

		if ( mem != NULL )
		{

			BinkCopyToBuffer ( m_handle, mem, buffer->pitch(), buffer->height(),
													buffer->xPos(), buffer->yPos(), flags );
			buffer->unlock();
			movieHeapCheck( "after", frame, m_name, movieWidth, movieHeight, buffer->pitch(), buffer->width(), buffer->height() );
		}
	}

}

//============================================================================
// BinkVideoStream::frameNext
//============================================================================

void BinkVideoStream::frameNext( void )
{
	BinkNextFrame( m_handle );
}

//============================================================================
// BinkVideoStream::frameIndex
//============================================================================

Int BinkVideoStream::frameIndex( void )
{
	return m_handle->FrameNum - 1;
}

//============================================================================
// BinkVideoStream::totalFrames
//============================================================================

Int	BinkVideoStream::frameCount( void )
{
	return m_handle->Frames;
}

//============================================================================
// BinkVideoStream::frameGoto
//============================================================================

void BinkVideoStream::frameGoto( Int index )
{
	BinkGoto(m_handle, index, NULL );
}

//============================================================================
// VideoStream::height
//============================================================================

Int		BinkVideoStream::height( void )
{
	return m_handle->Height;
}

//============================================================================
// VideoStream::width
//============================================================================

Int		BinkVideoStream::width( void )
{
	return m_handle->Width;
}



