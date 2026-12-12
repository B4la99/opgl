#include "audio/Audio.h"

#include "core/Log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

extern "C" {
// stb_vorbis (third_party/stb_vorbis.c, STB_VORBIS_NO_STDIO)
int stb_vorbis_decode_memory(const unsigned char* mem, int len, int* channels, int* sample_rate, short** output);
}

namespace {

// Beliebige Interleaved-Floats -> Stereo @ 48 kHz (lineare Interpolation)
std::shared_ptr<SoundData> toStereo48k(const std::vector<float>& in, int channels, int rate) {
    if (channels < 1 || rate < 1 || in.empty()) return nullptr;
    const size_t frames = in.size() / static_cast<size_t>(channels);
    auto out = std::make_shared<SoundData>();
    const double ratio = static_cast<double>(rate) / Mixer::kRate;
    const size_t outFrames = static_cast<size_t>(static_cast<double>(frames) / ratio);
    out->samples.resize(outFrames * 2);
    auto at = [&](size_t f, int c) { return in[std::min(f, frames - 1) * static_cast<size_t>(channels) + static_cast<size_t>(std::min(c, channels - 1))]; };
    for (size_t i = 0; i < outFrames; ++i) {
        const double p = static_cast<double>(i) * ratio;
        const size_t i0 = static_cast<size_t>(p);
        const float f = static_cast<float>(p - static_cast<double>(i0));
        for (int c = 0; c < 2; ++c) out->samples[i * 2 + static_cast<size_t>(c)] = at(i0, c) * (1.0f - f) + at(i0 + 1, c) * f;
    }
    return out;
}

}  // namespace

std::shared_ptr<SoundData> Audio::decode(const AssetFiles& assets, const std::string& name, std::string& error) {
    std::vector<uint8_t> bytes;
    for (const char* ext : {".ogg", ".wav"}) {
        if (!assets.readBytes("sounds/" + name + ext, bytes)) continue;
        std::vector<float> f;
        int channels = 0, rate = 0;
        if (std::strcmp(ext, ".ogg") == 0) {
            short* pcm = nullptr;
            const int n = stb_vorbis_decode_memory(bytes.data(), static_cast<int>(bytes.size()), &channels, &rate, &pcm);
            if (n <= 0 || !pcm) {
                error = "sounds/" + name + ".ogg: kein gueltiges Ogg Vorbis";
                return nullptr;
            }
            f.resize(static_cast<size_t>(n) * static_cast<size_t>(channels));
            for (size_t i = 0; i < f.size(); ++i) f[i] = static_cast<float>(pcm[i]) / 32768.0f;
            std::free(pcm);
        } else {
            SDL_IOStream* io = SDL_IOFromConstMem(bytes.data(), bytes.size());
            SDL_AudioSpec spec;
            Uint8* buf = nullptr;
            Uint32 len = 0;
            if (!io || !SDL_LoadWAV_IO(io, true, &spec, &buf, &len)) {
                error = "sounds/" + name + ".wav: " + SDL_GetError();
                return nullptr;
            }
            channels = spec.channels;
            rate = spec.freq;
            const int bps = static_cast<int>(SDL_AUDIO_BITSIZE(spec.format) / 8);
            const size_t n = len / static_cast<size_t>(bps);
            f.resize(n);
            for (size_t i = 0; i < n; ++i) {
                const Uint8* p = buf + i * static_cast<size_t>(bps);
                switch (spec.format) {
                    case SDL_AUDIO_U8: f[i] = (static_cast<float>(p[0]) - 128.0f) / 128.0f; break;
                    case SDL_AUDIO_S16LE: { int16_t v; std::memcpy(&v, p, 2); f[i] = static_cast<float>(v) / 32768.0f; break; }
                    case SDL_AUDIO_S32LE: { int32_t v; std::memcpy(&v, p, 4); f[i] = static_cast<float>(v) / 2147483648.0f; break; }
                    case SDL_AUDIO_F32LE: std::memcpy(&f[i], p, 4); break;
                    default: f[i] = 0.0f; break;
                }
            }
            SDL_free(buf);
        }
        auto s = toStereo48k(f, channels, rate);
        if (!s) error = "sounds/" + name + ext + ": leer oder unbekanntes Format";
        return s;
    }
    error = "sounds/" + name + ".wav/.ogg nicht gefunden";
    return nullptr;
}

Audio::Audio(const AssetFiles& assets) : assets_(assets) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        LOG_WARN("Audio nicht verfuegbar: %s", SDL_GetError());
        return;
    }
    SDL_AudioSpec spec;
    spec.format = SDL_AUDIO_F32;
    spec.channels = 2;
    spec.freq = Mixer::kRate;
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Audio::callback, this);
    if (!stream_) {
        LOG_WARN("Kein Audio-Ausgabegeraet: %s (alles stumm)", SDL_GetError());
        return;
    }
    SDL_ResumeAudioStreamDevice(stream_);
}

Audio::~Audio() {
    if (stream_) SDL_DestroyAudioStream(stream_);  // beendet den Callback, bevor das Objekt verschwindet
}

void Audio::callback(void* user, SDL_AudioStream* stream, int additional, int) {
    Audio* a = static_cast<Audio*>(user);
    std::vector<float> buf(static_cast<size_t>(additional) / sizeof(float));
    {
        std::lock_guard<std::mutex> lock(a->mutex_);
        a->mixer_.render(buf.data(), static_cast<int>(buf.size() / 2));
    }
    SDL_PutAudioStreamData(stream, buf.data(), static_cast<int>(buf.size() * sizeof(float)));
}

std::shared_ptr<const SoundData> Audio::get(const std::string& name) {
    auto it = cache_.find(name);
    if (it != cache_.end()) return it->second;
    std::string err;
    auto s = decode(assets_, name, err);
    if (!s) LOG_WARN("%s", err.c_str());
    cache_[name] = s;
    return s;
}

int Audio::play(const std::string& sound, float volume, float pitch) {
    auto s = get(sound);
    if (!s) return 0;
    VoiceParams p;
    p.volume = volume;
    p.pitch = pitch;
    std::lock_guard<std::mutex> lock(mutex_);
    return mixer_.play(s, p);
}

int Audio::play3d(const std::string& sound, const glm::vec3& position, float volume, float pitch, float maxDistance) {
    auto s = get(sound);
    if (!s) return 0;
    VoiceParams p;
    p.volume = volume;
    p.pitch = pitch;
    p.spatial = true;
    p.position = position;
    p.maxDistance = maxDistance;
    std::lock_guard<std::mutex> lock(mutex_);
    return mixer_.play(s, p);
}

int Audio::music(const std::string& sound, float volume, bool loop) {
    auto s = get(sound);
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.stopBus(1);
    musicHandle_ = 0;
    if (!s) return 0;
    VoiceParams p;
    p.volume = volume;
    p.loop = loop;
    p.bus = 1;
    musicHandle_ = mixer_.play(s, p);
    return musicHandle_;
}

void Audio::stop(int handle) {
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.stop(handle);
}
void Audio::stopMusic() {
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.stopBus(1);
}
void Audio::stopAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.stopAll();
}
bool Audio::playing(int handle) {
    std::lock_guard<std::mutex> lock(mutex_);
    return mixer_.playing(handle);
}
void Audio::setListener(const glm::vec3& pos, const glm::vec3& forward, const glm::vec3& up) {
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.setListener(pos, forward, up);
}
void Audio::setMasterVolume(float v) {
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.master = v;
}
void Audio::setSfxVolume(float v) {
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.busVolume[0] = v;
}
void Audio::setMusicVolume(float v) {
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.busVolume[1] = v;
}
void Audio::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
}
