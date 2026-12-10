/*
 * Verify promoted C99/C11 and gnu_inline external definitions are emitted as
 * LLVM definitions (define, not declare) both in single-TU and multi-TU
 * -include builds, without duplication when promoted twice.
 */

extern int pre_rec(int x);
extern int pre_rec(int x);
int call_pre_rec(int x)
{
	return pre_rec(x);
}

extern int pre_nocall(int x);
extern int pre_addr(int x);
extern int pre_late_addr(int x);

inline int tu_rec(int x)
{
	return x > 0 ? tu_rec(x - 1) + 1 : 0;
}
extern int tu_rec(int x);
int call_tu_rec(int x)
{
	return tu_rec(x);
}

inline int tu_nonrec(int x)
{
	return x + 20;
}
extern int tu_nonrec(int x);
int call_tu_nonrec(int x)
{
	return tu_nonrec(x);
}

extern int tu_decl_first(int x);
inline int tu_decl_first(int x)
{
	return x + 30;
}

inline __attribute__((gnu_inline)) int tu_gnu_inline(int x)
{
	return x + 40;
}

/*
 * check-name: llvm-inline-promoted-extern-def
 * check-command: sparse-llvm-dis -Wno-decl -include ./backend/llvm-inline-promoted-extern-def.inc ./backend/llvm-inline-promoted-extern-def-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ^define i32 @call_from_tu1(i32
 * check-output-pattern(1): ^define i32 @pre_rec(i32
 * check-output-pattern(1): ^define i32 @pre_nocall(i32
 * check-output-pattern(1): ^define i32 @pre_addr(i32
 * check-output-pattern(1): ^define i32 @pre_late_addr(i32
 * check-output-pattern(1): ^define i32 @pre_prom(i32
 * check-output-pattern(1): ^define i32 @pre_prom_after(i32
 * check-output-pattern(1): ^define i32 @pre_gnu(i32
 * check-output-pattern(1): ^define i32 @tu_rec(i32
 * check-output-pattern(1): ^define i32 @tu_nonrec(i32
 * check-output-pattern(1): ^define i32 @tu_decl_first(i32
 * check-output-pattern(1): ^define i32 @tu_gnu_inline(i32
 * check-output-excludes: ^declare
 */
