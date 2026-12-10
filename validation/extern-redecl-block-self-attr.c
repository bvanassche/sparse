/*
 * Attributes inherited by a function definition from earlier declarations must
 * propagate through in-body block-scope self-declarations to subsequent file-
 * and block-scope declarations.
 */
void __attribute__((noreturn)) f_nr(void);
void f_nr(void) { extern void f_nr(void); for (;;); }
void f_nr(void);
_Static_assert(__builtin_has_attribute(f_nr, noreturn), "f_nr noreturn");

static void caller_nr(int c)
{
	__context__(1);
	if (c) {
		__context__(-1);
		f_nr();
	}
	__context__(-1);
}

void __attribute__((noreturn)) f_nr_blk(void);
void f_nr_blk(void) { extern void f_nr_blk(void); for (;;); }

static void caller_nr_blk(int c)
{
	extern void f_nr_blk(void);
	__context__(1);
	if (c) {
		__context__(-1);
		f_nr_blk();
	}
	__context__(-1);
}

void __attribute__((noreturn)) f_nr_inl(void);
inline void f_nr_inl(void) { extern void f_nr_inl(void); for (;;); }
void f_nr_inl(void);
_Static_assert(__builtin_has_attribute(f_nr_inl, noreturn), "f_nr_inl noreturn");

int __attribute__((pure)) f_pure(void);
int f_pure(void) { extern int f_pure(void); return 1; }
int f_pure(void);
_Static_assert(__builtin_has_attribute(f_pure, pure), "f_pure pure");

int __attribute__((const)) f_const(void);
int f_const(void) { extern int f_const(void); return 1; }
int f_const(void);
_Static_assert(__builtin_has_attribute(f_const, const), "f_const const");

void __attribute__((weak)) f_weak(void);
void f_weak(void) { extern void f_weak(void); }
void f_weak(void);
_Static_assert(__builtin_has_attribute(f_weak, weak), "f_weak weak");

void __attribute__((aligned(64))) f_aligned(void);
void f_aligned(void) { extern void f_aligned(void); }
void f_aligned(void);
_Static_assert(__builtin_has_attribute(f_aligned, aligned), "f_aligned aligned");

/*
 * check-name: extern-redecl-block-self-attr
 * check-command: sparse -Wno-decl $file
 */
