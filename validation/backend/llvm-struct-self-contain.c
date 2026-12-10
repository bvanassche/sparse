/*
 * An (invalid) struct that contains itself by value, directly, through an
 * array or through another struct or union, must not make sparse-llvm
 * build a self-containing LLVM struct type, which LLVM cannot lay out.
 * Such a type is diagnosed by the front end, so sparse-llvm stops before
 * generating code.
 */
struct S { struct S s; int x; };
struct S g1;
struct S g2 = {};

struct T { struct T a[2]; int y; };
struct T g3;

struct M2;
struct M1 { struct M2 m; int a; };
struct M2 { struct M1 m; int b; };
struct M1 g4;

union U { struct V { union U u; int q; } v; };
struct V g5;

struct Outer { struct S s; int z; };
struct Outer g6;

/*
 * check-name: llvm-struct-self-contain
 * check-command: sparse-llvm -m64 -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
backend/llvm-struct-self-contain.c:8:21: error: field 's' has incomplete type 'struct S'
backend/llvm-struct-self-contain.c:12:21: error: array type has incomplete element type 'struct T'
backend/llvm-struct-self-contain.c:17:23: error: field 'm' has incomplete type 'struct M1'
backend/llvm-struct-self-contain.c:20:42: error: field 'v' has incomplete type 'struct V'
 * check-error-end
 */
