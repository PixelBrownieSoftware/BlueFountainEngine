#ifndef USER_DATA_H
#define USER_DATA_H

#include <stdbool.h>
#include <stddef.h>

/* Platform user-data base directory (SDL pref path, with OS env fallbacks).
 * Relative-name validation, joining and directory creation live in BEAL. */
bool user_data_platform_base(char *out, size_t out_size);

#endif
