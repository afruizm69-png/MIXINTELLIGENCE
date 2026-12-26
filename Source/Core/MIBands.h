#pragma once
// ============================================================================
//  MIX INTELLIGENCE — Core
//  Definición de bandas de análisis. Elegidas para música electrónica de alta
//  energía (Hardstyle / Rawstyle / Hardcore / Uptempo / Trance) sin perder
//  validez para música comercial.
// ============================================================================
#include <array>
#include <cmath>
#include <algorithm>

namespace mi
{
constexpr int kNumBands = 10;

struct BandEdge { float lo, hi; };

inline const std::array<BandEdge, kNumBands>& bandEdges()
{
    static const std::array<BandEdge, kNumBands> e {{
        {    20.0f,    45.0f },   // 0  Sub
        {    45.0f,    90.0f },   // 1  Fundamental del kick / bajo
        {    90.0f,   150.0f },   // 2  Punch del kick
        {   150.0f,   300.0f },   // 3  Cuerpo / tail distorsionado
        {   300.0f,   600.0f },   // 4  Medios bajos (barro, ~500 Hz)
        {   600.0f,  1200.0f },   // 5  Medios
        {  1200.0f,  2500.0f },   // 6  Medios altos / leads
        {  2500.0f,  5000.0f },   // 7  Presencia / screech
        {  5000.0f, 10000.0f },   // 8  Brillo
        { 10000.0f, 20000.0f }    // 9  Aire
    }};
    return e;
}

inline float bandCenter (int k)
{
    const auto& e = bandEdges()[(size_t) k];
    return std::sqrt (e.lo * e.hi);
}

/** Q equivalente de un filtro peaking que cubre la banda (BW en Hz). */
inline float bandQ (int k)
{
    const auto& e = bandEdges()[(size_t) k];
    return bandCenter (k) / (e.hi - e.lo);
}

inline double toDb (double power)          { return 10.0 * std::log10 (std::max (power, 1.0e-20)); }
inline double ampToDb (double amp)         { return 20.0 * std::log10 (std::max (amp, 1.0e-10)); }
inline double dbToAmp (double db)          { return std::pow (10.0, db / 20.0); }
inline double dbToPower (double db)        { return std::pow (10.0, db / 10.0); }

constexpr double kPi = 3.14159265358979323846;
} // namespace mi
