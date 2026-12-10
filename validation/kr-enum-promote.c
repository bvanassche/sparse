/*
 * The default argument promotions apply to K&R parameters of an enumeration
 * type narrower than 'int' (packed, fixed underlying type including _Bool, or
 * mode attribute) for prototype compatibility while preserving the declared
 * enumeration type inside the function body (sizeof, _Generic, &, and
 * -Wenum-mismatch).
 */
enum __attribute__((packed)) pe { PE0 = 0, PE1 = 1 };
enum __attribute__((packed)) pe2 { PE2_0 = 0, PE2_1 = 1 };
enum fe : unsigned char { FE0 };
enum eb : _Bool { EB0, EB1 };
enum __attribute__((mode(HI))) me { ME0 };

void f_ok(int);
void f_ok(x)
	enum pe x;
{
	enum pe *p = &x;
	enum pe2 y = x;

	_Static_assert(sizeof(x) == 1, "K&R packed enum keeps size 1");
	_Static_assert(_Generic(x, enum pe: 1, int: 0) == 1,
		       "K&R packed enum keeps enum type");
	(void)p;
	(void)y;
}

void f_bad(enum pe);
void f_bad(x) enum pe x; { (void)x; }

void fx_ok(int);
void fx_ok(x)
	enum fe x;
{
	enum fe *p = &x;

	_Static_assert(sizeof(x) == 1, "K&R fixed-type enum keeps size 1");
	_Static_assert(_Generic(x, enum fe: 1, int: 0) == 1,
		       "K&R fixed-type enum keeps enum type");
	(void)p;
}

void fx_bad(enum fe);
void fx_bad(x) enum fe x; { (void)x; }

void feb_ok(int);
void feb_ok(x)
	enum eb x;
{
	enum eb *p = &x;

	_Static_assert(sizeof(x) == sizeof(_Bool), "K&R bool enum keeps size");
	_Static_assert(_Generic(x, enum eb: 1, int: 0) == 1,
		       "K&R bool enum keeps enum type");
	(void)p;
}

void feb_bad(enum eb);
void feb_bad(x) enum eb x; { (void)x; }

void fm_ok(int);
void fm_ok(x)
	enum me x;
{
	enum me *p = &x;

	_Static_assert(sizeof(x) == 2, "K&R mode(HI) enum keeps size 2");
	_Static_assert(_Generic(x, enum me: 1, int: 0) == 1,
		       "K&R mode(HI) enum keeps enum type");
	(void)p;
}

void fm_bad(enum me);
void fm_bad(x) enum me x; { (void)x; }

/*
 * check-name: kr-enum-promote
 * check-command: sparse -std=gnu17 -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
kr-enum-promote.c:19:22: warning: mixing different enum types:
kr-enum-promote.c:19:22:    unsigned char enum pe
kr-enum-promote.c:19:22:    unsigned char enum pe2
kr-enum-promote.c:29:6: error: symbol 'f_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-enum-promote.c:29:6:    void extern [addressable] [toplevel] f_bad( ... )
kr-enum-promote.c:28:6: note: previously declared as:
kr-enum-promote.c:28:6:    void extern [addressable] [toplevel] f_bad( ... )
kr-enum-promote.c:44:6: error: symbol 'fx_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-enum-promote.c:44:6:    void extern [addressable] [toplevel] fx_bad( ... )
kr-enum-promote.c:43:6: note: previously declared as:
kr-enum-promote.c:43:6:    void extern [addressable] [toplevel] fx_bad( ... )
kr-enum-promote.c:59:6: error: symbol 'feb_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-enum-promote.c:59:6:    void extern [addressable] [toplevel] feb_bad( ... )
kr-enum-promote.c:58:6: note: previously declared as:
kr-enum-promote.c:58:6:    void extern [addressable] [toplevel] feb_bad( ... )
kr-enum-promote.c:74:6: error: symbol 'fm_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-enum-promote.c:74:6:    void extern [addressable] [toplevel] fm_bad( ... )
kr-enum-promote.c:73:6: note: previously declared as:
kr-enum-promote.c:73:6:    void extern [addressable] [toplevel] fm_bad( ... )
 * check-error-end
 */
