#ifndef PB_PATHS_H
#define PB_PATHS_H

#include <stdbool.h>
#include <stddef.h>

#define PB_DATA_ENV "KILIX_PINBALL_DATA_DIR"

/* Data root: $KILIX_PINBALL_DATA_DIR, else the source tree next to the
 * executable, else the installed share directory. */
bool pb_data_root(char *path, size_t capacity);
/* Resolve a relative data path; rejects absolute paths and dot components. */
bool pb_data_path(const char *relative, char *path, size_t capacity);

#endif
