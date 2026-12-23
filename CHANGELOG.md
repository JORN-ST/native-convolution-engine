# Changelog

Ten changelog zbiera unikalne, merytoryczne commity z wszystkich gałęzi repozytorium
(`git log --all`). Wspólne commity są wymienione raz. Commity kontrolne Copilot nie są
zapisami zmian projektu.

## Zmiany po 0.2 Alpha 1

- Dodano Valgrind CI (Memcheck, Helgrind, DRD) dla main z artefaktami logów i kontrolą błędów pamięci oraz współbieżności.

- Wspólny format `benchmark.json` 1.0 dla C11, C++11, C++20 i Rust. Każda konfiguracja zawiera trzy czasy, medianę, rozstęp międzykwartylowy, przepustowość i wynik kontroli numerycznej.
- Dodano informacje o środowisku, schemat JSON i test zgodności z `profile.csv`. Wydane wcześniej paczki Alpha 1 pozostają bez zmian.

## 23 grudnia 2026 — 0.2 Alpha 1

- Ujednolicono numer wersji projektu na 0.2. Cargo używa zapisu 0.2.0.

## 22 grudnia 2026 — Port Rust

- Dodano gałąź [`rust`](https://github.com/JORN-ST/native-convolution-engine/tree/rust) z portem silnika C++20. Cargo buduje bibliotekę i benchmark `native_convolution` z zachowanym formatem `profile.csv`.
- Port obejmuje scalar, SSE2, AVX2/FMA i NEON, overlap-save, overlap-add, stałą pulę wątków oraz ponowne użycie wyrównanych buforów i planów FFTW.
- Dodano testy zgodności z referencją FP64, test ponownego użycia wątków oraz workflow Rust CI z macierzą platform i kontrolą fallbacku SSE2 pod QEMU.

## 22 grudnia 2026 — Stała pula wątków i bufory FFT

- W implementacjach C11, C++11 i C++20 wątek główny wykonuje część obliczeń. Dla limitu 4 program tworzy trzy wątki pomocnicze na cały przebieg. Nieużywane wątki czekają na zmiennych warunkowych.
- Linux przydziela najpierw osobne rdzenie fizyczne w granicach maski procesu. Ustawienie `NCE_AFFINITY=off` pozostawia wybór systemowi.
- Każdy wątek ponownie wykorzystuje swój bufor i plany FFTW dla danego rozmiaru. Overlap-add równolegle sumuje tylko wspólne fragmenty sąsiednich zakresów.
- Test `numerical_pool_reuse` sprawdza ciągłość pracy wątków, zmianę liczby zadań, ponowne użycie planów i zgodność wyników na granicach bloków.

### Wyniki CI po zmianie obsługi wątków

- Na gałęziach `main` ([`d37ba1e`](https://github.com/JORN-ST/native-convolution-engine/commit/d37ba1e01e99084c0bc83fc53bb9928cb321fc8c)), `cpp11` ([`e3eb3e6`](https://github.com/JORN-ST/native-convolution-engine/commit/e3eb3e6096dd7d45099f8e8a678c436ca16526e1)) i `c11` ([`a6b0b6b`](https://github.com/JORN-ST/native-convolution-engine/commit/a6b0b6ba5d4d7a881f99981faf630ef644606324)) pomyślnie zakończyło się 12 z 15 uruchomień GitHub Actions. W 13 konfiguracjach Linuksa i Windowsa CTest uruchomił testy łącznie 62 razy. Wszystkie zakończyły się powodzeniem, w tym `numerical_pool_reuse` w każdej konfiguracji.
- GitHub oznaczył [CI #61](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091), [CI #59](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567) i [CI #60](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179157) jako nieudane. We wszystkich trzech przypadkach GitHub anulował zadanie macOS przed przydzieleniem maszyny. Wersje dla macOS pozostają niezweryfikowane.
- Wszystkie 72 grupy pomiarów jednowątkowych przeszły kontrolę regresji wydajności. [Raport CI](https://github.com/JORN-ST/native-convolution-engine/blob/main/benchmarks/ci-validation-2026-12-22.md#persistent-workers-and-fft-workspaces) zawiera wyniki dla każdej platformy i [dane CSV](https://github.com/JORN-ST/native-convolution-engine/blob/main/benchmarks/ci-performance-2026-12-22.csv) z odnośnikami do pomiarów.

## 22 grudnia 2026 — Rozszerzenie CI

### Added — wszystkie implementacje

- [Performance Regression CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/performance-regression.yml): porównanie bazowego i aktualnego commita na tym samym runnerze, pięć naprzemiennych par pomiarów z przypisaniem do jednego logicznego CPU, osobno dla backendów auto i scalar. Bramka regresji wykrywa spadek mediany ilorazów przepustowości grupy (liczba tapów, metoda) o ponad 25% w co najmniej czterech z pięciu powtórzeń. Raporty CSV, podsumowania i logi jako artefakty.
- [CPU Compatibility CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/cpu-compatibility.yml): QEMU (qemu64 i Nehalem), testy SSE2 jako fallback tego samego pliku binarnego z opcjonalnym AVX2, natywne AVX2/FMA, kompilacja z wyłączonym AVX2 oraz natywne ARM64 NEON. Kontrola odrzucania nieobsługiwanych backendów.
- [CodeQL](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/codeql.yml): ręczna kompilacja C/C++ przez CMake i analiza z rozszerzonym zestawem zapytań bezpieczeństwa. Skanowanie push/PR, uruchomienia ręczne i cotygodniowe skanowanie gałęzi domyślnej.
- [Android NDK CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/android-ndk.yml): cross-kompilacja Clang/NDK r27c dla arm64-v8a, armeabi-v7a i x86_64 (min. API 24), statyczne FFTW 3.3.10 ze zweryfikowaną sumą SHA-256 źródeł, sprawdzenie nagłówków ELF. Testy wykonawcze dispatch, poprawności numerycznej i benchmark smoke na emulatorze Android 14 x86-64 oraz artefakty z binariami i logami.

| Gałąź | CPU Compatibility | Performance Regression | CodeQL | Android NDK CI |
|---|---|---|---|---|
| `main` | [f5deb7a](https://github.com/JORN-ST/native-convolution-engine/commit/f5deb7a5a377ba3cb4a9794214ea60271b73acb6) | [f12f4b5](https://github.com/JORN-ST/native-convolution-engine/commit/f12f4b596c6ac4d5741279e5fbf85510a7053350) | [09c77f4](https://github.com/JORN-ST/native-convolution-engine/commit/09c77f45bd3c6911dabef3cec65183af3b42c6c5) | [b18a4ee](https://github.com/JORN-ST/native-convolution-engine/commit/b18a4ee9459a1cb6fc2254a46811b109927a1395) |
| `c11` | [2542d22](https://github.com/JORN-ST/native-convolution-engine/commit/2542d22ae1af24a2779711b2881d2918fefa0d29) | [9235fd9](https://github.com/JORN-ST/native-convolution-engine/commit/9235fd903bfc82ad2aea09805d6f0c379bd0d42b) | [546a308](https://github.com/JORN-ST/native-convolution-engine/commit/546a3082f3a5af6a8bb5b1ecc54e9a74950ef281) | [395ff32](https://github.com/JORN-ST/native-convolution-engine/commit/395ff3237b46fbed612ebe7f89597dd425c926c6) |
| `cpp11` | [232a12b](https://github.com/JORN-ST/native-convolution-engine/commit/232a12bb342dea7fc4586b9baf457d8803f7a68a) | [af6bae9](https://github.com/JORN-ST/native-convolution-engine/commit/af6bae9af5376ba1c773870dcf443039d189d1f4) | [763be36](https://github.com/JORN-ST/native-convolution-engine/commit/763be36a9219cac878017a8a15338c821c149fd4) | [6585729](https://github.com/JORN-ST/native-convolution-engine/commit/6585729e2a6cf98f10f5626a133394e53f7cdaeb) |

### Fixed and verified

- W gałęzi `c11` zmieniono runner z macOS 15 na macOS 26 ARM64 ([6ffb9dd](https://github.com/JORN-ST/native-convolution-engine/commit/6ffb9dd2817b132e3d3ca61e8e66bc278925875d)). Wcześniejsze próby nie uzyskały runnera; [CI #55](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231734) zakończyło się pomyślnie (4/4 zadań, macOS CTest 3/3).
- Opublikowano [raport Android NDK](https://github.com/JORN-ST/native-convolution-engine/blob/main/benchmarks/android-ndk-2026-12-22.md) (360 poprawnych konfiguracji na emulatorach x86-64) i [raport cloud](https://github.com/JORN-ST/native-convolution-engine/blob/main/benchmarks/cloud-2026-12-21.md). Nie są to pomiary wydajności na fizycznym telefonie ani nowe pomiary macOS.
- Poniższe wyniki dotyczą wcześniejszych commitów, sprzed wprowadzenia stałej puli wątków.

| Branch | Validated commit | CI | Performance Regression | CPU Compatibility | CodeQL | Android NDK CI |
|---|---|---|---|---|---|---|
| `main` | [`5f18812`](https://github.com/JORN-ST/native-convolution-engine/commit/5f188120f1e63b2b259f94f557a2835fa8193251) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194193) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194073) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194203) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194171) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194143) |
| `c11` | [`6ffb9dd`](https://github.com/JORN-ST/native-convolution-engine/commit/6ffb9dd2817b132e3d3ca61e8e66bc278925875d) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231734) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231742) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231794) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231900) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231807) |
| `cpp11` | [`dddc7c9`](https://github.com/JORN-ST/native-convolution-engine/commit/dddc7c9eaecc69f8c6b4a61aac6872c2698d7926) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264312) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264317) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264280) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264387) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264277) |

Pełny [raport walidacji CI](https://github.com/JORN-ST/native-convolution-engine/blob/main/benchmarks/ci-validation-2026-12-22.md).

### Scope and validation

- Zmiany dotyczą konfiguracji CI i dokumentacji; nie zmieniają algorytmów silnika ani jego API.
- Wyniki dla późniejszych commitów można sprawdzić w [GitHub Actions](https://github.com/JORN-ST/native-convolution-engine/actions).
- ARM64 i ARMv7 w Android CI mają kontrolę cross-kompilacji, nie testy wykonawcze na fizycznych urządzeniach. Bezpośredni FIR dla ARMv7 używa kodu scalar; osobnego kernela NEON ARMv7 jeszcze nie ma. Artefakty Androida to pliki ELF, nie APK.
- Współdzielony runner może wprowadzać szum pomiarowy; próg regresji wymaga kalibracji na stałym sprzęcie. Brak nowych deklaracji wzrostu wydajności lub potwierdzenia bezpieczeństwa.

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

- **3c84c79 - Inicjalizacja projektu**
  - Dodano C++20 native convolution engine.
  - Dodano FIR/SIMD oraz implementacje FFTW overlap-save i overlap-add.
  - Dodano konfigurację CMake, konfigurację clang-format i dane Windows benchmark.
- **e8055fe - CI, testy i raporty benchmarkowe**
  - Dodano CI dla Linux, macOS i Windows.
  - Dodano CTest z testem numerycznym i benchmark smoke test.
  - Dodano pomiar benchmarkowy dla wariantów SSE2 i AVX2.
- **2e08808 - Poprawka FFTW dla Windows**
  - Naprawiono linkowanie biblioteki FFTW single-precision jako biblioteki współdzielonej.
- **e7da869 - Dokumentacja projektu i roadmapa**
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
- **8c636aa - Priorytety wydajności i roadmapa**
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

- main: dodano RAII cleanup FFTW po zakończeniu wątków i zniszczeniu planów (benchmark oraz testy numeryczne i puli).

- Dodano pełne profilowanie benchmarku Valgrind: Memcheck na PR, Massif, Cachegrind i Callgrind ręcznie oraz w cotygodniowej macierzy wszystkich gałęzi z main.

- Naprawiono diagnostykę zamykania WorkerPool (#9): powiadomienia pod mutexem i dokładnie jedna zmienna warunkowa na wątek pomocniczy. Bez wyłączania kontroli Helgrind/DRD.
