#include "../inc/PlayAudio.h"

namespace
{
const char* const kLogTag = "PlayAudio";
}

namespace
{
const char* const kHardwareName = "hw:1,0";
const unsigned int kChannelCount = 2;

bool alsa_call_ok(int error, const char* action)
{
    if (error < 0)
    {
        printLog_E("Init: cannot %s (%s)", action, snd_strerror(error));
        return false;
    }
    return true;
}
}

AudioFlag PlayAudio::open_device()
{
    int error = snd_pcm_open(&pcm_handle_, kHardwareName, SND_PCM_STREAM_PLAYBACK, 0);
    if (error < 0)
    {
        printLog_E("Can't open sound device: %s", snd_strerror(error));
        return AudioFlag::ERROR_OPEN_DEVICE;
    }
    return AudioFlag::OK;
}

AudioFlag PlayAudio::allocate_hardware()
{
    bool ok =
        alsa_call_ok(snd_pcm_hw_params_malloc(&hw_params_), "allocate hardware parameter structure") &&
        alsa_call_ok(snd_pcm_hw_params_any(pcm_handle_, hw_params_), "allocate hardware parameter structure") &&
        alsa_call_ok(snd_pcm_hw_params_set_access(pcm_handle_, hw_params_, SND_PCM_ACCESS_RW_INTERLEAVED),
                     "set access type") &&
        alsa_call_ok(snd_pcm_hw_params_set_format(pcm_handle_, hw_params_, SND_PCM_FORMAT_S16_LE),
                     "set sample format") &&
        alsa_call_ok(snd_pcm_hw_params_set_channels(pcm_handle_, hw_params_, kChannelCount), "set channel count") &&
        alsa_call_ok(snd_pcm_hw_params_set_rate_near(pcm_handle_, hw_params_, &rate_, 0), "set sample rate") &&
        alsa_call_ok(snd_pcm_hw_params(pcm_handle_, hw_params_), "set parameters");
    return ok ? AudioFlag::OK : AudioFlag::ERROR_INIT;
}

AudioFlag PlayAudio::open_file_wav(const char* wav_file)
{
    wav_file_ = fopen(wav_file, "r");
    if (!wav_file_)
    {
        printLog_E("Can't open %s file", wav_file);
        return AudioFlag::ERROR_OPEN_FILE;
    }
    return AudioFlag::OK;
}

void PlayAudio::play_audio()
{
    flag_stop_ = false;
    printLog_I("Play audio");
    play_state_changed(AudioFlag::OK_PLAY);
    printLog_I("Play audio success");
    play_state_changed(AudioFlag::OK_STOP);
    flag_stop_ = true;
}

void PlayAudio::stop_audio()
{
    printLog_I("Stop audio");
    flag_stop_ = true;
}

bool PlayAudio::get_flag_stop()
{
    return flag_stop_;
}
