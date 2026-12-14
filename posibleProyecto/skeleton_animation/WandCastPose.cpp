#include "WandCastPose.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace bm::anim {
namespace {

struct WandAnchor {
    std::uint32_t node;
    glm::vec3 tip;
    glm::vec3 grip;
};

std::optional<WandAnchor> skinnedAnchor(const ImportedModel& model, std::uint32_t wandNode) {
    std::vector<glm::vec3> points;
    std::optional<std::uint32_t> hand;
    for (const auto& mesh : model.meshes) {
        if (mesh.attachedNode != wandNode) continue;
        if (mesh.bones.size() != 1) return std::nullopt;
        const auto& bone = mesh.bones.front();
        if (hand && *hand != bone.nodeIndex) return std::nullopt;
        hand = bone.nodeIndex;
        for (const auto& vertex : mesh.vertices) {
            if (vertex.boneIds.front() != 0 || vertex.boneWeights.front() != 1.0f) return std::nullopt;
            // El renderer aplica meshBind * inverse(meshBind) * manoAnimada * offset.
            points.emplace_back(bone.offsetMatrix * glm::vec4(vertex.position, 1.0f));
        }
    }
    if (!hand || points.empty()) return std::nullopt;

    // El origen del hueso queda junto a la empunadura. Los dos extremos
    // determinan el eje aunque el exportador haya girado la geometria.
    const auto farthestFrom = [&](const glm::vec3& origin) {
        return *std::ranges::max_element(points, {}, [&](const glm::vec3& point) {
            const auto offset = point - origin;
            return glm::dot(offset, offset);
        });
    };
    const auto far = farthestFrom(glm::vec3(0.0f));
    const auto span = far - farthestFrom(far);
    const float length = glm::length(span);
    if (!(length > 0.0f) || !std::isfinite(length)) return std::nullopt;
    const auto axis = span / length;
    const auto [low, high] = std::ranges::minmax_element(points, {}, [&](const auto& point) {
        return glm::dot(point, axis);
    });
    const float bottom = glm::dot(*low, axis), top = glm::dot(*high, axis);
    const float capWidth = (top - bottom) * 0.005f;
    const auto capCenter = [&](float limit) {
        const float infinity = std::numeric_limits<float>::infinity();
        glm::vec3 min(infinity), max(-infinity);
        for (const auto& point : points) {
            if (std::abs(glm::dot(point, axis) - limit) > capWidth) continue;
            min = glm::min(min, point);
            max = glm::max(max, point);
        }
        const auto center = (min + max) * 0.5f;
        return center + (limit - glm::dot(center, axis)) * axis;
    };
    return WandAnchor{*hand, capCenter(top), capCenter(bottom)};
}

std::vector<std::size_t> parentChain(const ImportedModel& model, std::uint32_t anchor) {
    std::vector<std::size_t> chain;
    for (int node = static_cast<int>(anchor); node >= 0; node = model.nodes.at(node).parentIndex)
        chain.push_back(static_cast<std::size_t>(node));
    std::ranges::reverse(chain);
    return chain;
}

}

WandCastPose::WandCastPose(AnimationClip clip, std::vector<std::size_t> chain, glm::vec3 tip, glm::vec3 grip)
    : clip_(std::move(clip)), chain_(std::move(chain)), tip_(tip), grip_(grip) {}

std::optional<WandCastPose> WandCastPose::find(std::shared_ptr<const ImportedModel> model,
                                             std::string_view clipName) {
    const auto clip = std::ranges::find(model->clips, clipName, &ImportedClip::name);
    if (clip == model->clips.end()) return std::nullopt;

    const auto wand = std::ranges::find_if(model->meshes, [&](const ImportedMesh& mesh) {
        return model->nodes.at(mesh.attachedNode).name.starts_with("Varita_");
    });
    if (wand == model->meshes.end()) return std::nullopt;

    const auto wandNode = wand->attachedNode;
    const auto clipIndex = static_cast<std::size_t>(clip - model->clips.begin());
    if (wand->isSkinned()) {
        const auto anchor = skinnedAnchor(*model, wandNode);
        if (!anchor) return std::nullopt;
        return WandCastPose(AnimationClip(model, clipIndex), parentChain(*model, anchor->node),
            anchor->tip, anchor->grip);
    }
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

    return WandCastPose(AnimationClip(model, clipIndex), parentChain(*model, wandNode), capCenter(minZ), capCenter(maxZ));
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
