/*
 * typeof(struct/union { ... }) inside dead if(0) or switch(0) arms must be
 * deferred at parse time so -Wbitwise, -Wvla, and -Wflexible-array-nested
 * warnings do not leak from unreachable branches, while live uses still warn.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise bw_t;

enum { CE = (__force bw_t)4 };

struct flex {
	int n;
	int arr[];
};

void dead_branches(int n)
{
	if (0) {
		(void)sizeof(typeof(struct { int a[CE]; }));
		(void)sizeof(typeof(union { int a[CE]; }));
		(void)sizeof(typeof(struct { int a[n]; }));
		(void)sizeof(typeof(struct { struct flex x; }));
	}
	switch (0) {
	case 1:
		(void)sizeof(typeof(struct { int a[CE]; }));
		(void)sizeof(typeof(union { int a[CE]; }));
		(void)sizeof(typeof(struct { int a[n]; }));
		(void)sizeof(typeof(struct { struct flex x; }));
		break;
	}
}

void live_uses(int n)
{
	(void)sizeof(typeof(struct { int a[CE]; }));
	(void)sizeof(typeof(struct { int a[n]; }));
	(void)sizeof(typeof(struct { struct flex x; }));
}

/*
 * check-name: typeof-dead-record-defer
 * check-command: sparse -std=gnu23 -Wbitwise -Wvla -Wflexible-array-nested -Wno-decl $file
 *
 * check-error-start
typeof-dead-record-defer.c:37:44: warning: restricted bw_t degrades to integer
typeof-dead-record-defer.c:38:44: warning: Variable length array is used.
typeof-dead-record-defer.c:39:50: warning: nested flexible array
 * check-error-end
 */
