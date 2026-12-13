#include "DeathDissolve.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace bm::anim {
namespace {

constexpr std::size_t AshSamples = 420;

// Igual que el shader de skinning: la paleta es local a la submalla.
glm::vec3 surfaceVertex(const Animator& pose, std::size_t meshIndex, const SkinnedVertex& vertex) {
    const auto& bones = pose.boneMatrices(meshIndex);
    const glm::vec4 local(vertex.position, 1.0f);
    glm::vec4 skinned(0.0f);
    float totalWeight = 0.0f;
    for (std::size_t i = 0; i < vertex.boneIds.size(); ++i) {
        const auto id = vertex.boneIds[i];
        const float weight = vertex.boneWeights[i];
        if (id < 0 || static_cast<std::size_t>(id) >= bones.size() || weight <= 0.0f) continue;
        skinned += weight * (bones[id] * local);
        totalWeight += weight;
    }
    return glm::vec3(pose.meshTransform(meshIndex) * (totalWeight > 0.0f ? skinned / totalWeight : local));
}

std::uint32_t mixBits(std::uint32_t value) {
    value = (value ^ (value >> 16)) * 0x7feb352du;
    return value ^ (value >> 15);
}

float unit(std::uint32_t value) {
    return static_cast<float>(mixBits(value) >> 8) * (1.0f / 16777216.0f);
}

float cell(const glm::ivec3& p) {
    const glm::uvec3 u(p);
    return unit(u.x * 1597334677u ^ u.y * 3812015801u ^ u.z * 2798796415u);
}

float valueNoise(const glm::vec3& p) {
    const glm::ivec3 i(glm::floor(p));
    const glm::vec3 f = glm::smoothstep(glm::vec3(0.0f), glm::vec3(1.0f), glm::fract(p));
    const auto row = [&](int y, int z) {
        return glm::mix(cell(i + glm::ivec3(0, y, z)), cell(i + glm::ivec3(1, y, z)), f.x);
    };
    return glm::mix(glm::mix(row(0, 0), row(1, 0), f.y), glm::mix(row(0, 1), row(1, 1), f.y), f.z);
}

}

float deathDissolveProgress(double seconds, double duration) {
    if (duration <= 0.0 || seconds < 0.0) return 0.0f;
    if (seconds >= duration) return 1.0f;
    const float t = static_cast<float>(seconds / duration);
    // Unas pocas zonas se desprenden al confirmar la muerte. La erosion fuerte
    // entra cuando el cuerpo ya ha basculado hacia atras.
    const float erosion = 0.22f * glm::smoothstep(0.0f, 0.40f, t) + 0.78f * glm::smoothstep(0.38f, 1.0f, t);
    return glm::mix(0.085f, 1.0f, erosion);
}

float deathDissolveThreshold(const glm::vec3& p) {
    const float grain = 0.52f * valueNoise(p * 7.0f) + 0.24f * valueNoise(p * 27.0f);
    return std::clamp((grain + 0.24f * p.y - 0.16f) / 0.68f, 0.008f, 0.992f);
}

// Equivalente a deathDissolveThreshold: mismo espacio, celdas y umbrales en color y sombra.
const char* const deathDissolveGlsl = R"GLSL(
uniform float uDeathDissolve;
in vec3 vDeathSurface;

float ashCell(ivec3 p) {
    uvec3 u = uvec3(p);
    uint h = u.x * 1597334677u ^ u.y * 3812015801u ^ u.z * 2798796415u;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    return float((h ^ (h >> 15)) >> 8) * (1.0 / 16777216.0);
}

float ashNoise(vec3 p) {
    ivec3 i = ivec3(floor(p));
    vec3 f = smoothstep(vec3(0.0), vec3(1.0), fract(p));
    float a = mix(ashCell(i), ashCell(i + ivec3(1,0,0)), f.x);
    float b = mix(ashCell(i + ivec3(0,1,0)), ashCell(i + ivec3(1,1,0)), f.x);
    float c = mix(ashCell(i + ivec3(0,0,1)), ashCell(i + ivec3(1,0,1)), f.x);
    float d = mix(ashCell(i + ivec3(0,1,1)), ashCell(i + ivec3(1,1,1)), f.x);
    return mix(mix(a, b, f.y), mix(c, d, f.y), f.z);
}

float ashDistance() {
    vec3 p = vDeathSurface;
    float grain = 0.52 * ashNoise(p * 7.0) + 0.24 * ashNoise(p * 27.0);
    return clamp((grain + 0.24 * p.y - 0.16) / 0.68, 0.008, 0.992) - uDeathDissolve;
}
)GLSL";

std::vector<std::vector<glm::vec3>> deathSurfaceCoordinates(const ImportedModel& model, const Animator& pose) {
    std::vector<std::vector<glm::vec3>> coordinates(model.meshes.size());
    float minY = std::numeric_limits<float>::infinity(), maxY = -minY;
    for (std::size_t i = 0; i < model.meshes.size(); ++i) {
        const auto& mesh = model.meshes[i];
        auto& part = coordinates[i];
        part.reserve(mesh.vertices.size());
        for (const auto& vertex : mesh.vertices) {
            const auto p = surfaceVertex(pose, i, vertex);
            part.push_back(p);
            if (mesh.isSkinned()) {
                minY = (std::min)(minY, p.y);
                maxY = (std::max)(maxY, p.y);
            }
        }
    }
    if (!(maxY > minY)) return {};

    const float height = maxY - minY;
    for (auto& part : coordinates)
        for (auto& p : part) p = (p - glm::vec3(0.0f, minY, 0.0f)) / height;
    return coordinates;
}

std::optional<DeathAshPose> DeathAshPose::find(std::shared_ptr<const ImportedModel> model, std::string_view clipName) {
    const auto it = std::ranges::find(model->clips, clipName, &ImportedClip::name);
    if (it == model->clips.end()) return std::nullopt;
    const auto clip = std::make_shared<AnimationClip>(model, static_cast<std::size_t>(it - model->clips.begin()));
    if (clip->durationSeconds() <= 0.0) return std::nullopt;
    return DeathAshPose(std::move(model), clip);
}

DeathAshPose::DeathAshPose(std::shared_ptr<const ImportedModel> model, std::shared_ptr<const AnimationClip> clip)
    : model_(std::move(model)), pose_(std::make_shared<Skeleton>(model_)), duration_(clip->durationSeconds()) {
    pose_.play(std::move(clip), false);
    const auto coordinates = deathSurfaceCoordinates(*model_, pose_);
    if (coordinates.empty()) return;

    struct Triangle {
        std::size_t mesh;
        std::array<std::uint32_t, 3> vertices;
        double cumulativeArea;
    };
    std::vector<Triangle> triangles;
    double area = 0.0;
    for (std::size_t i = 0; i < model_->meshes.size(); ++i) {
        const auto& mesh = model_->meshes[i];
        if (!mesh.isSkinned()) continue;
        const auto& part = coordinates[i];
        for (std::size_t j = 0; j + 2 < mesh.indices.size(); j += 3) {
            const auto [a, b, c] = std::array{mesh.indices[j], mesh.indices[j + 1], mesh.indices[j + 2]};
            const float size = glm::length(glm::cross(part[b] - part[a], part[c] - part[a])) * 0.5f;
            if (size <= 0.0f) continue;
            area += size;
            triangles.push_back({i, {a, b, c}, area});
        }
    }
    if (triangles.empty()) return;

    samples_.reserve(AshSamples);
    batch_.reserve(AshSamples);
    for (std::uint32_t i = 0; i < AshSamples; ++i) {
        // Estratificar por area evita concentrar el efecto en las mallas con mas triangulos.
        const double selection = (i + 0.5) * area / AshSamples;
        const auto& triangle = *std::ranges::lower_bound(triangles, selection, {}, &Triangle::cumulativeArea);
        const float u = std::sqrt(unit(i * 2 + 19)), v = unit(i * 2 + 20);
        const glm::vec3 weights(1.0f - u, u * (1.0f - v), u * v);
        const auto& part = coordinates[triangle.mesh];
        const auto [a, b, c] = triangle.vertices;
        const glm::vec3 p = weights.x * part[a] + weights.y * part[b] + weights.z * part[c];
        samples_.push_back({triangle.mesh, triangle.vertices, weights, deathDissolveThreshold(p)});
    }
    std::ranges::stable_sort(samples_, {}, &Sample::threshold);
}

std::span<const DeathAshPoint> DeathAshPose::detach(double seconds, const glm::mat4& characterModel) {
    batch_.clear();
    const float progress = deathDissolveProgress(seconds, duration_);
    if (next_ == samples_.size() || samples_[next_].threshold > progress) return batch_;

    pose_.setTime(seconds);
    while (next_ < samples_.size() && samples_[next_].threshold <= progress) {
        const auto& sample = samples_[next_++];
        const auto& vertices = model_->meshes[sample.mesh].vertices;
        const auto posed = [&](std::uint32_t index) {
            return surfaceVertex(pose_, sample.mesh, vertices[index]);
        };
        const glm::vec3 a = posed(sample.vertices[0]), b = posed(sample.vertices[1]), c = posed(sample.vertices[2]);
        const glm::mat3 linear(characterModel);
        const glm::vec3 cross = glm::cross(linear * (b - a), linear * (c - a));
        if (glm::dot(cross, cross) <= 1e-14f) continue;  // el propio clip puede colapsar una malla
        const glm::vec3 normal = glm::normalize(cross);
        const auto w = sample.weights;
        const glm::vec3 world(characterModel * glm::vec4(w.x * a + w.y * b + w.z * c, 1.0f));
        batch_.push_back({world + 0.012f * normal, normal});
    }
    return batch_;
}

}
