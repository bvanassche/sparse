#define DISSECT_PRE_MAC 1
typedef int dissect_pre_t;
struct dissect_pre_fwd;
struct dissect_pre_s { int a; };
enum dissect_pre_e { DPE_A = 1 };
extern int dissect_pre_var;
static inline int dissect_pre_fn(int x) { return x; }
