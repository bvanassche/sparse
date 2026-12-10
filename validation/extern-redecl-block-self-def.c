#define __user __attribute__((noderef, address_space(__user)))

/*
 * A declaration of a function in the body of that function refers to the
 * definition of that function. A later definition must not replace it.
 */
int f1(int a);
int f1(int a) { int f1(int); int *p = a; return a; }
int f1(int a) { return a; }

int f2(int __user *p);
int g2(int __user *p);
extern inline __attribute__((gnu_inline)) int f2(int __user *p)
{
	extern int f2(int __user *);
	return *p;
}
int g2(int __user *p) { return f2(p); }
int f2(int __user *p) { return 0; }

/*
 * check-name: second definition of a function redeclared in its own body
 * check-command: sparse -m64 -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-self-def.c:9:5: warning: multiple definitions for function 'f1'
extern-redecl-block-self-def.c:8:5:  the previous one is here
extern-redecl-block-self-def.c:19:5: warning: multiple definitions for function 'f2'
extern-redecl-block-self-def.c:13:47:  the previous one is here
extern-redecl-block-self-def.c:8:39: warning: incorrect type in initializer (different base types)
extern-redecl-block-self-def.c:8:39:    expected int *p
extern-redecl-block-self-def.c:8:39:    got int a
extern-redecl-block-self-def.c:8:39: warning: non size-preserving integer to pointer cast
extern-redecl-block-self-def.c:16:17: warning: dereference of noderef expression
 * check-error-end
 */
