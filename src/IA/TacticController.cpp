#include "TacticController.h"
#include "CombatSimulation.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <glm/gtc/constants.hpp>

namespace
{
    constexpr float MAGE_SPEED = 4.0f;             // velocidadMovimiento de la maquina de estados
    constexpr float COVER_MARGIN = 0.5f;           // hueco entre el mago y el obstaculo que le tapa
    constexpr float MIN_DIRECTION_LENGTH = 1e-4f;

    glm::vec3 onGround(const glm::vec3& vector) { return { vector.x, 0.0f, vector.z }; }

    glm::vec3 directionOrZero(const glm::vec3& vector)
    {
        const float length = glm::length(vector);
        return length > MIN_DIRECTION_LENGTH ? vector / length : glm::vec3(0.0f);
    }

    // Como apuntarHacia de la maquina de estados: la direccion sirve para disparar y la rotacion para dibujar
    void faceDirection(Personaje& player, const glm::vec3& direction)
    {
        if (glm::length(direction) < MIN_DIRECTION_LENGTH)
            return;
        player.setDireccion(direction);
        float angleY = std::atan2(direction.x, direction.z);
        if (angleY < 0.0f)
            angleY += glm::two_pi<float>();   // en [0, 2pi), como la maquina de estados, para que el replay gire igual
        player.setRotacion(glm::vec3(0.0f, angleY, 0.0f));
    }

    void stopMoving(Personaje& player)
    {
        player.borrarEstado(EstadoPersonaje::VOLANDO);   // si no, el replay lo dibuja volando
        player.anadirEstado(EstadoPersonaje::IDLE);
    }

    void moveAlong(Personaje& player, const glm::vec3& direction, float deltaTime)
    {
        player.moverse(direction * MAGE_SPEED * deltaTime);
    }

    // Sin pasarse del punto: si no, el mago temblaria alrededor de el
    void moveToward(Personaje& player, const glm::vec3& target, float deltaTime)
    {
        const glm::vec3 offset = onGround(target - player.getPosicion());
        const float distance = glm::length(offset);
        // Esto corrige los movimientos raros de la maquina de estados
        const float stepLength = std::min(MAGE_SPEED * deltaTime, distance); 
        if (stepLength > MIN_DIRECTION_LENGTH)
            player.moverse(offset / distance * stepLength);
        else
            stopMoving(player);
    }

    // Detras del obstaculo visto desde el rival, con el cuerpo del mago y un margen de hueco
    glm::vec3 coverBehind(const CylinderCollider& obstacle, const glm::vec3& rivalPosition, float playerRadius)
    {
        const glm::vec3 awayFromRival = directionOrZero(onGround(obstacle.center - rivalPosition));
        return obstacle.center + awayFromRival * (obstacle.radius + playerRadius + COVER_MARGIN);
    }
}

TacticController::TacticController(const CombatSimulation& simulation, size_t playerIndex)
    : m_simulation(simulation), m_playerIndex(playerIndex)
{
}

void TacticController::setTactic(Tactic tactic)
{
    m_tactic = tactic;
    m_hasPendingWandSwitch = (tactic == Tactic::SwitchWand);   // una vez por decision, no una por tick
}

size_t TacticController::rivalIndex() const
{
    return m_simulation.opponentIndexOf(m_playerIndex);
}

void TacticController::actualizar(Personaje& player, float deltaTime)
{
    const Personaje& rival = m_simulation.getPlayer(rivalIndex());
    const glm::vec3 towardRival = directionOrZero(onGround(rival.getPosicion() - player.getPosicion()));
    const glm::vec3 rightOfRivalLine(-towardRival.z, 0.0f, towardRival.x);   // la misma "derecha" que la observacion

    faceDirection(player, towardRival);   // todas miran al rival; ATACAR afina la punteria

    switch (m_tactic)
    {
    case Tactic::MoveCloser:  moveAlong(player, towardRival, deltaTime); break;
    case Tactic::MoveAway:    moveAlong(player, -towardRival, deltaTime); break;
    case Tactic::CircleLeft:  moveAlong(player, -rightOfRivalLine, deltaTime); break;
    case Tactic::CircleRight: moveAlong(player, rightOfRivalLine, deltaTime); break;
    case Tactic::TakeCover:   moveToward(player, coverPoint(player, rival), deltaTime); break;
    case Tactic::Attack:      stopMoving(player); attack(player, rival); break;
    case Tactic::SwitchWand:  stopMoving(player); switchWandOnce(player); break;
    case Tactic::StandStill:  stopMoving(player); break;
    }
}

void TacticController::attack(Personaje& player, const Personaje& rival)
{
    const Varita* wand = player.getVaritaActual();
    const HechizosGestor* spells = player.getGestorHechizos();
    if (wand == nullptr || spells == nullptr || !wand->estaLista())
        return;
    faceDirection(player, anticipatedAim(player, rival, wand->getVelocidadProximoHechizo(*spells)));
    if (player.dispararVaritaActual())
        ++m_shotsFired;
}

void TacticController::switchWandOnce(Personaje& player)
{
    if (!m_hasPendingWandSwitch)
        return;
    m_hasPendingWandSwitch = false;
    const int wandCount = static_cast<int>(player.getVaritas().size());
    if (wandCount > 0)
        player.cambiarVarita((player.getIndiceVaritaActual() + 1) % wandCount);
}

// Mas alla de la siguiente decision (asumiendo que es 0,5 s) el rival puede cambiar de rumbo: adelantarse mas manda la bala
// lejisimos cuando el hechizo es lento, madre mia el bug xD, al ultimo momento detectado
constexpr float MAX_LEAD_SECONDS = 0.5f;

// Hacia donde estara el rival cuando llegue el hechizo, como calcularDireccionAnticipada del rival
glm::vec3 TacticController::anticipatedAim(const Personaje& player, const Personaje& rival, float spellSpeed) const
{
    const glm::vec3 towardRival = onGround(rival.getPosicion() - player.getPosicion());
    if (spellSpeed <= 0.0f)
        return directionOrZero(towardRival);
    const float flightSeconds = glm::length(towardRival) / spellSpeed;
    const float leadSeconds = std::min(flightSeconds, MAX_LEAD_SECONDS);
    const glm::vec3 rivalVelocity = onGround(m_simulation.getPlayerVelocity(rivalIndex()));
    return directionOrZero(towardRival + rivalVelocity * leadSeconds);
}

// El escondite mas cercano al que se puede llegar. Fuera de la arena tambien hay obstaculos (columnas,
// rocas y arboles del borde), y sus escondites caen donde keepPlayersInsideArena no deja ir
glm::vec3 TacticController::coverPoint(const Personaje& player, const Personaje& rival) const
{
    const float reachableRadius = m_simulation.getArenaRadius() - player.getRadio();   // el mismo limite que keepPlayersInsideArena
    glm::vec3 nearestCover = player.getPosicion();   // si no hay ningun escondite, se queda donde esta
    float nearestDistance = std::numeric_limits<float>::infinity();
    for (const CylinderCollider& obstacle : m_simulation.getObstacles())
    {
        const glm::vec3 cover = coverBehind(obstacle, rival.getPosicion(), player.getRadio());
        const bool isInsideArena = glm::length(onGround(cover)) <= reachableRadius;
        const float distance = glm::length(onGround(cover - player.getPosicion()));
        if (isInsideArena && distance < nearestDistance)
        {
            nearestDistance = distance;
            nearestCover = cover;
        }
    }
    return nearestCover;   // la altura no cuenta: moveToward va por el suelo
}