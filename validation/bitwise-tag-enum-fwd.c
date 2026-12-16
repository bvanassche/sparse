#define __bitwise __attribute__((bitwise))

enum __bitwise e_fwd;
enum __bitwise e_fwd { EF_0 = 1 };

enum __bitwise e_fwd2;
enum e_fwd2 { EF2_0 = 1 };

enum e_fwd3;
typedef enum __bitwise e_fwd3 td_e3;
enum e_fwd3 { EF3_0 = 1 };

enum __bitwise e_fwd_only;
enum e_fwd_only *p_only;

void test_fwd(int plain)
{
	enum e_fwd a = EF_0;
	enum e_fwd2 b = EF2_0;
	td_e3 c = EF3_0;

	a = plain;
	b = plain;
	c = plain;
	(void)a;
	(void)b;
	(void)c;
}

/*
 * check-name: bitwise-tag-enum-fwd
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-tag-enum-fwd.c:22:11: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-fwd.c:22:11:    expected restricted e_fwd enum e_fwd a
bitwise-tag-enum-fwd.c:22:11:    got int plain
bitwise-tag-enum-fwd.c:23:11: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-fwd.c:23:11:    expected restricted e_fwd2 enum e_fwd2 b
bitwise-tag-enum-fwd.c:23:11:    got int plain
bitwise-tag-enum-fwd.c:24:11: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-fwd.c:24:11:    expected restricted e_fwd3 enum e_fwd3 [usertype] c
bitwise-tag-enum-fwd.c:24:11:    got int plain
 * check-error-end
 */
