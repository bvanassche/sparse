/*
 * sparse-llvm must examine deferred SYM_TYPEOF/SYM_TYPEOF_UNQUAL types behind
 * pointers, inside pointed-to structs, or wrapped by mode/bitwise attributes
 * instead of hitting assert(0) in symbol_type().
 */
static inline int h(void)
{
	return 0;
}

void f1(typeof(typeof(&h)) *p)
{
	(void)p;
}

struct S {
	typeof(typeof(&h)) p;
};

void f2(struct S *s)
{
	(void)s;
}

typedef typeof(typeof(h())) __attribute__((mode(QI))) qi_t;
void f3(qi_t *p)
{
	(void)p;
}

typedef typeof(typeof(h())) __attribute__((bitwise)) bw_t;
void f4(bw_t *p)
{
	(void)p;
}

/*
 * check-name: llvm-typeof-nested
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define void @f1(
 * check-output-contains: define void @f2(
 * check-output-contains: define void @f3(
 * check-output-contains: define void @f4(
 */
