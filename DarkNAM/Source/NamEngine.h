#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nam { class DSP; }

//==============================================================================
// Conversor de frecuencia de fase lineal (sinc con ventana Kaiser) en razón
// exacta de enteros: no acumula deriva por más larga que sea la sesión.
// La salida k corresponde a la posición k * inRate / outRate de la entrada.
//==============================================================================
class Resampler
{
public:
    void prepare (int inRate, int outRate, int maxPush);
    void reset();
    void push (const float* in, int n);
    bool canPull() const;
    float pull();
    int halfWidth() const { return half; }   // en muestras de entrada

private:
    int64_t up = 1, down = 1;       // out / in reducido
    int half = 0, taps = 0;
    std::vector<float> table;       // [fase][tap]
    std::vector<float> buf;
    int64_t bufStart = 0;           // índice absoluto de buf[0]
    int bufLen = 0;
    int64_t pos = 0, phase = 0;     // próxima salida: parte entera y fase / up
};

//==============================================================================
// Un archivo .nam corriendo: una red por canal (dual mono real). Con el modelo
// vacío la señal pasa intacta. Nada más: sin ampli, gabinete, EQ ni puerta.
//==============================================================================
class NamEngine
{
public:
    // Lanza std::exception si el archivo no sirve. json == nullptr -> passthrough
    NamEngine (const std::string* json, double hostRate, int maxBlock, int numChannels);
    ~NamEngine();

    void reset();
    void process (float* const* audio, int numChannels, int numSamples);

    int latency() const { return latencySamples; }
    bool empty() const { return channels.empty(); }
    bool matches (double rate, int block, int chans) const { return rate == hostRate && block == maxBlock && chans == numChans; }

    struct Info { std::string architecture; double sampleRate = 0.0; bool resampled = false; };
    const Info& info() const { return details; }
    int underruns = 0;              // solo para las pruebas: debe ser 0

private:
    struct Channel
    {
        std::unique_ptr<nam::DSP> model;
        Resampler toModel, toHost;
        int64_t written = 0;
    };

    void processChunk (Channel&, float* audio, int n);

    std::vector<Channel> channels;
    std::vector<float> scratchIn, scratchOut;
    Info details;
    double hostRate;
    int maxBlock, numChans;
    double runRate = 0.0;
    int modelBlock = 0;
    int latencySamples = 0;
};
