#define __force __attribute__((force))
static inline int h_bw_tu(void)
{
	return 42;
}
typedef typeof(typeof((void)&h_bw_tu, (unsigned int)0)) __attribute__((bitwise)) bw_tu_t;
extern void sink_bw_tu(bw_tu_t x);
static inline void f_sink_bw_tu(void)
{
	bw_tu_t a = (__force bw_tu_t)0;
	sink_bw_tu(a);
}

typedef typeof((void)&h_bw_tu, (unsigned int)0) T32_bw_tu;
