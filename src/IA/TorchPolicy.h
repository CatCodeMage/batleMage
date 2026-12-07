#pragma once
// Solo se compila en Entrenamiento|x64: LibTorch no tiene version Debug para Windows
#include <torch/torch.h>
#include <vector>
#include <filesystem>
#include "PolicyWeightsFormat.h"

// La red que se entrena. Capas ocultas con tanh, una cabeza por cada decision
// (etapa 1: una cabeza de 8 tacticas) y una salida de valor para PPO
struct TorchPolicyImpl : torch::nn::Module
{
    TorchPolicyImpl(int inputSize, const std::vector<int>& hiddenSizes, const std::vector<int>& headSizes);
    
    struct Output
    {
        std::vector<torch::Tensor> logitsPerHead;   // sin softmax: la perdida usa log_softmax
        torch::Tensor value;                        // una por observacion
    };

    Output forward(const torch::Tensor& observations);

    torch::nn::ModuleList hiddenLayers;
    torch::nn::ModuleList heads;
    torch::nn::Linear valueHead{ nullptr };

    // Escribe los pesos en el formato de PolicyWeightsFormat.h, para que la app los use sin LibTorch
    void saveWeights(const std::filesystem::path& weightsFile);

private:
    int m_inputSize;
    std::vector<int> m_hiddenSizes;
    std::vector<int> m_headSizes;
};

TORCH_MODULE(TorchPolicy);   // TorchPolicy = puntero compartido a TorchPolicyImpl, como el resto de modulos de LibTorch