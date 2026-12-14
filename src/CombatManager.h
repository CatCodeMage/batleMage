#pragma once

#include "Collision.h"
#include "Damage.h"
#include "hechizoDatos.h"
#include "hechizosGestor.h"
#include "personaje.h"
#include "asset.h"

class CombatManager
{
private:
    CollisionManager m_collisionManager;

public:
    Damage crearDamage(
        const SpellDefinitionComponent& hechizo
    );

    // Aplica el daño y el efecto al personaje, resolviendo las reacciones
    // entre elementos (agua apaga quemado, fuego descongela, rayo + mojado...)
    void aplicarDamage(
        const Damage& damage,
        Personaje& personaje,
        EntityId fuente = INVALID_ENTITY,
        RitmoDanio ritmo = RitmoDanio::Directo
    );

    // Hechizo contra personaje
    bool procesarImpacto(
        const SphereCollider& hechizoCollider,
        const CylinderCollider& personajeCollider,
        const SpellDefinitionComponent& hechizo,
        Personaje& personaje,
        EntityId fuente = INVALID_ENTITY
    );

    // Crear collider de un asset
    BoxCollider crearColliderAsset(
        const Assets& asset
    );

    // Hechizo contra asset.
    // Devuelve:
    // - si hay colision
    // - normal
    // - penetracion
    CollisionInfo procesarImpacto(
        const SphereCollider& hechizoCollider,
        Assets& asset
    );

    // Devuelve informacion de colision si un proyectil enemigo toca un muro de fuego activo
    CollisionInfo detectarBloqueoMuroEnemigo(
        const SphereCollider& hechizoCollider,
        int idLanzadorHechizo,
        const HechizosGestor& gestor
    );

    // Devuelve informacion de colision si un proyectil enemigo toca un escudo activo
    // (zona con "reflects" en el JSON). En idDuenoEscudo deja quien lanzo el escudo
    CollisionInfo detectarReflejoEscudoEnemigo(
        const SphereCollider& hechizoCollider,
        int idLanzadorHechizo,
        const HechizosGestor& gestor,
        int& idDuenoEscudo
    );

    static float duracionImpactoVFX(const std::string& spellName);
};