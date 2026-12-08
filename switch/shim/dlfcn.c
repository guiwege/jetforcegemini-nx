#include "dlfcn.h"

// Weak so core_switch.cpp can supply a strong dlsym that answers GLideN64's
// mupen "core" lookups from a static table (Config* / VidExt_* / PluginGetVersion).
__attribute__((weak)) void *dlsym(void *handle, const char *name) {
    (void)handle;
    (void)name;
    return NULL;
}
