/*
 * Runtime member dereference, pointer arithmetic, pointer subtraction,
 * pointer increment/decrement, and VLA sizeof lower aggregate member offsets
 * and element strides during evaluation. Once lowered, completing a referenced
 * C23 fixed-type enum with aligned(N) must not re-lay out the aggregate and
 * split offsets or strides within the same function.
 */
int test_member_deref_freeze(void)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	struct box1 v = {};
	auto p = &v.e;
	_Static_assert(sizeof(p) > 0, "p1");

	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box1) == 1 && sizeof(struct box1) == 2,
		       "box1 frozen");
	*p = (enum e1)7;
	return v.e;
}

int test_ptr_add_and_subscript_freeze(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	struct box2 buf[4] = {};
	auto q = buf + 1;
	_Static_assert(sizeof(q) > 0, "q2");

	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box2) == 1 && sizeof(struct box2) == 2,
		       "box2 frozen");
	q->pad = 9;
	return buf[1].pad;
}

long test_ptr_sub_freeze(void)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	struct box3 buf[4] = {};
	struct box3 *p1 = &buf[0];
	struct box3 *p2 = &buf[1];
	auto d1 = p2 - p1;
	_Static_assert(sizeof(d1) > 0, "d3");

	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box3) == 1 && sizeof(struct box3) == 2,
		       "box3 frozen");
	long d2 = &buf[1] - &buf[0];
	return d1 - d2;
}

int test_postop_freeze(void)
{
	enum e4 : unsigned char;
	struct box4 { char pad; enum e4 e; };
	struct box4 buf[4] = {};
	struct box4 *p = buf;
	auto q = p++;
	_Static_assert(sizeof(q) > 0, "q4");

	enum e4 : unsigned char { E4 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box4) == 1 && sizeof(struct box4) == 2,
		       "box4 frozen");
	p->pad = 11;
	return buf[1].pad;
}

unsigned long test_vla_sizeof_freeze(int n)
{
	enum e5 : unsigned char;
	struct box5 { char pad; enum e5 e; };
	struct box5 a[n];
	auto s1 = sizeof(a);
	_Static_assert(sizeof(s1) > 0, "s5");

	enum e5 : unsigned char { E5 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box5) == 1 && sizeof(struct box5) == 2,
		       "box5 frozen");
	return s1 - sizeof(a);
}

int test_deref_copy_freeze(void *vp)
{
	enum e6 : unsigned char;
	struct box6 { char pad; enum e6 e; };
	struct box6 *pb = vp;
	auto r = *pb;
	_Static_assert(sizeof(r) > 0, "r6");

	enum e6 : unsigned char { E6 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box6) == 1 && sizeof(struct box6) == 2,
		       "box6 frozen");
	return r.e;
}

int test_deref_cond_freeze(int c, void *va, void *vb)
{
	enum e7 : unsigned char;
	struct box7 { char pad; enum e7 e; };
	struct box7 *pa = va;
	struct box7 *pb = vb;
	auto r = c ? *pa : *pb;
	_Static_assert(sizeof(r) > 0, "r7");

	enum e7 : unsigned char { E7 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box7) == 1 && sizeof(struct box7) == 2,
		       "box7 frozen");
	return r.e;
}

int test_copy_gv_freeze(void)
{
	enum e8 : unsigned char;
	struct box8 { char pad; enum e8 e; };
	extern struct box8 gv8;
	auto r = gv8;
	_Static_assert(sizeof(r) > 0, "r8");

	enum e8 : unsigned char { E8 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box8) == 1 && sizeof(struct box8) == 2,
		       "box8 frozen");
	return r.e;
}

int test_cond_gv_freeze(int c)
{
	enum e9 : unsigned char;
	struct box9 { char pad; enum e9 e; };
	extern struct box9 gv9a, gv9b;
	auto r = c ? gv9a : gv9b;
	_Static_assert(sizeof(r) > 0, "r9");

	enum e9 : unsigned char { E9 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box9) == 1 && sizeof(struct box9) == 2,
		       "box9 frozen");
	return r.e;
}

/*
 * check-name: reexam-layout-freeze-ops
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$7$
 * check-output-contains: ret\\.32 *\\$9$
 * check-output-contains: ret\\.32 *\\$11$
 * check-output-pattern(2): ret\\.[0-9]* *\\$0$
 * check-output-contains: store\\.16
 * check-output-contains: phisrc\\.16
 * check-output-excludes: store\\.256
 * check-output-excludes: phisrc\\.256
 * check-output-excludes: load\\.8.*16\\[r\\]
 */
