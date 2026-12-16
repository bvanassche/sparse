#define __bitwise __attribute__((bitwise))

enum E : unsigned char;
typedef enum E __bitwise bw_e;
typedef enum E arr_e[4];
struct S_enum {
	enum E e;
	int y;
};

extern bw_e g_bw;
extern arr_e g_arr;
extern struct S_enum g_s;

static inline int hdr_bw_align(void)
{
	return _Alignof(bw_e);
}
