enum G : unsigned char;

void f(typeof(__builtin_choose_expr(_Alignof(enum G) == 16, 0LL, (short)0)) x,
       typeof(x) *yp, void (*cb)());
void f(typeof(__builtin_choose_expr(_Alignof(enum G) == 16, 0LL, (short)0)) x,
       typeof(x) *yp, void (*cb)(int));
