/*
 * Inline helpers accessed while examining types or earlier declarations during
 * deferred duplicate checks must still be evaluated and linearized when the
 * symbol, earlier declaration, or shared struct/typedef is used in a later TU,
 * while inspecting typeof() of an unused redeclared inline function must not
 * trigger its body's accessed helpers.
 */
int u1(void)
{
	return fp1();
}

int u2(void)
{
	return arr2[0];
}

int u3(void)
{
	struct s3 local;
	return local.a[0];
}

int u4(fp4_t p)
{
	return p();
}

int u5(void)
{
	return fp5();
}

int (*(*use_fa(void))(void))(int (*)[8])
{
	return get_fa;
}

void *(*use_fb(void))(void)
{
	return get_fb;
}

extern typeof(unused_redecl) *unused_ctrl;

/*
 * check-name: extern-redecl-include-type-access
 * check-command: test-linearize -m64 -Wno-decl -include ./extern-redecl-include-type-access.inc ./extern-redecl-include-type-access-tu1.inc $file
 *
 * check-output-start
u1:
.L0:
	<entry-point>
	load.64     %r1 <- 0[fp1]
	call.32     %r2 <- %r1
	ret.32      %r2


u2:
.L2:
	<entry-point>
	load.32     %r4 <- 0[arr2]
	ret.32      %r4


u3:
.L4:
	<entry-point>
	ret.32      $0


u4:
.L6:
	<entry-point>
	call.32     %r9 <- %arg1
	ret.32      %r9


u5:
.L8:
	<entry-point>
	load.64     %r11 <- 0[fp5]
	call.32     %r12 <- %r11
	ret.32      %r12


use_fa:
.L10:
	<entry-point>
	ret.64      get_fa


use_fb:
.L12:
	<entry-point>
	ret.64      get_fb


helper1:
.L14:
	<entry-point>
	ret.32      $1


helper2:
.L16:
	<entry-point>
	ret.32      $2


helper3:
.L18:
	<entry-point>
	ret.32      $3


helper4:
.L20:
	<entry-point>
	ret.32      $4


helper5:
.L22:
	<entry-point>
	ret.32      $5


get_fa:
.L24:
	<entry-point>
	ret.64      fa


get_fb:
.L26:
	<entry-point>
	ret.64      fb


helper_a:
.L28:
	<entry-point>
	ret.32      $6


helper_b:
.L30:
	<entry-point>
	ret.32      $7


 * check-output-end
 *
 * check-error-start
extern-redecl-include-type-access.c: note: in included file (through builtin):
./extern-redecl-include-type-access.inc:3:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-type-access.inc:3:18:    expected int *p
./extern-redecl-include-type-access.inc:3:18:    got int
./extern-redecl-include-type-access.inc:11:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-type-access.inc:11:18:    expected int *p
./extern-redecl-include-type-access.inc:11:18:    got int
./extern-redecl-include-type-access.inc:19:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-type-access.inc:19:18:    expected int *p
./extern-redecl-include-type-access.inc:19:18:    got int
./extern-redecl-include-type-access.inc:30:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-type-access.inc:30:18:    expected int *p
./extern-redecl-include-type-access.inc:30:18:    got int
./extern-redecl-include-type-access.inc:39:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-type-access.inc:39:18:    expected int *p
./extern-redecl-include-type-access.inc:39:18:    got int
./extern-redecl-include-type-access.inc:46:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-type-access.inc:46:18:    expected int *p
./extern-redecl-include-type-access.inc:46:18:    got int
./extern-redecl-include-type-access.inc:58:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-type-access.inc:58:18:    expected int *p
./extern-redecl-include-type-access.inc:58:18:    got int
 * check-error-end
 */
