/*
 * Verify compile-i386 evaluates call arguments before modifying %esp, adjusts
 * stack-relative argument/local offsets as words are pushed, pushes all words
 * of >4-byte arguments (long long, 64-bit immediates, structs), widens narrow
 * scalar arguments, and pushes 0 bytes for empty structs.
 */

struct empty {};
struct s5 {
	unsigned char b[5];
};

extern int sum4(int a, int b, int c, int d);
extern long long add_ll(long long a, long long b);
extern int after_empty(struct empty e, int x);
extern int take_s5(struct s5 v, int tag);
extern int take_narrow(signed char c, unsigned short u);
extern int take_s17(signed _BitInt(17) x);

int call_sum4(int a, int b, int c, int d)
{
	return sum4(a, b, c, d);
}

int call_sum4_indirect(int (*fp)(int, int, int, int), int a, int b, int c, int d)
{
	return fp(a, b, c, d);
}

long long call_ll(long long x)
{
	return add_ll(x, 0x1122334455667788LL);
}

int call_empty(struct empty e, int x)
{
	return after_empty(e, x);
}

int call_s5(struct s5 v, int tag)
{
	return take_s5(v, tag);
}

int call_narrow(signed char c, unsigned short u)
{
	return take_narrow(c, u);
}

int call_s17_neg(void)
{
	signed _BitInt(17) loc = -5;

	return take_s17(-65536) + take_s17(loc);
}

/*
 * check-name: compile-i386-call-args
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: addl[[:space:]]*\\$16, %esp
 * check-output-contains: pushl[[:space:]]*\\$287454020
 * check-output-contains: pushl[[:space:]]*\\$1432778632
 * check-output-contains: pushl[[:space:]]*\\$-5
 * check-output-contains: pushl[[:space:]]*\\$-65536
 * check-output-excludes: pushl[[:space:]]*\\$131067
 * check-output-contains: call[[:space:]]*after_empty
 * check-output-contains: call[[:space:]]*\\*%eax
 */
