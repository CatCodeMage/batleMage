#include "IA/TorchPolicy.h"
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <thread>

namespace
{
    constexpr int OPEN_ATTEMPTS = 20;
    constexpr auto WAIT_BETWEEN_ATTEMPTS = std::chrono::milliseconds(250);

    // current.bin se reescribe en cada actualizacion: si el antivirus o el indexador de Windows lo
    // tiene abierto justo en ese instante, abrirlo falla. Se reintenta unos segundos antes de
    // tirar un entrenamiento de horas
    std::ofstream openForWritingWithRetries(const std::filesystem::path& file)
    {
        for (int attempt = 1; attempt <= OPEN_ATTEMPTS; ++attempt)
        {
            std::ofstream stream(file, std::ios::binary);
            if (stream)
                return stream;
            std::this_thread::sleep_for(WAIT_BETWEEN_ATTEMPTS);
        }
        throw std::runtime_error("No se puede crear " + file.string() + " (bloqueado durante "
            + std::to_string(OPEN_ATTEMPTS) + " intentos: ¿abierto en otro programa?)");
    }

    void writeUint32(std::ofstream& file, uint32_t value)
    {
        file.write(reinterpret_cast<const char*>(&value), sizeof(value));
    }

    // Primero cuantos hay y despues cada tamaño: asi el lector sabe cuantos leer
    void writeLayerSizes(std::ofstream& file, const std::vector<int>& layerSizes)
    {
        writeUint32(file, static_cast<uint32_t>(layerSizes.size()));
        for (int layerSize : layerSizes)
            writeUint32(file, static_cast<uint32_t>(layerSize));
    }

    // Pesos [salidas x entradas] por filas (el orden en que LibTorch ya los guarda) y despues el bias
    void writeLayer(std::ofstream& file, const torch::nn::LinearImpl& layer)
    {
        for (const torch::Tensor& tensor : { layer.weight, layer.bias })
        {
            const torch::Tensor values = tensor.detach().to(torch::kCPU, torch::kFloat32).contiguous();
            file.write(reinterpret_cast<const char*>(values.data_ptr<float>()), values.numel() * sizeof(float));
        }
    }
}

TorchPolicyImpl::TorchPolicyImpl(int inputSize, const std::vector<int>& hiddenSizes, const std::vector<int>& headSizes)
    : m_inputSize(inputSize), m_hiddenSizes(hiddenSizes), m_headSizes(headSizes)
{
    int previousLayerSize = inputSize;
    for (int hiddenSize : hiddenSizes)
    {
        hiddenLayers->push_back(torch::nn::Linear(previousLayerSize, hiddenSize));
        previousLayerSize = hiddenSize;
    }
    for (int headSize : headSizes)
        heads->push_back(torch::nn::Linear(previousLayerSize, headSize));
    valueHead = torch::nn::Linear(previousLayerSize, 1);

    // Registradas, el optimizador las encuentra con parameters()
    register_module("hiddenLayers", hiddenLayers);
    register_module("heads", heads);
    register_module("valueHead", valueHead);
}

TorchPolicyImpl::Output TorchPolicyImpl::forward(const torch::Tensor& observations)
{
    torch::Tensor features = observations;
    for (const auto& layer : *hiddenLayers)
        features = torch::tanh(layer->as<torch::nn::Linear>()->forward(features));

    Output output;
    for (const auto& head : *heads)
        output.logitsPerHead.push_back(head->as<torch::nn::Linear>()->forward(features));
    output.value = valueHead->forward(features).squeeze(-1);
    return output;
}

void TorchPolicyImpl::saveWeights(const std::filesystem::path& weightsFile)
{
    std::filesystem::create_directories(weightsFile.parent_path());
    std::ofstream file = openForWritingWithRetries(weightsFile);

    file.write(PolicyWeightsFormat::MAGIC, sizeof(PolicyWeightsFormat::MAGIC));
    writeUint32(file, PolicyWeightsFormat::VERSION);
    writeUint32(file, static_cast<uint32_t>(m_inputSize));
    writeLayerSizes(file, m_hiddenSizes);
    writeLayerSizes(file, m_headSizes);

    for (const auto& layer : *hiddenLayers)
        writeLayer(file, *layer->as<torch::nn::Linear>());
    for (const auto& head : *heads)
        writeLayer(file, *head->as<torch::nn::Linear>());

    if (!file)
        throw std::runtime_error("Fallo al escribir " + weightsFile.string() + " (¿disco lleno o sin permiso?)");
}