/*
 * Conflicting declarations must be reported even if none of these is a
 * definition.
 */
int f(int x);
long f(int x);

extern int e;
extern long e;

static inline int si(void);
static inline long si(void);

void blk(void);
void blk(void)
{
	extern int b;
	extern long b;
}

/* Compatible redeclarations must not be reported. */
int ok_proto(int x);
int ok_proto();
int ok_proto(int);

extern int ok_arr[];
extern int ok_arr[10];

int ok_attr(int x);
int __attribute__((pure)) ok_attr(int x);

extern const char *ok_ptr;
extern const char *ok_ptr;

/*
 * check-name: extern-redecl
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
extern-redecl.c:6:6: error: symbol 'f' redeclared with different type (different type sizes):
extern-redecl.c:6:6:    long extern [addressable] [signed] [toplevel] f( ... )
extern-redecl.c:5:5: note: previously declared as:
extern-redecl.c:5:5:    int extern [addressable] [signed] [toplevel] f( ... )
extern-redecl.c:9:13: error: symbol 'e' redeclared with different type (different type sizes):
extern-redecl.c:9:13:    long extern [addressable] [toplevel] e
extern-redecl.c:8:12: note: previously declared as:
extern-redecl.c:8:12:    int extern [addressable] [toplevel] e
extern-redecl.c:12:20: error: symbol 'si' redeclared with different type (different type sizes):
extern-redecl.c:12:20:    long static inline [signed] [toplevel] si( ... )
extern-redecl.c:11:19: note: previously declared as:
extern-redecl.c:11:19:    int static inline [signed] [toplevel] si( ... )
extern-redecl.c:18:21: error: symbol 'b' redeclared with different type (different type sizes):
extern-redecl.c:18:21:    long extern b
extern-redecl.c:17:20: note: previously declared as:
extern-redecl.c:17:20:    int extern b
 * check-error-end
 */
