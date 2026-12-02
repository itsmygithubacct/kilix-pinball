#include "pb_gpu.h"

bool pb_gpu_built(void)
{
    return false;
}

int pb_gpu_run(struct pb_session *session)
{
    (void)session;
    return 2;
}
