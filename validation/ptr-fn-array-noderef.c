/*
 * Verify that MOD_NODEREF and MOD_SAFE placed before a pointer declarator
 * to a function or array (e.g. int __rcu (*help)(int) or int __rcu (*arr)[4])
 * stay on the SYM_PTR rather than being moved onto SYM_FN or SYM_ARRAY by
 * alloc_indirect_symbol(), while direct noderef arrays still retain MOD_NODEREF.
 */
#define __rcu __attribute__((noderef, address_space(__rcu)))
#define __noderef __attribute__((noderef))
#define __safe __attribute__((safe))
#define __force __attribute__((force))
#define __kernel __attribute__((address_space(0)))

int __rcu (*help)(int);
int __rcu (*arr)[4];
int __rcu (*ret_fn(int))(int);
int __rcu (*ret_arr(int))[4];
int __safe (*safe_fn)(int);
int __noderef direct_arr[4];

static_assert([typeof(*help)] == [int (int)], "*help loses noderef");
static_assert([typeof(*arr)] == [int [4]], "*arr loses noderef");
static_assert([typeof(*ret_fn(0))] == [int (int)], "*ret_fn() loses noderef");
static_assert([typeof(*ret_arr(0))] == [int [4]], "*ret_arr() loses noderef");
static_assert([typeof(direct_arr)] == [int __noderef [4]], "direct_arr keeps noderef");

void test(void)
{
	int (*h2)(int) = (__typeof_unqual__(*help) __force __kernel *)help;
	int (*a2)[4] = (__typeof_unqual__(*arr) __force __kernel *)arr;
	int (*rf)(int) = (__typeof_unqual__(*ret_fn(0)) __force __kernel *)ret_fn(0);
	int (*ra)[4] = (__typeof_unqual__(*ret_arr(0)) __force __kernel *)ret_arr(0);
	int x = safe_fn(1);
	int y = (*help)(1);
	int z = (*arr)[0];
	int w = direct_arr[0];

	(void)h2;
	(void)a2;
	(void)rf;
	(void)ra;
	(void)x;
	(void)y;
	(void)z;
	(void)w;
}

/*
 * check-name: ptr-fn-array-noderef
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
ptr-fn-array-noderef.c:33:19: warning: dereference of noderef expression
ptr-fn-array-noderef.c:34:23: warning: dereference of noderef expression
ptr-fn-array-noderef.c:35:27: warning: dereference of noderef expression
 * check-error-end
 */
