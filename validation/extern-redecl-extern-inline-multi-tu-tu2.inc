extern inline long f1(void);
long f1(void) { return 0; }
extern inline void f2(void);
extern void f2(void);
extern inline int v1(void);
extern inline int ok_fn(void) { return 2; }
extern int ok_fn(void);
int use_ok(void) { return ok_fn(); }
