/*
 * typeof_self_redecl_prev() must inherit qualifiers from the visible typeof()
 * target rather than an intervening out-of-scope conflicting block-scope
 * extern declaration.
 */
#define __percpu __attribute__((noderef, address_space(percpu_as)))

void use_plain(int *p);
void use_pcpu(int __percpu *p);

extern int x_plain;
void f1(void)
{
	extern int __percpu x_plain;
	(void)&x_plain;
}
extern typeof(x_plain) x_plain;
void g1(void)
{
	use_plain(&x_plain);
}

extern int __percpu x_pcpu;
void f2(void)
{
	extern int x_pcpu;
	(void)&x_pcpu;
}
extern typeof(x_pcpu) x_pcpu;
void g2(void)
{
	use_pcpu(&x_pcpu);
}

/*
 * check-name: extern-redecl-block-typeof-as
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-typeof-as.c:14:29: error: symbol 'x_plain' redeclared with different type (different address spaces):
extern-redecl-block-typeof-as.c:14:29:    int extern [addressable] [noderef] percpu_as x_plain
extern-redecl-block-typeof-as.c:11:12: note: previously declared as:
extern-redecl-block-typeof-as.c:11:12:    int extern [addressable] [toplevel] x_plain
extern-redecl-block-typeof-as.c:17:24: error: symbol 'x_plain' redeclared with different type (different address spaces):
extern-redecl-block-typeof-as.c:17:24:    int extern [addressable] [toplevel] x_plain
extern-redecl-block-typeof-as.c:14:29: note: previously declared as:
extern-redecl-block-typeof-as.c:14:29:    int extern [addressable] [noderef] percpu_as x_plain
extern-redecl-block-typeof-as.c:26:20: error: symbol 'x_pcpu' redeclared with different type (different address spaces):
extern-redecl-block-typeof-as.c:26:20:    int extern [addressable] x_pcpu
extern-redecl-block-typeof-as.c:23:21: note: previously declared as:
extern-redecl-block-typeof-as.c:23:21:    int extern [addressable] [noderef] [toplevel] percpu_as x_pcpu
extern-redecl-block-typeof-as.c:29:23: error: symbol 'x_pcpu' redeclared with different type (different address spaces):
extern-redecl-block-typeof-as.c:29:23:    int extern [addressable] [noderef] [toplevel] percpu_as x_pcpu
extern-redecl-block-typeof-as.c:26:20: note: previously declared as:
extern-redecl-block-typeof-as.c:26:20:    int extern [addressable] x_pcpu
 * check-error-end
 */
