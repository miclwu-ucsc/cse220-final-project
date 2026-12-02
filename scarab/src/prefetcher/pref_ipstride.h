// pref_ipstride.h : PC-indexed (IP) stride prefetcher

#ifndef __PREF_IPSTRIDE_H__
#define __PREF_IPSTRIDE_H__

#include "pref_common.h"

typedef struct Ipstride_Entry_Struct {
  Flag valid;
  Addr tag;           // load PC
  long long last_line;  // line index of this PC's previous access
  long long pf_line;    // line index of the last line prefetched (prefetch frontier)
  long long stride;     // in cache lines
  uns conf;             // saturating confidence counter
  Counter last_access;  // for LRU replacement
} Ipstride_Entry;

typedef struct Pref_Ipstride_Struct {
  HWP_Info* hwp_info;
  Ipstride_Entry* table;
  HWP_Type type;  // where this instance's prefetches go
} Pref_Ipstride;

typedef struct {
  Pref_Ipstride* ipstride_hwp_dcache;  // one instance per configured training level
  Pref_Ipstride* ipstride_hwp_umlc;
  Pref_Ipstride* ipstride_hwp_ul1;
} ipstride_prefetchers;

/* HWP interface */
void pref_ipstride_init(HWP* hwp);
void pref_ipstride_ul1_miss(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist);
void pref_ipstride_ul1_hit(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist);
void pref_ipstride_umlc_miss(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist);
void pref_ipstride_umlc_hit(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist);
void pref_ipstride_dl0_miss(Addr lineAddr, Addr loadPC);
void pref_ipstride_dl0_hit(Addr lineAddr, Addr loadPC);

#endif /* __PREF_IPSTRIDE_H__ */
