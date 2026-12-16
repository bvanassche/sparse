void * __attribute__((noreturn)) (*fp)(void);
void * __attribute__((noreturn)) (*arr[2])(void);
void (* __attribute__((noreturn)) (*fp_nested))(void);
void * __attribute__((noreturn)) (*f_ret_fn(void))(void);
void * __attribute__((noreturn)) (*f_ret_arr(void))[2];
void * __attribute__((noreturn)) *f_pp(void);
void * __attribute__((noreturn)) (f_paren_fn(void));
void * __attribute__((noreturn)) (*(*g_nested3(void))(void))(void);

int non_fn_obj;
typedef void fn_ty(void);
extern typeof(non_fn_obj) * __attribute__((noreturn)) (*t_ret_fn(void))(void);
extern typeof(non_fn_obj) * __attribute__((noreturn)) (*t_ret_arr(void))[2];
extern typeof(non_fn_obj) * __attribute__((noreturn)) *t_pp(void);
extern typeof(non_fn_obj) * __attribute__((noreturn)) (*t_fp)(void);
extern typeof(fn_ty) * __attribute__((noreturn)) (*t_fn_ret_fn(void))(void);
extern typeof(fn_ty) * __attribute__((noreturn)) *t_fn_pp(void);

static_assert(__builtin_has_attribute(fp, noreturn), "fp noreturn");
static_assert([typeof(fp())] == [void *], "fp() is void *");
static_assert(__builtin_has_attribute(arr[0], noreturn), "arr[0] noreturn");
static_assert([typeof(arr[0]())] == [void *], "arr[0]() is void *");
static_assert(!__builtin_has_attribute(fp_nested, noreturn), "fp_nested not noreturn");
static_assert(__builtin_has_attribute(*fp_nested, noreturn), "*fp_nested noreturn");
static_assert(__builtin_has_attribute(f_ret_fn, noreturn), "f_ret_fn noreturn");
static_assert([typeof(f_ret_fn()())] == [void *], "f_ret_fn()() is void *");
static_assert(__builtin_has_attribute(f_ret_arr, noreturn), "f_ret_arr noreturn");
static_assert([typeof((*f_ret_arr())[0])] == [void *], "(*f_ret_arr())[0] is void *");
static_assert(__builtin_has_attribute(f_pp, noreturn), "f_pp noreturn");
static_assert([typeof(*f_pp())] == [void *], "*f_pp() is void *");
static_assert(__builtin_has_attribute(f_paren_fn, noreturn), "f_paren_fn noreturn");
static_assert([typeof(f_paren_fn())] == [void *], "f_paren_fn() is void *");
static_assert(__builtin_has_attribute(g_nested3, noreturn), "g_nested3 noreturn");
static_assert(!__builtin_has_attribute(g_nested3(), noreturn), "g_nested3() not noreturn");
static_assert(!__builtin_has_attribute(g_nested3()(), noreturn), "g_nested3()() not noreturn");
static_assert(__builtin_has_attribute(t_ret_fn, noreturn), "t_ret_fn noreturn");
static_assert(!__builtin_has_attribute(t_ret_fn(), noreturn), "t_ret_fn() not noreturn");
static_assert(__builtin_has_attribute(t_ret_arr, noreturn), "t_ret_arr noreturn");
static_assert(__builtin_has_attribute(t_pp, noreturn), "t_pp noreturn");
static_assert(__builtin_has_attribute(t_fp, noreturn), "t_fp noreturn");
static_assert(!__builtin_has_attribute(t_fn_ret_fn, noreturn), "t_fn_ret_fn not noreturn");
static_assert(__builtin_has_attribute(t_fn_ret_fn()(), noreturn), "t_fn_ret_fn()() noreturn");
static_assert(!__builtin_has_attribute(t_fn_pp, noreturn), "t_fn_pp not noreturn");
static_assert(__builtin_has_attribute(*t_fn_pp(), noreturn), "*t_fn_pp() noreturn");

void test_compat(void)
{
	void *(*q)(void) = fp;
	void *(*r)(void) = f_ret_fn();
	void *(*a)[2] = f_ret_arr();
	void **pp = f_pp();
	(void)q;
	(void)r;
	(void)a;
	(void)pp;
}

/*
 * check-name: function-attribute-ret-ptr-fnptr
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
