/*
 * enum_member_base_type() must not strip independent SYM_RESTRICT wrappers
 * over a plain fixed-type parent enum, and must reject self-casts on an
 * unfixed incomplete enum on all enumerators (not just the first).
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum E1 : unsigned int;
typedef enum E1 __bitwise bw_e1;
enum E1 : unsigned int { A1 = (__force bw_e1)1, B1 = 2 };

enum E2 : unsigned int;
typedef enum E2 __bitwise bw_e2a;
typedef enum E2 __bitwise bw_e2b;
enum E2 : unsigned int { A2 = (__force bw_e2a)1, B2 = (__force bw_e2b)2 };

enum E3;
typedef enum E3 __bitwise bw_e3;
enum E3 { A3 = 1, B3 = (__force bw_e3)2, C3 = (enum E3)3 };

/*
 * check-name: bitwise-enum-member-restrict-and-incomp
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-enum-member-restrict-and-incomp.c:11:32: warning: mixed bitwiseness
bitwise-enum-member-restrict-and-incomp.c:16:32: warning: mixed bitwiseness
bitwise-enum-member-restrict-and-incomp.c:16:56: error: incompatible restricted type
bitwise-enum-member-restrict-and-incomp.c:16:56:    expected: restricted E2
bitwise-enum-member-restrict-and-incomp.c:16:56:         got: restricted E2
bitwise-enum-member-restrict-and-incomp.c:20:25: error: conversion to incomplete type
bitwise-enum-member-restrict-and-incomp.c:20:48: error: conversion to incomplete type
 * check-error-end
 */
