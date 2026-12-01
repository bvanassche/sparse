struct ov_mt_foo { int a; };
enum ov_mt_enum { OV_MT_A = 0 };
typedef unsigned int __attribute__((bitwise)) ov_mt_bw;

extern int ov_mt_null(struct ov_mt_foo *p) __attribute__((overloadable));
extern double ov_mt_null(int x) __attribute__((overloadable));

extern int ov_mt_unm(struct ov_mt_foo *p);
extern double ov_mt_unm(enum ov_mt_enum e) __attribute__((overloadable));
extern float ov_mt_unm(ov_mt_bw b) __attribute__((overloadable));
