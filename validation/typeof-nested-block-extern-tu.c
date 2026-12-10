/*
 * Block-scope deferred typeof function declarations inside -include preamble
 * static inline functions must remain visible in global NS_BLOCK_EXTERN across
 * translation units (catching TU2 conflicts) without leaking TU1 conflicts
 * into TU2.
 */
int cb_pre_ok(int);
void (*p_ok_2)(void) = &pre_blk_fn_ok;

void cb_pre_leak(void);
void tu2_call_leak(void)
{
	pre_blk_fn_leak();
}

/*
 * check-name: typeof-nested-block-extern-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include ./typeof-nested-block-extern-tu.inc ./typeof-nested-block-extern-tu-tu1.inc $file
 *
 * check-error-start
./typeof-nested-block-extern-tu-tu1.inc:4:5: error: symbol 'cb_pre_leak' redeclared with different type (different argument counts):
./typeof-nested-block-extern-tu-tu1.inc:4:5:    int extern [addressable] [signed] [toplevel] cb_pre_leak( ... )
./typeof-nested-block-extern-tu-tu1.inc: note: in included file (through builtin):
./typeof-nested-block-extern-tu.inc:13:32: note: previously declared as:
./typeof-nested-block-extern-tu.inc:13:32:    void extern cb_pre_leak( ... )
typeof-nested-block-extern-tu.c:7:5: error: symbol 'cb_pre_ok' redeclared with different type (different argument counts):
typeof-nested-block-extern-tu.c:7:5:    int extern [addressable] [signed] [toplevel] cb_pre_ok( ... )
typeof-nested-block-extern-tu.c: note: in included file (through builtin):
./typeof-nested-block-extern-tu.inc:7:32: note: previously declared as:
./typeof-nested-block-extern-tu.inc:7:32:    void extern cb_pre_ok( ... )
 * check-error-end
 */
