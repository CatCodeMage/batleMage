#include "PolicyTrainer.h"
#include <numeric>

namespace
{
    // Recorre los pasos hacia atras: retorno = recompensa + gamma * retorno del paso siguiente
    void appendDiscountedReturns(const std::vector<float>& rewards, float discount, std::vector<float>& returns)
    {
        std::vector<float> episodeReturns(rewards.size());
        float returnFromHere = 0.0f;
        for (size_t step = rewards.size(); step-- > 0;)
        {
            returnFromHere = rewards[step] + discount * returnFromHere;
            episodeReturns[step] = returnFromHere;
        }
        returns.insert(returns.end(), episodeReturns.begin(), episodeReturns.end());
    }

    torch::Tensor toTensor(const std::vector<float>& values, int64_t rows, int64_t columns)
    {
        // clone: from_blob no copia y el vector no es de LibTorch
        return torch::from_blob(const_cast<float*>(values.data()), { rows, columns }, torch::kFloat32).clone();
    }
}

PolicyTrainer::PolicyTrainer(EnvironmentFactory createEnvironment, const std::vector<int>& hiddenSizes,
    const TrainerSettings& settings, const std::filesystem::path& weightsFile)
    : m_createEnvironment(std::move(createEnvironment)),
    m_settings(settings),
    m_shape(describeEnvironment(m_createEnvironment)),
    m_policy(m_shape.observationSize, hiddenSizes, m_shape.actionCountPerHead),
    m_optimizer(m_policy->parameters(), torch::optim::AdamWOptions(settings.learningRate).weight_decay(settings.weightDecay)),
    m_weightsFile(weightsFile)
{
    exportPlayingPolicy();   // el primer lote se juega con los pesos iniciales
}

PolicyTrainer::EnvironmentShape PolicyTrainer::describeEnvironment(const EnvironmentFactory& createEnvironment)
{
    const std::unique_ptr<Environment> environment = createEnvironment();
    return { environment->observationSize(), environment->actionCountPerHead() };
}

float PolicyTrainer::trainOneBatch(std::mt19937& random)
{
    const Experience experience = playBatch(random);
    updatePolicy(experience);
    exportPlayingPolicy();

    const float totalReturn = std::accumulate(experience.episodeReturns.begin(), experience.episodeReturns.end(), 0.0f);
    return totalReturn / experience.episodeReturns.size();
}

PolicyTrainer::Experience PolicyTrainer::playBatch(std::mt19937& random) const
{
    Experience experience;
    experience.actionsPerHead.resize(m_shape.actionCountPerHead.size());
    for (int episode = 0; episode < m_settings.episodesPerBatch; ++episode)
    {
        const std::unique_ptr<Environment> environment = m_createEnvironment();
        playEpisode(*environment, random, experience);
    }
    return experience;
}

void PolicyTrainer::playEpisode(Environment& environment, std::mt19937& random, Experience& experience) const
{
    std::vector<float> observation = environment.reset(random);
    std::vector<float> rewards;
    bool isFinished = false;
    while (!isFinished)
    {
        const std::vector<std::vector<float>> probabilitiesPerHead = m_playingPolicy->computeProbabilities(observation);
        std::vector<int> actionPerHead;
        for (size_t head = 0; head < probabilitiesPerHead.size(); ++head)
        {
            const int action = sampleIndex(probabilitiesPerHead[head], random);
            actionPerHead.push_back(action);
            experience.actionsPerHead[head].push_back(action);
        }
        experience.observations.insert(experience.observations.end(), observation.begin(), observation.end());

        const StepResult result = environment.step(actionPerHead);
        rewards.push_back(result.reward);
        observation = result.observation;
        isFinished = result.isFinished;
    }
    appendDiscountedReturns(rewards, m_settings.discount, experience.returns);
    experience.episodeReturns.push_back(std::accumulate(rewards.begin(), rewards.end(), 0.0f));
}

void PolicyTrainer::updatePolicy(const Experience& experience)
{
    constexpr double AVOID_DIVISION_BY_ZERO = 1e-8;
    const int64_t decisionCount = static_cast<int64_t>(experience.returns.size());

    const torch::Tensor observations = toTensor(experience.observations, decisionCount, m_shape.observationSize);
    const torch::Tensor returns = toTensor(experience.returns, decisionCount, 1).squeeze(1);
    // Linea base = media del lote; normalizada, el paso no depende de la escala de las recompensas
    const torch::Tensor advantages = (returns - returns.mean()) / (returns.std() + AVOID_DIVISION_BY_ZERO);

    const TorchPolicyImpl::Output output = m_policy->forward(observations);
    torch::Tensor logProbabilityOfChosen = torch::zeros({ decisionCount });
    torch::Tensor entropy = torch::zeros({ decisionCount });
    for (size_t head = 0; head < output.logitsPerHead.size(); ++head)
    {
        const torch::Tensor logProbabilities = torch::log_softmax(output.logitsPerHead[head], -1);
        const torch::Tensor chosenActions = torch::tensor(experience.actionsPerHead[head], torch::kInt64).unsqueeze(1);
        logProbabilityOfChosen = logProbabilityOfChosen + logProbabilities.gather(1, chosenActions).squeeze(1);
        entropy = entropy - (logProbabilities.exp() * logProbabilities).sum(-1);
    }
    // Sube la probabilidad de lo que salio mejor que la media y baja la de lo que salio peor
    const torch::Tensor loss = -(logProbabilityOfChosen * advantages).mean() - m_settings.entropyWeight * entropy.mean();

    m_optimizer.zero_grad();
    loss.backward();
    torch::nn::utils::clip_grad_norm_(m_policy->parameters(), m_settings.maxGradientNorm);
    m_optimizer.step();
}

void PolicyTrainer::exportPlayingPolicy()
{
    m_policy->saveWeights(m_weightsFile);
    m_playingPolicy = std::make_unique<PolicyWeights>(m_weightsFile);
}