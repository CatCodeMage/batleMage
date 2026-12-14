
#include "ShadowSystem.h"
#include "shaders.h"
#include "skeleton_animation/SkinnedRenderer.h"

#include <algorithm>
#include <iostream>

namespace {

// Vertex shader de profundidad.
// Utiliza los atributos actuales de Mesh.cpp:
// location 0 = posicion
// location 3..6 = matriz de modelo por instancia
constexpr const char* DepthVertexSource = R"GLSL(
#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aUV;
layout(location = 3) in mat4 iModel;

uniform mat4 uLightViewProjection;

out vec3 vWorldPos;
out vec2 vUV;

void main() {
    vec4 worldPos = iModel * vec4(aPos, 1.0);

    vWorldPos = worldPos.xyz;
    vUV = aUV;

    gl_Position = uLightViewProjection * worldPos;
}
)GLSL";

} // namespace


// ---------------------------------------------------------
// Constructor
// ---------------------------------------------------------

ShadowSystem::ShadowSystem() {
    clearFrameAssignments();
}


// ---------------------------------------------------------
// Destructor
// ---------------------------------------------------------

ShadowSystem::~ShadowSystem() {
    destroy();
}


// ---------------------------------------------------------
// Limpiar asociaciones del frame
// ---------------------------------------------------------

void ShadowSystem::clearFrameAssignments() {
    // Inicialmente ninguna luz tiene un mapa asignado.
    m_lightToSlot.fill(-1);

    // Valores por defecto para los radios.
    m_farPlanes.fill(1.0f);

    // Ningun slot esta ocupado en este frame.
    m_activeCount = 0;
}


// ---------------------------------------------------------
// Inicializacion
// ---------------------------------------------------------

bool ShadowSystem::initialize() {
    if (m_initialized) {
        return true;
    }

    // El fragment shader de iluminacion comparte los cubemaps con el sampler de albedo.
    GLint fragmentUnits = 0;
    GLint combinedUnits = 0;
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &fragmentUnits);
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &combinedUnits);
    m_shadowLimit = std::min({ MaxShadowLights,
        fragmentUnits - FirstTextureUnit, combinedUnits - FirstTextureUnit });
    if (m_shadowLimit <= 0) return false;

    std::cout << "ShadowSystem: hasta " << m_shadowLimit << " de " << MaxShadowLights
        << " sombras (unidades de textura: " << fragmentUnits << " fragmento, "
        << combinedUnits << " combinadas)\n";

    m_depthProgram = createShaderProgram(DepthVertexSource, depthFragmentSrc);
    m_locAlphaMask = glGetUniformLocation(m_depthProgram, "uAlphaMask");

    // Buscar uniforms del shader de profundidad.
    m_locLightViewProjection = glGetUniformLocation(
        m_depthProgram,
        "uLightViewProjection"
    );

    m_locLightPosition = glGetUniformLocation(
        m_depthProgram,
        "uLightPosition"
    );

    m_locFarPlane = glGetUniformLocation(
        m_depthProgram,
        "uFarPlane"
    );

    m_initialized = true;

    return true;
}


// ---------------------------------------------------------
// Activar / desactivar sombras globalmente
// ---------------------------------------------------------

void ShadowSystem::setEnabled(bool enabled) {
    m_enabled = enabled;

    if (!enabled) {
        clearFrameAssignments();
    }
}


// ---------------------------------------------------------
// Renderizar los mapas de sombras
// ---------------------------------------------------------

void ShadowSystem::render(
    const std::vector<SceneLight>& lights,
    const DrawGeometry& drawGeometry,
    const bm::anim::SkinnedRenderer* skinned
) {
    // Las asignaciones se recalculan cada frame.
    clearFrameAssignments();

    // Si las sombras estan desactivadas, no hacemos nada.
    if (!m_enabled) {
        return;
    }

    // Comprobar que todo esta preparado.
    if (!m_initialized || !drawGeometry) {
        return;
    }

    // Recordar el programa OpenGL anterior.
    GLint previousProgram = 0;

    glGetIntegerv(
        GL_CURRENT_PROGRAM,
        &previousProgram
    );

    // Activar el shader de profundidad.
    glUseProgram(m_depthProgram);

    // Renderer admite como maximo MAX_LIGHTS luces.
    const std::size_t lightCount = std::min(
        lights.size(),
        std::size_t(MAX_LIGHTS)
    );

    // Recorrer las luces de la escena.
    for (std::size_t lightIndex = 0; lightIndex < lightCount; lightIndex++)
    {

        // El limite coincide con la variante de los shaders de iluminacion.
        if (m_activeCount >= m_shadowLimit) {
            break;
        }

        const SceneLight& sceneLight =
            lights[lightIndex];

        // Saltar las luces que no proyectan sombras.
        if (!sceneLight.castsShadow) {
            continue;
        }

        // Un radio no positivo no es valido.
        if (sceneLight.light.radius <= 0.0f) {
            continue;
        }

        // Elegir el siguiente slot libre.
        const int slot = m_activeCount;

        PointShadowMap& shadowMap =
            m_maps[slot];

        // Crear el cubemap si es la primera vez
        // que utilizamos este slot.
        if (!shadowMap.isInitialized()) {

            if (!shadowMap.initialize()) {
                std::cerr
                    << "ShadowSystem: error creando "
                    << "el cubemap de la luz "
                    << lightIndex << '\n';

                break;
            }
        }

        // Obtener los datos de la luz.
        const glm::vec3 position =
            sceneLight.light.pos;

        const float radius =
            sceneLight.light.radius;

        // Enviar la posicion al shader de profundidad.
        glUniform3fv(
            m_locLightPosition,
            1,
            glm::value_ptr(position)
        );

        // Enviar el radio de la luz.
        glUniform1f(
            m_locFarPlane,
            radius
        );

        // Generar las seis caras del cubemap.
        shadowMap.render(
            position,
            radius,

            [&](const glm::mat4& matrix) {

                // La matriz cambia para cada cara.
                glUniformMatrix4fv(
                    m_locLightViewProjection,
                    1,
                    GL_FALSE,
                    glm::value_ptr(matrix)
                );

                // Dibujar la geometria con el
                // shader de profundidad activo.
                drawGeometry(static_cast<int>(lightIndex), m_locAlphaMask);
                if (skinned && !skinned->empty()) {
                    // Las submallas animadas pueden tener superficies de una sola cara.
                    glDisable(GL_CULL_FACE);
                    skinned->drawDepth(matrix, position, radius);
                    glEnable(GL_CULL_FACE);
                    glUseProgram(m_depthProgram);
                }
            }
        );

        // Registrar que cubemap utiliza esta luz.
        m_lightToSlot[lightIndex] = slot;

        // Recordar su distancia maxima.
        m_farPlanes[slot] = radius;

        // El slot ya esta ocupado.
        ++m_activeCount;
    }

    // Recuperar el programa que estaba activo.
    glUseProgram(GLuint(previousProgram));
}


// ---------------------------------------------------------
// Conectar cubemaps con el shader principal
// ---------------------------------------------------------

void ShadowSystem::bindForLighting(GLuint lightingProgram) const
{
    if (lightingProgram == 0) {
        return;
    }

    // Activar el programa de iluminacion.
    glUseProgram(lightingProgram);

    // Estos uniforms estaran en el fragment shader.
    const GLint enabledLoc = glGetUniformLocation(
        lightingProgram,
        "uShadowsEnabled"
    );

    const GLint slotsLoc = glGetUniformLocation(
        lightingProgram,
        "uShadowSlotForLight[0]"
    );

    const GLint farLoc = glGetUniformLocation(
        lightingProgram,
        "uShadowFarPlanes[0]"
    );

    // Activacion global.
    if (enabledLoc >= 0) {
        glUniform1i(
            enabledLoc,
            (m_enabled && m_activeCount > 0) ? 1 : 0
        );
    }

    // Asociacion luz -> slot de sombra.
    if (slotsLoc >= 0) {
        glUniform1iv(
            slotsLoc,
            MAX_LIGHTS,
            m_lightToSlot.data()
        );
    }

    // Radios de las luces que generan sombras.
    if (farLoc >= 0) {
        glUniform1fv(
            farLoc,
            m_shadowLimit,
            m_farPlanes.data()
        );
    }

    // Guardar la unidad de textura activa.
    GLint previousActiveTexture = 0;

    glGetIntegerv(
        GL_ACTIVE_TEXTURE,
        &previousActiveTexture
    );

    // Todos los samplers activos necesitan unidades distintas del sampler de albedo.
    std::array<GLint, MaxShadowLights> units;
    for (int slot = 0; slot < m_shadowLimit; ++slot) {
        const int unit = FirstTextureUnit + slot;
        units[slot] = unit;

        glActiveTexture(
            GL_TEXTURE0 + unit
        );

        // Enlazar solo los cubemaps que estan activos.
        glBindTexture(
            GL_TEXTURE_CUBE_MAP,
            slot < m_activeCount
                ? m_maps[slot].depthCubemap()
                : 0
        );
    }
    const GLint samplerLoc = glGetUniformLocation(lightingProgram, "uShadowMaps[0]");
    if (samplerLoc >= 0)
        glUniform1iv(samplerLoc, m_shadowLimit, units.data());

    // Recuperar la unidad de textura anterior.
    glActiveTexture(
        GLenum(previousActiveTexture)
    );
}


// ---------------------------------------------------------
// Destruir recursos
// ---------------------------------------------------------

void ShadowSystem::procesInit() {
    bool resultInit = this->initialize();
    if (!resultInit) throw std::runtime_error("no se pueden generar las sombras");
}

void ShadowSystem::destroy()
{
    clearFrameAssignments();

    // Liberar los cubemaps, si existen.
    for (PointShadowMap& map : m_maps) {
        map.destroy();
    }

    // Liberar el shader de profundidad.
    if (m_depthProgram != 0) {
        glDeleteProgram(m_depthProgram);

        m_depthProgram = 0;
    }

    m_locLightViewProjection = -1;
    m_locLightPosition = -1;
    m_locFarPlane = -1;

    m_shadowLimit = 0;
    m_initialized = false;
}
