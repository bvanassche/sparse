/*
 * On i386, _BitInt(65..96) uses three 32-bit limbs (12 bytes, 4-byte aligned).
 * Verify compile-i386 emits 12-byte storage for globals and local statics and
 * normalizes 3-word increment/decrement results without touching offset +12.
 */
_Static_assert(sizeof(unsigned _BitInt(65)) == 12, "sizeof u65");
_Static_assert(sizeof(signed _BitInt(96)) == 12, "sizeof s96");

struct s96 {
	char a;
	unsigned _BitInt(70) x;
	signed _BitInt(96) y;
	int z;
};

_Static_assert(sizeof(struct s96) == 32, "sizeof s96");
_Static_assert(__builtin_offsetof(struct s96, x) == 4, "offset x");
_Static_assert(__builtin_offsetof(struct s96, y) == 16, "offset y");

unsigned _BitInt(70) g_u70 = (unsigned _BitInt(70))-1;
signed _BitInt(96) g_s96 = -1wb;

unsigned _BitInt(70) get_ls_u70(void)
{
	static unsigned _BitInt(70) ls = (unsigned _BitInt(70))-1;

	return ls;
}

unsigned _BitInt(65) inc_u65(unsigned _BitInt(65) x)
{
	++x;
	return x;
}

void add_u96_u128(unsigned _BitInt(96) *p, unsigned _BitInt(128) d)
{
	*p += d;
}

void div_s96_s128(signed _BitInt(96) *p, signed _BitInt(128) d)
{
	*p /= d;
}

void div_s70_u100(signed _BitInt(70) *p, unsigned _BitInt(100) d)
{
	*p /= d;
}

static int side_g;

int not_narrow_u96(void)
{
	return !((unsigned _BitInt(96))({ side_g++; ((unsigned _BitInt(128))1uwb << 100); }));
}

int if_narrow_u96(void)
{
	if ((unsigned _BitInt(96))({ side_g++; ((unsigned _BitInt(128))1uwb << 100); }))
		return 1;
	return 0;
}

signed _BitInt(128) widen_narrow_s96(void)
{
	return (signed _BitInt(128))(signed _BitInt(96))({
		side_g++;
		(((unsigned _BitInt(128))1uwb << 95) |
		 ((unsigned _BitInt(128))1uwb << 100));
	});
}

int not_narrow_u70(void)
{
	return !((unsigned _BitInt(70))({ side_g++; ((unsigned _BitInt(128))1uwb << 100); }));
}

/*
 * check-name: compile-i386-bitint96
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^g_u70:
 * check-output-contains: \\.size[[:space:]]*g_u70, 12$
 * check-output-contains: ^g_s96:
 * check-output-contains: \\.size[[:space:]]*g_s96, 12$
 * check-output-pattern(2): \\.long[[:space:]]*63$
 * check-output-contains: \\.long[[:space:]]*-1$
 * check-output-contains: ^get_ls_u70:
 * check-output-contains: ^inc_u65:
 * check-output-contains: ^add_u96_u128:
 * check-output-contains: ^div_s96_s128:
 * check-output-contains: ^div_s70_u100:
 * check-output-contains: ^not_narrow_u96:
 * check-output-contains: ^if_narrow_u96:
 * check-output-contains: ^widen_narrow_s96:
 * check-output-contains: ^not_narrow_u70:
 * check-output-contains: andl[[:space:]]*\\$1, %eax
 * check-output-contains: andl[[:space:]]*\\$15, %eax
 * check-output-pattern(3): movl[[:space:]]*8(%esp), %eax
 * check-output-contains: movl[[:space:]]*\\$-2147483648,
 * check-output-excludes: movl[[:space:]]*\\$0, 20(%esp)
 * check-output-excludes: movl[[:space:]]*\\$16, %eax
 * check-output-excludes: unsupported scalar bit size
 */
