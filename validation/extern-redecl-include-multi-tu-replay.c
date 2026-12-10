/*
 * Taking the address of a -include preamble inline declaration or helper (or
 * calling a preamble helper that takes its address) in an earlier TU must not
 * prevent later TUs from evaluating their own inline definitions and linearizing
 * their own inline helpers, nor duplicate warnings/IR for already-linearized
 * preamble static inline functions.
 */
static inline int helper_g(void)
{
	int *p = 4;
	return (int)(long)p;
}

int (*u_fg3(void))(void)
{
	return fg;
}

inline int fg(void)
{
	int *q = 4;
	int (*fp)(void) = helper_g;
	return (int)(long)q + fp();
}

/*
 * check-name: extern-redecl-include-multi-tu-replay
 * check-command: test-linearize -m64 -std=gnu99 -Wno-decl -include ./extern-redecl-include-multi-tu-replay.inc ./extern-redecl-include-multi-tu-replay-tu1.inc ./extern-redecl-include-multi-tu-replay-tu2.inc $file
 *
 * check-output-start
u_fa1:
.L0:
	<entry-point>
	ret.64      fa


fb:
.L2:
	<entry-point>
	ret.32      $10


u_fb1:
.L4:
	<entry-point>
	ret.64      get_fb


fc:
.L6:
	<entry-point>
	ret.32      $20


u_fc1:
.L8:
	<entry-point>
	# call      %r8 <- get_fc
	ret.64      fc


u_sh1:
.L11:
	<entry-point>
	ret.64      g_shift


fd:
.L13:
	<entry-point>
	ret.32      $30


blk_tu1:
.L15:
	<entry-point>
	ret


fa:
.L17:
	<entry-point>
	ret.32      $1


get_fb:
.L19:
	<entry-point>
	ret.64      fb


g_shift:
.L21:
	<entry-point>
	shl.32      %r18 <- %arg1, $40
	ret.32      %r18


u_fa2:
.L23:
	<entry-point>
	ret.64      fa


u_fb2:
.L25:
	<entry-point>
	ret.64      get_fb


u_fc2:
.L27:
	<entry-point>
	ret.64      get_fc


u_sh2:
.L29:
	<entry-point>
	ret.64      g_shift


u_fd2:
.L31:
	<entry-point>
	ret.64      get_fd


u_blk2:
.L33:
	<entry-point>
	load.64     %r30 <- 0[fp_blk]
	call.32     %r31 <- %r30
	ret.32      %r31


fa:
.L35:
	<entry-point>
	call.32     %r35 <- helper_a
	add.32      %r36 <- %r35, $1
	ret.32      %r36


get_fc:
.L37:
	<entry-point>
	ret.64      fc


get_fd:
.L39:
	<entry-point>
	ret.64      fd


helper_blk:
.L41:
	<entry-point>
	ret.32      $8


helper_a:
.L43:
	<entry-point>
	ret.32      $1


fc:
.L45:
	<entry-point>
	call.32     %r46 <- helper_c
	add.32      %r47 <- %r46, $3
	ret.32      %r47


fd:
.L47:
	<entry-point>
	call.32     %r51 <- fg
	ret.32      %r51


helper_c:
.L49:
	<entry-point>
	ret.32      $3


fb:
.L51:
	<entry-point>
	call.32     %r56 <- helper_b
	add.32      %r57 <- %r56, $2
	ret.32      %r57


helper_b:
.L53:
	<entry-point>
	ret.32      $2


u_fg3:
.L55:
	<entry-point>
	ret.64      fg


fg:
.L57:
	<entry-point>
	call.32     %r64 <- helper_g
	add.32      %r65 <- %r64, $4
	ret.32      %r65


helper_g:
.L59:
	<entry-point>
	ret.32      $4


 * check-output-end
 *
 * check-error-start
./extern-redecl-include-multi-tu-replay-tu1.inc: note: in included file (through builtin):
./extern-redecl-include-multi-tu-replay.inc:17:21: warning: shift too big (40) for type int
./extern-redecl-include-multi-tu-replay-tu2.inc:14:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-multi-tu-replay-tu2.inc:14:18:    expected int *q
./extern-redecl-include-multi-tu-replay-tu2.inc:14:18:    got int
./extern-redecl-include-multi-tu-replay-tu2.inc: note: in included file (through builtin):
./extern-redecl-include-multi-tu-replay.inc:29:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-multi-tu-replay.inc:29:18:    expected int *p
./extern-redecl-include-multi-tu-replay.inc:29:18:    got int
./extern-redecl-include-multi-tu-replay-tu2.inc:3:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-multi-tu-replay-tu2.inc:3:18:    expected int *p
./extern-redecl-include-multi-tu-replay-tu2.inc:3:18:    got int
./extern-redecl-include-multi-tu-replay-tu2.inc:45:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-multi-tu-replay-tu2.inc:45:18:    expected int *q
./extern-redecl-include-multi-tu-replay-tu2.inc:45:18:    got int
./extern-redecl-include-multi-tu-replay-tu2.inc:39:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-multi-tu-replay-tu2.inc:39:18:    expected int *p
./extern-redecl-include-multi-tu-replay-tu2.inc:39:18:    got int
./extern-redecl-include-multi-tu-replay-tu2.inc:27:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-multi-tu-replay-tu2.inc:27:18:    expected int *q
./extern-redecl-include-multi-tu-replay-tu2.inc:27:18:    got int
./extern-redecl-include-multi-tu-replay-tu2.inc:21:18: warning: incorrect type in initializer (different base types)
./extern-redecl-include-multi-tu-replay-tu2.inc:21:18:    expected int *p
./extern-redecl-include-multi-tu-replay-tu2.inc:21:18:    got int
extern-redecl-include-multi-tu-replay.c:21:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-multi-tu-replay.c:21:18:    expected int *q
extern-redecl-include-multi-tu-replay.c:21:18:    got int
extern-redecl-include-multi-tu-replay.c:10:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-multi-tu-replay.c:10:18:    expected int *p
extern-redecl-include-multi-tu-replay.c:10:18:    got int
 * check-error-end
 */
