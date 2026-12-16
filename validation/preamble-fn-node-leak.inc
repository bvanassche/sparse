enum E : int;
typedef typeof(*(enum E *)0) ret_t;

enum E f_ret(void);
ret_t f_typeof(void);
