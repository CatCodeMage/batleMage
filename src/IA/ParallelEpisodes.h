#pragma once
// Solo en Entrenamiento|x64 (OpenMP), como PolicyTrainer y PolicyEvaluator
#include <exception>
#include <vector>
#include <omp.h>

// Llama a playEpisode(i) para cada i de [0, episodeCount), repartiendo entre `threads` hilos (5.4).
// Una excepcion no puede salir de un bloque OpenMP: se guarda la de cada episodio y se relanza la primera al acabar
template <typename EpisodeWork>
void forEachEpisodeInParallel(int episodeCount, int threads, EpisodeWork playEpisode)
{
    std::vector<std::exception_ptr> failures(episodeCount);

    // MSVC solo tiene OpenMP 2.0: el indice del bucle tiene que ser int con signo.
    // dynamic: los combates duran distinto y cada hilo coge el siguiente al acabar
#pragma omp parallel for schedule(dynamic) num_threads(threads)
    for (int episode = 0; episode < episodeCount; ++episode)
    {
        try
        {
            playEpisode(episode);
        }
        catch (...)
        {
            failures[episode] = std::current_exception();
        }
    }

    for (const std::exception_ptr& failure : failures)
        if (failure) std::rethrow_exception(failure);
}