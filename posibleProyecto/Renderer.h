#pragma once

#include <cmath>
#include "Mesh.h"
#include "MeshLibrary.h"
#include "MaterialLibrary.h"

struct Light {
    glm::vec3 pos;
    float radius;

    glm::vec3 color;
    float intensity;
};

static_assert(sizeof(Light) == 32,
    "Light debe ser 2 vec4 contiguos");

struct SceneLight {
    Light light;
    bool castsShadow = false;
};

constexpr int MAX_LIGHTS = 16;

struct RenderBatch {
    MaterialId material = INVALID_MATERIAL_ID;
    std::vector<InstanceData> instances;
    // Solo se rellena si alguna instancia se excluye de una o de todas las luces.
    std::vector<int> shadowExclusions;
};

class Renderer {
public:
    Renderer();

    void init(GLuint program);
    void submit(MeshId id, MaterialId matId, const glm::mat4& model, const glm::vec4& color,
        int kind = 0, bool castsShadow = true, int ignoredShadowLight = -1);
    // se puede llamar una vez por vista: no vacia nada; clearFrame cuando ya se han pintado todas
    void drawLighting(const MeshLibrary& lib, const MaterialLibrary& matLib, const glm::mat4& viewProj,
        const glm::vec3& cameraPosition,
        const glm::vec3& cameraRight = glm::vec3(1.0f, 0.0f, 0.0f),
        const glm::vec3& cameraUp = glm::vec3(0.0f, 1.0f, 0.0f)) const;
    void clearFrame();
    void drawShadowGeometry(const MeshLibrary& lib, const MaterialLibrary& matLib,
        int lightIndex, GLint alphaMaskLocation) const;

    void submitLights(std::vector<SceneLight>& lights, const float time);
    // Devuelve el indice de la luz en el frame, o -1 si se ha descartado.
    int submitLight(const Light& light, bool castsShadow = true);
    const std::vector<SceneLight>& getLights() const { return w_lights; }

    void applyLights(GLuint program) const;
private:
    std::vector<SceneLight> w_lights;
    std::vector<std::vector<RenderBatch>> w_batches;

    GLuint w_program = 0;

    GLint w_locViewProj = -1;
    GLint w_locCamPos = -1;
    GLint w_locCamRight = -1;
    GLint w_locCamUp = -1;

    GLint m_locAlbedoColor = -1;
    GLint m_locEmissive = -1;
    GLint m_locRoughness = -1;
    GLint m_locMetallic = -1;
    GLint m_locOpacity = -1;
    GLint m_locAlphaMask = -1;
};
