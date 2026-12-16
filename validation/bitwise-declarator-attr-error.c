#define __bitwise __attribute__((bitwise))

typedef int *unused_ptr_bw __bitwise;
typedef int unused_arr_bw[2] __bitwise;
typedef int unused_fn_bw(void) __bitwise;
typedef typeof(1.0) unused_dbl_bw __bitwise;
typedef unsigned int __bitwise existing_bw_t;

static int * __bitwise p_gnu;
static int * [[gnu::bitwise]] p_c23;
static int * __bitwise *pp_gnu;
static int (__bitwise *p_paren);
static int (* __bitwise p_in_paren);
static int * (__bitwise p_post_paren);

static int arr_gnu[2] __bitwise;
static int arr_c23[2] [[gnu::bitwise]];
static int arr_before [[gnu::bitwise]] [2];
static int (__bitwise arr_paren)[2];

static int fn_gnu(void) __bitwise { return 1; }
static int fn_c23(void) [[gnu::bitwise]] { return 1; }
static int fn_before [[gnu::bitwise]] (void) { return 1; }
static int (*fp_gnu)(void) __bitwise;
static int (*fp_c23)(void) [[gnu::bitwise]];
static int (*fp_mid [[gnu::bitwise]])(void);
static int (*get_fp(void) [[gnu::bitwise]])(void);
static int (*get_fp2(void))(void) [[gnu::bitwise]];

static auto v_auto_gnu __bitwise = 0;
static auto v_auto_c23 [[gnu::bitwise]] = 0;
static __auto_type v_autotype_gnu __bitwise = 0;
static existing_bw_t v_double_bw __bitwise;

struct s_bad {
	int *p __bitwise;
	int a[2] [[gnu::bitwise]];
};

static void fn_bad_param(int *p __bitwise, int a[2] [[gnu::bitwise]])
{
	(void)p;
	(void)a;
}

static void test_cast(int *p)
{
	(void)(int * __bitwise)p;
	(void)(int * [[gnu::bitwise]])p;
	(void)(int (*)(void) __bitwise)0;
	(void)sizeof(int [2] __bitwise);
	(void)p_gnu;
	(void)p_c23;
	(void)pp_gnu;
	(void)p_paren;
	(void)p_in_paren;
	(void)p_post_paren;
	(void)arr_gnu;
	(void)arr_c23;
	(void)arr_before;
	(void)arr_paren;
	(void)fp_gnu;
	(void)fp_c23;
	(void)fp_mid;
	(void)v_auto_gnu;
	(void)v_auto_c23;
	(void)v_autotype_gnu;
	(void)v_double_bw;
}

/*
 * check-name: bitwise-declarator-attr-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-declarator-attr-error.c:3:37: error: invalid modifier
bitwise-declarator-attr-error.c:4:39: error: invalid modifier
bitwise-declarator-attr-error.c:5:41: error: invalid modifier
bitwise-declarator-attr-error.c:9:24: error: invalid modifier
bitwise-declarator-attr-error.c:10:31: error: invalid modifier
bitwise-declarator-attr-error.c:11:24: error: invalid modifier
bitwise-declarator-attr-error.c:12:23: error: invalid modifier
bitwise-declarator-attr-error.c:13:25: error: invalid modifier
bitwise-declarator-attr-error.c:14:38: error: invalid modifier
bitwise-declarator-attr-error.c:16:32: error: invalid modifier
bitwise-declarator-attr-error.c:17:39: error: invalid modifier
bitwise-declarator-attr-error.c:18:40: error: invalid modifier
bitwise-declarator-attr-error.c:19:33: error: invalid modifier
bitwise-declarator-attr-error.c:21:35: error: invalid modifier
bitwise-declarator-attr-error.c:22:42: error: invalid modifier
bitwise-declarator-attr-error.c:23:39: error: invalid modifier
bitwise-declarator-attr-error.c:24:37: error: invalid modifier
bitwise-declarator-attr-error.c:25:44: error: invalid modifier
bitwise-declarator-attr-error.c:26:44: error: invalid modifier
bitwise-declarator-attr-error.c:27:43: error: invalid modifier
bitwise-declarator-attr-error.c:28:51: error: invalid modifier
bitwise-declarator-attr-error.c:30:34: error: invalid modifier
bitwise-declarator-attr-error.c:31:41: error: invalid modifier
bitwise-declarator-attr-error.c:32:45: error: invalid modifier
bitwise-declarator-attr-error.c:33:43: error: invalid modifier
bitwise-declarator-attr-error.c:36:25: error: invalid modifier
bitwise-declarator-attr-error.c:37:34: error: invalid modifier
bitwise-declarator-attr-error.c:40:42: error: invalid modifier
bitwise-declarator-attr-error.c:40:69: error: invalid modifier
bitwise-declarator-attr-error.c:48:31: error: invalid modifier
bitwise-declarator-attr-error.c:49:38: error: invalid modifier
bitwise-declarator-attr-error.c:50:39: error: invalid modifier
bitwise-declarator-attr-error.c:51:39: error: invalid modifier
bitwise-declarator-attr-error.c:6:44: error: invalid modifier
 * check-error-end
 */
