#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef _Bool __bitwise bw_bool;
enum e_bool : _Bool { EB0 = 0, EB1 = 1 };
typedef enum e_bool __bitwise bw_eb;

_Static_assert(sizeof(bw_bool) == 1, "sizeof bw_bool");
_Static_assert(sizeof(*(bw_bool *)0) == 1, "sizeof deref bw_bool");
_Static_assert(sizeof(typeof(bw_bool)) == 1, "sizeof typeof bw_bool");
_Static_assert(sizeof(bw_eb) == 1, "sizeof bw_eb");

bw_bool null_to_bw_bool(void)
{
	return (bw_bool)nullptr;
}

bw_bool force_null_to_bw_bool(void)
{
	return (__force bw_bool)nullptr;
}

bw_eb null_to_bw_eb(void)
{
	return (bw_eb)nullptr;
}

bw_eb force_null_to_bw_eb(void)
{
	return (__force bw_eb)nullptr;
}

/*
 * check-name: bitwise-bool-sizeof-nullptr
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-bool-sizeof-nullptr.c:15:17: warning: cast to restricted bw_bool
bitwise-bool-sizeof-nullptr.c:25:17: warning: cast to restricted e_bool
 * check-error-end
 */
