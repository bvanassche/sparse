typedef int fn_a(int);
typedef typeof(int) fn_a();

typedef int (*fp_t)(int);
typedef typeof(int) (*fp_t)();

extern fn_a *g_fp;
extern const fp_t g_cfp;
extern fn_a *g_arr[2];
