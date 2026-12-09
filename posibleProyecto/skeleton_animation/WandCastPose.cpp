#include "WandCastPose.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace bm::anim {

WandCastPose::WandCastPose(AnimationClip clip, std::vector<std::size_t> chain, glm::vec3 tip, glm::vec3 grip)
    : clip_(std::move(clip)), chain_(std::move(chain)), tip_(tip), grip_(grip) {}

std::optional<WandCastPose> WandCastPose::find(std::shared_ptr<const ImportedModel> model,
                                             std::string_view clipName) {
    const auto clip = std::ranges::find(model->clips, clipName, &ImportedClip::name);
    if (clip == model->clips.end()) return std::nullopt;

    const auto wand = std::ranges::find_if(model->meshes, [&](const ImportedMesh& mesh) {
        return !mesh.isSkinned() && model->nodes.at(mesh.attachedNode).name.starts_with("Varita_");
    });
    if (wand == model->meshes.end()) return std::nullopt;

    const auto wandNode = wand->attachedNode;
    const float infinity = std::numeric_limits<float>::infinity();
    float minZ = infinity;
    float maxZ = -infinity;
    for (const auto& mesh : model->meshes) {
        if (mesh.attachedNode != wandNode || mesh.isSkinned()) continue;
        for (const auto& vertex : mesh.vertices) {
            minZ = (std::min)(minZ, vertex.position.z);
            maxZ = (std::max)(maxZ, vertex.position.z);
        }
    }
    if (minZ >= maxZ) return std::nullopt;

    // Los GLB exportan la punta hacia -Z local. Usar el centro transversal
    // de cada extremo evita elegir un vertice lateral o el origen de la malla.
    const float capWidth = (maxZ - minZ) * 0.005f;
    const auto capCenter = [&](float z) {
        glm::vec2 minXY(infinity), maxXY(-infinity);
        for (const auto& mesh : model->meshes) {
            if (mesh.attachedNode != wandNode || mesh.isSkinned()) continue;
            for (const auto& vertex : mesh.vertices) {
                if (std::abs(vertex.position.z - z) > capWidth) continue;
                minXY = glm::min(minXY, glm::vec2(vertex.position));
                maxXY = glm::max(maxXY, glm::vec2(vertex.position));
            }
        }
        return glm::vec3((minXY + maxXY) * 0.5f, z);
    };

    std::vector<std::size_t> chain;
    for (int node = static_cast<int>(wandNode); node >= 0; node = model->nodes.at(node).parentIndex)
        chain.push_back(static_cast<std::size_t>(node));
    std::ranges::reverse(chain);
    return WandCastPose(AnimationClip(model, static_cast<std::size_t>(clip - model->clips.begin())),
        std::move(chain), capCenter(minZ), capCenter(maxZ));
}

WandTipPose WandCastPose::sample(double seconds, const glm::mat4& characterModel) const {
    glm::mat4 wandTransform = clip_.sampleLocal(chain_.front(), seconds, false);
    for (std::size_t i = 1; i < chain_.size(); ++i)
        wandTransform *= clip_.sampleLocal(chain_[i], seconds, false);

    const glm::mat4 model = characterModel * wandTransform;
    const glm::vec3 position = glm::vec3(model * glm::vec4(tip_, 1.0f));
    const glm::vec3 direction = glm::normalize(glm::mat3(model) * (tip_ - grip_));
    return { position, direction };
}

}
