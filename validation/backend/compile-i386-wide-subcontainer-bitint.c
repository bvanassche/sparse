/*
 * >32-bit sub-container _BitInt(N) values must normalize upper padding bits
 * across indirect loads, rvalue struct/union slices, ternary/loop/!
 * conditions, switch expressions, wide divisions/modulos, and right shifts.
 */
struct S48 {
	unsigned _BitInt(48) x;
};

union U70 {
	unsigned _BitInt(128) raw;
	signed _BitInt(70) sub;
};

extern struct S48 mk_s48(void);
extern union U70 mk_u70(void);

unsigned long long deref_u48(unsigned _BitInt(48) *p)
{
	return *p;
}

unsigned long long slice_u48(void)
{
	return mk_s48().x;
}

signed _BitInt(70) slice_s70(void)
{
	return mk_u70().sub;
}

int sel_u48(unsigned _BitInt(48) a, int x, int y)
{
	return a ? x : y;
}

int while_u48(unsigned _BitInt(48) a)
{
	while (a)
		return 1;
	return 0;
}

int dowhile_s70(signed _BitInt(70) a)
{
	do {
		return 1;
	} while (a);
}

int not_s70(signed _BitInt(70) a)
{
	return !a;
}

int not_val_u70(void)
{
	return !((unsigned _BitInt(70))0);
}

int sw_s48(signed _BitInt(48) a)
{
	switch (a) {
	case -1wb:
		return 1;
	default:
		return 0;
	}
}

int sw_s70(signed _BitInt(70) a)
{
	switch (a) {
	case -1wb:
		return 2;
	default:
		return 0;
	}
}

int sw_u100(unsigned _BitInt(100) a)
{
	switch (a) {
	case 5uwb:
		return 3;
	default:
		return 0;
	}
}

unsigned _BitInt(48) div_u48(unsigned _BitInt(48) a, unsigned _BitInt(48) b)
{
	return a / b;
}

signed _BitInt(70) mod_s70(signed _BitInt(70) a, signed _BitInt(70) b)
{
	return a % b;
}

signed _BitInt(48) shr_s48(signed _BitInt(48) a, int n)
{
	return a >> n;
}

signed _BitInt(70) shr_s70(signed _BitInt(70) a, int n)
{
	return a >> n;
}

unsigned _BitInt(70) shr_u70(unsigned _BitInt(70) a, int n)
{
	return a >> n;
}

/*
 * check-name: compile-i386-wide-subcontainer-bitint
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^deref_u48:
 * check-output-contains: ^slice_u48:
 * check-output-contains: ^slice_s70:
 * check-output-contains: ^sel_u48:
 * check-output-contains: ^while_u48:
 * check-output-contains: ^dowhile_s70:
 * check-output-contains: ^not_s70:
 * check-output-contains: ^not_val_u70:
 * check-output-contains: ^sw_s48:
 * check-output-contains: ^sw_s70:
 * check-output-contains: ^sw_u100:
 * check-output-contains: ^div_u48:
 * check-output-contains: ^mod_s70:
 * check-output-contains: ^shr_s48:
 * check-output-contains: ^shr_s70:
 * check-output-contains: ^shr_u70:
 * check-output-contains: andl[[:space:]]*\\$65535,
 * check-output-contains: shll[[:space:]]*\\$16,
 * check-output-contains: sarl[[:space:]]*\\$16,
 * check-output-contains: andl[[:space:]]*\\$63,
 * check-output-contains: shll[[:space:]]*\\$26,
 * check-output-contains: sarl[[:space:]]*\\$26,
 * check-output-contains: # begin DIVIDE64
 * check-output-contains: # begin DIVIDE128
 */
