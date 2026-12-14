#pragma once

#include "Animator.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace bm::anim {

// Reloj compartido por el grabador del replay y el render.
float deathDissolveProgress(double seconds, double duration);
float deathDissolveThreshold(const glm::vec3& surfaceCoordinate);
extern const char* const deathDissolveGlsl;

// Coordenadas continuas entre submallas, tomadas de la primera pose del clip.
std::vector<std::vector<glm::vec3>> deathSurfaceCoordinates(const ImportedModel& model, const Animator& pose);

struct DeathAshPoint {
    glm::vec3 position;
    glm::vec3 normal;
};

class DeathAshPose {
public:
    static std::optional<DeathAshPose> find(std::shared_ptr<const ImportedModel> model, std::string_view clipName);
    double durationSeconds() const { return duration_; }
    // Durante la grabacion, cada muestra se desprende una vez al cruzar su umbral.
    std::span<const DeathAshPoint> detach(double seconds, const glm::mat4& characterModel);

private:
    struct Sample {
        std::size_t mesh;
        std::array<std::uint32_t, 3> vertices;
        glm::vec3 weights;
        float threshold;
    };

    DeathAshPose(std::shared_ptr<const ImportedModel> model, std::shared_ptr<const AnimationClip> clip);

    std::shared_ptr<const ImportedModel> model_;
    Animator pose_;
    double duration_;
    std::vector<Sample> samples_;
    std::size_t next_ = 0;
    std::vector<DeathAshPoint> batch_;
};

}
