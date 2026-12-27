#include "user_data.h"
#include <string.h>
#ifdef BFE_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

bool user_data_platform_base(char *out, size_t out_size) {
    if (!out || out_size == 0) return false;
#ifdef BFE_HAVE_SDL3
    char *pref = SDL_GetPrefPath("BlueFountain", "Engine");
    if (!pref) return false;
    size_t len = strlen(pref);
    while (len > 1 && (pref[len - 1] == '/' || pref[len - 1] == '\\'))
        len--;
    if (len >= out_size) len = out_size - 1;
    memcpy(out, pref, len);
    out[len] = '\0';
    SDL_free(pref);
    return true;
#else
    (void)out; (void)out_size;
    return false;
#endif
}
