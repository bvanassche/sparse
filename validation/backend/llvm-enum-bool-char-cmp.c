/*
 * Casting an 8-bit storage enum : bool (or enum __bitwise : bool) to an
 * 8-bit char type must zero-extend from 1-bit width rather than emitting
 * OP_NOP or comparing i1 operands with signed/truncated constants in LLVM.
 */
enum E : bool { E0 = 0, E1 = 1 };
enum __attribute__((bitwise)) EB : bool { EB0 = 0, EB1 = 1 };

int f_eq2(enum E e)
{
	return (unsigned char)e == 2;
}

int f_eb_eq2(enum EB e)
{
	return (__attribute__((force)) unsigned char)e == 2;
}

int f_schar_lt0(enum E e)
{
	return (signed char)e < 0;
}

int f_schar_cmp(enum E a, enum E b)
{
	return (signed char)a < (signed char)b;
}

int f_eb_schar_cmp(enum EB a, enum EB b)
{
	return (__attribute__((force)) signed char)a <
	       (__attribute__((force)) signed char)b;
}

int f_eq_u8(enum E a, unsigned char b)
{
	return a == b;
}

int f_cast_eq_u8(enum E a, unsigned char b)
{
	return (unsigned char)a == b;
}

int f_cast_lt_u8(enum E a, unsigned char b)
{
	return (unsigned char)a < b;
}

int f_eb_eq_u8(enum EB a, unsigned char b)
{
	return (__attribute__((force)) unsigned char)a == b;
}

/*
 * check-name: llvm-enum-bool-char-cmp
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): ret i32 0$
 * check-output-pattern(2): icmp ult i1
 * check-output-excludes: icmp eq i1 .*, false
 * check-output-excludes: icmp slt i1
 * check-output-excludes: trunc i8 .* to i1
 */
