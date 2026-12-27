/* The save area's clean-up: preserve global settings, non-empty patterns and the last crash record. */
#include "compact.h"

int compact_run(const compact_t *c, uint32_t *kept)
{
    if (!c || !kept || !c->global || !c->pat_keep || !c->pat_len || !c->pat_reader || !c->pat_ids)
        return CP_FAIL;
    *kept = 0;
    bool ok = store2_erase() && store2_append(S2_KIND_GLOBAL, c->global, c->global_len);
    for (int p = 0; ok && p < c->npat; p++) {
        if (c->pat_keep(p)) {
            uint32_t len = c->pat_len(p);
            ok = store2_append_src(CP_KIND_PAT + p, len, c->pat_reader, &c->pat_ids[p]);
            if (ok) *kept += len;
        }
    }
    if (ok && c->crash) ok = store2_append(CP_KIND_CRASH, c->crash, CP_CRASH_LEN);
    return ok ? CP_OK : CP_FAIL;
}
