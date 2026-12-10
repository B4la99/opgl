#pragma once
// Sound und Musik aus den Packs (sounds/<name>.wav oder .ogg). Oeffnet das Standard-Ausgabegeraet;
// gibt es keins, bleibt alles stumm (kein Fehler, ok() = false).
//
//   Audio audio(app.assets());
//   audio.play("shot");                          // 2D
//   audio.play3d("hit", {x, y, z});              // Position im Raum, mit Kamera als Hoerer
//   audio.setListener(cam.pos, forward, up);
//   audio.music("theme");                        // Schleife, ersetzt die laufende Musik

#include "audio/Mixer.h"
#include "resources/AssetFiles.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>

struct SDL_AudioStream;

class Audio {
public:
    explicit Audio(const AssetFiles& assets);
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool ok() const { return stream_ != nullptr; }

    int play(const std::string& sound, float volume = 1.0f, float pitch = 1.0f);
    int play3d(const std::string& sound, const glm::vec3& position, float volume = 1.0f, float pitch = 1.0f, float maxDistance = 40.0f);
    int music(const std::string& sound, float volume = 1.0f, bool loop = true);
    void stop(int handle);
    void stopMusic();
    void stopAll();
    bool playing(int handle);
    void setListener(const glm::vec3& pos, const glm::vec3& forward, const glm::vec3& up = glm::vec3(0, 1, 0));

    void setMasterVolume(float v);
    void setSfxVolume(float v);
    void setMusicVolume(float v);

    void clear();  // Zwischenspeicher leeren (nach Aenderungen an Packs)

    // Datei laden und auf 48 kHz Stereo bringen (auch ohne Geraet nutzbar, z.B. in Tests). nullptr bei Fehler.
    static std::shared_ptr<SoundData> decode(const AssetFiles& assets, const std::string& name, std::string& error);

private:
    std::shared_ptr<const SoundData> get(const std::string& name);
    static void callback(void* user, SDL_AudioStream* stream, int additional, int total);

    const AssetFiles& assets_;
    SDL_AudioStream* stream_ = nullptr;
    std::mutex mutex_;
    Mixer mixer_;
    std::map<std::string, std::shared_ptr<SoundData>> cache_;
    int musicHandle_ = 0;
};
