/*
 * A constant 0 or all-ones operand of a compound bitwise assignment to a
 * restricted type is not restricted and so was left with its own type
 * (int). The operation was then done in 32 bits, which lost the upper
 * half of a 64-bit target. The operation must be done in the type of the
 * target.
 */
typedef unsigned short __attribute__((bitwise)) be16;
typedef unsigned int __attribute__((bitwise)) be32;
typedef unsigned long long __attribute__((bitwise)) be64;
typedef unsigned _BitInt(40) __attribute__((bitwise)) be40;

be64 or0_64(be64 x)
{
	x |= 0;
	return x;
}

be64 xor0_64(be64 x)
{
	x ^= 0;
	return x;
}

be64 and1_64(be64 x)
{
	x &= ~0;
	return x;
}

void or0_64p(be64 *p)
{
	*p |= 0;
}

be32 or0_32(be32 x)
{
	x |= 0;
	return x;
}

be16 and1_16(be16 x)
{
	x &= ~0;
	return x;
}

be40 and1_40(be40 x)
{
	x &= ~0;
	return x;
}

/*
 * check-name: bitwise-compound-assign-width
 * check-command: test-linearize -m64 -Wno-decl $file
 *
 * check-output-start
or0_64:
.L0:
	<entry-point>
	ret.64      %arg1


xor0_64:
.L2:
	<entry-point>
	ret.64      %arg1


and1_64:
.L4:
	<entry-point>
	ret.64      %arg1


or0_64p:
.L6:
	<entry-point>
	ret


or0_32:
.L8:
	<entry-point>
	ret.32      %arg1


and1_16:
.L10:
	<entry-point>
	ret.16      %arg1


and1_40:
.L12:
	<entry-point>
	and.64      %r25 <- %arg1, $0xffffffffff
	ret.64      %r25


 * check-output-end
 */
