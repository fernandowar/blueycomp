#include "NamEngine.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <numeric>
#include <stdexcept>
#include <utility>

#include "NAM/container.h"
#include "NAM/convnet.h"
#include "NAM/get_dsp.h"
#include "NAM/linear.h"
#include "NAM/lstm.h"
#include "NAM/model_config.h"
#include "NAM/sequential.h"
#include "NAM/wavenet/model.h"

//==============================================================================
namespace
{
    // Las arquitecturas se registran solas al arrancar, pero al venir de una librería
    // estática el enlazador descarta las que nadie nombra (en Mac se perdía WaveNet y no
    // cargaba ningún .nam). Usarlas en código que sí se ejecuta las mantiene dentro.
    void registerArchitectures()
    {
        static const bool done = []
        {
            const std::pair<const char*, nam::ConfigParserFunction> all[] = {
                { "WaveNet",            nam::wavenet::create_config },
                { "LSTM",               nam::lstm::create_config },
                { "ConvNet",            nam::convnet::create_config },
                { "Linear",             nam::linear::create_config },
                { "SlimmableContainer", nam::container::create_config },
                { "Sequential",         nam::sequential::create_config }
            };
            auto& registry = nam::ConfigParserRegistry::instance();
            for (const auto& [name, create] : all)
                if (! registry.has (name))
                    registry.registerParser (name, create);
            return true;
        }();
        (void) done;
    }

    double bessel0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 60; ++k)
        {
            term *= (x * 0.5 / k) * (x * 0.5 / k);
            sum += term;
            if (term < 1.0e-14 * sum)
                break;
        }
        return sum;
    }
}

//==============================================================================
void Resampler::prepare (int inRate, int outRate, int maxPush)
{
    const int g = std::gcd (inRate, outRate);
    up = outRate / g;
    down = inRate / g;

    // Corte en el Nyquist más bajo: 44.1/48 kHz queda plano hasta 20 kHz
    const double cutoff = std::min (1.0, (double) outRate / (double) inRate);
    half = (int) std::ceil (40.0 / cutoff);
    taps = half * 2;

    constexpr double pi = 3.14159265358979323846, beta = 9.6;
    const double norm = bessel0 (beta);
    table.assign ((size_t) (up * taps), 0.0f);
    std::vector<double> row ((size_t) taps);
    for (int64_t p = 0; p < up; ++p)
    {
        const double frac = (double) p / (double) up;
        double sum = 0.0;
        for (int t = 0; t < taps; ++t)
        {
            const double x = (double) (t - half + 1) - frac;
            const double a = pi * x * cutoff;
            const double sinc = std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a;
            const double w = x / (double) half;
            row[(size_t) t] = std::abs (w) >= 1.0 ? 0.0 : sinc * bessel0 (beta * std::sqrt (1.0 - w * w)) / norm;
            sum += row[(size_t) t];
        }
        for (int t = 0; t < taps; ++t)
            table[(size_t) (p * taps + t)] = (float) (row[(size_t) t] / sum);
    }

    buf.assign ((size_t) (taps * 2 + maxPush + (int) (down / up) + 8), 0.0f);
    reset();
}

void Resampler::reset()
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    bufStart = -(int64_t) (half - 1);
    bufLen = half - 1;              // silencio antes de la primera muestra
    pos = phase = 0;
}

void Resampler::push (const float* in, int n)
{
    // Botar lo que ya no usa ninguna salida futura
    const auto drop = (int) std::clamp<int64_t> (pos - half + 1 - bufStart, 0, bufLen);
    if (drop > 0)
    {
        std::memmove (buf.data(), buf.data() + drop, sizeof (float) * (size_t) (bufLen - drop));
        bufStart += drop;
        bufLen -= drop;
    }
    assert ((size_t) (bufLen + n) <= buf.size());
    std::memcpy (buf.data() + bufLen, in, sizeof (float) * (size_t) n);
    bufLen += n;
}

bool Resampler::canPull() const { return pos + half < bufStart + bufLen; }

float Resampler::pull()
{
    const float* x = buf.data() + (pos - half + 1 - bufStart);
    const float* c = table.data() + phase * taps;
    float acc[4] = {};
    int t = 0;
    for (; t + 4 <= taps; t += 4)
        for (int j = 0; j < 4; ++j)
            acc[j] += x[t + j] * c[t + j];
    float y = acc[0] + acc[1] + acc[2] + acc[3];
    for (; t < taps; ++t)
        y += x[t] * c[t];

    phase += down;
    pos += phase / up;
    phase %= up;
    return y;
}

//==============================================================================
NamEngine::NamEngine (const std::string* json, double rate, int block, int chans)
    : hostRate (rate), maxBlock (std::max (1, block)), numChans (chans)
{
    if (json == nullptr)
        return;

    registerArchitectures();

    // tanh rápida: los NAM clásicos (A1) gastan unas 3 veces menos CPU, con una
    // diferencia cercana a -58 dB. Los A2 no la usan y quedan iguales.
    static const bool fast = (nam::activations::Activation::enable_fast_tanh(), true);
    (void) fast;

    const auto parsed = nlohmann::json::parse (*json);
    details.architecture = parsed.at ("architecture").get<std::string>();

    for (int c = 0; c < numChans; ++c)
    {
        Channel ch;
        nam::DspLoadOptions options;
        options.prewarm = false;    // se precalienta una sola vez, en reset()
        try { ch.model = nam::get_dsp (parsed, options); }
        catch (const nlohmann::json::exception&) { throw; }
        catch (const std::exception&) { throw std::runtime_error ("este tipo de modelo no es compatible"); }
        if (ch.model == nullptr)
            throw std::runtime_error ("modelo no reconocido");
        if (ch.model->NumInputChannels() != 1 || ch.model->NumOutputChannels() != 1)
            throw std::runtime_error ("el modelo no es de 1 entrada y 1 salida");
        channels.push_back (std::move (ch));
    }

    // Los .nam antiguos no traen la frecuencia: siempre se entrenaban a 48 kHz
    const double expected = channels.front().model->GetExpectedSampleRate();
    details.sampleRate = expected > 0.0 ? expected : 48000.0;

    const bool native = channels.front().model->SupportsArbitrarySampleRate();
    details.resampled = ! native && std::abs (details.sampleRate - hostRate) > 0.5;
    runRate = details.resampled ? details.sampleRate : hostRate;

    if (details.resampled)
    {
        const int host = (int) std::lround (hostRate), model = (int) std::lround (runRate);
        const double ratio = (double) model / (double) host;
        modelBlock = (int) std::ceil (maxBlock * ratio) + 4;
        for (auto& ch : channels)
        {
            ch.toModel.prepare (host, model, maxBlock);
            ch.toHost.prepare (model, host, modelBlock);
        }
        latencySamples = channels.front().toModel.halfWidth()
                       + (int) std::ceil ((channels.front().toHost.halfWidth() + 1) / ratio) + 1;
        scratchIn.assign ((size_t) modelBlock, 0.0f);
        scratchOut.assign ((size_t) modelBlock, 0.0f);
    }
    else
    {
        modelBlock = maxBlock;
        scratchIn.assign ((size_t) maxBlock, 0.0f);
    }

    reset();
}

NamEngine::~NamEngine() = default;

void NamEngine::reset()
{
    for (auto& ch : channels)
    {
        ch.model->SetPrewarmOnReset (true);
        ch.model->Reset (runRate, modelBlock);
        if (details.resampled)
        {
            ch.toModel.reset();
            ch.toHost.reset();
        }
        ch.written = 0;
    }
}

void NamEngine::process (float* const* audio, int nCh, int n)
{
    const int count = std::min (nCh, (int) channels.size());
    for (int c = 0; c < count; ++c)
        for (int start = 0; start < n; start += maxBlock)
            processChunk (channels[(size_t) c], audio[c] + start, std::min (maxBlock, n - start));
}

void NamEngine::processChunk (Channel& ch, float* audio, int n)
{
    float* in = scratchIn.data();

    if (! details.resampled)
    {
        std::memcpy (in, audio, sizeof (float) * (size_t) n);
        ch.model->process (&in, &audio, n);
        return;
    }

    ch.toModel.push (audio, n);
    int m = 0;
    while (m < modelBlock && ch.toModel.canPull())
        in[m++] = ch.toModel.pull();

    if (m > 0)
    {
        float* out = scratchOut.data();
        ch.model->process (&in, &out, m);
        ch.toHost.push (out, m);
    }

    for (int i = 0; i < n; ++i, ++ch.written)
    {
        if (ch.written < latencySamples)
            audio[i] = 0.0f;
        else if (ch.toHost.canPull())
            audio[i] = ch.toHost.pull();
        else
        {
            audio[i] = 0.0f;
            ++underruns;
        }
    }
}
