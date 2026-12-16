#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum E1 : unsigned short;
typedef enum E1 __bitwise bw1_t;
extern bw1_t g1;

enum E2 : unsigned short;
typedef enum E2 __bitwise bw2_t;

enum E3 : unsigned short;
typedef enum E3 __bitwise bw3_t;
enum { C3 = ~((__force bw3_t)0) };
extern typeof(C3) g3_fouled;
