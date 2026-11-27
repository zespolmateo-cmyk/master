# Mateo Mastering Procesor

Konsola masteringowa VST3 (Windows 64-bit) – jedna wtyczka na szynę master.
Gałki i suwaki 3D, analizator widma, mierniki LUFS / True Peak / GR / korelacji.

## Budowanie na GitHubie

1. Nowe repozytorium, np. `MateoMastering`.
2. **Add file → Upload files** – przeciągnij 12 plików (wszystkie luzem, bez folderów):
   `CMakeLists.txt`, `DSP.h`, `PluginProcessor.h`, `PluginProcessor.cpp`,
   `PluginEditor.h`, `PluginEditor.cpp`, `UIComponents.h`, `UIComponents.cpp`,
   `Scopes.h`, `Scopes.cpp`, `Learn.h`, `Learn.cpp` → **Commit changes**.
3. **Add file → Create new file**, nazwa `.github/workflows/build.yml`, wklej zawartość pliku `build.yml` → **Commit changes**.
4. **Actions** → zielony ptaszek → **Artifacts** → `Mateo-Mastering-Procesor-VST3-Win64`.
5. `Mateo Mastering Procesor.vst3` skopiuj do `C:\Program Files\Common Files\VST3`.

Lokalnie (Visual Studio): `build.bat`.

## Tor sygnału

INPUT → **LOW END** → [ **MULTIBAND**, **COLOUR**, **MEQ**, **PUNCH** – kolejność zmieniasz strzałkami < > ] → **DETAIL** → **SPACE** → **CLIPPER** → **LIMITER** → MASTER MIX → OUTPUT

Wszystko do limitera działa z 2× nadpróbkowaniem (filtry liniowo-fazowe). Limiter pracuje po nim z 4× detekcją True Peak.

| Moduł | Funkcje |
|-------|---------|
| LOW END | Low cut (OFF/12/24 dB/okt, 15–60 Hz), BASS ±6 dB (85/125/200 Hz), GRIP – kompresja pasma <150 Hz, HARMONICS – nasycenie basu |
| MULTIBAND | 4 pasma (120 / 1k / 5k Hz): wartość + = kompresja, − = ekspansja; IN/OUT trim; mierniki GR |
| COLOUR | Saturacja TUBE / TAPE (15/30 IPS) / IRON, LO/HI DRIVE, BIAS, MIX, OUT |
| MEQ | BASS (półka, LOW Hz), BODY (300 Hz, Q), AIR (półka, HIGH Hz), TILT; wykres krzywej |
| PUNCH | Równoległa kompresja „impact”: ilość 0–200 %, FOCUS (− dół / + obecność), INTENSITY |
| DETAIL | Transient shaper LOW/MID/HIGH (±100 %), SMOOTH LO/HI |
| SPACE | WIDTH 0–200 %, HALO (powietrze w stronie S), MONO BASS poniżej Hz, MONO CHECK |
| CLIPPER | PRE DRIVE, SOFT/HARD, CLEAN/COLOR, sufit 0 dBFS |
| LIMITER | GAIN, RELEASE, CEILING, silniki CLEAN / FAST / DENSE, TP (true peak), L/R LINK |

Mierniki: LUFS Momentary / Short-term / Integrated (EBU R128), True Peak Max (RESET), GR clippera i limitera,
wyjście L/R (RMS + szczyt), korelacja. Okno można skalować (przeciągnij róg). Podwójne kliknięcie = wartość domyślna.

## Analizator (regulowany układ)

Przyciski **LAYOUT 1 / 2 / 3 / 4** – liczba okien; w każdym oknie lista wyboru widoku.
**EXPAND** – analizator na całe okno wtyczki, **FREEZE** – zatrzymanie obrazu. Układ zapisuje się z projektem.

| Widok | Co pokazuje |
|-------|-------------|
| RTA SPECTRUM | Widmo (kolory wg częstotliwości), warstwy historii, wejście (biała linia), odczyt najsilniejszego szczytu |
| SPECTROGRAM | Widmo w czasie (przewija się w prawo) |
| NEBULA (SPATIAL) | Spektrogram przestrzenny: częstotliwość vs pozycja w panoramie L-C-R |
| WAVEFORM | Oscyloskop L/R ze stabilizacją (trigger) |
| VECTORSCOPE | Goniometr stereo + korelacja |
| STEREO FIELD | Szerokość stereo w każdym paśmie (kształt wokół środka), wejście = linia przerywana, wyjście = wypełnienie; pasma z problemami fazowymi na czerwono; MONO < Hz; korelacja |
| LEVELS & LOUDNESS | Peak, RMS i True Peak dla L/R (z max), LUFS M/S/I, LRA, True Peak Max, PLR, Crest |

## AUTO LEARN (przycisk LEARN na górze)

To NIE jest automatyczny mastering – Learn proponuje punkt wyjścia, nic nie stosuje sam.

1. Wyłącz BYPASS i MONO CHECK, MASTER MIX > 0.
2. **01 REFERENCE** (opcjonalnie): przeciągnij WAV/AIFF albo kliknij pole (Browse), lub **RECORD REFERENCE AUDIO** (do 15 s wejścia wtyczki).
   Zaznacz fragment na przebiegu (przeciągnij), **AUTO REGION** = najgłośniejsze 15 s, **USE REFERENCE** zatwierdza,
   **EDIT REGION / BACK** – zmiana / powrót. **PLAY / PAUSE / STOP / LOOP** – odsłuch referencji zamiast miksu (DAW musi grać).
3. **02 YOUR MIX**: nieprzetworzony miks z pliku (analizowane najgłośniejsze 15 s) albo **RECORD YOUR MIX** (czeka na sygnał, STOP zachowuje krótszy fragment).
4. **MATCH** 0–100 % (domyślnie 85 %) i co dopasować: **TONE** (MEQ), **DYNAMICS** (MULTIBAND), **WIDTH** (SPACE), **LEVEL** (LIMITER).
5. **MATCH** (z referencją) lub **SUGGEST SETTINGS** (bez referencji). Licznik pokazuje czas z limitu 10 s, **CANCEL** przerywa.
   Propozycja jest sprawdzana w silniku wtyczki (głośność i true peak) – bieżące ustawienia się nie zmieniają.
6. **TRY SETTINGS IN B** – poprzednie ustawienia zostają w A, propozycja trafia do B. **TWEAK** zamyka okno w B, **CLOSE** nic nie stosuje.

**A / B** – przełączanie wersji, **A > B** kopiuje bieżącą wersję do drugiej, **UNDO / REDO** cofa / ponawia zastosowanie.
