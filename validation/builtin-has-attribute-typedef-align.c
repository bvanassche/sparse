typedef long long __attribute__((aligned(4))) a4;
typedef long long __attribute__((aligned(16))) a16;
typedef struct __attribute__((aligned(16))) { int v; } s16;

a4 x4;
a16 x16;
a4 arr4[2];
s16 arr16[2];
a4 *p4;
long long __attribute__((aligned(16))) dx16;

void test(void)
{
	auto ap4 = &x4;
	auto ap16 = &x16;
	auto da4 = arr4;
	auto dp16 = &dx16;

	static_assert(__builtin_has_attribute(arr4[0], aligned) == 1, "arr4[0]");
	static_assert(__builtin_has_attribute(arr16[0], aligned) == 1, "arr16[0]");
	static_assert(__builtin_has_attribute(typeof(arr4[0]), aligned) == 1, "typeof(arr4[0])");
	static_assert(__builtin_has_attribute(*p4, aligned) == 1, "*p4");
	static_assert(__builtin_has_attribute(*ap4, aligned) == 1, "*ap4");
	static_assert(__builtin_has_attribute(*ap16, aligned) == 1, "*ap16");
	static_assert(__builtin_has_attribute(*da4, aligned) == 1, "*da4");
	static_assert(__builtin_has_attribute(typeof(*ap4), aligned) == 1, "typeof(*ap4)");
	static_assert(__builtin_has_attribute(ap4, aligned) == 0, "ap4");
	static_assert(__builtin_has_attribute(p4, aligned) == 0, "p4");
	static_assert(__builtin_has_attribute(*dp16, aligned) == 0, "*dp16");
}

/*
 * check-name: builtin-has-attribute-typedef-align
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
