#ifndef PB_GPU_H
#define PB_GPU_H
#include <stdbool.h>
typedef struct pb_launch pb_launch;
bool pb_gpu_available(void);
/* Returns 2 when the native backend is unavailable (caller falls back). */
int pb_gpu_run(const pb_launch *launch);
#endif
