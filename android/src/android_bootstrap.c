/*
 * Android shared-library startup shim.
 *
 * SDLActivity loads libmain.so after the Java activity has extracted the
 * bundled BEAL runtime/project assets and populated the environment.  The
 * engine expects relative paths such as "beal/runtime/..." to resolve from
 * the extracted bundle root, so this constructor switches into that root
 * before SDL_main() is invoked from the SDL thread.
 */
#ifdef __ANDROID__

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

__attribute__((constructor))
static void bfe_android_bootstrap(void) {
    const char *root = getenv("BFE_ANDROID_ROOT");
    if (!root || !*root) return;
    if (chdir(root) != 0)
        fprintf(stderr, "[ANDROID] Could not enter bundle root: %s\n", root);
}

#endif
