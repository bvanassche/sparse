/*
 * Re-examining a symbol with conflicting address spaces whose type depends on
 * an incomplete tag must emit "multiple address spaces given" once without
 * suppressing warnings in functions that reference it, while still detecting
 * late address-space conflicts and updating layout once the tag is completed.
 */
struct sf;
struct s1 {
	struct sf e;
} __as1;
static struct s1 __as2 g1;

enum ef : unsigned char;
struct s2 {
	enum ef e;
} __as1;
static struct s2 __as2 g2;

struct s3 {
	enum ef b : 3;
} __as1;
static struct s3 __as2 g3;

static void f1(void)
{
	(void)&g1;
	(void)g2;
	(void)g3;
	int *p = 1;
	(void)p;
}

static void f2(void)
{
	(void)&g1;
	(void)g2;
	(void)g3;
	int *q = 2;
	(void)q;
}

struct sf_late_as {
	int x[10];
} __as1;

struct sf_late_size {
	int x[10];
};

_Static_assert(sizeof(g_late_size) == 10 * sizeof(int), "late size");

void use_late(void)
{
	(void)&g_late_as;
	(void)&g_late_size;
}

/*
 * check-name: reexam-address-space
 * check-command: sparse -std=gnu23 -Wno-decl -include ./reexam-address-space.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
./reexam-address-space.inc:13:33: error: multiple address spaces given
./reexam-address-space.inc:12:33: error: multiple address spaces given
reexam-address-space.c:11:24: error: multiple address spaces given
reexam-address-space.c:17:24: error: multiple address spaces given
reexam-address-space.c:22:24: error: multiple address spaces given
reexam-address-space.c:29:18: warning: incorrect type in initializer (different base types)
reexam-address-space.c:29:18:    expected int *p
reexam-address-space.c:29:18:    got int
reexam-address-space.c:38:18: warning: incorrect type in initializer (different base types)
reexam-address-space.c:38:18:    expected int *q
reexam-address-space.c:38:18:    got int
reexam-address-space.c: note: in included file (through builtin):
./reexam-address-space.inc:6:32: error: multiple address spaces given
 * check-error-end
 */
