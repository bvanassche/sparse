#ifndef COMPILE_H
#define COMPILE_H

#include <stdbool.h>

struct symbol;

extern void set_multi_unit(bool);
extern void emit_one_symbol(struct symbol *);
extern void emit_unit_begin(const char *);
extern void emit_unit_end(void);
extern void emit_program_end(void);

#endif /* COMPILE_H */
