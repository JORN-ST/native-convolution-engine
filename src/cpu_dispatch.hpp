#pragma once

struct IQ {
    float r, i;
};
static_assert(sizeof(IQ) == 8, "IQ must contain two floats");

namespace nce {
enum class Backend { scalar, sse2, avx2, neon };
using Kernel = void (*)(const float *, const float *, const IQ *, int, IQ *, int, int);

// Kernels compute the forward-window complex FIR over [begin, end).
void scalar_kernel(const float *, const float *, const IQ *, int, IQ *, int, int);
bool supported(Backend backend);
Backend best_backend();
const char *backend_name(Backend backend);
// Null, empty or "auto" selects the best backend. Unsupported names throw.
Backend select_backend(const char *requested);
Kernel kernel_for(Backend backend);
}
