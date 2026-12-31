#include "sound.h"
#include "main_window.h"
#include "game_app.h"
#include "file.h"
#include "resource.h"

#include <SDL3/SDL.h>
#include "core/time_util.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace {

SDL_AudioDeviceID g_audio_device = 0;
SDL_AudioSpec g_audio_device_spec{};
bool g_audio_subsys_init = false;

float DbToLinearGain(int32_t db_hundredths) {
    if (db_hundredths <= -10000) {
        return 0.0f;
    }
    if (db_hundredths >= 0) {
        return 1.0f;
    }
    return std::pow(10.0f, static_cast<float>(db_hundredths) / 2000.0f);
}

void ComputeStereoGains(int32_t volume_db, int32_t pan_db, float& out_l, float& out_r) {
    const float vol = DbToLinearGain(volume_db);
    float pan_l = 1.0f;
    float pan_r = 1.0f;
    if (pan_db < 0) {
        pan_r = DbToLinearGain(pan_db);
    } else if (pan_db > 0) {
        pan_l = DbToLinearGain(-pan_db);
    }
    out_l = vol * pan_l;
    out_r = vol * pan_r;
}

int16_t ClampSample16(float v) {
    if (v > 32767.0f) {
        return 32767;
    }
    if (v < -32768.0f) {
        return -32768;
    }
    return static_cast<int16_t>(v);
}

struct WavFormatInfo {
    uint16_t format_tag = 0;
    uint16_t channels = 0;
    uint32_t sample_rate = 0;
    uint32_t avg_bytes_per_sec = 0;
    uint16_t block_align = 0;
    uint16_t bits_per_sample = 0;
    uint32_t data_offset = 0;
    uint32_t data_size = 0;
};

bool ParseWavHeader(BinaryFile* file, WavFormatInfo& out) {
    if (file == nullptr) {
        return false;
    }
    const uint32_t file_len = file->GetLength();
    if (file_len < 44) {
        return false;
    }

    file->Seek(0, BinaryFile::kBegin);
    uint32_t riff_id = 0;
    uint32_t riff_size = 0;
    uint32_t wave_id = 0;
    if (file->Read(&riff_id, 4) != 4 || file->Read(&riff_size, 4) != 4 || file->Read(&wave_id, 4) != 4) {
        return false;
    }
    if (riff_id != 0x46464952u || wave_id != 0x45564157u) { // "RIFF", "WAVE"
        return false;
    }

    bool got_fmt = false;
    bool got_data = false;
    uint32_t pos = 12;

    while (pos + 8 <= file_len && (!got_fmt || !got_data)) {
        file->Seek(pos, BinaryFile::kBegin);
        uint32_t chunk_id = 0;
        uint32_t chunk_size = 0;
        if (file->Read(&chunk_id, 4) != 4 || file->Read(&chunk_size, 4) != 4) {
            break;
        }
        const uint32_t chunk_data_pos = pos + 8;

        if (chunk_id == 0x20746D66u && chunk_size >= 16) { // "fmt "
            uint8_t fmt_bytes[16] = {};
            if (file->Read(fmt_bytes, 16) != 16) {
                return false;
            }
            memcpy(&out.format_tag, fmt_bytes + 0, 2);
            memcpy(&out.channels, fmt_bytes + 2, 2);
            memcpy(&out.sample_rate, fmt_bytes + 4, 4);
            memcpy(&out.avg_bytes_per_sec, fmt_bytes + 8, 4);
            memcpy(&out.block_align, fmt_bytes + 12, 2);
            memcpy(&out.bits_per_sample, fmt_bytes + 14, 2);
            got_fmt = true;
        } else if (chunk_id == 0x61746164u) { // "data"
            out.data_offset = chunk_data_pos;
            out.data_size = (chunk_data_pos + chunk_size <= file_len) ? chunk_size : (file_len - chunk_data_pos);
            got_data = true;
        }

        const uint32_t padded_size = (chunk_size + 1u) & ~1u;
        if (chunk_data_pos > file_len || padded_size > file_len - chunk_data_pos) {
            break;
        }
        pos = chunk_data_pos + padded_size;
    }

    return got_fmt && got_data && out.channels > 0 && out.sample_rate > 0 && out.bits_per_sample > 0;
}

} // namespace

int32_t g_dsound_channel_num = 0; //65ddd8
SoundChannel* g_dsound_channels = nullptr; //65dda4

std::vector<SfxSample*> g_SfxArray; //665eb0

SoundSettings g_SoundSettings; //660df0

std::vector<MapMusicInfo*> g_mapmusicinfos; //660f00

MusicPlayer* MusicPlayer::Player = nullptr;

int32_t g_CurrentMusicTrack = -1; //62faa0


SfxBank SoundBank_fighter[2]; //6664b0
SfxBank SoundBank_mage[2]; //665dd8
SfxBank SoundBank_peasant[2]; //6663d8
SfxBank SoundBank_other[12]; //665ec8


uint32_t GetSdlAudioDevice() {
    return g_audio_device;
}


// 477860 (client: 47b5a0)
SoundSettings::SoundSettings() {
    this->mus_pos_max = 5000;
    this->mus_pos = -700;
    this->sfx_pos_max = 5000;
    this->sfx_pos = -700;
    this->speech_pos_max = 5000;
    this->speech_pos = -700;

    this->tracklist = new std::vector<std::string>();

    this->music_allowed = 1;
    this->music_enabled = 1;
}

// 477920 (client: 47b660)
SoundSettings::~SoundSettings() {
    if (this->tracklist) {
        delete this->tracklist;
    }
}

// replaces 43d7c4 (client: 43fc28) - reads from settings.conf instead of registry
void SoundSettings::Load(SettingsStore& store) {
    store.GetInt32("SoundRandom", this->random);
    store.GetInt32("SoundMusPos", this->mus_pos);
    store.GetInt32("SoundSfxPos", this->sfx_pos);
    store.GetInt32("SoundSpeechPos", this->speech_pos);
    store.GetInt32("MusicEnabled", this->music_enabled);
}

// replaces 43d877 (client: 43fcdb) - writes to settings.conf instead of registry
void SoundSettings::Save(SettingsStore& store) {
    store.SetInt32("SoundRandom", this->random);
    store.SetInt32("SoundMusPos", this->mus_pos);
    store.SetInt32("SoundSfxPos", this->sfx_pos);
    store.SetInt32("SoundSpeechPos", this->speech_pos);
    store.SetInt32("MusicEnabled", this->music_enabled);
}


// 45cc60 (client: 460850) - reimplemented on SDL3
SoundChannel::~SoundChannel() {
    this->DestroyStream();
}

void SoundChannel::InitStream(uint32_t device_id) {
    this->DestroyStream();
    if (device_id == 0) {
        return;
    }
    SDL_AudioSpec in_spec{};
    in_spec.format = SDL_AUDIO_S16;
    in_spec.channels = 2;
    in_spec.freq = 22050;
    this->stream = SDL_CreateAudioStream(&in_spec, &g_audio_device_spec);
    if (this->stream == nullptr) {
        return;
    }
    SDL_SetAudioStreamGetCallback(this->stream, &SoundChannel::AudioCallback, this);
    SDL_BindAudioStream(device_id, this->stream);
}

void SoundChannel::DestroyStream() {
    if (this->stream != nullptr) {
        SDL_SetAudioStreamGetCallback(this->stream, nullptr, nullptr);
        SDL_DestroyAudioStream(this->stream);
        this->stream = nullptr;
    }
    this->playing = false;
    this->looping = false;
    this->eof_reached = false;
    this->cursor_frame = 0;
    this->priority = 0;
    this->psample = nullptr;
}

void SoundChannel::AudioCallback(void* userdata, SDL_AudioStream* stream, int additional_amount, int /*total_amount*/) {
    SoundChannel* chn = static_cast<SoundChannel*>(userdata);
    if (chn == nullptr || !chn->playing || chn->eof_reached || chn->psample == nullptr || additional_amount <= 0) {
        return;
    }

    const SfxSample* sample = chn->psample;
    if (sample->frame_count <= 0 || sample->channels <= 0 || sample->pcm_data.empty()) {
        chn->eof_reached = true;
        chn->playing = false;
        return;
    }

    int32_t frames_needed = (additional_amount + 3) / 4;
    int16_t mix_buf[2048];
    const float gl = chn->gain_l;
    const float gr = chn->gain_r;
    const int16_t* src = sample->pcm_data.data();
    const int32_t src_ch = sample->channels;
    const int32_t total_frames = sample->frame_count;

    while (frames_needed > 0) {
        const int32_t chunk_max = (std::min)(frames_needed, 1024);
        int32_t produced = 0;

        while (produced < chunk_max) {
            if (chn->cursor_frame >= total_frames) {
                if (chn->looping) {
                    chn->cursor_frame = 0;
                } else {
                    chn->eof_reached = true;
                    break;
                }
            }
            const int32_t avail = total_frames - chn->cursor_frame;
            const int32_t count = (std::min)(chunk_max - produced, avail);
            if (src_ch == 1) {
                const int16_t* s = src + chn->cursor_frame;
                int16_t* d = mix_buf + produced * 2;
                for (int32_t i = 0; i < count; ++i) {
                    const float v = static_cast<float>(s[i]);
                    d[i * 2] = ClampSample16(v * gl);
                    d[i * 2 + 1] = ClampSample16(v * gr);
                }
            } else {
                const int16_t* s = src + chn->cursor_frame * 2;
                int16_t* d = mix_buf + produced * 2;
                for (int32_t i = 0; i < count; ++i) {
                    d[i * 2] = ClampSample16(static_cast<float>(s[i * 2]) * gl);
                    d[i * 2 + 1] = ClampSample16(static_cast<float>(s[i * 2 + 1]) * gr);
                }
            }
            chn->cursor_frame += count;
            produced += count;
        }

        if (produced > 0) {
            SDL_PutAudioStreamData(stream, mix_buf, produced * 4);
            frames_needed -= produced;
        }
        if (chn->eof_reached) {
            SDL_FlushAudioStream(stream);
            break;
        }
    }
}

bool SoundChannel::IsPlaying() {
    if (this->stream == nullptr) {
        return false;
    }
    SDL_LockAudioStream(this->stream);
    if (this->playing && this->eof_reached && SDL_GetAudioStreamAvailable(this->stream) == 0) {
        this->playing = false;
    }
    const bool result = this->playing;
    SDL_UnlockAudioStream(this->stream);
    return result;
}

// 41fdd0 (client: 4210a0) - reimplemented on SDL3
void SoundChannel::Clear() {
    if (this->stream != nullptr) {
        SDL_LockAudioStream(this->stream);
        this->playing = false;
        this->looping = false;
        this->eof_reached = false;
        this->cursor_frame = 0;
        this->priority = 0;
        this->psample = nullptr;
        SDL_ClearAudioStream(this->stream);
        SDL_UnlockAudioStream(this->stream);
    } else {
        this->playing = false;
        this->looping = false;
        this->eof_reached = false;
        this->cursor_frame = 0;
        this->priority = 0;
        this->psample = nullptr;
    }
}

// 41ff90 (client: 421060) - reimplemented on SDL3
void SoundChannel::Stop() {
    if (this->stream != nullptr) {
        SDL_LockAudioStream(this->stream);
        this->playing = false;
        this->eof_reached = false;
        this->cursor_frame = 0;
        SDL_ClearAudioStream(this->stream);
        SDL_UnlockAudioStream(this->stream);
    } else {
        this->playing = false;
        this->eof_reached = false;
        this->cursor_frame = 0;
    }
}

// 45c408 (client: 460036) - reimplemented on SDL3
void SoundChannel::Play(bool bLoop) {
    if (this->stream != nullptr) {
        SDL_LockAudioStream(this->stream);
        this->looping = bLoop;
        this->eof_reached = false;
        this->playing = (this->psample != nullptr);
        SDL_UnlockAudioStream(this->stream);
    }
}

// 41fea0 (client: 420fe0) - reimplemented on SDL3
void SoundChannel::SetVolume(int32_t volume) {
    if (volume < -10000) {
        volume = -10000;
    }
    if (volume > 0) {
        volume = 0;
    }

    if (this->stream != nullptr) {
        SDL_LockAudioStream(this->stream);
        this->volume_db = volume;
        ComputeStereoGains(this->volume_db, this->pan_db, this->gain_l, this->gain_r);
        SDL_UnlockAudioStream(this->stream);
    } else {
        this->volume_db = volume;
        ComputeStereoGains(this->volume_db, this->pan_db, this->gain_l, this->gain_r);
    }
}

// 41ff60 (client: 421030) - reimplemented on SDL3
void SoundChannel::SetPan(int32_t pan) {
    if (pan < -10000) {
        pan = -10000;
    }
    if (pan > 10000) {
        pan = 10000;
    }

    if (this->stream != nullptr) {
        SDL_LockAudioStream(this->stream);
        this->pan_db = pan;
        ComputeStereoGains(this->volume_db, this->pan_db, this->gain_l, this->gain_r);
        SDL_UnlockAudioStream(this->stream);
    } else {
        this->pan_db = pan;
        ComputeStereoGains(this->volume_db, this->pan_db, this->gain_l, this->gain_r);
    }
}

// 45c23e (client: 45fe6c) - reimplemented on SDL3
SoundChannel* __cdecl SoundChannel::GetChannel(int32_t priority) {
    if (g_dsound_channels == nullptr) {
        return nullptr;
    }

    for (int32_t i = 0; i < g_dsound_channel_num; i++) {
        SoundChannel& chn = g_dsound_channels[i];
        if (!chn.IsPlaying()) {
            chn.Clear();
            return &chn;
        }
    }

    int32_t idx = -1;
    for (int32_t i = 0; i < g_dsound_channel_num; i++) {
        if (g_dsound_channels[i].priority < priority) {
            priority = g_dsound_channels[i].priority;
            idx = i;
        }
    }

    if (idx == -1) {
        return nullptr;
    }

    SoundChannel& chn = g_dsound_channels[idx];
    chn.Clear();
    return &chn;
}

// 438dd0 (client: 43a940)
void FreeSfxSample(SfxSample** sample) {
    if (*sample == nullptr) {
        return;
    }

    SoundChannel* chan = (*sample)->FindPlayingChannel();
    if (chan != nullptr) {
        chan->Clear();
    }

    delete *sample;
    *sample = nullptr;
}

// 438e40 (client: 43a8c0)
void ReloadSfx(SfxSample** sample, const char* fname) {
    FreeSfxSample(sample);
    *sample = new SfxSample(fname);
}


// 45b8c2 (client: 45f4f2) - reimplemented on SDL3
SfxSample::~SfxSample() {
    this->Release();
}

// 45ba0f (client: 45f63f) - reimplemented on SDL3
void SfxSample::Release() {
    if (g_dsound_channels != nullptr) {
        for (int32_t i = 0; i < g_dsound_channel_num; i++) {
            if (g_dsound_channels[i].psample == this) {
                g_dsound_channels[i].Clear();
            }
        }
    }
    this->pcm_data.clear();
    this->channels = 0;
    this->sample_rate = 0;
    this->frame_count = 0;
    this->loaded = 0;
}

// 45c004 (client: 45fc34) - reimplemented on SDL3
SoundChannel* SfxSample::FindPlayingChannel() {
    // CRASH_fix_45FC3B (client 45FC3B): the sample object may already be freed
    // at the call sites - guard this before the field reads
    if (this == nullptr) {
        return nullptr;
    }
    if (g_audio_device == 0 || !this->loaded || g_dsound_channels == nullptr) {
        return nullptr;
    }

    for (int32_t i = 0; i < g_dsound_channel_num; i++) {
        SoundChannel& chn = g_dsound_channels[i];
        if (chn.psample == this && chn.IsPlaying()) {
            return &chn;
        }
    }
    return nullptr;
}

// split from 438ec0 (client: 43a750) - alt
void SfxSample::Play() {
    SoundChannel* chnl = this->FindPlayingChannel();
    if (!chnl) {
        this->Play(g_SoundSettings.sfx_pos, 0, 0, 0x80, 0);
    }
}


// 438f20 (client: 43a790)
void StopSfx(SfxSample** sample) {
    if (*sample != nullptr) {
        SoundChannel* chnl = (*sample)->FindPlayingChannel();
        if (chnl != nullptr) {
            chnl->Stop();
        }
    }
}

// 475110 (client: 477d20)
bool IsSfxPlaying(CSound* sound) {
    if (sound->sample == nullptr) {
        return false;
    }
    return sound->sample->FindPlayingChannel() != nullptr;
}

// 4a4740 (client: 4a8000)
void PlayAmbientSfx(SfxSample** sample) {
    if (*sample != nullptr) {
        SoundChannel* chnl = (*sample)->FindPlayingChannel();
        if (chnl == nullptr) {
            (*sample)->Play(g_SoundSettings.sfx_pos, 0, 1, 0x80, 0);
        }
    }
}

// 438ec0 (client: 43a750)
void CSound::Play(CSound& sound) {
    if (sound.sample != nullptr) {
        SoundChannel* chnl = sound.sample->FindPlayingChannel();
        if (chnl == nullptr) {
            sound.sample->Play(g_SoundSettings.sfx_pos, 0, 0, 0x80, 0);
        }
    }
}


// 45ba94 (client: 45f6c4) - reimplemented on SDL3
void SfxSample::LoadSample() {
    if (g_audio_device == 0) {
        return;
    }

    ResArchiveFile f;
    if (f.Open(this->filename.c_str(), BinaryFile::kRead) == 0) {
        return;
    }

    const uint32_t file_size = f.GetLength();
    if (file_size == 0) {
        return;
    }

    std::vector<uint8_t> raw(file_size);
    if (f.Read(raw.data(), file_size) == 0) {
        return;
    }
    f.Close();

    SDL_IOStream* io = SDL_IOFromConstMem(raw.data(), raw.size());
    if (io == nullptr) {
        return;
    }

    SDL_AudioSpec src_spec{};
    Uint8* wav_buf = nullptr;
    Uint32 wav_len = 0;
    if (!SDL_LoadWAV_IO(io, true, &src_spec, &wav_buf, &wav_len)) {
        return;
    }

    const int32_t dst_channels = (src_spec.channels >= 2) ? 2 : 1;
    if (src_spec.format == SDL_AUDIO_S16 && src_spec.channels == dst_channels) {
        const size_t sample_count = wav_len / sizeof(int16_t);
        this->pcm_data.resize(sample_count);
        if (sample_count > 0) {
            memcpy(this->pcm_data.data(), wav_buf, sample_count * sizeof(int16_t));
        }
        this->channels = dst_channels;
        this->sample_rate = src_spec.freq;
        this->frame_count = IntSize(this->pcm_data) / this->channels;
        this->loaded = (this->frame_count > 0) ? 1 : 0;
    } else {
        SDL_AudioSpec dst_spec{};
        dst_spec.format = SDL_AUDIO_S16;
        dst_spec.channels = dst_channels;
        dst_spec.freq = src_spec.freq;

        Uint8* dst_buf = nullptr;
        int dst_len = 0;
        if (SDL_ConvertAudioSamples(&src_spec, wav_buf, static_cast<int>(wav_len), &dst_spec, &dst_buf, &dst_len)) {
            const size_t sample_count = static_cast<size_t>(dst_len) / sizeof(int16_t);
            this->pcm_data.resize(sample_count);
            if (sample_count > 0) {
                memcpy(this->pcm_data.data(), dst_buf, sample_count * sizeof(int16_t));
            }
            SDL_free(dst_buf);
            this->channels = dst_channels;
            this->sample_rate = dst_spec.freq;
            this->frame_count = IntSize(this->pcm_data) / this->channels;
            this->loaded = (this->frame_count > 0) ? 1 : 0;
        }
    }

    SDL_free(wav_buf);
    g_mousept.Update();
}

// 45c0cf (client: 45fcff) - reimplemented on SDL3
void SfxSample::Play(int volume, int pan, int loop, uint8_t priority, int freq) {
    if (g_audio_device == 0) {
        return;
    }

    if (this->loaded == 0) {
        this->LoadSample();
    }

    if (!this->loaded || this->frame_count <= 0) {
        return;
    }

    if (volume < -10000) {
        volume = -10000;
    }
    if (volume > 0) {
        volume = 0;
    }
    if (pan < -10000) {
        pan = -10000;
    }
    if (pan > 10000) {
        pan = 10000;
    }

    SoundChannel* chan = SoundChannel::GetChannel(priority);
    if (chan == nullptr || chan->stream == nullptr) {
        return;
    }

    SDL_AudioSpec in_spec{};
    in_spec.format = SDL_AUDIO_S16;
    in_spec.channels = 2;
    in_spec.freq = (this->sample_rate > 0) ? this->sample_rate : 22050;

    float freq_ratio = 1.0f;
    if (freq > 0 && this->sample_rate > 0) {
        freq_ratio = static_cast<float>(freq) / static_cast<float>(this->sample_rate);
        if (freq_ratio < 0.01f) {
            freq_ratio = 0.01f;
        }
        if (freq_ratio > 100.0f) {
            freq_ratio = 100.0f;
        }
    }

    SDL_LockAudioStream(chan->stream);
    SDL_ClearAudioStream(chan->stream);
    SDL_SetAudioStreamFormat(chan->stream, &in_spec, nullptr);
    SDL_SetAudioStreamFrequencyRatio(chan->stream, freq_ratio);
    chan->psample = this;
    chan->priority = priority;
    chan->cursor_frame = 0;
    chan->looping = (loop != 0);
    chan->eof_reached = false;
    chan->volume_db = volume;
    chan->pan_db = pan;
    ComputeStereoGains(chan->volume_db, chan->pan_db, chan->gain_l, chan->gain_r);
    chan->playing = true;
    SDL_UnlockAudioStream(chan->stream);
}


// 45b16d (client: 45ed9d) - reimplemented on SDL3
MusicPlayer::MusicPlayer(int32_t bufsz) {
    this->buffer_size = bufsz;
    this->file_opened = 0;

    if (g_audio_device == 0) {
        this->stream = nullptr;
    } else {
        SDL_AudioSpec in_spec{};
        in_spec.format = SDL_AUDIO_S16;
        in_spec.channels = 2;
        in_spec.freq = 22050;
        this->stream = SDL_CreateAudioStream(&in_spec, &g_audio_device_spec);
        if (this->stream != nullptr) {
            this->channels = 2;
            this->sample_rate = 22050;
            this->bits_per_sample = 16;
            this->bytes_per_sec = 88200;
            this->update_disabled = 1;
            this->fadeout_enabled = 0;
            this->random_mode = 1;
            this->play_mode = 0;
            this->file_opened = 0;
            this->play_notify = 0;
            this->volume_db = 0;
            Player = this;
            const int32_t chunk_sz = (std::max)(this->buffer_size / 2, 32768);
            this->samples = new uint8_t[chunk_sz];
        }
    }
}

void MusicPlayer::ShutdownStream() {
    if (this->stream != nullptr) {
        this->UnsetUpdateProc();
        this->update_disabled = 1;
        SDL_DestroyAudioStream(this->stream);
        this->stream = nullptr;
    }
}

// 45b321 (client: 45ef51) - reimplemented on SDL3
MusicPlayer::~MusicPlayer() {
    if (this->stream != nullptr) {
        this->OnEndTrack();
        SDL_DestroyAudioStream(this->stream);
        this->stream = nullptr;
    }
    if (this->file_opened != 0 && this->file != nullptr) {
        delete this->file;
        this->file = nullptr;
        this->file_opened = 0;
    }
    if (this->samples != nullptr) {
        delete[] this->samples;
        this->samples = nullptr;
    }
    if (Player == this) {
        Player = nullptr;
    }
}

// 451700 (client: 452da0) - reimplemented on SDL3
int MusicPlayer::GetState() {
    if (this->stream == nullptr) {
        return 5;
    }

    if (!this->file_opened) {
        return 4;
    }

    if (this->update_disabled) {
        return 3;
    }

    if (this->fadeout_enabled) {
        return 2;
    }

    return 1;
}

// 45b5cf (client: 45f1ff) - reimplemented on SDL3
void MusicPlayer::OnEndTrack() {
    if (this->stream != nullptr && this->file_opened != 0) {
        if (this->play_mode == 0) {
            this->UnsetUpdateProc();
            this->update_disabled = 1;
            if (SDL_GetAudioStreamDevice(this->stream) != 0) {
                SDL_UnbindAudioStream(this->stream);
            }
        } else {
            this->fadeout_enabled = 0;
            this->StartPlayTrack(this->track_to_play);
            this->SetVolume(g_SoundSettings.mus_pos);
            this->play_mode = 1;
        }
    }
}

// 45a6ee (client: 45e31e)
void MusicPlayer::UnsetUpdateProc() {
    MainWindow* mwnd = GetMainWindow();
    if (mwnd != nullptr) {
        mwnd->SetMusicProc(nullptr);
    }
}

// 451790 (client: 452e30) - reimplemented on SDL3
void MusicPlayer::SetVolume(int32_t vol) {
    if (vol > 0) {
        vol = 0;
    }
    if (vol < -10000) {
        vol = -10000;
    }

    this->volume_db = vol;
    if (this->stream != nullptr) {
        SDL_SetAudioStreamGain(this->stream, DbToLinearGain(this->volume_db));
    }
}

// 45ae1d (client: 45ea4d) - reimplemented on SDL3
void MusicPlayer::OpenTrack(int32_t track) {
    if (this->file_opened != 0) {
        if (this->file != nullptr) {
            delete this->file;
            this->file = nullptr;
        }
        this->file_opened = 0;
    }

    if (track < 0 || track >= IntSize(this->playlist)) {
        return;
    }

    std::unique_ptr<ResArchiveFile> opened_file(new ResArchiveFile(this->playlist[track].c_str(), BinaryFile::kRead));
    WavFormatInfo wav{};
    if (!ParseWavHeader(opened_file.get(), wav)) {
        this->file_opened = 0;
        PostMainWindowMessage(MAIN_MSG_QUIT, 0, 0);
        return;
    }
    this->file = opened_file.release();

    this->channels = wav.channels;
    this->sample_rate = static_cast<int32_t>(wav.sample_rate);
    this->bits_per_sample = wav.bits_per_sample;
    this->bytes_per_sec = (wav.avg_bytes_per_sec > 0)
        ? static_cast<int32_t>(wav.avg_bytes_per_sec)
        : (this->sample_rate * this->channels * (this->bits_per_sample / 8));
    this->data_begin_pos = wav.data_offset;
    this->data_length = wav.data_size;
    this->bytes_remaining = wav.data_size;

    this->file->Seek(this->data_begin_pos, BinaryFile::kBegin);

    if (this->stream != nullptr) {
        SDL_AudioSpec in_spec{};
        in_spec.format = (this->bits_per_sample == 8) ? SDL_AUDIO_U8 : SDL_AUDIO_S16;
        in_spec.channels = this->channels;
        in_spec.freq = this->sample_rate;
        SDL_SetAudioStreamFormat(this->stream, &in_spec, nullptr);
    }

    this->file_opened = 1;
    this->UpdateBufferTime();
}

// 45b0ff (client: 45ed2f) - reimplemented on SDL3
void MusicPlayer::SetPlayList(const std::vector<std::string>& plist) {
    if (this->stream != nullptr && !plist.empty()) {
        this->OnEndTrack();
        this->playlist = plist;
        int32_t sz = IntSize(this->playlist);
        this->track_ids.resize(sz);
        for (int32_t i = 0; i < sz; i++) {
            this->track_ids[i] = static_cast<uint32_t>(i);
        }
        this->StartPlayTrack(rand() % sz);
    }
    g_CurrentMusicTrack = -1;
}

// 45b565 (client: 45f195) - reimplemented on SDL3
void MusicPlayer::Play() {
    if (g_SoundSettings.music_enabled != 0 && this->stream != nullptr && this->file_opened != 0) {
        this->UpdateBufferTime();
        if (this->update_disabled != 0) {
            this->SetUpdateProc();
        }
        this->update_disabled = 0;
        if (SDL_GetAudioStreamDevice(this->stream) == 0) {
            SDL_BindAudioStream(g_audio_device, this->stream);
        }
    }
}

// 45cb40 (client: 460710) - reimplemented on SDL3
void MusicPlayer::UpdateBufferTime() {
    int32_t tm = 100;
    if (this->bytes_per_sec > 0) {
        tm = (this->buffer_size / this->bytes_per_sec) * 1000 / 16;
    }
    if (tm < 10) {
        tm = 10;
    }
    if (tm < 101) {
        this->buffer_time = tm;
    } else {
        this->buffer_time = 100;
    }
}

// 45a6c0 (client: 45e2f0) - reimplemented on SDL3
void MusicPlayer::SetUpdateProc() {
    MainWindow* mwnd = GetMainWindow();
    if (mwnd != nullptr) {
        mwnd->SetMusicProc(MusicUpdaterProc);
    }

    const uint32_t now = GetTicksMs();
    this->last_update_time = now;
    this->next_update_time = now + this->buffer_time;
}

void MusicPlayer::FeedStream() {
    if (this->stream == nullptr || this->file_opened == 0 || this->file == nullptr || this->samples == nullptr) {
        return;
    }

    const int32_t target_queued = (std::max)(this->bytes_per_sec, 65536);
    const int32_t chunk_cap = (std::max)(this->buffer_size / 2, 32768);
    int32_t guard_iters = 0;

    while (SDL_GetAudioStreamQueued(this->stream) < target_queued && this->file_opened != 0 && guard_iters < 8) {
        guard_iters++;
        if (this->bytes_remaining == 0) {
            const int32_t queued_before = SDL_GetAudioStreamQueued(this->stream);
            this->track_switch_remain_ms = (this->bytes_per_sec > 0)
                ? static_cast<int32_t>((static_cast<int64_t>(queued_before) * 1000) / this->bytes_per_sec)
                : 0;

            int32_t next_idx = this->current_track_id;
            if (g_CurrentMusicTrack < 0 || g_CurrentMusicTrack >= IntSize(this->playlist)) {
                if (this->play_mode == 0 && !this->playlist.empty()) {
                    next_idx = (this->current_track_id + 1) % IntSize(this->playlist);
                } else {
                    next_idx = this->current_track_id;
                }
            } else {
                next_idx = g_CurrentMusicTrack;
            }
            this->next_track_id = next_idx;
            this->OpenTrack(next_idx);
            if (this->file_opened == 0) {
                break;
            }
            continue;
        }

        const int32_t to_read = static_cast<int32_t>((std::min)(static_cast<uint32_t>(chunk_cap), this->bytes_remaining));
        const uint32_t got = this->file->Read(this->samples, static_cast<uint32_t>(to_read));
        if (got == 0) {
            this->bytes_remaining = 0;
            continue;
        }
        this->bytes_remaining -= got;
        SDL_PutAudioStreamData(this->stream, this->samples, static_cast<int>(got));
    }
}

// 45a9b3 (client: 45e5e3) - reimplemented on SDL3
void MusicPlayer::Update(uint32_t tm) {
    if (this->stream == nullptr || this->update_disabled != 0) {
        return;
    }
    if (this->next_update_time <= tm) {
        uint32_t dt = tm - this->last_update_time;
        if (dt > 1000) {
            dt = static_cast<uint32_t>(this->buffer_time);
        }
        this->last_update_time = tm;
        this->next_update_time = tm + this->buffer_time;

        this->elapsed_time += static_cast<int32_t>(dt);

        if (this->play_notify != 0) {
            PostMainWindowMessage(MAIN_MSG_MUSIC_POSITION, this->current_track_id, this->GetElapsedSeconds());
        }

        this->FeedStream();

        if (this->track_switch_remain_ms >= 0) {
            this->track_switch_remain_ms -= static_cast<int32_t>(dt);
            if (this->track_switch_remain_ms <= 0) {
                this->track_switch_remain_ms = -1;
                if (this->play_mode == 0 && !this->playlist.empty()) {
                    this->current_track_id = this->next_track_id % IntSize(this->playlist);
                }
                this->elapsed_time = 0;
            }
        }

        if (this->fadeout_enabled != 0) {
            if (this->volume_db < -this->fade_to_volume) {
                this->OnEndTrack();
            } else {
                this->SetVolume(this->ComputeVolumeFade(this->volume_db, dt));
            }
        }
    }
}

// 45a99c (client: 45e5cc)
void MusicPlayer::MusicUpdaterProc() {
    if (Player != nullptr) {
        Player->Update(GetTicksMs());
    }
}

// 45cbe0 (client: 4606d0) - reimplemented on SDL3
uint32_t MusicPlayer::GetElapsedSeconds() {
    if (this->stream == nullptr || this->file_opened == 0) {
        return 0;
    }
    return static_cast<uint32_t>(this->elapsed_time) / 1000;
}

// 45a8cc (client: 45e4fc) - reimplemented on SDL3
int32_t MusicPlayer::ComputeVolumeFade(int32_t cur_volume, uint32_t tm) {
    if (this->fade_length <= 0 || this->fade_to_volume == 0) {
        return -this->fade_to_volume - 1;
    }
    int32_t fade_val = this->fade_to_volume * static_cast<int32_t>(tm) / this->fade_length;
    int32_t vol_diff = static_cast<int32_t>(
        ((std::pow(this->fade_to_volume / 4.0 + cur_volume, 4.0) * 0.3) /
         std::pow(this->fade_to_volume / 2.0, 4.0) + 0.9) *
        (((this->fade_to_volume + this->fade_start_volume) / static_cast<float>(this->fade_to_volume)) * static_cast<float>(fade_val)));
    if (vol_diff <= 0) {
        vol_diff = 1;
    }
    return cur_volume - vol_diff;
}

// 45b6d0 (client: 45f300) - reimplemented on SDL3
void MusicPlayer::StartPlayTrack(int32_t track) {
    this->current_track_id = track;
    this->next_track_id = track;
    this->track_switch_remain_ms = -1;

    if (this->stream != nullptr) {
        SDL_ClearAudioStream(this->stream);
    }

    this->OpenTrack(this->current_track_id);
    this->FeedStream();

    this->elapsed_time = 0;
}

// 45b655 (client: 45f285) - reimplemented on SDL3
void MusicPlayer::SetRandom(int random) {
    if (this->stream != nullptr) {
        this->random_mode = random;
        this->play_mode = 0;
    }
}

// 451750 (client: 452df0) - reimplemented on SDL3
int32_t MusicPlayer::GetVolume() {
    if (this->stream == nullptr) {
        return 0;
    }
    return this->volume_db;
}

// 45b408 (client: 45f038) - reimplemented on SDL3
void MusicPlayer::BeginFadeOut(int32_t len, int32_t vol) {
    if (this->stream != nullptr && this->file_opened != 0) {
        this->fade_to_volume = vol;
        this->fade_start_volume = this->volume_db;

        const int64_t queued = (std::max)(0, SDL_GetAudioStreamQueued(this->stream));
        const int64_t total_remain_bytes = static_cast<int64_t>(this->bytes_remaining) + queued;
        uint32_t ms_remain = (this->bytes_per_sec > 0)
            ? static_cast<uint32_t>((total_remain_bytes * 1000) / this->bytes_per_sec)
            : static_cast<uint32_t>(len);

        if (len > 0 && static_cast<uint32_t>(len) < ms_remain) {
            this->fade_length = len;
        } else {
            this->fade_length = static_cast<int32_t>(ms_remain);
        }

        this->fadeout_enabled = 1;
    }
}

// 45b681 (client: 45f2b1)
void MusicPlayer::QueueTrack(int32_t track) {
    this->play_mode = 1;
    this->BeginFadeOut(2000, 8000);
    this->track_to_play = track;
}

// 4c880e (client: 4cd1a8)
void SfxBank::Load(std::string name) {
    this->select_count = 0;
    this->attack_count = 0;
    this->move_count = 0;
    this->swarm_count = 0;

    ResArchiveFile f;
    for (int i = 0; i < 4; i++) {
        std::string fname;
        fname = StrFormat("sfx\\characters\\%s\\select\\%d.wav", name.c_str(), i + 1);
        this->select[i] = new SfxSample(fname.c_str());
        if (f.Open(fname.c_str(), BinaryFile::kRead)) {
            f.Close();
            this->select_count++;
        }

        fname = StrFormat("sfx\\characters\\%s\\attack\\%d.wav", name.c_str(), i + 1);
        this->attack[i] = new SfxSample(fname.c_str());
        if (f.Open(fname.c_str(), BinaryFile::kRead)) {
            f.Close();
            this->attack_count++;
        }

        fname = StrFormat("sfx\\characters\\%s\\move\\%d.wav", name.c_str(), i + 1);
        this->move[i] = new SfxSample(fname.c_str());
        if (f.Open(fname.c_str(), BinaryFile::kRead)) {
            f.Close();
            this->move_count++;
        }

        fname = StrFormat("sfx\\characters\\%s\\swarm\\%d.wav", name.c_str(), i + 1);
        this->swarm[i] = new SfxSample(fname.c_str());
        if (f.Open(fname.c_str(), BinaryFile::kRead)) {
            f.Close();
            this->swarm_count++;
        }
    }

    this->retreat = new SfxSample(("sfx\\characters\\" + name + "\\retreat\\1.wav").c_str());
    this->defend = new SfxSample(("sfx\\characters\\" + name + "\\defend\\1.wav").c_str());
    this->pickup = new SfxSample(("sfx\\characters\\" + name + "\\pickup\\1.wav").c_str());
    // easy/hard/dead are flat files (<name>\easy.wav), not subdirectories -
    // retail string table 0x600588/0x6005a4/0x6005c0.
    this->easy = new SfxSample(("sfx\\characters\\" + name + "\\easy.wav").c_str());
    this->hard = new SfxSample(("sfx\\characters\\" + name + "\\hard.wav").c_str());
    this->dead = new SfxSample(("sfx\\characters\\" + name + "\\dead.wav").c_str());
}

// 4c926b (client: 4cdbf6)
void SfxBank::Unload() {
    this->select_count = 0;
    this->attack_count = 0;
    this->move_count = 0;
    this->swarm_count = 0;

    for (int i = 0; i < 4; i++) {
        if (this->select[i]) {
            delete this->select[i];
        }
        this->select[i] = nullptr;

        if (this->attack[i]) {
            delete this->attack[i];
        }
        this->attack[i] = nullptr;

        if (this->move[i]) {
            delete this->move[i];
        }
        this->move[i] = nullptr;

        if (this->swarm[i]) {
            delete this->swarm[i];
        }
        this->swarm[i] = nullptr;
    }

    if (this->retreat) {
        delete this->retreat;
    }
    this->retreat = nullptr;
    if (this->defend) {
        delete this->defend;
    }
    this->defend = nullptr;
    if (this->pickup) {
        delete this->pickup;
    }
    this->pickup = nullptr;
    if (this->easy) {
        delete this->easy;
    }
    this->easy = nullptr;
    if (this->hard) {
        delete this->hard;
    }
    this->hard = nullptr;
    if (this->dead) {
        delete this->dead;
    }
    this->dead = nullptr;
}


// replaces 45c489 (client: 4600b7) - SDL3 audio
int InitSound(HWND /*hwnd*/, int channels, const void* /*lpGuid*/) {
    srand(GetTicksMs());

    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        g_dsound_channels = nullptr;
        g_dsound_channel_num = 0;
        return -1;
    }
    g_audio_subsys_init = true;

    SDL_AudioSpec want{};
    want.format = SDL_AUDIO_S16;
    want.channels = 2;
    want.freq = 44100;

    g_audio_device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want);
    if (g_audio_device == 0) {
        FreeDSound();
        return -1;
    }

    if (!SDL_GetAudioDeviceFormat(g_audio_device, &g_audio_device_spec, nullptr)) {
        g_audio_device_spec = want;
    }

    g_dsound_channel_num = channels;
    g_dsound_channels = new SoundChannel[g_dsound_channel_num];
    for (int32_t i = 0; i < g_dsound_channel_num; i++) {
        g_dsound_channels[i].InitStream(g_audio_device);
    }

    return 0;
}

// 45c7c5 (client: 4603f3) - reimplemented on SDL3
void FreeDSound() {
    if (MusicPlayer::Player != nullptr) {
        MusicPlayer::Player->ShutdownStream();
    }
    if (g_dsound_channels != nullptr) {
        delete[] g_dsound_channels;
        g_dsound_channels = nullptr;
    }
    g_dsound_channel_num = 0;

    if (g_audio_device != 0) {
        SDL_CloseAudioDevice(g_audio_device);
        g_audio_device = 0;
    }
    if (g_audio_subsys_init) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        g_audio_subsys_init = false;
    }
}

// 4c8217 (client: 4ccbb7)
void LoadGameSounds() {
    RegFile res("sfx\\sfx.reg");

    int32_t sfx_count = res.GetInt("Global", "SfxCount", 0);

    g_SfxArray.resize(sfx_count + 1);

    std::string tmp;
    for (int32_t i = 1; i <= sfx_count; i++) {
        tmp = StrFormat("Sfx%d", i);
        char str[256];
        str[0] = '\0';
        res.GetSizedString("Sfx", tmp.c_str(), "", str, sizeof(str));
        std::string sname = str;
        if (!sname.empty()) {
            std::string fname = "sfx\\";
            fname += sname;
            fname += ".wav";
            g_SfxArray[i] = new SfxSample(fname.c_str());
        }
    }
    for (int i = 0; i < 2; i++) {
        static const char* names[] =
        {"m_fighter",
         "f_fighter",
        "m_mage",
        "f_mage",
        "m_peasant",
        "f_peasant"};

        SoundBank_fighter[i].Load(names[i]);
        SoundBank_mage[i].Load(names[2 + i]);
        SoundBank_peasant[i].Load(names[4 + i]);
    }

    SoundBank_other[0].Load("aldor");
    SoundBank_other[1].Load("sagita");
    SoundBank_other[2].Load("hildarius");
    SoundBank_other[3].Load("galinel");
    SoundBank_other[4].Load("igles");
    SoundBank_other[5].Load("dina");
    SoundBank_other[6].Load("xbow");
    SoundBank_other[7].Load("knight");
    SoundBank_other[8].Load("druid");
    SoundBank_other[9].Load("troll");
    SoundBank_other[10].Load("orc");
    SoundBank_other[11].Load("mage");
}

// 4c86f5 (client: 4cd08f)
void UnloadAllSfx() {
    for (SfxSample* sfx : g_SfxArray) {
        if (sfx != nullptr) {
            delete sfx;
        }
    }
    g_SfxArray.clear();

    for (int32_t i = 0; i < 2; i++) {
        SoundBank_fighter[i].Unload();
        SoundBank_mage[i].Unload();
        SoundBank_peasant[i].Unload();
    }
    for (int32_t i = 0; i < 12; i++) {
        SoundBank_other[i].Unload();
    }
}

void ReloadCharacterSoundBanks() {
    static const char* names[] = {
        "m_fighter",
        "f_fighter",
        "m_mage",
        "f_mage",
        "m_peasant",
        "f_peasant",
    };
    static const char* other_names[12] = {
        "aldor", "sagita", "hildarius", "galinel", "igles", "dina",
        "xbow", "knight", "druid", "troll", "orc", "mage",
    };

    for (int32_t i = 0; i < 2; i++) {
        SoundBank_fighter[i].Unload();
        SoundBank_mage[i].Unload();
        SoundBank_peasant[i].Unload();
        SoundBank_fighter[i].Load(names[i]);
        SoundBank_mage[i].Load(names[2 + i]);
        SoundBank_peasant[i].Load(names[4 + i]);
    }
    for (int32_t i = 0; i < 12; i++) {
        SoundBank_other[i].Unload();
        SoundBank_other[i].Load(other_names[i]);
    }
}

// 476c0d (client: 47a959)
void UpdatePositionalMusic(int32_t x, int32_t y) {
    int32_t best = -1;
    double best_dist = 1e20;

    for (int32_t i = 0; i < IntSize(g_mapmusicinfos); i++) {
        MapMusicInfo* info = g_mapmusicinfos[i];
        if (info->x == 0 && info->y == 0) {
            if (best_dist > 1e15) {
                best = i;
                best_dist = 1e10;
            }
        } else {
            if (info->melody_type_id[0] != 0xFFFFFFFF || info->melody_type_id[1] != 0xFFFFFFFF ||
                info->melody_type_id[2] != 0xFFFFFFFF || info->melody_type_id[3] != 0xFFFFFFFF) {
                double dx = (double)(int32_t)(x - (info->x << 8));
                double dy = (double)(int32_t)(y - (info->y << 8));
                double dist = sqrt(dx * dx + dy * dy);
                if (dist < (double)(int32_t)(info->radius << 8) && dist < best_dist) {
                    best_dist = dist;
                    best = i;
                }
            }
        }
    }

    if (best >= 0) {
        do {
            MapMusicInfo* info = g_mapmusicinfos[best];
            g_CurrentMusicTrack = info->melody_type_id[Random0N(3)];
        } while (g_CurrentMusicTrack == -1);
    }
}
