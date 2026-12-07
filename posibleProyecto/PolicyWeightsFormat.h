#pragma once
#include <cstdint>

// Formato de models/*.bin. Lo comparten quien escribe (TorchPolicy, solo en Entrenamiento)
// y quien lee (PolicyWeights, tambien en la app). Si cambia el orden de los datos, se sube la version.
//   cabecera: MAGIC, VERSION, entradas, nº de capas ocultas, sus tamaños, nº de cabezas, sus tamaños
//   despues, capa a capa (ocultas y luego cabezas): pesos [salidas x entradas] por filas y bias [salidas]
namespace PolicyWeightsFormat
{
    constexpr char     MAGIC[4] = { 'B', 'M', 'P', 'W' };   // para reconocer un fichero que no es de pesos
    constexpr uint32_t VERSION = 1;
}