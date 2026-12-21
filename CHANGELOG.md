# Changelog

Ten changelog zbiera unikalne, merytoryczne commity z wszystkich gałęzi repozytorium
(`git log --all`). Wspólne commity są wymienione raz. Commity kontrolne Copilot nie są
zapisami zmian projektu.

## 21 grudnia 2026

### Runtime CPU Dispatch (main / C++20)

- Dodano automatyczny wybór scalar/SSE2/AVX2-FMA/NEON z izolacją kompilacji AVX2 i kontrolą dostępności CPU/OS.
- Dodano wymuszenie backendu przez `NCE_CPU_BACKEND` oraz raportowanie go w logu i CSV.
- Rozszerzono testy numeryczne o dostępne kernele oraz dodano testy zakresów, końcówek i odrzucania nieobsługiwanych backendów.
- Domyślna kompilacja x86-64 zawiera opcjonalny kernel AVX2; `NCE_AVX2=OFF` wyłącza jego budowanie.

## 10 grudnia 2026

### Wspólny rdzeń i gałąź `main`

- **3c84c79 - Inicjalizacja projektu 2.0**
  - Dodano C++20 native convolution engine.
  - Dodano FIR/SIMD oraz implementacje FFTW overlap-save i overlap-add.
  - Dodano konfigurację CMake, konfigurację clang-format i dane Windows benchmark.
- **e8055fe - CI, testy i raporty benchmarkowe**
  - Dodano CI dla Linux, macOS i Windows.
  - Dodano CTest z testem numerycznym i benchmark smoke test.
  - Dodano pomiar benchmarkowy dla wariantów SSE2 i AVX2.
- **2e08808 - Poprawka FFTW dla Windows**
  - Naprawiono linkowanie biblioteki FFTW single-precision jako biblioteki współdzielonej.
- **e7da869 - Dokumentacja projektu i roadmapa 3.0**
  - Udokumentowano zastosowania DSP, architekturę, zakres walidacji i ograniczenia.
  - Dodano roadmapę dla kolejnych etapów API, streamingu i akceleratorów.
- **2e808aa - Raport porównania C11/C++11/C++20**
  - Dodano dokumentację pomiarów wydajności na wspólnym procesorze i kompilatorze.
- **ec514e5 - Link do benchmarku w README**
  - Wyróżniono raport porównania implementacji w głównym README.
- **c4583d7 - Powtórzone sweepe benchmarkowe**
  - Rozszerzono raport o trzy rotowane sweepe i mediany konfiguracji.
- **de97fe1 - Podsumowanie powtórzonych pomiarów Linux**
  - Zaktualizowano README o mediany i opis ograniczeń wyników.
- **8c636aa - Priorytety wydajności i roadmapa 3.0**
  - Uporządkowano priorytety wydajności, benchmarku, API i dalszego rozwoju.
- **615092c - Formatowanie źródeł gałęzi `main`**
  - Zastosowano clang-format do bloku SIMD ARM NEON i SSE2 w `src/conv.cpp`.

### Gałąź `cpp11`

- **076e713 - Wariant C++11**
  - Dodano ścisłą konfigurację zgodności C++11 i dostosowano CMake oraz README.
- **4349347 - Kompatybilność MSVC**
  - Naprawiono stałe tablicowe używane przez SIMD w kompilatorze MSVC.
- **0a48274 - Formatowanie źródeł gałęzi `cpp11`**
  - Zastosowano clang-format do `src/conv.cpp`.

### Gałąź `c11`

- **cc6058c - Port benchmarku do C11**
  - Przeniesiono benchmark z C++ do ISO C11 i wątków POSIX.
  - Usunięto z gałęzi C11 źródła i testy właściwe wariantowi C++.
- **fd9fec2 - Dokończenie wariantu C11**
  - Dodano `src/conv.c` oraz konfigurację CMake i CI dla implementacji C11.
