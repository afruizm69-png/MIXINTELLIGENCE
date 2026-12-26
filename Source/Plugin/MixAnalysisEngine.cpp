#include "MixAnalysisEngine.h"

namespace mi
{
MixAnalysisEngine::MixAnalysisEngine() : juce::Thread ("MixIntelligence Analysis")
{
    workL.resize (8192);
    workR.resize (8192);
    startThread (juce::Thread::Priority::low);
}

MixAnalysisEngine::~MixAnalysisEngine()
{
    stopThread (2000);
}

void MixAnalysisEngine::prepare (double sampleRate)
{
    std::lock_guard<std::mutex> g (analyzerLock);
    if (std::abs (sampleRate - fs) > 0.5)
    {
        fs = sampleRate;
        analyzer.prepare (fs);
    }
    fifo.reset();
    prepared = true;
}

void MixAnalysisEngine::release()
{
    prepared = false;
}

void MixAnalysisEngine::push (const float* left, const float* right, int numSamples) noexcept
{
    if (! prepared || paused) return;
    const auto scope = fifo.write (numSamples);
    if (scope.blockSize1 > 0)
    {
        fifoBuffer.copyFrom (0, scope.startIndex1, left, scope.blockSize1);
        fifoBuffer.copyFrom (1, scope.startIndex1, right, scope.blockSize1);
    }
    if (scope.blockSize2 > 0)
    {
        fifoBuffer.copyFrom (0, scope.startIndex2, left + scope.blockSize1, scope.blockSize2);
        fifoBuffer.copyFrom (1, scope.startIndex2, right + scope.blockSize1, scope.blockSize2);
    }
}

std::shared_ptr<const AnalysisSnapshot> MixAnalysisEngine::getSnapshot() const
{
    std::lock_guard<std::mutex> g (snapLock);
    return snapshot;
}

void MixAnalysisEngine::run()
{
    auto lastSnap = juce::Time::getMillisecondCounter();
    int lastFocus = -1;

    while (! threadShouldExit())
    {
        bool didWork = false;
        {
            std::lock_guard<std::mutex> g (analyzerLock);
            if (fs > 0)
            {
                const int f = focus.load();
                if (resetRequested.exchange (false) || f != lastFocus)
                {
                    AnalyzerConfig cfg; cfg.focus = (FocusMode) f;
                    analyzer.setConfig (cfg);
                    analyzer.reset();
                    lastFocus = f;
                    std::lock_guard<std::mutex> s (snapLock);
                    snapshot.reset();
                }

                while (fifo.getNumReady() > 0 && ! threadShouldExit())
                {
                    const int n = std::min (fifo.getNumReady(), (int) workL.size());
                    const auto scope = fifo.read (n);
                    if (scope.blockSize1 > 0)
                    {
                        std::copy_n (fifoBuffer.getReadPointer (0, scope.startIndex1), scope.blockSize1, workL.data());
                        std::copy_n (fifoBuffer.getReadPointer (1, scope.startIndex1), scope.blockSize1, workR.data());
                    }
                    if (scope.blockSize2 > 0)
                    {
                        std::copy_n (fifoBuffer.getReadPointer (0, scope.startIndex2), scope.blockSize2, workL.data() + scope.blockSize1);
                        std::copy_n (fifoBuffer.getReadPointer (1, scope.startIndex2), scope.blockSize2, workR.data() + scope.blockSize1);
                    }
                    analyzer.process (workL.data(), workR.data(), n);
                    didWork = true;
                }

                const auto now = juce::Time::getMillisecondCounter();
                if (didWork && now - lastSnap > 150)
                {
                    lastSnap = now;
                    auto s = std::make_shared<AnalysisSnapshot> (analyzer.makeSnapshot (true));
                    std::lock_guard<std::mutex> sl (snapLock);
                    snapshot = std::move (s);
                }
            }
        }
        if (! didWork) wait (20);
    }
}
} // namespace mi
