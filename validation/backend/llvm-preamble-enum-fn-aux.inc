enum E;
enum E get_e(enum E x);
typedef enum E (*fn_e_t)(enum E);
fn_e_t p0 = get_e;
