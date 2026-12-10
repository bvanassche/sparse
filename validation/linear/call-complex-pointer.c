int foo(int p, int (*f0)(int), int (*f1)(int), int arg)
{
	return (p ? f0 : f1)(arg);
}

/*
 * check-name: linear-call-complex-pointer
 * check-command: test-linearize -m64 -Wno-decl $file
 * check-assert: sizeof(void *) == 8
 *
 * check-output-start
foo:
.L0:
	<entry-point>
	ptrcast.64  %r4 <- (64) %arg3
	select.64   %r6 <- %arg1, %arg2, %r4
	call.32     %r7 <- %r6, %arg4
	ret.32      %r7


 * check-output-end
 */
