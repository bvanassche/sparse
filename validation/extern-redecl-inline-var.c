inline int f1(int x);
int f1;

inline int f2(int x) { return x; }
int f2;

extern int f3(int x);
inline int f3(int x) { return x; }
int f3;

extern inline int f4(int x) { return x; }
extern int f4(int x);
int f4;

extern inline int f5(int x) { return x; }
int f5;

inline int f6(int x) { return x; }
int f6 = 1;

/* Valid: no diagnostics are expected below this line. */
inline int g1(int x);
int g1(int x) { return x; }

inline int g2(int x) { return x; }
extern int g2(int x);
int g2(int x);

int g3(int x);
inline int g3(int x) { return x; }
int g3(int x);

/*
 * check-name: variable definition after an inline function declaration
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
extern-redecl-inline-var.c:2:5: error: symbol 'f1' redeclared with different type (different base types):
extern-redecl-inline-var.c:2:5:    int [addressable] [toplevel] f1
extern-redecl-inline-var.c:1:12: note: previously declared as:
extern-redecl-inline-var.c:1:12:    int extern inline [addressable] [signed] [toplevel] f1( ... )
extern-redecl-inline-var.c:5:5: error: symbol 'f2' redeclared with different type (different base types):
extern-redecl-inline-var.c:5:5:    int [addressable] [toplevel] f2
extern-redecl-inline-var.c:4:12: note: previously declared as:
extern-redecl-inline-var.c:4:12:    int extern inline [addressable] [signed] [toplevel] f2( ... )
extern-redecl-inline-var.c:9:5: error: symbol 'f3' redeclared with different type (different base types):
extern-redecl-inline-var.c:9:5:    int [addressable] [toplevel] f3
extern-redecl-inline-var.c:8:12: note: previously declared as:
extern-redecl-inline-var.c:8:12:    int extern inline [addressable] [signed] [toplevel] f3( ... )
extern-redecl-inline-var.c:13:5: error: symbol 'f4' redeclared with different type (different base types):
extern-redecl-inline-var.c:13:5:    int [addressable] [toplevel] f4
extern-redecl-inline-var.c:12:12: note: previously declared as:
extern-redecl-inline-var.c:12:12:    int extern [addressable] [signed] [toplevel] f4( ... )
extern-redecl-inline-var.c:16:5: error: symbol 'f5' redeclared with different type (different base types):
extern-redecl-inline-var.c:16:5:    int [addressable] [toplevel] f5
extern-redecl-inline-var.c:15:19: note: previously declared as:
extern-redecl-inline-var.c:15:19:    int extern inline [signed] [toplevel] f5( ... )
extern-redecl-inline-var.c:19:5: error: symbol 'f6' redeclared with different type (different base types):
extern-redecl-inline-var.c:19:5:    int [addressable] [toplevel] f6
extern-redecl-inline-var.c:18:12: note: previously declared as:
extern-redecl-inline-var.c:18:12:    int extern inline [addressable] [signed] [toplevel] f6( ... )
 * check-error-end
 */
