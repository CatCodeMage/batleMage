#include "WandEvolution.h"
#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <nlohmann/json.hpp>
#include <iterator>
#include "RivalPool.h"
#include <chrono>
#include <format>
#include <iostream>
#include <deque>
#include <atomic>
#include <unordered_set>

namespace
{
    constexpr const char* SELF_CAST_TYPE = "self";
    constexpr const char* MODIFIER_TYPE = "modifier";
    constexpr const char* MULTICAST_TYPE = "multicast";
    constexpr const char* RESET_TYPE = "reset";
    constexpr int SPELL_DRAW_CHANGE = -1;     // un hechizo gasta el robo que lo saca
    constexpr int MODIFIER_DRAW_CHANGE = 0;   // un modificador no gasta robo: se lee la carta siguiente
    constexpr float LIFE_BALANCE_WEIGHT = 0.5f;   // menos que una victoria: ganar sigue siendo lo que mas cuenta

    enum class Mutation { ChangeCard, InsertCard, RemoveCard, SwapCards };

    nlohmann::json readJsonFile(const std::filesystem::path& file)
    {
        std::ifstream in(file);
        if (!in)
            throw std::runtime_error("no se puede abrir " + file.string());
        return nlohmann::json::parse(in);
    }

    bool isCastOnSelf(const nlohmann::json& spell)
    {
        return spell.at("cast_type").get<std::string>() == SELF_CAST_TYPE;
    }

    // Los 17 que el replay dibuja con su propio efecto: markSpellEffect (jsonManager.cpp), las zonas
    // de spells_zone.json con modelo propio (ZonaReplay.h) y la curacion, que no tiene proyectil y se ve
    // con las particulas healing_cross y healing_aura.
    // Los demas salen con el modelo simple, una esfera: la evolucion no los usa
    const std::unordered_set<std::string> SPELLS_WITH_OWN_VISUAL_EFFECT = {
        "ice_lance", "fire_ball", "lightning_bolt", "earth_spike", "wind_blade", "water_jet",
        "dagger_barrage", "bomb", "meteor", "thunder_storm", "arcane_nova", "frost_nova", "arcane_ray",
        "tornado", "fire_wall", "dragon_breath",
        "healing"
    };

    bool hasOwnVisualEffect(const std::string& spellName)
    {
        return SPELLS_WITH_OWN_VISUAL_EFFECT.contains(spellName);
    }

    // Los de ataque van a attackSpells; los que el mago se lanza a si mismo (healing), con las demas cartas
    void addSpellsWithOwnVisualEffect(const std::filesystem::path& spellsFile, WandCardCatalog& catalog)
    {
        try
        {
            const nlohmann::json spells = readJsonFile(spellsFile);   // en una variable: items() no alarga la vida de un temporal
            for (const auto& namedSpell : spells.items())
            {
                if (!hasOwnVisualEffect(namedSpell.key()))
                    continue;

                catalog.drawChangeByCard[namedSpell.key()] = SPELL_DRAW_CHANGE;
                if (isCastOnSelf(namedSpell.value()))
                    catalog.otherCards.push_back(namedSpell.key());
                else
                    catalog.attackSpells.push_back(namedSpell.key());
            }
        }
        catch (const nlohmann::json::exception& error)
        {
            throw std::runtime_error(spellsFile.string() + ": " + error.what());
        }
    }

    int drawChangeOfCard(const nlohmann::json& card, const std::string& cardName, const std::filesystem::path& cardsFile)
    {
        const std::string cardType = card.at("type").get<std::string>();
        if (cardType == MODIFIER_TYPE)
            return MODIFIER_DRAW_CHANGE;
        if (cardType == MULTICAST_TYPE)
            return card.at("draws").get<int>() - 1;   // como CartaMulticast::aplicar
        throw std::runtime_error(cardsFile.string() + ": \"" + cardName + "\" es de tipo \"" + cardType +
            "\"; se esperaba \"modifier\" o \"multicast\"");
    }

    size_t randomIndexBelow(size_t count, std::mt19937& random)   // de 0 a count - 1
    {
        return std::uniform_int_distribution<size_t>(0, count - 1)(random);
    }

    const std::string& pickRandomCard(const std::vector<std::string>& cards, std::mt19937& random)
    {
        return cards[randomIndexBelow(cards.size(), random)];
    }

    // Todas las cartas con la misma probabilidad, sean de ataque o no
    const std::string& pickAnyCard(const WandCardCatalog& catalog, std::mt19937& random)
    {
        const size_t cardIndex = randomIndexBelow(catalog.attackSpells.size() + catalog.otherCards.size(), random);
        const bool isFromAttackSpells = cardIndex < catalog.attackSpells.size();
        return isFromAttackSpells ? catalog.attackSpells[cardIndex] : catalog.otherCards[cardIndex - catalog.attackSpells.size()]; 
    }

    bool isAttackSpell(const std::string& card, const WandCardCatalog& catalog)
    {
        return std::ranges::find(catalog.attackSpells, card) != catalog.attackSpells.end();
    }

    bool isSpell(const std::string& card, const WandCardCatalog& catalog)   // de ataque o healing
    {
        return catalog.drawChangeByCard.at(card) == SPELL_DRAW_CHANGE;
    }

    bool endsWithAttackSpell(const WandGenome& genome, const WandCardCatalog& catalog)
    {
        return !genome.cards.empty() && isAttackSpell(genome.cards.back(), catalog);
    }

    // Lee la varita disparo a disparo como LanzadorHechizos::leerCartas, sin contar el mana: cada disparo empieza
    // con 1 robo. Devuelve los robos que el ultimo disparo no llega a gastar porque se acaban las cartas
    // (modificadores al final o un multicast con menos hechizos detras que sus robos): gastan mana sin disparar
    int drawsLeftWithoutCards(const WandGenome& genome, const WandCardCatalog& catalog)
    {
        int pendingDraws = 0;
        for (const std::string& card : genome.cards)
        {
            const bool startsNewShot = pendingDraws == 0;
            if (startsNewShot)
                pendingDraws = 1;
            pendingDraws += catalog.drawChangeByCard.at(card);
        }
        return pendingDraws;
    }

    // Con la varita llena y robos sin gastar siempre queda alguno: con solo hechizos cada disparo es una carta
    void eraseLastNonSpell(WandGenome& genome, const WandCardCatalog& catalog)
    {
        const auto lastNonSpell = std::find_if(genome.cards.rbegin(), genome.cards.rend(),
            [&](const std::string& card) { return !isSpell(card, catalog); });
        genome.cards.erase(std::next(lastNonSpell).base());
    }

    // Despues de crear, cruzar o mutar: de 1 a MAX_WAND_CARDS cartas, ningun robo sin gastar
    // y la ultima carta es un hechizo de ataque
    void repairWandGenome(WandGenome& genome, const WandCardCatalog& catalog, std::mt19937& random)
    {
        if (genome.cards.size() > MAX_WAND_CARDS)
            genome.cards.resize(MAX_WAND_CARDS);

        // Faltan hechizos: se anaden al final si caben; si no, se quita el ultimo modificador o multicast
        while (drawsLeftWithoutCards(genome, catalog) > 0)
        {
            if (genome.cards.size() < MAX_WAND_CARDS)
                genome.cards.push_back(pickRandomCard(catalog.attackSpells, random));
            else
                eraseLastNonSpell(genome, catalog);
        }

        // Sin robos pendientes la ultima carta ya es un hechizo: aqui solo llegan la varita vacia y la que acaba en healing
        if (genome.cards.empty())
            genome.cards.push_back(pickRandomCard(catalog.attackSpells, random));
        else if (!endsWithAttackSpell(genome, catalog))
            genome.cards.back() = pickRandomCard(catalog.attackSpells, random);   // hechizo por hechizo: los robos siguen cuadrando
    }

    auto positionIn(std::vector<std::string>& cards, size_t index)
    {
        return cards.begin() + static_cast<std::ptrdiff_t>(index);
    }
}

std::vector<Mutation> possibleMutations(const WandGenome& genome)
{
    std::vector<Mutation> mutations = { Mutation::ChangeCard };
    if (genome.cards.size() < MAX_WAND_CARDS)
        mutations.push_back(Mutation::InsertCard);
    if (genome.cards.size() > 1)
    {
        mutations.push_back(Mutation::RemoveCard);
        mutations.push_back(Mutation::SwapCards);
    }
    return mutations;
}

WandCardCatalog readWandCardCatalog(const std::vector<std::filesystem::path>& spellsFiles, const std::filesystem::path& cardsFile)
{
    WandCardCatalog catalog;
    for (const std::filesystem::path& spellsFile : spellsFiles)
        addSpellsWithOwnVisualEffect(spellsFile, catalog);

    const nlohmann::json cards = readJsonFile(cardsFile);
    for (const auto& namedCard : cards.items())
    {
        // deck_reset vuelve al inicio del disparo y relee las cartas: drawsLeftWithoutCards no lo sabe contar
        const bool isDeckReset = namedCard.value().at("type").get<std::string>() == RESET_TYPE;
        if (isDeckReset)
            continue;
        catalog.otherCards.push_back(namedCard.key());
        catalog.drawChangeByCard[namedCard.key()] = drawChangeOfCard(namedCard.value(), namedCard.key(), cardsFile);
    }

    if (catalog.attackSpells.empty())
        throw std::runtime_error(spellsFiles.front().string() + ": ningun hechizo de ataque con efecto propio");
    return catalog;
}

WandGenome randomWandGenome(const WandCardCatalog& catalog, std::mt19937& random)
{
    const size_t cardCount = std::uniform_int_distribution<size_t>(1, MAX_WAND_CARDS)(random);
    WandGenome genome;
    for (size_t cardNumber = 0; cardNumber < cardCount; ++cardNumber)
        genome.cards.push_back(pickAnyCard(catalog, random));
    repairWandGenome(genome, catalog, random);
    return genome;
}

WandGenome mutateWandGenome(WandGenome genome, const WandCardCatalog& catalog, std::mt19937& random)
{
    const std::vector<Mutation> mutations = possibleMutations(genome);
    std::vector<std::string>& cards = genome.cards;
    switch (mutations[randomIndexBelow(mutations.size(), random)])
    {
    case Mutation::ChangeCard:
        cards[randomIndexBelow(cards.size(), random)] = pickAnyCard(catalog, random);
        break;
    case Mutation::InsertCard:
    {
        const size_t insertIndex = randomIndexBelow(cards.size() + 1, random);   // tambien al final
        cards.insert(positionIn(cards, insertIndex), pickAnyCard(catalog, random));
        break;
    }
    case Mutation::RemoveCard:
        cards.erase(positionIn(cards, randomIndexBelow(cards.size(), random)));
        break;
    case Mutation::SwapCards:
    {
        const size_t firstIndex = randomIndexBelow(cards.size(), random);   // en variables: asi el orden de sorteo es fijo
        const size_t secondIndex = randomIndexBelow(cards.size(), random);
        std::swap(cards[firstIndex], cards[secondIndex]);
        break;
    }
    }
    repairWandGenome(genome, catalog, random);
    return genome;
}

// Un corte en cada padre, asi el hijo puede tener otra longitud. Se conserva el orden: la varita lee las cartas en orden
WandGenome crossWandGenomes(const WandGenome& first, const WandGenome& second,
    const WandCardCatalog& catalog, std::mt19937& random)
{
    const size_t firstCut = randomIndexBelow(first.cards.size() + 1, random);   // de 0 a size: nada o todo tambien vale
    const size_t secondCut = randomIndexBelow(second.cards.size() + 1, random);

    WandGenome child;
    child.cards.assign(first.cards.begin(), first.cards.begin() + static_cast<std::ptrdiff_t>(firstCut));
    child.cards.insert(child.cards.end(), second.cards.begin() + static_cast<std::ptrdiff_t>(secondCut), second.cards.end());
    repairWandGenome(child, catalog, random);
    return child;
}

bool isValidWandGenome(const WandGenome& genome, const WandCardCatalog& catalog)
{
    const bool hasAllowedLength = !genome.cards.empty() && genome.cards.size() <= MAX_WAND_CARDS;
    return hasAllowedLength && drawsLeftWithoutCards(genome, catalog) == 0 && endsWithAttackSpell(genome, catalog);
}

std::string describeCards(const std::vector<std::string>& cards)
{
    std::string description;
    for (const std::string& card : cards)
        description += (description.empty() ? "" : " ") + card;
    return description;
}

EvaluationResult evaluateWand(const WandGenome& genome, const std::vector<WandGenome>& rivalGenomes,
    std::shared_ptr<const PolicyWeights> policy, const TrainingSettings& settings, int episodes, unsigned seed)
{
    if (rivalGenomes.empty())   // sin rivales, evaluatePolicy daria a los dos la varita del JSON e ignoraria genome
        throw std::invalid_argument("evaluateWand: hace falta al menos una varita rival (vacia = la del JSON)");

    RivalPool sameNetwork(RivalMix{ 1.0f, 0.0f }, 0);
    sameNetwork.setCurrentPolicy(policy);
    std::vector<WandCardOverrides> wandCardsCycle;
    for (const WandGenome& rivalGenome : rivalGenomes)
        wandCardsCycle.push_back({ genome.cards, rivalGenome.cards });
    return evaluatePolicy(*policy, settings, &sameNetwork, episodes, seed, wandCardsCycle);
}

float wandFitness(const EvaluationResult& result)
{
    const float winBalance = result.winFraction - result.lossFraction;
    const float lifeBalance = result.meanLifeLostByRival - result.meanLifeLostByLearner;
    return winBalance + LIFE_BALANCE_WEIGHT * lifeBalance;
}


namespace
{
    constexpr unsigned FIRST_EVOLUTION_EPISODE_SEED = 5000000;   // lejos de 1000003, la de las otras evaluaciones

    struct ScoredWand
    {
        WandGenome genome;
        EvaluationResult result;
        float fitness = 0.0f;
    };

    struct GenerationStats
    {
        float meanFitness = 0.0f;
        float meanDrawFraction = 0.0f;
    };

    // Todas con las mismas semillas: asi la diferencia entre dos varitas no es suerte de los combates.
    // Devuelve la lista ordenada de mejor a peor
    std::vector<ScoredWand> evaluatePopulation(const std::vector<WandGenome>& population,
        const std::vector<WandGenome>& rivalGenomes, const std::shared_ptr<const PolicyWeights>& policy,
        const TrainingSettings& environmentSettings, int episodesPerWand, unsigned firstEpisodeSeed)
    {
        std::vector<ScoredWand> rankedWands;
        for (const WandGenome& genome : population)
        {
            const EvaluationResult result = evaluateWand(genome, rivalGenomes, policy, environmentSettings,
                episodesPerWand, firstEpisodeSeed);
            rankedWands.push_back({ genome, result, wandFitness(result) });
        }
        std::ranges::stable_sort(rankedWands, std::ranges::greater{}, &ScoredWand::fitness);
        return rankedWands;
    }

    GenerationStats summarizeGeneration(const std::vector<ScoredWand>& rankedWands)
    {
        GenerationStats stats;
        for (const ScoredWand& wand : rankedWands)
        {
            stats.meanFitness += wand.fitness;
            stats.meanDrawFraction += wand.result.drawFraction;
        }
        const float wandCount = static_cast<float>(rankedWands.size());
        stats.meanFitness /= wandCount;
        stats.meanDrawFraction /= wandCount;
        return stats;
    }

    // La lista esta ordenada de mejor a peor: gana el participante con el indice mas bajo
    const WandGenome& pickByTournament(const std::vector<ScoredWand>& rankedWands, int tournamentSize, std::mt19937& random)
    {
        size_t winnerIndex = rankedWands.size() - 1;
        for (int participant = 0; participant < tournamentSize; ++participant)
            winnerIndex = std::min(winnerIndex, randomIndexBelow(rankedWands.size(), random));
        return rankedWands[winnerIndex].genome;
    }

    WandGenome breedChild(const std::vector<ScoredWand>& rankedWands, const WandCardCatalog& catalog,
        const WandEvolutionSettings& settings, std::mt19937& random)
    {
        const WandGenome& firstParent = pickByTournament(rankedWands, settings.tournamentSize, random);
        const bool crossesParents = std::uniform_real_distribution<float>(0.0f, 1.0f)(random) < settings.crossoverProbability;
        const WandGenome child = crossesParents
            ? crossWandGenomes(firstParent, pickByTournament(rankedWands, settings.tournamentSize, random), catalog, random)
            : firstParent;
        return mutateWandGenome(child, catalog, random);
    }

    // Las elites se vuelven a evaluar con las semillas de la generacion siguiente: una elite con suerte no dura
    std::vector<WandGenome> nextGeneration(const std::vector<ScoredWand>& rankedWands, const WandCardCatalog& catalog,
        const WandEvolutionSettings& settings, std::mt19937& random)
    {
        std::vector<WandGenome> population;
        for (int eliteRank = 0; eliteRank < settings.eliteCount; ++eliteRank)
            population.push_back(rankedWands[eliteRank].genome);
        while (population.size() < static_cast<size_t>(settings.populationSize))
            population.push_back(breedChild(rankedWands, catalog, settings, random));
        return population;
    }

    // La varita original se queda siempre: sin ella, la evolucion podria olvidar como ganarle
    std::vector<WandGenome> rivalsForGeneration(const std::deque<WandGenome>& hallOfFame)
    {
        std::vector<WandGenome> rivals = { WandGenome{} };
        rivals.insert(rivals.end(), hallOfFame.begin(), hallOfFame.end());
        return rivals;
    }

    // La mejor de la generacion entra si no esta ya; con el salon lleno sale la mas antigua
    void addToHallOfFame(std::deque<WandGenome>& hallOfFame, const WandGenome& champion, int hallOfFameSize)
    {
        const bool isAlreadyIn = std::ranges::any_of(hallOfFame,
            [&](const WandGenome& member) { return member.cards == champion.cards; });
        if (isAlreadyIn)
            return;
        hallOfFame.push_back(champion);
        if (hallOfFame.size() > static_cast<size_t>(hallOfFameSize))
            hallOfFame.pop_front();
    }

    void writeLogHeader(std::ofstream& log)
    {
        log << "generation,best_fitness,mean_fitness,best_wins,best_losses,best_draws,mean_draws,seconds,best_cards\n";
    }

    void writeLogLine(std::ofstream& log, int generation, const std::vector<ScoredWand>& rankedWands,
        const GenerationStats& stats, double seconds)
    {
        const ScoredWand& best = rankedWands.front();
        log << generation << ',' << best.fitness << ',' << stats.meanFitness << ','
            << best.result.winFraction << ',' << best.result.lossFraction << ',' << best.result.drawFraction << ','
            << stats.meanDrawFraction << ',' << seconds << ',' << describeCards(best.genome.cards) << '\n';
        log.flush();   // si se corta de noche, lo escrito hasta entonces se conserva
    }

    // Se reescribe en cada generacion por el mismo motivo
    void writeBestWands(const std::filesystem::path& bestWandsFile, int generation,
        const std::vector<ScoredWand>& bestWands, const std::deque<WandGenome>& hallOfFame)
    {
        nlohmann::json bestWandsJson = nlohmann::json::array();
        for (const ScoredWand& wand : bestWands)
            bestWandsJson.push_back({ { "cards", wand.genome.cards },{ "fitness", wand.fitness },
                { "wins", wand.result.winFraction },{ "losses", wand.result.lossFraction },
                { "draws", wand.result.drawFraction } });

        nlohmann::json hallOfFameCards = nlohmann::json::array();
        for (const WandGenome& member : hallOfFame)
            hallOfFameCards.push_back(member.cards);
        std::ofstream out(bestWandsFile);
        out << nlohmann::json{ { "generation", generation },{ "wands", bestWandsJson },
            { "hallOfFame", hallOfFameCards } }.dump(2) << '\n';
    }

    // De mejor a peor, saltando las repetidas (mismas cartas en el mismo orden: el orden importa).
    // Si la generacion tiene pocas varitas distintas, devuelve menos
    std::vector<ScoredWand> bestDistinctWands(const std::vector<ScoredWand>& rankedWands, int wandCount)
    {
        std::vector<ScoredWand> distinctWands;
        for (const ScoredWand& wand : rankedWands)
        {
            if (distinctWands.size() == static_cast<size_t>(wandCount)) break;
            const bool isRepeated = std::ranges::any_of(distinctWands,
                [&](const ScoredWand& chosen) { return chosen.genome.cards == wand.genome.cards; });
            if (!isRepeated) distinctWands.push_back(wand);
        }
        return distinctWands;
    }

    void printBestWands(const std::vector<ScoredWand>& bestWands)
    {
        for (size_t rank = 0; rank < bestWands.size(); ++rank)
            std::cout << std::format("[Varitas IA] {}: aptitud {:+.3f}: {}\n",
                rank + 1, bestWands[rank].fitness, describeCards(bestWands[rank].genome.cards));
    }

    void printGenerationSummary(int generation, size_t rivalCount, const std::vector<ScoredWand>& rankedWands,
        const GenerationStats& stats, double seconds)
    {
        const ScoredWand& best = rankedWands.front();
        std::cout << std::format("[4.9f] generacion {:3} ({} rivales): mejor {:+.3f} (ganadas {:.2f}, empates {:.2f}), "
            "media {:+.3f}, empates medios {:.2f}, {:.0f} s: {}\n",
            generation, rivalCount, best.fitness, best.result.winFraction, best.result.drawFraction,
            stats.meanFitness, stats.meanDrawFraction, seconds, describeCards(best.genome.cards));
    }
}

std::vector<WandGenome> evolveWands(std::shared_ptr<const PolicyWeights> policy, const TrainingSettings& environmentSettings,
    const WandCardCatalog& catalog, const WandEvolutionSettings& settings, WandEvolutionProgress& progress)
{
    std::filesystem::create_directories(settings.outputFolder);
    const std::filesystem::path logFile = settings.outputFolder / "evolution_log.csv";
    std::ofstream log(logFile);
    if (!log)
        throw std::runtime_error("no se puede escribir " + logFile.string());
    writeLogHeader(log);

    std::mt19937 random(settings.seed);
    std::vector<WandGenome> population;
    for (int wandNumber = 0; wandNumber < settings.populationSize; ++wandNumber)
        population.push_back(randomWandGenome(catalog, random));

    std::deque<WandGenome> hallOfFame;
    std::vector<ScoredWand> bestWands;
    for (int generation = 0; generation < settings.generations; ++generation)
    {
        const bool hasWandsToKeep = !bestWands.empty();   // Parar antes de acabar la primera generacion espera a que acabe
        if (progress.stopRequested && hasWandsToKeep)
        {
            std::cout << "[Varitas IA] parada en la generacion " << generation << " de " << settings.generations << '\n';
            break;
        }

        const auto startTime = std::chrono::steady_clock::now();
        // Semillas nuevas en cada generacion: ninguna varita gana solo por conocer unos combates concretos
        const unsigned firstEpisodeSeed = FIRST_EVOLUTION_EPISODE_SEED + static_cast<unsigned>(generation * settings.episodesPerWand);
        const std::vector<WandGenome> rivalGenomes = rivalsForGeneration(hallOfFame);
        const std::vector<ScoredWand> rankedWands = evaluatePopulation(population, rivalGenomes, policy, environmentSettings,
            settings.episodesPerWand, firstEpisodeSeed);
        const double elapsedSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();

        bestWands = bestDistinctWands(rankedWands, EVOLVED_WANDS_PER_MAGE);
        const GenerationStats stats = summarizeGeneration(rankedWands);
        writeLogLine(log, generation, rankedWands, stats, elapsedSeconds);
        writeBestWands(settings.outputFolder / "best_wands.json", generation, bestWands, hallOfFame);
        printGenerationSummary(generation, rivalGenomes.size(), rankedWands, stats, elapsedSeconds);

        addToHallOfFame(hallOfFame, rankedWands.front().genome, settings.hallOfFameSize);
        population = nextGeneration(rankedWands, catalog, settings, random);
        progress.generationsDone = generation + 1;
    }

    printBestWands(bestWands);
    std::vector<WandGenome> bestGenomes;
    for (const ScoredWand& wand : bestWands)
        bestGenomes.push_back(wand.genome);
    return bestGenomes;
}