// The Bink API with no decoder behind it, for a build that has no FFmpeg (Android today).  BinkOpen
// finds nothing, so BinkVideoPlayer opens no stream and the game goes on without its movies, exactly
// as when a .bik is missing.  The rest are never reached without a handle and answer as an empty one.
// ponytail: no movies on Android; link ffmpeg-build-posix.sh's FFmpeg here once the NDK build runs it.

#include "bink.h"

extern "C" {

HBINK __stdcall BinkOpen(const char *, unsigned int) { return 0; }
void __stdcall BinkClose(HBINK) {}
int __stdcall BinkWait(HBINK) { return 0; }
int __stdcall BinkDoFrame(HBINK) { return 0; }
void __stdcall BinkNextFrame(HBINK) {}
int __stdcall BinkGoto(HBINK, unsigned int, int) { return 0; }
int __stdcall BinkCopyToBuffer(HBINK, void *, int, unsigned int, unsigned int, unsigned int, unsigned int) { return 0; }
int __stdcall BinkSetVolume(HBINK, unsigned int, int) { return 0; }
void __stdcall BinkSetSoundTrack(unsigned int, unsigned int *) {}
int __stdcall BinkSetSoundSystem(BINKSNDSYSOPEN, BINKSNDPARAM) { return 1; }
int __stdcall BinkOpenDirectSound(BINKSNDPARAM) { return 1; }

}
