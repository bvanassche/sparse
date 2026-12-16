#define __bitwise __attribute__((bitwise))
enum e_bool : bool { EB_0 = 0, EB_1 = 1 };
typedef enum e_bool __bitwise bw_ebool;
typedef unsigned short __bitwise be16;

constexpr bw_ebool ce_ok0 = (bw_ebool)0;
constexpr bw_ebool ce_ok1 = (bw_ebool)1;
_Static_assert((int)ce_ok0 == 0 && (int)ce_ok1 == 1, "constexpr bw_ebool");
constexpr bw_ebool ce_cast2 = (bw_ebool)2;
_Static_assert((int)ce_cast2 == 1, "cast to bw_ebool normalizes to 1");
constexpr bw_ebool ce_bad2 = 2;

static int test(bw_ebool v)
{
	bw_ebool a = 0xff;
	bw_ebool b = (bw_ebool)0xff;
	bw_ebool e = 1;
	bw_ebool ok0 = 0;
	bw_ebool ok1 = ~0;
	be16 bad = (be16)(enum e_bool)1;
	int ok_cmp = (v < 1) + (v == 1) + (e == ok0) + (e == ok1);

	(void)a;
	(void)b;
	(void)bad;
	return ok_cmp + (v < 0xff);
}

typedef bool __bitwise bw_bool;

static int test_cast_cmp(bw_bool b, bw_ebool v)
{
	int ok = (b < (bw_bool)0) + (b < (bw_bool)1) +
		 (v < (bw_ebool)0) + (v < (bw_ebool)1);

	switch (b) {
	case (bw_bool)0 ... (bw_bool)1:
		ok++;
		break;
	}
	ok += (b < (bool)0);
	(void)(be16)(bw_ebool)1;
	(void)(be16)(bool)0;
	return ok;
}

/*
 * check-name: bitwise-enum-bool
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-enum-bool.c:8:17: warning: cast from restricted e_bool
bitwise-enum-bool.c:8:37: warning: cast from restricted e_bool
bitwise-enum-bool.c:9:32: warning: cast to restricted e_bool
bitwise-enum-bool.c:10:17: warning: cast from restricted e_bool
bitwise-enum-bool.c:11:30: warning: incorrect type in initializer (different base types)
bitwise-enum-bool.c:11:30:    expected restricted e_bool static constexpr const [toplevel] [usertype] ce_bad2
bitwise-enum-bool.c:11:30:    got int
bitwise-enum-bool.c:11:30: error: constexpr initializer not representable in target type
bitwise-enum-bool.c:15:22: warning: incorrect type in initializer (different base types)
bitwise-enum-bool.c:15:22:    expected restricted e_bool [usertype] a
bitwise-enum-bool.c:15:22:    got int
bitwise-enum-bool.c:16:23: warning: cast to restricted e_bool
bitwise-enum-bool.c:20:21: warning: cast to restricted be16
bitwise-enum-bool.c:26:26: warning: restricted e_bool degrades to integer
bitwise-enum-bool.c:41:16: warning: restricted bw_bool degrades to integer
bitwise-enum-bool.c:42:16: warning: cast to restricted be16
bitwise-enum-bool.c:42:16: warning: cast from restricted e_bool
bitwise-enum-bool.c:43:16: warning: cast to restricted be16
 * check-error-end
 */
