// Video wallpaper: an .mp4 (or any file ffmpeg can read) that plays silently behind the rows and starts again when it ends.
// It needs the ffmpeg libraries. Without them, video_start() says no and the launcher uses a picture instead.
#ifndef VIDEO_H
#define VIDEO_H

#include <stdbool.h>
#include <SDL.h>

bool video_start(const char *path);                         // open the file and start decoding in the background
SDL_Texture *video_frame(int *width, int *height);          // the newest picture of the video (NULL if there is none yet)
void video_pause(void);                                     // stop decoding (while another program is on screen)
void video_resume(void);
void video_stop(void);                                      // after the last use, before SDL_Quit

#endif
