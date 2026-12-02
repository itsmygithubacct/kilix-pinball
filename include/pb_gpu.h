#ifndef PB_GPU_H
#define PB_GPU_H

#include <stdbool.h>

struct pb_session;

/* Whether this build has the native Wayland/EGL/GLES window. */
bool pb_gpu_built(void);
/* Runs the session in a GPU window. Returns 2 when no window can be opened
 * (no Wayland session, no EGL); the caller then falls back to the terminal. */
int pb_gpu_run(struct pb_session *session);

#endif
