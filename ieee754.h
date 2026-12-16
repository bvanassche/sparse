#ifndef IEEE754_H
#define IEEE754_H

#include <stdbool.h>

struct symbol;

extern bool is_x87_float_type(struct symbol *ctype);
extern bool is_extended80_float_type(struct symbol *ctype);
extern bool is_binary128_float_type(struct symbol *ctype);
extern bool is_ibm_double_double_type(struct symbol *ctype);
extern int float_format_tag(struct symbol *ctype);
extern bool same_float_format(struct symbol *a, struct symbol *b);
extern void encode_binary128(long double v, unsigned long long *hi,
			     unsigned long long *lo);
extern void round_binary128(unsigned long long *hi, unsigned long long *lo,
			    struct symbol *ctype);
extern void int128_to_binary128(long long lo, unsigned long long hi,
				bool is_signed, struct symbol *ctype,
				unsigned long long *fhi,
				unsigned long long *flo);
extern unsigned int encode_binary32(unsigned long long hi,
				    unsigned long long lo);
extern unsigned long long encode_binary64(unsigned long long hi,
					  unsigned long long lo);
extern void encode_x87(unsigned long long hi, unsigned long long lo,
		       unsigned long long *mant, unsigned int *sexp);
extern long double decode_binary128_ld(unsigned long long hi,
				       unsigned long long lo);
extern bool binary128_arith(int op, unsigned long long hi1,
			    unsigned long long lo1, unsigned long long hi2,
			    unsigned long long lo2, unsigned long long *hi,
			    unsigned long long *lo);
extern bool binary128_to_int64(unsigned long long hi, unsigned long long lo,
			       int size, bool is_unsigned, long long *val);
extern bool binary128_to_int128(unsigned long long hi, unsigned long long lo,
				int size, bool is_unsigned,
				unsigned long long *rhi,
				unsigned long long *rlo);
extern int compare_binary128(unsigned long long hi1, unsigned long long lo1,
			     unsigned long long hi2, unsigned long long lo2,
			     bool *unordered);
extern void binary128_to_ibm_dd(unsigned long long hi, unsigned long long lo,
				unsigned long long *dhi,
				unsigned long long *dlo);
extern void ibm_dd_to_binary128(unsigned long long dhi, unsigned long long dlo,
				unsigned long long *hi,
				unsigned long long *lo);
extern void ibm_dd_to_float_b128(unsigned long long dhi, unsigned long long dlo,
				 struct symbol *ctype, unsigned long long *hi,
				 unsigned long long *lo);
extern void int128_to_ibm_dd(long long lo, unsigned long long hi,
			     bool is_signed, unsigned long long *dhi,
			     unsigned long long *dlo);
extern bool ibm_dd_to_int64(unsigned long long dhi, unsigned long long dlo,
			    int size, bool is_unsigned, long long *val);
extern bool ibm_dd_to_int128(unsigned long long dhi, unsigned long long dlo,
			     int size, bool is_unsigned,
			     unsigned long long *rhi,
			     unsigned long long *rlo);
extern bool ibm_dd_arith(int op, unsigned long long hi1,
			 unsigned long long lo1, unsigned long long hi2,
			 unsigned long long lo2, unsigned long long *hi,
			 unsigned long long *lo);
extern int compare_ibm_dd(unsigned long long hi1, unsigned long long lo1,
			  unsigned long long hi2, unsigned long long lo2,
			  bool *unordered);
extern long double decode_ibm_dd_ld(unsigned long long dhi,
				    unsigned long long dlo);
extern bool ibm_dd_exact_in_float(unsigned long long dhi,
				  unsigned long long dlo,
				  struct symbol *ctype);
extern void negate_ibm_dd(unsigned long long *hi, unsigned long long *lo);
extern bool binary128_exact_in_float(unsigned long long hi,
				     unsigned long long lo,
				     struct symbol *ctype);
extern bool int128_exact_in_float(long long lo, unsigned long long hi,
				  bool is_signed, struct symbol *ctype);

#endif
