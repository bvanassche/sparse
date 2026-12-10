union U;
extern int take_u(union U x);
int (*pre_get_take(void))(union U) { return take_u; }

extern union U ret_u(void);
static union U (*pre_get_ret(void))(void) { return ret_u; }

union NeverU;
extern int take_never_u(union NeverU x);
int (*pre_get_never(void))(union NeverU) { return take_never_u; }
