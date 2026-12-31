#pragma once

#include "core/win_ui_compat.h"
#include <cstdint>
#include <string>
#include <vector>
#include "core/str_util.h"
#include "core/vec_util.h"
#include "core/binary_file.h"
#include "core/settings_store.h"

struct SDL_AudioStream;

class SoundChannel;
class SfxSample;
class SfxBank;
struct SoundSettings;
struct MapMusicInfo;


extern int32_t g_CurrentMusicTrack; //62faa0
extern int32_t g_dsound_channel_num; //65ddd8
extern SoundChannel* g_dsound_channels; //65dda4
extern std::vector<SfxSample*> g_SfxArray; //665eb0
extern SoundSettings g_SoundSettings; //660df0
extern std::vector<MapMusicInfo*> g_mapmusicinfos; //660f00
extern SfxBank SoundBank_fighter[2]; //6664b0
extern SfxBank SoundBank_mage[2]; //665dd8
extern SfxBank SoundBank_peasant[2]; //6663d8
extern SfxBank SoundBank_other[12]; //665ec8

namespace sfx_id {
enum : int32_t {
    ui_small_click    = 1,
    ui_button         = 2,
    bag_toggle        = 7,
    order_select      = 8,
    victory           = 14,
    notify_chime      = 15,
    defeat            = 16,
    water_loop        = 50,
    fire_loop         = 90,
    volume_test       = 100,
    projectile_base   = 500,
    ambient_prop_base = 600,
};
} // namespace sfx_id

int InitSound(HWND hwnd, int channels, const void* lpGuid = nullptr); // replaces 45c489 (client: 4600b7) - SDL3 audio
void FreeDSound(); // 45c7c5 (client: 4603f3) - reimplemented on SDL3
uint32_t GetSdlAudioDevice();
void LoadGameSounds(); // 4c8217 (client: 4ccbb7)
void UpdatePositionalMusic(int32_t x, int32_t y); // 476c0d (client: 47a959)
void ReloadSfx(SfxSample** sample, const char* fname); // 438e40 (client: 43a8c0)
void PlayAmbientSfx(SfxSample** sample); // 4a4740 (client: 4a8000)
void FreeSfxSample(SfxSample** sample); // 438dd0 (client: 43a940)
void StopSfx(SfxSample** sample); // 438f20 (client: 43a790)
void UnloadAllSfx(); // 4c86f5 (client: 4cd08f)
void ReloadCharacterSoundBanks();
void FreeDistortMap(); // 47619a (client: 479ee6)


class SfxSample {
public:
    SfxSample() = default; // 45b7d7 (client: 45f407)
    SfxSample(const char* fname) { this->filename = fname; } // 45b842 (client: 45f472)

    ~SfxSample(); // 45b8c2 (client: 45f4f2) - reimplemented on SDL3

    void Play(int volume, int pan, int loop, uint8_t priority, int freq = 0); // 45c0cf (client: 45fcff) - reimplemented on SDL3

    void Play(); // split from 438ec0 (client: 43a750) - alt
    static void Play(SfxSample* smpl) { // split from 438ec0 (client: 43a750)
        if (smpl) {
            smpl->Play();
        }
    } //438ec0 alt

    void LoadSample(); // 45ba94 (client: 45f6c4) - reimplemented on SDL3

    void Release(); // 45ba0f (client: 45f63f) - reimplemented on SDL3
    SoundChannel* FindPlayingChannel(); // 45c004 (client: 45fc34) - reimplemented on SDL3
public:
    uint32_t gap_0x4 = 0;
    std::string filename;
    int32_t loaded = 0;
    std::vector<int16_t> pcm_data;
    int32_t channels = 0;
    int32_t sample_rate = 0;
    int32_t frame_count = 0;
};


class SoundChannel {
public:
    SoundChannel() = default; // 45cc20 (client: 460810)
    ~SoundChannel(); // 45cc60 (client: 460850) - reimplemented on SDL3

    void InitStream(uint32_t device_id);
    void DestroyStream();
    bool IsPlaying();

    void Clear(); // 41fdd0 (client: 4210a0) - reimplemented on SDL3
    void Stop(); // 41ff90 (client: 421060) - reimplemented on SDL3
    void Play(bool bLoop); // 45c408 (client: 460036) - reimplemented on SDL3
    void SetVolume(int32_t volume); // 41fea0 (client: 420fe0) - reimplemented on SDL3
    void SetPan(int32_t pan); // 41ff60 (client: 421030) - reimplemented on SDL3

    static SoundChannel* __cdecl GetChannel(int32_t priority); // 45c23e (client: 45fe6c) - reimplemented on SDL3
    static void AudioCallback(void* userdata, SDL_AudioStream* stream, int additional_amount, int total_amount);
public:
    uint8_t priority = 0;
    uint8_t __pad[3] = {};
    SDL_AudioStream* stream = nullptr;
    SfxSample* psample = nullptr;
    bool playing = false;
    bool looping = false;
    bool eof_reached = false;
    int32_t cursor_frame = 0;
    int32_t volume_db = 0;
    int32_t pan_db = 0;
    float gain_l = 1.0f;
    float gain_r = 1.0f;
};


struct CSound {
    SfxSample* sample;

    static void __cdecl Play(CSound &sound); // 438ec0 (client: 43a750)
};

bool IsSfxPlaying(CSound* sound); // 475110 (client: 477d20)


struct SoundSettings {
    int32_t random;
    std::vector<std::string>* tracklist;
    int32_t mus_pos;
    int32_t mus_pos_max;
    int32_t sfx_pos;
    int32_t sfx_pos_max;
    int32_t speech_pos;
    int32_t speech_pos_max;
    int32_t music_allowed;
    int32_t music_enabled;

    SoundSettings(); // 477860 (client: 47b5a0)
    ~SoundSettings(); // 477920 (client: 47b660)

    void Load(SettingsStore& store); // replaces 43d7c4 (client: 43fc28) - reads from settings.conf instead of registry
    void Save(SettingsStore& store); // replaces 43d877 (client: 43fcdb) - writes to settings.conf instead of registry
};

class MusicPlayer {
public:
    static MusicPlayer *Player;
public:
    MusicPlayer(int32_t bufsz); // 45b16d (client: 45ed9d) - reimplemented on SDL3
    ~MusicPlayer(); // 45b321 (client: 45ef51) - reimplemented on SDL3

    void ShutdownStream();

    int GetState(); // 451700 (client: 452da0) - reimplemented on SDL3
    void OnEndTrack(); // 45b5cf (client: 45f1ff) - reimplemented on SDL3
    void UnsetUpdateProc(); // 45a6ee (client: 45e31e)
    void SetVolume(int32_t vol); // 451790 (client: 452e30) - reimplemented on SDL3
    void StartPlayTrack(int32_t track); // 45b6d0 (client: 45f300) - reimplemented on SDL3
    void OpenTrack(int32_t track); // 45ae1d (client: 45ea4d) - reimplemented on SDL3
    void SetPlayList(const std::vector<std::string>& plist); // 45b0ff (client: 45ed2f) - reimplemented on SDL3
    void Play(); // 45b565 (client: 45f195) - reimplemented on SDL3
    void UpdateBufferTime(); // 45cb40 (client: 460710) - reimplemented on SDL3
    void SetUpdateProc(); // 45a6c0 (client: 45e2f0) - reimplemented on SDL3
    void Update(uint32_t tm); // 45a9b3 (client: 45e5e3) - reimplemented on SDL3

    uint32_t GetElapsedSeconds(); // 45cbe0 (client: 4606d0) - reimplemented on SDL3

    void FeedStream();

    int32_t ComputeVolumeFade(int32_t volume, uint32_t tm); // 45a8cc (client: 45e4fc) - reimplemented on SDL3

    int32_t GetPlaylistSize() const { return IntSize(this->playlist); } // 451890 (client: 452d80)
    std::string& GetPlaylistEntry(int32_t idx) { return this->playlist[idx]; } // 451870 (client: 452d60)
    std::vector<std::string>& GetPlaylist() { return this->playlist; } // 4517f0 (client: 452d20)

    void SetPlayNotify(int _notify) { this->play_notify = _notify; } // 451810 (client: 452d40)
    void SetRandom(int random); // 45b655 (client: 45f285) - reimplemented on SDL3

    void SetFadeout(int fade) { this->fadeout_enabled = fade; } // 451830 (client: 452e90)
    int32_t GetCurrentTrackIndex() const { return this->track_ids[this->current_track_id]; } // 451850 (client: 452eb0)

    int32_t GetVolume(); // 451750 (client: 452df0) - reimplemented on SDL3

    void BeginFadeOut(int32_t len, int32_t vol); // 45b408 (client: 45f038) - reimplemented on SDL3

    void QueueTrack(int32_t track); // 45b681 (client: 45f2b1)

    static void MusicUpdaterProc(); // 45a99c (client: 45e5cc)
public:
    int32_t gap_0x4 = 0;
    uint32_t next_update_time = 0;
    uint32_t last_update_time = 0;
    int32_t update_disabled = 1;
    int32_t file_opened = 0;
    int32_t fadeout_enabled = 0;
    int32_t play_mode = 0;
    int32_t track_to_play = 0;
    int32_t random_mode = 1;
    std::vector<uint32_t> track_ids;
    std::vector<std::string> playlist;
    int32_t buffer_size = 0;
    int32_t current_track_id = 0;
    int32_t next_track_id = 0;
    int32_t track_switch_remain_ms = -1;
    int32_t buffer_time = 50;
    int32_t fade_length = 0;
    int32_t fade_to_volume = 0;
    int32_t play_notify = 0;
    int32_t elapsed_time = 0;
    int32_t fade_start_volume = 0;
    int32_t volume_db = 0;
    uint32_t data_begin_pos = 0;
    uint32_t data_length = 0;
    uint32_t bytes_remaining = 0;
    int32_t channels = 2;
    int32_t sample_rate = 22050;
    int32_t bits_per_sample = 16;
    int32_t bytes_per_sec = 88200;
    BinaryFile* file = nullptr;
    uint8_t* samples = nullptr;
    SDL_AudioStream* stream = nullptr;
};

//60d9d0
class SfxBank {
public:
    SfxBank() {}; // 4c87ef (client: 4cd189)
    ~SfxBank() {}; // 4c9480 (client: 4cde10)

    void Load(std::string name); // 4c880e (client: 4cd1a8)
    void Unload(); // 4c926b (client: 4cdbf6)
public:
    SfxSample* select[4];
    SfxSample* attack[4];
    SfxSample* move[4];
    SfxSample* swarm[4];
    SfxSample* retreat;
    SfxSample* pickup;
    SfxSample* defend;
    SfxSample* easy;
    SfxSample* hard;
    SfxSample* dead;
    int32_t select_count;
    int32_t attack_count;
    int32_t move_count;
    int32_t swarm_count;
};
