# Dark Vox

Cadena de voz para música urbana (línea Dark). VST3 + AU.

Orden: Tune -> Low Cut -> Saturación Dark 4K -> Comp -> Air -> De-Ess -> Delay y Plate en paralelo -> Output.

- **Tune**: afinador propio en el dominio del tiempo. RETUNE 0-400 ms, HUMANIZE, KEY y SCALE. El motor normal (31 ms) conserva los formantes; LIVE (4 ms) usa el motor clásico.
- **Auto Key**: escucha el beat por sidechain (o la voz si no hay), pone la escala y se apaga al estar seguro.
- **Comp**: óptico, referencia LA-2A. PEAK RED., GAIN, LIMIT.
- **Air**: MID y HIGH, realce limpio de agudos con la curva y la escala medidas del Fresh Air.
- **Delay**: 1/4 o 1/8 al tempo del proyecto, estéreo ping-pong.
- **Plate**: caída fija de 4.0 s con modulación.
- **Low Cut**: 18 dB/oct, 20 (OFF) a 200 Hz.
- **Saturación**: la del Dark 4K (transformador + Dark VCA con DEPTH), al 40 % en paralelo y suavizada en agudos, siempre activa y sin controles (`Console4K.h`, `IronEngine`).
- **De-Ess**: solo actúa en las S, relativo al nivel de la voz.
- **Air dinámico**: cada banda sube hasta 3 dB en lo suave y baja hasta 4.5 dB en lo fuerte.
