#!/bin/bash
set -euo pipefail
for lang in cpp rust; do
  dir=dist/$lang
  test "$(find "$dir" -name 'NCE-*' | wc -l)" = 5
  (cd "$dir" && sha256sum * > ../sums && mv ../sums SHA256SUMS.txt)
done
cpp=v0.2-alpha.1
rust=rust-v0.2-alpha.1
test "$(gh api "repos/$GH_REPO/git/ref/tags/$cpp" --jq .object.sha)" = "$CPP_SHA"
if ! gh release view "$rust" >/dev/null 2>&1; then
  test "$(gh api "repos/$GH_REPO/git/matching-refs/tags/$rust" --jq length)" = 0
  gh release create "$rust" --target "$RUST_SHA" --draft --prerelease \
    --title 'Native Convolution Engine 0.2 Alpha 1 · Rust' \
    --notes "Rust edition of the complex IQ benchmark. Compare direct FIR with FFTW overlap-save and overlap-add using persistent workers and an FP64 reference. [Rust documentation](https://github.com/$GH_REPO/blob/$rust/README.md)"
fi
test "$(gh release view "$rust" --json targetCommitish --jq .targetCommitish)" = "$RUST_SHA"
for lang in rust cpp; do
  tag=$cpp
  if [ "$lang" = rust ]; then tag=$rust; fi
  gh release view "$tag" --json body --jq .body | sed '/^## Prebuilt CLI packages/,$d' > notes
  sed -i 's/This is a source release. //g' notes
  cat >> notes <<'EOF'

## Prebuilt CLI packages

Download the NCE archive for Windows x64, Linux x64/ARM64 or Android ARM64/ARMv7. Verify SHA256SUMS.txt and extract to a writable folder. Run **run.bat 4** on Windows or **sh run.sh 4** on Linux and Android. Use **verify** for numerical checks. The bundled README describes all six launchers.

FFTW 3.3.10 is statically linked. Desktop archives passed native tests and a post-extraction check. Android CLI builds (API 24+) were cross-compiled and inspected, without an ARM device run. ARMv7 uses scalar FIR. The historical PDF covers the C/C++ QEMU benchmarks only.

The source archives below include the engine source, FFTW source and build scripts (rebuild.tar.gz).
EOF
  gh release upload "$tag" dist/"$lang"/* --clobber
  gh release edit "$tag" --notes-file notes --prerelease --draft=false
  test "$(gh api "repos/$GH_REPO/git/ref/tags/$tag" --jq .object.sha)" = "$(if [ "$lang" = rust ]; then echo "$RUST_SHA"; else echo "$CPP_SHA"; fi)"
  gh release view "$tag" --json assets --jq '.assets[].name'
done
