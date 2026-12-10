/*
 * A declaration of a function in the body of that function refers to the
 * function that is being defined. Sparse must not loop forever over the
 * declaration chain.
 */
void f1(void) { void f1(void); }
int f2(int n) { int f2(int); return n ? n * f2(n - 1) : 1; }
inline void f3(void) { extern void f3(void); }
void f4(void) { extern void f4(void); }
void f4(void);
void g5(void) { void f5(void); }
void f5(void) { void f5(void); }
void f6(a) int a; { void f6(); }

/* Attributes from earlier block-scope externs must survive in-body self-decls. */
void f11(void);
void g11(void) { extern void __attribute__((noreturn)) f11(void); }
void f11(void) { extern void f11(void); for (;;); }
_Static_assert(__builtin_has_attribute(f11, noreturn), "f11 noreturn");

void f12(void);
void g12(void) { extern void __attribute__((noreturn)) f12(void); }
inline void f12(void) { extern void f12(void); for (;;); }
_Static_assert(__builtin_has_attribute(f12, noreturn), "f12 noreturn");

/* Conflicts must still be reported. */
void g7(void) { void f7(int); }
void f7(void) { void f7(void); }
void f8(void) { extern int f8; }

/* Conflicts with earlier block-scope externs after a prior file-scope decl. */
extern int f9();
void g9(void) { extern int f9(int); }
int f9(double x) { extern int f9(double); return 0; }

extern int f10();
void g10(void) { extern int f10(int); }
inline int f10(double x) { extern int f10(double); return 0; }
extern int f10(double);

/*
 * check-name: function redeclared in its own body
 * check-command: sparse -Wno-decl -Wno-old-style-definition $file
 * check-timeout: 10
 *
 * check-error-start
extern-redecl-block-self.c:28:6: error: symbol 'f7' redeclared with different type (different argument counts):
extern-redecl-block-self.c:28:6:    void extern [addressable] [toplevel] f7( ... )
extern-redecl-block-self.c:27:22: note: previously declared as:
extern-redecl-block-self.c:27:22:    void extern f7( ... )
extern-redecl-block-self.c:34:5: error: symbol 'f9' redeclared with different type (incompatible argument 1 (different base types)):
extern-redecl-block-self.c:34:5:    int extern [addressable] [signed] [toplevel] f9( ... )
extern-redecl-block-self.c:33:28: note: previously declared as:
extern-redecl-block-self.c:33:28:    int extern [signed] f9( ... )
extern-redecl-block-self.c:38:12: error: symbol 'f10' redeclared with different type (incompatible argument 1 (different base types)):
extern-redecl-block-self.c:38:12:    int extern inline [addressable] [signed] [toplevel] f10( ... )
extern-redecl-block-self.c:37:29: note: previously declared as:
extern-redecl-block-self.c:37:29:    int extern [signed] f10( ... )
extern-redecl-block-self.c:28:22: error: symbol 'f7' redeclared with different type (different argument counts):
extern-redecl-block-self.c:28:22:    void extern f7( ... )
extern-redecl-block-self.c:27:22: note: previously declared as:
extern-redecl-block-self.c:27:22:    void extern f7( ... )
extern-redecl-block-self.c:29:28: error: symbol 'f8' redeclared with different type (different base types):
extern-redecl-block-self.c:29:28:    int extern f8
extern-redecl-block-self.c:29:6: note: previously declared as:
extern-redecl-block-self.c:29:6:    void extern [addressable] [toplevel] f8( ... )
extern-redecl-block-self.c:34:31: error: symbol 'f9' redeclared with different type (incompatible argument 1 (different base types)):
extern-redecl-block-self.c:34:31:    int extern [signed] f9( ... )
extern-redecl-block-self.c:33:28: note: previously declared as:
extern-redecl-block-self.c:33:28:    int extern [signed] f9( ... )
extern-redecl-block-self.c:38:39: error: symbol 'f10' redeclared with different type (incompatible argument 1 (different base types)):
extern-redecl-block-self.c:38:39:    int extern [signed] f10( ... )
extern-redecl-block-self.c:37:29: note: previously declared as:
extern-redecl-block-self.c:37:29:    int extern [signed] f10( ... )
extern-redecl-block-self.c:39:12: error: symbol 'f10' redeclared with different type (incompatible argument 1 (different base types)):
extern-redecl-block-self.c:39:12:    int extern [addressable] [signed] [toplevel] f10( ... )
extern-redecl-block-self.c:37:29: note: previously declared as:
extern-redecl-block-self.c:37:29:    int extern [signed] f10( ... )
 * check-error-end
 */
