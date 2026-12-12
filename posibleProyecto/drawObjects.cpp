#include "drawObjects.h"
#include <algorithm>
#include <cmath>

void submitEntidad(Renderer& renderer, const Model& model, const Entidad& e) {
    if (e.isIceLance || e.isFireBall || e.isLightningBolt || e.isEarthSpike || e.isWindBlade || e.isWaterBolt || e.isDaggerBarrage || e.isBomb || e.isFireWall || e.isTornado || e.isMeteor || e.isThunderStorm || e.isDragonBreath || e.isArcaneNova || e.isFrostNova || e.isArcaneRay) return;
    const glm::mat4 modelMatrix = e.transform.toMatrix();   // una vez por entidad, no por parte
    for (const ModelPart& part : model.parts)
        renderer.submit(part.mesh, part.matId, modelMatrix, e.color, e.kind);
}

void submitEntidad(bm::anim::SkinnedRenderer& renderer, const SkinnedModel& model, const Entidad& e,
    const bm::anim::Animator& animator, float deathDissolve) {
    const glm::mat4 characterModel = e.transform.toMatrix();
    for (size_t i = 0; i < model.parts.size(); ++i) {
        const auto& part = model.parts[i];
        renderer.submit(part.mesh, characterModel * animator.meshTransform(i),
            animator.boneMatrices(i), part.matId, e.color, e.kind, deathDissolve);
    }
}
