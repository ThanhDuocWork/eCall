#ifndef PLAY_AUDIO_H_
#define PLAY_AUDIO_H_

#include <alsa/asoundlib.h>
#include <iostream>

#include "Logger.h"

enum class AudioFlag : uint32_t
{
    OK = 0,
    OK_PLAY,
    OK_STOP,
    ERROR_INIT,
    ERROR_OPEN_DEVICE,
    ERROR_OPEN_FILE,
    ERROR_READ_FILE,
};

class PlayAudio
{
private:
    snd_pcm_t* pcm_handle_;
    snd_pcm_hw_params_t* hw_params_;
    unsigned int rate_ = 44100;
    FILE* wav_file_;
    bool flag_stop_ = false;
    // Called when the playback state changes
    virtual void play_state_changed(AudioFlag state_current) = 0;

public:
    // Destroy the player
    virtual ~PlayAudio() = default;
    // Request the playback to stop
    void stop_audio();
    // Play the opened file (simulated: reports play then stop)
    void play_audio();
    // Return true when the playback is stopped
    bool get_flag_stop();
    // Open the WAV file name for reading
    AudioFlag open_file_wav(const char* name);
    // Open the ALSA playback device
    AudioFlag open_device();
    // Allocate and set the hardware parameters of the opened device
    AudioFlag allocate_hardware();
};
#endif
