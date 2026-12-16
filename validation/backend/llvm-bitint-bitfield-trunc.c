/*
 * simplify_cast() must not drop OP_TRUNC from a sub-container _BitInt(N)
 * (container bit_size > N) to an N-bit bitfield of opposite signedness.
 */
struct S7u {
	unsigned int a : 7;
	unsigned int b : 25;
};

struct S7s {
	signed int a : 7;
	unsigned int b : 25;
};

int bug_eq(struct S7u *p, signed _BitInt(7) x)
{
	return (p->a = (int)x) == 0x7fU;
}

int bug_lt(struct S7s *p, unsigned _BitInt(7) x)
{
	return (p->a = (unsigned int)x) < 0;
}

/*
 * check-name: llvm-bitint-bitfield-trunc
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: icmp eq i7 .*, -1
 * check-output-contains: icmp slt i7 .*, 0
 * check-output-excludes: icmp eq i8 .*, 127
 * check-output-excludes: icmp slt i8 .*, 0
 */
