// SPDX-License-Identifier: GPL-3.0-or-later
// Additional terms under GNU GPL section 7 apply: see LICENSE.md.

#include "SdlDevice/Common/SdlWindowPolicy.h"

#include <SDL3/SDL_hints.h>

void SdlWindowPolicy_configure()
{
#if defined(__APPLE__)
	// Keep the menu bar and Dock off the edge-scroll areas by default. SDL reads
	// the Spaces hint when video starts. An explicit environment setting can opt in.
	if (!SDL_GetHint( SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES ))
		SDL_SetHintWithPriority( SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES, "0", SDL_HINT_DEFAULT );
	if (SDL_GetHintBoolean( SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES, false )
		&& !SDL_GetHint( SDL_HINT_VIDEO_MAC_FULLSCREEN_MENU_VISIBILITY ))
		SDL_SetHintWithPriority( SDL_HINT_VIDEO_MAC_FULLSCREEN_MENU_VISIBILITY, "0", SDL_HINT_DEFAULT );
#endif
}

void SdlWindowPolicy_updateScreenSaver( SDL_WindowFlags flags )
{
#if defined(__APPLE__)
	const bool visible = (flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED)) == 0;
	const bool focused = (flags & SDL_WINDOW_INPUT_FOCUS) != 0;
	const bool allowSleep = !visible || !focused || SDL_GetHintBoolean( SDL_HINT_VIDEO_ALLOW_SCREENSAVER, false );
	if (allowSleep != SDL_ScreenSaverEnabled()) {
		if (allowSleep)
			SDL_EnableScreenSaver();
		else
			SDL_DisableScreenSaver();
	}
#else
	(void)flags;
#endif
}
