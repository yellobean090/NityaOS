/* cpuid.c - hardware self-identification via the CPUID instruction.
 *
 * CPUID is a single x86 instruction: put a "leaf" number in eax (and
 * sometimes a "subleaf" in ecx), execute it, and the CPU hands back
 * information about itself in eax/ebx/ecx/edx - vendor, model name,
 * which instruction set extensions exist, and more. No privilege
 * required, no hardware setup needed - it's the same instruction real
 * OSes use to decide "can I use SSE4 here" before ever trying to.
 */

#include "cpuid.h"

static inline void cpuid(uint32_t leaf, uint32_t subleaf,
                          uint32_t* eax, uint32_t* ebx, uint32_t* ecx, uint32_t* edx) {
    __asm__ volatile (
        "cpuid"
        : "=a" (*eax), "=b" (*ebx), "=c" (*ecx), "=d" (*edx)
        : "a" (leaf), "c" (subleaf)
    );
}

static void copy_dword(char* dest, uint32_t val) {
    dest[0] = (char) (val & 0xFF);
    dest[1] = (char) ((val >> 8) & 0xFF);
    dest[2] = (char) ((val >> 16) & 0xFF);
    dest[3] = (char) ((val >> 24) & 0xFF);
}

/* Brand strings come padded with leading/trailing spaces and sometimes
 * null bytes mid-string on older CPUs - trim so it displays cleanly. */
static void trim_string(char* s) {
    int len = 0;
    while (s[len]) len++;

    int start = 0;
    while (start < len && s[start] == ' ') start++;

    int end = len - 1;
    while (end >= start && (s[end] == ' ' || s[end] == '\0')) end--;

    int out = 0;
    for (int i = start; i <= end; i++) {
        s[out++] = s[i];
    }
    s[out] = '\0';
}

void cpuid_detect(struct cpu_info* out) {
    uint32_t eax, ebx, ecx, edx;

    /* Leaf 0: max supported standard leaf + vendor string. The vendor
     * string comes back in ebx:edx:ecx - yes, that specific order,
     * a long-standing CPUID oddity. */
    cpuid(0, 0, &eax, &ebx, &ecx, &edx);
    out->max_std_leaf = eax;
    copy_dword(out->vendor + 0, ebx);
    copy_dword(out->vendor + 4, edx);
    copy_dword(out->vendor + 8, ecx);
    out->vendor[12] = '\0';

    /* Leaf 1: family/model/stepping + feature flags. */
    out->has_fpu = out->has_tsc = out->has_mmx = out->has_sse = out->has_sse2 = 0;
    out->has_sse3 = out->has_sse4_1 = out->has_sse4_2 = out->has_avx = 0;
    out->has_hypervisor = 0;
    out->family = out->model = out->stepping = 0;

    if (out->max_std_leaf >= 1) {
        cpuid(1, 0, &eax, &ebx, &ecx, &edx);

        out->stepping = eax & 0xF;
        uint32_t base_family = (eax >> 8) & 0xF;
        uint32_t base_model = (eax >> 4) & 0xF;
        uint32_t ext_family = (eax >> 20) & 0xFF;
        uint32_t ext_model = (eax >> 16) & 0xF;

        out->family = base_family + (base_family == 0xF ? ext_family : 0);
        out->model = (base_family == 0x6 || base_family == 0xF)
                     ? (base_model | (ext_model << 4)) : base_model;

        out->has_fpu  = (edx >> 0) & 1;
        out->has_tsc  = (edx >> 4) & 1;
        out->has_mmx  = (edx >> 23) & 1;
        out->has_sse  = (edx >> 25) & 1;
        out->has_sse2 = (edx >> 26) & 1;

        out->has_sse3    = (ecx >> 0) & 1;
        out->has_sse4_1  = (ecx >> 19) & 1;
        out->has_sse4_2  = (ecx >> 20) & 1;
        out->has_avx     = (ecx >> 28) & 1;
        out->has_hypervisor = (ecx >> 31) & 1;
    }

    /* Extended leaves (0x80000000+) hold the human-readable brand
     * string, if the CPU supports them at all. */
    cpuid(0x80000000, 0, &eax, &ebx, &ecx, &edx);
    out->max_ext_leaf = eax;
    out->has_brand_string = (eax >= 0x80000004);

    if (out->has_brand_string) {
        cpuid(0x80000002, 0, &eax, &ebx, &ecx, &edx);
        copy_dword(out->brand + 0, eax);
        copy_dword(out->brand + 4, ebx);
        copy_dword(out->brand + 8, ecx);
        copy_dword(out->brand + 12, edx);

        cpuid(0x80000003, 0, &eax, &ebx, &ecx, &edx);
        copy_dword(out->brand + 16, eax);
        copy_dword(out->brand + 20, ebx);
        copy_dword(out->brand + 24, ecx);
        copy_dword(out->brand + 28, edx);

        cpuid(0x80000004, 0, &eax, &ebx, &ecx, &edx);
        copy_dword(out->brand + 32, eax);
        copy_dword(out->brand + 36, ebx);
        copy_dword(out->brand + 40, ecx);
        copy_dword(out->brand + 44, edx);

        out->brand[48] = '\0';
        trim_string(out->brand);
    } else {
        out->brand[0] = '\0';
    }
}
