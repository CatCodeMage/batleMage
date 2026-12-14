#pragma once
// Evolucion de varitas (4.9). Solo se compila en Entrenamiento|x64, como PolicyEvaluator
#include <filesystem>
#include <random>
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include "PolicyEvaluator.h"

// Una varita evolucionada: solo cambian sus cartas y su orden. El cuerpo (mana, recarga, capacidad) es el del JSON
struct WandGenome
{
    std::vector<std::string> cards;
};

// Las cartas que puede usar la evolucion
struct WandCardCatalog
{
    std::vector<std::string> attackSpells;   // salen disparados: toda varita acaba en uno
    std::vector<std::string> otherCards;     // curacion, modificadores y multicast
    // Cuanto cambia cada carta los robos pendientes del disparo, como Carta::aplicar:
    // hechizo -1, modificador 0, multicast robos - 1 (double_spell +1, triple_spell +2)
    std::unordered_map<std::string, int> drawChangeByCard;
};

// La "capacidad" de las varitas de combat_training.json; si no coincide, overrideWandCards lanza un error
constexpr size_t MAX_WAND_CARDS = 10;
constexpr int EVOLVED_WANDS_PER_MAGE = 4;   // una por hueco (Personaje::MAX_VARITAS)

WandCardCatalog readWandCardCatalog(const std::vector<std::filesystem::path>& spellsFiles, const std::filesystem::path& cardsFile);

WandGenome randomWandGenome(const WandCardCatalog& catalog, std::mt19937& random);
WandGenome mutateWandGenome(WandGenome genome, const WandCardCatalog& catalog, std::mt19937& random);
WandGenome crossWandGenomes(const WandGenome& first, const WandGenome& second,
    const WandCardCatalog& catalog, std::mt19937& random);

bool isValidWandGenome(const WandGenome& genome, const WandCardCatalog& catalog);
std::string describeCards(const std::vector<std::string>& cards);   // "speed_up lightning_bolt bounce"


// La red con esta varita, en un lado al azar, contra la misma red con cada varita rival por turnos (4.9f).
// Un genoma vacio es la varita del JSON: con rivalGenomes = { {} } es la medida del 4.9d
EvaluationResult evaluateWand(const WandGenome& genome, const std::vector<WandGenome>& rivalGenomes,
    std::shared_ptr<const PolicyWeights> policy, const TrainingSettings& settings, int episodes, unsigned seed);

// Ganadas - perdidas + 0,5 * diferencia de vida perdida: va de -1,5 a 1,5.
// La vida desempata cuando las dos varitas ganan casi siempre
float wandFitness(const EvaluationResult& result);


struct WandEvolutionSettings
{
    int generations = 30;
    int populationSize = 24;
    int eliteCount = 4;                  // pasan sin cambios a la siguiente generacion
    int tournamentSize = 3;
    int hallOfFameSize = 3;              // campeonas recientes que hacen de rival, ademas de la varita original
    float crossoverProbability = 0.7f;   // si no, el hijo parte de un solo padre; la mutacion se aplica siempre
    int episodesPerWand = 96;
    unsigned seed = 9;                   // la del algoritmo genetico; las de los combates cambian cada generacion
    std::filesystem::path outputFolder;  // evolution_log.csv y best_wands.json
};

// Lo que comparte la evolucion, en su hilo, con la pantalla de progreso
struct WandEvolutionProgress
{
    std::atomic<int> generationsDone = 0;
    std::atomic<bool> stopRequested = false;   // Parar: acaba la generacion en curso y se queda con las mejores hasta ahi
    std::atomic<bool> isFinished = false;
};

// Algoritmo genetico (4.9e). Cada generacion evalua todas las varitas con las mismas semillas y crea la siguiente
// con elitismo, torneo, cruce y mutacion. Devuelve las EVOLVED_WANDS_PER_MAGE mejores varitas distintas de la
// ultima generacion, de mejor a peor
std::vector<WandGenome> evolveWands(std::shared_ptr<const PolicyWeights> policy, const TrainingSettings& environmentSettings,
    const WandCardCatalog& catalog, const WandEvolutionSettings& settings, WandEvolutionProgress& progress);