#ifndef NATIVE_RUNTIME_HOST_H
#define NATIVE_RUNTIME_HOST_H

#include <stdbool.h>

/* Run the compiled native BEAL runtime image in-process. Returns true when the
 * native path was selected (and ran); false means fall back to the legacy path
 * or report startup failure. */
bool native_runtime_supported(void);
bool native_runtime_host_run(const char *game_file, const char *argv0);

#endif
