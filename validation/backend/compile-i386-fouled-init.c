#define __bitwise __attribute__((bitwise))
typedef _Bool __bitwise bw_bool;
enum e16 : unsigned short { S0 = 0 };
typedef enum e16 __bitwise bw_e16;

typeof(~(bw_bool)0) g_bool = ~(bw_bool)0;
typeof(~(bw_e16)0) g_enum = ~(bw_e16)0;

/*
 * check-name: compile-i386-fouled-init
 * check-command: compile -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): \\.long[[:space:]]*-1$
 * check-output-excludes: \\.long[[:space:]]*1$
 * check-output-excludes: \\.long[[:space:]]*65535$
 */
