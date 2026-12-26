#pragma once
// Perfiles de género: tolerancias, pesos, criterios de mono en graves y
// rangos típicos de sonoridad/dinámica. Los valores son orientativos (derivados
// de prácticas habituales de producción/mastering de cada estilo) y están
// pensados para ajustarse con el tiempo; la referencia cargada siempre manda.
#include <array>
#include <string>
#include "MIBands.h"

namespace mi
{
enum class Genre
{
    Commercial = 0,
    Hardstyle,
    Rawstyle,
    Hardcore,
    Uptempo,
    Trance,
    NumGenres
};

struct GenreProfile
{
    Genre id;
    std::string name;
    std::array<std::string, kNumBands> bandLabels;
    std::array<float, kNumBands> tolMidDb;     // diferencia tolerada antes de recomendar EQ en Mid
    std::array<float, kNumBands> tolSideDb;    // idem en Side
    std::array<float, kNumBands> weight;       // importancia de cada banda en la puntuación
    float monoBelowHz;                         // por debajo, el estéreo debería ser prácticamente mono
    float lufsLow, lufsHigh;                   // rango típico de sonoridad integrada en drops (LUFS)
    float psrLow, psrHigh;                     // rango típico de PSR en drops (dB)
    float truePeakCeiling;                     // techo de true peak recomendado (dBTP)
    float lowCrestLow, lowCrestHigh;           // cresta 40–150 Hz típica (dB) => punch del kick
    std::array<std::string, kNumBands> bandHints;  // consejo específico de producción por banda
    std::string dynamicsHint;                  // herramienta típica (clipper, limitador...)
};

const GenreProfile& getGenreProfile (Genre g);
inline const GenreProfile& getGenreProfile (int g) { return getGenreProfile ((Genre) std::clamp (g, 0, (int) Genre::NumGenres - 1)); }
const char* genreName (Genre g);
} // namespace mi
