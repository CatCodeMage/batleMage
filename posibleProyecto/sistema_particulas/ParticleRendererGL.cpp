#include "ParticleRendererGL.h"

#include "../shaders.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace bm::particles {
namespace {

constexpr char vertexSource[] = R"GLSL(#version 330 core
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec4 iPositionAndSize;
layout(location = 2) in vec4 iColor;
layout(location = 3) in float iRotation;
layout(location = 4) in float iTextureFrame;

uniform mat4 uView;
uniform mat4 uProjection;
out vec2 vUV;
out vec4 vColor;
flat out float vTextureFrame;

void main() {
    float c = cos(iRotation);
    float s = sin(iRotation);
    vec2 corner = mat2(c, s, -s, c) * aCorner * iPositionAndSize.w;
    // Desplazar el centro en XY de vista orienta el quad hacia la camara.
    vec4 center = uView * vec4(iPositionAndSize.xyz, 1.0);
    gl_Position = uProjection * (center + vec4(corner, 0.0, 0.0));
    vUV = aCorner + vec2(0.5);
    vColor = iColor;
    vTextureFrame = iTextureFrame;
}
)GLSL";

constexpr char fragmentSource[] = R"GLSL(#version 330 core
uniform sampler2D uTexture;
uniform float uTextureFrames;
in vec2 vUV;
in vec4 vColor;
flat in float vTextureFrame;
layout(location = 0) out vec4 fragmentColor;

void main() {
    if (uTextureFrames <= 1.0) {
        fragmentColor = texture(uTexture, vUV) * vColor;
        return;
    }
    float frame = floor(vTextureFrame);
    float edge = 0.5 * uTextureFrames / float(textureSize(uTexture, 0).x);
    float u = mix(edge, 1.0 - edge, vUV.x);
    vec4 a = texture(uTexture, vec2((frame + u) / uTextureFrames, vUV.y));
    vec4 b = texture(uTexture, vec2((min(frame + 1.0, uTextureFrames - 1.0) + u) / uTextureFrames, vUV.y));
    // Interpolar en premultiplicado conserva los filamentos finos y sus bordes transparentes.
    vec4 sampleColor = mix(vec4(a.rgb * a.a, a.a), vec4(b.rgb * b.a, b.a), fract(vTextureFrame));
    fragmentColor = vec4(sampleColor.rgb / max(sampleColor.a, 0.0001), sampleColor.a) * vColor;
}
)GLSL";

constexpr char mistVertexSource[] = R"GLSL(#version 330 core
void main() {
    vec2 corner = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

constexpr char mistFragmentSource[] = R"GLSL(#version 330 core
uniform sampler2D uDepth;
uniform vec4 uViewport;
uniform mat4 uInverseViewProjection;
uniform vec3 uEye;
uniform vec3 uMin;
uniform vec3 uMax;
uniform vec2 uDrift;
uniform float uIntensity;
out vec4 fragmentColor;

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float noise(vec2 p) {
    vec2 cell = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + vec2(1, 0)), f.x),
               mix(hash(cell + vec2(0, 1)), hash(cell + 1.0), f.x), f.y);
}

void main() {
    vec2 pixel = gl_FragCoord.xy - uViewport.xy;
    float depth = texelFetch(uDepth, ivec2(pixel), 0).r;
    vec4 litSurface = uInverseViewProjection *
        vec4(2.0 * pixel / uViewport.zw - 1.0, depth * 2.0 - 1.0, 1.0);
    vec3 ray = litSurface.xyz / litSurface.w - uEye;
    float surfaceDistance = length(ray);
    vec3 rayDir = ray / max(surfaceDistance, 1e-5);
    vec3 safeDir = mix(vec3(1e-6), rayDir, greaterThan(abs(rayDir), vec3(1e-6)));
    vec3 a = (uMin - uEye) / safeDir;
    vec3 b = (uMax - uEye) / safeDir;
    vec3 lo = min(a, b), hi = max(a, b);
    float begin = max(0.0, max(lo.x, max(lo.y, lo.z)));
    float end = min(surfaceDistance, min(hi.x, min(hi.y, hi.z)));
    if (end <= begin) discard;

    // Integrar solo el tramo que atraviesa la capa antes de tocar geometria.
    const int steps = 6;
    float stepLength = (end - begin) / float(steps);
    vec3 point = uEye + rayDir * (begin + 0.5 * stepLength);
    const float maxOpacity = 0.72;
    const float extinction = 1.37;
    // Las muestras restantes no cambian la opacidad una vez alcanzado el limite.
    float saturatedColumn = -log(1.0 - maxOpacity) / (extinction * stepLength);
    float column = 0.0;
    for (int i = 0; i < steps && column < saturatedColumn; ++i) {
        vec3 uvw = (point - uMin) / (uMax - uMin);
        vec2 edge = smoothstep(vec2(0), vec2(0.12), min(uvw.xz, 1.0 - uvw.xz));
        vec2 world = point.xz - uDrift;
        float patches = noise(world * 0.12 + point.y * vec2(.15, .12));
        float detail = noise(world * 0.32 - uDrift * 0.15 + point.y * vec2(-.18, .24));
        float height = mix(0.36, 0.95, patches);
        float vertical = 1.0 - smoothstep(0.13, height, uvw.y);
        float density = mix(0.20, 1.0, smoothstep(0.26, 0.74, 0.70 * patches + 0.30 * detail));
        column += edge.x * edge.y * vertical * density;
        point += rayDir * stepLength;
    }
    float opacity = uIntensity * min(maxOpacity, 1.0 - exp(-extinction * column * stepLength));
    fragmentColor = vec4(0.61, 0.71, 0.75, opacity);
}
)GLSL";

constexpr GLfloat quad[] = {-0.5f, -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f};

struct VertexBindings {
    GLint vao;
    GLint arrayBuffer;

    VertexBindings() {
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer);
    }

    ~VertexBindings() {
        glBindVertexArray(static_cast<GLuint>(vao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(arrayBuffer));
    }
};

struct DrawState {
    VertexBindings vertexBindings;
    GLint program;
    GLint activeTexture;
    GLint texture;
    GLint sampler;
    GLboolean depthWrite;
    GLboolean depthTest = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullFace = glIsEnabled(GL_CULL_FACE);
    GLboolean blendEnabled = glIsEnabledi(GL_BLEND, 0);
    GLint sourceRgb, destRgb, sourceAlpha, destAlpha, equationRgb, equationAlpha;

    DrawState() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);

        glGetIntegerv(GL_BLEND_SRC_RGB, &sourceRgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &destRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &sourceAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &destAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &equationRgb);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &equationAlpha);

        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        glGetIntegerv(GL_SAMPLER_BINDING, &sampler);
        glBindSampler(0, 0);
        // Solo la salida 0 cambia de activacion. Los factores son globales en 3.3.
        glEnablei(GL_BLEND, 0);
        glBlendEquation(GL_FUNC_ADD);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
    }

    ~DrawState() {
        glBlendFuncSeparate(sourceRgb, destRgb, sourceAlpha, destAlpha);
        glBlendEquationSeparate(equationRgb, equationAlpha);
        if (blendEnabled) glEnablei(GL_BLEND, 0);
        else glDisablei(GL_BLEND, 0);
        if (depthTest) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
        if (cullFace) glEnable(GL_CULL_FACE);
        glDepthMask(depthWrite);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
        glBindSampler(0, static_cast<GLuint>(sampler));
        glActiveTexture(static_cast<GLenum>(activeTexture));
        glUseProgram(static_cast<GLuint>(program));
    }
};

GLuint makeFallbackTexture() {
    constexpr int size = 32;
    constexpr int channels = 4;
    std::array<GLubyte, size * size * channels> pixels;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float dx = (x + 0.5f) * (2.0f / size) - 1.0f;
            const float dy = (y + 0.5f) * (2.0f / size) - 1.0f;
            const float coverage = std::max(0.0f, 1.0f - dx * dx - dy * dy);
            const int offset = (y * size + x) * channels;
            pixels[offset] = pixels[offset + 1] = pixels[offset + 2] = 255;
            pixels[offset + 3] = static_cast<GLubyte>(255.0f * coverage * coverage + 0.5f);
        }
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    if (!texture) return 0;

    GLint previousTexture, unpackBuffer;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpackBuffer);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    // Las filas RGBA de 128 bytes cumplen cualquier alineacion de unpack.
    constexpr GLenum unpackSettings[] = {GL_UNPACK_ROW_LENGTH, GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS};
    GLint previousPacking[std::size(unpackSettings)];
    for (std::size_t i = 0; i < std::size(unpackSettings); ++i) {
        glGetIntegerv(unpackSettings[i], &previousPacking[i]);
        glPixelStorei(unpackSettings[i], 0);
    }

    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    GLint allocatedWidth = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &allocatedWidth);

    for (std::size_t i = 0; i < std::size(unpackSettings); ++i) {
        glPixelStorei(unpackSettings[i], previousPacking[i]);
    }
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GLuint>(unpackBuffer));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
    if (allocatedWidth != size) {
        glDeleteTextures(1, &texture);
        return 0;
    }
    return texture;
}

}

void ParticleRendererGL::initialize(ParticleMaterialTable materials) {
    if (!glGetString(GL_VERSION) || !GLEW_VERSION_3_3) {
        throw std::runtime_error("Las particulas requieren un contexto OpenGL 3.3 y GLEW inicializado");
    }
    if (program_) {
        materials_ = std::move(materials);
        return;
    }

    try {
        program_ = createShaderProgram(vertexSource, fragmentSource);
        viewLocation_ = glGetUniformLocation(program_, "uView");
        projectionLocation_ = glGetUniformLocation(program_, "uProjection");
        textureFramesLocation_ = glGetUniformLocation(program_, "uTextureFrames");
        // El sampler usa la unidad 0, el valor inicial de los uniforms tras enlazar.

        VertexBindings restoreBindings;
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &quadVbo_);
        glGenBuffers(1, &instanceVbo_);
        fallbackTexture_ = makeFallbackTexture();
        if (!vao_ || !quadVbo_ || !instanceVbo_ || !fallbackTexture_) {
            throw std::runtime_error("No se pudieron crear los recursos OpenGL de particulas");
        }

        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        // Un ID generado no garantiza que se haya podido reservar el almacenamiento.
        GLint quadBytes = 0;
        glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &quadBytes);
        if (quadBytes != sizeof(quad)) throw std::runtime_error("No se pudo cargar el quad de particulas");
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(GLfloat), nullptr);
        glEnableVertexAttribArray(0);
        for (GLuint location = 1; location <= 4; ++location) {
            glEnableVertexAttribArray(location);
            glVertexAttribDivisor(location, 1);
        }
        materials_ = std::move(materials);
    } catch (...) {
        shutdown();
        throw;
    }
}

void ParticleRendererGL::render(std::span<const Particle> particles, const ParticleStyleCatalog& styles,
                                const glm::mat4& view, const glm::mat4& projection) {
    static_assert(std::is_standard_layout_v<InstanceData>);
    if (!program_ || particles.empty()) return;
    if (!glGetString(GL_VERSION)) {
        throw std::runtime_error("El contexto OpenGL debe estar activo para dibujar particulas");
    }
    constexpr auto maxInstances = (std::numeric_limits<GLsizei>::max)();
    constexpr auto maxBytes = (std::numeric_limits<GLsizeiptr>::max)();
    if (particles.size() > maxInstances || particles.size() > maxBytes / sizeof(InstanceData)) {
        throw std::length_error("Demasiadas instancias de particulas para OpenGL");
    }

    drawItems_.clear();
    drawItems_.reserve(particles.size());
    for (const auto& particle : particles) {
        if (particle.color.a <= 0.0f || particle.size <= 0.0f) continue;
        const auto style = styles.find(particle.styleId);
        if (style == styles.end()) continue;
        const float depth = -(view * glm::vec4(particle.position, 1.0f)).z;
        if (!std::isfinite(depth)) continue;
        const auto material = materials_.find(style->second.material);
        const GLuint texture = material != materials_.end() && material->second ? material->second : fallbackTexture_;
        drawItems_.push_back({&particle, depth, style->second.blend, texture,
                              texture == fallbackTexture_ ? 1 : style->second.textureFrames});
    }
    if (drawItems_.empty()) return;

    // Orden global: el humo cercano tambien debe atenuar particulas aditivas lejanas.
    std::sort(drawItems_.begin(), drawItems_.end(), [](const DrawItem& a, const DrawItem& b) {
        if (a.depth == b.depth) return a.particle < b.particle;
        return a.depth > b.depth;
    });

    instances_.clear();
    instances_.reserve(drawItems_.size());
    for (const auto& item : drawItems_) {
        const auto& particle = *item.particle;
        const float progress = static_cast<float>(particle.ageTicks) / std::max(1, particle.lifeTicks - 1);
        const float frame = std::clamp(progress, 0.0f, 1.0f) * (item.textureFrames - 1);
        instances_.push_back({glm::vec4(particle.position, particle.size), particle.color, particle.rotation, frame});
    }

    const DrawState restoreState;
    glUseProgram(program_);
    glUniformMatrix4fv(viewLocation_, 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(projectionLocation_, 1, GL_FALSE, glm::value_ptr(projection));
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances_.size() * sizeof(InstanceData)),
                 instances_.data(), GL_STREAM_DRAW);

    for (std::size_t first = 0; first < drawItems_.size();) {
        const auto& item = drawItems_[first];
        std::size_t end = first + 1;
        while (end < drawItems_.size() && drawItems_[end].texture == item.texture &&
               drawItems_[end].blend == item.blend && drawItems_[end].textureFrames == item.textureFrames) ++end;

        const GLenum destination = item.blend == ParticleBlend::Additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA;
        glBlendFunc(GL_SRC_ALPHA, destination);
        glBindTexture(GL_TEXTURE_2D, item.texture);
        glUniform1f(textureFramesLocation_, static_cast<float>(item.textureFrames));

        // OpenGL 3.3 selecciona el tramo de instancias con el offset de los atributos.
        const std::size_t offset = first * sizeof(InstanceData);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceData),
                              reinterpret_cast<const void*>(offset + offsetof(InstanceData, positionAndSize)));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceData),
                              reinterpret_cast<const void*>(offset + offsetof(InstanceData, color)));
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(InstanceData),
                              reinterpret_cast<const void*>(offset + offsetof(InstanceData, rotation)));
        glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(InstanceData),
                              reinterpret_cast<const void*>(offset + offsetof(InstanceData, textureFrame)));
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(end - first));
        first = end;
    }
}

void ParticleRendererGL::renderMist(const AmbientMistState& mist, float time,
                                    const glm::mat4& view, const glm::mat4& projection) {
    if (!program_ || mist.intensity <= 0.0f) return;
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    const int width = viewport[2], height = viewport[3];
    if (width <= 0 || height <= 0) return;

    const DrawState restoreState;
    if (!mistProgram_) {
        mistProgram_ = createShaderProgram(mistVertexSource, mistFragmentSource);
        const auto location = [this](const char* name) { return glGetUniformLocation(mistProgram_, name); };
        mistUniforms_ = {location("uInverseViewProjection"), location("uViewport"), location("uEye"),
                         location("uMin"), location("uMax"), location("uDrift"), location("uIntensity")};
        glGenTextures(1, &mistDepth_);
    }
    glDisable(GL_DEPTH_TEST);
    glBindTexture(GL_TEXTURE_2D, mistDepth_);
    if (width > mistDepthSize_.x || height > mistDepthSize_.y) {
        // Conservar la mayor superficie para alternar viewports sin reasignar.
        mistDepthSize_ = glm::max(mistDepthSize_, glm::ivec2(width, height));
        GLint unpackBuffer;
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpackBuffer);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, mistDepthSize_.x, mistDepthSize_.y,
                     0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GLuint>(unpackBuffer));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    GLint readBuffer, drawBuffer;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readBuffer);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawBuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(drawBuffer));
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, viewport[0], viewport[1], width, height);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readBuffer));

    glUseProgram(mistProgram_);
    const auto inverseViewProjection = glm::inverse(projection * view);
    const glm::vec3 eye(glm::inverse(view)[3]);
    glUniformMatrix4fv(mistUniforms_.inverseViewProjection, 1, GL_FALSE, glm::value_ptr(inverseViewProjection));
    glUniform4f(mistUniforms_.viewport, float(viewport[0]), float(viewport[1]), float(width), float(height));
    glUniform3fv(mistUniforms_.eye, 1, glm::value_ptr(eye));
    glUniform3fv(mistUniforms_.min, 1, glm::value_ptr(mist.min));
    glUniform3fv(mistUniforms_.max, 1, glm::value_ptr(mist.max));
    glUniform2f(mistUniforms_.drift, mist.wind.x * time, mist.wind.z * time);
    glUniform1f(mistUniforms_.intensity, mist.intensity);
    glBindVertexArray(vao_);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void ParticleRendererGL::shutdown() {
    if (!program_) return;
    if (!glGetString(GL_VERSION)) {
        throw std::runtime_error("El contexto OpenGL debe estar activo para liberar las particulas");
    }

    const GLuint buffers[] = {quadVbo_, instanceVbo_};
    glDeleteVertexArrays(1, &vao_);
    glDeleteBuffers(2, buffers);
    glDeleteTextures(1, &fallbackTexture_);
    glDeleteTextures(1, &mistDepth_);
    glDeleteProgram(mistProgram_);
    glDeleteProgram(program_);
    mistDepth_ = mistProgram_ = 0;
    mistDepthSize_ = {};
    fallbackTexture_ = vao_ = quadVbo_ = instanceVbo_ = program_ = 0;
    viewLocation_ = projectionLocation_ = textureFramesLocation_ = -1;
    materials_.clear();
    drawItems_.clear();
    instances_.clear();
}

}
