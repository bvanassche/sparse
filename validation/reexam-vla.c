/*
 * Valid VLAs whose element type references an undefined tag must propagate
 * needs_reexam so alignment, address space, and element-alignment checks
 * update after tag completion without repeating -Wvla diagnostics.
 */
#define __as1 __attribute__((address_space(1)))
#define __as2 __attribute__((address_space(2)))

enum late_e : unsigned char;
struct box {
	enum late_e e;
};

int check_vla_align(int n)
{
	struct box vla[n];
	struct box a[2][n];
	struct box b[n][2];
	typeof(a) c;
	enum {
		PRE_VLA = _Alignof(vla),
		PRE_A = _Alignof(a),
		PRE_B = _Alignof(b),
		PRE_C = _Alignof(c),
	};
	_Static_assert(PRE_VLA == 1 && PRE_A == 1 && PRE_B == 1 && PRE_C == 1,
		       "pre align");
	/* Each denominator is 16 - 1 = 15 (would divide by zero if stale 1). */
	return 100 / ((int)_Alignof(vla) - 1) +
	       100 / ((int)_Alignof(a) - 1) +
	       100 / ((int)_Alignof(b) - 1) +
	       100 / ((int)_Alignof(c) - 1);
}

enum late_as : unsigned char;

void *check_vla_as_ret(int n)
{
	enum late_as vla_as[n];
	enum { PRE = _Alignof(vla_as) };
	(void)PRE;
	return &vla_as;
}

void check_vla_elem_align(int n)
{
	enum late_e bad_vla[n];
	enum { PRE = _Alignof(bad_vla) };
	(void)PRE;
	(void)sizeof(bad_vla);
}

void check_vla_as_dup(int n)
{
	enum late_as __as2 vla_as2[n];
	enum { PRE = _Alignof(vla_as2) };
	(void)PRE;
	(void)vla_as2;
}

enum late_e : unsigned char {
	LATE_A = 1,
} __attribute__((aligned(16)));

enum late_as : unsigned char {
	AS_A = 1,
} __as1;

/*
 * check-name: reexam-vla
 * check-command: sparse -std=gnu23 -Wno-decl -Wvla $file
 *
 * check-error-start
reexam-vla.c:16:24: warning: Variable length array is used.
reexam-vla.c:17:25: warning: Variable length array is used.
reexam-vla.c:18:22: warning: Variable length array is used.
reexam-vla.c:39:29: warning: Variable length array is used.
reexam-vla.c:47:29: warning: Variable length array is used.
reexam-vla.c:55:36: warning: Variable length array is used.
reexam-vla.c:42:17: warning: incorrect type in return expression (different address spaces)
reexam-vla.c:42:17:    expected void *
reexam-vla.c:42:17:    got unsigned char enum late_as <asn:1> ( * )[0]
reexam-vla.c:47:28: error: size of array element is not a multiple of its alignment
reexam-vla.c:55:28: error: multiple address spaces given
 * check-error-end
 */
