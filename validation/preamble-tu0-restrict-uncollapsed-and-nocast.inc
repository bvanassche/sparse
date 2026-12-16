enum E : unsigned short;
typedef enum E __attribute__((bitwise)) bw_e;
bw_e g_bw;

enum F : unsigned int;
typedef enum F __attribute__((bitwise, nocast)) bw_nc;
bw_nc g_nc;
