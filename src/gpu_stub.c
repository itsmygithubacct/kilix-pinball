#include "pb_gpu.h"
bool pb_gpu_available(void) { return false; }
int pb_gpu_run(const pb_launch *launch) { (void)launch; return 2; }
