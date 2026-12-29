#ifndef CPUID_H
#define CPUID_H

#include <stdint.h>

struct cpu_info {
    char vendor[13];       /* e.g. "GenuineIntel", "AuthenticAMD" */
    char brand[49];        /* e.g. "Intel(R) Core(TM) i7-9700K CPU @ 3.60GHz" */
    int has_brand_string;  /* not all CPUs support the extended brand leaves */
    uint32_t max_std_leaf;
    uint32_t max_ext_leaf;

    /* A handful of the most commonly-checked feature bits */
    int has_fpu, has_tsc, has_mmx, has_sse, has_sse2;
    int has_sse3, has_sse4_1, has_sse4_2, has_avx;
    int has_hypervisor; /* set when running under a VM - QEMU included */

    uint32_t family, model, stepping;
};

/* Fills in `out` by querying CPUID directly. Safe to call any time
 * after protected mode is entered - CPUID needs no special privilege. */
void cpuid_detect(struct cpu_info* out);

#endif
