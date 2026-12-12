# Noxenz Riser (VST3, versione 0.1)

## Compilare sul tuo PC (Windows)
1. Installa Visual Studio Community (carico di lavoro "Sviluppo di applicazioni desktop con C++"), CMake e Git.
2. Apri il terminale in questa cartella ed esegui:
   cmake -B build
   cmake --build build --config Release
3. Copia la cartella "Noxenz Riser.vst3" da build\NoxenzRiser_artefacts\Release\VST3
   in C:\Program Files\Common Files\VST3

Mac: installa Xcode e CMake, stessi comandi; destinazione /Library/Audio/Plug-Ins/VST3

In alternativa carica la cartella su un repository GitHub (compresa .github):
la scheda Actions compila da sola le versioni Windows e Mac.

## In FL Studio
1. Options > Manage plugins > Find installed plugins.
2. Aggiungi "Noxenz Riser" al Channel Rack.
3. Metti una nota nel Piano roll dove inizia il build: parte riser e rullata,
   poi il drop dopo le battute scelte. Fermando il trasporto il suono si ferma.

JUCE ha una propria licenza: controllala prima di distribuire il plugin.
