#include "ObservationBuilder.h"
#include "CombatSimulation.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <glm/gtc/constants.hpp>

namespace
{
    constexpr float RAY_RANGE = 20.0f;   // mas alla cuenta como libre (1): para moverse importa lo cercano
    constexpr float NO_HIT = std::numeric_limits<float>::infinity();
    constexpr float MAGE_MAX_SPEED = 4.0f;          // velocidadMovimiento de la maquina de estados
    constexpr float MIN_DIRECTION_LENGTH = 1e-4f;
    constexpr int   MAX_WANDS = 4;                  // Personaje::MAX_VARITAS
    constexpr float SPELL_VIEW_DISTANCE = 20.0f;   // lo que hay que esquivar esta cerca: mas lejos se satura en 1

    float clampToUnit(float value) { return std::clamp(value, -1.0f, 1.0f); }
    float clampToFraction(float value) { return std::clamp(value, 0.0f, 1.0f); }

    // Ejes del mago en el suelo: forward hacia donde mira y right a su derecha
    struct LocalAxes
    {
        glm::vec2 forward;
        glm::vec2 right;

        // Un vector del mundo como lo ve el mago: (a su derecha, delante)
        glm::vec2 toLocal(const glm::vec2& onGround) const
        {
            return { glm::dot(onGround, right), glm::dot(onGround, forward) };
        }

        glm::vec2 toLocal(const glm::vec3& worldVector) const
        {
            return toLocal(glm::vec2(worldVector.x, worldVector.z));
        }
    };

    LocalAxes axesOf(const Personaje& player)
    {
        glm::vec2 forward(player.getDireccion().x, player.getDireccion().z);
        if (glm::length(forward) < MIN_DIRECTION_LENGTH)
            forward = glm::vec2(0.0f, 1.0f);   // mirando a +z, como empieza Personaje
        forward = glm::normalize(forward);
        return { forward, glm::vec2(-forward.y, forward.x) };
    }

    void appendLocalVector(std::vector<float>& observation, const glm::vec2& localVector, float largestExpectedLength)
    {
        observation.push_back(clampToUnit(localVector.x / largestExpectedLength));
        observation.push_back(clampToUnit(localVector.y / largestExpectedLength));
    }

    const Varita* activeWandOf(const Personaje& player)
    {
        const int wandIndex = player.getIndiceVaritaActual();
        return wandIndex >= 0 ? &player.getVaritas()[wandIndex] : nullptr;
    }

    float manaFraction(const Varita* wand)
    {
        return (wand && wand->getManaMax() > 0.0f) ? clampToFraction(wand->getManaActual() / wand->getManaMax()) : 0.0f;
    }

    // Lo que le falta a la varita para estar lista, como fraccion de su espera mas larga
    float cooldownFraction(const Varita* wand)
    {
        if (!wand)
            return 1.0f;
        const float longestWait = std::max(wand->getCastDelay(), wand->getRechargeTime());
        return longestWait > 0.0f ? clampToFraction(wand->getTiempoEspera() / longestWait) : 0.0f;
    }

    float lifeFraction(const Personaje& player)
    {
        return clampToFraction(player.getVida() / player.getVidaMax());
    }

    // 1 si el rival me mira de frente, -1 si me da la espalda (coseno del angulo)
    float rivalFacingMe(const Personaje& rival, const Personaje& player)
    {
        const glm::vec3 fromRivalToMe = player.getPosicion() - rival.getPosicion();
        const glm::vec2 towardMe(fromRivalToMe.x, fromRivalToMe.z);
        if (glm::length(towardMe) < MIN_DIRECTION_LENGTH)
            return 1.0f;
        return clampToUnit(glm::dot(axesOf(rival).forward, glm::normalize(towardMe)));
    }

    float fastestSpellSpeed(const HechizosGestor& spells)
    {
        float fastest = 0.0f;
        for (const auto& [spellId, spellTemplate] : spells.getCatalogoHechizos())
            fastest = std::max(fastest, spellTemplate.speed);
        return fastest;
    }

    std::vector<const Hechizo*> nearestSpells(const HechizosGestor& spells, const glm::vec3& position, int maxCount)
    {
        std::vector<const Hechizo*> spellsInFlight;
        for (const std::unique_ptr<Hechizo>& spell : spells.getActiveHechizos())   // es toda la pool: hay que filtrar
            if (spell->IsActive())
                spellsInFlight.push_back(spell.get());

        auto isCloser = [&position](const Hechizo* first, const Hechizo* second)
            {
                return glm::length(first->getPosition() - position) < glm::length(second->getPosition() - position);
            };

        const size_t keptCount = std::min(spellsInFlight.size(), static_cast<size_t>(maxCount));
        std::partial_sort(spellsInFlight.begin(), spellsInFlight.begin() + keptCount, spellsInFlight.end(), isCloser);
        spellsInFlight.resize(keptCount);
        return spellsInFlight;
    }

    void appendSpells(std::vector<float>& observation, const CombatSimulation& simulation, size_t playerIndex, const LocalAxes& axes)
    {
        const Personaje& player = simulation.getPlayer(playerIndex);
        const int rivalId = simulation.getPlayer(simulation.opponentIndexOf(playerIndex)).getId();
        const glm::vec3 playerVelocity = simulation.getPlayerVelocity(playerIndex);
        const float largestRelativeSpeed = fastestSpellSpeed(simulation.getSpells()) + MAGE_MAX_SPEED;

        const std::vector<const Hechizo*> spells = nearestSpells(simulation.getSpells(), player.getPosicion(), ObservationLayout::SPELL_COUNT);
        for (const Hechizo* spell : spells)
        {
            appendLocalVector(observation, axes.toLocal(spell->getPosition() - player.getPosicion()), SPELL_VIEW_DISTANCE);
            appendLocalVector(observation, axes.toLocal(spell->getVelocityVector() - playerVelocity), largestRelativeSpeed);
            observation.push_back(spell->getLanzador() == rivalId ? 1.0f : 0.0f);
            observation.push_back(clampToFraction(spell->getDamage() / player.getVidaMax()));
            observation.push_back(1.0f);   // existe
        }

        // Huecos sin hechizo: todo a cero, tambien "existe"
        const int missingSpells = ObservationLayout::SPELL_COUNT - static_cast<int>(spells.size());
        observation.insert(observation.end(), missingSpells * ObservationLayout::VALUES_PER_SPELL, 0.0f);
    }

    // Rayo origin + t * direction (direction de longitud 1): sustituido en |punto - centro| = radio
// da t^2 + 2*halfLinearTerm*t + constantTerm = 0. La raiz pequeña es donde entra en el circulo
    float rayDistanceToCircle(const glm::vec2& origin, const glm::vec2& direction, const glm::vec2& center, float radius)
    {
        const glm::vec2 fromCenter = origin - center;
        const float halfLinearTerm = glm::dot(fromCenter, direction);
        const float constantTerm = glm::dot(fromCenter, fromCenter) - radius * radius;
        if (constantTerm <= 0.0f)
            return 0.0f;                                  // ya esta dentro
        const float discriminant = halfLinearTerm * halfLinearTerm - constantTerm;
        if (discriminant < 0.0f)
            return NO_HIT;                                // pasa de largo
        const float distance = -halfLinearTerm - std::sqrt(discriminant);
        return distance >= 0.0f ? distance : NO_HIT;      // el circulo esta detras
    }

    // Desde dentro de la arena (centro en el origen) hasta su borde: la raiz grande de la misma ecuacion
    float rayDistanceToArenaEdge(const glm::vec2& origin, const glm::vec2& direction, float arenaRadius)
    {
        const float halfLinearTerm = glm::dot(origin, direction);
        const float constantTerm = glm::dot(origin, origin) - arenaRadius * arenaRadius;   // negativo: esta dentro
        return -halfLinearTerm + std::sqrt(std::max(0.0f, halfLinearTerm * halfLinearTerm - constantTerm));
    }

    float rayDistanceToFirstHit(const CombatSimulation& simulation, const glm::vec2& origin, const glm::vec2& direction)
    {
        float nearestHit = rayDistanceToArenaEdge(origin, direction, simulation.getArenaRadius());
        for (const CylinderCollider& obstacle : simulation.getObstacles())
        {
            const glm::vec2 obstacleCenter(obstacle.center.x, obstacle.center.z);
            nearestHit = std::min(nearestHit, rayDistanceToCircle(origin, direction, obstacleCenter, obstacle.radius));
        }
        return nearestHit;
    }

    void appendEnvironment(std::vector<float>& observation, const CombatSimulation& simulation, size_t playerIndex, const LocalAxes& axes)
    {
        const glm::vec3 playerPosition = simulation.getPlayer(playerIndex).getPosicion();
        const glm::vec2 position(playerPosition.x, playerPosition.z);

        for (int ray = 0; ray < ObservationLayout::RAY_COUNT; ++ray)
        {
            const float angle = ray * glm::two_pi<float>() / ObservationLayout::RAY_COUNT;   // 0 = delante, despues hacia la derecha
            const glm::vec2 direction = axes.forward * std::cos(angle) + axes.right * std::sin(angle);
            observation.push_back(clampToFraction(rayDistanceToFirstHit(simulation, position, direction) / RAY_RANGE));
        }

        const float arenaRadius = simulation.getArenaRadius();
        const float distanceFromCenter = glm::length(position);
        observation.push_back(clampToFraction((arenaRadius - distanceFromCenter) / arenaRadius));

        const glm::vec2 towardCenter = distanceFromCenter > MIN_DIRECTION_LENGTH ? -position / distanceFromCenter : glm::vec2(0.0f);
        appendLocalVector(observation, axes.toLocal(towardCenter), 1.0f);   // ya mide 1
    }

    void appendOwnState(std::vector<float>& observation, const CombatSimulation& simulation, size_t playerIndex, const LocalAxes& axes)
    {
        const Personaje& player = simulation.getPlayer(playerIndex);
        const Varita* wand = activeWandOf(player);

        appendLocalVector(observation, axes.toLocal(simulation.getPlayerVelocity(playerIndex)), MAGE_MAX_SPEED);
        observation.push_back(lifeFraction(player));
        observation.push_back(manaFraction(wand));
        observation.push_back(cooldownFraction(wand));
        for (int wandSlot = 0; wandSlot < MAX_WANDS; ++wandSlot)
            observation.push_back(wandSlot == player.getIndiceVaritaActual() ? 1.0f : 0.0f);

        const bool canFireNow = wand && wand->estaLista() && wand->puedeAtacarObjetivo(0.0f, simulation.getSpells());
        observation.push_back(canFireNow ? 1.0f : 0.0f);
    }

    void appendRivalState(std::vector<float>& observation, const CombatSimulation& simulation, size_t playerIndex, const LocalAxes& axes)
    {
        const size_t rivalIndex = simulation.opponentIndexOf(playerIndex);
        const Personaje& player = simulation.getPlayer(playerIndex);
        const Personaje& rival = simulation.getPlayer(rivalIndex);
        const float arenaDiameter = 2.0f * simulation.getArenaRadius();

        const glm::vec3 towardRival = rival.getPosicion() - player.getPosicion();
        appendLocalVector(observation, axes.toLocal(towardRival), arenaDiameter);
        observation.push_back(clampToFraction(glm::length(glm::vec2(towardRival.x, towardRival.z)) / arenaDiameter));

        // Como mucho los dos a toda velocidad en sentidos opuestos
        const glm::vec3 relativeVelocity = simulation.getPlayerVelocity(rivalIndex) - simulation.getPlayerVelocity(playerIndex);
        appendLocalVector(observation, axes.toLocal(relativeVelocity), 2.0f * MAGE_MAX_SPEED);

        observation.push_back(lifeFraction(rival));
        observation.push_back(manaFraction(activeWandOf(rival)));
        observation.push_back(rivalFacingMe(rival, player));
        observation.push_back(simulation.hasLineOfSight(player.getPosicion(), rival.getPosicion()) ? 1.0f : 0.0f);
    }
}

std::vector<float> buildObservation(const CombatSimulation& simulation, size_t playerIndex)
{
    const LocalAxes axes = axesOf(simulation.getPlayer(playerIndex));
    std::vector<float> observation;
    observation.reserve(ObservationLayout::SIZE);

    appendOwnState(observation, simulation, playerIndex, axes);
    appendRivalState(observation, simulation, playerIndex, axes);
    appendSpells(observation, simulation, playerIndex, axes);
    appendEnvironment(observation, simulation, playerIndex, axes);                                   // 4.4a-3
    observation.push_back(simulation.getRemainingTimeFraction());
    return observation;
}