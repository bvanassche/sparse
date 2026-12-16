#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

extern int g33;

typedef typeof((void)g33, (be32)0) td_bw;
typedef typeof(td_bw) td_alias;
typedef void (*fn_ptr_td)(td_bw);

typedef int td_alias;
typedef void (*fn_ptr_td)(int);

/*
 * check-name: bitwise-typedef-invalid-redecl
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-typedef-invalid-redecl.c:10:13: error: symbol 'td_alias' redeclared with different type (different base types):
bitwise-typedef-invalid-redecl.c:10:13:    int [usertype] td_alias
bitwise-typedef-invalid-redecl.c:7:23: note: previously declared as:
bitwise-typedef-invalid-redecl.c:7:23:    restricted be32 [usertype] td_alias
bitwise-typedef-invalid-redecl.c:11:14: error: symbol 'fn_ptr_td' redeclared with different type (incompatible argument 1 (different base types)):
bitwise-typedef-invalid-redecl.c:11:14:    void ( *[usertype] fn_ptr_td )( ... )
bitwise-typedef-invalid-redecl.c:8:14: note: previously declared as:
bitwise-typedef-invalid-redecl.c:8:14:    void ( *[usertype] fn_ptr_td )( ... )
 * check-error-end
 */
