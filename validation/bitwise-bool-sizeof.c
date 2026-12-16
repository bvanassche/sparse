#define __bitwise __attribute__((bitwise))
typedef _Bool __bitwise bw_bool;
enum e_bool : _Bool { EB0, EB1 };
typedef enum e_bool __bitwise bw_eb;

void check(bw_bool x, bw_bool b, bw_eb ex, bw_eb eb)
{
	_Static_assert(sizeof(x & b) == sizeof(int), "x & b");
	_Static_assert(sizeof(x & ~b) == sizeof(int), "x & ~b");
	_Static_assert(sizeof(x & ~0) == sizeof(int), "x & ~0");
	_Static_assert(sizeof(x & 1) == sizeof(int), "x & 1");
	_Static_assert(sizeof(~b & 0) == sizeof(int), "~b & 0");
	_Static_assert(sizeof(ex & ~eb) == sizeof(int), "ex & ~eb");
	_Static_assert(__alignof__(x & ~b) == __alignof__(int), "alignof");
}

/*
 * check-name: bitwise-bool-sizeof
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
