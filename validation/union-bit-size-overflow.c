struct big_s {
	char a[0x0fffffff];
	char b[0x0fffffff];
};

union big_u {
	char small;
	char a[0x0fffffff];
};

int f(void)
{
	_Static_assert(sizeof(union big_u) == 0x0fffffff, "union large unsigned size");
	return sizeof(struct big_s);
}

/*
 * check-name: union-bit-size-overflow
 * check-command: sparse -m64 -Wno-decl $file
 *
 * check-error-start
union-bit-size-overflow.c:1:8: error: struct is too large
 * check-error-end
 */
