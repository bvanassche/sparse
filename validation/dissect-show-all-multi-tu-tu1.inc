#define DISSECT_TU1_MAC 1
enum dissect_tu1_e { DTE_1 = 0 };
struct dissect_tu1_s { int b; };
int dissect_tu1_fn(enum dissect_tu1_e e) { return e; }
