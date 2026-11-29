// The mode announcers (ModeAnnouncer.cpp): the Apocalypse and Direct Strike voices.  The directors name
// a moment; the client plays its AudioEvent (AnnouncerReforged.ini, takes as random alternatives) for the
// local player, one line at a time.  Client only: the directors call in, nothing comes back, and every
// call made inside a tick waits for its end (LogicThread::callAfterTick).
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#pragma once

#ifndef MODEANNOUNCER_H
#define MODEANNOUNCER_H

#include "Lib/BaseType.h"

/// every seat hears the line; observers too.  A line said again within cooldownSeconds (wall) is dropped
extern void ModeAnnouncer_say( const char *line, Int cooldownSeconds = 15 );

/** That player hears ours, with his allies when allies is set; every other seat hears theirs.  Either may
	* be NULL.  Observers hear neither. */
extern void ModeAnnouncer_sayTo( Int playerIndex, Bool allies, const char *ours, const char *theirs, Int cooldownSeconds = 15 );

/** After a tick: a seat that held objects at the last look and holds none now has fallen.  It hears
	* fallen, the other seats allyFallen. */
extern void ModeAnnouncer_watchSeats( const char *fallen, const char *allyFallen );

/// GameClient::update: the next queued line once the last has finished
extern void ModeAnnouncer_update( void );

/// GameClient::reset: nothing queued, nothing remembered
extern void ModeAnnouncer_reset( void );

#endif
