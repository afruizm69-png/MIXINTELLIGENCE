#pragma once
// Cliente de IA OPCIONAL y 100 % LOCAL.
//  - Desactivado por defecto.
//  - Solo acepta servidores en esta máquina (localhost / 127.0.0.1 / ::1):
//    cualquier otra dirección se rechaza antes de abrir una conexión.
//  - Solo envía texto con medidas numéricas; jamás audio.
// Compatible con Ollama (/api/generate) y servidores OpenAI-compatibles locales
// (LM Studio, llama.cpp server, Jan: /v1/chat/completions).
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

namespace mi
{
struct LocalAISettings
{
    bool enabled = false;
    juce::String endpoint = "http://127.0.0.1:11434/api/generate";
    juce::String model = "llama3.1:8b";
    int apiStyle = 0;            // 0 = Ollama, 1 = OpenAI-compatible
};

class LocalAIClient : private juce::Thread
{
public:
    LocalAIClient();
    ~LocalAIClient() override;

    static bool isLocalEndpoint (const juce::String& url);

    /** callback se ejecuta en el hilo de mensajes. */
    void request (const LocalAISettings& s, const juce::String& prompt,
                  std::function<void (bool ok, juce::String text)> callback);

    bool isBusy() const { return isThreadRunning(); }

private:
    void run() override;

    LocalAISettings settings;
    juce::String prompt;
    std::function<void (bool, juce::String)> cb;
};
} // namespace mi
