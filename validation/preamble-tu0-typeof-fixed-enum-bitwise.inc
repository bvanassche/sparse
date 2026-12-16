#define __bitwise __attribute__((bitwise))
enum E1 : unsigned short;
typedef enum E1 __bitwise bw_direct;
bw_direct g_direct;

enum E2 : unsigned short;
typedef typeof(enum E2) __bitwise bw_typeof;
bw_typeof g_typeof;
