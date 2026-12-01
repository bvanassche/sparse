/* 1. Invalid targets & arguments */
int bad_var __attribute__((overloadable));
void bad_arg(int x) __attribute__((overloadable(1)));
int pos_var __attribute__((pass_object_size(0)));

/* 2. Duplicate definition of same overload still warns */
static inline int dup_fn(int x) __attribute__((overloadable)) { return x; }
static inline int dup_fn(int x) __attribute__((overloadable)) { return x; }

typedef int err_a10[10];
static inline int dup_arrq(const int (*p)[10]) __attribute__((overloadable)) { (void)p; return 1; }
static inline int dup_arrq(const err_a10 *p) __attribute__((overloadable)) { (void)p; return 2; }

/* 3. Missing prototype in pre-C23 */
int no_proto() __attribute__((overloadable));

/* 4. Redeclaration overloadable mismatch */
int f1(int) __attribute__((overloadable));
int f1(int);

int f2(int);
int f2(int) __attribute__((overloadable));

/* 5. Multiple unmarked overloads */
int f3(int);
int f3(double) __attribute__((overloadable));
int f3(char);

/* 6. Ambiguous & no-matching calls */
static inline float tgsin(float x) __attribute__((overloadable)) { return x; }
static inline double tgsin(double x) __attribute__((overloadable)) { return x; }

struct s { int a; };

static void test_calls(struct s v)
{
	tgsin(1);
	tgsin(v);
}

/* 7. Incomparable pass_object_size candidates must be ambiguous */
static inline int pos_ambig(const void * const __attribute__((pass_object_size(0))) p, long x)
	__attribute__((overloadable)) { (void)p; return (int)x; }
static inline double pos_ambig(const char *p, int x)
	__attribute__((overloadable)) { (void)p; return (double)x; }

static void test_pos_ambig(const char *s)
{
	pos_ambig(s, 1L);
}

/* 8. Address-space mismatch must be rejected as non-viable */
#define __user __attribute__((address_space(__user)))
static inline int as_only_user(int __user *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline int as_only_user(double x) __attribute__((overloadable)) { return (int)x; }

static void test_as_reject(int *p)
{
	as_only_user(p);
}

/* 9. Block-scope extern redeclaration missing overloadable */
extern int blk_err(int x) __attribute__((overloadable));
extern double blk_err(double x) __attribute__((overloadable));

static void test_blk_extern_err(void)
{
	extern int blk_err(int x);
}

/* 10. Incomparable qualifier subsets (single-level & multilevel) */
static inline int q_incomp(int * const *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double q_incomp(int * volatile restrict *p) __attribute__((overloadable)) { (void)p; return 0.0; }

static inline int ml_incomp(const int * const *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double ml_incomp(int * const volatile *p) __attribute__((overloadable)) { (void)p; return 0.0; }

static void test_qual_ambig(int **ipp)
{
	q_incomp(ipp);
	ml_incomp(ipp);
}

/* 11. Taking address of pass_object_size-only function */
static inline int pos_only_fn(const void * const __attribute__((pass_object_size(0))) p)
	__attribute__((overloadable)) { (void)p; return 0; }

static void test_pos_addr(void)
{
	int (*fp)(const void *) = pos_only_fn;
	(void)fp;
}

/* 12. Conflicting pass_object_size redeclarations */
int pos_conf(const void * __attribute__((pass_object_size(0))) p) __attribute__((overloadable));
int pos_conf(const void * __attribute__((pass_object_size(1))) p) __attribute__((overloadable));

/* 13. pass_object_size argument and parameter type validation */
void pos_ok(const void * const __attribute__((pass_dynamic_object_size(1))) p);
void pos_missing(const void * __attribute__((pass_object_size)) p);
void pos_empty(const void * __attribute__((pass_object_size())) p);
void pos_oob_hi(const void * __attribute__((pass_object_size(4))) p);
void pos_oob_lo(const void * __attribute__((pass_object_size(-1))) p);
void pos_non_ptr(int __attribute__((pass_object_size(1))) x);
void pos_dup(const void * __attribute__((pass_object_size(0), pass_object_size(1))) p);
static int pos_g_int;
void pos_typeof_bad(__typeof__(pos_g_int) x __attribute__((pass_object_size(0))));

/* 14. Differing pass_object_size patterns collide & cascade avoidance */
int pos_pat(const void * __attribute__((pass_object_size(0))) p, const void *q) __attribute__((overloadable));
int pos_pat(const void *p, const void * __attribute__((pass_object_size(0))) q) __attribute__((overloadable));
int f1c(int) __attribute__((overloadable));
int f1c(int);
int f1c(double);

/* 15. (void *)0 ambiguity, pass_object_size & unresolved overload address-taking */
static inline int null_amb(int *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double null_amb(const int *p) __attribute__((overloadable)) { (void)p; return 0.0; }

static int ov_err(int x) __attribute__((overloadable)) { return x; }
static double ov_err(double x) __attribute__((overloadable)) { return x; }
static inline int take2_err(int (*f)(int)) __attribute__((overloadable)) { return f(1); }
static inline double take2_err(double (*f)(double)) __attribute__((overloadable)) { return f(1.0); }

static void test_pass2_err(void)
{
	null_amb((void *)0);
	(void)pos_only_fn;
	(void)(void *)pos_only_fn;
	(void)(void *)&pos_only_fn;
	(void)(unsigned long)&pos_only_fn;
	(void)(pos_only_fn != (void *)0);
	{
		int (*fp_t)(const void *) = 1 ? pos_only_fn : pos_only_fn;
		(void)fp_t;
	}
	(void)(void *)ov_err;
	take2_err(ov_err);
}

/* 16. Comma LHS, __auto_type, sizeof/typeof/_Alignof, (&fn)(), (*fn)(), string literal, C11 no-proto */
extern int pos_plain_only(const void * __attribute__((pass_object_size(0))) p);
extern int pos_both_err(const void * __attribute__((pass_object_size(0))) p) __attribute__((overloadable));
extern double pos_both_err(const char * __attribute__((pass_object_size(0))) p) __attribute__((overloadable));
extern int str_ov_err(char *p) __attribute__((overloadable));
extern double str_ov_err(const char *p) __attribute__((overloadable));

extern int np_mix();
extern double np_mix(int) __attribute__((overloadable));
extern int np_mix2(int) __attribute__((overloadable));
extern double np_mix2();

static void test_pass3_err(void)
{
	(void)(ov_err, 0);
	(void)(&ov_err, 0);
	(void)(pos_plain_only, 0);
	(void)(&pos_plain_only, 0);
	{
		__auto_type at1 = ov_err;
		__auto_type at2 = &ov_err;
		__auto_type at3 = pos_plain_only;
		__auto_type at4 = &pos_plain_only;
		(void)at1; (void)at2; (void)at3; (void)at4;
	}
	(void)sizeof(ov_err);
	(void)sizeof(&ov_err);
	(void)sizeof(&pos_plain_only);
	(void)sizeof(pos_both_err);
	(void)sizeof(*pos_plain_only);
	(void)sizeof(*&pos_plain_only);
	(void)_Alignof(ov_err);
	(void)_Alignof(&pos_plain_only);
	{
		__typeof__(&ov_err) t1;
		__typeof__(&pos_plain_only) t2;
		(void)t1; (void)t2;
	}
	(void)sizeof(__typeof__(ov_err));
	(void)sizeof(__typeof__(pos_both_err));
	(&pos_plain_only)((void *)0);
	(&pos_both_err)((void *)0);
	(*ov_err)(1);
	(*&ov_err)(1);
	(*pos_plain_only)((void *)0);
	(*&pos_plain_only)((void *)0);
	(void)str_ov_err("abc");
}

/*
 * check-name: overloadable-err
 * check-command: sparse -std=c11 $file
 *
 * check-error-start
overloadable-err.c:2:5: warning: 'overloadable' attribute only applies to functions
overloadable-err.c:3:48: warning: 'overloadable' attribute takes no arguments
overloadable-err.c:4:5: warning: 'pass_object_size' attribute only applies to parameters
overloadable-err.c:8:19: warning: multiple definitions for function 'dup_fn'
overloadable-err.c:7:19:  the previous one is here
overloadable-err.c:12:19: warning: multiple definitions for function 'dup_arrq'
overloadable-err.c:11:19:  the previous one is here
overloadable-err.c:15:14: warning: non-ANSI function declaration of function 'no_proto'
overloadable-err.c:15:5: error: 'overloadable' function 'no_proto' must have a prototype
overloadable-err.c:19:5: error: redeclaration of 'f1' must have the 'overloadable' attribute
overloadable-err.c:22:5: error: redeclaration of 'f2' must not have the 'overloadable' attribute
overloadable-err.c:27:5: error: at most one overload for a given name may lack the 'overloadable' attribute
overloadable-err.c:25:5: previous unmarked overload is here
overloadable-err.c:68:20: error: redeclaration of 'blk_err' must have the 'overloadable' attribute
overloadable-err.c:96:5: error: conflicting 'pass_object_size' attribute on redeclaration of 'pos_conf'
overloadable-err.c:95:5: previous declaration is here
overloadable-err.c:100:62: error: 'pass_object_size' attribute takes one argument
overloadable-err.c:101:60: error: 'pass_object_size' attribute takes one argument
overloadable-err.c:102:62: error: 'pass_object_size' attribute requires an integer constant between 0 and 3 inclusive
overloadable-err.c:103:62: error: 'pass_object_size' attribute requires an integer constant between 0 and 3 inclusive
overloadable-err.c:104:18: error: 'pass_object_size' attribute only applies to pointer parameters
overloadable-err.c:105:79: error: 'pass_object_size' attribute can only be applied once per parameter
overloadable-err.c:107:21: error: 'pass_object_size' attribute only applies to pointer parameters
overloadable-err.c:111:5: error: conflicting 'pass_object_size' attribute on redeclaration of 'pos_pat'
overloadable-err.c:110:5: previous declaration is here
overloadable-err.c:113:5: error: redeclaration of 'f1c' must have the 'overloadable' attribute
overloadable-err.c:149:15: error: redeclaration of 'np_mix' must not have the 'overloadable' attribute
overloadable-err.c:151:15: error: redeclaration of 'np_mix2' must have the 'overloadable' attribute
overloadable-err.c:37:14: error: call to 'tgsin' is ambiguous
overloadable-err.c:31:22: candidate function
overloadable-err.c:30:21: candidate function
overloadable-err.c:38:14: error: no matching function for call to 'tgsin'
overloadable-err.c:31:22: candidate function
overloadable-err.c:30:21: candidate function
overloadable-err.c:49:18: error: call to 'pos_ambig' is ambiguous
overloadable-err.c:44:22: candidate function
overloadable-err.c:42:19: candidate function
overloadable-err.c:59:21: error: no matching function for call to 'as_only_user'
overloadable-err.c:55:19: candidate function
overloadable-err.c:54:19: candidate function
overloadable-err.c:80:17: error: call to 'q_incomp' is ambiguous
overloadable-err.c:73:22: candidate function
overloadable-err.c:72:19: candidate function
overloadable-err.c:81:18: error: call to 'ml_incomp' is ambiguous
overloadable-err.c:76:22: candidate function
overloadable-err.c:75:19: candidate function
overloadable-err.c:90:35: error: cannot take address of function 'pos_only_fn' with pass_object_size attribute
overloadable-err.c:127:17: error: call to 'null_amb' is ambiguous
overloadable-err.c:118:22: candidate function
overloadable-err.c:117:19: candidate function
overloadable-err.c:128:15: error: cannot take address of function 'pos_only_fn' with pass_object_size attribute
overloadable-err.c:129:23: error: cannot take address of function 'pos_only_fn' with pass_object_size attribute
overloadable-err.c:130:24: error: cannot take address of function 'pos_only_fn' with pass_object_size attribute
overloadable-err.c:131:31: error: cannot take address of function 'pos_only_fn' with pass_object_size attribute
overloadable-err.c:132:16: error: cannot take address of function 'pos_only_fn' with pass_object_size attribute
overloadable-err.c:134:63: error: cannot take address of function 'pos_only_fn' with pass_object_size attribute
overloadable-err.c:134:49: error: cannot take address of function 'pos_only_fn' with pass_object_size attribute
overloadable-err.c:137:23: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:138:18: error: call to 'take2_err' is ambiguous
overloadable-err.c:123:22: candidate function
overloadable-err.c:122:19: candidate function
overloadable-err.c:155:16: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:156:17: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:157:16: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:158:17: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:160:35: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:161:36: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:162:35: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:163:36: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:166:22: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:167:23: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:168:23: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:169:22: error: address of overloaded function 'pos_both_err' is ambiguous
overloadable-err.c:144:15: candidate function
overloadable-err.c:143:12: candidate function
overloadable-err.c:170:23: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:171:24: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:172:24: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:173:25: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:175:29: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:176:29: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:179:33: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:179:15: error: cannot size expression
overloadable-err.c:180:33: error: address of overloaded function 'pos_both_err' is ambiguous
overloadable-err.c:144:15: candidate function
overloadable-err.c:143:12: candidate function
overloadable-err.c:180:15: error: cannot size expression
overloadable-err.c:181:11: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:182:9: error: cannot take address of function 'pos_both_err' with pass_object_size attribute
overloadable-err.c:183:11: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:184:12: error: address of overloaded function 'ov_err' is ambiguous
overloadable-err.c:121:15: candidate function
overloadable-err.c:120:12: candidate function
overloadable-err.c:185:11: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:186:12: error: cannot take address of function 'pos_plain_only' with pass_object_size attribute
overloadable-err.c:187:25: error: call to 'str_ov_err' is ambiguous
overloadable-err.c:146:15: candidate function
overloadable-err.c:145:12: candidate function
overloadable-err.c:149:15: error: symbol 'np_mix' redeclared with different type (different base types):
overloadable-err.c:149:15:    double extern [addressable] [toplevel] np_mix( ... )
overloadable-err.c:148:12: note: previously declared as:
overloadable-err.c:148:12:    int extern [addressable] [signed] [toplevel] np_mix( ... )
overloadable-err.c:151:15: error: symbol 'np_mix2' redeclared with different type (different base types):
overloadable-err.c:151:15:    double extern [addressable] [toplevel] np_mix2( ... )
overloadable-err.c:150:12: note: previously declared as:
overloadable-err.c:150:12:    int extern [addressable] [signed] [toplevel] np_mix2( ... )
 * check-error-end
 */
