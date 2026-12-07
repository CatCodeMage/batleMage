#include "PolicyWeights.h"
#include "PolicyWeightsFormat.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

namespace
{
    // Lee del fichero y, si se acaba o sobra algo, lanza un error con el nombre y el byte:
    // un fichero cortado o de otra red no debe dar una red a medias
    class WeightsReader
    {
    public:
        explicit WeightsReader(const std::filesystem::path& weightsFile)
            : m_file(weightsFile, std::ios::binary), m_fileName(weightsFile.string())
        {
            if (!m_file)
                throw std::runtime_error("No se puede abrir " + m_fileName);
        }

        const std::string& fileName() const { return m_fileName; }

        void readBytes(void* destination, size_t byteCount)
        {
            m_file.read(static_cast<char*>(destination), static_cast<std::streamsize>(byteCount));
            if (!m_file)
                throw std::runtime_error(m_fileName + ": se acaba en el byte " + std::to_string(m_bytesRead)
                    + " y faltan datos (fichero cortado o de otra red)");
            m_bytesRead += byteCount;
        }

        uint32_t readUint32()
        {
            uint32_t value = 0;
            readBytes(&value, sizeof(value));
            return value;
        }

        // Primero cuantos hay y despues cada tamaño, como los escribe TorchPolicyImpl::saveWeights
        std::vector<int> readLayerSizes()
        {
            std::vector<int> layerSizes(readUint32());
            for (int& layerSize : layerSizes)
                layerSize = static_cast<int>(readUint32());
            return layerSizes;
        }

        std::vector<float> readFloats(size_t count)
        {
            std::vector<float> values(count);
            readBytes(values.data(), count * sizeof(float));
            return values;
        }

        void expectEndOfFile()
        {
            if (m_file.peek() != std::ifstream::traits_type::eof())
                throw std::runtime_error(m_fileName + ": sobran datos despues del byte " + std::to_string(m_bytesRead)
                    + " (la cabecera no corresponde a los pesos)");
        }

    private:
        std::ifstream m_file;
        std::string m_fileName;
        size_t m_bytesRead = 0;
    };

    void checkMagicAndVersion(WeightsReader& reader)
    {
        char magic[sizeof(PolicyWeightsFormat::MAGIC)];
        reader.readBytes(magic, sizeof(magic));
        if (std::memcmp(magic, PolicyWeightsFormat::MAGIC, sizeof(magic)) != 0)
            throw std::runtime_error(reader.fileName() + ": no es un fichero de pesos (no empieza por BMPW)");

        const uint32_t version = reader.readUint32();
        if (version != PolicyWeightsFormat::VERSION)
            throw std::runtime_error(reader.fileName() + ": formato version " + std::to_string(version)
                + ", esta app lee la " + std::to_string(PolicyWeightsFormat::VERSION));
    }

    DenseLayer readDenseLayer(WeightsReader& reader, int inputSize, int outputSize)
    {
        DenseLayer layer;
        layer.inputSize = inputSize;
        layer.outputSize = outputSize;
        layer.weights = reader.readFloats(static_cast<size_t>(outputSize) * inputSize);
        layer.bias = reader.readFloats(outputSize);
        return layer;
    }

    void applyTanh(std::vector<float>& values)
    {
        for (float& value : values)
            value = std::tanh(value);
    }

    // Se resta el maximo antes de exp: da lo mismo y evita que exp se desborde con logits grandes
    void applySoftmax(std::vector<float>& logits)
    {
        const float largestLogit = *std::max_element(logits.begin(), logits.end());
        float sum = 0.0f;
        for (float& logit : logits)
        {
            logit = std::exp(logit - largestLogit);
            sum += logit;
        }
        for (float& logit : logits)
            logit /= sum;
    }
}

std::vector<float> DenseLayer::apply(const std::vector<float>& input) const
{
    std::vector<float> output = bias;
    for (int row = 0; row < outputSize; ++row)
    {
        const float* rowWeights = &weights[static_cast<size_t>(row) * inputSize];
        for (int column = 0; column < inputSize; ++column)
            output[row] += rowWeights[column] * input[column];
    }
    return output;
}

PolicyWeights::PolicyWeights(const std::filesystem::path& weightsFile)
{
    WeightsReader reader(weightsFile);
    checkMagicAndVersion(reader);
    m_inputSize = static_cast<int>(reader.readUint32());
    const std::vector<int> hiddenSizes = reader.readLayerSizes();
    const std::vector<int> headSizes = reader.readLayerSizes();

    int previousLayerSize = m_inputSize;
    for (int hiddenSize : hiddenSizes)
    {
        m_hiddenLayers.push_back(readDenseLayer(reader, previousLayerSize, hiddenSize));
        previousLayerSize = hiddenSize;
    }
    for (int headSize : headSizes)
        m_heads.push_back(readDenseLayer(reader, previousLayerSize, headSize));

    reader.expectEndOfFile();
}

std::vector<std::vector<float>> PolicyWeights::computeProbabilities(const std::vector<float>& observation) const
{
    if (static_cast<int>(observation.size()) != m_inputSize)
        throw std::invalid_argument("PolicyWeights: la observacion tiene " + std::to_string(observation.size())
            + " valores y la red espera " + std::to_string(m_inputSize));

    std::vector<float> features = observation;
    for (const DenseLayer& layer : m_hiddenLayers)
    {
        features = layer.apply(features);
        applyTanh(features);
    }

    std::vector<std::vector<float>> probabilitiesPerHead;
    for (const DenseLayer& head : m_heads)
    {
        std::vector<float> probabilities = head.apply(features);
        applySoftmax(probabilities);
        probabilitiesPerHead.push_back(std::move(probabilities));
    }
    return probabilitiesPerHead;
}

int sampleIndex(const std::vector<float>& probabilities, std::mt19937& random)
{
    std::discrete_distribution<int> chooseIndex(probabilities.begin(), probabilities.end());
    return chooseIndex(random);
}