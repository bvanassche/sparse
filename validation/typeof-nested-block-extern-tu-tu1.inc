void cb_pre_ok(void);
void (*p_ok_1)(void) = &pre_blk_fn_ok;

int cb_pre_leak(int);
void (*p_leak_1)(void) = &pre_blk_fn_leak;
