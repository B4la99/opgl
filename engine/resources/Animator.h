#pragma once

#include "resources/Model.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <vector>

// Pose = lokale Transformation jedes Gelenks
struct Pose {
    std::vector<glm::vec3> translation;
    std::vector<glm::quat> rotation;
    std::vector<glm::vec3> scale;
};

Pose bindPose(const ModelData& model);

// Ueberschreibt in `pose` alle Werte, die der Clip zum Zeitpunkt `time` animiert
void sampleClip(const AnimClip& clip, float time, Pose& pose);

Pose blendPoses(const Pose& a, const Pose& b, float weight);  // weight 0 = a, 1 = b

// Gelenk-Matrizen fuer den Skinning-Shader: global(Gelenk) * inverseBind
void computeJointMatrices(const ModelData& model, const Pose& pose, std::vector<glm::mat4>& out);

// Spielt Clips ab und blendet weich zwischen ihnen.
class AnimPlayer {
public:
    explicit AnimPlayer(const ModelData* model = nullptr) : model_(model) {}

    void setModel(const ModelData* model) { model_ = model; }

    // Wechselt zum Clip; tut nichts, wenn er schon laeuft (ausser `restart`). `loop` = false: bleibt am Ende stehen.
    void play(int clip, bool loop, float fadeSeconds = 0.15f, bool restart = false);
    void update(float dt, float speed = 1.0f);

    int current() const { return clip_; }
    float time() const { return time_; }
    bool finished() const;

    const std::vector<glm::mat4>& matrices() const { return matrices_; }

private:
    const ModelData* model_ = nullptr;
    int clip_ = -1;
    float time_ = 0.0f;
    bool loop_ = true;

    int prevClip_ = -1;
    float prevTime_ = 0.0f;
    bool prevLoop_ = true;
    float fade_ = 0.0f;       // Restzeit des Uebergangs
    float fadeTotal_ = 0.0f;

    std::vector<glm::mat4> matrices_;
};
