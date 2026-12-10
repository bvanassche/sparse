/*
 * Verify compile-i386 scales pointer ++/-- by sizeof(*p) and clamps _Bool ++
 * to 1 (and toggles _Bool -- via xorb $1).
 */

struct s12 {
	int a[3];
};

int *preinc_iptr(int *p) { return ++p; }
int *postdec_iptr(int *p) { int *old = p--; (void)old; return p; }
long long *preinc_llptr(long long *p) { return ++p; }
struct s12 *predec_s12ptr(struct s12 *p) { return --p; }
int *indir_inc_iptr(int **pp) { return (*pp)++; }

_Bool preinc_bool(_Bool b) { return ++b; }
_Bool postinc_bool(_Bool b) { return b++; }
_Bool predec_bool(_Bool b) { return --b; }
_Bool indir_inc_bool(_Bool *bp) { return ++(*bp); }

/*
 * check-name: compile-i386-ptr-bool-inc
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: addl[[:space:]]*\\$4,
 * check-output-contains: subl[[:space:]]*\\$4,
 * check-output-contains: addl[[:space:]]*\\$8,
 * check-output-contains: subl[[:space:]]*\\$12,
 * check-output-contains: movb[[:space:]]*\\$1,
 * check-output-contains: xorb[[:space:]]*\\$1,
 * check-output-excludes: incb
 */
