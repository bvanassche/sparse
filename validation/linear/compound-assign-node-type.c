/*
 * The usual conversions of a compound assignment must be done on the
 * unqualified types of the target and of the source. Otherwise the rank
 * of a SYM_NODE target is ignored and, e.g., "*p += r" with a long long
 * target and an int operand is done in 32 bits.
 */
long long add_deref(long long *p, int r)
{
	return *p += r;
}

long long add_index(long long *a)
{
	return a[0] += 1;
}

void div_deref(long long *p, int r)
{
	*p /= r;
}

void xor_deref(long long *p, int r)
{
	*p ^= r;
}

void add_deref128(__int128 *p, long long r)
{
	*p += r;
}

void shl_deref(long long *p, int r)
{
	*p <<= r;
}

/*
 * check-name: compound-assign-node-type
 * check-command: test-linearize -m64 -Wno-decl $file
 *
 * check-output-start
add_deref:
.L0:
	<entry-point>
	sext.64     %r2 <- (32) %arg2
	load.64     %r4 <- 0[%arg1]
	add.64      %r5 <- %r2, %r4
	store.64    %r5 -> 0[%arg1]
	ret.64      %r5


add_index:
.L2:
	<entry-point>
	load.64     %r8 <- 0[%arg1]
	add.64      %r9 <- %r8, $1
	store.64    %r9 -> 0[%arg1]
	ret.64      %r9


div_deref:
.L4:
	<entry-point>
	sext.64     %r12 <- (32) %arg2
	load.64     %r14 <- 0[%arg1]
	divs.64     %r15 <- %r14, %r12
	store.64    %r15 -> 0[%arg1]
	ret


xor_deref:
.L6:
	<entry-point>
	sext.64     %r17 <- (32) %arg2
	load.64     %r19 <- 0[%arg1]
	xor.64      %r20 <- %r17, %r19
	store.64    %r20 -> 0[%arg1]
	ret


add_deref128:
.L8:
	<entry-point>
	sext.128    %r22 <- (64) %arg2
	load.128    %r24 <- 0[%arg1]
	add.128     %r25 <- %r22, %r24
	store.128   %r25 -> 0[%arg1]
	ret


shl_deref:
.L10:
	<entry-point>
	zext.64     %r27 <- (32) %arg2
	load.64     %r29 <- 0[%arg1]
	shl.64      %r30 <- %r29, %r27
	store.64    %r30 -> 0[%arg1]
	ret


 * check-output-end
 */
