#pragma once
#include <cstddef>
#include <glm/glm.hpp>
#include "controladorPersonaje.h"

class CombatSimulation;

// Las 8 tacticas de la etapa 1: la red elige una cada 0,25 s y TacticController la ejecuta en cada tick
enum class Tactic
{
    MoveCloser,    // ACERCARSE
    MoveAway,      // ALEJARSE
    CircleLeft,    // RODEAR_IZQUIERDA
    CircleRight,   // RODEAR_DERECHA
    TakeCover,     // CUBRIRSE
    Attack,        // ATACAR
    SwitchWand,    // CAMBIAR_VARITA
    StandStill     // QUIETO
};
constexpr int TACTIC_COUNT = 8;

class TacticController : public ControladorPersonaje
{
public:
    TacticController(const CombatSimulation& simulation, size_t playerIndex);

    void setTactic(Tactic tactic);
    Tactic getTactic() const { return m_tactic; }

    void actualizar(Personaje& player, float deltaTime) override;

    int getShotsFired() const { return m_shotsFired; }   // para la evaluacion (4.6b)
protected:
    const CombatSimulation& m_simulation;   // PolicyController (4.5) construye la observacion con ellos
    size_t m_playerIndex;

private:
    size_t rivalIndex() const;
    void attack(Personaje& player, const Personaje& rival);
    void switchWandOnce(Personaje& player);
    glm::vec3 anticipatedAim(const Personaje& player, const Personaje& rival, float spellSpeed) const;
    glm::vec3 coverPoint(const Personaje& player, const Personaje& rival) const;

    int m_shotsFired = 0;
    Tactic m_tactic = Tactic::StandStill;
    bool m_hasPendingWandSwitch = false;
};