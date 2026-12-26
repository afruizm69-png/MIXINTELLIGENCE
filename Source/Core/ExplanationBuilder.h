#pragma once
// Explicaciones en lenguaje natural (español), 100 % locales y deterministas.
// También construye el prompt para un modelo de IA local opcional
// (solo números y conclusiones: nunca se envía audio).
#include <string>
#include "RecommendationEngine.h"

namespace mi
{
class ExplanationBuilder
{
public:
    static std::string buildReport (const RecommendationResult& rr, const ComparisonResult& cmp,
                                    const AnalysisSnapshot& mix, const AnalysisSnapshot& ref,
                                    const GenreProfile& profile);

    static std::string describePoint (const PointComparison& p, const GenreProfile& profile);

    static std::string buildLLMPrompt (const RecommendationResult& rr, const ComparisonResult& cmp,
                                       const AnalysisSnapshot& mix, const AnalysisSnapshot& ref,
                                       const GenreProfile& profile, const std::string& userQuestion = {});
};
} // namespace mi
