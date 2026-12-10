/*
 * Indirect loads and stores of 3-byte aggregates must use chunked 2+1-byte
 * transfers instead of 4-byte movl, and returns of aggregates or >64-bit
 * scalars must use the i386 SysV hidden sret pointer (ret $4) rather than
 * truncating into %eax or allocating an undersized 4-byte stack slot.
 */
struct s3 {
	unsigned char a, b, c;
};

struct s5 {
	unsigned char b[5];
};

struct s12 {
	unsigned int w[3];
};

void copy_s3(struct s3 *d, struct s3 *s)
{
	*d = *s;
}

struct s5 ret_s5(unsigned char k)
{
	struct s5 s;
	int i;

	for (i = 0; i < 5; i++)
		s.b[i] = k + i;
	return s;
}

struct s12 ret_s12(unsigned int a, unsigned int b, unsigned int c)
{
	struct s12 s;

	s.w[0] = a;
	s.w[1] = b;
	s.w[2] = c;
	return s;
}

unsigned _BitInt(128) ret_u128(unsigned _BitInt(128) x)
{
	return x;
}

int call_s5_guard(unsigned char k)
{
	int guard = 0x12345678;
	struct s5 v = ret_s5(k);

	v.b[4] = 0x99;
	return guard + v.b[0];
}

unsigned _BitInt(128) call_u128(unsigned _BitInt(128) x)
{
	return ret_u128(x);
}

/*
 * check-name: compile-i386-sret-and-s3
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^copy_s3:
 * check-output-contains: movzwl[[:space:]]*(%eax), %ecx
 * check-output-contains: movzbl[[:space:]]*2(%eax), %ecx
 * check-output-contains: movw[[:space:]]*%cx, (%eax)
 * check-output-contains: movb[[:space:]]*%cl, 2(%eax)
 * check-output-contains: ^ret_s5:
 * check-output-contains: ^ret_s12:
 * check-output-contains: ^ret_u128:
 * check-output-pattern(4): ret[[:space:]]*\\$4
 * check-output-contains: leal[[:space:]].*, %eax
 * check-output-contains: # sret pointer
 */
