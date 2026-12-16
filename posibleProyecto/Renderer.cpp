#include "Renderer.h"

#include <array>

namespace {
constexpr GLint ALBEDO_TEXTURE_UNIT = 0;
constexpr int NO_SHADOW_EXCLUSION = -1;
constexpr int EXCLUDE_FROM_ALL_SHADOWS = -2;
}

Renderer::Renderer() {
    w_locViewProj = -1;
    m_locAlbedoColor = m_locEmissive = m_locRoughness = m_locMetallic = m_locOpacity = -1;
}

void Renderer::init(GLuint program) {
    w_program = program;
    w_locViewProj = glGetUniformLocation(program, "uViewProj");
    w_locCamPos = glGetUniformLocation(program, "uCamPos");
    w_locCamRight = glGetUniformLocation(program, "uCamRight");
    w_locCamUp = glGetUniformLocation(program, "uCamUp");
    glUniform1i(glGetUniformLocation(program, "uAlbedo"), ALBEDO_TEXTURE_UNIT);

    m_locAlbedoColor = glGetUniformLocation(w_program, "uAlbedoColor");
    m_locEmissive = glGetUniformLocation(w_program, "uEmissive");
    m_locRoughness = glGetUniformLocation(w_program, "uRoughness");
    m_locMetallic = glGetUniformLocation(w_program, "uMetallic");
    m_locOpacity = glGetUniformLocation(w_program, "uOpacity");
    m_locAlphaMask = glGetUniformLocation(w_program, "uAlphaMask");
}

void Renderer::submitLights(std::vector<SceneLight>& lights, const float time) {
    if (lights.empty()) return;
    lights[0].light.pos = glm::vec3(3.0f * cos(time), 3.0f, 3.0f * sin(time));    // UPDATE
    for (const SceneLight& l : lights) this->submitLight(l.light, l.castsShadow);
}

int Renderer::submitLight(const Light& light, bool castsShadow) {
    if (w_lights.size() >= MAX_LIGHTS) return -1;     // de momento se ignoran las que sobran
    const int lightIndex = static_cast<int>(w_lights.size());
    w_lights.push_back({ light, castsShadow });
    return lightIndex;
}
 
void Renderer::submit(MeshId id, MaterialId matId, const glm::mat4& model, const glm::vec4& color,
    int kind, bool castsShadow, int ignoredShadowLight) {
    assert(id != INVALID_MESH);
    assert(matId != INVALID_MATERIAL_ID);
    if (id >= w_batches.size()) {
        w_batches.resize(id + 1);
    }
    auto& batches = w_batches[id];

    auto it = std::find_if(batches.begin(), batches.end(), [matId](const RenderBatch& batch) { return batch.material == matId; });

    if (it == batches.end()) {
        batches.push_back({ matId, {}, {} });
        it = std::prev(batches.end());
    }

    // Los billboards se orientan hacia la camara en la pasada de color.
    const int excludedLight = (!castsShadow || model[0][3] > 0.5f)
        ? EXCLUDE_FROM_ALL_SHADOWS : ignoredShadowLight;
    if (excludedLight != NO_SHADOW_EXCLUSION && it->shadowExclusions.empty())
        it->shadowExclusions.resize(it->instances.size(), NO_SHADOW_EXCLUSION);
    if (excludedLight != NO_SHADOW_EXCLUSION || !it->shadowExclusions.empty())
        it->shadowExclusions.push_back(excludedLight);

    it->instances.push_back({ model, color, (float)kind });
}

void Renderer::drawShadowGeometry(const MeshLibrary& lib, const MaterialLibrary& matLib,
    int lightIndex, GLint alphaMaskLocation) const {
    std::vector<InstanceData> casters;
    glActiveTexture(GL_TEXTURE0 + ALBEDO_TEXTURE_UNIT);
    const auto drawBatch = [&](MeshId mesh, MaterialId material, const std::vector<InstanceData>& instances) {
        const auto& mat = matLib.get(material);
        if (mat.alphaMask) {
            glUniform1i(alphaMaskLocation, GL_TRUE);
            glBindTexture(GL_TEXTURE_2D, mat.albedoTexture);
            glDisable(GL_CULL_FACE);  // Las hojas son laminas visibles desde ambas caras.
        }
        lib.get(mesh).drawInstances(instances);
        if (mat.alphaMask) {
            glUniform1i(alphaMaskLocation, GL_FALSE);
            glEnable(GL_CULL_FACE);
        }
    };

    for (MeshId i = 0; i < w_batches.size(); ++i) {
        for (const RenderBatch& batch : w_batches[i]) {
            if (batch.shadowExclusions.empty()) {
                drawBatch(i, batch.material, batch.instances);
                continue;
            }

            casters.clear();
            for (std::size_t j = 0; j < batch.instances.size(); ++j) {
                const int excludedLight = batch.shadowExclusions[j];
                if (excludedLight != EXCLUDE_FROM_ALL_SHADOWS && excludedLight != lightIndex)
                    casters.push_back(batch.instances[j]);
            }
            if (!casters.empty()) drawBatch(i, batch.material, casters);
        }
    }
}

void Renderer::applyLights(GLuint program) const {
    glUniform1i(glGetUniformLocation(program, "uNumLights"), (GLint)w_lights.size());
    if (w_lights.empty()) return;

    std::array<Light, MAX_LIGHTS> gpuLights;
    for (std::size_t i = 0; i < w_lights.size(); ++i)
        gpuLights[i] = w_lights[i].light;

    glUniform4fv(glGetUniformLocation(program, "uLights[0]"),
        static_cast<GLsizei>(w_lights.size() * 2),
        reinterpret_cast<const GLfloat*>(gpuLights.data()));
} 

void Renderer::drawLighting(const MeshLibrary& lib, const MaterialLibrary& matLib, const glm::mat4& viewProj,
    const glm::vec3& cameraPosition, const glm::vec3& cameraRight, const glm::vec3& cameraUp) const {
    glUseProgram(w_program);   // tras cada vista queda activo el programa de los personajes
    glUniformMatrix4fv(w_locViewProj, 1, GL_FALSE, glm::value_ptr(viewProj));
    if (w_locCamPos >= 0) glUniform3fv(w_locCamPos, 1, glm::value_ptr(cameraPosition));   // los brillos y billboards dependen de cada vista
    if (w_locCamRight >= 0) glUniform3fv(w_locCamRight, 1, glm::value_ptr(cameraRight));
    if (w_locCamUp >= 0) glUniform3fv(w_locCamUp, 1, glm::value_ptr(cameraUp));
    applyLights(w_program);
    glActiveTexture(GL_TEXTURE0 + ALBEDO_TEXTURE_UNIT);

    auto drawBatch = [&](MeshId meshId, const RenderBatch& batch) {
        if (batch.instances.empty()) return;
        const Material& mat = matLib.get(batch.material);
        glUniform4fv(m_locAlbedoColor, 1, &mat.albedoColor[0]);
        glUniform3fv(m_locEmissive, 1, &mat.emissive[0]);
        glUniform1f(m_locRoughness, mat.roughness);
        glUniform1f(m_locMetallic, mat.metallic);
        glUniform1f(m_locOpacity, mat.opacity);
        glUniform1i(m_locAlphaMask, mat.alphaMask);
        glBindTexture(GL_TEXTURE_2D, mat.albedoTexture);
        lib.get(meshId).drawInstances(batch.instances);
        };

    // 1. Geometria opaca
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    for (MeshId i = 0; i < w_batches.size(); ++i)
        for (const RenderBatch& batch : w_batches[i])
            if (matLib.get(batch.material).opacity >= 1.0f) drawBatch(i, batch);

    // 2. Geometria transparente, despues: tiene que mezclarse con lo que ya esta pintado
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (MeshId i = 0; i < w_batches.size(); ++i)
        for (const RenderBatch& batch : w_batches[i])
            if (matLib.get(batch.material).opacity < 1.0f) drawBatch(i, batch);

    // Restaurar el estado de OpenGL
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Renderer::clearFrame() {
    for (std::vector<RenderBatch>& meshBatches : w_batches) meshBatches.clear();
    w_lights.clear();
}
