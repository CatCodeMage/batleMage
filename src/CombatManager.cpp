#include "CombatManager.h"
#include <iostream>

// Valores de las reacciones elementales (ajustables)
constexpr float DURACION_MOJADO = 4.0f;
constexpr float MULTIPLICADOR_RAYO_MOJADO = 1.5f;
constexpr float DURACION_CONGELADO = 0.65f;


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
            DURACION_CONGELADO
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
            ElementType::Water,
            EffectType::Wet,
            0.0f,
            DURACION_MOJADO
        );

    case ElementType::Poison:
        return Damage(
            hechizo.damage,
            ElementType::Poison,
            EffectType::Poison,
            3.0f,
            5.0f
        );

    case ElementType::Earth:
        return Damage(
            hechizo.damage,
            ElementType::Earth
        );

    case ElementType::Arcane:
        return Damage(
            hechizo.damage,
            ElementType::Arcane
        );
    }
    return Damage(
        hechizo.damage,
        ElementType::Physical
    );
}


void CombatManager::aplicarDamage(
    const Damage& damage,
    Personaje& personaje,
    EntityId fuente,
    RitmoDanio ritmo)
{
    float cantidad = damage.getAmount();
    EffectType efecto = damage.getEffect();
    const bool log = personaje.getMostrarMensajes();

    switch (damage.getElement())
    {
    case ElementType::Fire:
        if (personaje.yaTieneEstado(EstadoPersonaje::CONGELADO))
        {
            // El fuego descongela y deja mojado (no quema)
            personaje.borrarEstado(EstadoPersonaje::CONGELADO);
            personaje.aplicarEfecto(EffectType::Wet, 0.0f, DURACION_MOJADO);
            efecto = EffectType::None;
            if (log) std::cout << "Personaje " << personaje.getId() << " se descongela y queda mojado" << std::endl;
        }
        else if (personaje.yaTieneEstado(EstadoPersonaje::MOJADO))
        {
            // Fuego y agua se anulan: se seca y no se quema
            personaje.borrarEstado(EstadoPersonaje::MOJADO);
            efecto = EffectType::None;
            if (log) std::cout << "Personaje " << personaje.getId() << " se seca (no se quema)" << std::endl;
        }
        break;

    case ElementType::Water:
        // El agua apaga la quemadura
        if (personaje.yaTieneEstado(EstadoPersonaje::QUEMADO))
        {
            personaje.borrarEstado(EstadoPersonaje::QUEMADO);
            if (log) std::cout << "Personaje " << personaje.getId() << " deja de quemarse" << std::endl;
        }
        break;

    case ElementType::Lightning:
        // El rayo hace más daño a un objetivo mojado
        if (personaje.yaTieneEstado(EstadoPersonaje::MOJADO))
        {
            cantidad *= MULTIPLICADOR_RAYO_MOJADO;
            if (log) std::cout << "Personaje " << personaje.getId() << " mojado: el rayo hace mas dano" << std::endl;
        }
        break;

    default:
        break;
    }

    personaje.recibirDano(cantidad, fuente, ritmo);

    if (efecto != EffectType::None)
    {
        personaje.aplicarEfecto(
            efecto,
            damage.getEffectValue(),
            damage.getDuration()
        );
    }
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

    aplicarDamage(
        damage,
        personaje,
        fuente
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

CollisionInfo CombatManager::detectarReflejoEscudoEnemigo(
    const SphereCollider& hechizoCollider,
    int idLanzadorHechizo,
    const HechizosGestor& gestor,
    int& idDuenoEscudo)
{
    for (const EfectoZona& zona : gestor.getEfectosZona())
    {
        // Solo escudos enemigos: los proyectiles propios atraviesan el escudo
        if (!zona.datos.reflejaProyectiles || zona.idLanzador == idLanzadorHechizo)
        {
            continue;
        }
        const Caja* caja = std::get_if<Caja>(&zona.datos.forma);
        if (!caja)
        {
            continue;
        }
        // La caja crece de ancho y de largo, igual que en detectarBloqueoMuroEnemigo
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
            idDuenoEscudo = zona.idLanzador;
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