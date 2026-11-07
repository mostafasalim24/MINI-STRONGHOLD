// Cinematic startup video for Kings of Mesopotamia.
#ifndef VIDEO_INTRO_H
#define VIDEO_INTRO_H

// Plays assets/videos/intro.mp4 once.  ENTER or ESC skips immediately.
// Returns false only if the player closed the window while the video was
// playing; a missing/unreadable video is skipped and the game continues.
bool PlayIntroVideo(const char* path, float volume, bool audioAvailable);

#endif // VIDEO_INTRO_H
