#pragma once
#include <string>
#include <iostream>
#include <vector>
#include <cmath>
#include <memory>
#include "hechizoDatos.h"
#include "GeneradorIds.h"


class Hechizo {
public:

    Hechizo(int id, const std::string& name, ElementType element, float cost,
        float damage, float cooldown, float speed, float radius);

    //***************************** */
    // Funciones (lógica de hechizos)
    //***************************** */

    // Lanza el hechizo inicializando su posición y dirección
    void cast(const glm::vec3& initialPosition, const glm::vec3& direction);

    // Actualiza la posición y comprueba si debe expirar
    void update(float deltaTime);

    // Función para reiniciar el proyectil existente
    void reset();

    // Función para saber si ha expirado tiempo de vida
    bool hasExpired() const {
        return currentLifeTime >= maxLifeTime;
    }

    //***************************** */
    // GETTERS (Consultas de datos)
    //***************************** */

    // Estado general
    bool IsActive() const { return isActive; }
    float getMaxLifeTime() const { return maxLifeTime; }
    float getCurrentLifeTime() const { return currentLifeTime; }

    // Datos del hechizo (Definición)
    int getId() const { return hechizo.id; }
    const std::string& getName() const { return hechizo.name; }
    ElementType getElement() const { return hechizo.element; }
    float getCost() const { return hechizo.cost; }
    float getDamage() const { return hechizo.damage; }
    float getCooldown() const { return hechizo.cooldown; }

    // Datos de movimiento y físicas del proyectil
    const glm::vec3& getPosition() const { return movement.translacio; }
    const glm::vec3& getRotation() const { return movement.rotacio; }
    const glm::vec3& getScale() const { return movement.scale; }
    const glm::vec3& getVelocityVector() const { return movement.velocity; }
    float getRadius() const { return movement.radius; }
    float getSpeed() const { return glm::length(movement.velocity); }
    glm::vec3 getDirection() const;
    //***************************** */
    // SETTERS (Modificación de datos)
    //***************************** */

    // Modificar datos del hechizo en caliente
    void setDamage(float newDamage) { hechizo.damage = newDamage; }
    void setCost(float newCost) { hechizo.cost = newCost; }
    void setCooldown(float newCooldown) { hechizo.cooldown = newCooldown; }

    // Modificar datos de movimiento/físicas
    void setPosition(const glm::vec3& newPos) { movement.translacio = newPos; }
    void setRotation(const glm::vec3& newRot) { movement.rotacio = newRot; }
    void setScale(const glm::vec3& newScale) { movement.scale = newScale; }
    void setSpeed(float newSpeed) { rapidezInicial = newSpeed; }
    void setRadius(float newRadius) { movement.radius = newRadius; }

    // Control manual de ciclo de vida si fuera necesario
    void setActive(bool active) { isActive = active; }
    void setMaxLifeTime(float time) { maxLifeTime = time; }

    // hechizo entero
    void setDefinition(SpellDefinitionComponent hechizoDatos);

    // definición completa del hechizo en vuelo (con modificadores ya aplicados)
    const SpellDefinitionComponent& getDefinition() const { return hechizo; }


    // quién lo ha lanzado (-1 = desconocido)
    void setLanzador(int id) { idLanzador = id; }
    int  getLanzador() const { return idLanzador; }

    // id de instancia: lo pone HechizosGestor al sacarlo del pool (distinto en cada lanzamiento)
    void     setIdEntidad(EntityId id) { idEntidad = id; }
    EntityId getIdEntidad() const { return idEntidad; }

    // comportamientos activados por modificadores (sin memoria dinámica)
    void setComportamientos(uint32_t etq, int rebotes) {
        etiquetas = etq;
        rebotesRestantes = rebotes;
    }
    uint32_t getEtiquetas() const { return etiquetas; }
    int getRebotesRestantes() const { return rebotesRestantes; }

    // Homing: el gestor lo configura al lanzar y le pasa cada tick dónde está su objetivo
    void setHoming(int idObjetivo, float giroGrados, float retardo, float conoGrados);
    void setPuntoObjetivo(const glm::vec3& punto) { homing.punto = punto; homing.tienePunto = true; }
    void perderPuntoObjetivo() { homing.tienePunto = false; }
    int  getIdObjetivo() const { return homing.idObjetivo; }

    // colisiones avisa de que el hechizo ha chocado con una superficie del mundo.
    // vector normal (perpendicular a la superficie): apunta desde la superficie HACIA el hechizo. penetracion: cuánto se ha metido (>= 0).
    // El hechizo decide qué hacer: rebotar o desactivarse.
    void alChocarSuperficie(const glm::vec3& normal, float penetracion);

    // Choque con una zona que refleja (escudo): rebota SIEMPRE (no gasta rebotes ni necesita ETQ_REBOTE),
    // pasa a ser de 'nuevoLanzador' (para que pueda dañar a quien lo lanzó) y pierde el homing.
    void reflejar(const glm::vec3& normal, float penetracion, int nuevoLanzador);

    // posición dentro del pool (la gestiona HechizosGestor)
    void setIndicePool(int indice) { indicePool = indice; }
    int  getIndicePool() const { return indicePool; }

private:
    // struct con los datos del hechizo
    SpellDefinitionComponent hechizo;

    // struct con los datos de movimiento de projectil
    ProjectileComponent movement;

    //variables para saber el tiempo de vida
    bool isActive;
    float maxLifeTime;
    float currentLifeTime;

    // NUEVO: datos de comportamientos y control
    int      idLanzador = -1;
    EntityId idEntidad = INVALID_ENTITY;
    uint32_t etiquetas = ETQ_NINGUNA;
    int      rebotesRestantes = 0;
    int      indicePool = -1;   // NO se borra en reset()
    float rapidezInicial = 0.0f;
    glm::vec3 zigzagRight = glm::vec3(1.0f, 0.0f, 0.0f);   // dirección lateral para zigzag (se alterna)
    glm::vec3 zigzagP0 = glm::vec3(0.0f);
    glm::vec3 zigzagP1 = glm::vec3(0.0f);
    glm::vec3 zigzagP2 = glm::vec3(0.0f);
    bool zigzagTramo2 = false;   
        struct DatosHoming {
        int       idObjetivo = -1;
        glm::vec3 punto{ 0.0f };
        bool      tienePunto = false;
        float     giroRad = 0.0f;    // radianes por segundo
        float     retardo = 0.0f;    // segundos antes de empezar a girar
        float     conoCos = -1.0f;   // coseno de la mitad del cono; -1 = sin límite
    };
    DatosHoming homing;
    //funciones privadas
    void moverLineal(float dt);
    void moverParabolico(float dt);
    void perseguir(float dt);   // homing: gira la velocidad hacia el objetivo
};

// Calcula la direccion de lanzamiento balistica (angulo menor) para alcanzar un objetivo estacionario.
// Devuelve false si el objetivo es inalcanzable (discriminante negativo, velocidad/distancia nula o lifetime insuficiente).
bool calcularDireccionBalistica(
    const glm::vec3& origin,
    const glm::vec3& target,
    float speed,
    float effectiveGravity,
    float maxLifetime,
    glm::vec3& outDirection);