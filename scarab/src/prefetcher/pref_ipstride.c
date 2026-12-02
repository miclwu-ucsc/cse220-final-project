// pref_ipstride.c : PC-indexed (IP) stride prefetcher
//
// One table entry per load PC: last line, stride (in lines) and a saturating confidence
// counter. When the same stride repeats, the entry prefetches ahead of the demand stream:
// a per-entry "frontier" runs up to PREF_IPSTRIDE_DISTANCE strides ahead, at most
// PREF_IPSTRIDE_DEGREE new lines per training event (so lines are not re-requested).
//
// Same-line repeats (delta 0) are ignored, which matters at the DCACHE where every access
// trains; at the MLC the stream is already the DCACHE's miss stream.
//
// Metadata: PREF_IPSTRIDE_TABLE_N entries x ~100 bits in hardware (tag, last line, stride,
// confidence) -- well under the 256KB limit.

#include "prefetcher/pref_ipstride.h"

#include "globals/assert.h"
#include "globals/global_defs.h"
#include "globals/global_types.h"
#include "globals/global_vars.h"
#include "globals/utils.h"

#include "debug/debug.param.h"
#include "debug/debug_macros.h"
#include "debug/debug_print.h"

#include "core.param.h"
#include "general.param.h"
#include "memory/memory.param.h"
#include "prefetcher/pref.param.h"
#include "prefetcher/pref_ipstride.param.h"

#include "prefetcher/pref_common.h"

#include "op.h"
#include "statistics.h"

/* One shared prefetcher instance for all cores, as in pref_stride.c: proc_id is ignored. */
static ipstride_prefetchers ipstride_array;

static Pref_Ipstride* ipstride_new_instance(HWP* hwp, Pref_Train_Level level) {
  if (!pref_hwp_instance_enabled(hwp, level))
    return NULL;
  Pref_Ipstride* p = (Pref_Ipstride*)calloc(1, sizeof(Pref_Ipstride));
  p->hwp_info = hwp->hwp_info;
  hwp->hwp_info->enabled = TRUE;
  p->type = pref_hwp_instance_dest(hwp, level);
  p->table = (Ipstride_Entry*)calloc(PREF_IPSTRIDE_TABLE_N, sizeof(Ipstride_Entry));
  return p;
}

void pref_ipstride_init(HWP* hwp) {
  if (!pref_hwp_enabled(hwp))
    return;
  ipstride_array.ipstride_hwp_dcache = ipstride_new_instance(hwp, PREF_TRAIN_LEVEL_DCACHE);
  ipstride_array.ipstride_hwp_umlc = ipstride_new_instance(hwp, PREF_TRAIN_LEVEL_UMLC);
  ipstride_array.ipstride_hwp_ul1 = ipstride_new_instance(hwp, PREF_TRAIN_LEVEL_UL1);
}

static void ipstride_train(Pref_Ipstride* p, Addr lineAddr, Addr loadPC, Flag is_hit) {
  if (!p || loadPC == 0)
    return;

  const long long line = (long long)(lineAddr >> LOG2(DCACHE_LINE_SIZE));

  /* find the PC's entry; remember the replacement victim (invalid first, else LRU) */
  Ipstride_Entry* e = NULL;
  Ipstride_Entry* victim = &p->table[0];
  for (uns i = 0; i < PREF_IPSTRIDE_TABLE_N; i++) {
    Ipstride_Entry* c = &p->table[i];
    if (c->valid && c->tag == loadPC) {
      e = c;
      break;
    }
    if (!c->valid) {
      if (victim->valid)
        victim = c;
    } else if (victim->valid && c->last_access < victim->last_access) {
      victim = c;
    }
  }

  if (!e) {
    if (is_hit && !PREF_IPSTRIDE_ALLOC_ON_HIT)
      return;
    victim->valid = TRUE;
    victim->tag = loadPC;
    victim->last_line = line;
    victim->pf_line = line;
    victim->stride = 0;
    victim->conf = 0;
    victim->last_access = cycle_count;
    return;
  }

  e->last_access = cycle_count;
  const long long delta = line - e->last_line;
  if (delta == 0)
    return; /* same line again: no new information */
  e->last_line = line;

  if (delta == e->stride) {
    if (e->conf < PREF_IPSTRIDE_CONF_MAX)
      e->conf++;
  } else {
    if (e->conf > 0)
      e->conf--;
    if (e->conf == 0) { /* lost confidence: adopt the new stride */
      e->stride = delta;
      e->pf_line = line;
    }
  }

  if (e->conf < PREF_IPSTRIDE_CONF_THRESH || e->stride == 0)
    return;
  const long long s = e->stride;
  if ((s > 0 ? s : -s) > (long long)PREF_IPSTRIDE_MAX_STRIDE)
    return;

  /* the frontier must be ahead of the demand stream; if demand caught up, restart from it */
  if ((s > 0 && e->pf_line <= line) || (s < 0 && e->pf_line >= line))
    e->pf_line = line;
  const long long limit = line + s * (long long)PREF_IPSTRIDE_DISTANCE;

  for (uns k = 0; k < PREF_IPSTRIDE_DEGREE; k++) {
    const long long next = e->pf_line + s;
    if ((s > 0 && next > limit) || (s < 0 && next < limit) || next < 0)
      break;
    if (!pref_addto_dest_req_queue(0, p->type, (Addr)next, p->hwp_info->id))
      break; /* queue full: retry on a later access */
    e->pf_line = next;
  }
}

void pref_ipstride_ul1_hit(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist) {
  ipstride_train(ipstride_array.ipstride_hwp_ul1, lineAddr, loadPC, TRUE);
}
void pref_ipstride_ul1_miss(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist) {
  ipstride_train(ipstride_array.ipstride_hwp_ul1, lineAddr, loadPC, FALSE);
}
void pref_ipstride_umlc_hit(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist) {
  ipstride_train(ipstride_array.ipstride_hwp_umlc, lineAddr, loadPC, TRUE);
}
void pref_ipstride_umlc_miss(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist) {
  ipstride_train(ipstride_array.ipstride_hwp_umlc, lineAddr, loadPC, FALSE);
}
void pref_ipstride_dl0_hit(Addr lineAddr, Addr loadPC) {
  ipstride_train(ipstride_array.ipstride_hwp_dcache, lineAddr, loadPC, TRUE);
}
void pref_ipstride_dl0_miss(Addr lineAddr, Addr loadPC) {
  ipstride_train(ipstride_array.ipstride_hwp_dcache, lineAddr, loadPC, FALSE);
}
