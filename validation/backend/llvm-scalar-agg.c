/*
 * Scalarized single-member structs, bitfield structs, and _Bool[1]
 * aggregates must convert cleanly to and from LLVM aggregate values when
 * passed as arguments, returned, wrapped from constants, or extracted.
 */
struct bf {
	int x:5;
};

int take_bf(struct bf b)
{
	return b.x;
}

int pass_bf(void)
{
	struct bf b = { 3 };

	return take_bf(b);
}

struct bf ret_bf(void)
{
	struct bf b = { 5 };

	return b;
}

struct S {
	int x;
};

struct S ret_s(int x)
{
	struct S s = { x };

	return s;
}

struct S ret_s_const(void)
{
	struct S s = { 7 };

	return s;
}

struct Sf {
	float f;
};

struct Sf ret_sf(float f)
{
	struct Sf s = { f };

	return s;
}

struct S_bool1 {
	_Bool a[1];
};

struct S_bool1 id_b1(struct S_bool1 s)
{
	return s;
}

struct S_bool1 make_b1(_Bool b)
{
	struct S_bool1 s = { { b } };

	return s;
}

_Bool get_b1(struct S_bool1 s)
{
	return s.a[0];
}

/*
 * check-name: llvm-scalar-agg
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.bf = type { \\[4 x i8\\] }
 * check-output-contains: %struct\\.S_bool1 = type { \\[1 x i1\\] }
 * check-output-contains: define i32 @take_bf(%struct\\.bf
 * check-output-contains: define i32 @pass_bf()
 * check-output-contains: call i32 @take_bf(%struct\\.bf
 * check-output-contains: define %struct\\.bf @ret_bf()
 * check-output-contains: define %struct\\.S @ret_s(i32
 * check-output-contains: insertvalue %struct\\.S undef, i32
 * check-output-contains: define %struct\\.S @ret_s_const()
 * check-output-contains: define %struct\\.Sf @ret_sf(float
 * check-output-contains: define %struct\\.S_bool1 @id_b1(%struct\\.S_bool1
 * check-output-contains: define %struct\\.S_bool1 @make_b1(i1
 * check-output-contains: define i1 @get_b1(%struct\\.S_bool1
 */
