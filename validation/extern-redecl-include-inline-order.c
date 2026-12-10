/*
 * When a -include preamble declares an inline (or gnu_inline) function and a
 * static inline helper calling it, an earlier TU's non-inline definition must
 * not prevent a later TU from inlining its own inline definition (nor lose
 * cross-TU duplicate non-inline detection in a subsequent TU).
 */
int foo(void)
{
	return 3;
}

inline int bar(void)
{
	return 30;
}

int use_bar(void)
{
	return call_bar();
}

extern inline __attribute__((gnu_inline)) int baz(void)
{
	return 300;
}

int use_baz(void)
{
	return call_baz();
}

/*
 * check-name: extern-redecl-include-inline-order
 * check-command: test-linearize -std=gnu99 -Wno-decl -include ./extern-redecl-include-inline-order.inc ./extern-redecl-include-inline-order-tu1.inc ./extern-redecl-include-inline-order-tu2.inc $file
 *
 * check-output-start
foo:
.L0:
	<entry-point>
	ret.32      $1


use_foo:
.L2:
	<entry-point>
	# call      %r2 <- foo
	# call      %r3 <- call_foo
	ret.32      $2


bar:
.L6:
	<entry-point>
	ret.32      $20


baz:
.L8:
	<entry-point>
	ret.32      $200


foo:
.L10:
	<entry-point>
	ret.32      $3


use_bar:
.L12:
	<entry-point>
	# call      %r8 <- bar
	# call      %r9 <- call_bar
	ret.32      $30


use_baz:
.L16:
	<entry-point>
	# call      %r11 <- baz
	# call      %r12 <- call_baz
	ret.32      $300


 * check-output-end
 *
 * check-error-start
extern-redecl-include-inline-order.c:7:5: warning: multiple definitions for function 'foo'
extern-redecl-include-inline-order.c: note: in included file:
./extern-redecl-include-inline-order-tu1.inc:1:5:  the previous one is here
 * check-error-end
 */
