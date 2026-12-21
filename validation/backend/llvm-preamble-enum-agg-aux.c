/*
 * Aggregates referencing an incomplete preamble enum must remain opaque in
 * sparse-llvm until the enum completes so post-completion globals and by-value
 * calls use the completed 64-bit enum layout.
 */
enum E {
	E_BIG = 1LL << 40,
};

struct S gs = { E_BIG, 7 };
union U gu = { 0 };
struct SA gsa = { { E_BIG, E_BIG } };

long long get_x(struct S *p)
{
	return p->x;
}

long long get_sa1(void)
{
	return gsa.a[1];
}

void call_s(fn_s_t f, struct S s)
{
	f(s);
	take_s(s);
}

/*
 * check-name: llvm-preamble-enum-agg-aux
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl -include backend/llvm-preamble-enum-agg-aux.inc $file
 *
 * check-output-ignore
 * check-output-contains: %struct.S = type { i64, i32 }
 * check-output-contains: %union.U = type { \\[8 x i8\\] }
 * check-output-contains: %struct.SA = type { \\[2 x i64\\] }
 * check-output-contains: @gs = global %struct.S { i64 1099511627776, i32 7 }
 * check-output-contains: @gsa = global %struct.SA { \\[2 x i64\\] \\[i64 1099511627776, i64 1099511627776\\] }
 * check-output-excludes: %struct.S = type { \\[4 x i8\\] }
 * check-output-excludes: %union.U = type { \\[4 x i8\\] }
 * check-output-excludes: %struct.SA = type { \\[0 x i8\\] }
 */
