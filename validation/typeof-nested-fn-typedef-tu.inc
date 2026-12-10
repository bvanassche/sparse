static inline int h_fn(void) { return 0; }
static inline void vf_fn(void) {}
typedef void fn_t(typeof(&h_fn));
typedef fn_t fn_t;
typedef typeof(typeof(vf_fn)) *fp_raw_t;
