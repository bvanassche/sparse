enum E : unsigned char;
extern enum E ge;

typedef typeof(const typeof(ge) __attribute__((noderef, aligned(16)))) t_nd2;
typedef typeof(const typeof(ge) __attribute__((noderef, aligned(16)))) t_nd2;

typedef typeof(_Generic(ge, unsigned char: (short)0, default: (long)0)) eg_t;
typedef typeof(_Generic(ge, unsigned char: (short)0, default: (long)0)) eg_t;
