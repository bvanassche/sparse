/*
 * Re-examining __builtin_object_size() arguments via raw_args must decay array
 * lvalues (struct array member, multidimensional slice, compound-literal array)
 * via degenerate() and must not emit duplicate evaluation-time warnings.
 */
__SIZE_TYPE__ test_bos_member_array(void)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	struct wrap1 { int hdr; struct box1 a[2]; };
	struct wrap1 w;
	auto r = __builtin_object_size(w.a, 0);
	_Static_assert(sizeof(r) > 0, "r1");
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	return r;
}

__SIZE_TYPE__ test_bos_2d_slice(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	struct box2 m[3][2];
	auto r = __builtin_object_size(m[1], 0);
	_Static_assert(sizeof(r) > 0, "r2");
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	return r;
}

__SIZE_TYPE__ test_bos_compound_array(void)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	auto r = __builtin_object_size((struct box3[2]){}, 0);
	_Static_assert(sizeof(r) > 0, "r3");
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	return r;
}

__SIZE_TYPE__ test_bos_pure_c23_array(void)
{
	enum e4 : unsigned char;
	struct box4 { char pad; enum e4 e; };
	struct wrap4 { int hdr; struct box4 a[2]; };
	struct wrap4 w;
	auto r = __builtin_object_size(w.a, 0);
	_Static_assert(sizeof(r) > 0, "r4");
	enum e4 : unsigned char { E4 = 1 };
	return r;
}

__SIZE_TYPE__ test_bos_no_dup_warn(void)
{
	enum e5 : unsigned char;
	struct box5 { char pad; enum e5 e; };
	struct box5 buf[10];
	auto r = __builtin_object_size(buf + sizeof(_Bool), 0);
	_Static_assert(sizeof(r) > 0, "r5");
	enum e5 : unsigned char { E5 = 1 };
	return r;
}

/*
 * check-name: reexam-bos-array-reexam
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wsizeof-bool $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\\.[0-9]* *\\$64$
 * check-output-contains: ret\\.[0-9]* *\\$128$
 * check-output-contains: ret\\.[0-9]* *\\$4$
 * check-output-contains: ret\\.[0-9]* *\\$18$
 * check-output-excludes: \\$-1$
 * check-error-start
reexam-bos-array-reexam.c:56:46: warning: expression using sizeof _Bool
 * check-error-end
 */
