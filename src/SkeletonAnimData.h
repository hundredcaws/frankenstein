#pragma once

#include "GameTypes.h"
#include "ProceduralMeshes.h"
#include <array>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace fk {

constexpr uint32_t SKEL_BONE_COUNT = 12;

struct SkelBoneKey {
    glm::vec3 pos;
    glm::quat rot; // (w, x, y, z)
};

struct SkelAnimClip {
    const char* name;
    float duration;
    float fps;
    uint32_t frameCount;
    bool looping;
    const SkelBoneKey* keys; // frame-major
};

void populateSkeletonMeshes(ProceduralMeshSet& set);

extern const SkelAnimClip SKEL_ANIM_HIT;
extern const SkelAnimClip SKEL_ANIM_IDLE;
extern const SkelAnimClip SKEL_ANIM_WALK;

extern const SkelAnimClip* const SKEL_ALL_CLIPS[3];
constexpr size_t SKEL_CLIP_COUNT = 3;

inline const SkelAnimClip* findSkeletonClip(const char* name) {
    for (size_t i = 0; i < SKEL_CLIP_COUNT; ++i) {
        if (SKEL_ALL_CLIPS[i] && std::strcmp(SKEL_ALL_CLIPS[i]->name, name) == 0)
            return SKEL_ALL_CLIPS[i];
    }
    return SKEL_ALL_CLIPS[0];
}

inline void sampleSkeletonClip(
    const SkelAnimClip& clip,
    float normalizedTime,
    std::array<SkelBoneKey, SKEL_BONE_COUNT>& outPose)
{
    if (clip.frameCount == 0 || !clip.keys) return;
    if (clip.frameCount == 1) {
        for (uint32_t b = 0; b < SKEL_BONE_COUNT; ++b) outPose[b] = clip.keys[b];
        return;
    }
    float t = clip.looping
        ? (normalizedTime - std::floor(normalizedTime))
        : glm::clamp(normalizedTime, 0.0f, 1.0f);
    float fPos = clip.looping
        ? (t * static_cast<float>(clip.frameCount))
        : (t * static_cast<float>(clip.frameCount - 1));
    uint32_t f0 = static_cast<uint32_t>(std::floor(fPos));
    float alpha = fPos - static_cast<float>(f0);
    uint32_t f1;
    if (clip.looping) {
        f0 %= clip.frameCount;
        f1 = (f0 + 1) % clip.frameCount;
    } else {
        f0 = std::min(f0, clip.frameCount - 1);
        f1 = std::min(f0 + 1, clip.frameCount - 1);
    }
    const SkelBoneKey* r0 = clip.keys + f0 * SKEL_BONE_COUNT;
    const SkelBoneKey* r1 = clip.keys + f1 * SKEL_BONE_COUNT;
    for (uint32_t b = 0; b < SKEL_BONE_COUNT; ++b) {
        glm::quat q0 = r0[b].rot, q1 = r1[b].rot;
        if (glm::dot(q0, q1) < 0.0f) q1 = -q1;
        outPose[b].pos = glm::mix(r0[b].pos, r1[b].pos, alpha);
        outPose[b].rot = glm::normalize(glm::slerp(q0, q1, alpha));
    }
}

inline void blendSkeletonPoses(
    const std::array<SkelBoneKey, SKEL_BONE_COUNT>& a,
    const std::array<SkelBoneKey, SKEL_BONE_COUNT>& b,
    float weight,
    std::array<SkelBoneKey, SKEL_BONE_COUNT>& outPose)
{
    weight = glm::clamp(weight, 0.0f, 1.0f);
    for (uint32_t i = 0; i < SKEL_BONE_COUNT; ++i) {
        glm::quat qa = a[i].rot, qb = b[i].rot;
        if (glm::dot(qa, qb) < 0.0f) qb = -qb;
        outPose[i].pos = glm::mix(a[i].pos, b[i].pos, weight);
        outPose[i].rot = glm::normalize(glm::slerp(qa, qb, weight));
    }
}

inline glm::mat4 skelBoneMatrix(const SkelBoneKey& k) {
    return glm::translate(glm::mat4(1.0f), k.pos) * glm::mat4_cast(glm::normalize(k.rot));
}

} // namespace fk
