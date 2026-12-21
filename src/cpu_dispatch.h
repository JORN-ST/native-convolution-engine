#ifndef NCE_CPU_DISPATCH_H
#define NCE_CPU_DISPATCH_H

typedef struct { float r, i; } IQ;
_Static_assert(sizeof(IQ) == 8, "IQ must contain two floats");

typedef enum { NCE_SCALAR, NCE_SSE2, NCE_AVX2, NCE_NEON } NceBackend;
typedef void (*NceKernel)(const float *, const float *, const IQ *, int, IQ *, int, int);

// Kernels compute the forward-window complex FIR over [begin, end).
void nce_scalar_kernel(const float *, const float *, const IQ *, int, IQ *, int, int);
int nce_supported(NceBackend backend);
NceBackend nce_best_backend(void);
const char *nce_backend_name(NceBackend backend);
// Returns 1 on success, 0 for an unknown/unavailable request.
int nce_select_backend(const char *requested, NceBackend *backend);
// Returns NULL if the backend cannot be safely executed.
NceKernel nce_kernel_for(NceBackend backend);
#endif
