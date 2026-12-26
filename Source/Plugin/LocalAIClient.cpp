#include "LocalAIClient.h"

namespace mi
{
LocalAIClient::LocalAIClient() : juce::Thread ("MI Local AI") {}

LocalAIClient::~LocalAIClient()
{
    stopThread (3000);
}

bool LocalAIClient::isLocalEndpoint (const juce::String& url)
{
    const juce::URL u (url);
    if (! (url.startsWithIgnoreCase ("http://") || url.startsWithIgnoreCase ("https://")))
        return false;
    auto host = u.getDomain().toLowerCase();
    if (host.startsWith ("[")) host = host.substring (1, host.length() - 1);
    return host == "localhost" || host == "127.0.0.1" || host == "::1";
}

void LocalAIClient::request (const LocalAISettings& s, const juce::String& p,
                             std::function<void (bool, juce::String)> callback)
{
    if (isThreadRunning())
    {
        callback (false, "Ya hay una consulta en curso.");
        return;
    }
    if (! s.enabled)
    {
        callback (false, "La IA local está desactivada. Actívala en Ajustes de IA (opcional).");
        return;
    }
    if (! isLocalEndpoint (s.endpoint))
    {
        callback (false, "Por privacidad solo se permiten servidores locales (localhost / 127.0.0.1). "
                         "Ninguna mezcla ni medida sale de tu ordenador.");
        return;
    }
    settings = s;
    prompt = p;
    cb = std::move (callback);
    startThread();
}

void LocalAIClient::run()
{
    juce::DynamicObject::Ptr body = new juce::DynamicObject();
    body->setProperty ("model", settings.model);
    body->setProperty ("stream", false);
    if (settings.apiStyle == 0)
    {
        body->setProperty ("prompt", prompt);
        juce::DynamicObject::Ptr options = new juce::DynamicObject();
        options->setProperty ("temperature", 0.3);
        body->setProperty ("options", juce::var (options.get()));
    }
    else
    {
        juce::DynamicObject::Ptr msg = new juce::DynamicObject();
        msg->setProperty ("role", "user");
        msg->setProperty ("content", prompt);
        juce::Array<juce::var> msgs; msgs.add (juce::var (msg.get()));
        body->setProperty ("messages", msgs);
        body->setProperty ("temperature", 0.3);
    }

    const auto json = juce::JSON::toString (juce::var (body.get()), true);
    const auto url = juce::URL (settings.endpoint).withPOSTData (json);

    bool ok = false;
    juce::String text;
    int status = 0;
    auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                                             .withExtraHeaders ("Content-Type: application/json")
                                             .withConnectionTimeoutMs (120000)
                                             .withStatusCode (&status));
    if (stream == nullptr)
    {
        text = "No se pudo conectar con " + settings.endpoint + ". ¿Está el servidor local (p. ej. Ollama) en marcha?";
    }
    else
    {
        const auto response = stream->readEntireStreamAsString();
        const auto parsed = juce::JSON::parse (response);
        if (settings.apiStyle == 0)
            text = parsed.getProperty ("response", {}).toString();
        else
        {
            const auto choices = parsed.getProperty ("choices", {});
            if (choices.isArray() && choices.size() > 0)
                text = choices[0].getProperty ("message", {}).getProperty ("content", {}).toString();
        }
        ok = text.isNotEmpty();
        if (! ok) text = "Respuesta inesperada del servidor (HTTP " + juce::String (status) + "): " + response.substring (0, 300);
    }

    auto callback = cb;
    juce::MessageManager::callAsync ([callback, ok, text] { if (callback) callback (ok, text.trim()); });
}
} // namespace mi
