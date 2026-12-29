# Dark NAM

Carga un archivo `.nam` y lo pone en el canal. Sin ampli, gabinete, EQ ni puerta.

- Clic en la pantalla o arrastrar el archivo. Flechas: anterior / siguiente de la carpeta.
- INPUT empuja el equipo capturado, OUTPUT ajusta el volumen final. A 0 / 0 sale tal cual el modelo.
- Estéreo real: un modelo por canal.
- El archivo queda guardado dentro del proyecto.
- Motor: NeuralAmpModelerCore v0.6.2 (A1, A2, LSTM, ConvNet). Si el proyecto no está a la frecuencia del modelo se convierte solo, con latencia compensada.

Pruebas: `cmake -S . -B build -DDARKNAM_TESTS=ON`
