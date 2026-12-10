/*
 * Preamble static inline block-scope deferred typeof function declarations
 * must diagnose conflicts both when directly called (inlined during expansion)
 * and in translation units that do not call the preamble inline, while
 * non-function local deferred typeof variables must not conflict with
 * file-scope extern declarations of the same name.
 */
extern int mix_unused(int);
extern double non_fn_sym;

void tu2_use(void)
{
	(void)mix_unused(1);
	(void)non_fn_sym;
}

/*
 * check-name: typeof-nested-block-extern-call
 * check-command: sparse -std=gnu23 -Wno-decl -include ./typeof-nested-block-extern-call.inc ./typeof-nested-block-extern-call-tu1.inc $file
 *
 * check-error-start
./typeof-nested-block-extern-call-tu1.inc:1:12: error: symbol 'mix_call' redeclared with different type (different argument counts):
./typeof-nested-block-extern-call-tu1.inc:1:12:    int extern [addressable] [signed] [toplevel] mix_call( ... )
./typeof-nested-block-extern-call-tu1.inc: note: in included file (through builtin):
./typeof-nested-block-extern-call.inc:11:32: note: previously declared as:
./typeof-nested-block-extern-call.inc:11:32:    void extern mix_call( ... )
typeof-nested-block-extern-call.c:8:12: error: symbol 'mix_unused' redeclared with different type (different argument counts):
typeof-nested-block-extern-call.c:8:12:    int extern [addressable] [signed] [toplevel] mix_unused( ... )
typeof-nested-block-extern-call.c: note: in included file (through builtin):
./typeof-nested-block-extern-call.inc:17:32: note: previously declared as:
./typeof-nested-block-extern-call.inc:17:32:    void extern mix_unused( ... )
 * check-error-end
 */
