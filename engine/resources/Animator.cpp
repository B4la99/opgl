#include "resources/Animator.h"

#include <algorithm>
#include <cmath>

Pose bindPose(const ModelData& model) {
    Pose p;
    for (const JointInfo& j : model.joints) {
        p.translation.push_back(j.translation);
        p.rotation.push_back(j.rotation);
        p.scale.push_back(j.scale);
    }
    return p;
}

namespace {

// Findet Segment [i, i+1] und Anteil t fuer `time`
void findSegment(const std::vector<float>& times, float time, size_t& i, float& t) {
    if (times.size() == 1 || time <= times.front()) {
        i = 0;
        t = 0.0f;
        return;
    }
    if (time >= times.back()) {
        i = times.size() - 1;
        t = 0.0f;
        return;
    }
    const auto it = std::upper_bound(times.begin(), times.end(), time);
    i = static_cast<size_t>(it - times.begin()) - 1;
    const float span = times[i + 1] - times[i];
    t = span > 1e-8f ? (time - times[i]) / span : 0.0f;
}

}  // namespace

void sampleClip(const AnimClip& clip, float time, Pose& pose) {
    for (const AnimChannel& ch : clip.channels) {
        if (ch.joint < 0 || static_cast<size_t>(ch.joint) >= pose.translation.size()) continue;

        size_t i = 0;
        float t = 0.0f;
        findSegment(ch.times, time, i, t);
        const size_t j = std::min(i + 1, ch.values.size() - 1);
        if (ch.step) t = 0.0f;

        const glm::vec4& a = ch.values[i];
        const glm::vec4& b = ch.values[j];
        switch (ch.path) {
            case AnimChannel::Path::Translation:
                pose.translation[static_cast<size_t>(ch.joint)] = glm::mix(glm::vec3(a), glm::vec3(b), t);
                break;
            case AnimChannel::Path::Scale:
                pose.scale[static_cast<size_t>(ch.joint)] = glm::mix(glm::vec3(a), glm::vec3(b), t);
                break;
            case AnimChannel::Path::Rotation: {
                const glm::quat qa(a.w, a.x, a.y, a.z);
                glm::quat qb(b.w, b.x, b.y, b.z);
                if (glm::dot(qa, qb) < 0.0f) qb = -qb;  // kuerzester Weg
                pose.rotation[static_cast<size_t>(ch.joint)] = glm::normalize(glm::slerp(qa, qb, t));
                break;
            }
        }
    }
}

Pose blendPoses(const Pose& a, const Pose& b, float w) {
    Pose r = a;
    for (size_t i = 0; i < a.translation.size() && i < b.translation.size(); ++i) {
        r.translation[i] = glm::mix(a.translation[i], b.translation[i], w);
        r.scale[i] = glm::mix(a.scale[i], b.scale[i], w);
        glm::quat qb = b.rotation[i];
        if (glm::dot(a.rotation[i], qb) < 0.0f) qb = -qb;
        r.rotation[i] = glm::normalize(glm::slerp(a.rotation[i], qb, w));
    }
    return r;
}

void computeJointMatrices(const ModelData& model, const Pose& pose, std::vector<glm::mat4>& out) {
    const size_t n = model.joints.size();
    std::vector<glm::mat4> global(n);
    out.resize(n);
    // Eltern stehen im glTF nicht zwingend vor den Kindern: bei Bedarf rekursiv
    std::vector<char> done(n, 0);
    for (size_t start = 0; start < n; ++start) {
        // Kette nach oben sammeln
        std::vector<size_t> chain;
        for (int k = static_cast<int>(start); k >= 0 && !done[static_cast<size_t>(k)]; k = model.joints[static_cast<size_t>(k)].parent)
            chain.push_back(static_cast<size_t>(k));
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            const size_t k = *it;
            const JointInfo& j = model.joints[k];
            const glm::mat4 local = glm::translate(glm::mat4(1.0f), pose.translation[k]) *
                                    glm::mat4_cast(pose.rotation[k]) * glm::scale(glm::mat4(1.0f), pose.scale[k]);
            global[k] = (j.parent < 0 ? j.rootParent : global[static_cast<size_t>(j.parent)]) * local;
            done[k] = 1;
        }
    }
    for (size_t k = 0; k < n; ++k) out[k] = global[k] * model.joints[k].inverseBind;
}

// ---- AnimPlayer --------------------------------------------------------------------------
void AnimPlayer::play(int clip, bool loop, float fadeSeconds, bool restart) {
    if (clip == clip_ && !restart) return;
    prevClip_ = clip_;
    prevTime_ = time_;
    prevLoop_ = loop_;
    fadeTotal_ = prevClip_ >= 0 ? fadeSeconds : 0.0f;
    fade_ = fadeTotal_;
    clip_ = clip;
    time_ = 0.0f;
    loop_ = loop;
}

bool AnimPlayer::finished() const {
    if (!model_ || clip_ < 0 || loop_) return false;
    return time_ >= model_->clips[static_cast<size_t>(clip_)].duration;
}

void AnimPlayer::update(float dt, float speed) {
    if (!model_ || !model_->skinned()) return;

    auto advance = [&](int clip, float& time, bool loop) {
        if (clip < 0) return;
        const float dur = model_->clips[static_cast<size_t>(clip)].duration;
        time += dt * speed;
        if (loop && dur > 1e-6f)
            time = std::fmod(time, dur);
        else
            time = std::min(time, dur);
    };
    advance(clip_, time_, loop_);
    if (fade_ > 0.0f) {
        advance(prevClip_, prevTime_, prevLoop_);
        fade_ = std::max(0.0f, fade_ - dt);
    }

    Pose pose = bindPose(*model_);
    if (clip_ >= 0) {
        Pose cur = pose;
        sampleClip(model_->clips[static_cast<size_t>(clip_)], time_, cur);
        if (fade_ > 0.0f && prevClip_ >= 0 && fadeTotal_ > 1e-6f) {
            Pose prev = pose;
            sampleClip(model_->clips[static_cast<size_t>(prevClip_)], prevTime_, prev);
            pose = blendPoses(prev, cur, 1.0f - fade_ / fadeTotal_);
        } else {
            pose = std::move(cur);
        }
    }
    computeJointMatrices(*model_, pose, matrices_);
}
