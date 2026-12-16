/*
 * Applying designated_init or transparent_union to a preamble struct/union
 * after sizeof() has already examined its TU tag clone must propagate the
 * attribute onto the cached clone instead of evicting it and splitting
 * intra-TU tag identity.
 */
struct S a1;
enum { SZ_S = sizeof(struct S) };
struct Unrelated {
	int z;
};
struct __attribute__((designated_init)) S;
struct S a2;

union U u1;
enum { SZ_U = sizeof(union U) };
union __attribute__((transparent_union)) U;
union U u2;

void f(void)
{
	a2 = a1;
	u2 = u1;
}

/*
 * check-name: preamble-tag-attr-post-sizeof
 * check-command: sparse -Wno-decl -include preamble-tag-attr-post-sizeof.inc $file
 */
