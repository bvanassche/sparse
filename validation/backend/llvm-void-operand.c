/*
 * Passing a struct to a scalar parameter is invalid but only causes a
 * warning. Linearization then leaves VOID operands in the generated
 * instructions (e.g. 'sext.32 %r <- (8) VOID' or 'setne.32 %r <- VOID, $0')
 * and sparse-llvm must not crash on these but emit valid IR instead.
 */
struct s { int a, b; };

static inline int inl_bool(_Bool b) { return b; }
static inline int inl_sc(signed char b) { return b; }
static inline int inl_sh(short b) { return b; }

static inline int kr_bool(b) _Bool b; { return b; }
static inline int kr_sc(b) signed char b; { return b; }
static inline int kr_sh(b) short b; { return b; }

int f_bool(struct s v) { return inl_bool(v); }
int f_sc(struct s v) { return inl_sc(v); }
int f_sh(struct s v) { return inl_sh(v); }
int f_kr_bool(struct s v) { return kr_bool(v); }
int f_kr_sc(struct s v) { return kr_sc(v); }
int f_kr_sh(struct s v) { return kr_sh(v); }

int g_bool(_Bool);
int f_call(struct s v) { return g_bool(v); }
_Bool f_ret(struct s v) { _Bool b = v; return b; }
int f_add(struct s v) { return (_Bool)v + 1; }

/*
 * check-name: llvm-void-operand
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @f_bool(
 * check-output-contains: define i32 @f_sc(
 * check-output-contains: define i32 @f_sh(
 * check-output-contains: define i32 @f_kr_bool(
 * check-output-contains: define i32 @f_kr_sc(
 * check-output-contains: define i32 @f_kr_sh(
 * check-output-contains: call i32 @g_bool(i1 undef)
 * check-output-contains: ret i1 undef
 * check-output-contains: define i32 @f_add(
 * check-output-excludes: ret void
 *
 * check-error-start
backend/llvm-void-operand.c:13:30: warning: non-ANSI definition of function 'kr_bool'
backend/llvm-void-operand.c:14:28: warning: non-ANSI definition of function 'kr_sc'
backend/llvm-void-operand.c:15:28: warning: non-ANSI definition of function 'kr_sh'
backend/llvm-void-operand.c:17:42: warning: incorrect type in argument 1 (different base types)
backend/llvm-void-operand.c:17:42:    expected bool b
backend/llvm-void-operand.c:17:42:    got struct s v
backend/llvm-void-operand.c:18:38: warning: incorrect type in argument 1 (different base types)
backend/llvm-void-operand.c:18:38:    expected signed char b
backend/llvm-void-operand.c:18:38:    got struct s v
backend/llvm-void-operand.c:19:38: warning: incorrect type in argument 1 (different base types)
backend/llvm-void-operand.c:19:38:    expected short b
backend/llvm-void-operand.c:19:38:    got struct s v
backend/llvm-void-operand.c:20:44: warning: incorrect type in argument 1 (different base types)
backend/llvm-void-operand.c:20:44:    expected int
backend/llvm-void-operand.c:20:44:    got struct s v
backend/llvm-void-operand.c:21:40: warning: incorrect type in argument 1 (different base types)
backend/llvm-void-operand.c:21:40:    expected int
backend/llvm-void-operand.c:21:40:    got struct s v
backend/llvm-void-operand.c:22:40: warning: incorrect type in argument 1 (different base types)
backend/llvm-void-operand.c:22:40:    expected int
backend/llvm-void-operand.c:22:40:    got struct s v
backend/llvm-void-operand.c:25:40: warning: incorrect type in argument 1 (different base types)
backend/llvm-void-operand.c:25:40:    expected bool
backend/llvm-void-operand.c:25:40:    got struct s v
backend/llvm-void-operand.c:26:37: warning: incorrect type in initializer (different base types)
backend/llvm-void-operand.c:26:37:    expected bool b
backend/llvm-void-operand.c:26:37:    got struct s v
backend/llvm-void-operand.c:27:33: warning: cast from non-scalar
 * check-error-end
 */
