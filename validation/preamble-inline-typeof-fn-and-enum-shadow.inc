enum E : unsigned char;
extern enum E ge;

short proto_short(void);
long proto_long(void);

inline typeof(_Generic(ge, unsigned char: proto_short, default: proto_long)) f_inl_expr;
typedef typeof(_Generic(ge, unsigned char: proto_short, default: proto_long)) fn_t2;
inline typeof(fn_t2) f_inl_nest;

extern typeof(_Generic(ge, unsigned char: proto_short, default: proto_long)) f_ext_expr;
extern typeof(fn_t2) f_ext_nest;

enum E2 : unsigned char;
enum { x = 1 };

static inline int get_x_size(void)
{
	extern typeof(char[_Alignof(enum E2)]) x;
	return sizeof(x);
}
