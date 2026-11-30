// Audio: reads and changes the volume of the default output by running wpctl (PipeWire/WirePlumber)
// or, if that isn't installed, pactl (PulseAudio). Include this header after launcher.h.
#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

bool audio_available(void);                         // true if wpctl or pactl was found
bool audio_get(int *percent, bool *muted);          // current volume (0-100) and mute state
bool audio_set_volume(int percent);                 // 0-100
bool audio_toggle_mute(void);

// The outputs (speakers, headphones, HDMI...) the sound can be played on
#define AUDIO_MAX_DEVICES 16
typedef struct {
    char id[96];            // what is needed to choose it (a number for wpctl, a name for pactl)
    char name[96];          // what to show
    bool is_default;
} AudioDevice;

int audio_devices(AudioDevice *out, int max);       // how many were found (0 if none or if it could not be read)
bool audio_set_default(const char *id);             // make this the output that sound is played on

#endif
