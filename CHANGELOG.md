# Changelog

Ten changelog zbiera unikalne, merytoryczne commity z wszystkich gałęzi repozytorium
(`git log --all`). Wspólne commity są wymienione raz. Commity kontrolne Copilot nie są
zapisami zmian projektu.

## 21 grudnia 2026 — Runtime CPU Dispatch

### Added — wszystkie implementacje

- Automatyczny wybór kernela bezpośredniego FIR: AVX2 + FMA na zgodnych CPU x86-64 (z kontrolą obsługi stanu rejestrów przez system), SSE2 jako fallback na x86-64, NEON na AArch64 oraz scalar na pozostałych platformach.
- Izolacja kodu AVX2/FMA w osobnej jednostce translacji. Domyślna kompilacja x86-64 zawiera opcjonalny kernel AVX2; `-DNCE_AVX2=OFF` wyłącza jego budowanie.
- Ręczny wybór backendu przez `NCE_CPU_BACKEND=auto|scalar|sse2|avx2|neon`. Nieznany lub niedostępny backend kończy wykonanie kodem 2.
- Raportowanie wybranego backendu w logu i kolumnie `cpu_backend` w `profile.csv`; FFTW nadal wybiera własną implementację.

### Changed

- Zachowano standardy C++20, ISO C11 i C++11 oraz dotychczasowe modele wątków.
- Przenośna kompilacja z domyślnymi flagami ISA; `NCE_NATIVE=ON` i niestandardowe globalne flagi ISA mogą ograniczyć przenośność.

### Tests

- Dodano testy wyboru backendów, zakresów, krótkich końcówek, poprawności numerycznej oraz odrzucania nieobsługiwanych żądań.
- Potwierdzono poprawne zakończenie workflow GitHub Actions dla wszystkich trzech commitów wdrożeniowych.

| Gałąź | Implementacja | Commit | CI |
|---|---|---|---|
| [main](https://github.com/JORN-ST/native-convolution-engine/tree/main) | C++20 | [b0afd1c](https://github.com/JORN-ST/native-convolution-engine/commit/b0afd1ca842483c6aa37800e4a44490b83573552) | [PASS — #19](https://github.com/JORN-ST/native-convolution-engine/actions/runs/50908304685) |
| [c11](https://github.com/JORN-ST/native-convolution-engine/tree/c11) | ISO C11 | [5b307ee](https://github.com/JORN-ST/native-convolution-engine/commit/5b307eeb50f8dcb440683063b1845abc699223ea) | [PASS — #21](https://github.com/JORN-ST/native-convolution-engine/actions/runs/50909138775) |
| [cpp11](https://github.com/JORN-ST/native-convolution-engine/tree/cpp11) | C++11 | [1d07d15](https://github.com/JORN-ST/native-convolution-engine/commit/1d07d150c03f94b4f5c1dca26490c4ae9b7bad9d) | [PASS — #20](https://github.com/JORN-ST/native-convolution-engine/actions/runs/50909134104) |

### Scope

- Wybór ISA nie jest rankingiem zmierzonej wydajności. Dotychczasowe benchmarki pozostają historyczne; nie stanowią nowych pomiarów po wdrożeniu dispatch.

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
