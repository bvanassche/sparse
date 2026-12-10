#ifndef IEEE754_H
#define IEEE754_H

#include <stdbool.h>

struct symbol;

extern bool is_x87_float_type(struct symbol *ctype);
extern bool is_extended80_float_type(struct symbol *ctype);
extern bool is_binary128_float_type(struct symbol *ctype);
extern bool is_ibm_double_double_type(struct symbol *ctype);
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

#endif
