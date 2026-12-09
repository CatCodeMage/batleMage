#pragma once

#include "AnimationClip.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace bm::anim {

struct WandTipPose {
    glm::vec3 position;
    glm::vec3 direction;
};

// Evalua solo los antepasados de la malla rigida, con el mismo clip que Animator.
class WandCastPose {
public:
    static std::optional<WandCastPose> find(std::shared_ptr<const ImportedModel> model,
                                         std::string_view clipName);
    WandTipPose sample(double seconds, const glm::mat4& characterModel) const;
    double durationSeconds() const { return clip_.durationSeconds(); }

private:
    WandCastPose(AnimationClip clip, std::vector<std::size_t> chain, glm::vec3 tip, glm::vec3 grip);

    AnimationClip clip_;
    std::vector<std::size_t> chain_;
    glm::vec3 tip_;
    glm::vec3 grip_;
};

}
