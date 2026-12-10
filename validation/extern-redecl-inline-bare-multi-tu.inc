typedef int __attribute__((bitwise)) bw_t;

int f_called(void);
int f_unused(void);
int f_comma1(void);
int f_comma2(void);
int f_typedef(void);
bw_t f_bw(void) { return (bw_t)0; }
void f_nr(void) __attribute__((noreturn));
int f_static(void) { return 1; }
