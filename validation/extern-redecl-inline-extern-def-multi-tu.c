/*
 * Per C99/C11 6.7.4p7, a bare inline definition accompanied by a non-inline
 * declaration in the same translation unit emits an external definition and
 * must still collide with definitions or conflicting types in later TUs.
 * By contrast, explicit 'extern inline' paired with 'extern' stays TU-local,
 * and a pure bare inline definition in TU2 remains compatible with TU1's
 * external definition.
 */
double fa(int x) { return (double)x; }
int fc(int x) { return x + 2; }
int fd(int x) { return x + 2; }

extern int fe(int x);
inline int fe(int x) { return x + 2; }

inline int ff(int x) { return x + 2; }
extern int ff(int x);

extern int fg(int x);
inline int fg(int x) { return x + 2; }

/* Valid controls: no diagnostics expected. */
inline int fh(int x) { return x + 2; }
int use_fh(void) { return fh(1); }

int fi(int x) { return x + 2; }

int fj(int x) { return x + 2; }
int fk(int x) { return x + 2; }

inline int fl(int x) { return x + 2; }
extern inline int fl(int x);

extern inline int fm(int x);
inline int fm(int x) { return x + 2; }

extern inline int fn(int x);
inline int fn(int x) { return x + 2; }

int fo(int x) { return x + 2; }
int fp(int x) { return x + 2; }

/*
 * check-name: extern-redecl-inline-extern-def-multi-tu
 * check-command: sparse -std=gnu11 -Wno-decl ./extern-redecl-inline-extern-def-multi-tu-tu1.inc $file
 *
 * check-error-start
extern-redecl-inline-extern-def-multi-tu.c:9:8: warning: multiple definitions for function 'fa'
extern-redecl-inline-extern-def-multi-tu.c: note: in included file:
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:2:12:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:10:5: warning: multiple definitions for function 'fc'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:5:12:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:11:5: warning: multiple definitions for function 'fd'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:7:12:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:14:12: warning: multiple definitions for function 'fe'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:10:5:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:16:12: warning: multiple definitions for function 'ff'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:12:5:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:20:12: warning: multiple definitions for function 'fg'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:15:12:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:28:5: warning: multiple definitions for function 'fj'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:25:12:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:29:5: warning: multiple definitions for function 'fk'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:29:12:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:31:12: warning: multiple definitions for function 'fl'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:31:5:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:35:12: warning: multiple definitions for function 'fm'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:33:5:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:38:12: warning: multiple definitions for function 'fn'
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:36:12:  the previous one is here
extern-redecl-inline-extern-def-multi-tu.c:9:8: error: symbol 'fa' redeclared with different type (different base types):
extern-redecl-inline-extern-def-multi-tu.c:9:8:    double extern [addressable] [toplevel] fa( ... )
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:1:12: note: previously declared as:
./extern-redecl-inline-extern-def-multi-tu-tu1.inc:1:12:    int extern [addressable] [signed] [toplevel] fa( ... )
 * check-error-end
 */
