#include "CombatManager.h"


Damage CombatManager::crearDamage(
    const SpellDefinitionComponent& hechizo)
{
    switch (hechizo.element)
    {
    case ElementType::Physical:
        return Damage(
            hechizo.damage * 1.25f,
            ElementType::Physical
        );

    case ElementType::Fire:
        return Damage(
            hechizo.damage,
            ElementType::Fire,
            EffectType::Burn,
            5.0f,
            4.0f
        );

    case ElementType::ICE:
        return Damage(
            hechizo.damage,
            ElementType::ICE,
            EffectType::Slow,
            0.30f,
            3.0f
        );
    case ElementType::Lightning:
        return Damage(
            hechizo.damage,
            ElementType::Lightning
        );

    case ElementType::Wind:
        return Damage(
            hechizo.damage,
            ElementType::Wind
        );
    case ElementType::Water:
        return Damage(
            hechizo.damage,
            ElementType::Water
        );
    }
    return Damage(
        hechizo.damage,
        ElementType::Physical
    );
}


bool CombatManager::procesarImpacto(
    const SphereCollider& hechizoCollider,
    const CylinderCollider& personajeCollider,
    const SpellDefinitionComponent& hechizo,
    Personaje& personaje,
    EntityId fuente)
{
    if (!m_collisionManager.checkCollision(
        hechizoCollider,
        personajeCollider))
    {
        return false;
    }

    Damage damage =
        crearDamage(hechizo);

    personaje.recibirDano(
        damage.getAmount(), fuente
    );

    return true;
}


BoxCollider CombatManager::crearColliderAsset(
    const Assets& asset)
{
    BoxCollider collider;

    collider.center =
        asset.getPosicion();

    glm::vec3 escalaAsset =
        asset.getEscala();

    collider.halfSize =
        escalaAsset / 2.0f;

    return collider;
}


CollisionInfo CombatManager::procesarImpacto(
    const SphereCollider& hechizoCollider,
    Assets& asset)
{
    BoxCollider assetCollider =
        crearColliderAsset(asset);

    CollisionInfo info =
        m_collisionManager.getCollisionInfo(
            assetCollider,
            hechizoCollider
        );

    if (!info.collision)
    {
        return info;
    }

    // Si el objeto puede destruirse,
    // cambiamos su estado
    if (asset.esDestruible())
    {
        switch (asset.getTipo())
        {
        case tipoAsset::ARBOL:

            asset.setEstado(
                estadoArbol::DESTRUIDO
            );

            break;
        }
    }

    return info;
}

CollisionInfo CombatManager::detectarBloqueoMuroEnemigo(
    const SphereCollider& hechizoCollider,
    int idLanzadorHechizo,
    const HechizosGestor& gestor)
{
    const auto& catalogo = gestor.getCatalogoHechizos();
    for (const EfectoZona& zona : gestor.getEfectosZona())
    {
        if (zona.idLanzador == idLanzadorHechizo)
        {
            continue;
        }
        const auto it = catalogo.find(zona.carga.idHechizo);
        if (it == catalogo.end() || it->second.definition.name != "fire_wall")
        {
            continue;
        }
        const Caja* caja = std::get_if<Caja>(&zona.datos.forma);
        if (!caja)
        {
            continue;
        }
        const float escala = zona.escalaActual();
        const BoxZoneCollider box{
            zona.posicion,
            zona.direccion,
            caja->ancho * escala,
            caja->alto,
            caja->largo * escala
        };
        const CollisionInfo info = m_collisionManager.getCollisionInfo(box, hechizoCollider);
        if (info.collision)
        {
            return info;
        }
    }
    return {};
}

float CombatManager::duracionImpactoVFX(const std::string& spellName)
{
    if (spellName == "ice_lance")      return 1.90f;
    if (spellName == "fire_ball")      return 3.18f;
    if (spellName == "lightning_bolt") return 2.50f;
    if (spellName == "earth_spike")    return 1.60f;
    if (spellName == "wind_blade")     return 1.20f;
    if (spellName == "water_jet")      return 1.15f;
    if (spellName == "dagger_barrage") return 1.10f;
    if (spellName == "bomb")           return 2.20f;
    if (spellName == "meteor")         return 3.80f;
    if (spellName == "arcane_ray")     return 1.40f;
    return 0.0f;
}