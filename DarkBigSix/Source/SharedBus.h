#pragma once
// Bus compartido entre "Dark Big Six Send" (envio, una instancia por pista) y "Dark Big Six" (la consola).
// Vive en un archivo mapeado en memoria (/tmp, o la carpeta temporal en Windows): asi funciona entre plugins distintos del mismo proceso
// (y tambien entre procesos). Cada envio usa un "slot" con un buffer circular estereo (un escritor, un lector).
#include <juce_core/juce_core.h>
#include <atomic>
#include <cstring>

namespace dbs
{
constexpr int kSlots = 32;
constexpr int kRing = 16384;               // muestras por canal (potencia de 2)
constexpr int kTargets = 10;               // 1..8 = canales de la consola, 9/10 = EXT 1/2
constexpr uint32_t kMagic = 0x44425331;    // "DBS1"

struct Slot
{
    std::atomic<uint64_t> owner;           // 0 = libre
    std::atomic<int64_t> beatMs;           // ultimo latido del envio (ms)
    std::atomic<int32_t> target;           // 0 = apagado, 1..10 = destino
    char name[32];                         // nombre de la pista (UTF-8)
    std::atomic<uint64_t> wr, rd;          // indices absolutos (escribe el envio / lee la consola)
    float data[2][kRing];
};
struct Header { std::atomic<uint32_t> magic; uint32_t pad[15]; };

class Bus
{
public:
    static Bus& get() { static Bus b; return b; }
    bool ok() const { return base != nullptr; }
    Slot* slot (int i) const { return ok() ? reinterpret_cast<Slot*> (base + sizeof (Header)) + i : nullptr; }

    // el envio reclama un slot libre (o uno cuyo dueño dejo de latir hace mas de 60 s)
    Slot* claim (uint64_t token)
    {
        if (! ok()) return nullptr;
        const int64_t now = juce::Time::currentTimeMillis();
        for (int i = 0; i < kSlots; ++i)
        {
            auto* s = slot (i);
            uint64_t expected = 0;
            if (s->owner.compare_exchange_strong (expected, token)) { reset (s, now); return s; }
            if (now - s->beatMs.load() > 60000)
            {
                expected = s->owner.load();
                if (s->owner.compare_exchange_strong (expected, token)) { reset (s, now); return s; }
            }
        }
        return nullptr;
    }
    static void reset (Slot* s, int64_t now)
    {
        s->target.store (0); s->beatMs.store (now); s->name[0] = 0;
        s->wr.store (0); s->rd.store (0);
    }

private:
    Bus()
    {
        const size_t total = sizeof (Header) + sizeof (Slot) * (size_t) kSlots;
        // carpeta FIJA y comun a ambos plugins (en macOS tempDirectory depende del nombre de cada plugin y no coincidiria)
       #if JUCE_WINDOWS
        const juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory);
       #else
        const juce::File dir ("/tmp");
       #endif
        const juce::File f = dir.getChildFile ("DarkShape_BigSix_Bus_v1.bin");
        juce::InterProcessLock lock ("DarkShapeBigSixBus");
        if (lock.enter (2000))
        {
            if (! f.existsAsFile() || (size_t) f.getSize() != total)
            {
                f.deleteFile();
                juce::FileOutputStream os (f);
                if (os.openedOk()) { os.setPosition ((juce::int64) total - 1); os.writeByte (0); os.flush(); }
            }
            lock.exit();
        }
        if (f.existsAsFile() && (size_t) f.getSize() == total)
        {
            mm = std::make_unique<juce::MemoryMappedFile> (f, juce::MemoryMappedFile::readWrite);
            if (mm->getData() != nullptr && mm->getSize() >= total)
            {
                base = static_cast<char*> (mm->getData());
                auto* h = reinterpret_cast<Header*> (base);
                uint32_t exp = 0;
                h->magic.compare_exchange_strong (exp, kMagic);
            }
        }
    }
    std::unique_ptr<juce::MemoryMappedFile> mm;
    char* base = nullptr;
};
} // namespace dbs
