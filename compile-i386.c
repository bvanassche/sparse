/*
 * sparse/compile-i386.c
 *
 * Copyright (C) 2003 Transmeta Corp.
 *               2003 Linus Torvalds
 * Copyright 2003 Jeff Garzik
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * x86 backend
 *
 * TODO list:
 * in general, any non-32bit SYM_BASETYPE is unlikely to work.
 * complex initializers
 * bitfields in initializers
 * global struct/union variables
 * addressing structures, and members of structures (as opposed to
 *     scalars) on the stack.  Requires smarter stack frame allocation.
 * labels / goto
 * any function argument that isn't 32 bits (or promoted to such)
 * inline asm
 * floating point
 *
 */
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <assert.h>
#include <math.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "parse.h"
#include "evaluate.h"
#include "symbol.h"
#include "scope.h"
#include "expression.h"
#include "target.h"
#include "compile.h"
#include "bitmap.h"
#include "bits.h"
#include "ieee754.h"
#include "utils.h"

struct textbuf {
	unsigned int	len;	/* does NOT include terminating null */
	char		*text;
	struct textbuf	*next;
	struct textbuf	*prev;
};

struct loop_stack {
	int		continue_lbl;
	int		loop_bottom_lbl;
	struct loop_stack *next;
};

struct atom;
struct storage;
DECLARE_PTR_LIST(str_list, struct atom);
DECLARE_PTR_LIST(atom_list, struct atom);
DECLARE_PTR_LIST(storage_list, struct storage);

struct inline_ret_frame {
	struct symbol *ret_sym;
	int ret_label;
	struct storage *ret_slot;
	struct inline_ret_frame *next;
};

struct function {
	int stack_size;
	int pseudo_nr;
	struct storage_list *storage_list;
	struct symbol_list *sym_list;
	struct atom_list *atom_list;
	struct str_list *str_list;
	struct loop_stack *loop_stack;
	struct inline_ret_frame *inline_ret_stack;
	struct symbol **argv;
	unsigned int argc;
	int ret_target;
	bool has_sret;
	struct storage *sret_storage;
};

enum storage_type {
	STOR_PSEUDO,	/* variable stored on the stack */
	STOR_ARG,	/* function argument */
	STOR_SYM,	/* a symbol we can directly ref in the asm */
	STOR_REG,	/* scratch register */
	STOR_VALUE,	/* integer constant */
	STOR_LABEL,	/* label / jump target */
	STOR_LABELSYM,	/* label generated from symbol's pointer value */
};

struct reg_info {
	const char	*name;
	struct storage	*contains;
	const unsigned char aliases[12];
#define own_regno aliases[0]
};

struct storage {
	enum storage_type type;
	unsigned long flags;

	/* STOR_REG */
	struct reg_info *reg;
	struct symbol *ctype;
	struct symbol *norm_ctype;
	int byte_offset;

	union {
		/* STOR_PSEUDO */
		struct {
			int pseudo;
			int offset;
			int size;
		};
		/* STOR_ARG */
		struct {
			int idx;
			int arg_ofs;
		};
		/* STOR_SYM */
		struct {
			struct symbol *sym;
			int sym_label;
		};
		/* STOR_VALUE */
		struct {
			long long value;
			unsigned long long value_hi;
			unsigned int value_neg : 1;
		};
		/* STOR_LABEL */
		struct {
			int label;
		};
		/* STOR_LABELSYM */
		struct {
			struct symbol *labelsym;
		};
	};
};

enum {
	STOR_LABEL_VAL	= (1 << 0),
	STOR_SYM_SLOT	= (1 << 1),
};

struct symbol_private {
	struct storage *addr;
};

enum atom_type {
	ATOM_TEXT,
	ATOM_INSN,
	ATOM_CSTR,
};

struct atom {
	enum atom_type type;
	union {
		/* stuff for text */
		struct {
			char *text;
			unsigned int text_len;  /* w/o terminating null */
		};

		/* stuff for insns */
		struct {
			char insn[32];
			char comment[40];
			struct storage *op1;
			struct storage *op2;
		};

		/* stuff for C strings */
		struct {
			struct string *string;
			int label;
			unsigned int wide_bytes;
		};
	};
};


static struct function *current_func = NULL;
static struct symbol_list *unit_syms = NULL;
static struct textbuf *unit_post_text = NULL;
static const char *current_section;
static bool multi_unit;
static int unit_nr;

/*
 * The functions of the -include preamble that have been emitted for the
 * current translation unit and the static functions of the preamble that are
 * referenced by the current translation unit.
 */
static struct symbol_list *unit_preamble_fns, *used_preamble_fns;

/*
 * A tentative definition of an object with external linkage that is not
 * defined in any of the translation units of a compile invocation.
 */
struct common_sym {
	struct common_sym	*next;
	char			*name;
	unsigned int		byte_size;
	unsigned long		alignment;
	bool			defined;
};

static struct common_sym *common_syms, **common_syms_tail = &common_syms;

static void emit_comment(const char * fmt, ...) FORMAT_ATTR(1);
static void emit_norm_sub32_bitint(struct storage *reg, struct symbol *ctype);
static struct storage *norm_bool_storage(struct storage *val,
					 struct symbol *ctype);
static struct storage *norm_bitint_storage(struct storage *val,
					   struct symbol *target_ctype,
					   struct symbol *src_ctype);
static void emit_move(struct storage *src, struct storage *dest,
		      struct symbol *ctype, const char *comment);
static struct storage *x86_address_gen(struct expression *expr);
static void x86_symbol(struct symbol *sym);
static void emit_used_preamble_fns(void);
static struct storage *x86_statement(struct statement *stmt);
static struct storage *x86_expression(struct expression *expr);
static bool is_agg_ctype(struct symbol *ctype);
static void emit_data_str(bool to_post, const char *s);
static void emit_indir_store(struct storage *ptr, struct storage *val,
			     struct symbol *ctype);
static bool is_bitfield_lvalue(struct expression *expr);
static struct storage *emit_bitfield_load(struct expression *expr);
static struct storage *emit_bitfield_assignment(struct expression *expr);
static struct storage *emit_bitfield_inc_dec(struct expression *expr, int postop);
static struct storage *emit_bitfield_extract(struct storage *base, int byte_off,
					     unsigned int bit_rem,
					     unsigned int base_size,
					     struct symbol *ctype);

static bool uses_sret_return(struct symbol *ctype)
{
	return ctype && (is_agg_ctype(ctype) || ctype->bit_size > 64);
}

enum registers {
	NOREG,
	 AL,  DL,  CL,  BL,  AH,  DH,  CH,  BH,	// 8-bit
	 AX,  DX,  CX,  BX,  SI,  DI,  BP,  SP,	// 16-bit
	EAX, EDX, ECX, EBX, ESI, EDI, EBP, ESP,	// 32-bit
	EAX_EDX, ECX_EBX, ESI_EDI,		// 64-bit
};

/* This works on regno's, reg_info's and hardreg_storage's */
#define byte_reg(reg) ((reg) - 16)
#define highbyte_reg(reg) ((reg)-12)
#define word_reg(reg) ((reg)-8)

#define REGINFO(nr, str, conflicts...)	[nr] = { .name = str, .aliases = { nr , conflicts } }

static struct reg_info reg_info_table[] = {
	REGINFO( AL,  "%al", AX, EAX, EAX_EDX),
	REGINFO( DL,  "%dl", DX, EDX, EAX_EDX),
	REGINFO( CL,  "%cl", CX, ECX, ECX_EBX),
	REGINFO( BL,  "%bl", BX, EBX, ECX_EBX),
	REGINFO( AH,  "%ah", AX, EAX, EAX_EDX),
	REGINFO( DH,  "%dh", DX, EDX, EAX_EDX),
	REGINFO( CH,  "%ch", CX, ECX, ECX_EBX),
	REGINFO( BH,  "%bh", BX, EBX, ECX_EBX),
	REGINFO( AX,  "%ax", AL, AH, EAX, EAX_EDX),
	REGINFO( DX,  "%dx", DL, DH, EDX, EAX_EDX),
	REGINFO( CX,  "%cx", CL, CH, ECX, ECX_EBX),
	REGINFO( BX,  "%bx", BL, BH, EBX, ECX_EBX),
	REGINFO( SI,  "%si", ESI, ESI_EDI),
	REGINFO( DI,  "%di", EDI, ESI_EDI),
	REGINFO( BP,  "%bp", EBP),
	REGINFO( SP,  "%sp", ESP),
	REGINFO(EAX, "%eax", AL, AH, AX, EAX_EDX),
	REGINFO(EDX, "%edx", DL, DH, DX, EAX_EDX),
	REGINFO(ECX, "%ecx", CL, CH, CX, ECX_EBX),
	REGINFO(EBX, "%ebx", BL, BH, BX, ECX_EBX),
	REGINFO(ESI, "%esi", SI, ESI_EDI),
	REGINFO(EDI, "%edi", DI, ESI_EDI),
	REGINFO(EBP, "%ebp", BP),
	REGINFO(ESP, "%esp", SP),
	REGINFO(EAX_EDX, "%eax:%edx", AL, AH, AX, EAX, DL, DH, DX, EDX),
	REGINFO(ECX_EBX, "%ecx:%ebx", CL, CH, CX, ECX, BL, BH, BX, EBX),
	REGINFO(ESI_EDI, "%esi:%edi", SI, ESI, DI, EDI),
};

#define REGSTORAGE(nr) [nr] = { .type = STOR_REG, .reg = reg_info_table + (nr) }

static struct storage hardreg_storage_table[] = {
	REGSTORAGE(AL), REGSTORAGE(DL), REGSTORAGE(CL), REGSTORAGE(BL),
	REGSTORAGE(AH), REGSTORAGE(DH), REGSTORAGE(CH), REGSTORAGE(BH),
	REGSTORAGE(AX), REGSTORAGE(DX), REGSTORAGE(CX), REGSTORAGE(BX),
	REGSTORAGE(SI), REGSTORAGE(DI), REGSTORAGE(BP), REGSTORAGE(SP),
	REGSTORAGE(EAX), REGSTORAGE(EDX), REGSTORAGE(ECX), REGSTORAGE(EBX),
	REGSTORAGE(ESI), REGSTORAGE(EDI), REGSTORAGE(EBP), REGSTORAGE(ESP),
	REGSTORAGE(EAX_EDX), REGSTORAGE(ECX_EBX), REGSTORAGE(ESI_EDI),
};

#define REG_EAX (&hardreg_storage_table[EAX])
#define REG_ECX (&hardreg_storage_table[ECX])
#define REG_EDX (&hardreg_storage_table[EDX])
#define REG_ESP (&hardreg_storage_table[ESP])
#define REG_DL	(&hardreg_storage_table[DL])
#define REG_DX	(&hardreg_storage_table[DX])
#define REG_AL	(&hardreg_storage_table[AL])
#define REG_AX	(&hardreg_storage_table[AX])

static DECLARE_BITMAP(regs_in_use, 256);

static inline struct storage * reginfo_reg(struct reg_info *info)
{
	return hardreg_storage_table + info->own_regno;
}

static struct storage * get_hardreg(struct storage *reg, int clear)
{
	struct reg_info *info = reg->reg;
	const unsigned char *aliases;
	int regno;

	aliases = info->aliases;
	while ((regno = *aliases++) != NOREG) {
		if (test_bit(regno, regs_in_use))
			goto busy;
		if (clear)
			reg_info_table[regno].contains = NULL;
	}
	set_bit(info->own_regno, regs_in_use);
	return reg;
busy:
	fprintf(stderr, "register %s is busy\n", info->name);
	if (regno + reg_info_table != info)
		fprintf(stderr, "  conflicts with %s\n", reg_info_table[regno].name);
	exit(1);
}

static void put_reg(struct storage *reg)
{
	struct reg_info *info = reg->reg;
	int regno = info->own_regno;

	if (test_and_clear_bit(regno, regs_in_use))
		return;
	fprintf(stderr, "freeing already free'd register %s\n", reg_info_table[regno].name);
}

struct regclass {
	const char *name;
	const unsigned char regs[30];
};

static struct regclass regclass_8 = { "8-bit", { AL, DL, CL, BL, AH, DH, CH, BH }};
static struct regclass regclass_16 = { "16-bit", { AX, DX, CX, BX, SI, DI, BP }};
static struct regclass regclass_32 = { "32-bit", { EAX, EDX, ECX, EBX, ESI, EDI, EBP }};
static struct regclass regclass_64 = { "64-bit", { EAX_EDX, ECX_EBX, ESI_EDI }};

static struct regclass regclass_32_8 = { "32-bit bytes", { EAX, EDX, ECX, EBX }};

static struct regclass *get_regclass_bits(int bits)
{
	switch (bits) {
	case 8: return &regclass_8;
	case 16: return &regclass_16;
	case 64: return &regclass_64;
	default: return &regclass_32;
	}
}

static struct regclass *get_regclass(struct expression *expr)
{
	return get_regclass_bits(expr->ctype->bit_size);
}

static int register_busy(int regno)
{
	if (!test_bit(regno, regs_in_use)) {
		struct reg_info *info = reg_info_table + regno;
		const unsigned char *regs = info->aliases+1;

		while ((regno = *regs) != NOREG) {
			regs++;
			if (test_bit(regno, regs_in_use))
				goto busy;
		}
		return 0;
	}
busy:
	return 1;
}

static struct storage *get_reg(struct regclass *class)
{
	const unsigned char *regs = class->regs;
	int regno;

	while ((regno = *regs) != NOREG) {
		regs++;
		if (register_busy(regno))
			continue;
		return get_hardreg(hardreg_storage_table + regno, 1);
	}
	fprintf(stderr, "Ran out of %s registers\n", class->name);
	exit(1);
}

static int reg_bits(const struct reg_info *info)
{
	if (info->name[1] == 'e')
		return 32;
	if (info->name[2] == 'l' || info->name[2] == 'h')
		return 8;
	return 16;
}

static bool reg_in_class(int regno, struct regclass *class)
{
	const unsigned char *regs = class->regs;

	while (*regs != NOREG) {
		if (*regs == regno)
			return true;
		regs++;
	}
	return false;
}

static void clear_reg_cache(struct reg_info *info)
{
	const unsigned char *aliases;
	int regno;

	if (!info)
		return;
	aliases = info->aliases;
	while ((regno = *aliases++) != NOREG) {
		struct reg_info *a = &reg_info_table[regno];

		if (a->contains) {
			if (a->contains->reg == a)
				a->contains->reg = NULL;
			a->contains = NULL;
		}
	}
}

static struct storage *parent_reg32(const struct reg_info *info)
{
	switch (info->own_regno) {
	case AL: case AX: return hardreg_storage_table + EAX;
	case DL: case DX: return hardreg_storage_table + EDX;
	case CL: case CX: return hardreg_storage_table + ECX;
	case BL: case BX: return hardreg_storage_table + EBX;
	case SI: return hardreg_storage_table + ESI;
	case DI: return hardreg_storage_table + EDI;
	case BP: return hardreg_storage_table + EBP;
	default: return NULL;
	}
}

static inline bool is_subcontainer_bitint(struct symbol *ctype)
{
	int width;

	if (!ctype || !is_bitint_type(ctype) || ctype->bit_size <= 0)
		return false;
	width = effective_int_width(ctype);
	return width > 0 && width < ctype->bit_size;
}

static inline bool is_sub32_bitint(struct symbol *ctype)
{
	return ctype && ctype->bit_size <= 32 && is_subcontainer_bitint(ctype);
}

static struct storage *get_reg_value_typed(struct storage *value,
					   struct regclass *class,
					   struct symbol *ctype)
{
	struct symbol *move_ctype = ctype ? ctype : (value ? value->ctype : NULL);
	int narrow_32 = move_ctype && move_ctype->bit_size > 0 &&
			(move_ctype->bit_size <= 16 ||
			 is_sub32_bitint(move_ctype)) &&
			(class == &regclass_32 || class == &regclass_32_8);
	struct reg_info *info;
	struct storage *reg;

	if (!value)
		return get_reg(class);

	/* Do we already have it somewhere */
	info = value->reg;
	if (!narrow_32 && info && info->contains == value &&
	    !register_busy(info->own_regno) &&
	    reg_in_class(info->own_regno, class)) {
		emit_comment("already have register %s", info->name);
		return get_hardreg(hardreg_storage_table + info->own_regno, 0);
	}

	reg = get_reg(class);
	emit_move(value, reg, move_ctype, "reload register");
	if (!narrow_32 && (!ctype || !value->ctype ||
	    ctype->bit_size == value->ctype->bit_size)) {
		info = reg->reg;
		info->contains = value;
		value->reg = info;
	}
	return reg;
}

static struct storage *get_reg_value(struct storage *value, struct regclass *class)
{
	return get_reg_value_typed(value, class, NULL);
}

static struct storage *temp_from_bits(unsigned int bit_size)
{
	return get_reg(get_regclass_bits(bit_size));
}

static inline unsigned int pseudo_offset(struct storage *s)
{
	if (s->type != STOR_PSEUDO)
		return 123456;	/* intentionally bogus value */

	return s->offset;
}

static inline unsigned int arg_offset(struct storage *s)
{
	if (s->type != STOR_ARG)
		return 123456;	/* intentionally bogus value */

	return current_func->stack_size + 4 + s->arg_ofs;
}

static const char *pretty_offset(int ofs)
{
	static char esp_buf[64];

	if (ofs)
		sprintf(esp_buf, "%d(%%esp)", ofs);
	else
		strcpy(esp_buf, "(%esp)");

	return esp_buf;
}

/*
 * Strip the SYM_NODE, SYM_ENUM and SYM_RESTRICT wrappers from a scalar
 * type such that the underlying integer or pointer type can be examined.
 * SYM_FOULED values have promoted signed int representation.
 */
static struct symbol *unwrap_scalar_type(struct symbol *ctype)
{
	while (ctype && (ctype->type == SYM_NODE ||
			 ctype->type == SYM_ENUM ||
			 ctype->type == SYM_RESTRICT))
		ctype = ctype->ctype.base_type;
	if (ctype && ctype->type == SYM_FOULED)
		return &int_ctype;
	return ctype;
}

static bool is_addr_preserving_cast(struct symbol *ctype)
{
	struct symbol *base;
	int bits;

	if (!ctype)
		return false;
	base = unwrap_scalar_type(ctype);
	if (!base)
		return false;
	if (base->type == SYM_PTR)
		bits = ctype->bit_size > 0 ? ctype->bit_size : base->bit_size;
	else if (is_int_type(base))
		bits = effective_int_width(ctype);
	else
		return false;
	return bits >= bits_in_pointer;
}

static bool is_sym_addr_init_type(struct symbol *sym)
{
	struct symbol *base;

	if (!sym)
		return false;
	base = sym->ctype.base_type;
	if (!base)
		return false;
	if (base->type == SYM_PTR)
		return true;
	return sym->bit_size == bits_in_pointer &&
	       is_addr_preserving_cast(sym);
}

static bool resolve_global_sym_addr_u(struct expression *expr,
				      struct symbol **out_sym,
				      unsigned long long *out_off,
				      struct symbol **visiting, int depth);

/*
 * Symbols with external linkage are shared between the translation units
 * processed by a single compile invocation and hence are linked via
 * same_symbol and ident->symbols to the declarations of earlier translation
 * units. Return the next declaration in the same_symbol chain of @sym,
 * skipping declarations from earlier translation units.
 */
static struct symbol *next_unit_same_symbol(struct symbol *sym)
{
	do {
		sym = sym->same_symbol;
	} while (sym && in_earlier_translation_unit(sym));
	return sym;
}

static struct symbol *find_tu_global_def(struct symbol *sym)
{
	struct symbol *s, *root, *p, *tentative = NULL;

	root = sym;
	for (p = next_unit_same_symbol(sym); p; p = next_unit_same_symbol(p)) {
		root = p;
		if (!(p->ctype.modifiers & MOD_TOPLEVEL))
			continue;
		if ((p->ctype.modifiers & MOD_EXTERN) && !p->initializer)
			continue;
		if (p->initializer)
			return p;
		if (!tentative)
			tentative = p;
	}

	if ((sym->ctype.modifiers & MOD_EXTERN) &&
	    !(sym->ctype.modifiers & MOD_STATIC)) {
		for (p = sym->next_id; p; p = p->next_id) {
			if (p->namespace != NS_SYMBOL ||
			    !(p->ctype.modifiers & MOD_TOPLEVEL) ||
			    !(p->ctype.modifiers & MOD_STATIC) ||
			    in_earlier_translation_unit(p))
				continue;
			if (p->initializer)
				return p;
			if (!tentative)
				tentative = p;
		}
	}

	if (!sym->ident)
		return tentative;
	for (s = sym->ident->symbols; s; s = s->next_id) {
		if (s->namespace != NS_SYMBOL || s == sym ||
		    in_earlier_translation_unit(s))
			continue;
		if (!(s->ctype.modifiers & MOD_TOPLEVEL))
			continue;
		if ((s->ctype.modifiers & MOD_EXTERN) && !s->initializer)
			continue;
		for (p = s; p; p = next_unit_same_symbol(p)) {
			if (p == root) {
				if (s->initializer)
					return s;
				if (!tentative)
					tentative = s;
				break;
			}
		}
	}
	return tentative;
}

static bool has_earlier_tentative_def(struct symbol *sym)
{
	struct symbol *p;

	for (p = next_unit_same_symbol(sym); p; p = next_unit_same_symbol(p)) {
		if (!(p->ctype.modifiers & MOD_TOPLEVEL))
			continue;
		if ((p->ctype.modifiers & MOD_EXTERN) && !p->initializer)
			continue;
		return true;
	}
	return false;
}

static bool has_internal_linkage(struct symbol *sym)
{
	const unsigned long mods = MOD_STATIC | MOD_TOPLEVEL;
	struct symbol *p;

	for (p = sym; p; p = next_unit_same_symbol(p)) {
		if ((p->ctype.modifiers & mods) == mods)
			return true;
	}
	return false;
}

/*
 * Return the definition in the -include preamble of the static function @sym
 * or NULL if @sym is not a static function that is defined in the preamble.
 */
static struct symbol *preamble_static_fn_def(struct symbol *sym)
{
	struct symbol *s, *type = sym->ctype.base_type;

	if (!sym->ident || !type || type->type != SYM_FN ||
	    !has_internal_linkage(sym))
		return NULL;
	for (s = sym->ident->symbols; s; s = s->next_id) {
		if (s->namespace != NS_SYMBOL ||
		    !(s->ctype.modifiers & MOD_TOPLEVEL) || !in_preamble(s))
			continue;
		type = s->ctype.base_type;
		if (type && type->type == SYM_FN && type->stmt)
			return s;
	}
	return NULL;
}

/* Record that the current translation unit references function @sym. */
static void note_preamble_fn_use(struct symbol *sym)
{
	struct symbol *def;

	if (!unit_nr)
		return;
	def = preamble_static_fn_def(sym);
	if (def && !lookup_ptr_list_entry((struct ptr_list *)used_preamble_fns,
					  def))
		add_symbol(&used_preamble_fns, def);
}

/*
 * The output of all translation units of a compile invocation is written
 * to a single assembler file. When compiling multiple translation units,
 * append the number of the translation unit to the assembler name of the
 * objects and functions with internal linkage so they cannot clash with
 * static or external symbols of other translation units. Each translation
 * unit has its own instance of the static objects and functions of the
 * -include preamble.
 */
static char *sym_asm_name(struct symbol *sym)
{
	const char *name = show_ident(sym->ident);

	note_preamble_fn_use(sym);
	if (!multi_unit || !unit_nr || !sym->ident ||
	    !has_internal_linkage(sym))
		return xmalloc_printf("%s", name);
	return xmalloc_printf("%s.%d", name, unit_nr);
}

static bool is_scalar_init_cast_type(struct symbol *ctype)
{
	ctype = unwrap_scalar_type(ctype);
	if (!ctype)
		return false;
	return is_int_type(ctype) || ctype->type == SYM_PTR;
}

static void apply_scalar_cast_step(struct symbol *ctype, long long *lo,
				   unsigned long long *hi)
{
	int width, is_signed;

	ctype = unwrap_scalar_type(ctype);
	if (!ctype)
		return;
	if (is_bool_underlying_type(ctype)) {
		*lo = (*lo != 0 || *hi != 0) ? 1 : 0;
		*hi = 0;
		return;
	}
	if (ctype->type == SYM_PTR) {
		width = ctype->bit_size > 0 ? ctype->bit_size : bits_in_pointer;
		is_signed = 0;
	} else {
		width = effective_int_width(ctype);
		is_signed = is_signed_type(ctype);
	}
	if (width > 0 && width < 64) {
		*lo = bits_extend(*lo, width, is_signed);
		*hi = (is_signed && *lo < 0) ? ~0ULL : 0ULL;
	} else if (width == 64) {
		*hi = (is_signed && *lo < 0) ? ~0ULL : 0ULL;
	} else if (width > 64 && width < 128) {
		*hi = (unsigned long long)bits_extend((long long)*hi,
						      width - 64, is_signed);
	}
}

static bool eval_scalar_init_val(struct expression *expr, long long *out_lo,
				 unsigned long long *out_hi, int depth)
{
	if (!expr || depth > 64)
		return false;
	if (expr->type == EXPR_PREOP && expr->op == '(')
		return eval_scalar_init_val(expr->unop, out_lo, out_hi,
					    depth + 1);
	if (expr->type == EXPR_PREOP && expr->op == '!') {
		long long vlo;
		unsigned long long vhi;

		if (!eval_scalar_init_val(expr->unop, &vlo, &vhi, depth + 1))
			return false;
		*out_lo = (vlo == 0 && vhi == 0) ? 1 : 0;
		*out_hi = 0;
		return true;
	}
	if (expr->type == EXPR_PREOP &&
	    (expr->op == '+' || expr->op == '-' || expr->op == '~')) {
		long long vlo;
		unsigned long long vhi;

		if (expr->ctype && !is_scalar_init_cast_type(expr->ctype))
			return false;
		if (!eval_scalar_init_val(expr->unop, &vlo, &vhi, depth + 1))
			return false;
		if (expr->op == '+') {
			*out_lo = vlo;
			*out_hi = vhi;
		} else if (expr->op == '-') {
			unsigned long long ulo = (unsigned long long)vlo;
			unsigned long long rlo = -ulo;

			*out_lo = (long long)rlo;
			*out_hi = ~vhi + (rlo == 0 ? 1ULL : 0ULL);
		} else {
			*out_lo = (long long)~(unsigned long long)vlo;
			*out_hi = ~vhi;
		}
		if (expr->ctype)
			apply_scalar_cast_step(expr->ctype, out_lo, out_hi);
		return true;
	}
	if (expr->type == EXPR_BINOP) {
		long long llo, rlo;
		unsigned long long lhi, rhi, ul, ur;

		if (!expr->ctype || !is_scalar_init_cast_type(expr->ctype))
			return false;
		if (!eval_scalar_init_val(expr->left, &llo, &lhi, depth + 1) ||
		    !eval_scalar_init_val(expr->right, &rlo, &rhi, depth + 1))
			return false;
		ul = (unsigned long long)llo;
		ur = (unsigned long long)rlo;
		switch (expr->op) {
		case '+': {
			unsigned long long lo = ul + ur;

			*out_lo = (long long)lo;
			*out_hi = lhi + rhi + (lo < ul ? 1ULL : 0ULL);
			break;
		}
		case '-': {
			unsigned long long lo = ul - ur;

			*out_lo = (long long)lo;
			*out_hi = lhi - rhi - (ul < ur ? 1ULL : 0ULL);
			break;
		}
		case '*': {
			unsigned long long a0 = ul & 0xffffffffULL, a1 = ul >> 32;
			unsigned long long b0 = ur & 0xffffffffULL, b1 = ur >> 32;
			unsigned long long p00 = a0 * b0;
			unsigned long long p01 = a0 * b1;
			unsigned long long p10 = a1 * b0;
			unsigned long long p11 = a1 * b1;
			unsigned long long mid = (p00 >> 32) +
				(p01 & 0xffffffffULL) + (p10 & 0xffffffffULL);

			*out_lo = (long long)((p00 & 0xffffffffULL) | (mid << 32));
			*out_hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32) +
				  ul * rhi + lhi * ur;
			break;
		}
		case '&':
			*out_lo = (long long)(ul & ur);
			*out_hi = lhi & rhi;
			break;
		case '|':
			*out_lo = (long long)(ul | ur);
			*out_hi = lhi | rhi;
			break;
		case '^':
			*out_lo = (long long)(ul ^ ur);
			*out_hi = lhi ^ rhi;
			break;
		case SPECIAL_LEFTSHIFT:
			if (rhi != 0 || ur >= 128)
				return false;
			if (ur == 0) {
				*out_lo = llo;
				*out_hi = lhi;
			} else if (ur < 64) {
				*out_lo = (long long)(ul << ur);
				*out_hi = (lhi << ur) | (ul >> (64 - ur));
			} else {
				*out_lo = 0;
				*out_hi = ul << (ur - 64);
			}
			break;
		case SPECIAL_RIGHTSHIFT: {
			int is_signed = is_signed_type(expr->ctype);
			unsigned long long sign_fill =
				(is_signed && (lhi & (1ULL << 63))) ? ~0ULL : 0ULL;

			if (rhi != 0 || ur >= 128)
				return false;
			if (ur == 0) {
				*out_lo = llo;
				*out_hi = lhi;
			} else if (ur < 64) {
				*out_lo = (long long)((ul >> ur) | (lhi << (64 - ur)));
				*out_hi = (lhi >> ur) | (sign_fill << (64 - ur));
			} else {
				unsigned int s = (unsigned int)(ur - 64);

				*out_lo = (long long)(s ? ((lhi >> s) |
					(sign_fill << (64 - s))) : lhi);
				*out_hi = sign_fill;
			}
			break;
		}
		default:
			return false;
		}
		apply_scalar_cast_step(expr->ctype, out_lo, out_hi);
		return true;
	}
	if (expr->type == EXPR_COMPARE) {
		long long llo, rlo;
		unsigned long long lhi, rhi, ul, ur;
		int cmp;

		if (!eval_scalar_init_val(expr->left, &llo, &lhi, depth + 1) ||
		    !eval_scalar_init_val(expr->right, &rlo, &rhi, depth + 1))
			return false;
		ul = (unsigned long long)llo;
		ur = (unsigned long long)rlo;
		switch (expr->op) {
		case SPECIAL_EQUAL:
			*out_lo = (ul == ur && lhi == rhi) ? 1 : 0;
			break;
		case SPECIAL_NOTEQUAL:
			*out_lo = (ul != ur || lhi != rhi) ? 1 : 0;
			break;
		case '<':
		case SPECIAL_LTE:
		case '>':
		case SPECIAL_GTE:
			if ((long long)lhi != (long long)rhi)
				cmp = ((long long)lhi < (long long)rhi) ? -1 : 1;
			else if (ul != ur)
				cmp = (ul < ur) ? -1 : 1;
			else
				cmp = 0;
			if (expr->op == '<')
				*out_lo = cmp < 0;
			else if (expr->op == SPECIAL_LTE)
				*out_lo = cmp <= 0;
			else if (expr->op == '>')
				*out_lo = cmp > 0;
			else
				*out_lo = cmp >= 0;
			break;
		case SPECIAL_UNSIGNED_LT:
		case SPECIAL_UNSIGNED_LTE:
		case SPECIAL_UNSIGNED_GT:
		case SPECIAL_UNSIGNED_GTE:
			if (lhi != rhi)
				cmp = (lhi < rhi) ? -1 : 1;
			else if (ul != ur)
				cmp = (ul < ur) ? -1 : 1;
			else
				cmp = 0;
			if (expr->op == SPECIAL_UNSIGNED_LT)
				*out_lo = cmp < 0;
			else if (expr->op == SPECIAL_UNSIGNED_LTE)
				*out_lo = cmp <= 0;
			else if (expr->op == SPECIAL_UNSIGNED_GT)
				*out_lo = cmp > 0;
			else
				*out_lo = cmp >= 0;
			break;
		default:
			return false;
		}
		*out_hi = 0;
		return true;
	}
	if (expr->type == EXPR_IMPLIED_CAST ||
	    expr->type == EXPR_CAST ||
	    expr->type == EXPR_FORCE_CAST) {
		if (!expr->ctype || !is_scalar_init_cast_type(expr->ctype))
			return false;
		if (!eval_scalar_init_val(expr->cast_expression, out_lo, out_hi,
					  depth + 1))
			return false;
		apply_scalar_cast_step(expr->ctype, out_lo, out_hi);
		return true;
	}
	if (expr->type != EXPR_VALUE)
		return false;
	*out_lo = (long long)expr->value;
	*out_hi = expr->value_hi;
	if (expr->ctype) {
		struct symbol *ct = unwrap_scalar_type(expr->ctype);
		int src_width, src_signed;

		if (!ct)
			return true;
		if (ct->type == SYM_PTR) {
			src_width = ct->bit_size > 0 ? ct->bit_size : bits_in_pointer;
			src_signed = 0;
		} else {
			src_width = effective_int_width(ct);
			src_signed = is_signed_type(ct);
		}

		if (src_width > 0 && src_width < 64)
			*out_lo = bits_extend(*out_lo, src_width, src_signed);
		if (src_width > 64 && src_width < 128) {
			if (expr->value_neg && !*out_hi && *out_lo < 0)
				*out_hi = ~0ULL;
			*out_hi = (unsigned long long)bits_extend(
				(long long)*out_hi, src_width - 64, src_signed);
		} else if (src_width > 64) {
			if (expr->value_neg && !*out_hi && *out_lo < 0)
				*out_hi = ~0ULL;
		} else {
			*out_hi = (src_signed && *out_lo < 0) ? ~0ULL : 0ULL;
		}
	}
	return true;
}

static struct expression *resolve_scalar_init_expr(struct expression *expr)
{
	long long lo;
	unsigned long long hi;

	return eval_scalar_init_val(expr, &lo, &hi, 0) ? expr : NULL;
}

static unsigned int wide_string_elem_bytes(struct symbol *ctype)
{
	while (ctype && ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;
	if (ctype && (ctype->type == SYM_ARRAY || ctype->type == SYM_PTR))
		ctype = ctype->ctype.base_type;
	while (ctype && ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;
	if (ctype && ctype->bit_size > 0)
		return bits_to_bytes(ctype->bit_size);
	return 0;
}

static bool is_float_init_type(struct symbol *ctype)
{
	ctype = unwrap_scalar_type(ctype);
	return ctype && is_float_type(ctype);
}

/*
 * Evaluate the constant floating-point static initializer @expr as an IEEE
 * 754 binary128 value (*@hi, *@lo). Return false if @expr is not a
 * floating-point constant or a cast of an integer or floating-point constant
 * to a floating-point type.
 */
static bool eval_float_init_b128(struct expression *expr,
				 unsigned long long *hi,
				 unsigned long long *lo, int depth)
{
	struct expression *src;
	unsigned long long ihi;
	long long ilo;

	if (!expr || depth > 64)
		return false;
	switch (expr->type) {
	case EXPR_FVALUE:
		if (expr->fvalue_b128) {
			*hi = expr->fvalue_b128_hi;
			*lo = expr->fvalue_b128_lo;
			return true;
		}
		encode_binary128(expr->fvalue, hi, lo);
		return true;
	case EXPR_PREOP:
		if (expr->op == '(')
			return eval_float_init_b128(expr->unop, hi, lo,
						    depth + 1);
		if ((expr->op != '+' && expr->op != '-') ||
		    !is_float_init_type(expr->ctype) ||
		    !eval_float_init_b128(expr->unop, hi, lo, depth + 1))
			return false;
		if (expr->op == '-')
			*hi ^= 1ULL << 63;
		return true;
	case EXPR_IMPLIED_CAST:
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
		src = expr->cast_expression;
		if (!src || !is_float_init_type(expr->ctype))
			return false;
		if (is_float_init_type(src->ctype)) {
			if (!eval_float_init_b128(src, hi, lo, depth + 1))
				return false;
			round_binary128(hi, lo, expr->ctype);
			return true;
		}
		if (eval_scalar_init_val(src, &ilo, &ihi, depth + 1)) {
			struct symbol *ct = unwrap_scalar_type(src->ctype);
			bool is_signed = ct && is_signed_type(ct);

			int128_to_binary128(ilo, ihi, is_signed, expr->ctype,
					    hi, lo);
			return true;
		}
		return false;
	default:
		return false;
	}
}

static bool eval_float_init_val(struct expression *expr, long double *out,
				int depth)
{
	unsigned long long hi, lo;

	if (!eval_float_init_b128(expr, &hi, &lo, depth))
		return false;
	if (out)
		*out = decode_binary128_ld(hi, lo);
	return true;
}

/*
 * Emit the bit pattern of the floating-point static initializer @expr of
 * type @ctype. Warn and emit zeroes if @expr is not a constant or if the
 * format of @ctype is not supported.
 */
static void emit_float_to(struct expression *expr, struct symbol *ctype,
			  bool to_post)
{
	struct symbol *base = unwrap_scalar_type(ctype);
	unsigned int bytes = base && base->bit_size > 0 ?
			     bits_to_bytes(base->bit_size) : 0;
	unsigned long long hi = 0, lo = 0, mant = 0;
	unsigned int sexp = 0;
	char buf[128];

	if (!bytes)
		return;
	if (!eval_float_init_b128(expr, &hi, &lo, 0)) {
		warning(expr->pos, "unsupported floating-point initializer");
		goto zero;
	}
	if (bytes == 4) {
		unsigned int u = encode_binary32(hi, lo);

		if (!u)
			goto zero;
		snprintf(buf, sizeof(buf), "\t.long\t0x%08x\n", u);
	} else if (bytes == 8) {
		unsigned long long u = encode_binary64(hi, lo);

		if (!u)
			goto zero;
		snprintf(buf, sizeof(buf), "\t.quad\t0x%016llx\n", u);
	} else if (is_x87_float_type(ctype)) {
		encode_x87(hi, lo, &mant, &sexp);
		if (!mant && !sexp)
			goto zero;
		snprintf(buf, sizeof(buf),
			 "\t.quad\t0x%016llx\n\t.value\t0x%04x\n", mant, sexp);
		emit_data_str(to_post, buf);
		snprintf(buf, sizeof(buf), "\t.zero\t%u\n", bytes - 10);
	} else if (is_binary128_float_type(ctype)) {
		if (!hi && !lo)
			goto zero;
		snprintf(buf, sizeof(buf),
			 "\t.quad\t0x%016llx\n\t.quad\t0x%016llx\n",
			 arch_big_endian ? hi : lo, arch_big_endian ? lo : hi);
	} else {
		warning(expr->pos, "unsupported floating-point type");
		goto zero;
	}
	emit_data_str(to_post, buf);
	return;
zero:
	snprintf(buf, sizeof(buf), "\t.zero\t%u\n", bytes);
	emit_data_str(to_post, buf);
}

static bool is_rodata_string_sym(struct symbol *sym)
{
	if (!sym || !sym->string || !sym->initializer ||
	    sym->initializer->type != EXPR_STRING ||
	    !sym->initializer->string || !sym->initializer->string->length)
		return false;
	if (sym->initializer->wide) {
		unsigned int elem_bytes = wide_string_elem_bytes(sym);

		return elem_bytes == 2 || elem_bytes == 4;
	}
	return true;
}

/*
 * __func__, __FUNCTION__ and __PRETTY_FUNCTION__ are bound lazily by
 * handle_func() as function-scope static char arrays with a string
 * initializer. They never appear in a declaration list, so emit their
 * string data on demand when a static initializer takes their address.
 * Do not do that if function code already bound such a symbol to other
 * storage than a static data label.
 */
static bool is_func_name_sym(struct symbol *sym)
{
	struct symbol_private *priv;

	if (!sym || sym->string || !sym->initializer ||
	    sym->initializer->type != EXPR_STRING ||
	    !sym->initializer->string || !sym->initializer->string->length)
		return false;
	if (!(sym->ctype.modifiers & MOD_STATIC) ||
	    (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)))
		return false;
	if (sym->ident != &__func___ident &&
	    sym->ident != &__FUNCTION___ident &&
	    sym->ident != &__PRETTY_FUNCTION___ident)
		return false;
	priv = sym->aux;
	return !priv || (priv->addr && priv->addr->type == STOR_SYM &&
			 priv->addr->sym_label);
}

/*
 * Compound literals outside a function body and C23 compound literals with
 * the static storage class have static storage duration but no declaration
 * of their own. Emit their data on demand under a local label when a static
 * initializer takes their address.
 */
static bool is_compound_literal_sym(struct symbol *sym)
{
	if (!sym || sym->ident || sym->string || !sym->initializer)
		return false;
	return (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC)) &&
	       !(sym->ctype.modifiers & (MOD_EXTERN | MOD_TLS));
}

/*
 * Do not emit a compound literal if function code already bound it to
 * other storage than a static data label.
 */
static bool is_static_compound_literal(struct symbol *sym)
{
	struct symbol_private *priv;

	if (!is_compound_literal_sym(sym))
		return false;
	priv = sym->aux;
	return !priv || (priv->addr && priv->addr->type == STOR_SYM &&
			 priv->addr->sym_label);
}

static bool is_static_scalar_size(int bit_size)
{
	return bit_size > 0 &&
	       (bit_size <= 8 || bit_size == 16 || bit_size == 32 ||
		bit_size == 64 || bit_size == 96 || bit_size == 128);
}

/*
 * Whether emit_static_compound_literal() can emit the static compound
 * literal @sym.
 */
static bool is_emitted_compound_literal(struct symbol *sym,
					struct symbol **visiting, int depth)
{
	struct symbol *base = sym->ctype.base_type;
	struct symbol *target;
	unsigned long long uoff = 0, v_hi = 0;
	long long ll = 0;
	int i;

	if (!base)
		return false;
	switch (base->type) {
	case SYM_ARRAY:
		return sym->bit_size >= 0;
	case SYM_STRUCT:
	case SYM_UNION:
		return sym->bit_size > 0;
	case SYM_BASETYPE:
	case SYM_ENUM:
	case SYM_RESTRICT:
	case SYM_FOULED:
	case SYM_PTR:
		break;
	default:
		return false;
	}
	if (!is_static_scalar_size(sym->bit_size))
		return false;
	if (is_float_init_type(sym)) {
		long double v;

		return eval_float_init_val(sym->initializer, &v, 0);
	}
	if (is_sym_addr_init_type(sym)) {
		for (i = 0; i < depth; i++) {
			if (visiting[i] == sym)
				return false;
		}
		if (depth >= 32)
			return false;
		visiting[depth] = sym;
		if (resolve_global_sym_addr_u(sym->initializer, &target, &uoff,
					      visiting, depth + 1))
			return true;
	}
	return eval_scalar_init_val(sym->initializer, &ll, &v_hi, 0);
}

static bool expr_has_label(struct expression *expr, int depth)
{
	if (!expr || depth > 64)
		return false;
	switch (expr->type) {
	case EXPR_LABEL:
		return true;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return expr_has_label(expr->cast_expression, depth + 1);
	case EXPR_PREOP:
		return expr_has_label(expr->unop, depth + 1);
	case EXPR_BINOP:
		return expr_has_label(expr->left, depth + 1) ||
		       expr_has_label(expr->right, depth + 1);
	default:
		return false;
	}
}

/*
 * Warn if the static initializer @expr cannot be emitted because it references a
 * compound literal that is_emitted_compound_literal() rejects or an unsupported
 * label-address expression (e.g. &&l1 - &&l0), instead of failing silently.
 */
static void warn_unsupported_static_init(struct expression *expr)
{
	struct expression *orig = expr;

	while (expr) {
		if (expr->type == EXPR_CAST || expr->type == EXPR_FORCE_CAST ||
		    expr->type == EXPR_IMPLIED_CAST) {
			expr = expr->cast_expression;
		} else if (expr->type == EXPR_PREOP && expr->op == '(') {
			expr = expr->unop;
		} else if (expr->type == EXPR_BINOP &&
			   (expr->op == '+' || expr->op == '-')) {
			if (expr->right && expr->right->type == EXPR_SYMBOL)
				expr = expr->right;
			else
				expr = expr->left;
		} else {
			break;
		}
	}
	if (expr && expr->type == EXPR_SYMBOL &&
	    is_compound_literal_sym(expr->symbol))
		warning(expr->pos, "compound literal initializer not implemented");
	else if (expr_has_label(orig, 0))
		warning(orig->pos, "label address initializer not implemented");
}

static bool is_emitted_global_target(struct symbol *sym,
				     struct symbol **visiting, int depth)
{
	struct symbol *base;
	int i;

	if (is_rodata_string_sym(sym) || is_func_name_sym(sym))
		return true;
	if (is_static_compound_literal(sym))
		return is_emitted_compound_literal(sym, visiting, depth);
	if (!sym || !sym->ident || sym->string)
		return false;
	if (!sym->initializer) {
		struct symbol *def = find_tu_global_def(sym);

		if (sym->ctype.modifiers & MOD_EXTERN) {
			if (!def)
				return true;
			sym = def;
		} else if (def && def->initializer) {
			sym = def;
		}
	}
	if (!(sym->ctype.modifiers & MOD_TOPLEVEL)) {
		struct symbol_private *priv = sym->aux;

		if ((sym->ctype.modifiers & MOD_STATIC) &&
		    priv && priv->addr && priv->addr->sym_label)
			return true;
		for (i = 0; i < depth; i++) {
			if (visiting[i] == sym)
				return true;
		}
		return false;
	}
	base = sym->ctype.base_type;
	if (!base)
		return false;
	if (base->type == SYM_FN || base->type == SYM_ARRAY ||
	    base->type == SYM_STRUCT || base->type == SYM_UNION)
		return true;
	if (base->type != SYM_BASETYPE && base->type != SYM_PTR &&
	    base->type != SYM_ENUM && base->type != SYM_RESTRICT &&
	    base->type != SYM_FOULED)
		return false;
	if (!sym->initializer || resolve_scalar_init_expr(sym->initializer) ||
	    is_float_init_type(sym))
		return true;
	if (!is_sym_addr_init_type(sym))
		return false;
	for (i = 0; i < depth; i++) {
		if (visiting[i] == sym)
			return true;
	}
	if (depth >= 32)
		return false;
	visiting[depth] = sym;
	{
		struct symbol *target;
		unsigned long long uoff = 0;

		return resolve_global_sym_addr_u(sym->initializer, &target,
						 &uoff, visiting, depth + 1);
	}
}

static bool resolve_global_sym_addr_u(struct expression *expr,
				      struct symbol **out_sym,
				      unsigned long long *out_off,
				      struct symbol **visiting, int depth)
{
	while (expr) {
		if (expr->type == EXPR_CAST || expr->type == EXPR_FORCE_CAST ||
		    expr->type == EXPR_IMPLIED_CAST) {
			if (!is_addr_preserving_cast(expr->ctype))
				return false;
			expr = expr->cast_expression;
			continue;
		}
		if (expr->type == EXPR_PREOP && expr->op == '(') {
			expr = expr->unop;
			continue;
		}
		break;
	}
	if (!expr)
		return false;
	if (expr->type == EXPR_LABEL && expr->label_symbol &&
	    expr->label_symbol->stmt) {
		*out_sym = expr->label_symbol;
		*out_off = 0;
		return true;
	}
	if (expr->type == EXPR_SYMBOL && expr->symbol &&
	    is_emitted_global_target(expr->symbol, visiting, depth)) {
		*out_sym = expr->symbol;
		*out_off = 0;
		return true;
	}
	if (expr->type == EXPR_BINOP && (expr->op == '+' || expr->op == '-')) {
		long long rlo = 0;
		unsigned long long rhi = 0;

		if (eval_scalar_init_val(expr->right, &rlo, &rhi, 0) &&
		    resolve_global_sym_addr_u(expr->left, out_sym, out_off,
					      visiting, depth)) {
			unsigned long long off = (unsigned long long)rlo;
			*out_off = (expr->op == '+') ? (*out_off + off) : (*out_off - off);
			return true;
		}
	}
	if (expr->type == EXPR_BINOP && expr->op == '+') {
		long long llo = 0;
		unsigned long long lhi = 0;

		if (eval_scalar_init_val(expr->left, &llo, &lhi, 0) &&
		    resolve_global_sym_addr_u(expr->right, out_sym, out_off,
					      visiting, depth)) {
			*out_off += (unsigned long long)llo;
			return true;
		}
	}
	return false;
}

static bool resolve_global_sym_addr_sym(struct symbol *owner,
					struct expression *expr,
					struct symbol **out_sym,
					long long *out_off)
{
	struct symbol *visiting[32];
	unsigned long long uoff = 0;
	int depth = 0;

	if (owner)
		visiting[depth++] = owner;
	if (!resolve_global_sym_addr_u(expr, out_sym, &uoff, visiting, depth))
		return false;
	*out_off = (long long)(int)(unsigned int)uoff;
	return true;
}

/*
 * The static functions defined in the -include preamble are emitted for each
 * translation unit. Hence append the number of the translation unit to the
 * names of the labels of the second and later translation units.
 */
static void labelsym_name(char *buf, size_t size, struct symbol *sym)
{
	if (unit_nr < 2)
		snprintf(buf, size, ".LS%p", sym);
	else
		snprintf(buf, size, ".LS%p.%d", sym, unit_nr);
}

static int is_unit_symbol(struct symbol *sym)
{
	if (!sym->ident || sym->string)
		return 0;
	if (sym->ctype.base_type && sym->ctype.base_type->type == SYM_FN)
		return 1;
	if (!(sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)))
		return 0;
	if (!sym->initializer) {
		struct symbol *def = find_tu_global_def(sym);

		if (def && def->initializer)
			sym = def;
	}
	if (sym->initializer && !resolve_scalar_init_expr(sym->initializer)) {
		struct symbol *base = sym->ctype.base_type;
		struct symbol *target;
		long long off;

		if (is_float_init_type(sym))
			return 1;
		if (is_sym_addr_init_type(sym) &&
		    resolve_global_sym_addr_sym(sym, sym->initializer,
						&target, &off))
			return 1;
		if (base && (base->type == SYM_BASETYPE || base->type == SYM_PTR ||
			     base->type == SYM_ENUM || base->type == SYM_RESTRICT ||
			     base->type == SYM_FOULED))
			return 0;
	}
	return 1;
}

static void stor_sym_init(struct symbol *sym)
{
	struct storage *stor;
	struct symbol_private *priv;

	if (sym->aux)
		return;

	priv = xcalloc(1, sizeof(*priv) + sizeof(*stor));

	stor = (struct storage *) (priv + 1);

	priv->addr = stor;
	stor->type = STOR_SYM;
	stor->sym = sym;
	stor->ctype = sym;
	sym->aux = priv;
	add_ptr_list(&unit_syms, sym);
}

/*
 * Return the assembler operand name of @s. The caller must free the returned
 * string.
 */
static char *stor_op_name(struct storage *s)
{
	const char *pfx;

	if (!s)
		return xmalloc_printf("%s", "");

	pfx = s->flags & STOR_LABEL_VAL ? "$" : "";
	switch (s->type) {
	case STOR_PSEUDO:
		return xmalloc_printf("%s",
			pretty_offset((int) pseudo_offset(s) + s->byte_offset));
	case STOR_ARG:
		return xmalloc_printf("%s",
			pretty_offset((int) arg_offset(s) + s->byte_offset));
	case STOR_SYM: {
		char *name, *res;

		if (s->sym_label) {
			if (s->byte_offset)
				return xmalloc_printf("%s.L%d+%d", pfx,
						     s->sym_label,
						     s->byte_offset);
			return xmalloc_printf("%s.L%d", pfx, s->sym_label);
		}
		name = sym_asm_name(s->sym);
		if (s->byte_offset)
			res = xmalloc_printf("%s%s+%d", pfx, name,
					    s->byte_offset);
		else
			res = xmalloc_printf("%s%s", pfx, name);
		free(name);
		return res;
	}
	case STOR_REG:
		return xmalloc_printf("%s", s->reg->name);
	case STOR_VALUE:
		return xmalloc_printf("$%lld", s->value);
	case STOR_LABEL:
		return xmalloc_printf("%s.L%d", pfx, s->label);
	case STOR_LABELSYM: {
		char lbl[48];

		labelsym_name(lbl, sizeof(lbl), s->labelsym);
		return xmalloc_printf("%s%s", pfx, lbl);
	}
	}

	return xmalloc_printf("%s", "");
}

static struct atom *new_atom(enum atom_type type)
{
	struct atom *atom;

	atom = xcalloc(1, sizeof(*atom));	/* TODO: chunked alloc */

	atom->type = type;

	return atom;
}

static inline void push_cstring(struct function *f, struct string *str,
				int label, unsigned int wide_bytes)
{
	struct atom *atom;

	atom = new_atom(ATOM_CSTR);
	atom->string = str;
	atom->label = label;
	atom->wide_bytes = wide_bytes;

	add_ptr_list(&f->str_list, atom);	/* note: _not_ atom_list */
}

static inline void push_atom(struct function *f, struct atom *atom)
{
	add_ptr_list(&f->atom_list, atom);
}

static void push_text_atom(struct function *f, const char *text)
{
	struct atom *atom = new_atom(ATOM_TEXT);

	atom->text = strdup(text);
	atom->text_len = strlen(text);

	push_atom(f, atom);
}

static struct storage *new_storage(enum storage_type type)
{
	struct storage *stor;

	stor = xcalloc(1, sizeof(*stor));

	stor->type = type;
	if (current_func)
		add_ptr_list(&current_func->storage_list, stor);

	return stor;
}

static struct storage *stack_alloc(int n_bytes)
{
	struct function *f = current_func;
	struct storage *stor;

	assert(f != NULL);

	stor = new_storage(STOR_PSEUDO);
	stor->pseudo = f->pseudo_nr;
	stor->offset = f->stack_size; /* FIXME: stack req. natural align */
	stor->size = n_bytes;
	f->stack_size += n_bytes;
	f->pseudo_nr++;

	return stor;
}

static struct storage *new_labelsym(struct symbol *sym)
{
	struct storage *stor;

	stor = new_storage(STOR_LABELSYM);

	if (stor)
		stor->labelsym = sym;

	return stor;
}

static struct storage *new_val(long long value)
{
	struct storage *stor;

	stor = new_storage(STOR_VALUE);

	if (stor)
		stor->value = value;

	return stor;
}

static int new_label(void)
{
	static int label = 0;
	return ++label;
}

static void textbuf_push(struct textbuf **buf_p, const char *text)
{
	struct textbuf *tmp, *list = *buf_p;
	unsigned int text_len = strlen(text);
	unsigned int alloc_len = text_len + 1 + sizeof(*list);

	tmp = xcalloc(1, alloc_len);

	tmp->text = ((void *) tmp) + sizeof(*tmp);
	memcpy(tmp->text, text, text_len + 1);
	tmp->len = text_len;

	/* add to end of list */
	if (!list) {
		list = tmp;
		tmp->prev = tmp;
	} else {
		tmp->prev = list->prev;
		tmp->prev->next = tmp;
		list->prev = tmp;
	}
	tmp->next = list;

	*buf_p = list;
}

static void textbuf_emit(struct textbuf **buf_p)
{
	struct textbuf *tmp, *list = *buf_p;

	while (list) {
		tmp = list;
		if (tmp->next == tmp)
			list = NULL;
		else {
			tmp->prev->next = tmp->next;
			tmp->next->prev = tmp->prev;
			list = tmp->next;
		}

		fputs(tmp->text, stdout);

		free(tmp);
	}

	*buf_p = list;
}

static void insn(const char *insn, struct storage *op1, struct storage *op2,
		 const char *comment_in)
{
	struct function *f = current_func;
	struct atom *atom = new_atom(ATOM_INSN);

	assert(insn != NULL);

	strcpy(atom->insn, insn);
	if (comment_in && (*comment_in))
		strncpy(atom->comment, comment_in,
			sizeof(atom->comment) - 1);

	atom->op1 = op1;
	atom->op2 = op2;

	push_atom(f, atom);
}

static void emit_comment(const char *fmt, ...)
{
	struct function *f = current_func;
	va_list args;
	char *text, *buf;

	va_start(args, fmt);
	text = xmalloc_vprintf(fmt, args);
	va_end(args);
	buf = xmalloc_printf("\t# %s\n", text);
	free(text);
	push_text_atom(f, buf);
	free(buf);
}

static void flush_reg_cache(void)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(reg_info_table); i++) {
		if (reg_info_table[i].contains) {
			reg_info_table[i].contains->reg = NULL;
			reg_info_table[i].contains = NULL;
		}
	}
}

static void emit_label (int label, const char *comment)
{
	struct function *f = current_func;
	char s[64];

	flush_reg_cache();
	if (!comment)
		sprintf(s, ".L%d:\n", label);
	else
		sprintf(s, ".L%d:\t\t\t\t\t# %s\n", label, comment);

	push_text_atom(f, s);
}

static void emit_labelsym (struct symbol *sym, const char *comment)
{
	struct function *f = current_func;
	char name[48], s[128];

	flush_reg_cache();
	labelsym_name(name, sizeof(name), sym);
	if (!comment)
		snprintf(s, sizeof(s), "%s:\n", name);
	else
		snprintf(s, sizeof(s), "%s:\t\t\t\t# %s\n", name, comment);

	push_text_atom(f, s);
}

void set_multi_unit(bool multi)
{
	multi_unit = multi;
}

void emit_unit_begin(const char *basename)
{
	unit_nr++;
	printf("\t.file\t\"%s\"\n", basename);
}

void emit_unit_end(void)
{
	struct symbol *sym;

	emit_used_preamble_fns();
	textbuf_emit(&unit_post_text);
	current_section = NULL;
	printf("\t.ident\t\"sparse silly x86 backend (version %s)\"\n", sparse_version);

	FOR_EACH_PTR(unit_syms, sym) {
		free(sym->aux);
		sym->aux = NULL;
	} END_FOR_EACH_PTR(sym);
	free_ptr_list(&unit_syms);
	free_ptr_list(&unit_preamble_fns);
	free_ptr_list(&used_preamble_fns);
}

void emit_program_end(void)
{
	struct common_sym *c, *next;

	for (c = common_syms; c; c = next) {
		next = c->next;
		if (!c->defined && c->alignment)
			printf("\t.comm\t%s,%u,%lu\n", c->name, c->byte_size,
			       c->alignment);
		else if (!c->defined)
			printf("\t.comm\t%s,%u\n", c->name, c->byte_size);
		free(c->name);
		free(c);
	}
	common_syms = NULL;
	common_syms_tail = &common_syms;
}

/* conditionally switch sections */
static void emit_section(const char *s)
{
	if (s == current_section)
		return;
	if (current_section && (!strcmp(s, current_section)))
		return;

	printf("\t%s\n", s);
	current_section = s;
}

static void emit_insn_atom(struct function *f, struct atom *atom)
{
	char comment[128];
	char *s, *name1, *name2;

	if (atom->comment[0])
		snprintf(comment, sizeof(comment), "\t\t# %s", atom->comment);
	else
		comment[0] = 0;

	name1 = stor_op_name(atom->op1);
	name2 = stor_op_name(atom->op2);
	if (atom->op2)
		s = xmalloc_printf("\t%s\t%s, %s%s\n", atom->insn, name1,
				  name2, comment);
	else if (atom->op1)
		s = xmalloc_printf("\t%s\t%s%s%s\n", atom->insn, name1,
				  comment[0] ? "\t" : "", comment);
	else
		s = xmalloc_printf("\t%s\t%s%s\n", atom->insn,
				  comment[0] ? "\t\t" : "", comment);
	free(name1);
	free(name2);

	if (write(STDOUT_FILENO, s, strlen(s)) < 0)
		die("can't write to stdout");
	free(s);
}

static void emit_atom_list(struct function *f)
{
	struct atom *atom;

	FOR_EACH_PTR(f->atom_list, atom) {
		switch (atom->type) {
		case ATOM_TEXT: {
			if (write(STDOUT_FILENO, atom->text, atom->text_len) < 0)
				die("can't write to stdout");
			break;
		}
		case ATOM_INSN:
			emit_insn_atom(f, atom);
			break;
		case ATOM_CSTR:
			assert(0);
			break;
		}
	} END_FOR_EACH_PTR(atom);
}

static void emit_rodata_string_to(int label, struct string *str,
				  unsigned int wide_bytes, bool to_post);

static void emit_string_list(struct function *f)
{
	struct atom *atom;

	emit_section(".section\t.rodata");

	FOR_EACH_PTR(f->str_list, atom) {
		emit_rodata_string_to(atom->label, atom->string,
				      atom->wide_bytes, false);

		free(atom);
	} END_FOR_EACH_PTR(atom);
}

static void func_cleanup(struct function *f)
{
	struct storage *stor;
	struct symbol *sym;
	struct atom *atom;
	unsigned int i;

	flush_reg_cache();
	memset(regs_in_use, 0, sizeof(regs_in_use));

	FOR_EACH_PTR(f->atom_list, atom) {
		if ((atom->type == ATOM_TEXT) && (atom->text))
			free(atom->text);
		free(atom);
	} END_FOR_EACH_PTR(atom);

	FOR_EACH_PTR(f->storage_list, stor) {
		free(stor);
	} END_FOR_EACH_PTR(stor);

	FOR_EACH_PTR(f->sym_list, sym) {
		free(sym->aux);
		sym->aux = NULL;
	} END_FOR_EACH_PTR(sym);

	for (i = 0; i < f->argc; i++)
		f->argv[i]->aux = NULL;

	free_ptr_list(&f->str_list);
	free_ptr_list(&f->atom_list);
	free_ptr_list(&f->storage_list);
	free_ptr_list(&f->sym_list);
	free(f);
}

/* function prologue */
static void emit_func_pre(struct symbol *sym)
{
	struct function *f;
	struct symbol *arg;
	unsigned int i, argc = 0, alloc_len;
	unsigned char *mem;
	struct symbol_private *privbase;
	struct storage *storage_base;
	struct symbol *base_type = sym->ctype.base_type;

	bool has_sret = uses_sret_return(base_type->ctype.base_type);

	FOR_EACH_PTR(base_type->arguments, arg) {
		argc++;
	} END_FOR_EACH_PTR(arg);

	alloc_len =
		sizeof(*f) +
		(argc * sizeof(struct symbol *)) +
		(argc * sizeof(struct symbol_private)) +
		((argc + (has_sret ? 1 : 0)) * sizeof(struct storage));
	mem = xcalloc(1, alloc_len);

	f		=  (struct function *) mem;
	mem		+= sizeof(*f);
	f->argv		=  (struct symbol **) mem;
	mem		+= (argc * sizeof(struct symbol *));
	privbase	=  (struct symbol_private *) mem;
	mem		+= (argc * sizeof(struct symbol_private));
	storage_base	=  (struct storage *) mem;

	f->argc = argc;
	f->ret_target = new_label();
	f->has_sret = has_sret;

	i = 0;
	{
		unsigned int arg_ofs = 0;

		if (f->has_sret) {
			f->sret_storage = &storage_base[argc];
			f->sret_storage->type = STOR_ARG;
			f->sret_storage->idx = -1;
			f->sret_storage->arg_ofs = 0;
			f->sret_storage->ctype = &ptr_ctype;
			arg_ofs = 4;
		}

		FOR_EACH_PTR(base_type->arguments, arg) {
			struct symbol *slot_type = arg;
			unsigned int abytes;

			if (base_type->kr_args)
				slot_type = kr_promoted_param_type_abi(arg) ?: arg;
			if (slot_type->bit_size == 0)
				abytes = 0;
			else if (slot_type->bit_size > 0)
				abytes = (bits_to_bytes(slot_type->bit_size) + 3) & ~3U;
			else
				abytes = 4;
			f->argv[i] = arg;
			arg->aux = &privbase[i];
			storage_base[i].type = STOR_ARG;
			storage_base[i].idx = i;
			storage_base[i].arg_ofs = arg_ofs;
			storage_base[i].ctype = arg;
			privbase[i].addr = &storage_base[i];
			arg_ofs += abytes;
			i++;
		} END_FOR_EACH_PTR(arg);
	}

	assert(current_func == NULL);
	current_func = f;

	if (base_type->kr_args) {
		for (i = 0; i < f->argc; i++) {
			if (is_bool_underlying_type(f->argv[i])) {
				struct storage *arg_stor = &storage_base[i];
				struct storage *reg_res = get_reg(&regclass_32_8);
				struct storage *reg_val = get_reg(&regclass_32);

				emit_move(new_val(0), reg_res, &uint_ctype, NULL);
				emit_move(arg_stor, reg_val, &int_ctype, NULL);
				insn("testl", reg_val, reg_val, NULL);
				insn("setnz", byte_reg(reg_res), NULL, NULL);
				clear_reg_cache(reg_res->reg);
				emit_move(reg_res, arg_stor, &int_ctype, NULL);
				put_reg(reg_val);
				put_reg(reg_res);
			}
		}
		flush_reg_cache();
	}
}

/* function epilogue */
static void emit_func_post(struct symbol *sym)
{
	char *name = sym_asm_name(sym);
	struct function *f = current_func;
	int stack_size = f->stack_size;

	if (f->str_list)
		emit_string_list(f);

	/* function prologue */
	emit_section(".text");
	if ((sym->ctype.modifiers & MOD_STATIC) == 0)
		printf(".globl %s\n", name);
	printf("\t.type\t%s, @function\n", name);
	printf("%s:\n", name);

	if (stack_size) {
		char pseudo_const[16];

		sprintf(pseudo_const, "$%d", stack_size);
		printf("\tsubl\t%s, %%esp\n", pseudo_const);
	}

	/* function epilogue */

	/* jump target for 'return' statements */
	emit_label(f->ret_target, NULL);

	if (f->has_sret)
		emit_move(f->sret_storage, REG_EAX, &ptr_ctype, "sret pointer");

	if (stack_size) {
		struct storage *val;

		val = new_storage(STOR_VALUE);
		val->value = (long long) (stack_size);

		insn("addl", val, REG_ESP, NULL);
	}

	if (f->has_sret)
		insn("ret", new_val(4), NULL, NULL);
	else
		insn("ret", NULL, NULL, NULL);

	/* output everything to stdout */
	fflush(stdout);		/* paranoia; needed? */
	emit_atom_list(f);

	/* function footer */
	printf("\t.size\t%s, .-%s\n", name, name);
	free(name);

	func_cleanup(f);
	current_func = NULL;
}

static struct common_sym *find_common_sym(const char *name)
{
	struct common_sym *c;

	for (c = common_syms; c; c = c->next)
		if (strcmp(c->name, name) == 0)
			return c;
	c = xcalloc(1, sizeof(*c));
	c->name = strdup(name);
	if (!c->name)
		die("OOM in find_common_sym");
	*common_syms_tail = c;
	common_syms_tail = &c->next;
	return c;
}

/* emit object (a.k.a. variable, a.k.a. data) prologue */
static void emit_object_pre(const char *name, unsigned long modifiers,
			    unsigned long alignment, unsigned int byte_size)
{
	if ((modifiers & MOD_STATIC) == 0) {
		find_common_sym(name)->defined = true;
		printf(".globl %s\n", name);
	}
	emit_section(".data");
	if (alignment)
		printf("\t.align %lu\n", alignment);
	printf("\t.type\t%s, @object\n", name);
	printf("\t.size\t%s, %u\n", name, byte_size);
	printf("%s:\n", name);
}

static void emit_data_str(bool to_post, const char *s)
{
	if (to_post)
		textbuf_push(&unit_post_text, s);
	else
		fputs(s, stdout);
}

static void emit_rodata_string_to(int label, struct string *str,
				  unsigned int wide_bytes, bool to_post)
{
	char buf[128];

	if (wide_bytes) {
		const char *dir = wide_bytes == 2 ? ".short" : ".long";
		unsigned int i;

		snprintf(buf, sizeof(buf), "\t.align %u\n.L%d:\n",
			 wide_bytes, label);
		emit_data_str(to_post, buf);
		for (i = 0; i < str->length; i++) {
			snprintf(buf, sizeof(buf), "\t%s\t%u\n", dir,
				 (unsigned char)str->data[i]);
			emit_data_str(to_post, buf);
		}
		return;
	}
	/* FIXME: escape " in string */
	snprintf(buf, sizeof(buf), ".L%d:\n\t.string\t", label);
	emit_data_str(to_post, buf);
	emit_data_str(to_post, show_string(str));
	emit_data_str(to_post, "\n");
}

static char *addr_target_label(struct symbol *target)
{
	struct symbol_private *tpriv = target->aux;

	if (target->namespace == NS_LABEL) {
		char buf[64];

		labelsym_name(buf, sizeof(buf), target);
		return xmalloc_printf("%s", buf);
	}
	if (tpriv && tpriv->addr && tpriv->addr->sym_label)
		return xmalloc_printf(".L%d", tpriv->addr->sym_label);
	return sym_asm_name(target);
}

static void emit_addr_reloc(bool to_post, struct symbol *target, long long off)
{
	char obuf[32];
	char *tname = addr_target_label(target);

	emit_data_str(to_post, "\t.long\t");
	emit_data_str(to_post, tname);
	free(tname);
	if (off)
		snprintf(obuf, sizeof(obuf), "%+lld\n", off);
	else
		snprintf(obuf, sizeof(obuf), "\n");
	emit_data_str(to_post, obuf);
}

/* emit value (only) for an initializer scalar */
static void emit_scalar_to(struct expression *expr, unsigned int bit_size,
			   struct symbol *target_type, bool to_post)
{
	const char *type;
	char buf[96];
	long long ll = 0;
	unsigned long long v_hi = 0;
	bool ok = eval_scalar_init_val(expr, &ll, &v_hi, 0);

	assert(ok);
	if (target_type)
		apply_scalar_cast_step(target_type, &ll, &v_hi);

	if ((int)bit_size <= 0)
		return;

	if (ll == 0 && v_hi == 0) {
		snprintf(buf, sizeof(buf), "\t.zero\t%u\n", bits_to_bytes(bit_size));
		emit_data_str(to_post, buf);
		return;
	}

	switch (bit_size) {
	case 1 ... 8:	type = "byte";	ll = (char) ll; break;
	case 16:	type = "value";	ll = (short) ll; break;
	case 32:	type = "long";	ll = (int) ll; break;
	case 64:	type = "quad";	break;
	case 96:
		snprintf(buf, sizeof(buf), "\t.quad\t%lld\n\t.long\t%d\n",
			 ll, (int)v_hi);
		emit_data_str(to_post, buf);
		return;
	case 128:
		snprintf(buf, sizeof(buf), "\t.quad\t%lld\n\t.quad\t%lld\n",
			 ll, (long long)v_hi);
		emit_data_str(to_post, buf);
		return;
	default:
		warning(expr->pos, "unsupported scalar bit size %u", bit_size);
		snprintf(buf, sizeof(buf), "\t.zero\t%u\n", bits_to_bytes(bit_size));
		emit_data_str(to_post, buf);
		return;
	}

	snprintf(buf, sizeof(buf), "\t.%s\t%lld\n", type, ll);
	emit_data_str(to_post, buf);
}

static void emit_scalar(struct expression *expr, unsigned int bit_size,
			struct symbol *target_type)
{
	emit_scalar_to(expr, bit_size, target_type, false);
}

/*
 * The output of all translation units of a compile invocation is written
 * to a single assembler file and the assembler keeps the size of the first
 * .comm directive for a symbol and rejects a .comm directive for a symbol
 * that has already been defined. Hence, like a linker for common symbols,
 * merge the tentative definitions of an object with external linkage of
 * all translation units and only emit these from emit_program_end() if no
 * translation unit defines the object.
 */
static void emit_global_noinit(const char *name, unsigned long modifiers,
			       unsigned long alignment, unsigned int byte_size)
{
	struct common_sym *c;
	char *s;

	if (!(modifiers & MOD_STATIC)) {
		c = find_common_sym(name);
		if (byte_size > c->byte_size)
			c->byte_size = byte_size;
		if (alignment > c->alignment)
			c->alignment = alignment;
		return;
	}
	s = xmalloc_printf("\t.local\t%s\n", name);
	textbuf_push(&unit_post_text, s);
	free(s);
	if (alignment)
		s = xmalloc_printf("\t.comm\t%s,%u,%lu\n", name, byte_size,
				  alignment);
	else
		s = xmalloc_printf("\t.comm\t%s,%u\n", name, byte_size);
	textbuf_push(&unit_post_text, s);
	free(s);
}

static int emit_unit_rodata_string(struct symbol *sym)
{
	struct symbol_private *priv;
	struct string *str;
	unsigned int wide_bytes = 0;
	int label;

	if (sym->aux) {
		priv = sym->aux;
		if (priv->addr && priv->addr->sym_label)
			return priv->addr->sym_label;
	}

	label = new_label();
	stor_sym_init(sym);
	priv = sym->aux;
	priv->addr->sym_label = label;

	str = sym->initializer->string;
	if (sym->initializer->wide)
		wide_bytes = wide_string_elem_bytes(sym) ?: 4;
	textbuf_push(&unit_post_text, "\t.section\t.rodata\n");
	emit_rodata_string_to(label, str, wide_bytes, true);
	return label;
}

static void emit_static_compound_literal(struct symbol *sym);
static int share_tu_static_cl_label(struct symbol *sym);

struct static_scalar_val {
	bool is_addr;
	bool is_float;
	struct symbol *target;
	long long addr_off;
	long long ll;
	unsigned long long v_hi;
	unsigned long long f_hi;
	unsigned long long f_lo;
};

static int decode_local_static_scalar(struct symbol *sym,
				      struct static_scalar_val *val,
				      bool warn_unsupported)
{
	memset(val, 0, sizeof(*val));
	if (!sym->initializer)
		return 1;
	if (is_float_init_type(sym)) {
		if (!eval_float_init_b128(sym->initializer,
					  &val->f_hi, &val->f_lo, 0))
			return 0;
		val->is_float = true;
		return 1;
	}
	if (is_sym_addr_init_type(sym) &&
	    resolve_global_sym_addr_sym(sym, sym->initializer,
					&val->target, &val->addr_off)) {
		val->is_addr = true;
		return 1;
	}
	if (eval_scalar_init_val(sym->initializer, &val->ll, &val->v_hi, 0)) {
		apply_scalar_cast_step(sym, &val->ll, &val->v_hi);
		return 1;
	}
	if (warn_unsupported && !sym->aux)
		warn_unsupported_static_init(sym->initializer);
	return 0;
}

static int emit_local_static_scalar(struct symbol *sym)
{
	struct symbol *base;
	struct symbol_private *priv;
	struct static_scalar_val val;
	char lbl[32], buf[256];
	unsigned int byte_size;
	int label;

	if (!sym || sym->string)
		return 0;
	if (!is_compound_literal_sym(sym) &&
	    (!sym->ident || !(sym->ctype.modifiers & MOD_STATIC) ||
	     (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN))))
		return 0;
	base = sym->ctype.base_type;
	if (!base || (base->type != SYM_BASETYPE && base->type != SYM_ENUM &&
		      base->type != SYM_RESTRICT && base->type != SYM_FOULED &&
		      base->type != SYM_PTR))
		return 0;
	if (!is_static_scalar_size(sym->bit_size))
		return 0;
	if (!decode_local_static_scalar(sym, &val, true))
		return 0;
	if (sym->aux)
		return 1;
	if (share_tu_static_cl_label(sym))
		return 1;

	byte_size = bits_to_bytes(sym->bit_size);
	label = new_label();
	snprintf(lbl, sizeof(lbl), ".L%d", label);
	stor_sym_init(sym);
	priv = sym->aux;
	priv->addr->sym_label = label;

	if (!sym->initializer) {
		emit_global_noinit(lbl, MOD_STATIC, sym->ctype.alignment,
				   byte_size);
		return 1;
	}

	if (val.is_addr && (is_rodata_string_sym(val.target) ||
			    is_func_name_sym(val.target)))
		emit_unit_rodata_string(val.target);
	else if (val.is_addr && is_static_compound_literal(val.target))
		emit_static_compound_literal(val.target);

	textbuf_push(&unit_post_text, "\t.data\n");
	if (sym->ctype.alignment) {
		snprintf(buf, sizeof(buf), "\t.align %lu\n",
			 sym->ctype.alignment);
		textbuf_push(&unit_post_text, buf);
	}
	snprintf(buf, sizeof(buf), "\t.type\t%s, @object\n\t.size\t%s, %u\n%s:\n",
		 lbl, lbl, byte_size, lbl);
	textbuf_push(&unit_post_text, buf);

	if (val.is_float) {
		emit_float_to(sym->initializer, sym, true);
		return 1;
	}
	if (val.is_addr) {
		emit_addr_reloc(true, val.target, val.addr_off);
		return 1;
	}
	if (val.ll == 0 && val.v_hi == 0) {
		snprintf(buf, sizeof(buf), "\t.zero\t%u\n", byte_size);
	} else if (sym->bit_size == 96) {
		snprintf(buf, sizeof(buf), "\t.quad\t%lld\n\t.long\t%d\n",
			 val.ll, (int)val.v_hi);
	} else if (sym->bit_size == 128) {
		snprintf(buf, sizeof(buf), "\t.quad\t%lld\n\t.quad\t%lld\n",
			 val.ll, (long long)val.v_hi);
	} else {
		const char *dir = NULL;

		switch (sym->bit_size) {
		case 1 ... 8: dir = "byte";  val.ll = (char) val.ll; break;
		case 16:      dir = "value"; val.ll = (short) val.ll; break;
		case 32:      dir = "long";  val.ll = (int) val.ll; break;
		case 64:      dir = "quad";  break;
		}
		snprintf(buf, sizeof(buf), "\t.%s\t%lld\n", dir, val.ll);
	}
	textbuf_push(&unit_post_text, buf);
	return 1;
}

/*
 * Return the innermost element type of the array type @type. The entries of
 * an initializer for a multi-dimensional array such as 'int a[2][3]' address
 * leaf elements, so compute and emit spans per leaf element instead of per
 * row.
 */
static struct symbol *array_leaf_elem_type(struct symbol *type)
{
	struct symbol *elem = type->ctype.base_type;

	for (;;) {
		struct symbol *t = elem;

		if (t && t->type == SYM_NODE)
			t = t->ctype.base_type;
		if (!t || t->type != SYM_ARRAY)
			return elem;
		elem = t->ctype.base_type;
	}
}

struct array_span {
	unsigned int start;
	unsigned int end;
	struct expression *expr;
	struct symbol *addr_sym;
	long long addr_off;
	/* type and size of the scalar elements of this span */
	struct symbol *type;
	unsigned int bytes;
	/* string literal initializing a row of characters at str_base */
	struct string *str;
	unsigned int str_base;
	unsigned int str_elem_bytes;
	/* bytes of struct array_init.bf_data holding bit-field members */
	bool bf;
};

static void array_spans_push(struct array_span **spans, unsigned int *nr,
			     unsigned int *cap, const struct array_span *s,
			     unsigned int start, unsigned int end)
{
	if (*nr >= *cap) {
		unsigned int new_cap = *cap ? *cap * 2 : 16;
		struct array_span *buf = realloc(*spans, new_cap * sizeof(*buf));

		if (!buf)
			die("OOM in emit_array");
		*spans = buf;
		*cap = new_cap;
	}
	(*spans)[*nr] = *s;
	(*spans)[*nr].start = start;
	(*spans)[*nr].end = end;
	(*nr)++;
}

/* Return the distance in bytes between the elements of designator @pos. */
static unsigned int array_pos_stride(struct expression *pos,
				     unsigned int elem_bytes)
{
	if (pos->ctype && pos->ctype->bit_size > 0)
		return bits_to_bytes(pos->ctype->bit_size);
	return elem_bytes;
}

/*
 * Insert span @add in specification order, splitting or replacing the parts
 * of earlier spans that it overlaps.
 */
static void array_spans_apply(struct array_span **spans, unsigned int *nr,
			      unsigned int *cap, const struct array_span *add)
{
	struct array_span *next = NULL;
	unsigned int next_nr = 0, next_cap = 0;
	unsigned int lo = add->start, hi = add->end;
	unsigned int i;
	bool inserted = false;

	for (i = 0; i < *nr; i++) {
		struct array_span s = (*spans)[i];

		if (s.end <= lo) {
			array_spans_push(&next, &next_nr, &next_cap, &s,
					 s.start, s.end);
			continue;
		}
		if (s.start >= hi) {
			if (!inserted) {
				array_spans_push(&next, &next_nr, &next_cap,
						 add, lo, hi);
				inserted = true;
			}
			array_spans_push(&next, &next_nr, &next_cap, &s,
					 s.start, s.end);
			continue;
		}
		if (s.start < lo)
			array_spans_push(&next, &next_nr, &next_cap, &s,
					 s.start, lo);
		if (!inserted) {
			array_spans_push(&next, &next_nr, &next_cap, add,
					 lo, hi);
			inserted = true;
		}
		if (s.end > hi)
			array_spans_push(&next, &next_nr, &next_cap, &s,
					 hi, s.end);
	}
	if (!inserted)
		array_spans_push(&next, &next_nr, &next_cap, add, lo, hi);

	free(*spans);
	*spans = next;
	*nr = next_nr;
	*cap = next_cap;
}

/*
 * Remove or clip the parts of earlier spans that overlap [@lo, @hi), so
 * that the cleared range is emitted as zeroes unless overwritten later.
 */
static void array_spans_clear(struct array_span **spans, unsigned int *nr,
			      unsigned int *cap, unsigned int lo,
			      unsigned int hi)
{
	struct array_span *next = NULL;
	unsigned int next_nr = 0, next_cap = 0;
	unsigned int i;

	if (lo >= hi || !*nr)
		return;
	for (i = 0; i < *nr; i++) {
		struct array_span s = (*spans)[i];

		if (s.end <= lo || s.start >= hi) {
			array_spans_push(&next, &next_nr, &next_cap, &s,
					 s.start, s.end);
			continue;
		}
		if (s.start < lo)
			array_spans_push(&next, &next_nr, &next_cap, &s,
					 s.start, lo);
		if (s.end > hi)
			array_spans_push(&next, &next_nr, &next_cap, &s,
					 hi, s.end);
	}
	free(*spans);
	*spans = next;
	*nr = next_nr;
	*cap = next_cap;
}

/* The member of a union of a static object that was initialized last. */
struct array_init_union {
	unsigned int off;
	struct symbol *union_type;
	struct symbol *member;
	unsigned int depth;
};

struct array_init {
	struct symbol *sym;
	struct array_span *spans;
	unsigned int nr;
	unsigned int cap;
	struct array_init_union *unions;
	unsigned int nr_unions;
	unsigned int cap_unions;
	struct symbol *elem_type;
	unsigned int elem_bytes;
	unsigned int total_bytes;
	bool allow_addr;
	bool warned_flex;
	/* offset of the flexible array member of a structure, if any */
	unsigned int flex_off;
	unsigned int flex_elem_bytes;
	/* end of the initialized elements of the flexible array member */
	unsigned int flex_end;
	/* packed bytes of the bit-field members initialized so far */
	unsigned char *bf_data;
	unsigned int bf_size;
};

/*
 * Clamp @span to the array size, except for the elements of the flexible
 * array member of a structure object (GNU extension), which extend the
 * object instead. gcc rejects initializers of flexible array members of
 * nested structures, so warn about these instead of extending the object.
 */
static void array_init_clamp(struct array_init *ai, struct array_span *span)
{
	if (ai->flex_elem_bytes) {
		if (span->end > ai->flex_end && span->end > ai->flex_off)
			ai->flex_end = span->end;
		return;
	}
	if (ai->total_bytes && span->end > ai->total_bytes) {
		if (is_agg_ctype(ai->sym->ctype.base_type) && span->expr &&
		    !ai->warned_flex) {
			warning(span->expr->pos,
				"nested flexible array member initializer not supported");
			ai->warned_flex = true;
		}
		span->end = ai->total_bytes;
	}
}

/* Clamp @span and add it to @ai. */
static void array_init_add(struct array_init *ai, struct array_span *span)
{
	array_init_clamp(ai, span);
	if (span->start >= span->end)
		return;
	/*
	 * Discard the bit-field bits overwritten by another member of a union
	 * such that a later bit-field initializer that shares a byte with
	 * that member does not resurrect them.
	 */
	if (!span->bf && span->start < ai->bf_size)
		memset(ai->bf_data + span->start, 0,
		       (span->end < ai->bf_size ? span->end : ai->bf_size) -
		       span->start);
	array_spans_apply(&ai->spans, &ai->nr, &ai->cap, span);
}

/*
 * Store the value @val of the bit-field member @type of @cnt elements that
 * are @stride bytes apart and that start at byte offset @lo in the packed
 * bit-field bytes of @ai, and add spans that emit the bytes that the
 * bit-field occupies. The bit-field members that share a byte with it are
 * kept since they are stored in the same buffer.
 */
static void array_init_add_bitfield(struct array_init *ai,
				    struct expression *val,
				    struct symbol *type, unsigned int lo,
				    unsigned int cnt, unsigned int stride)
{
	struct array_span span = { .expr = val, .type = type, .bytes = 1,
				   .bf = true };
	unsigned int width = type->bit_size, i, b;
	unsigned long long hi = 0, lo_bits;
	long long ll = 0;

	if (!eval_scalar_init_val(val, &ll, &hi, 0)) {
		warn_unsupported_static_init(val);
		return;
	}
	apply_scalar_cast_step(type, &ll, &hi);
	lo_bits = ll;
	for (i = 0; i < cnt; i++) {
		unsigned long pos = bytes_to_bits(lo + i * stride) +
				    type->bit_offset;

		span.start = pos / 8;
		span.end = bits_to_bytes(pos + width);
		array_init_clamp(ai, &span);
		if (span.start >= span.end)
			continue;
		if (span.end > ai->bf_size) {
			unsigned char *buf = realloc(ai->bf_data, span.end);

			if (!buf)
				die("OOM in emit_array");
			memset(buf + ai->bf_size, 0, span.end - ai->bf_size);
			ai->bf_data = buf;
			ai->bf_size = span.end;
		}
		for (b = 0; b < width && pos + b < bytes_to_bits(span.end);
		     b++) {
			unsigned long long word = b < 64 ? lo_bits : hi;
			unsigned int shift = b < 64 ? b : b < 128 ? b - 64 : 63;
			unsigned char mask = 1 << ((pos + b) % 8);
			unsigned char *p = &ai->bf_data[(pos + b) / 8];

			if ((word >> shift) & 1)
				*p |= mask;
			else
				*p &= ~mask;
		}
		array_spans_apply(&ai->spans, &ai->nr, &ai->cap, &span);
	}
}

/* Return the string literal of a character array initializer, if any. */
static struct string *array_init_string(struct expression *expr)
{
	if (expr->type == EXPR_PREOP && expr->op == '*' && expr->unop)
		expr = expr->unop;
	if (expr->type == EXPR_SYMBOL && expr->symbol &&
	    expr->symbol->initializer)
		expr = expr->symbol->initializer;
	return expr->type == EXPR_STRING ? expr->string : NULL;
}

/* Clear spans and bit-field bytes in [@start, @end). */
static void array_init_clear(struct array_init *ai, unsigned int start,
			     unsigned int end)
{
	if (start >= end)
		return;
	if (start < ai->bf_size)
		memset(ai->bf_data + start, 0,
		       (end < ai->bf_size ? end : ai->bf_size) - start);
	array_spans_clear(&ai->spans, &ai->nr, &ai->cap, start, end);
}

/*
 * Drop active union records at nesting depth >= @min_depth that lie inside
 * [@start, @end).
 */
static void array_init_drop_unions(struct array_init *ai, unsigned int start,
				   unsigned int end, unsigned int min_depth)
{
	unsigned int i, out = 0;

	for (i = 0; i < ai->nr_unions; i++) {
		struct array_init_union *u = &ai->unions[i];
		unsigned int u_bytes = bits_to_bytes(u->union_type->bit_size);

		if (u->depth >= min_depth && u->off >= start &&
		    u->off + u_bytes <= end)
			continue;
		ai->unions[out++] = *u;
	}
	ai->nr_unions = out;
}

/*
 * Track the union members that the designators of an initializer entry
 * select. If an entry selects another member of a union than an earlier
 * entry, clear the union bytes so that no stale bytes of the earlier member
 * remain, and drop records of nested unions within it. Return the nesting
 * depth below @steps.
 */
static unsigned int array_init_union_steps(struct array_init *ai,
					   unsigned int off,
					   const struct init_union_step *steps,
					   unsigned int depth)
{
	const struct init_union_step *step;

	for (step = steps; step; step = step->next) {
		unsigned int u_off = off + step->offset;
		unsigned int u_bytes, i;
		struct array_init_union *u;

		if (!step->union_type || step->union_type->bit_size <= 0)
			continue;
		u_bytes = bits_to_bytes(step->union_type->bit_size);
		for (i = 0; i < ai->nr_unions; i++) {
			u = &ai->unions[i];
			if (u->off == u_off &&
			    u->union_type == step->union_type)
				break;
		}
		if (i == ai->nr_unions) {
			if (ai->nr_unions >= ai->cap_unions) {
				unsigned int cap = ai->cap_unions ?
						   ai->cap_unions * 2 : 8;

				u = realloc(ai->unions, cap * sizeof(*u));
				if (!u)
					die("OOM in emit_array");
				ai->unions = u;
				ai->cap_unions = cap;
			}
			u = &ai->unions[ai->nr_unions++];
			u->off = u_off;
			u->union_type = step->union_type;
			u->member = step->member;
			u->depth = depth;
		} else if (ai->unions[i].member != step->member) {
			ai->unions[i].member = step->member;
			ai->unions[i].depth = depth;
			array_init_clear(ai, u_off, u_off + u_bytes);
			array_init_drop_unions(ai, u_off, u_off + u_bytes,
					       depth + 1);
		}
		depth++;
	}
	return depth;
}

static struct expression *compound_literal_init(struct expression *expr);

/*
 * Add the spans for the initializer value @val of @cnt elements of type @type
 * that are @stride bytes apart and that start at byte offset @lo. Recurse
 * into nested designators, which expand_pos_expression() keeps for
 * designated ranges of rows such as '[0 ... 1][2] = 5', and into nested
 * initializer lists, and let a string literal initialize a whole row of
 * characters. The entries of a nested initializer list carry offsets relative
 * to @lo: expand_pos_expression() has shifted the entries of flattened lists
 * and the entries of a list below a repeated designator are relative to the
 * designated sub-object.
 */
static void array_init_add_value(struct array_init *ai, struct expression *val,
				 struct symbol *type, unsigned int lo,
				 unsigned int cnt, unsigned int stride,
				 unsigned int depth, bool zero_nested)
{
	struct array_span span = { .expr = val };
	struct symbol *leaf = ai->elem_type;
	unsigned int bytes = ai->elem_bytes;
	bool allow_addr = ai->allow_addr;
	unsigned int i;

	if (!val)
		return;
	if (val->type == EXPR_POS) {
		struct expression *sub = val->init_expr;

		for (i = 0; i < cnt; i++) {
			unsigned int base = lo + i * stride;
			unsigned int inner_depth =
				array_init_union_steps(ai, base,
						       val->pos_union_steps,
						       depth);

			array_init_add_value(ai, sub, val->ctype,
					     base + val->init_offset,
					     val->init_nr ? val->init_nr : 1,
					     array_pos_stride(val,
							      ai->elem_bytes),
					     inner_depth, zero_nested);
		}
		return;
	}
	if (is_agg_ctype(type ? type : leaf))
		val = compound_literal_init(val);
	if (val->type == EXPR_INITIALIZER) {
		struct expression *entry;

		for (i = 0; i < cnt; i++) {
			unsigned int base = lo + i * stride;
			unsigned int inner_depth =
				array_init_union_steps(ai, base,
						       val->init_union_steps,
						       depth);
			bool sub_seen = false;

			if (val->ctype && val->ctype->bit_size < 0 &&
			    ai->flex_elem_bytes &&
			    base + val->init_base_offset == ai->flex_off &&
			    ai->flex_end > ai->flex_off &&
			    !ptr_list_empty((struct ptr_list *)val->expr_list)) {
				array_init_clear(ai, ai->flex_off, ai->flex_end);
				array_init_drop_unions(ai, ai->flex_off,
						       ai->flex_end,
						       inner_depth);
				ai->flex_end = ai->flex_off;
			} else if (val->ctype && val->ctype->bit_size > 0) {
				unsigned int z_start = base +
						       val->init_base_offset;
				unsigned int z_end = z_start +
					bits_to_bytes(val->ctype->bit_size);

				if (zero_nested ||
				    (ai->flex_elem_bytes &&
				     z_start >= ai->flex_off &&
				     z_start < ai->flex_end)) {
					array_init_clear(ai, z_start, z_end);
					array_init_drop_unions(ai, z_start,
							       z_end,
							       inner_depth);
				}
			}
			FOR_EACH_PTR(val->expr_list, entry) {
				array_init_add_value(ai, entry, NULL, base, 1,
						     0, inner_depth,
						     val->init_unsorted &&
						     sub_seen);
				sub_seen = true;
			} END_FOR_EACH_PTR(entry);
		}
		return;
	}
	if (type && is_array_type(type)) {
		struct symbol *chr = array_leaf_elem_type(type);

		span.str = array_init_string(val);
		if (!span.str || !chr || chr->bit_size <= 0)
			return;
		span.str_elem_bytes = bits_to_bytes(chr->bit_size);
		if (type->bit_size < 0) {
			if (ai->flex_elem_bytes && lo == ai->flex_off &&
			    ai->flex_end > ai->flex_off) {
				array_init_clear(ai, ai->flex_off, ai->flex_end);
				array_init_drop_unions(ai, ai->flex_off,
						       ai->flex_end, depth);
				ai->flex_end = ai->flex_off;
			}
			stride = span.str->length * span.str_elem_bytes;
		}
		for (i = 0; i < cnt; i++) {
			span.start = span.str_base = lo + i * stride;
			span.end = span.start + stride;
			array_init_add(ai, &span);
		}
		return;
	}
	/*
	 * The leaves of an array of structures or unions are the members,
	 * whose type is the type of the designator that selects them.
	 */
	if (is_agg_ctype(leaf)) {
		if (!type || is_agg_ctype(type)) {
			warning(val->pos,
				"unsupported structure initializer");
			return;
		}
		if (is_bitfield_type(type)) {
			if (type->bit_size > 0)
				array_init_add_bitfield(ai, val, type, lo,
							cnt, stride);
			return;
		}
		if (type->bit_size <= 0)
			return;
		leaf = type;
		bytes = bits_to_bytes(type->bit_size);
		allow_addr = type->bit_size == bits_in_pointer &&
			     is_addr_preserving_cast(type);
	}
	span.type = leaf;
	span.bytes = bytes;
	if (is_float_init_type(leaf)) {
		long double v;

		if (!eval_float_init_val(val, &v, 0)) {
			warning(val->pos,
				"unsupported floating-point initializer");
			return;
		}
	} else if (!resolve_scalar_init_expr(val) &&
	    (!allow_addr ||
	     !resolve_global_sym_addr_sym(ai->sym, val, &span.addr_sym,
					  &span.addr_off))) {
		warn_unsupported_static_init(val);
		return;
	}
	if (stride == bytes) {
		span.start = lo;
		span.end = lo + cnt * bytes;
		array_init_add(ai, &span);
		return;
	}
	for (i = 0; i < cnt; i++) {
		span.start = lo + i * stride;
		span.end = span.start + bytes;
		array_init_add(ai, &span);
	}
}

/*
 * Emit the characters of the string literal span @s and return the number
 * of bytes emitted.
 */
static unsigned int emit_array_string_span(const struct array_span *s,
					   bool to_post)
{
	unsigned int elem_bytes = s->str_elem_bytes;
	const char *dir = elem_bytes == 1 ? ".byte" :
			  elem_bytes == 2 ? ".short" : ".long";
	struct string *str = s->str;
	unsigned int off = s->start;
	char buf[64];

	if (elem_bytes == 1 && off == s->str_base &&
	    s->end - off >= (unsigned int)str->length) {
		emit_data_str(to_post, "\t.string\t");
		emit_data_str(to_post, show_string(str));
		emit_data_str(to_post, "\n");
		off += str->length;
	}
	for (; off + elem_bytes <= s->end; off += elem_bytes) {
		unsigned int idx = (off - s->str_base) / elem_bytes;

		if (idx >= (unsigned int)str->length) {
			unsigned int rest = (s->end - off) / elem_bytes *
					    elem_bytes;

			snprintf(buf, sizeof(buf), "\t.zero\t%u\n", rest);
			emit_data_str(to_post, buf);
			off += rest;
			break;
		}
		snprintf(buf, sizeof(buf), "\t%s\t%u\n", dir,
			 (unsigned char)str->data[idx]);
		emit_data_str(to_post, buf);
	}
	return off - s->start;
}

static void emit_array_object_header(struct symbol *sym, bool to_post,
				     const char *name, unsigned int total_bytes)
{
	if (!to_post) {
		emit_object_pre(name, sym->ctype.modifiers,
				sym->ctype.alignment, total_bytes);
		return;
	}

	{
		char buf[128];

		textbuf_push(&unit_post_text, "\t.data\n");
		if (sym->ctype.alignment) {
			snprintf(buf, sizeof(buf), "\t.align %lu\n",
				 sym->ctype.alignment);
			textbuf_push(&unit_post_text, buf);
		}
		snprintf(buf, sizeof(buf),
			 "\t.type\t%s, @object\n\t.size\t%s, %u\n%s:\n",
			 name, name, total_bytes, name);
		textbuf_push(&unit_post_text, buf);
	}
}

/*
 * Return the initializer list of the compound literal that initializes a
 * structure or union object, e.g. 'struct s g = (struct s){ 1, 2 };', or
 * @expr itself otherwise. A compound literal in a function body has
 * automatic storage duration, but its initializer list still describes the
 * value of the function-local static object that it initializes, e.g.
 * 'static struct s c = (struct s){ 1, 2 };', so accept it too.
 */
static struct expression *compound_literal_init(struct expression *expr)
{
	struct expression *e = expr;
	struct symbol *lit;

	if (e->type == EXPR_PREOP && e->op == '*' && e->unop)
		e = e->unop;
	if (e->type != EXPR_SYMBOL)
		return expr;
	lit = e->symbol;
	if (!lit || lit->ident || lit->string || !lit->initializer ||
	    !is_agg_ctype(lit) || lit->initializer->type != EXPR_INITIALIZER)
		return expr;
	return lit->initializer;
}

/*
 * Set the offset and the element size of the flexible array member of the
 * structure type @type in @ai, if any.
 */
static void array_init_flex(struct array_init *ai, struct symbol *type)
{
	struct symbol *member, *last = NULL, *elem;

	if (type->type != SYM_STRUCT || !has_flexible_array(type))
		return;
	FOR_EACH_PTR(type->symbol_list, member) {
		last = member;
	} END_FOR_EACH_PTR(member);
	if (!last || !is_array_type(last))
		return;
	elem = get_base_type(last);
	elem = elem ? get_base_type(elem) : NULL;
	if (!elem || elem->bit_size <= 0)
		return;
	ai->flex_off = last->offset;
	ai->flex_elem_bytes = bits_to_bytes(elem->bit_size);
}

static void populate_array_init(struct symbol *sym, struct symbol *base_type,
				struct expression *expr, struct array_init *ai,
				struct symbol **out_elem_type,
				unsigned int *out_elem_bits,
				unsigned int *out_total_bytes)
{
	struct symbol *elem_type;
	struct expression *entry;
	unsigned int elem_bits = 0, elem_bytes = 0, seq_off = 0, total_bytes;
	bool seen = false;

	total_bytes = sym->bit_size > 0 ? bits_to_bytes(sym->bit_size) : 0;
	memset(ai, 0, sizeof(*ai));
	ai->sym = sym;

	elem_type = base_type->type == SYM_ARRAY ?
		    array_leaf_elem_type(base_type) : base_type;
	if (elem_type && elem_type->bit_size > 0) {
		elem_bits = elem_type->bit_size;
	} else if (elem_type == base_type->ctype.base_type) {
		long long nr = get_expression_value(base_type->array_size);

		if (nr > 0 && sym->bit_size > 0)
			elem_bits = sym->bit_size / nr;
	}
	elem_bytes = elem_bits > 0 ? bits_to_bytes(elem_bits) : 0;
	ai->elem_type = elem_type;
	ai->elem_bytes = elem_bytes;
	ai->total_bytes = total_bytes;
	ai->allow_addr = elem_type &&
			 elem_bits == (unsigned int)bits_in_pointer &&
			 is_addr_preserving_cast(elem_type);
	array_init_flex(ai, base_type);

	if (elem_bytes || ai->flex_elem_bytes) {
		FOR_EACH_PTR(expr->expr_list, entry) {
			bool zero_nested = expr->init_unsorted && seen;

			if (entry->type == EXPR_POS) {
				array_init_add_value(ai, entry, NULL, 0, 1, 0,
						     0, zero_nested);
				seq_off = entry->init_offset +
					  (entry->init_nr ? entry->init_nr : 1) *
					  array_pos_stride(entry, elem_bytes);
			} else if (entry->type == EXPR_INITIALIZER) {
				array_init_add_value(ai, entry, NULL, 0, 1, 0,
						     0, zero_nested);
				seq_off += elem_bytes;
			} else {
				array_init_add_value(ai, entry, elem_type,
						     seq_off, 1, elem_bytes,
						     0, zero_nested);
				seq_off += elem_bytes;
			}
			seen = true;
		} END_FOR_EACH_PTR(entry);
	}
	free(ai->unions);
	ai->unions = NULL;

	/*
	 * Like gcc, add the size of the initialized elements of a flexible
	 * array member to the size of the structure.
	 */
	if (ai->flex_end > ai->flex_off) {
		unsigned int n = ai->flex_end - ai->flex_off;

		total_bytes += (n + ai->flex_elem_bytes - 1) /
			       ai->flex_elem_bytes * ai->flex_elem_bytes;
	}
	*out_elem_type = elem_type;
	*out_elem_bits = elem_bits;
	*out_total_bytes = total_bytes;
}

static void emit_array_data(struct symbol *sym, bool to_post, const char *name)
{
	struct symbol *base_type = sym->ctype.base_type;
	struct symbol *elem_type;
	struct expression *expr = sym->initializer;
	struct array_init ai;
	unsigned int elem_bits = 0, cur_off = 0, total_bytes;
	unsigned int i;
	char buf[96];

	assert(base_type != NULL);

	total_bytes = sym->bit_size > 0 ? bits_to_bytes(sym->bit_size) : 0;

	{
		struct string *str = array_init_string(expr);

		if (str) {
			int arr_bytes = sym->bit_size >= 0 ?
					bits_to_bytes(sym->bit_size) :
					(int)str->length;
			struct symbol *elem = base_type->ctype.base_type;
			unsigned int selem_bytes = (elem && elem->bit_size > 0) ?
						   bits_to_bytes(elem->bit_size) : 1;
			unsigned int slen = str->length;

			emit_array_object_header(sym, to_post, name, total_bytes);
			if (arr_bytes <= 0)
				return;
			if (selem_bytes > 1) {
				const char *dir = selem_bytes == 2 ? ".short" :
						  selem_bytes == 4 ? ".long" : NULL;
				if (dir) {
					unsigned int n = (unsigned int)arr_bytes / selem_bytes;
					unsigned int rem = (unsigned int)arr_bytes % selem_bytes;

					for (i = 0; i < n; i++) {
						unsigned int ch = i < slen ?
							(unsigned char)str->data[i] : 0;
						snprintf(buf, sizeof(buf),
							 "\t%s\t%u\n", dir, ch);
						emit_data_str(to_post, buf);
					}
					if (rem) {
						snprintf(buf, sizeof(buf),
							 "\t.zero\t%u\n", rem);
						emit_data_str(to_post, buf);
					}
					return;
				}
			}
			if ((unsigned int)arr_bytes >= slen) {
				emit_data_str(to_post, "\t.string\t");
				emit_data_str(to_post, show_string(str));
				emit_data_str(to_post, "\n");
				if ((unsigned int)arr_bytes > slen) {
					snprintf(buf, sizeof(buf), "\t.zero\t%u\n",
						 (unsigned int)arr_bytes - slen);
					emit_data_str(to_post, buf);
				}
			} else {
				for (i = 0; i < (unsigned int)arr_bytes; i++) {
					snprintf(buf, sizeof(buf), "\t.byte\t%d\n",
						 (unsigned char)str->data[i]);
					emit_data_str(to_post, buf);
				}
			}
			return;
		}
		expr = compound_literal_init(expr);
		if (expr->type != EXPR_INITIALIZER) {
			emit_array_object_header(sym, to_post, name, total_bytes);
			warning(expr->pos, "unsupported array initializer");
			if (total_bytes) {
				snprintf(buf, sizeof(buf), "\t.zero\t%u\n",
					 total_bytes);
				emit_data_str(to_post, buf);
			}
			return;
		}
	}

	populate_array_init(sym, base_type, expr, &ai, &elem_type, &elem_bits,
			    &total_bytes);

	for (i = 0; i < ai.nr; i++) {
		struct symbol *target = ai.spans[i].addr_sym;

		if (target && (is_rodata_string_sym(target) ||
			       is_func_name_sym(target)))
			emit_unit_rodata_string(target);
		else if (target && is_static_compound_literal(target))
			emit_static_compound_literal(target);
	}

	emit_array_object_header(sym, to_post, name, total_bytes);

	for (i = 0; i < ai.nr; i++) {
		const struct array_span *s = &ai.spans[i];
		unsigned int off;

		if (s->start > cur_off) {
			snprintf(buf, sizeof(buf), "\t.zero\t%u\n",
				 s->start - cur_off);
			emit_data_str(to_post, buf);
			cur_off = s->start;
		}
		if (s->str) {
			cur_off += emit_array_string_span(s, to_post);
			continue;
		}
		if (s->bf) {
			for (off = s->start; off < s->end; off++) {
				snprintf(buf, sizeof(buf), "\t.byte\t%u\n",
					 ai.bf_data[off]);
				emit_data_str(to_post, buf);
			}
			cur_off = s->end;
			continue;
		}
		for (off = s->start; off + s->bytes <= s->end;
		     off += s->bytes) {
			if (s->addr_sym)
				emit_addr_reloc(to_post, s->addr_sym,
						s->addr_off);
			else if (is_float_init_type(s->type))
				emit_float_to(s->expr, s->type, to_post);
			else if (s->type == elem_type)
				emit_scalar_to(s->expr, elem_bits,
					       elem_type, to_post);
			else
				emit_scalar_to(s->expr, s->type->bit_size,
					       s->type, to_post);
			cur_off += s->bytes;
		}
	}
	free(ai.spans);
	free(ai.bf_data);

	if (cur_off < total_bytes) {
		snprintf(buf, sizeof(buf), "\t.zero\t%u\n",
			 total_bytes - cur_off);
		emit_data_str(to_post, buf);
	}
}

static bool static_cl_matches(struct symbol *sym, struct symbol *partner);
static int static_cl_match_depth;

static bool static_cl_addr_matches(struct symbol *a, struct symbol *b)
{
	bool match = false;

	if (a == b)
		return true;
	if (!a || !b || static_cl_match_depth >= 16)
		return false;
	if (a->string && b->string) {
		struct string *sa, *sb_str;
		unsigned int wa = 0, wb = 0;

		if (a->ident != b->ident || !a->initializer || !b->initializer ||
		    a->initializer->type != EXPR_STRING ||
		    b->initializer->type != EXPR_STRING ||
		    !a->initializer->string || !b->initializer->string)
			return false;
		if (a->initializer->wide != b->initializer->wide)
			return false;
		if (a->initializer->wide) {
			wa = wide_string_elem_bytes(a) ?: 4;
			wb = wide_string_elem_bytes(b) ?: 4;
			if (wa != wb)
				return false;
		}
		sa = a->initializer->string;
		sb_str = b->initializer->string;
		return sa->length == sb_str->length &&
		       !memcmp(sa->data, sb_str->data, sa->length);
	}
	if (tu_static_cl_partner(a) != b && tu_static_cl_partner(b) != a)
		return false;
	static_cl_match_depth++;
	match = static_cl_matches(a, b);
	static_cl_match_depth--;
	return match;
}

static bool static_cl_agg_matches(struct symbol *sym, struct symbol *partner)
{
	struct symbol *sb = sym->ctype.base_type;
	struct symbol *pb = partner->ctype.base_type;
	struct string *str1 = array_init_string(sym->initializer);
	struct string *str2 = array_init_string(partner->initializer);
	struct expression *e1, *e2;
	struct array_init ai1, ai2;
	struct symbol *elem1, *elem2;
	unsigned int ebits1, ebits2, tot1, tot2, i;
	bool match = false;

	if (str1 || str2) {
		struct symbol *el1 = sb->ctype.base_type;
		struct symbol *el2 = pb->ctype.base_type;
		unsigned int seb1 = (el1 && el1->bit_size > 0) ?
				    bits_to_bytes(el1->bit_size) : 1;
		unsigned int seb2 = (el2 && el2->bit_size > 0) ?
				    bits_to_bytes(el2->bit_size) : 1;

		return str1 && str2 && seb1 == seb2 &&
		       str1->length == str2->length &&
		       !memcmp(str1->data, str2->data, str1->length);
	}

	e1 = compound_literal_init(sym->initializer);
	e2 = compound_literal_init(partner->initializer);
	if (e1->type != EXPR_INITIALIZER || e2->type != EXPR_INITIALIZER)
		return false;

	populate_array_init(sym, sb, e1, &ai1, &elem1, &ebits1, &tot1);
	populate_array_init(partner, pb, e2, &ai2, &elem2, &ebits2, &tot2);

	if (tot1 != tot2 || ai1.nr != ai2.nr || ai1.bf_size != ai2.bf_size)
		goto out;
	if (ai1.bf_size && (!ai1.bf_data || !ai2.bf_data ||
			    memcmp(ai1.bf_data, ai2.bf_data, ai1.bf_size)))
		goto out;

	for (i = 0; i < ai1.nr; i++) {
		const struct array_span *s1 = &ai1.spans[i];
		const struct array_span *s2 = &ai2.spans[i];

		if (s1->start != s2->start || s1->end != s2->end ||
		    s1->bytes != s2->bytes || s1->bf != s2->bf ||
		    !!s1->str != !!s2->str ||
		    !!s1->addr_sym != !!s2->addr_sym)
			goto out;
		if (s1->bf)
			continue;
		if (s1->str) {
			if (s1->str_base != s2->str_base ||
			    s1->str_elem_bytes != s2->str_elem_bytes ||
			    s1->str->length != s2->str->length ||
			    memcmp(s1->str->data, s2->str->data, s1->str->length))
				goto out;
			continue;
		}
		if (s1->addr_sym || s2->addr_sym) {
			if (!static_cl_addr_matches(s1->addr_sym, s2->addr_sym) ||
			    s1->addr_off != s2->addr_off)
				goto out;
			continue;
		}
		if (!s1->type || !s2->type)
			goto out;
		if (is_float_init_type(s1->type) ||
		    is_float_init_type(s2->type)) {
			unsigned long long hi1 = 0, lo1 = 0, hi2 = 0, lo2 = 0;

			if (!is_float_init_type(s1->type) ||
			    !is_float_init_type(s2->type) ||
			    is_x87_float_type(s1->type) !=
			    is_x87_float_type(s2->type) ||
			    is_binary128_float_type(s1->type) !=
			    is_binary128_float_type(s2->type) ||
			    !eval_float_init_b128(s1->expr, &hi1, &lo1, 0) ||
			    !eval_float_init_b128(s2->expr, &hi2, &lo2, 0) ||
			    hi1 != hi2 || lo1 != lo2)
				goto out;
		} else {
			unsigned int bs1 = s1->type == elem1 ? ebits1 :
							       s1->type->bit_size;
			unsigned int bs2 = s2->type == elem2 ? ebits2 :
							       s2->type->bit_size;
			struct symbol *t1 = s1->type == elem1 ? elem1 : s1->type;
			struct symbol *t2 = s2->type == elem2 ? elem2 : s2->type;
			long long ll1 = 0, ll2 = 0;
			unsigned long long vhi1 = 0, vhi2 = 0;

			if (bs1 != bs2 ||
			    !eval_scalar_init_val(s1->expr, &ll1, &vhi1, 0) ||
			    !eval_scalar_init_val(s2->expr, &ll2, &vhi2, 0))
				goto out;
			if (t1)
				apply_scalar_cast_step(t1, &ll1, &vhi1);
			if (t2)
				apply_scalar_cast_step(t2, &ll2, &vhi2);
			if (ll1 != ll2 || vhi1 != vhi2)
				goto out;
		}
	}
	match = true;
out:
	free(ai1.spans);
	free(ai1.bf_data);
	free(ai2.spans);
	free(ai2.bf_data);
	return match;
}

static bool static_cl_matches(struct symbol *sym, struct symbol *partner)
{
	struct symbol *sb, *pb;

	if ((sym->ctype.modifiers ^ partner->ctype.modifiers) &
	    (MOD_TLS | MOD_CONST))
		return false;
	if (sym->bit_size != partner->bit_size || sym->bit_size < 0)
		return false;
	if (sym->ctype.alignment > partner->ctype.alignment)
		return false;
	sb = sym->ctype.base_type;
	pb = partner->ctype.base_type;
	if (!sb || !pb || sb->type != pb->type)
		return false;
	if (!!sym->initializer != !!partner->initializer)
		return false;
	if (!sym->initializer)
		return true;
	if (sb->type == SYM_ARRAY || sb->type == SYM_STRUCT ||
	    sb->type == SYM_UNION)
		return static_cl_agg_matches(sym, partner);

	{
		struct static_scalar_val v1, v2;

		if (!decode_local_static_scalar(sym, &v1, false) ||
		    !decode_local_static_scalar(partner, &v2, false))
			return false;
		if (v1.is_float != v2.is_float || v1.is_addr != v2.is_addr)
			return false;
		if (v1.is_float)
			return v1.f_hi == v2.f_hi && v1.f_lo == v2.f_lo &&
			       is_x87_float_type(sym) ==
			       is_x87_float_type(partner) &&
			       is_binary128_float_type(sym) ==
			       is_binary128_float_type(partner);
		if (v1.is_addr)
			return static_cl_addr_matches(v1.target, v2.target) &&
			       v1.addr_off == v2.addr_off;
		return v1.ll == v2.ll && v1.v_hi == v2.v_hi;
	}
}

static int share_tu_static_cl_label(struct symbol *sym)
{
	struct symbol *partner;
	struct symbol_private *ppriv, *priv;

	if (sym->aux || !is_compound_literal_sym(sym))
		return 0;
	expand_symbol(sym);
	partner = tu_static_cl_partner(sym);
	if (!partner || !partner->aux)
		return 0;
	ppriv = partner->aux;
	if (!ppriv->addr || ppriv->addr->type != STOR_SYM ||
	    !ppriv->addr->sym_label)
		return 0;
	if (!static_cl_matches(sym, partner))
		return 0;
	stor_sym_init(sym);
	priv = sym->aux;
	priv->addr->sym_label = ppriv->addr->sym_label;
	return 1;
}

static int emit_local_static_array(struct symbol *sym)
{
	struct symbol *base;
	struct symbol_private *priv;
	char lbl[32];
	int label;

	if (!sym || sym->string)
		return 0;
	base = sym->ctype.base_type;
	if (is_compound_literal_sym(sym)) {
		if (!base || (base->type != SYM_ARRAY &&
			      base->type != SYM_STRUCT &&
			      base->type != SYM_UNION))
			return 0;
	} else if (!(sym->ctype.modifiers & MOD_STATIC) ||
		   (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)) ||
		   !base || (base->type != SYM_ARRAY &&
			     base->type != SYM_STRUCT &&
			     base->type != SYM_UNION)) {
		return 0;
	}
	if (sym->bit_size < 0)
		return 0;
	if (sym->aux)
		return 1;
	if (share_tu_static_cl_label(sym))
		return 1;

	label = new_label();
	snprintf(lbl, sizeof(lbl), ".L%d", label);
	stor_sym_init(sym);
	priv = sym->aux;
	priv->addr->sym_label = label;

	if (!sym->initializer) {
		emit_global_noinit(lbl, MOD_STATIC, sym->ctype.alignment,
				   bits_to_bytes(sym->bit_size));
		return 1;
	}

	emit_array_data(sym, true, lbl);
	return 1;
}

static void emit_static_compound_literal(struct symbol *sym)
{
	if (!emit_local_static_scalar(sym))
		emit_local_static_array(sym);
}

static void emit_array(struct symbol *sym)
{
	char *name;

	assert(sym->ctype.base_type != NULL);
	name = sym_asm_name(sym);
	stor_sym_init(sym);
	emit_array_data(sym, false, name);
	free(name);
}

void emit_one_symbol(struct symbol *sym)
{
	x86_symbol(sym);
}

static bool is_mem_storage(const struct storage *s)
{
	return s && (s->type == STOR_PSEUDO || s->type == STOR_ARG ||
		     (s->type == STOR_SYM && !(s->flags & STOR_LABEL_VAL)));
}

static unsigned int clamp_copy_bytes(unsigned int bytes,
				     const struct storage *dest,
				     const struct storage *src)
{
	if (dest && dest->type == STOR_PSEUDO && dest->size > 0) {
		if (dest->byte_offset >= dest->size)
			return 0;
		if (bytes > (unsigned int)(dest->size - dest->byte_offset))
			bytes = dest->size - dest->byte_offset;
	}
	if (src && src->type == STOR_PSEUDO && src->size > 0) {
		if (src->byte_offset >= src->size)
			return 0;
		if (bytes > (unsigned int)(src->size - src->byte_offset))
			bytes = src->size - src->byte_offset;
	}
	return bytes;
}

static struct storage *offset_storage(struct storage *base, int off)
{
	struct storage *s;

	if (!off)
		return base;
	s = new_storage(base->type);
	*s = *base;
	s->reg = NULL;
	s->ctype = NULL;
	s->norm_ctype = NULL;
	s->byte_offset += off;
	return s;
}

static void emit_copy(struct storage *dest, struct storage *src,
		      struct symbol *ctype)
{
	struct storage *reg, *store_reg;
	struct symbol *base_ctype = ctype;
	unsigned int bit_size;
	bool is_compound = false;

	if (!dest || !src)
		return;
	if (ctype && ctype->bit_size <= 0)
		return;

	/* FIXME: Bitfield copy! */

	if (ctype && ctype->bit_size > 0)
		bit_size = ctype->bit_size;
	else if (src->type == STOR_PSEUDO && src->size)
		bit_size = src->size * 8;
	else
		bit_size = 32;

	if (base_ctype && base_ctype->type == SYM_NODE)
		base_ctype = base_ctype->ctype.base_type;
	if (base_ctype && (base_ctype->type == SYM_STRUCT ||
			   base_ctype->type == SYM_UNION ||
			   base_ctype->type == SYM_ARRAY))
		is_compound = true;

	if (bit_size > 32 ||
	    (is_compound && bit_size != 8 && bit_size != 16 && bit_size != 32)) {
		unsigned int bytes = bits_to_bytes(bit_size);
		unsigned int off;

		if (is_mem_storage(dest) && is_mem_storage(src)) {
			if (bytes > 4096) {
				if (ctype)
					warning(ctype->pos,
						"copy of %u-byte object not implemented",
						bytes);
				return;
			}
			bytes = clamp_copy_bytes(bytes, dest, src);
			if (!bytes)
				return;
			if (src->reg && src->reg->contains == src)
				src->reg->contains = NULL;
			src->reg = NULL;
			if (dest->reg && dest->reg->contains == dest)
				dest->reg->contains = NULL;
			dest->reg = NULL;

			reg = get_reg(&regclass_32_8);
			for (off = 0; off < bytes; ) {
				unsigned int rem = bytes - off;
				struct storage *s = offset_storage(src, off);
				struct storage *d = offset_storage(dest, off);
				struct symbol *chunk_ctype;

				if (rem >= 4) {
					chunk_ctype = &uint_ctype;
					store_reg = reg;
					off += 4;
				} else if (rem >= 2) {
					chunk_ctype = &ushort_ctype;
					store_reg = word_reg(reg);
					off += 2;
				} else {
					chunk_ctype = &uchar_ctype;
					store_reg = byte_reg(reg);
					off += 1;
				}
				emit_move(s, reg, chunk_ctype, "begin copy ..");
				emit_move(store_reg, d, chunk_ctype, ".... end copy");
				reg->reg->contains = NULL;
				s->reg = NULL;
				store_reg->reg->contains = NULL;
				d->reg = NULL;
			}
			put_reg(reg);
			return;
		}
		if (is_mem_storage(dest) && src->type == STOR_VALUE &&
		    bit_size > 32 && bytes <= 16) {
			unsigned long long v_lo = (unsigned long long)src->value;
			unsigned long long v_hi = src->value_hi;
			int width = ctype ? effective_int_width(ctype) : 0;
			int is_signed = ctype && is_signed_type(ctype);
			unsigned int fill;

			if (width > 64) {
				if (src->value_neg && !v_hi && (long long)v_lo < 0)
					v_hi = ~0ULL;
				if (width < 128)
					v_hi = (unsigned long long)bits_extend(
						(long long)v_hi, width - 64,
						is_signed);
				fill = (is_signed && (long long)v_hi < 0) ?
				       0xffffffffU : 0;
			} else {
				if (width > 0 && width < 64)
					v_lo = (unsigned long long)bits_extend(
						(long long)v_lo, width, is_signed);
				v_hi = (is_signed && (long long)v_lo < 0) ? ~0ULL : 0ULL;
				fill = (unsigned int)v_hi;
			}

			bytes = clamp_copy_bytes(bytes, dest, NULL);
			if (!bytes)
				return;
			if (dest->reg && dest->reg->contains == dest)
				dest->reg->contains = NULL;
			dest->reg = NULL;
			for (off = 0; off < bytes; ) {
				unsigned int rem = bytes - off;
				struct storage *d = offset_storage(dest, off);
				unsigned int chunk, word;
				struct symbol *chunk_ctype;
				unsigned int step;

				if (off < 8)
					word = (unsigned int)(v_lo >> (off * 8));
				else if (off < 16)
					word = (unsigned int)(v_hi >> ((off - 8) * 8));
				else
					word = fill;

				if (rem >= 4) {
					step = 4;
					chunk_ctype = &uint_ctype;
					chunk = word;
				} else if (rem >= 2) {
					step = 2;
					chunk_ctype = &ushort_ctype;
					chunk = word & 0xffffU;
				} else {
					step = 1;
					chunk_ctype = &uchar_ctype;
					chunk = word & 0xffU;
				}
				emit_move(new_val((long long)chunk), d,
					  chunk_ctype, NULL);
				d->reg = NULL;
				off += step;
			}
			return;
		}
		if (bit_size > 32) {
			bit_size = 32;
			ctype = &uint_ctype;
		}
	}

	if (bit_size <= 8) {
		reg = get_reg(&regclass_32_8);
		store_reg = byte_reg(reg);
	} else if (bit_size <= 16) {
		reg = get_reg(&regclass_32_8);
		store_reg = word_reg(reg);
	} else {
		reg = temp_from_bits(bit_size);
		store_reg = reg;
	}

	emit_move(src, reg, ctype, "begin copy ..");
	emit_move(store_reg, dest, ctype, ".... end copy");
	if (store_reg != reg) {
		reg->reg->contains = NULL;
		src->reg = NULL;
		store_reg->reg->contains = NULL;
		dest->reg = NULL;
	}
	put_reg(reg);
}

/*
 * Find the maximum bit size and alignment among all file-scope declarations of
 * @sym in the current translation unit.
 */
static int find_tu_best_extent(struct symbol *sym, unsigned long *best_align)
{
	struct symbol *root, *p, *s;
	int best_bit_size = sym->bit_size;
	unsigned long align = sym->ctype.alignment;

	root = sym;
	for (p = next_unit_same_symbol(sym); p; p = next_unit_same_symbol(p)) {
		root = p;
		if (!(p->ctype.modifiers & MOD_TOPLEVEL))
			continue;
		if (!p->examined)
			examine_symbol_type(p);
		if (p->bit_size > best_bit_size)
			best_bit_size = p->bit_size;
		if (p->ctype.alignment > align)
			align = p->ctype.alignment;
	}
	if (sym->ident) {
		for (s = sym->ident->symbols; s; s = s->next_id) {
			if (s->namespace != NS_SYMBOL || s == sym ||
			    !(s->ctype.modifiers & MOD_TOPLEVEL) ||
			    in_earlier_translation_unit(s))
				continue;
			for (p = s; p; p = next_unit_same_symbol(p)) {
				if (p == root) {
					if (!s->examined)
						examine_symbol_type(s);
					if (s->bit_size > best_bit_size)
						best_bit_size = s->bit_size;
					if (s->ctype.alignment > align)
						align = s->ctype.alignment;
					break;
				}
			}
		}
	}
	*best_align = align;
	return best_bit_size;
}

static void emit_scalar_noinit(struct symbol *sym)
{
	unsigned long best_align;
	int best_bit_size = find_tu_best_extent(sym, &best_align);
	unsigned int byte_size = best_bit_size > 0 ?
				 bits_to_bytes(best_bit_size) : 0;
	char *name = sym_asm_name(sym);

	emit_global_noinit(name, sym->ctype.modifiers, best_align, byte_size);
	free(name);
	stor_sym_init(sym);
}

static void emit_array_noinit(struct symbol *sym)
{
	struct symbol *base_type = sym->ctype.base_type;
	unsigned long best_align;
	int best_bit_size = find_tu_best_extent(sym, &best_align);
	unsigned int byte_size;

	if (best_bit_size > 0) {
		byte_size = bits_to_bytes(best_bit_size);
	} else if (best_bit_size == 0) {
		byte_size = 0;
	} else {
		struct symbol *elem = base_type ? base_type->ctype.base_type : NULL;

		byte_size = (elem && elem->bit_size > 0) ?
			    bits_to_bytes(elem->bit_size) : 0;
	}

	{
		char *name = sym_asm_name(sym);

		emit_global_noinit(name, sym->ctype.modifiers, best_align,
				   byte_size);
		free(name);
	}
	stor_sym_init(sym);
}

static const char *opbits(const char *insn, unsigned int bits)
{
	static char opbits_str[32];
	char c;

	if (bits <= 8)
		c = 'b';
	else if (bits <= 16)
		c = 'w';
	else if (bits <= 32)
		c = 'l';
	else
		c = 'q';

	sprintf(opbits_str, "%s%c", insn, c);

	return opbits_str;
}

static unsigned int store_alloc_bytes(int bits)
{
	if (bits <= 0)
		return 0;
	if (bits <= 8)
		return 1;
	if (bits <= 16)
		return 2;
	if (bits <= 32)
		return 4;
	return bits_to_bytes(bits);
}

static void emit_move(struct storage *src, struct storage *dest,
		      struct symbol *ctype, const char *comment)
{
	unsigned int bits;
	unsigned int is_signed;
	const char *opname;

	if (!src || !dest)
		return;

	if (ctype && ctype->bit_size > 0) {
		bits = ctype->bit_size;
		is_signed = is_signed_type(ctype);
	} else {
		bits = 32;
		is_signed = 0;
	}

	/*
	 * Are we moving from a register to a register?
	 * Make the new reg to be the "cache".
	 */
	if ((dest->type == STOR_REG) && (src->type == STOR_REG)) {
		struct storage *backing;

reg_reg_move:
		if (dest == src)
			return;

		clear_reg_cache(dest->reg);
		backing = src->reg->contains;
		if (backing) {
			/* Is it still valid? */
			if (backing->reg != src->reg)
				backing = NULL;
			else
				backing->reg = dest->reg;
		}
		dest->reg->contains = backing;
		insn("mov", src, dest, NULL);
		return;
	}

	/*
	 * Are we moving to a register from a non-reg?
	 *
	 * See if we have the non-reg source already cached
	 * in a register..
	 */
	if (dest->type == STOR_REG) {
		int narrow_load = (bits > 0 &&
				   (bits <= 16 || is_sub32_bitint(ctype)) &&
				   dest->reg->name[1] == 'e');
		if (src->reg && !narrow_load &&
		    reg_bits(src->reg) == reg_bits(dest->reg)) {
			struct reg_info *info = src->reg;
			if (info->contains == src) {
				src = reginfo_reg(info);
				goto reg_reg_move;
			}
		}
		clear_reg_cache(dest->reg);
		if (src->reg && src->reg->contains == src)
			src->reg->contains = NULL;
		if (narrow_load) {
			src->reg = NULL;
		} else {
			dest->reg->contains = src;
			src->reg = dest->reg;
		}
	}

	if (src->type == STOR_REG) {
		if (dest->reg && dest->reg != src->reg &&
		    dest->reg->contains == dest)
			dest->reg->contains = NULL;
		/* We could just mark the register dirty here and do lazy store.. */
		src->reg->contains = dest;
		dest->reg = src->reg;
	} else if (dest->type != STOR_REG) {
		if (dest->reg && dest->reg->contains == dest)
			dest->reg->contains = NULL;
		dest->reg = NULL;
	}

	if (bits > 0 && bits <= 16 &&
	    (src->type == STOR_LABEL || src->type == STOR_LABELSYM ||
	     (src->type == STOR_SYM && (src->flags & STOR_LABEL_VAL)))) {
		if (dest->type == STOR_REG && dest->reg->name[1] == 'e') {
			insn("movl", src, dest, comment);
			if (is_signed) {
				insn("shll", new_val(32 - bits), dest, NULL);
				insn("sarl", new_val(32 - bits), dest, NULL);
			} else {
				insn("andl", new_val((1ULL << bits) - 1), dest, NULL);
			}
			return;
		}
		if (dest->type == STOR_REG) {
			struct storage *p32 = parent_reg32(dest->reg);

			if (p32) {
				clear_reg_cache(p32->reg);
				insn("movl", src, p32, comment);
			} else {
				struct storage *tmp = get_reg(&regclass_32_8);

				insn("movl", src, tmp, comment);
				insn("movb", byte_reg(tmp), dest, NULL);
				put_reg(tmp);
			}
			return;
		}
		if (dest->type != STOR_REG) {
			struct storage *tmp = get_reg(&regclass_32_8);

			insn("movl", src, tmp, comment);
			insn(opbits("mov", bits),
			     bits <= 8 ? byte_reg(tmp) : word_reg(tmp), dest, NULL);
			put_reg(tmp);
			return;
		}
	}

	if (bits > 0 && bits <= 16 && dest->type == STOR_REG &&
	    dest->reg->name[1] == 'e' &&
	    src->type != STOR_VALUE && src->type != STOR_LABEL &&
	    src->type != STOR_LABELSYM &&
	    !(src->type == STOR_SYM && (src->flags & STOR_LABEL_VAL))) {
		opname = is_signed ? "movsx" : "movzx";
	} else {
		opname = "mov";
		if (src->type == STOR_VALUE) {
			int max_w = (dest->type == STOR_REG &&
				     dest->reg->name[1] == 'e') ? 32 : bits;
			if (ctype) {
				int width = effective_int_width(ctype);
				if (width > 0 && width <= 32 && width <= max_w) {
					long long val = bits_extend(src->value,
								    width,
								    is_signed);
					if (val != src->value)
						src = new_val(val);
				} else if (max_w > 0 && max_w < 32) {
					long long val = bits_extend(src->value,
								    max_w,
								    is_signed);
					if (val != src->value)
						src = new_val(val);
				} else if (src->value < -2147483648LL ||
					   src->value > 4294967295LL) {
					src = new_val(bits_extend(src->value,
								  32,
								  is_signed));
				}
			} else if (max_w > 0 && max_w < 32) {
				long long val = bits_extend(src->value, max_w, 1);
				if (val != src->value)
					src = new_val(val);
			} else if (src->value < -2147483648LL ||
				   src->value > 4294967295LL) {
				src = new_val((int)(unsigned int)src->value);
			}
		}
		if (dest->type == STOR_REG && dest->reg->name[1] == 'e') {
			if (bits > 0 && (bits <= 16 || bits > 32))
				bits = 32;
		} else if (src->type == STOR_REG && src->reg->name[1] == 'e' &&
			   bits > 32) {
			bits = 32;
		} else if (bits > 0 && bits <= 16 && src->type == STOR_REG &&
			   dest->type != STOR_REG && src->reg->name[1] == 'e') {
			int regno = src->reg->own_regno;

			if (bits <= 8 && regno >= EAX && regno <= EBX) {
				src->reg->contains = NULL;
				dest->reg = NULL;
				src = byte_reg(src);
			} else if (bits > 8 && regno >= EAX && regno <= ESP) {
				src->reg->contains = NULL;
				dest->reg = NULL;
				src = word_reg(src);
			} else {
				struct storage *tmp = get_reg(&regclass_32_8);

				src->reg->contains = NULL;
				dest->reg = NULL;
				insn("movl", src, tmp, comment);
				insn(opbits(opname, bits),
				     bits <= 8 ? byte_reg(tmp) : word_reg(tmp),
				     dest, NULL);
				clear_reg_cache(tmp->reg);
				put_reg(tmp);
				return;
			}
		}
	}

	insn(opbits(opname, bits), src, dest, comment);
	if (dest->type == STOR_REG && dest->reg->name[1] == 'e' &&
	    src->type != STOR_VALUE && is_sub32_bitint(ctype))
		emit_norm_sub32_bitint(dest, ctype);
}

static struct storage *select_word_32(struct storage *s, unsigned int word);
static void invalidate_reg_cache(void);

static struct storage *emit_compare_wide(struct expression *expr,
					 struct storage *left,
					 struct storage *right,
					 unsigned int cmp_bits)
{
	unsigned int nwords = (store_alloc_bytes(cmp_bits) + 3) / 4;
	struct storage *new = stack_alloc(4);
	struct storage *reg_res, *reg_tmp;

	new->ctype = expr->ctype;
	if (expr->op == SPECIAL_EQUAL || expr->op == SPECIAL_NOTEQUAL) {
		unsigned int w;

		reg_res = get_reg(&regclass_32_8);
		reg_tmp = get_reg(&regclass_32);
		for (w = 0; w < nwords; w++) {
			emit_move(select_word_32(left, w), reg_tmp,
				  &uint_ctype, NULL);
			insn("xorl", select_word_32(right, w), reg_tmp, NULL);
			clear_reg_cache(reg_tmp->reg);
			if (w == 0) {
				emit_move(reg_tmp, reg_res, &uint_ctype, NULL);
			} else {
				insn("orl", reg_tmp, reg_res, NULL);
				clear_reg_cache(reg_res->reg);
			}
		}
		put_reg(reg_tmp);
		insn("testl", reg_res, reg_res, NULL);
		emit_move(new_val(0), reg_res, &uint_ctype, NULL);
		insn(expr->op == SPECIAL_EQUAL ? "sete" : "setne",
		     byte_reg(reg_res), NULL, NULL);
		clear_reg_cache(reg_res->reg);
		emit_move(reg_res, new, NULL, "end EXPR_COMPARE");
		put_reg(reg_res);
		return new;
	}

	{
		const char *hi_set = NULL, *lo_set = NULL;
		int lbl_done = new_label();
		int w;

		switch (expr->op) {
		case '<':		hi_set = "setl";  lo_set = "setb";  break;
		case '>':		hi_set = "setg";  lo_set = "seta";  break;
		case SPECIAL_LTE:	hi_set = "setle"; lo_set = "setbe"; break;
		case SPECIAL_GTE:	hi_set = "setge"; lo_set = "setae"; break;
		case SPECIAL_UNSIGNED_LT:  hi_set = "setb";  lo_set = "setb";  break;
		case SPECIAL_UNSIGNED_GT:  hi_set = "seta";  lo_set = "seta";  break;
		case SPECIAL_UNSIGNED_LTE: hi_set = "setbe"; lo_set = "setbe"; break;
		case SPECIAL_UNSIGNED_GTE: hi_set = "setae"; lo_set = "setae"; break;
		default:
			assert(0);
			break;
		}

		reg_res = get_reg(&regclass_32_8);
		reg_tmp = get_reg(&regclass_32);
		emit_move(new_val(0), reg_res, &uint_ctype, NULL);

		for (w = (int)nwords - 1; w >= 0; w--) {
			const char *setop = (w == (int)nwords - 1) ? hi_set : lo_set;

			clear_reg_cache(reg_tmp->reg);
			emit_move(select_word_32(left, (unsigned int)w),
				  reg_tmp, &uint_ctype, NULL);
			insn("cmpl", select_word_32(right, (unsigned int)w),
			     reg_tmp, NULL);
			if (w > 0) {
				int lbl_next = new_label();
				struct storage *lbl_n = new_storage(STOR_LABEL);
				struct storage *lbl_d = new_storage(STOR_LABEL);

				lbl_n->label = lbl_next;
				lbl_d->label = lbl_done;
				insn("je", lbl_n, NULL, NULL);
				insn(setop, byte_reg(reg_res), NULL, NULL);
				insn("jmp", lbl_d, NULL, NULL);
				emit_label(lbl_next, NULL);
			} else {
				insn(setop, byte_reg(reg_res), NULL, NULL);
			}
		}

		emit_label(lbl_done, NULL);
		put_reg(reg_tmp);
		clear_reg_cache(reg_res->reg);
		emit_move(reg_res, new, NULL, "end EXPR_COMPARE");
		put_reg(reg_res);
		invalidate_reg_cache();
		return new;
	}
}

static struct storage *emit_float_zero_cmp(struct expression *expr,
					   struct expression *fexpr)
{
	struct storage *val = x86_expression(fexpr);
	struct storage *reg1, *reg2, *new;

	if (!val)
		return NULL;
	val = norm_bool_storage(val, fexpr->ctype);
	reg1 = get_reg(&regclass_32_8);
	reg2 = get_reg(&regclass_32);
	emit_move(new_val(0), reg1, &uint_ctype, NULL);
	emit_move(val, reg2, &uint_ctype, NULL);
	insn("testl", reg2, reg2, NULL);
	insn(expr->op == SPECIAL_EQUAL ? "sete" : "setne",
	     byte_reg(reg1), NULL, NULL);
	clear_reg_cache(reg1->reg);
	put_reg(reg2);
	new = stack_alloc(4);
	new->ctype = expr->ctype;
	emit_move(reg1, new, NULL, "end EXPR_COMPARE");
	put_reg(reg1);
	return new;
}

static struct storage *emit_compare(struct expression *expr)
{
	struct storage *left, *right;
	struct storage *reg1, *reg2;
	struct storage *new, *val;
	const char *opname = NULL;
	unsigned int left_bits = expr->left->ctype ? expr->left->ctype->bit_size : 32;
	unsigned int right_bits = expr->right->ctype ? expr->right->ctype->bit_size : 32;
	unsigned int cmp_bits = left_bits > right_bits ? left_bits : right_bits;

	if (expr->op == SPECIAL_EQUAL || expr->op == SPECIAL_NOTEQUAL) {
		if (expr->right->type == EXPR_FVALUE &&
		    fvalue_is_zero(expr->right) &&
		    expr->left->ctype && is_float_type(expr->left->ctype))
			return emit_float_zero_cmp(expr, expr->left);
		if (expr->left->type == EXPR_FVALUE &&
		    fvalue_is_zero(expr->left) &&
		    expr->right->ctype && is_float_type(expr->right->ctype))
			return emit_float_zero_cmp(expr, expr->right);
	}

	left = x86_expression(expr->left);
	right = x86_expression(expr->right);

	if (!left || !right)
		return NULL;

	if (cmp_bits > 32) {
		if (left->type != STOR_VALUE && expr->left->ctype &&
		    is_subcontainer_bitint(expr->left->ctype))
			left = norm_bitint_storage(left, expr->left->ctype,
						   expr->left->ctype);
		if (right->type != STOR_VALUE && expr->right->ctype &&
		    is_subcontainer_bitint(expr->right->ctype))
			right = norm_bitint_storage(right, expr->right->ctype,
						    expr->right->ctype);
		return emit_compare_wide(expr, left, right, cmp_bits);
	}

	if (left->type != STOR_VALUE && expr->left->ctype &&
	    is_sub32_bitint(expr->left->ctype))
		left = norm_bitint_storage(left, expr->left->ctype,
					   expr->left->ctype);
	if (right->type != STOR_VALUE && expr->right->ctype &&
	    is_sub32_bitint(expr->right->ctype))
		right = norm_bitint_storage(right, expr->right->ctype,
					    expr->right->ctype);

	switch(expr->op) {
	case '<':		opname = "setl";	break;
	case '>':		opname = "setg";	break;
	case SPECIAL_LTE:
				opname = "setle";	break;
	case SPECIAL_GTE:
				opname = "setge";	break;
	case SPECIAL_EQUAL:	opname = "sete";	break;
	case SPECIAL_NOTEQUAL:	opname = "setne";	break;
	case SPECIAL_UNSIGNED_LT:
				opname = "setb";	break;
	case SPECIAL_UNSIGNED_GT:
				opname = "seta";	break;
	case SPECIAL_UNSIGNED_LTE:
				opname = "setbe";	break;
	case SPECIAL_UNSIGNED_GTE:
				opname = "setae";	break;
	default:
		assert(0);
		break;
	}

	/* init EDX to 0 */
	val = new_storage(STOR_VALUE);

	reg1 = get_reg(&regclass_32_8);
	emit_move(val, reg1, NULL, NULL);

	/* move op1 into EAX */
	reg2 = get_reg_value_typed(left, get_regclass(expr->left),
				   expr->left ? expr->left->ctype : NULL);

	/* perform comparison, RHS (op1, right) and LHS (op2, EAX) */
	if (right->type == STOR_VALUE) {
		if (expr->right && expr->right->ctype) {
			int width = effective_int_width(expr->right->ctype);
			if (width > 0 && width <= 32) {
				long long v = bits_extend(right->value, width,
							  is_signed_type(expr->right->ctype));
				if (v != right->value)
					right = new_val(v);
			} else if (right->value < -2147483648LL ||
				   right->value > 4294967295LL) {
				right = new_val((int)(unsigned int)right->value);
			}
		} else if (right->value < -2147483648LL ||
			   right->value > 4294967295LL) {
			right = new_val((int)(unsigned int)right->value);
		}
	}
	if (right_bits > 0 && right_bits <= 16 &&
	    (right->type == STOR_LABEL || right->type == STOR_LABELSYM ||
	     (right->type == STOR_SYM && (right->flags & STOR_LABEL_VAL)))) {
		struct storage *rreg = get_reg(get_regclass_bits(right_bits));
		emit_move(right, rreg, expr->right ? expr->right->ctype : NULL, NULL);
		insn(opbits("cmp", right_bits), rreg, reg2, NULL);
		put_reg(rreg);
	} else {
		insn(opbits("cmp", right_bits), right, reg2, NULL);
	}
	put_reg(reg2);

	/* store result of operation, 0 or 1, in DL using SETcc */
	insn(opname, byte_reg(reg1), NULL, NULL);

	/* finally, store the result (DL) in a new pseudo / stack slot */
	new = stack_alloc(4);
	emit_move(reg1, new, NULL, "end EXPR_COMPARE");
	put_reg(reg1);

	return new;
}

static struct storage *emit_value(struct expression *expr)
{
	struct storage *val;

	val = new_storage(STOR_VALUE);
	val->value = (long long) expr->value;
	val->value_hi = expr->value_hi;
	val->value_neg = expr->value_neg;
	val->ctype = expr->ctype;

	return val;
}

static struct storage *select_half_64(struct storage *s, int hi);
static struct storage *select_word_32(struct storage *s, unsigned int word);
static void emit_norm_hi32_bitint(struct storage *reg, struct symbol *ctype);
static void emit_norm_128_bitint(struct storage *addr, struct symbol *ctype);

static void emit_neg_wide_slot(struct storage *slot, unsigned int nwords)
{
	unsigned int w;

	if (nwords == 2) {
		insn("negl", offset_storage(slot, 0), NULL, NULL);
		insn("adcl", new_val(0), offset_storage(slot, 4), NULL);
		insn("negl", offset_storage(slot, 4), NULL, NULL);
		return;
	}
	for (w = 0; w < nwords; w++)
		insn("notl", offset_storage(slot, (int)(w * 4)), NULL, NULL);
	insn("addl", new_val(1), offset_storage(slot, 0), NULL);
	for (w = 1; w < nwords; w++)
		insn("adcl", new_val(0), offset_storage(slot, (int)(w * 4)), NULL);
}

static struct storage *emit_divide_wide(int op, struct symbol *res_ctype,
					struct storage *left,
					struct storage *right)
{
	int is_signed = res_ctype && is_signed_type(res_ctype);
	unsigned int nbytes = store_alloc_bytes(res_ctype->bit_size);
	unsigned int nwords = nbytes / 4;
	struct storage *dvd = stack_alloc(nbytes);
	struct storage *dvs = stack_alloc(nbytes);
	struct storage *rem = stack_alloc(nbytes);
	struct storage *tmp = stack_alloc(nbytes);
	struct storage *cnt = stack_alloc(4);
	struct storage *res = stack_alloc(nbytes);
	struct storage *qsign = NULL, *rsign = NULL;
	struct storage *eax_edx;
	int lbl_loop, lbl_skip;
	struct storage *lbl_st;
	unsigned int w;

	emit_comment(nwords == 2 ? "begin DIVIDE64" : "begin DIVIDE128");
	if (left && left->type != STOR_VALUE)
		left = norm_bitint_storage(left, res_ctype, res_ctype);
	if (right && right->type != STOR_VALUE)
		right = norm_bitint_storage(right, res_ctype, res_ctype);
	res->ctype = res_ctype;
	eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);

	for (w = 0; w < nwords; w++) {
		emit_move(select_word_32(left, w), REG_EAX, &uint_ctype, NULL);
		emit_move(REG_EAX, offset_storage(dvd, (int)(w * 4)),
			  &uint_ctype, NULL);
	}
	for (w = 0; w < nwords; w++) {
		emit_move(select_word_32(right, w), REG_EDX, &uint_ctype, NULL);
		emit_move(REG_EDX, offset_storage(dvs, (int)(w * 4)),
			  &uint_ctype, NULL);
	}
	for (w = 0; w < nwords; w++)
		emit_move(new_val(0), offset_storage(rem, (int)(w * 4)),
			  &uint_ctype, NULL);
	emit_move(new_val((long long)(nwords * 32)), cnt, &uint_ctype, NULL);

	if (is_signed) {
		int lbl_dvd_pos = new_label();
		int lbl_dvs_pos = new_label();
		int top_off = (int)((nwords - 1) * 4);

		qsign = stack_alloc(4);
		rsign = stack_alloc(4);
		emit_move(REG_EAX, rsign, &uint_ctype, NULL);
		insn("xorl", REG_EDX, REG_EAX, NULL);
		clear_reg_cache(REG_EAX->reg);
		emit_move(REG_EAX, qsign, &uint_ctype, NULL);

		emit_move(offset_storage(dvd, top_off), REG_EAX, &uint_ctype, NULL);
		insn("testl", REG_EAX, REG_EAX, NULL);
		lbl_st = new_storage(STOR_LABEL);
		lbl_st->label = lbl_dvd_pos;
		insn("jns", lbl_st, NULL, NULL);
		emit_neg_wide_slot(dvd, nwords);
		emit_label(lbl_dvd_pos, NULL);

		emit_move(offset_storage(dvs, top_off), REG_EAX, &uint_ctype, NULL);
		insn("testl", REG_EAX, REG_EAX, NULL);
		lbl_st = new_storage(STOR_LABEL);
		lbl_st->label = lbl_dvs_pos;
		insn("jns", lbl_st, NULL, NULL);
		emit_neg_wide_slot(dvs, nwords);
		emit_label(lbl_dvs_pos, NULL);
	}

	invalidate_reg_cache();
	lbl_loop = new_label();
	lbl_skip = new_label();
	emit_label(lbl_loop, NULL);
	insn("shll", new_val(1), offset_storage(dvd, 0), NULL);
	for (w = 1; w < nwords; w++)
		insn("rcll", new_val(1), offset_storage(dvd, (int)(w * 4)), NULL);
	for (w = 0; w < nwords; w++)
		insn("rcll", new_val(1), offset_storage(rem, (int)(w * 4)), NULL);

	for (w = 0; w < nwords; w++) {
		clear_reg_cache(REG_EAX->reg);
		emit_move(offset_storage(rem, (int)(w * 4)), REG_EAX,
			  &uint_ctype, NULL);
		insn(w == 0 ? "subl" : "sbbl",
		     offset_storage(dvs, (int)(w * 4)), REG_EAX, NULL);
		clear_reg_cache(REG_EAX->reg);
		emit_move(REG_EAX, offset_storage(tmp, (int)(w * 4)),
			  &uint_ctype, NULL);
	}

	lbl_st = new_storage(STOR_LABEL);
	lbl_st->label = lbl_skip;
	insn("jc", lbl_st, NULL, NULL);
	for (w = 0; w < nwords; w++) {
		clear_reg_cache(REG_EAX->reg);
		emit_move(offset_storage(tmp, (int)(w * 4)), REG_EAX,
			  &uint_ctype, NULL);
		emit_move(REG_EAX, offset_storage(rem, (int)(w * 4)),
			  &uint_ctype, NULL);
	}
	insn("orl", new_val(1), offset_storage(dvd, 0), NULL);

	emit_label(lbl_skip, NULL);
	insn("decl", cnt, NULL, NULL);
	lbl_st = new_storage(STOR_LABEL);
	lbl_st->label = lbl_loop;
	insn("jnz", lbl_st, NULL, NULL);

	{
		struct storage *src = (op == '%') ? rem : dvd;

		for (w = 0; w < nwords; w++) {
			clear_reg_cache(REG_EAX->reg);
			emit_move(offset_storage(src, (int)(w * 4)), REG_EAX,
				  &uint_ctype, NULL);
			emit_move(REG_EAX, offset_storage(res, (int)(w * 4)),
				  &uint_ctype, NULL);
		}
	}

	if (is_signed) {
		int lbl_done = new_label();
		struct storage *sign_slot = (op == '%') ? rsign : qsign;

		clear_reg_cache(REG_EAX->reg);
		emit_move(sign_slot, REG_EAX, &uint_ctype, NULL);
		insn("testl", REG_EAX, REG_EAX, NULL);
		lbl_st = new_storage(STOR_LABEL);
		lbl_st->label = lbl_done;
		insn("jns", lbl_st, NULL, NULL);
		emit_neg_wide_slot(res, nwords);
		emit_label(lbl_done, NULL);
	}

	if (nwords == 2 && res_ctype && effective_int_width(res_ctype) > 32 &&
	    effective_int_width(res_ctype) < 64) {
		clear_reg_cache(REG_EAX->reg);
		emit_move(offset_storage(res, 4), REG_EAX, &uint_ctype, NULL);
		emit_norm_hi32_bitint(REG_EAX, res_ctype);
		emit_move(REG_EAX, offset_storage(res, 4), &uint_ctype, NULL);
	}

	put_reg(eax_edx);
	invalidate_reg_cache();
	if (nwords > 2)
		emit_norm_128_bitint(res, res_ctype);
	emit_comment(nwords == 2 ? "end DIVIDE64" : "end DIVIDE128");
	return res;
}

static struct storage *emit_divide_values(int op, struct symbol *res_ctype,
					  struct symbol *lctype,
					  struct storage *left,
					  struct symbol *rctype,
					  struct storage *right)
{
	struct storage *eax_edx;
	struct storage *reg, *new;
	int is_signed;

	if (res_ctype && res_ctype->bit_size >= 64)
		return emit_divide_wide(op, res_ctype, left, right);

	emit_comment("begin DIVIDE");
	eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);

	{
		unsigned int bytes = res_ctype && res_ctype->bit_size > 0 ?
				     bits_to_bytes(res_ctype->bit_size) : 4;
		new = stack_alloc(bytes < 4 ? 4 : bytes);
		new->ctype = res_ctype;
	}

	is_signed = res_ctype && is_signed_type(res_ctype);

	/* EAX is dividend */
	emit_move(left, REG_EAX, lctype, NULL);

	reg = get_reg_value_typed(right, &regclass_32, rctype);

	if (is_signed) {
		insn("cltd", NULL, NULL, NULL);
		insn("idivl", reg, NULL, NULL);
	} else {
		emit_move(new_val(0), REG_EDX, &uint_ctype, NULL);
		insn("divl", reg, NULL, NULL);
	}
	put_reg(reg);
	clear_reg_cache(REG_EAX->reg);
	clear_reg_cache(REG_EDX->reg);

	reg = REG_EAX;
	if (op == '%')
		reg = REG_EDX;
	emit_norm_sub32_bitint(reg, res_ctype);
	emit_move(reg, new, NULL, NULL);

	put_reg(eax_edx);
	emit_comment("end DIVIDE");
	return new;
}

static struct storage *select_half_64(struct storage *s, int hi);
static void emit_norm_128_bitint(struct storage *addr, struct symbol *ctype);
static int emit_conditional_test(struct expression *cond_expr,
				 struct storage *val);

static struct storage *emit_logical_expr(struct expression *expr)
{
	struct storage *res = stack_alloc(4);
	struct storage *left, *right;
	int lbl_short, lbl_done;
	struct storage *lbl_st;

	res->ctype = expr->ctype;
	if (expr->op == SPECIAL_LOGICAL_AND) {
		emit_move(new_val(0), res, &int_ctype, NULL);
		left = x86_expression(expr->left);
		lbl_short = emit_conditional_test(expr->left, left);
		right = x86_expression(expr->right);
		lbl_done = emit_conditional_test(expr->right, right);
		emit_move(new_val(1), res, &int_ctype, NULL);
		emit_label(lbl_short, NULL);
		emit_label(lbl_done, NULL);
	} else {
		int lbl_eval_rhs;

		emit_move(new_val(1), res, &int_ctype, NULL);
		left = x86_expression(expr->left);
		lbl_eval_rhs = emit_conditional_test(expr->left, left);
		lbl_done = new_label();
		lbl_st = new_storage(STOR_LABEL);
		lbl_st->label = lbl_done;
		insn("jmp", lbl_st, NULL, NULL);

		emit_label(lbl_eval_rhs, NULL);
		right = x86_expression(expr->right);
		lbl_short = emit_conditional_test(expr->right, right);
		lbl_st = new_storage(STOR_LABEL);
		lbl_st->label = lbl_done;
		insn("jmp", lbl_st, NULL, NULL);

		emit_label(lbl_short, NULL);
		emit_move(new_val(0), res, &int_ctype, NULL);
		emit_label(lbl_done, NULL);
	}
	return res;
}

static struct storage *emit_binop_values(struct position pos, int op,
					 struct symbol *res_ctype,
					 struct symbol *lctype,
					 struct storage *left,
					 struct symbol *rctype,
					 struct storage *right)
{
	struct storage *new;
	struct storage *dest, *src;
	const char *opname = NULL;
	const char *suffix = NULL;
	char opstr[16];
	int is_signed;

	if (!left || !right)
		return NULL;

	/* Divides have special register constraints */
	if ((op == '/') || (op == '%'))
		return emit_divide_values(op, res_ctype, lctype, left, rctype, right);

	if (op == '*' && res_ctype && res_ctype->bit_size > 64) {
		unsigned int nbytes = store_alloc_bytes(res_ctype->bit_size);
		unsigned int nwords = nbytes / 4;
		struct storage *eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);
		struct storage *ecx = get_hardreg(hardreg_storage_table + ECX, 1);
		unsigned int i, j, c;

		new = stack_alloc(nbytes);
		new->ctype = res_ctype;
		for (i = 0; i < nwords; i++)
			emit_move(new_val(0), offset_storage(new, (int)(i * 4)),
				  &uint_ctype, i == 0 ? "begin wide mul" : NULL);
		for (i = 0; i < nwords; i++) {
			for (j = 0; i + j < nwords; j++) {
				unsigned int k = i + j;

				clear_reg_cache(REG_EAX->reg);
				clear_reg_cache(REG_ECX->reg);
				emit_move(select_word_32(left, i), REG_EAX,
					  &uint_ctype, NULL);
				emit_move(select_word_32(right, j), REG_ECX,
					  &uint_ctype, NULL);
				if (k + 1 == nwords) {
					insn("imull", REG_ECX, REG_EAX, NULL);
					clear_reg_cache(REG_EAX->reg);
					insn("addl", REG_EAX,
					     offset_storage(new, (int)(k * 4)),
					     NULL);
				} else {
					insn("mull", REG_ECX, NULL, NULL);
					clear_reg_cache(REG_EAX->reg);
					clear_reg_cache(REG_EDX->reg);
					insn("addl", REG_EAX,
					     offset_storage(new, (int)(k * 4)),
					     NULL);
					insn("adcl", REG_EDX,
					     offset_storage(new, (int)((k + 1) * 4)),
					     NULL);
					for (c = k + 2; c < nwords; c++)
						insn("adcl", new_val(0),
						     offset_storage(new, (int)(c * 4)),
						     NULL);
				}
			}
		}
		put_reg(ecx);
		put_reg(eax_edx);
		invalidate_reg_cache();
		emit_norm_128_bitint(new, res_ctype);
		emit_comment("end wide mul");
		return new;
	}

	if (op == '*' && res_ctype && res_ctype->bit_size == 64 &&
	    left->type != STOR_REG && right->type != STOR_REG) {
		struct storage *eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);
		struct storage *ecx = get_hardreg(hardreg_storage_table + ECX, 1);
		struct storage *a_lo = select_half_64(left, 0);
		struct storage *a_hi = select_half_64(left, 1);
		struct storage *b_lo = select_half_64(right, 0);
		struct storage *b_hi = select_half_64(right, 1);

		new = stack_alloc(8);
		new->ctype = res_ctype;
		emit_move(a_lo, REG_EAX, &int_ctype, "begin 64-bit mul");
		emit_move(b_lo, REG_ECX, &int_ctype, NULL);
		insn("mull", REG_ECX, NULL, NULL);
		clear_reg_cache(REG_EAX->reg);
		clear_reg_cache(REG_EDX->reg);
		emit_move(REG_EAX, offset_storage(new, 0), &int_ctype, NULL);
		emit_move(REG_EDX, REG_ECX, &int_ctype, NULL);
		clear_reg_cache(REG_ECX->reg);
		emit_move(a_lo, REG_EAX, &int_ctype, NULL);
		insn("imull", b_hi, REG_EAX, NULL);
		clear_reg_cache(REG_EAX->reg);
		insn("addl", REG_EAX, REG_ECX, NULL);
		emit_move(a_hi, REG_EAX, &int_ctype, NULL);
		insn("imull", b_lo, REG_EAX, NULL);
		clear_reg_cache(REG_EAX->reg);
		insn("addl", REG_EAX, REG_ECX, NULL);
		clear_reg_cache(REG_ECX->reg);
		emit_norm_hi32_bitint(REG_ECX, res_ctype);
		emit_move(REG_ECX, offset_storage(new, 4), &int_ctype, "end 64-bit mul");
		put_reg(ecx);
		put_reg(eax_edx);
		return new;
	}

	if (res_ctype && res_ctype->bit_size > 32 &&
	    (op == '+' || op == '-' ||
	     op == '&' || op == '|' || op == '^')) {
		const char *lo_op = NULL, *hi_op = NULL;
		unsigned int nbytes = store_alloc_bytes(res_ctype->bit_size);
		unsigned int nwords = nbytes / 4;
		unsigned int w;
		struct storage *r_w, *r_rhs;

		switch (op) {
		case '+': lo_op = "addl"; hi_op = "adcl"; break;
		case '-': lo_op = "subl"; hi_op = "sbbl"; break;
		case '&': lo_op = "andl"; hi_op = "andl"; break;
		case '|': lo_op = "orl";  hi_op = "orl";  break;
		case '^': lo_op = "xorl"; hi_op = "xorl"; break;
		}
		new = stack_alloc(nbytes);
		new->ctype = res_ctype;

		for (w = 0; w < nwords; w++) {
			const char *comment = (w + 1 == nwords) ? "end EXPR_BINOP" : NULL;

			r_w = get_reg(&regclass_32);
			r_rhs = get_reg(&regclass_32);
			emit_move(select_word_32(left, w), r_w, &int_ctype, NULL);
			emit_move(select_word_32(right, w), r_rhs, &int_ctype, NULL);
			insn(w == 0 ? lo_op : hi_op, r_rhs, r_w, NULL);
			clear_reg_cache(r_w->reg);
			if (nwords == 2 && w == 1)
				emit_norm_hi32_bitint(r_w, res_ctype);
			emit_move(r_w, offset_storage(new, (int)(w * 4)),
				  &int_ctype, comment);
			put_reg(r_rhs);
			put_reg(r_w);
		}
		if (nwords > 2)
			emit_norm_128_bitint(new, res_ctype);
		return new;
	}

	is_signed = res_ctype && is_signed_type(res_ctype);

	if (op == SPECIAL_LEFTSHIFT || op == SPECIAL_RIGHTSHIFT) {
		if (res_ctype && res_ctype->bit_size == 64) {
			struct storage *eax_edx, *ecx;
			int lbl_done = new_label();
			struct storage *lbl_st;

			if (op == SPECIAL_RIGHTSHIFT &&
			    left->type != STOR_VALUE) {
				struct symbol *nt = lctype ? lctype : res_ctype;

				left = norm_bitint_storage(left, nt, nt);
			}
			eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX,
					      1);
			ecx = get_hardreg(hardreg_storage_table + ECX, 1);

			new = stack_alloc(8);
			new->ctype = res_ctype;
			if (rctype && rctype->bit_size > 32)
				emit_move(select_word_32(right, 0), REG_ECX,
					  &uint_ctype, NULL);
			else
				emit_move(right, REG_ECX, rctype, NULL);
			emit_move(select_half_64(left, 0), REG_EAX, &uint_ctype, NULL);
			emit_move(select_half_64(left, 1), REG_EDX, &uint_ctype, NULL);
			if (op == SPECIAL_LEFTSHIFT) {
				push_text_atom(current_func, "\tshldl\t%cl, %eax, %edx\n");
				insn("shll", byte_reg(REG_ECX), REG_EAX, NULL);
				clear_reg_cache(REG_EAX->reg);
				clear_reg_cache(REG_EDX->reg);
				insn("testb", new_val(32), byte_reg(REG_ECX), NULL);
				lbl_st = new_storage(STOR_LABEL);
				lbl_st->label = lbl_done;
				insn("jz", lbl_st, NULL, NULL);
				emit_move(REG_EAX, REG_EDX, &uint_ctype, NULL);
				emit_move(new_val(0), REG_EAX, &uint_ctype, NULL);
			} else {
				push_text_atom(current_func, "\tshrdl\t%cl, %edx, %eax\n");
				insn(is_signed ? "sarl" : "shrl",
				     byte_reg(REG_ECX), REG_EDX, NULL);
				clear_reg_cache(REG_EAX->reg);
				clear_reg_cache(REG_EDX->reg);
				insn("testb", new_val(32), byte_reg(REG_ECX), NULL);
				lbl_st = new_storage(STOR_LABEL);
				lbl_st->label = lbl_done;
				insn("jz", lbl_st, NULL, NULL);
				emit_move(REG_EDX, REG_EAX, &uint_ctype, NULL);
				if (is_signed) {
					insn("sarl", new_val(31), REG_EDX, NULL);
					clear_reg_cache(REG_EDX->reg);
				} else {
					emit_move(new_val(0), REG_EDX, &uint_ctype, NULL);
				}
			}
			emit_label(lbl_done, NULL);
			clear_reg_cache(REG_EAX->reg);
			clear_reg_cache(REG_EDX->reg);
			emit_norm_hi32_bitint(REG_EDX, res_ctype);
			emit_move(REG_EAX, offset_storage(new, 0), &uint_ctype, NULL);
			emit_move(REG_EDX, offset_storage(new, 4), &uint_ctype,
				  "end EXPR_BINOP");
			put_reg(ecx);
			put_reg(eax_edx);
			return new;
		}
		if (res_ctype && res_ctype->bit_size > 64) {
			unsigned int nbytes = store_alloc_bytes(res_ctype->bit_size);
			unsigned int nwords = nbytes / 4;
			struct storage *eax, *ecx;
			int lbl_loop = new_label();
			int lbl_done = new_label();
			struct storage *lbl_st;
			unsigned int w;

			if (op == SPECIAL_RIGHTSHIFT &&
			    left->type != STOR_VALUE) {
				struct symbol *nt = lctype ? lctype : res_ctype;

				left = norm_bitint_storage(left, nt, nt);
			}
			eax = get_hardreg(hardreg_storage_table + EAX, 1);
			ecx = get_hardreg(hardreg_storage_table + ECX, 1);

			new = stack_alloc(nbytes);
			new->ctype = res_ctype;
			for (w = 0; w < nwords; w++) {
				clear_reg_cache(REG_EAX->reg);
				emit_move(select_word_32(left, w), REG_EAX,
					  &uint_ctype, NULL);
				emit_move(REG_EAX, offset_storage(new, (int)(w * 4)),
					  &uint_ctype, NULL);
			}
			if (rctype && rctype->bit_size > 32)
				emit_move(select_word_32(right, 0), REG_ECX,
					  &uint_ctype, NULL);
			else
				emit_move(right, REG_ECX, rctype, NULL);
			insn("testl", REG_ECX, REG_ECX, NULL);
			lbl_st = new_storage(STOR_LABEL);
			lbl_st->label = lbl_done;
			insn("jle", lbl_st, NULL, NULL);
			emit_label(lbl_loop, NULL);
			if (op == SPECIAL_LEFTSHIFT) {
				insn("shll", new_val(1), offset_storage(new, 0), NULL);
				for (w = 1; w < nwords; w++)
					insn("rcll", new_val(1),
					     offset_storage(new, (int)(w * 4)), NULL);
			} else {
				insn(is_signed ? "sarl" : "shrl", new_val(1),
				     offset_storage(new, (int)((nwords - 1) * 4)),
				     NULL);
				for (w = nwords - 1; w > 0; w--)
					insn("rcrl", new_val(1),
					     offset_storage(new, (int)((w - 1) * 4)),
					     NULL);
			}
			insn("decl", REG_ECX, NULL, NULL);
			lbl_st = new_storage(STOR_LABEL);
			lbl_st->label = lbl_loop;
			insn("jnz", lbl_st, NULL, NULL);
			emit_label(lbl_done, NULL);
			put_reg(ecx);
			put_reg(eax);
			invalidate_reg_cache();
			emit_norm_128_bitint(new, res_ctype);
			return new;
		}
		const char *shop = (op == SPECIAL_LEFTSHIFT) ? "shll" :
				   (is_signed ? "sarl" : "shrl");
		unsigned int bytes = res_ctype && res_ctype->bit_size > 0 ?
				     bits_to_bytes(res_ctype->bit_size) : 4;

		if (right->type == STOR_VALUE) {
			dest = get_reg_value_typed(left, &regclass_32, lctype);
			insn(shop, new_val((unsigned int)right->value & 31U), dest, NULL);
		} else {
			struct storage *ecx = get_hardreg(hardreg_storage_table + ECX, 1);

			if (rctype && rctype->bit_size > 32) {
				emit_move(select_word_32(right, 0), REG_ECX,
					  &uint_ctype, NULL);
				clear_reg_cache(REG_ECX->reg);
			} else {
				emit_move(right, REG_ECX, rctype, NULL);
			}
			dest = get_reg_value_typed(left, &regclass_32, lctype);
			insn(shop, byte_reg(REG_ECX), dest, NULL);
			put_reg(ecx);
		}
		clear_reg_cache(dest->reg);
		emit_norm_sub32_bitint(dest, res_ctype);
		new = stack_alloc(bytes < 4 ? 4 : bytes);
		new->ctype = res_ctype;
		emit_move(dest, new, NULL, "end EXPR_BINOP");
		put_reg(dest);
		return new;
	}

	switch (op) {
	case '+':
		opname = "add";
		break;
	case '-':
		opname = "sub";
		break;
	case '&':
		opname = "and";
		break;
	case '|':
		opname = "or";
		break;
	case '^':
		opname = "xor";
		break;
	case '*':
		opname = "imul";
		break;
	default:
		error_die(pos, "unhandled binop '%s'\n", show_special(op));
		break;
	}

	dest = get_reg_value_typed(left, &regclass_32, lctype);
	src = get_reg_value_typed(right, &regclass_32, rctype);
	/* Operands are always loaded into 32-bit registers (&regclass_32). */
	suffix = "l";

	snprintf(opstr, sizeof(opstr), "%s%s", opname, suffix);

	/* perform binop */
	insn(opstr, src, dest, NULL);
	clear_reg_cache(dest->reg);
	put_reg(src);
	emit_norm_sub32_bitint(dest, res_ctype);

	/* store result in new pseudo / stack slot */
	{
		unsigned int bytes = res_ctype && res_ctype->bit_size > 0 ?
				     bits_to_bytes(res_ctype->bit_size) : 4;
		new = stack_alloc(bytes < 4 ? 4 : bytes);
		new->ctype = res_ctype;
	}
	emit_move(dest, new, NULL, "end EXPR_BINOP");

	put_reg(dest);

	return new;
}

static struct storage *emit_binop(struct expression *expr)
{
	struct storage *left, *right;

	if (expr->op == SPECIAL_LOGICAL_AND || expr->op == SPECIAL_LOGICAL_OR)
		return emit_logical_expr(expr);

	left = x86_expression(expr->left);
	right = x86_expression(expr->right);
	return emit_binop_values(expr->pos, expr->op, expr->ctype,
				 expr->left ? expr->left->ctype : NULL, left,
				 expr->right ? expr->right->ctype : NULL, right);
}

static struct storage *emit_cond_test_to_reg(struct expression *cond_expr,
					     struct storage *val,
					     const char *comment,
					     bool allow_cache)
{
	struct symbol *cond_ctype;
	struct storage *reg;
	bool had_val = val != NULL;
	int cond_bits;

	if (!val)
		val = new_val(0);
	cond_ctype = (cond_expr && cond_expr->ctype &&
		      cond_expr->ctype->bit_size > 0) ?
		     cond_expr->ctype :
		     (val->ctype && val->ctype->bit_size > 0 ?
		      val->ctype : NULL);
	cond_bits = cond_ctype ? cond_ctype->bit_size : 0;

	if (had_val && cond_ctype &&
	    (is_float_type(cond_ctype) || is_subcontainer_bitint(cond_ctype))) {
		val = norm_bool_storage(val, cond_ctype);
		reg = get_reg(&regclass_32);
		emit_move(val, reg, &bool_ctype, comment);
	} else if (cond_bits > 32) {
		unsigned int words = (store_alloc_bytes(cond_bits) + 3) / 4;
		unsigned int w;

		reg = get_reg(&regclass_32);
		emit_move(select_word_32(val, 0), reg, &int_ctype, comment);
		for (w = 1; w < words; w++)
			insn("orl", select_word_32(val, w), reg, NULL);
		clear_reg_cache(reg->reg);
	} else if (allow_cache && !(cond_ctype && cond_ctype->bit_size <= 16)) {
		reg = get_reg_value(val, &regclass_32);
	} else {
		reg = get_reg(&regclass_32);
		emit_move(val, reg, cond_ctype, comment);
	}
	return reg;
}

static int emit_conditional_test(struct expression *cond_expr,
				 struct storage *val)
{
	struct storage *reg;
	struct storage *target_val;
	int target_false;

	/* load result into a 32-bit register */
	emit_comment("begin if/conditional");
	reg = emit_cond_test_to_reg(cond_expr, val, "reload register", true);

	/* compare result with zero */
	insn("test", reg, reg, NULL);
	put_reg(reg);

	/* create conditional-failed label to jump to */
	target_false = new_label();
	target_val = new_storage(STOR_LABEL);
	target_val->label = target_false;
	insn("jz", target_val, NULL, NULL);

	return target_false;
}

static int emit_conditional_end(int target_false)
{
	struct storage *cond_end_st;
	int cond_end;

	/* finished generating code for if-true statement.
	 * add a jump-to-end jump to avoid falling through
	 * to the if-false statement code.
	 */
	cond_end = new_label();
	cond_end_st = new_storage(STOR_LABEL);
	cond_end_st->label = cond_end;
	insn("jmp", cond_end_st, NULL, NULL);

	/* if we have both if-true and if-false statements,
	 * the failed-conditional case will fall through to here
	 */
	emit_label(target_false, NULL);

	return cond_end;
}

static void emit_if_conditional(struct statement *stmt)
{
	struct storage *val;
	int cond_end;

	/* emit test portion of conditional */
	val = x86_expression(stmt->if_conditional);
	cond_end = emit_conditional_test(stmt->if_conditional, val);

	/* emit if-true statement */
	x86_statement(stmt->if_true);

	/* emit if-false statement, if present */
	if (stmt->if_false) {
		cond_end = emit_conditional_end(cond_end);
		x86_statement(stmt->if_false);
	}

	/* end of conditional; jump target for if-true branch */
	emit_label(cond_end, "end if");
}

static void emit_norm_128_bitint(struct storage *addr, struct symbol *ctype)
{
	int width = effective_int_width(ctype);
	int is_signed;
	unsigned int nwords, word, rem, w;

	if (!ctype || ctype->bit_size <= 64 || width <= 64 || width >= ctype->bit_size)
		return;
	nwords = store_alloc_bytes(ctype->bit_size) / 4;
	is_signed = is_signed_type(ctype);
	word = (unsigned int)(width - 1) / 32;
	rem = (unsigned int)width - word * 32;

	if (rem < 32 || (is_signed && word + 1 < nwords)) {
		struct storage *eax = get_hardreg(hardreg_storage_table + EAX, 1);

		clear_reg_cache(REG_EAX->reg);
		emit_move(offset_storage(addr, word * 4), REG_EAX, &int_ctype, NULL);
		if (rem < 32) {
			if (is_signed) {
				insn("shll", new_val(32 - rem), REG_EAX, NULL);
				insn("sarl", new_val(32 - rem), REG_EAX, NULL);
			} else {
				insn("andl", new_val((1ULL << rem) - 1), REG_EAX, NULL);
			}
			clear_reg_cache(REG_EAX->reg);
			emit_move(REG_EAX, offset_storage(addr, word * 4), &int_ctype, NULL);
		}
		if (is_signed && word + 1 < nwords) {
			insn("sarl", new_val(31), REG_EAX, NULL);
			clear_reg_cache(REG_EAX->reg);
			for (w = word + 1; w < nwords; w++)
				emit_move(REG_EAX, offset_storage(addr, w * 4),
					  &int_ctype, NULL);
		}
		put_reg(eax);
	}
	if (!is_signed) {
		for (w = word + 1; w < nwords; w++)
			emit_move(new_val(0), offset_storage(addr, w * 4),
				  &int_ctype, NULL);
	}
}

static bool is_indirect_lvalue(struct expression *expr);
static struct storage *emit_indir_load(struct storage *ptr, struct symbol *ctype);
static void emit_indir_store(struct storage *ptr, struct storage *val,
			     struct symbol *ctype);

static struct storage *emit_inc_dec(struct expression *expr, int postop)
{
	struct storage *addr, *indir_ptr = NULL;
	struct storage *retval;
	char opname[16];

	if (!expr->ctype || expr->ctype == &bad_ctype)
		return NULL;
	if (is_bitfield_lvalue(expr->unop))
		return emit_bitfield_inc_dec(expr, postop);
	if (is_indirect_lvalue(expr->unop)) {
		indir_ptr = x86_expression(expr->unop->unop);
		if (!indir_ptr)
			return NULL;
		addr = emit_indir_load(indir_ptr, expr->ctype);
	} else {
		addr = x86_address_gen(expr->unop);
	}
	if (!addr)
		return NULL;

	strcpy(opname, opbits(expr->op == SPECIAL_INCREMENT ? "inc" : "dec",
			      expr->ctype->bit_size));

	if (postop) {
		struct storage *new = stack_alloc(store_alloc_bytes(expr->ctype->bit_size));

		new->ctype = expr->ctype;
		emit_copy(new, addr, expr->unop->ctype);

		retval = new;
	} else
		retval = addr;

	if (addr->reg && addr->reg->contains == addr)
		addr->reg->contains = NULL;
	addr->reg = NULL;
	addr->norm_ctype = NULL;

	if (is_bool_underlying_type(expr->ctype)) {
		if (expr->op == SPECIAL_INCREMENT)
			emit_move(new_val(1), addr, &bool_ctype, NULL);
		else
			insn("xorb", new_val(1), addr, NULL);
		if (indir_ptr)
			emit_indir_store(indir_ptr, addr, expr->ctype);
		return retval;
	}

	if (is_ptr_type(expr->ctype)) {
		struct symbol *pt = expr->ctype->type == SYM_NODE ?
				    expr->ctype->ctype.base_type : expr->ctype;
		struct symbol *elem = pt ? pt->ctype.base_type : NULL;
		int step = (elem && elem->bit_size > 0) ?
			   bits_to_bytes(elem->bit_size) : 1;

		if (step > 1) {
			const char *op0 = expr->op == SPECIAL_INCREMENT ? "addl" : "subl";
			const char *op1 = expr->op == SPECIAL_INCREMENT ? "adcl" : "sbbl";

			if (expr->ctype->bit_size >= 64 && is_mem_storage(addr) &&
			    (addr->type != STOR_PSEUDO || addr->size >= 8)) {
				insn(op0, new_val(step), offset_storage(addr, 0), NULL);
				insn(op1, new_val(0), offset_storage(addr, 4), NULL);
			} else {
				insn(op0, new_val(step), addr, NULL);
			}
			if (indir_ptr)
				emit_indir_store(indir_ptr, addr, expr->ctype);
			return retval;
		}
	}

	if (expr->ctype->bit_size >= 64 && is_mem_storage(addr)) {
		unsigned int words = expr->ctype->bit_size / 32;
		unsigned int max_words = addr->type == STOR_PSEUDO ?
					 (unsigned int)addr->size / 4 : words;
		unsigned int w;

		if (words > max_words)
			words = max_words;
		if (words >= 2) {
			const char *op0 = expr->op == SPECIAL_INCREMENT ? "addl" : "subl";
			const char *op1 = expr->op == SPECIAL_INCREMENT ? "adcl" : "sbbl";

			insn(op0, new_val(1), offset_storage(addr, 0), NULL);
			for (w = 1; w < words; w++)
				insn(op1, new_val(0), offset_storage(addr, w * 4), NULL);
			if (expr->ctype->bit_size == 64 &&
			    effective_int_width(expr->ctype) > 32 &&
			    effective_int_width(expr->ctype) < 64) {
				struct storage *hi = offset_storage(addr, 4);

				emit_move(hi, REG_EAX, &int_ctype, NULL);
				emit_norm_hi32_bitint(REG_EAX, expr->ctype);
				emit_move(REG_EAX, hi, &int_ctype, NULL);
			} else if (expr->ctype->bit_size > 64 &&
				   words == store_alloc_bytes(expr->ctype->bit_size) / 4 &&
				   effective_int_width(expr->ctype) > 64 &&
				   effective_int_width(expr->ctype) < expr->ctype->bit_size) {
				emit_norm_128_bitint(addr, expr->ctype);
			}
			if (indir_ptr)
				emit_indir_store(indir_ptr, addr, expr->ctype);
			return retval;
		}
	}

	if (expr->ctype->bit_size > 32)
		strcpy(opname, expr->op == SPECIAL_INCREMENT ? "incl" : "decl");
	insn(opname, addr, NULL, NULL);
	if (is_bitint_type(expr->ctype) && expr->ctype->bit_size <= 32 &&
	    effective_int_width(expr->ctype) > 0 &&
	    effective_int_width(expr->ctype) < expr->ctype->bit_size) {
		struct storage *eax = get_hardreg(hardreg_storage_table + EAX, 1);

		emit_move(addr, REG_EAX, expr->ctype, NULL);
		emit_move(REG_EAX, addr, expr->ctype, NULL);
		put_reg(eax);
	}
	if (indir_ptr)
		emit_indir_store(indir_ptr, addr, expr->ctype);

	return retval;
}

static struct storage *emit_postop(struct expression *expr)
{
	return emit_inc_dec(expr, 1);
}

static void invalidate_reg_cache(void)
{
	int i;

	for (i = 0; i < (int)ARRAY_SIZE(reg_info_table); i++) {
		if (reg_info_table[i].contains) {
			if (reg_info_table[i].contains->reg == &reg_info_table[i])
				reg_info_table[i].contains->reg = NULL;
			reg_info_table[i].contains = NULL;
		}
	}
}

static struct storage *emit_return_stmt(struct statement *stmt)
{
	struct function *f = current_func;
	struct expression *expr = stmt->ret_value;
	struct storage *val = NULL, *jmplbl;
	struct inline_ret_frame *irf;

	for (irf = f->inline_ret_stack; irf; irf = irf->next) {
		if (irf->ret_sym == stmt->ret_target) {
			if (expr && expr->ctype) {
				val = x86_expression(expr);
				if (val && irf->ret_slot) {
					if (is_mem_storage(val) ||
					    (val->type == STOR_VALUE &&
					     expr->ctype->bit_size > 32)) {
						emit_copy(irf->ret_slot, val,
							  expr->ctype);
					} else {
						if (val->type != STOR_VALUE &&
						    is_sub32_bitint(
								expr->ctype))
							val = norm_bitint_storage(
								val,
								expr->ctype,
								expr->ctype);
						emit_move(val, irf->ret_slot,
							  expr->ctype,
							  "inline return");
					}
				}
			}
			jmplbl = new_storage(STOR_LABEL);
			jmplbl->label = irf->ret_label;
			insn("jmp", jmplbl, NULL, NULL);
			return irf->ret_slot;
		}
	}

	if (expr && expr->ctype) {
		val = x86_expression(expr);
		if (val) {
			if (f->has_sret) {
				if (expr->ctype->bit_size > 0)
					emit_indir_store(f->sret_storage, val,
							 expr->ctype);
			} else if (expr->ctype->bit_size == 64) {
				if (is_mem_storage(val) &&
				    (val->type != STOR_PSEUDO || val->size >= 8)) {
					emit_move(offset_storage(val, 0), REG_EAX,
						  &uint_ctype, "return low");
					emit_move(offset_storage(val, 4), REG_EDX,
						  &uint_ctype, "return high");
				} else if (val->type == STOR_VALUE) {
					long long sv = val->ctype ?
						extend_value(val->value, val->ctype) :
						val->value;
					unsigned long long v =
						(unsigned long long)extend_value(sv, expr->ctype);
					emit_move(new_val((long long)(unsigned int)v),
						  REG_EAX, &uint_ctype, "return low");
					emit_move(new_val((long long)(unsigned int)(v >> 32)),
						  REG_EDX, &uint_ctype, "return high");
				} else {
					emit_move(val, REG_EAX, &uint_ctype, "return low");
					if (is_signed_type(expr->ctype))
						insn("cltd", NULL, NULL, "return high");
					else
						emit_move(new_val(0), REG_EDX,
							  &uint_ctype, "return high");
				}
			} else {
				emit_move(val, REG_EAX, expr->ctype, "return");
			}
		}
	}

	jmplbl = new_storage(STOR_LABEL);
	jmplbl->label = f->ret_target;
	insn("jmp", jmplbl, NULL, NULL);

	return val;
}

static struct storage *emit_conditional_expr(struct expression *expr)
{
	struct storage *cond, *stot = NULL, *stof = NULL;
	struct storage *new = stack_alloc(expr->ctype ?
					  store_alloc_bytes(expr->ctype->bit_size) : 0);
	int target_false, cond_end;

	new->ctype = expr->ctype;

	/* evaluate conditional */
	cond = x86_expression(expr->conditional);
	target_false = emit_conditional_test(expr->conditional, cond);

	/* handle if-true part of the expression */
	stot = expr->cond_true ? x86_expression(expr->cond_true) : cond;

	emit_copy(new, stot, expr->ctype);

	cond_end = emit_conditional_end(target_false);

	/* handle if-false part of the expression */
	stof = x86_expression(expr->cond_false);

	emit_copy(new, stof, expr->ctype);

	/* end of conditional; jump target for if-true branch */
	emit_label(cond_end, "end conditional");

	return new;
}

static struct storage *select_half_64(struct storage *s, int hi)
{
	if (s->type == STOR_VALUE) {
		unsigned long long v = s->ctype ?
			(unsigned long long)extend_value(s->value, s->ctype) :
			(unsigned long long)s->value;
		return new_val((unsigned int)(hi ? (v >> 32) : v));
	}
	if (is_mem_storage(s) && (s->type != STOR_PSEUDO || s->size >= 8))
		return offset_storage(s, hi ? 4 : 0);
	return hi ? new_val(0) : s;
}

static struct storage *select_word_32(struct storage *s, unsigned int word)
{
	if (word < 2)
		return select_half_64(s, (int)word);
	if (s->type == STOR_VALUE) {
		unsigned long long v_hi = s->value_hi;

		if (s->ctype) {
			int width = effective_int_width(s->ctype);
			int is_signed = is_signed_type(s->ctype);

			if (width > 64 && width < 128) {
				if (s->value_neg && !v_hi && (long long)s->value < 0)
					v_hi = ~0ULL;
				v_hi = (unsigned long long)bits_extend(
					(long long)v_hi, width - 64, is_signed);
			} else if (width <= 64)
				v_hi = (is_signed &&
					extend_value(s->value, s->ctype) < 0) ?
				       ~0ULL : 0ULL;
			else if (s->value_neg && !v_hi && (long long)s->value < 0)
				v_hi = ~0ULL;
		}
		return new_val((unsigned int)(word == 3 ? (v_hi >> 32) : v_hi));
	}
	if (is_mem_storage(s) && (s->type != STOR_PSEUDO ||
				  (unsigned int)s->size >= (word + 1) * 4))
		return offset_storage(s, (int)(word * 4));
	return new_val(0);
}

static struct storage *emit_select_expr(struct expression *expr)
{
	struct storage *cond = x86_expression(expr->conditional);
	struct storage *stot = expr->cond_true ? x86_expression(expr->cond_true) : cond;
	struct storage *stof = x86_expression(expr->cond_false);
	struct regclass *res_class;
	struct storage *reg_cond, *reg_true, *reg_false;
	struct storage *new;

	if (!cond || !stot || !stof)
		return NULL;

	new = stack_alloc(expr->ctype ? store_alloc_bytes(expr->ctype->bit_size) : 4);
	new->ctype = expr->ctype;
	if (expr->ctype && expr->ctype->bit_size <= 0)
		return new;
	res_class = (expr->ctype && expr->ctype->bit_size > 0 &&
		     expr->ctype->bit_size <= 8) ?
		    &regclass_32_8 : &regclass_32;

	emit_comment("begin SELECT");
	reg_cond = emit_cond_test_to_reg(expr->conditional, cond,
					 "reload register", true);
	if (expr->ctype && (expr->ctype->bit_size > 32 ||
			    (is_agg_ctype(expr->ctype) &&
			     expr->ctype->bit_size != 8 &&
			     expr->ctype->bit_size != 16 &&
			     expr->ctype->bit_size != 32))) {
		unsigned int nbytes = bits_to_bytes(expr->ctype->bit_size);
		unsigned int off = 0;

		while (off < nbytes) {
			unsigned int rem = nbytes - off;
			struct storage *th, *fh, *dst, *store_reg;
			struct symbol *chunk_ctype;
			struct regclass *chunk_class;
			unsigned int step;

			if (rem >= 4) {
				unsigned int w = off / 4;

				step = 4;
				th = select_word_32(stot, w);
				fh = select_word_32(stof, w);
				chunk_ctype = &int_ctype;
				chunk_class = &regclass_32;
			} else if (rem >= 2) {
				step = 2;
				th = (is_mem_storage(stot) &&
				      (stot->type != STOR_PSEUDO ||
				       (unsigned int)stot->size >= off + 2)) ?
				     offset_storage(stot, (int)off) : new_val(0);
				fh = (is_mem_storage(stof) &&
				      (stof->type != STOR_PSEUDO ||
				       (unsigned int)stof->size >= off + 2)) ?
				     offset_storage(stof, (int)off) : new_val(0);
				chunk_ctype = &ushort_ctype;
				chunk_class = &regclass_32;
			} else {
				step = 1;
				th = (is_mem_storage(stot) &&
				      (stot->type != STOR_PSEUDO ||
				       (unsigned int)stot->size >= off + 1)) ?
				     offset_storage(stot, (int)off) : new_val(0);
				fh = (is_mem_storage(stof) &&
				      (stof->type != STOR_PSEUDO ||
				       (unsigned int)stof->size >= off + 1)) ?
				     offset_storage(stof, (int)off) : new_val(0);
				chunk_ctype = &uchar_ctype;
				chunk_class = &regclass_32_8;
			}

			reg_true = get_reg(chunk_class);
			emit_move(th, reg_true, chunk_ctype, NULL);
			reg_false = get_reg(&regclass_32);
			emit_move(fh, reg_false, chunk_ctype, NULL);
			insn("test", reg_cond, reg_cond, NULL);
			insn("cmovz", reg_false, reg_true, NULL);
			clear_reg_cache(reg_true->reg);
			dst = offset_storage(new, (int)off);
			if (step == 4)
				store_reg = reg_true;
			else if (step == 2)
				store_reg = word_reg(reg_true);
			else
				store_reg = byte_reg(reg_true);
			emit_move(store_reg, dst, chunk_ctype, NULL);
			clear_reg_cache(store_reg->reg);
			put_reg(reg_true);
			put_reg(reg_false);
			off += step;
		}
		put_reg(reg_cond);
	} else {
		reg_true = get_reg_value_typed(stot, res_class,
					       expr->cond_true ?
					       expr->cond_true->ctype :
					       (expr->conditional ?
						expr->conditional->ctype : NULL));
		reg_false = get_reg_value_typed(stof, &regclass_32,
						expr->cond_false ?
						expr->cond_false->ctype : NULL);

		/*
		 * Do the actual select: check the conditional for zero,
		 * move false over true if zero
		 */
		insn("test", reg_cond, reg_cond, NULL);
		insn("cmovz", reg_false, reg_true, NULL);
		clear_reg_cache(reg_true->reg);

		/* Store it back */
		emit_move(reg_true, new, expr->ctype, NULL);
		put_reg(reg_cond);
		put_reg(reg_true);
		put_reg(reg_false);
	}
	emit_comment("end SELECT");
	return new;
}

static void emit_local_init_list(struct symbol_private *priv,
				 struct symbol *sym);

static bool is_local_init_list(struct symbol *sym, struct expression *expr)
{
	if (!expr)
		return false;
	if (expr->type == EXPR_INITIALIZER)
		return true;
	return !sym->string && sym->ctype.base_type && is_array_type(sym) &&
	       array_init_string(expr);
}

static int needs_local_slot(struct symbol *sym, struct expression *expr,
			    struct storage *new)
{
	struct symbol *btype = sym->ctype.base_type;
	bool is_array = btype && btype->type == SYM_ARRAY;
	bool is_sym_load = expr && expr->type == EXPR_PREOP && expr->op == '*' &&
			   expr->unop && expr->unop->type == EXPR_SYMBOL;

	if (!new || is_array)
		return 0;
	if ((new->type == STOR_VALUE || new->type == STOR_LABEL ||
	     new->type == STOR_LABELSYM ||
	     (new->type == STOR_SYM && (new->flags & STOR_LABEL_VAL))) &&
	    (sym->ctype.modifiers & (MOD_ASSIGNED | MOD_ADDRESSABLE)))
		return 1;
	if (new->type == STOR_ARG)
		return 1;
	if (new->type == STOR_SYM && !(new->flags & STOR_LABEL_VAL))
		return 1;
	if (new->type == STOR_PSEUDO &&
	    (is_sym_load || (new->flags & STOR_SYM_SLOT)))
		return 1;
	return 0;
}

static void assign_local_storage(struct symbol_private *priv,
				 struct storage *new, struct symbol *sym)
{
	if (priv->addr && new && new != priv->addr &&
	    (priv->addr->type == STOR_PSEUDO ||
	     priv->addr->type == STOR_ARG ||
	     priv->addr->type == STOR_SYM)) {
		switch (new->type) {
		case STOR_PSEUDO:
		case STOR_ARG:
			emit_copy(priv->addr, new, sym);
			break;
		case STOR_SYM:
			if (new->flags & STOR_LABEL_VAL)
				emit_move(new, priv->addr, sym, NULL);
			else
				emit_copy(priv->addr, new, sym);
			break;
		case STOR_VALUE:
			if (sym && sym->bit_size > 32) {
				emit_copy(priv->addr, new, sym);
				break;
			}
			/* fall through */
		case STOR_REG:
		case STOR_LABEL:
		case STOR_LABELSYM:
			emit_move(new, priv->addr, sym, NULL);
			break;
		default:
			priv->addr = new;
			break;
		}
	} else {
		priv->addr = new;
	}
}

static struct storage *emit_symbol_expr_init(struct symbol *sym)
{
	struct expression *expr;
	struct symbol_private *priv;

	if (!sym)
		return NULL;

	priv = sym->aux;
	if (priv == NULL) {
		if (is_rodata_string_sym(sym)) {
			emit_unit_rodata_string(sym);
			priv = sym->aux;
			return priv->addr;
		}
		if (is_unit_symbol(sym)) {
			stor_sym_init(sym);
			priv = sym->aux;
			return priv->addr;
		}
		if (emit_local_static_scalar(sym) ||
		    emit_local_static_array(sym)) {
			priv = sym->aux;
			return priv->addr;
		}

		expr = sym->initializer;
		priv = xcalloc(1, sizeof(*priv));
		sym->aux = priv;
		add_ptr_list(&current_func->sym_list, sym);

		if (is_local_init_list(sym, expr)) {
			emit_local_init_list(priv, sym);
		} else if (expr == NULL) {
			/*
			 * degenerate() creates anonymous temporaries without
			 * an initializer, e.g. for make_s().arr[0]. Give them
			 * a slot that is large enough for the whole object.
			 */
			unsigned int bytes = store_alloc_bytes(sym->bit_size);
			struct storage *new = stack_alloc(bytes ?: 4);

			new->ctype = sym;
			if (sym->ident)
				fprintf(stderr, "FIXME! no value for symbol %s.  creating pseudo %d (stack offset %d)\n",
					show_ident(sym->ident),
					new->pseudo, new->pseudo * 4);
			priv->addr = new;
		} else {
			struct storage *new = x86_expression(expr);

			if (!priv->addr && needs_local_slot(sym, expr, new)) {
				priv->addr = stack_alloc(store_alloc_bytes(sym->bit_size) ?: 4);
				priv->addr->ctype = sym;
			}
			assign_local_storage(priv, new, sym);
			if (priv->addr && priv->addr->type == STOR_PSEUDO) {
				priv->addr->flags |= STOR_SYM_SLOT;
				priv->addr->ctype = sym;
			}
		}
	} else if (!priv->addr) {
		priv->addr = stack_alloc(store_alloc_bytes(sym->bit_size) ?: 4);
		priv->addr->flags |= STOR_SYM_SLOT;
		priv->addr->ctype = sym;
	}

	return priv->addr;
}

static struct storage *emit_symbol_address(struct symbol *sym)
{
	struct storage *stor = emit_symbol_expr_init(sym);

	if (!stor)
		return NULL;
	if (stor->type == STOR_SYM && !(stor->flags & STOR_LABEL_VAL)) {
		struct storage *addr = new_storage(STOR_SYM);
		addr->sym = stor->sym;
		addr->sym_label = stor->sym_label;
		addr->byte_offset = stor->byte_offset;
		addr->flags = STOR_LABEL_VAL;
		return addr;
	}
	if (stor->type == STOR_PSEUDO || stor->type == STOR_ARG) {
		struct storage *slot = stack_alloc(4);
		clear_reg_cache(REG_EAX->reg);
		insn("leal", stor, REG_EAX, "address of local");
		emit_move(REG_EAX, slot, NULL, NULL);
		return slot;
	}
	return stor;
}

static struct storage *emit_string_expr(struct expression *expr)
{
	struct function *f = current_func;
	int label = new_label();
	struct storage *new;

	unsigned int wide_bytes = 0;

	if (expr->wide)
		wide_bytes = wide_string_elem_bytes(expr->ctype) ?: 4;
	push_cstring(f, expr->string, label, wide_bytes);

	new = new_storage(STOR_LABEL);
	new->label = label;
	new->flags = STOR_LABEL_VAL;
	return new;
}

static void emit_norm_sub32_bitint(struct storage *reg, struct symbol *ctype)
{
	int width;

	if (!ctype || !is_bitint_type(ctype) || ctype->bit_size > 32)
		return;
	width = effective_int_width(ctype);
	if (width <= 0 || width >= 32)
		return;
	if (is_signed_type(ctype)) {
		unsigned int shift = (unsigned int)(32 - width);

		insn("shll", new_val(shift), reg, NULL);
		insn("sarl", new_val(shift), reg, NULL);
	} else {
		insn("andl", new_val((1ULL << width) - 1), reg, NULL);
	}
	clear_reg_cache(reg->reg);
}

static void emit_norm_hi32_bitint(struct storage *reg, struct symbol *ctype)
{
	int width;

	if (!ctype || ctype->bit_size != 64 || is_float_type(ctype))
		return;
	width = effective_int_width(ctype);
	if (width <= 32 || width >= 64)
		return;
	if (is_signed_type(ctype)) {
		unsigned int shift = (unsigned int)(64 - width);

		insn("shll", new_val(shift), reg, NULL);
		insn("sarl", new_val(shift), reg, NULL);
	} else {
		unsigned int rem = (unsigned int)(width - 32);

		insn("andl", new_val((1ULL << rem) - 1), reg, NULL);
	}
	clear_reg_cache(reg->reg);
}

static void stor_value_words(struct storage *s, struct symbol *ctype,
			     unsigned int w[4])
{
	long long lo = s->value;
	unsigned long long hi = s->value_hi;
	struct symbol *t = ctype ? ctype : s->ctype;

	if (t) {
		int width = effective_int_width(t);
		int is_signed = is_signed_type(t);

		if (width > 0 && width < 64) {
			lo = bits_extend(lo, width, is_signed);
			hi = (is_signed && lo < 0) ? ~0ULL : 0ULL;
		} else if (width == 64) {
			hi = (is_signed && lo < 0) ? ~0ULL : 0ULL;
		} else if (width > 64 && width < 128) {
			if (s->value_neg && !hi && lo < 0)
				hi = ~0ULL;
			hi = (unsigned long long)bits_extend(
				(long long)hi, width - 64, is_signed);
		} else if (width >= 128) {
			if (s->value_neg && !hi && lo < 0)
				hi = ~0ULL;
		}
	}
	w[0] = (unsigned int)(unsigned long long)lo;
	w[1] = (unsigned int)((unsigned long long)lo >> 32);
	w[2] = (unsigned int)hi;
	w[3] = (unsigned int)(hi >> 32);
}

static struct storage *emit_cast_expr(struct expression *expr)
{
	struct symbol *old_type, *new_type;
	struct storage *op = x86_expression(expr->cast_expression);
	int oldbits, newbits, new_width;
	bool need_subwidth;
	struct storage *new;

	if (!op || !expr->cast_expression)
		return op;
	old_type = expr->cast_expression->ctype;
	new_type = expr->cast_type;
	if (!old_type || !new_type)
		return op;

	oldbits = old_type->bit_size;
	newbits = new_type->bit_size;
	new_width = effective_int_width(new_type);
	need_subwidth = new_width > 0 && new_width < newbits &&
			!is_float_type(new_type) &&
			get_sym_type(new_type) != SYM_PTR;
	if (oldbits <= 0 || (oldbits >= newbits && !need_subwidth) ||
	    (newbits > 0 && is_bool_underlying_type(new_type))) {
		if (op->type == STOR_VALUE && newbits > 0 &&
		    !is_float_type(new_type)) {
			unsigned int sv_w[4];
			long long lo;
			unsigned long long hi;
			struct storage *nv;

			stor_value_words(op, old_type, sv_w);
			lo = (long long)(((unsigned long long)sv_w[1] << 32) |
					 sv_w[0]);
			hi = ((unsigned long long)sv_w[3] << 32) | sv_w[2];
			if (is_bool_underlying_type(new_type)) {
				nv = new_val((lo != 0 || hi != 0) ? 1 : 0);
				nv->ctype = new_type;
				return nv;
			}
			if (newbits <= 32) {
				int width = (new_width > 0 && new_width <= 32) ?
					    new_width : newbits;
				long long val = bits_extend(lo, width,
							    is_signed_type(new_type));

				nv = new_val(val);
				nv->ctype = new_type;
				return nv;
			}
			if (newbits == 64) {
				nv = new_val(lo);
				nv->ctype = new_type;
				return nv;
			}
			if (newbits > 64 && newbits <= 128) {
				int width = new_width > 0 ? new_width : newbits;
				int is_signed = is_signed_type(new_type);

				if (width > 64 && width < 128)
					hi = (unsigned long long)bits_extend(
						(long long)hi, width - 64,
						is_signed);
				nv = new_val(lo);
				nv->value_hi = hi;
				nv->value_neg = is_signed && (long long)hi < 0;
				nv->ctype = new_type;
				return nv;
			}
		}
		if (newbits > 0 && is_bool_underlying_type(new_type))
			return norm_bool_storage(op, old_type);
		if (!is_void_type(new_type) && newbits > 0 &&
		    is_subcontainer_bitint(old_type) &&
		    !is_float_type(new_type))
			return norm_bitint_storage(op, old_type, old_type);
		return op;
	}

	if (newbits >= 64 &&
	    (oldbits <= 64 || is_mem_storage(op) || op->type == STOR_VALUE)) {
		struct storage *eax_edx;
		int old_signed = is_signed_type(old_type);
		int new_signed = is_signed_type(new_type);
		unsigned int old_bytes = store_alloc_bytes(oldbits);
		unsigned int nbytes = store_alloc_bytes(newbits);
		unsigned int sv_w[4] = { 0 };
		unsigned int off, src_end;

		if (oldbits >= 64 && op->type != STOR_VALUE &&
		    !is_float_type(new_type) &&
		    is_subcontainer_bitint(old_type) &&
		    (oldbits < newbits ||
		     effective_int_width(old_type) < new_width))
			op = norm_bitint_storage(op, old_type, old_type);
		eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);
		if (op->type == STOR_VALUE)
			stor_value_words(op, old_type, sv_w);
		new = stack_alloc(nbytes);
		new->ctype = new_type;
		if (oldbits >= 64) {
			struct storage *lo0 = op->type == STOR_VALUE ?
				new_val((int)sv_w[0]) : select_half_64(op, 0);
			struct storage *lo1 = op->type == STOR_VALUE ?
				new_val((int)sv_w[1]) : select_half_64(op, 1);

			emit_move(lo0, REG_EAX, &int_ctype, "begin cast ..");
			emit_move(REG_EAX, offset_storage(new, 0), &int_ctype, NULL);
			emit_move(lo1, REG_EAX, &int_ctype, NULL);
			if (need_subwidth && new_width > 32 && new_width < 64) {
				unsigned int rem = (unsigned int)new_width - 32;

				if (new_signed) {
					insn("shll", new_val(32 - rem), REG_EAX, NULL);
					insn("sarl", new_val(32 - rem), REG_EAX, NULL);
				} else {
					insn("andl", new_val((1ULL << rem) - 1), REG_EAX, NULL);
				}
				clear_reg_cache(REG_EAX->reg);
			}
			emit_move(REG_EAX, offset_storage(new, 4), &int_ctype, NULL);
			src_end = 8;
		} else {
			if (op->type == STOR_VALUE)
				emit_move(new_val((int)sv_w[0]), REG_EAX,
					  &int_ctype, "begin cast ..");
			else
				emit_move(op, REG_EAX, old_type, "begin cast ..");
			emit_move(REG_EAX, offset_storage(new, 0), &int_ctype, NULL);
			src_end = 4;
		}
		if (old_bytes <= src_end) {
			if (old_signed)
				insn("cltd", NULL, NULL, NULL);
			else
				emit_move(new_val(0), REG_EDX, NULL, NULL);
			clear_reg_cache(REG_EDX->reg);
		}
		for (off = src_end; off < nbytes; off += 4) {
			unsigned int bit_lo = off * 8;
			unsigned int bit_hi = bit_lo + 32;
			const char *comment = off + 4 >= nbytes ? ".... end cast" : NULL;

			if (need_subwidth && (unsigned int)new_width <= bit_lo) {
				if (!new_signed) {
					emit_move(new_val(0), REG_EDX, NULL, NULL);
					clear_reg_cache(REG_EDX->reg);
				}
			} else {
				if (off >= old_bytes && off - 4 < old_bytes &&
				    old_bytes > src_end) {
					/* extend the last source word */
					if (old_signed)
						insn("sarl", new_val(31), REG_EDX, NULL);
					else
						emit_move(new_val(0), REG_EDX, NULL, NULL);
					clear_reg_cache(REG_EDX->reg);
				}
				if (off < old_bytes && is_mem_storage(op)) {
					emit_move(offset_storage(op, off), REG_EDX,
						  &int_ctype, NULL);
					clear_reg_cache(REG_EDX->reg);
				} else if (off < old_bytes &&
					   op->type == STOR_VALUE &&
					   off / 4 < 4) {
					emit_move(new_val((int)sv_w[off / 4]),
						  REG_EDX, &int_ctype, NULL);
					clear_reg_cache(REG_EDX->reg);
				}
				if (need_subwidth && (unsigned int)new_width < bit_hi) {
					unsigned int rem = (unsigned int)new_width - bit_lo;

					if (new_signed) {
						insn("shll", new_val(32 - rem), REG_EDX, NULL);
						insn("sarl", new_val(32 - rem), REG_EDX, NULL);
						clear_reg_cache(REG_EDX->reg);
						emit_move(REG_EDX, offset_storage(new, off),
							  &int_ctype, comment);
						if (off + 4 < nbytes) {
							insn("sarl", new_val(31), REG_EDX, NULL);
							clear_reg_cache(REG_EDX->reg);
						}
						continue;
					} else {
						insn("andl", new_val((1ULL << rem) - 1), REG_EDX, NULL);
						clear_reg_cache(REG_EDX->reg);
					}
				} else if (need_subwidth && new_signed &&
					   (unsigned int)new_width == bit_hi) {
					emit_move(REG_EDX, offset_storage(new, off),
						  &int_ctype, comment);
					if (off + 4 < nbytes) {
						insn("sarl", new_val(31), REG_EDX, NULL);
						clear_reg_cache(REG_EDX->reg);
					}
					continue;
				}
			}
			emit_move(REG_EDX, offset_storage(new, off), &int_ctype, comment);
		}
		put_reg(eax_edx);
		return new;
	}

	if (oldbits >= 64)
		emit_move(select_half_64(op, 0), REG_EAX, &int_ctype, "begin cast ..");
	else
		emit_move(op, REG_EAX, old_type, "begin cast ..");

	if (need_subwidth && new_width < 32) {
		if (is_signed_type(new_type)) {
			insn("shll", new_val(32 - new_width), REG_EAX, NULL);
			insn("sarl", new_val(32 - new_width), REG_EAX, NULL);
		} else {
			insn("andl", new_val((1ULL << new_width) - 1), REG_EAX, NULL);
		}
		clear_reg_cache(REG_EAX->reg);
	}

	new = stack_alloc(store_alloc_bytes(newbits));
	new->ctype = new_type;
	emit_move(REG_EAX, new, new_type, ".... end cast");

	return new;
}

static struct storage *emit_regular_preop(struct expression *expr)
{
	struct storage *target = x86_expression(expr->unop);
	struct storage *val, *new;
	const char *opname = NULL;
	int unop_bits = (expr->unop && expr->unop->ctype) ?
			expr->unop->ctype->bit_size : 0;
	bool is64_res = expr->ctype && expr->ctype->bit_size == 64;

	if (!target)
		return NULL;
	new = stack_alloc((expr->ctype && expr->ctype->bit_size > 32) ?
			  store_alloc_bytes(expr->ctype->bit_size) : 4);
	new->ctype = expr->ctype;

	switch (expr->op) {
	case '!': {
		bool bool_norm = expr->unop && expr->unop->ctype &&
			(is_subcontainer_bitint(expr->unop->ctype) ||
			 is_float_type(expr->unop->ctype));

		if (bool_norm)
			target = norm_bool_storage(target, expr->unop->ctype);
		val = new_storage(STOR_VALUE);
		emit_move(val, REG_EDX, NULL, NULL);
		if (bool_norm) {
			emit_move(target, REG_EAX, &bool_ctype, NULL);
		} else if (unop_bits > 32 && unop_bits <= 64) {
			emit_move(select_half_64(target, 0), REG_EAX, &int_ctype, NULL);
			insn("orl", select_half_64(target, 1), REG_EAX, NULL);
			clear_reg_cache(REG_EAX->reg);
		} else if (unop_bits > 64 && is_mem_storage(target)) {
			unsigned int nbytes = store_alloc_bytes(unop_bits);
			unsigned int off;

			emit_move(offset_storage(target, 0), REG_EAX, &int_ctype, NULL);
			for (off = 4; off < nbytes; off += 4)
				insn("orl", offset_storage(target, off), REG_EAX, NULL);
			clear_reg_cache(REG_EAX->reg);
		} else if (unop_bits > 64 && target->type == STOR_VALUE) {
			unsigned int sv_w[4];
			unsigned int nwords = store_alloc_bytes(unop_bits) / 4;
			unsigned int acc = 0;
			unsigned int w;

			stor_value_words(target, expr->unop->ctype, sv_w);
			if (nwords > 4)
				nwords = 4;
			for (w = 0; w < nwords; w++)
				acc |= sv_w[w];
			emit_move(new_val((int)acc), REG_EAX, &int_ctype, NULL);
		} else {
			emit_move(target, REG_EAX, expr->unop->ctype, NULL);
		}
		insn("test", REG_EAX, REG_EAX, NULL);
		insn("setz", REG_DL, NULL, NULL);
		clear_reg_cache(REG_EDX->reg);
		emit_move(REG_EDX, new, expr->ctype, NULL);

		break;
	}
	case '~':
		if (is64_res) {
			emit_move(select_half_64(target, 0), REG_EAX, &int_ctype, NULL);
			insn("notl", REG_EAX, NULL, NULL);
			clear_reg_cache(REG_EAX->reg);
			emit_move(REG_EAX, offset_storage(new, 0), &int_ctype, NULL);
			emit_move(select_half_64(target, 1), REG_EAX, &int_ctype, NULL);
			insn("notl", REG_EAX, NULL, NULL);
			clear_reg_cache(REG_EAX->reg);
			emit_norm_hi32_bitint(REG_EAX, expr->ctype);
			emit_move(REG_EAX, offset_storage(new, 4), &int_ctype, NULL);
			break;
		}
		if (expr->ctype && expr->ctype->bit_size > 64) {
			unsigned int words = store_alloc_bytes(expr->ctype->bit_size) / 4;
			unsigned int w;

			for (w = 0; w < words; w++) {
				emit_move(select_word_32(target, w), REG_EAX,
					  &int_ctype, NULL);
				insn("notl", REG_EAX, NULL, NULL);
				clear_reg_cache(REG_EAX->reg);
				emit_move(REG_EAX, offset_storage(new, (int)(w * 4)),
					  &int_ctype, NULL);
			}
			emit_norm_128_bitint(new, expr->ctype);
			break;
		}
		opname = "not";
	case '-':
		if (expr->op == '-' && is64_res) {
			emit_move(select_half_64(target, 0), REG_EAX, &int_ctype, NULL);
			emit_move(select_half_64(target, 1), REG_EDX, &int_ctype, NULL);
			insn("negl", REG_EAX, NULL, NULL);
			insn("adcl", new_val(0), REG_EDX, NULL);
			insn("negl", REG_EDX, NULL, NULL);
			clear_reg_cache(REG_EAX->reg);
			clear_reg_cache(REG_EDX->reg);
			emit_norm_hi32_bitint(REG_EDX, expr->ctype);
			emit_move(REG_EAX, offset_storage(new, 0), &int_ctype, NULL);
			emit_move(REG_EDX, offset_storage(new, 4), &int_ctype, NULL);
			break;
		}
		if (expr->op == '-' && expr->ctype && expr->ctype->bit_size > 64) {
			unsigned int words = store_alloc_bytes(expr->ctype->bit_size) / 4;
			unsigned int w;

			for (w = 0; w < words; w++) {
				clear_reg_cache(REG_EAX->reg);
				emit_move(new_val(0), REG_EAX, &int_ctype, NULL);
				insn(w == 0 ? "subl" : "sbbl",
				     select_word_32(target, w), REG_EAX, NULL);
				clear_reg_cache(REG_EAX->reg);
				emit_move(REG_EAX, offset_storage(new, (int)(w * 4)),
					  &int_ctype, NULL);
			}
			emit_norm_128_bitint(new, expr->ctype);
			break;
		}
		if (!opname)
			opname = "neg";
		emit_move(target, REG_EAX, expr->unop->ctype, NULL);
		insn(opname, REG_EAX, NULL, NULL);
		clear_reg_cache(REG_EAX->reg);
		emit_norm_sub32_bitint(REG_EAX, expr->ctype);
		emit_move(REG_EAX, new, expr->ctype, NULL);
		break;
	case '&':
		return NULL;
	default:
		warning(expr->pos, "unhandled preop '%s'", show_special(expr->op));
		return NULL;
	}

	return new;
}

static void emit_case_statement(struct statement *stmt)
{
	emit_labelsym(stmt->case_label, NULL);
	x86_statement(stmt->case_statement);
}

static void loopstk_push(int cont_lbl, int loop_bottom_lbl);
static void loopstk_pop(void);

static struct symbol *promote_switch_type(struct symbol *sw_type)
{
	if (!sw_type)
		return NULL;
	if (!is_bitint_type(sw_type) && sw_type->bit_size > 0 &&
	    sw_type->bit_size < bits_in_int)
		return &int_ctype;
	return sw_type;
}

static unsigned long long switch_case_value(struct expression *expr,
					    struct symbol *sw_type)
{
	long long v = expr->ctype ? extend_value(expr->value, expr->ctype) :
		      (long long)expr->value;

	if (sw_type)
		v = extend_value(v, sw_type);
	return (unsigned long long)v;
}

static struct storage *switch_word128(struct storage *val,
				      unsigned int sw_w[4], unsigned int w)
{
	if (is_mem_storage(val))
		return offset_storage(val, w * 4);
	return new_val((int)sw_w[w]);
}

static void switch_case_words128(struct expression *expr,
				 struct symbol *sw_type, unsigned int out[4])
{
	long long lo = 0;
	unsigned long long hi = 0;

	if (!eval_scalar_init_val(expr, &lo, &hi, 0)) {
		lo = (long long)expr->value;
		hi = expr->value_hi;
	}
	apply_scalar_cast_step(sw_type, &lo, &hi);
	out[0] = (unsigned int)(unsigned long long)lo;
	out[1] = (unsigned int)((unsigned long long)lo >> 32);
	out[2] = (unsigned int)hi;
	out[3] = (unsigned int)(hi >> 32);
}

static void emit_switch_statement(struct statement *stmt)
{
	struct storage *val = x86_expression(stmt->switch_expression);
	struct symbol *sym, *default_sym = NULL;
	struct symbol *sw_type = stmt->switch_expression ?
				 stmt->switch_expression->ctype : NULL;
	struct symbol *case_type = promote_switch_type(sw_type);
	struct storage *labelsym, *label;
	int switch_end = new_label();
	int cont_lbl = current_func->loop_stack ?
		current_func->loop_stack->continue_lbl : 0;
	bool is64 = val && sw_type && sw_type->bit_size > 32 &&
		    sw_type->bit_size <= 64;
	bool is128 = val && sw_type && sw_type->bit_size > 64 &&
		     sw_type->bit_size <= 128;
	unsigned int sw_w[4] = { 0 };

	if ((is64 || is128) && val && val->type != STOR_VALUE)
		val = norm_bitint_storage(val, sw_type, sw_type);

	if (is128) {
		if (val->type == STOR_VALUE) {
			stor_value_words(val, sw_type, sw_w);
		} else if (!is_mem_storage(val)) {
			struct storage *tmp = stack_alloc(16);
			unsigned int w;

			emit_move(val, offset_storage(tmp, 0), &int_ctype, NULL);
			for (w = 1; w < 4; w++)
				emit_move(new_val(0), offset_storage(tmp, (int)(w * 4)),
					  &uint_ctype, NULL);
			val = tmp;
		} else if (sw_type->bit_size < 128) {
			/* extend the value to the four words compared below */
			unsigned int nw = (store_alloc_bytes(sw_type->bit_size) + 3) / 4;
			struct storage *tmp = stack_alloc(16);
			struct storage *reg = get_reg(&regclass_32);
			unsigned int w;

			for (w = 0; w < 4; w++) {
				if (w < nw) {
					emit_move(offset_storage(val, (int)(w * 4)), reg,
						  &uint_ctype, NULL);
				} else if (w == nw) {
					if (is_signed_type(sw_type))
						insn("sarl", new_val(31), reg, NULL);
					else
						emit_move(new_val(0), reg, &uint_ctype, NULL);
					clear_reg_cache(reg->reg);
				}
				emit_move(reg, offset_storage(tmp, (int)(w * 4)),
					  &uint_ctype, NULL);
			}
			put_reg(reg);
			val = tmp;
		}
	} else if (is64) {
		emit_move(select_half_64(val, 0), REG_EAX, &int_ctype, "begin case");
		emit_move(select_half_64(val, 1), REG_EDX, &int_ctype, NULL);
	} else if (val && stmt->switch_expression) {
		emit_move(val, REG_EAX, sw_type, "begin case");
	}

	/*
	 * This is where a _real_ back-end would go through the
	 * cases to decide whether to use a lookup table or a
	 * series of comparisons etc
	 */
	if (stmt->switch_case)
	FOR_EACH_PTR(stmt->switch_case->symbol_list, sym) {
		struct statement *case_stmt = sym->stmt;
		struct expression *expr = case_stmt->case_expression;
		struct expression *to = case_stmt->case_to;

		/* default: */
		if (!expr) {
			default_sym = sym;
			continue;
		}
		if (expr->type != EXPR_VALUE ||
		    (to && to->type != EXPR_VALUE)) {
			warning(case_stmt->pos, "non-constant case expression");
			continue;
		}

		/* case NNN: */
		if (is128) {
			unsigned int cw[4];
			int next_test = new_label();

			switch_case_words128(expr, sw_type, cw);
			label = new_storage(STOR_LABEL);
			label->label = next_test;
			if (!to) {
				int w;

				for (w = 0; w < 4; w++) {
					clear_reg_cache(REG_EAX->reg);
					emit_move(switch_word128(val, sw_w, w),
						  REG_EAX, &int_ctype,
						  w == 0 ? "begin case" : NULL);
					insn("cmpl", new_val((int)cw[w]), REG_EAX, NULL);
					insn("jne", label, NULL, NULL);
				}
				labelsym = new_labelsym(sym);
				insn("jmp", labelsym, NULL, NULL);
				emit_label(next_test, NULL);
				clear_reg_cache(REG_EAX->reg);
			} else {
				unsigned int tw[4];
				bool is_unsigned = !is_signed_type(sw_type);
				int lo_ok = new_label();
				int match_lbl = new_label();
				struct storage *lbl_lo_ok = new_storage(STOR_LABEL);
				struct storage *lbl_match = new_storage(STOR_LABEL);
				int w;

				switch_case_words128(to, sw_type, tw);
				lbl_lo_ok->label = lo_ok;
				lbl_match->label = match_lbl;
				for (w = 3; w >= 0; w--) {
					const char *jlt = (w == 3 && !is_unsigned) ? "jl" : "jb";
					const char *jgt = (w == 3 && !is_unsigned) ? "jg" : "ja";

					clear_reg_cache(REG_EAX->reg);
					emit_move(switch_word128(val, sw_w, w),
						  REG_EAX, &int_ctype, NULL);
					insn("cmpl", new_val((int)cw[w]), REG_EAX, NULL);
					insn(jlt, label, NULL, NULL);
					if (w > 0)
						insn(jgt, lbl_lo_ok, NULL, NULL);
				}
				emit_label(lo_ok, NULL);
				for (w = 3; w >= 0; w--) {
					const char *jlt = (w == 3 && !is_unsigned) ? "jl" : "jb";
					const char *jgt = (w == 3 && !is_unsigned) ? "jg" : "ja";

					clear_reg_cache(REG_EAX->reg);
					emit_move(switch_word128(val, sw_w, w),
						  REG_EAX, &int_ctype, NULL);
					insn("cmpl", new_val((int)tw[w]), REG_EAX, NULL);
					insn(jgt, label, NULL, NULL);
					if (w > 0)
						insn(jlt, lbl_match, NULL, NULL);
				}
				emit_label(match_lbl, NULL);
				clear_reg_cache(REG_EAX->reg);
				labelsym = new_labelsym(sym);
				insn("jmp", labelsym, NULL, NULL);
				emit_label(next_test, NULL);
				clear_reg_cache(REG_EAX->reg);
			}
		} else if (is64) {
			unsigned long long lo_v = switch_case_value(expr, sw_type);
			unsigned int v_lo = (unsigned int)lo_v;
			unsigned int v_hi = (unsigned int)(lo_v >> 32);

			if (!to) {
				int next_test = new_label();

				label = new_storage(STOR_LABEL);
				label->label = next_test;
				insn("cmpl", new_val(v_lo), REG_EAX, NULL);
				insn("jne", label, NULL, NULL);
				insn("cmpl", new_val(v_hi), REG_EDX, NULL);
				labelsym = new_labelsym(sym);
				insn("je", labelsym, NULL, NULL);
				emit_label(next_test, NULL);
			} else {
				unsigned long long hi_v = switch_case_value(to, sw_type);
				unsigned int t_lo = (unsigned int)hi_v;
				unsigned int t_hi = (unsigned int)(hi_v >> 32);
				bool is_unsigned = !is_signed_type(sw_type);
				const char *jlt = is_unsigned ? "jb" : "jl";
				const char *jgt = is_unsigned ? "ja" : "jg";
				int next_test = new_label();
				int lo_ok = new_label();
				int match_lbl = new_label();
				struct storage *lbl_lo_ok = new_storage(STOR_LABEL);
				struct storage *lbl_match = new_storage(STOR_LABEL);

				label = new_storage(STOR_LABEL);
				label->label = next_test;
				lbl_lo_ok->label = lo_ok;
				lbl_match->label = match_lbl;

				insn("cmpl", new_val(v_hi), REG_EDX, NULL);
				insn(jlt, label, NULL, NULL);
				insn(jgt, lbl_lo_ok, NULL, NULL);
				insn("cmpl", new_val(v_lo), REG_EAX, NULL);
				insn("jb", label, NULL, NULL);
				emit_label(lo_ok, NULL);

				insn("cmpl", new_val(t_hi), REG_EDX, NULL);
				insn(jgt, label, NULL, NULL);
				insn(jlt, lbl_match, NULL, NULL);
				insn("cmpl", new_val(t_lo), REG_EAX, NULL);
				insn("ja", label, NULL, NULL);
				emit_label(match_lbl, NULL);

				labelsym = new_labelsym(sym);
				insn("jmp", labelsym, NULL, NULL);
				emit_label(next_test, NULL);
			}
		} else {
			long long lo_v = (long long)switch_case_value(expr, case_type);
			struct storage *case_val = new_val((int)lo_v);

			insn("cmpl", case_val, REG_EAX, NULL);

			if (!to) {
				labelsym = new_labelsym(sym);
				insn("je", labelsym, NULL, NULL);
			} else {
				bool is_unsigned = case_type && !is_signed_type(case_type);
				const char *jlt = is_unsigned ? "jb" : "jl";
				const char *jgt = is_unsigned ? "ja" : "jg";
				long long hi_v = (long long)switch_case_value(to, case_type);
				int next_test;

				label = new_storage(STOR_LABEL);
				label->label = next_test = new_label();

				insn(jlt, label, NULL, NULL);

				case_val = new_val((int)hi_v);
				insn("cmpl", case_val, REG_EAX, NULL);

				insn(jgt, label, NULL, NULL);

				labelsym = new_labelsym(sym);
				insn("jmp", labelsym, NULL, NULL);

				emit_label(next_test, NULL);
			}
		}
	} END_FOR_EACH_PTR(sym);

	if (default_sym) {
		labelsym = new_labelsym(default_sym);
		insn("jmp", labelsym, NULL, "default");
	} else {
		label = new_storage(STOR_LABEL);
		label->label = switch_end;
		insn("jmp", label, NULL, "goto end of switch");
	}

	loopstk_push(cont_lbl, switch_end);
	x86_statement(stmt->switch_statement);
	loopstk_pop();

	if (stmt->switch_break && stmt->switch_break->used)
		emit_labelsym(stmt->switch_break, NULL);

	emit_label(switch_end, NULL);
}

/* Whether preamble function @sym has been emitted for the current unit. */
static bool is_emitted_preamble_fn(struct symbol *sym)
{
	return lookup_ptr_list_entry((struct ptr_list *)unit_preamble_fns, sym);
}

static void emit_function(struct symbol *sym)
{
	if (unit_nr && in_preamble(sym)) {
		if (is_emitted_preamble_fn(sym))
			return;
		add_symbol(&unit_preamble_fns, sym);
	}
	emit_func_pre(sym);
	x86_statement(sym->ctype.base_type->stmt);
	emit_func_post(sym);
}

/*
 * Emit the static functions of the -include preamble that are referenced by
 * the current translation unit, including out-of-line copies of preamble
 * static inline functions and transitive callees of emitted preamble
 * functions.
 */
static void emit_used_preamble_fns(void)
{
	struct symbol *sym, *next;

	translation_unit_used_list = NULL;
	do {
		next = NULL;
		FOR_EACH_PTR(used_preamble_fns, sym) {
			if (!next && !is_emitted_preamble_fn(sym))
				next = sym;
		} END_FOR_EACH_PTR(sym);
		if (next) {
			struct symbol *base = next->ctype.base_type;

			start_symbol_expansion();
			if (base && base->inline_stmt) {
				reuninline_preamble_symbol(next);
				expand_symbol(next);
			}
			emit_function(next);
		}
		while (translation_unit_used_list) {
			struct symbol_list *late = translation_unit_used_list;
			struct symbol *s;

			translation_unit_used_list = NULL;
			FOR_EACH_PTR(late, s) {
				start_symbol_expansion();
				expand_symbol(s);
				emit_one_symbol(s);
			} END_FOR_EACH_PTR(s);
			free_ptr_list(&late);
		}
	} while (next || translation_unit_used_list);
}

static void emit_sym_object_pre(struct symbol *sym)
{
	char *name = sym_asm_name(sym);
	unsigned int byte_size = sym->bit_size > 0 ?
				 bits_to_bytes(sym->bit_size) : 0;

	emit_object_pre(name, sym->ctype.modifiers, sym->ctype.alignment,
			byte_size);
	free(name);
}

static void x86_symbol(struct symbol *sym)
{
	struct symbol *type;

	if (!sym)
		return;

	type = sym->ctype.base_type;
	if (!type)
		return;

	/*
	 * Show actual implementation information
	 */
	switch (type->type) {

	case SYM_ARRAY:
	case SYM_STRUCT:
	case SYM_UNION:
		if (sym->initializer) {
			emit_array(sym);
		} else {
			struct symbol *def = find_tu_global_def(sym);

			if (!def || (!def->initializer && !has_earlier_tentative_def(sym)))
				emit_array_noinit(sym);
			else if (is_unit_symbol(sym))
				stor_sym_init(sym);
		}
		break;

	case SYM_BASETYPE:
	case SYM_ENUM:
	case SYM_RESTRICT:
	case SYM_FOULED:
	case SYM_PTR:
		if (sym->initializer) {
			struct symbol *target;
			long long off;

			if (is_float_init_type(sym)) {
				emit_sym_object_pre(sym);
				emit_float_to(sym->initializer, sym, false);
				stor_sym_init(sym);
			} else if (resolve_scalar_init_expr(sym->initializer)) {
				emit_sym_object_pre(sym);
				emit_scalar(sym->initializer, sym->bit_size, sym);
				stor_sym_init(sym);
			} else if (is_sym_addr_init_type(sym) &&
				   resolve_global_sym_addr_sym(sym, sym->initializer,
							       &target, &off)) {
				if (is_rodata_string_sym(target))
					emit_unit_rodata_string(target);
				else if (is_static_compound_literal(target))
					emit_static_compound_literal(target);
				emit_sym_object_pre(sym);
				emit_addr_reloc(false, target, off);
				stor_sym_init(sym);
			} else {
				warn_unsupported_static_init(sym->initializer);
			}
		} else {
			struct symbol *def = find_tu_global_def(sym);

			if (!def || (!def->initializer && !has_earlier_tentative_def(sym)))
				emit_scalar_noinit(sym);
			else if (is_unit_symbol(sym))
				stor_sym_init(sym);
		}
		break;

	case SYM_FN: {
		struct statement *stmt = type->stmt;
		if (stmt && !is_inline_only_in_current_tu(sym))
			emit_function(sym);
		break;
	}

	default:
		break;
	}

	if (current_func && sym->initializer && (type->type != SYM_BASETYPE) &&
	    (type->type != SYM_ENUM) && (type->type != SYM_RESTRICT) &&
	    (type->type != SYM_FOULED) &&
	    (type->type != SYM_ARRAY) && (type->type != SYM_PTR)) {
		printf(" = \n");
		x86_expression(sym->initializer);
	}
}

static void x86_symbol_init(struct symbol *sym);

static void x86_symbol_decl(struct symbol_list *syms)
{
	struct symbol *sym;
	FOR_EACH_PTR(syms, sym) {
		x86_symbol_init(sym);
	} END_FOR_EACH_PTR(sym);
}

static void loopstk_push(int cont_lbl, int loop_bottom_lbl)
{
	struct function *f = current_func;
	struct loop_stack *ls;

	ls = malloc(sizeof(*ls));
	ls->continue_lbl = cont_lbl;
	ls->loop_bottom_lbl = loop_bottom_lbl;
	ls->next = f->loop_stack;
	f->loop_stack = ls;
}

static void loopstk_pop(void)
{
	struct function *f = current_func;
	struct loop_stack *ls;

	assert(f->loop_stack != NULL);
	ls = f->loop_stack;
	f->loop_stack = f->loop_stack->next;
	free(ls);
}

static int loopstk_break(void)
{
	return current_func->loop_stack->loop_bottom_lbl;
}

static int loopstk_continue(void)
{
	return current_func->loop_stack->continue_lbl;
}

static void emit_loop(struct statement *stmt)
{
	struct statement  *pre_statement = stmt->iterator_pre_statement;
	struct expression *pre_condition = stmt->iterator_pre_condition;
	struct statement  *statement = stmt->iterator_statement;
	struct statement  *post_statement = stmt->iterator_post_statement;
	struct expression *post_condition = stmt->iterator_post_condition;
	int loop_top = 0, loop_bottom, loop_continue;
	int have_bottom = 0;
	struct storage *val;

	loop_bottom = new_label();
	loop_continue = new_label();
	loopstk_push(loop_continue, loop_bottom);

	x86_symbol_decl(stmt->iterator_syms);
	x86_statement(pre_statement);
	if (!post_condition || post_condition->type != EXPR_VALUE ||
	    post_condition->value || post_condition->value_hi) {
		loop_top = new_label();
		emit_label(loop_top, "loop top");
	}
	if (pre_condition) {
		if (pre_condition->type == EXPR_VALUE) {
			if (!pre_condition->value && !pre_condition->value_hi) {
				struct storage *lbv;
				lbv = new_storage(STOR_LABEL);
				lbv->label = loop_bottom;
				insn("jmp", lbv, NULL, "go to loop bottom");
				have_bottom = 1;
			}
		} else {
			struct storage *lbv = new_storage(STOR_LABEL);
			struct storage *reg;

			lbv->label = loop_bottom;
			have_bottom = 1;

			val = x86_expression(pre_condition);
			reg = emit_cond_test_to_reg(pre_condition, val,
						    "loop pre condition",
						    false);
			insn("test", reg, reg, NULL);
			put_reg(reg);
			insn("jz", lbv, NULL, NULL);
		}
	}
	x86_statement(statement);
	if (stmt->iterator_continue->used)
		emit_label(loop_continue, "'continue' iterator");
	x86_statement(post_statement);
	if (!post_condition) {
		struct storage *lbv = new_storage(STOR_LABEL);
		lbv->label = loop_top;
		insn("jmp", lbv, NULL, "go to loop top");
	} else if (post_condition->type == EXPR_VALUE) {
		if (post_condition->value || post_condition->value_hi) {
			struct storage *lbv = new_storage(STOR_LABEL);
			lbv->label = loop_top;
			insn("jmp", lbv, NULL, "go to loop top");
		}
	} else {
		struct storage *lbv = new_storage(STOR_LABEL);
		struct storage *reg;

		lbv->label = loop_top;

		val = x86_expression(post_condition);
		reg = emit_cond_test_to_reg(post_condition, val,
					    "loop post condition", false);
		insn("test", reg, reg, NULL);
		put_reg(reg);
		insn("jnz", lbv, NULL, NULL);
	}
	if (have_bottom || stmt->iterator_break->used)
		emit_label(loop_bottom, "loop bottom");

	loopstk_pop();
}

/*
 * Print out a statement
 */
static struct storage *x86_statement(struct statement *stmt)
{
	if (!stmt)
		return NULL;
	switch (stmt->type) {
	default:
		return NULL;
	case STMT_RETURN:
		return emit_return_stmt(stmt);
	case STMT_DECLARATION:
		x86_symbol_decl(stmt->declaration);
		break;
	case STMT_COMPOUND: {
		struct statement *s;
		struct storage *last = NULL;

		if (stmt->args)
			x86_statement(stmt->args);
		FOR_EACH_PTR(stmt->stmts, s) {
			last = x86_statement(s);
		} END_FOR_EACH_PTR(s);

		return last;
	}

	case STMT_EXPRESSION:
		return x86_expression(stmt->expression);
	case STMT_IF:
		emit_if_conditional(stmt);
		return NULL;

	case STMT_CASE:
		emit_case_statement(stmt);
		break;
	case STMT_SWITCH:
		emit_switch_statement(stmt);
		break;

	case STMT_ITERATOR:
		emit_loop(stmt);
		break;

	case STMT_NONE:
		break;

	case STMT_LABEL:
		emit_labelsym(stmt->label_identifier, NULL);
		x86_statement(stmt->label_statement);
		break;

	case STMT_GOTO:
		if (stmt->goto_expression) {
			struct storage *val = x86_expression(stmt->goto_expression);
			if (val) {
				char s[64];

				emit_move(val, REG_EAX, &ptr_ctype, NULL);
				snprintf(s, sizeof(s), "\tjmp\t*%s\n",
					 REG_EAX->reg->name);
				push_text_atom(current_func, s);
				clear_reg_cache(REG_EAX->reg);
			}
		} else if (stmt->goto_label && stmt->goto_label->ident &&
			   !strcmp("break", show_ident(stmt->goto_label->ident))) {
			if (current_func->loop_stack) {
				struct storage *lbv = new_storage(STOR_LABEL);
				lbv->label = loopstk_break();
				insn("jmp", lbv, NULL, "'break'; go to loop bottom");
			}
		} else if (stmt->goto_label && stmt->goto_label->ident &&
			   !strcmp("continue", show_ident(stmt->goto_label->ident))) {
			if (current_func->loop_stack && loopstk_continue()) {
				struct storage *lbv = new_storage(STOR_LABEL);
				lbv->label = loopstk_continue();
				insn("jmp", lbv, NULL, "'continue'; go to loop top");
			}
		} else {
			struct storage *labelsym = new_labelsym(stmt->goto_label);
			insn("jmp", labelsym, NULL, NULL);
		}
		break;
	case STMT_ASM:
		warning(stmt->pos, "inline asm not supported");
		break;
	}
	return NULL;
}

static bool is_agg_ctype(struct symbol *ctype)
{
	struct symbol *base = ctype;

	while (base && base->type == SYM_NODE)
		base = base->ctype.base_type;
	return base && (base->type == SYM_STRUCT || base->type == SYM_UNION);
}

static struct storage *call_adjust_esp(struct storage *s, int pushed)
{
	if (!pushed || !s)
		return s;
	if (s->type == STOR_PSEUDO || s->type == STOR_ARG)
		return offset_storage(s, pushed);
	return s;
}

static void emit_push_partial_word(struct storage *s, unsigned int base_off,
				   unsigned int rem, int pushed,
				   const char *comment)
{
	struct storage *src;

	if (!is_mem_storage(s)) {
		insn("pushl", new_val(0), NULL, comment);
		return;
	}
	clear_reg_cache(REG_EAX->reg);
	if (rem == 1) {
		src = call_adjust_esp(offset_storage(s, (int)base_off), pushed);
		emit_move(src, REG_EAX, &uchar_ctype, comment);
		insn("pushl", REG_EAX, NULL, NULL);
	} else if (rem == 2) {
		src = call_adjust_esp(offset_storage(s, (int)base_off), pushed);
		emit_move(src, REG_EAX, &ushort_ctype, comment);
		insn("pushl", REG_EAX, NULL, NULL);
	} else {
		clear_reg_cache(REG_EDX->reg);
		src = call_adjust_esp(offset_storage(s, (int)(base_off + 2)), pushed);
		emit_move(src, REG_EAX, &uchar_ctype, comment);
		insn("shll", new_val(16), REG_EAX, NULL);
		src = call_adjust_esp(offset_storage(s, (int)base_off), pushed);
		emit_move(src, REG_EDX, &ushort_ctype, NULL);
		insn("orl", REG_EDX, REG_EAX, NULL);
		clear_reg_cache(REG_EAX->reg);
		insn("pushl", REG_EAX, NULL, NULL);
	}
}

static struct storage *x86_call_expression(struct expression *expr)
{
	struct function *f = current_func;
	struct symbol *direct;
	struct expression *arg, *fn;
	struct storage *retval, *fncall = NULL, *sret_slot = NULL;
	struct expression **arg_exprs = NULL;
	struct storage **arg_stors = NULL;
	bool sret;
	int nargs = 0, i;
	int framesize, adj;
	char s[64];

	if (!expr->ctype) {
		warning(expr->pos, "\tcall with no type!");
		return NULL;
	}
	sret = uses_sret_return(expr->ctype);
	if (sret) {
		unsigned int ret_bytes = expr->ctype->bit_size > 0 ?
					 store_alloc_bytes(expr->ctype->bit_size) : 4;
		sret_slot = stack_alloc(ret_bytes < 4 ? 4 : ret_bytes);
		sret_slot->ctype = expr->ctype;
	}

	FOR_EACH_PTR(expr->args, arg) {
		nargs++;
	} END_FOR_EACH_PTR(arg);

	if (nargs > 0) {
		arg_exprs = xcalloc((size_t)nargs, sizeof(*arg_exprs));
		arg_stors = xcalloc((size_t)nargs, sizeof(*arg_stors));
		i = 0;
		FOR_EACH_PTR(expr->args, arg) {
			struct storage *st = x86_expression(arg);

			arg_exprs[i] = arg;
			arg_stors[i] = st ? st : new_val(0);
			i++;
		} END_FOR_EACH_PTR(arg);
	}

	fn = expr->fn;

	/*
	 * Remove dereferences, if any. Dereferencing a pointer to a function
	 * yields a function designator whose address is the pointer value, so
	 * call through the operand instead of loading from the function.
	 */
	direct = NULL;
	while (fn->type == EXPR_PREOP && fn->unop) {
		if (fn->unop->type == EXPR_SYMBOL) {
			struct symbol *sym = fn->unop->symbol;
			if (sym && sym->ctype.base_type &&
			    sym->ctype.base_type->type == SYM_FN) {
				direct = sym;
				break;
			}
		}
		if (fn->op != '*' || !fn->ctype || !is_func_type(fn->ctype))
			break;
		fn = fn->unop;
	}
	if (!direct)
		fncall = x86_expression(fn);

	invalidate_reg_cache();
	framesize = 0;
	for (i = nargs - 1; i >= 0; i--) {
		struct storage *st = arg_stors[i];
		struct symbol *actype = arg_exprs[i]->ctype;
		int bit_size = actype ? actype->bit_size : 32;
		const char *comment = !framesize ? "begin function call" : NULL;

		if (bit_size == 0)
			continue;
		if (bit_size < 0)
			bit_size = 32;

		if (bit_size < 32) {
			if (is_agg_ctype(actype)) {
				emit_push_partial_word(st, 0,
						       bits_to_bytes(bit_size),
						       framesize, comment);
			} else {
				struct storage *src = call_adjust_esp(st, framesize);

				clear_reg_cache(REG_EAX->reg);
				emit_move(src, REG_EAX, actype, comment);
				insn("pushl", REG_EAX, NULL, NULL);
			}
			framesize += 4;
		} else if (bit_size == 32) {
			struct storage *src;

			if (st->type == STOR_VALUE) {
				int w = actype ? effective_int_width(actype) : 32;
				int v = (w > 0 && w < 32) ?
					(int)bits_extend(st->value, w,
							 is_signed_type(actype)) :
					(int)st->value;
				src = new_val(v);
				insn("pushl", src, NULL, comment);
			} else if (is_sub32_bitint(actype)) {
				src = call_adjust_esp(st, framesize);
				clear_reg_cache(REG_EAX->reg);
				emit_move(src, REG_EAX, actype, comment);
				insn("pushl", REG_EAX, NULL, NULL);
			} else {
				src = call_adjust_esp(st, framesize);
				insn("pushl", src, NULL, comment);
			}
			framesize += 4;
		} else {
			unsigned int nbytes = bits_to_bytes(bit_size);
			unsigned int nwords = (nbytes + 3) / 4;
			int w;

			for (w = (int)nwords - 1; w >= 0; w--) {
				unsigned int off = (unsigned int)w * 4;
				const char *wc = !framesize ? "begin function call" : NULL;

				if (off + 4 > nbytes) {
					emit_push_partial_word(st, off,
							       nbytes - off,
							       framesize, wc);
				} else if (st->type == STOR_VALUE) {
					insn("pushl", select_word_32(st, (unsigned int)w),
					     NULL, wc);
				} else if (is_mem_storage(st)) {
					struct storage *src;

					if (st->type == STOR_PSEUDO &&
					    (unsigned int)st->size < off + 4)
						src = new_val(0);
					else
						src = call_adjust_esp(
							offset_storage(st, (int)off),
							framesize);
					insn("pushl", src, NULL, wc);
				} else {
					insn("pushl", select_word_32(st, (unsigned int)w),
					     NULL, wc);
				}
				framesize += 4;
			}
		}
	}
	free(arg_exprs);
	free(arg_stors);

	if (sret) {
		clear_reg_cache(REG_EAX->reg);
		insn("leal", call_adjust_esp(sret_slot, framesize), REG_EAX,
		     !framesize ? "begin function call" : NULL);
		insn("pushl", REG_EAX, NULL, NULL);
		framesize += 4;
	}

	if (direct) {
		struct storage *direct_stor = new_storage(STOR_SYM);
		direct_stor->sym = direct;
		insn("call", direct_stor, NULL, NULL);
	} else {
		clear_reg_cache(REG_EAX->reg);
		emit_move(call_adjust_esp(fncall, framesize), REG_EAX,
			  fn->ctype, NULL);

		strcpy(s, "\tcall\t*%eax\n");
		push_text_atom(f, s);
	}
	invalidate_reg_cache();

	/* FIXME: pay attention to BITS_IN_POINTER */
	adj = sret ? framesize - 4 : framesize;
	if (adj > 0) {
		struct storage *val = new_storage(STOR_VALUE);
		val->value = (long long)adj;
		insn("addl", val, REG_ESP, NULL);
	}

	if (sret)
		return sret_slot;

	if (expr->ctype && expr->ctype->bit_size == 64) {
		retval = stack_alloc(8);
		retval->ctype = expr->ctype;
		emit_move(REG_EAX, offset_storage(retval, 0), &uint_ctype,
			  "end function call low");
		emit_move(REG_EDX, offset_storage(retval, 4), &uint_ctype,
			  "end function call high");
	} else {
		retval = stack_alloc(4);
		retval->ctype = expr->ctype;
		emit_move(REG_EAX, retval, NULL, "end function call");
	}

	return retval;
}

static bool is_indirect_lvalue(struct expression *expr)
{
	return expr && expr->type == EXPR_PREOP && expr->op == '*' &&
	       expr->unop && expr->unop->type != EXPR_SYMBOL;
}

static void emit_indir_bitint_fill(struct storage *slot, unsigned int off,
				   unsigned int w, unsigned int top_w,
				   int is_signed, const char *comment)
{
	if (w == top_w + 1) {
		if (is_signed) {
			struct storage *top = offset_storage(slot,
							     (int)(top_w * 4));

			emit_move(top, REG_ECX, &uint_ctype, NULL);
			insn("sarl", new_val(31), REG_ECX, NULL);
		} else {
			emit_move(new_val(0), REG_ECX, &uint_ctype, NULL);
		}
		clear_reg_cache(REG_ECX->reg);
	}
	emit_move(REG_ECX, offset_storage(slot, (int)off), &uint_ctype,
		  comment);
}

static void emit_norm_ecx_bits(unsigned int rem, int is_signed)
{
	if (is_signed) {
		insn("shll", new_val(32 - rem), REG_ECX, NULL);
		insn("sarl", new_val(32 - rem), REG_ECX, NULL);
	} else {
		unsigned long long mask = (1ULL << rem) - 1;

		insn("andl", new_val(mask), REG_ECX, NULL);
	}
	clear_reg_cache(REG_ECX->reg);
}

static struct storage *emit_indir_load(struct storage *addr, struct symbol *ctype)
{
	struct function *f = current_func;
	struct storage *new;
	int bits = ctype ? ctype->bit_size : 32;
	char s[48];

	if (ctype && bits == 0) {
		new = stack_alloc(4);
		new->ctype = ctype;
		return new;
	}

	emit_move(addr, REG_EAX, NULL, "begin deref ..");

	clear_reg_cache(REG_ECX->reg);
	if (bits > 32 ||
	    (bits > 0 && bits != 8 && bits != 16 && bits != 32 &&
	     is_agg_ctype(ctype))) {
		unsigned int alloc_bytes = store_alloc_bytes(bits);
		unsigned int nbytes = bits_to_bytes(bits);
		bool norm_bi = bits > 32 && is_subcontainer_bitint(ctype);
		unsigned int top_w = 0, top_rem = 32;
		int bi_signed = 0;
		unsigned int off = 0;

		if (norm_bi) {
			int width = effective_int_width(ctype);

			top_w = (unsigned int)(width - 1) / 32;
			top_rem = (unsigned int)width - top_w * 32;
			bi_signed = is_signed_type(ctype);
		}
		new = stack_alloc(alloc_bytes);
		new->ctype = ctype;
		while (off < nbytes) {
			unsigned int rem = nbytes - off;
			const char *comment = NULL;

			if (rem >= 4) {
				unsigned int w = off / 4;

				if (norm_bi && w > top_w) {
					if (off + 4 >= nbytes)
						comment = ".... end deref high";
					emit_indir_bitint_fill(new, off, w,
							       top_w, bi_signed,
							       comment);
					off += 4;
					continue;
				}
				if (off == 0) {
					strcpy(s, "\tmovl\t(%eax), %ecx\n");
					comment = ".... end deref low";
				} else {
					sprintf(s, "\tmovl\t%u(%%eax), %%ecx\n", off);
					if (off + 4 >= nbytes)
						comment = ".... end deref high";
				}
				push_text_atom(f, s);
				clear_reg_cache(REG_ECX->reg);
				if (norm_bi && w == top_w && top_rem < 32)
					emit_norm_ecx_bits(top_rem, bi_signed);
				emit_move(REG_ECX, offset_storage(new, (int)off),
					  &uint_ctype, comment);
				off += 4;
			} else if (rem >= 2) {
				sprintf(s, off ? "\tmovzwl\t%u(%%eax), %%ecx\n" :
						 "\tmovzwl\t(%%eax), %%ecx\n", off);
				push_text_atom(f, s);
				clear_reg_cache(REG_ECX->reg);
				emit_move(word_reg(REG_ECX),
					  offset_storage(new, (int)off),
					  &ushort_ctype,
					  off + 2 >= nbytes ? ".... end deref high" : NULL);
				off += 2;
			} else {
				sprintf(s, off ? "\tmovzbl\t%u(%%eax), %%ecx\n" :
						 "\tmovzbl\t(%%eax), %%ecx\n", off);
				push_text_atom(f, s);
				clear_reg_cache(REG_ECX->reg);
				emit_move(byte_reg(REG_ECX),
					  offset_storage(new, (int)off),
					  &uchar_ctype, ".... end deref high");
				off += 1;
			}
		}
		if (norm_bi)
			new->norm_ctype = ctype;
	} else if (bits > 0 && bits <= 8) {
		strcpy(s, is_signed_type(ctype) ? "\tmovsbl\t(%eax), %ecx\n" :
						  "\tmovzbl\t(%eax), %ecx\n");
		push_text_atom(f, s);
		if (is_sub32_bitint(ctype))
			emit_norm_sub32_bitint(REG_ECX, ctype);
		new = stack_alloc(4);
		new->ctype = ctype;
		emit_move(REG_ECX, new, &int_ctype, ".... end deref");
	} else if (bits > 0 && bits <= 16) {
		strcpy(s, is_signed_type(ctype) ? "\tmovswl\t(%eax), %ecx\n" :
						  "\tmovzwl\t(%eax), %ecx\n");
		push_text_atom(f, s);
		if (is_sub32_bitint(ctype))
			emit_norm_sub32_bitint(REG_ECX, ctype);
		new = stack_alloc(4);
		new->ctype = ctype;
		emit_move(REG_ECX, new, &int_ctype, ".... end deref");
	} else {
		strcpy(s, "\tmovl\t(%eax), %ecx\n");
		push_text_atom(f, s);
		if (is_sub32_bitint(ctype))
			emit_norm_sub32_bitint(REG_ECX, ctype);

		new = stack_alloc(4);
		new->ctype = ctype;
		emit_move(REG_ECX, new, NULL, ".... end deref");
	}

	return new;
}

static void emit_indir_store(struct storage *ptr, struct storage *val,
			     struct symbol *ctype)
{
	struct function *f = current_func;
	int bits = (ctype && ctype->bit_size > 0) ? ctype->bit_size : 32;
	char s[48];

	if (ctype && ctype->bit_size == 0)
		return;

	if (bits <= 8) {
		if (val->type == STOR_VALUE) {
			int w = ctype ? effective_int_width(ctype) : bits;
			int imm = (w > 0 && w <= 8) ?
				  (int)bits_extend(val->value, w, is_signed_type(ctype)) :
				  (int)(signed char)val->value;

			clear_reg_cache(REG_EAX->reg);
			emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
			sprintf(s, "\tmovb\t$%d, (%%eax)\n", imm);
			push_text_atom(f, s);
		} else {
			clear_reg_cache(REG_ECX->reg);
			emit_move(val, REG_ECX, ctype, NULL);
			clear_reg_cache(REG_EAX->reg);
			emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
			push_text_atom(f, "\tmovb\t%cl, (%eax)\n");
		}
	} else if (bits <= 16) {
		if (val->type == STOR_VALUE) {
			int w = ctype ? effective_int_width(ctype) : bits;
			int imm = (w > 0 && w <= 16) ?
				  (int)bits_extend(val->value, w, is_signed_type(ctype)) :
				  (int)(short)val->value;

			clear_reg_cache(REG_EAX->reg);
			emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
			sprintf(s, "\tmovw\t$%d, (%%eax)\n", imm);
			push_text_atom(f, s);
		} else {
			clear_reg_cache(REG_ECX->reg);
			emit_move(val, REG_ECX, ctype, NULL);
			clear_reg_cache(REG_EAX->reg);
			emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
			push_text_atom(f, "\tmovw\t%cx, (%eax)\n");
		}
	} else if (bits == 32 || (bits < 32 && !is_agg_ctype(ctype))) {
		if (val->type == STOR_VALUE) {
			int w = ctype ? effective_int_width(ctype) : bits;
			int imm = (w > 0 && w < 32) ?
				  (int)bits_extend(val->value, w, is_signed_type(ctype)) :
				  (int)val->value;

			clear_reg_cache(REG_EAX->reg);
			emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
			sprintf(s, "\tmovl\t$%d, (%%eax)\n", imm);
			push_text_atom(f, s);
		} else {
			clear_reg_cache(REG_ECX->reg);
			emit_move(val, REG_ECX, ctype, NULL);
			clear_reg_cache(REG_EAX->reg);
			emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
			push_text_atom(f, "\tmovl\t%ecx, (%eax)\n");
		}
	} else {
		unsigned int nbytes = bits_to_bytes(bits);
		unsigned int off = 0;

		while (off < nbytes) {
			unsigned int rem = nbytes - off;

			clear_reg_cache(REG_ECX->reg);
			if (rem >= 4) {
				emit_move(select_word_32(val, off / 4), REG_ECX,
					  &uint_ctype, NULL);
				clear_reg_cache(REG_EAX->reg);
				emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
				if (off)
					sprintf(s, "\tmovl\t%%ecx, %u(%%eax)\n", off);
				else
					strcpy(s, "\tmovl\t%ecx, (%eax)\n");
				push_text_atom(f, s);
				off += 4;
			} else if (rem >= 2) {
				struct storage *src = is_mem_storage(val) ?
					offset_storage(val, (int)off) : new_val(0);
				emit_move(src, REG_ECX, &ushort_ctype, NULL);
				clear_reg_cache(REG_EAX->reg);
				emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
				if (off)
					sprintf(s, "\tmovw\t%%cx, %u(%%eax)\n", off);
				else
					strcpy(s, "\tmovw\t%cx, (%eax)\n");
				push_text_atom(f, s);
				off += 2;
			} else {
				struct storage *src = is_mem_storage(val) ?
					offset_storage(val, (int)off) : new_val(0);
				emit_move(src, REG_ECX, &uchar_ctype, NULL);
				clear_reg_cache(REG_EAX->reg);
				emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
				if (off)
					sprintf(s, "\tmovb\t%%cl, %u(%%eax)\n", off);
				else
					strcpy(s, "\tmovb\t%cl, (%eax)\n");
				push_text_atom(f, s);
				off += 1;
			}
		}
	}
	invalidate_reg_cache();
}

static struct storage *x86_address_gen(struct expression *expr)
{
	struct storage *addr;

	if (!expr || expr->type != EXPR_PREOP || expr->op != '*' || !expr->unop)
		return NULL;

	if (is_bitfield_lvalue(expr))
		return emit_bitfield_load(expr);
	if (expr->unop->type == EXPR_SYMBOL)
		return emit_symbol_expr_init(expr->unop->symbol);
	addr = x86_expression(expr->unop);
	if (!addr)
		return NULL;

	return emit_indir_load(addr, expr->ctype);
}

static int compound_assign_binop(int op)
{
	switch (op) {
	case SPECIAL_ADD_ASSIGN: return '+';
	case SPECIAL_SUB_ASSIGN: return '-';
	case SPECIAL_MUL_ASSIGN: return '*';
	case SPECIAL_DIV_ASSIGN: return '/';
	case SPECIAL_MOD_ASSIGN: return '%';
	case SPECIAL_SHL_ASSIGN: return SPECIAL_LEFTSHIFT;
	case SPECIAL_SHR_ASSIGN: return SPECIAL_RIGHTSHIFT;
	case SPECIAL_AND_ASSIGN: return '&';
	case SPECIAL_OR_ASSIGN:  return '|';
	case SPECIAL_XOR_ASSIGN: return '^';
	default: return 0;
	}
}

static bool same_bitint_type(struct symbol *a, struct symbol *b)
{
	if (a == b)
		return true;
	if (!a || !b || !is_bitint_type(a) || !is_bitint_type(b))
		return false;
	return a->bit_size == b->bit_size &&
	       effective_int_width(a) == effective_int_width(b) &&
	       is_signed_type(a) == is_signed_type(b);
}

static struct storage *widen_for_compound(struct storage *old,
					  struct symbol *from_ctype,
					  struct symbol *to_ctype)
{
	int from_bits, to_bits, to_width;
	int from_signed, to_signed;

	if (!old || !from_ctype || !to_ctype)
		return old;
	from_bits = from_ctype->bit_size;
	to_bits = to_ctype->bit_size;
	to_width = effective_int_width(to_ctype);
	from_signed = is_signed_type(from_ctype);
	to_signed = is_signed_type(to_ctype);

	if (old->type != STOR_VALUE && from_bits > 32 && to_bits >= 64 &&
	    !is_float_type(to_ctype) &&
	    is_subcontainer_bitint(from_ctype) &&
	    !same_bitint_type(from_ctype, to_ctype))
		old = norm_bitint_storage(old, from_ctype, from_ctype);

	if (to_bits <= 32) {
		if (from_signed && !to_signed && to_width > 0 && to_width < 32 &&
		    !is_float_type(to_ctype) && !is_ptr_type(to_ctype)) {
			struct storage *tmp = stack_alloc(4);
			struct storage *reg = get_reg(&regclass_32);

			tmp->ctype = to_ctype;
			if (from_bits > 32)
				emit_move(select_word_32(old, 0), reg,
					  &uint_ctype, NULL);
			else
				emit_move(old, reg, from_ctype, NULL);
			insn("andl", new_val((1ULL << to_width) - 1), reg, NULL);
			clear_reg_cache(reg->reg);
			emit_move(reg, tmp, &int_ctype, NULL);
			put_reg(reg);
			if (is_bitint_type(to_ctype))
				tmp->norm_ctype = to_ctype;
			return tmp;
		}
		return old;
	}

	if (to_bits == 64) {
		if (from_bits <= 32) {
			struct storage *tmp = stack_alloc(8);
			struct storage *eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);

			tmp->ctype = to_ctype;
			emit_move(old, REG_EAX, from_ctype, NULL);
			emit_move(REG_EAX, offset_storage(tmp, 0), &int_ctype, NULL);
			if (from_signed) {
				insn("cltd", NULL, NULL, NULL);
				clear_reg_cache(REG_EDX->reg);
				if (!to_signed)
					emit_norm_hi32_bitint(REG_EDX, to_ctype);
				emit_move(REG_EDX, offset_storage(tmp, 4), &int_ctype, NULL);
			} else {
				emit_move(new_val(0), offset_storage(tmp, 4), &int_ctype, NULL);
			}
			put_reg(eax_edx);
			if (is_bitint_type(to_ctype))
				tmp->norm_ctype = to_ctype;
			return tmp;
		}
		if (from_bits == 64 && from_signed && !to_signed &&
		    to_width > 32 && to_width < 64 && !is_float_type(to_ctype)) {
			struct storage *tmp = stack_alloc(8);
			struct storage *reg = get_reg(&regclass_32);

			tmp->ctype = to_ctype;
			emit_move(select_word_32(old, 0), reg, &uint_ctype, NULL);
			emit_move(reg, offset_storage(tmp, 0), &uint_ctype, NULL);
			emit_move(select_word_32(old, 1), reg, &uint_ctype, NULL);
			emit_norm_hi32_bitint(reg, to_ctype);
			emit_move(reg, offset_storage(tmp, 4), &uint_ctype, NULL);
			put_reg(reg);
			if (is_bitint_type(to_ctype))
				tmp->norm_ctype = to_ctype;
			return tmp;
		}
		return old;
	}

	if (to_bits > 64) {
		if (from_bits < to_bits) {
			unsigned int nbytes = store_alloc_bytes(to_bits);
			unsigned int nwords = nbytes / 4;
			unsigned int from_words = from_bits > 32 ?
						  store_alloc_bytes(from_bits) / 4 : 1;
			struct storage *tmp = stack_alloc(nbytes);
			struct storage *eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);
			unsigned int w;

			if (from_words > nwords)
				from_words = nwords;
			tmp->ctype = to_ctype;
			if (from_words == 1) {
				emit_move(old, REG_EAX, from_ctype, NULL);
				emit_move(REG_EAX, offset_storage(tmp, 0), &int_ctype, NULL);
			} else {
				for (w = 0; w < from_words; w++) {
					emit_move(select_word_32(old, w), REG_EAX,
						  &int_ctype, NULL);
					emit_move(REG_EAX,
						  offset_storage(tmp, (int)(w * 4)),
						  &int_ctype, NULL);
				}
			}
			if (from_signed) {
				insn("cltd", NULL, NULL, NULL);
				clear_reg_cache(REG_EDX->reg);
				for (w = from_words; w < nwords; w++)
					emit_move(REG_EDX, offset_storage(tmp, (int)(w * 4)),
						  &int_ctype, NULL);
			} else {
				for (w = from_words; w < nwords; w++)
					emit_move(new_val(0), offset_storage(tmp, (int)(w * 4)),
						  &int_ctype, NULL);
			}
			put_reg(eax_edx);
			if (from_signed && !to_signed)
				emit_norm_128_bitint(tmp, to_ctype);
			if (is_bitint_type(to_ctype))
				tmp->norm_ctype = to_ctype;
			return tmp;
		}
		if (from_bits == to_bits && from_signed && !to_signed &&
		    to_width > 64 && to_width < to_bits && !is_float_type(to_ctype)) {
			unsigned int nbytes = store_alloc_bytes(to_bits);
			unsigned int nwords = nbytes / 4;
			struct storage *tmp = stack_alloc(nbytes);
			struct storage *reg = get_reg(&regclass_32);
			unsigned int w;

			tmp->ctype = to_ctype;
			for (w = 0; w < nwords; w++) {
				emit_move(select_word_32(old, w), reg, &uint_ctype, NULL);
				emit_move(reg, offset_storage(tmp, (int)(w * 4)),
					  &uint_ctype, NULL);
			}
			put_reg(reg);
			emit_norm_128_bitint(tmp, to_ctype);
			tmp->norm_ctype = to_ctype;
			return tmp;
		}
		return old;
	}

	return old;
}

static struct storage *norm_bool_storage(struct storage *val, struct symbol *ctype)
{
	struct storage *res = stack_alloc(4);
	struct storage *reg_res = get_reg(&regclass_32_8);
	struct storage *reg_val = get_reg(&regclass_32);
	int bits = (ctype && ctype->bit_size > 0) ? ctype->bit_size : 32;

	res->ctype = &bool_ctype;
	emit_move(new_val(0), reg_res, &uint_ctype, NULL);
	if (ctype && is_float_type(ctype)) {
		unsigned int words = (store_alloc_bytes(bits) + 3) / 4;
		unsigned int top_mask = is_x87_float_type(ctype) ?
					0x7fffU : 0x7fffffffU;
		unsigned int w = is_x87_float_type(ctype) && words > 2 ?
				 2 : words - 1;

		if (words == 1) {
			emit_move(val, reg_val, &uint_ctype, NULL);
			insn("andl", new_val(0x7fffffff), reg_val, NULL);
		} else {
			emit_move(select_word_32(val, w), reg_val, &uint_ctype,
				  NULL);
			insn("andl", new_val((long long)top_mask), reg_val,
			     NULL);
			while (w-- > 0)
				insn("orl", select_word_32(val, w), reg_val,
				     NULL);
		}
		clear_reg_cache(reg_val->reg);
	} else if (bits > 32) {
		int width = ctype ? effective_int_width(ctype) : bits;
		unsigned int words = (store_alloc_bytes(bits) + 3) / 4;
		unsigned int top_w = words;
		unsigned int rem = 32;
		unsigned int w;

		if (ctype && is_subcontainer_bitint(ctype) && width > 0) {
			top_w = ((unsigned int)width + 31) / 32;
			rem = (unsigned int)width - (top_w - 1) * 32;
		}
		emit_move(select_word_32(val, top_w - 1), reg_val,
			  &uint_ctype, NULL);
		if (rem < 32)
			insn("andl", new_val((1ULL << rem) - 1), reg_val, NULL);
		for (w = 0; w + 1 < top_w; w++)
			insn("orl", select_word_32(val, w), reg_val, NULL);
		clear_reg_cache(reg_val->reg);
	} else {
		emit_move(val, reg_val, ctype, NULL);
	}
	insn("testl", reg_val, reg_val, NULL);
	insn("setnz", byte_reg(reg_res), NULL, NULL);
	clear_reg_cache(reg_res->reg);
	emit_move(reg_res, res, &int_ctype, NULL);
	put_reg(reg_val);
	put_reg(reg_res);
	return res;
}

static struct storage *norm_bitint_storage(struct storage *val,
					   struct symbol *target_ctype,
					   struct symbol *src_ctype)
{
	int width, tbits;

	if (!val || !target_ctype || !is_bitint_type(target_ctype))
		return val;
	width = effective_int_width(target_ctype);
	tbits = target_ctype->bit_size;
	if (width <= 0 || tbits <= 0 || width >= tbits)
		return val;
	if (!(val->flags & STOR_SYM_SLOT) && val->norm_ctype &&
	    same_bitint_type(val->norm_ctype, target_ctype))
		return val;

	if (tbits <= 32) {
		struct storage *res = stack_alloc(4);
		struct storage *reg = get_reg(&regclass_32);

		res->ctype = target_ctype;
		if (src_ctype && src_ctype->bit_size > 32) {
			emit_move(select_word_32(val, 0), reg, &uint_ctype, NULL);
			emit_norm_sub32_bitint(reg, target_ctype);
		} else {
			emit_move(val, reg, src_ctype, NULL);
			if (val->type == STOR_VALUE || val->type == STOR_REG ||
			    src_ctype != target_ctype)
				emit_norm_sub32_bitint(reg, target_ctype);
		}
		emit_move(reg, res, &int_ctype, NULL);
		put_reg(reg);
		res->norm_ctype = target_ctype;
		return res;
	}
	if (tbits == 64) {
		struct storage *res = stack_alloc(8);
		struct storage *reg = get_reg(&regclass_32);

		res->ctype = target_ctype;
		emit_move(select_word_32(val, 0), reg, &uint_ctype, NULL);
		emit_move(reg, offset_storage(res, 0), &uint_ctype, NULL);
		emit_move(select_word_32(val, 1), reg, &uint_ctype, NULL);
		emit_norm_hi32_bitint(reg, target_ctype);
		emit_move(reg, offset_storage(res, 4), &uint_ctype, NULL);
		put_reg(reg);
		res->norm_ctype = target_ctype;
		return res;
	}
	{
		unsigned int nbytes = store_alloc_bytes(tbits);
		unsigned int nwords = nbytes / 4;
		struct storage *res = stack_alloc(nbytes);
		struct storage *reg = get_reg(&regclass_32);
		unsigned int w;

		res->ctype = target_ctype;
		for (w = 0; w < nwords; w++) {
			emit_move(select_word_32(val, w), reg, &uint_ctype, NULL);
			emit_move(reg, offset_storage(res, (int)(w * 4)),
				  &uint_ctype, NULL);
		}
		put_reg(reg);
		emit_norm_128_bitint(res, target_ctype);
		res->norm_ctype = target_ctype;
		return res;
	}
}

static struct storage *emit_compound_assign_val(struct expression *expr,
						struct expression *target,
						int bop, struct storage *old,
						struct storage *rhs)
{
	struct symbol *op_ctype = is_ptr_type(target->ctype) ?
				  target->ctype :
				  (expr->op_ctype ?: expr->right->ctype);
	struct symbol *lctype = (target->ctype && op_ctype &&
				 (target->ctype->bit_size < op_ctype->bit_size ||
				  is_sub32_bitint(target->ctype)) &&
				 op_ctype->bit_size <= 32) ?
				target->ctype : op_ctype;
	struct storage *conv = widen_for_compound(old, target->ctype, op_ctype);
	struct storage *res;

	if (conv != old) {
		old = conv;
		lctype = op_ctype;
	}
	res = emit_binop_values(expr->pos, bop, op_ctype, lctype, old,
				expr->right->ctype, rhs);
	if (!res)
		return NULL;
	if (is_bool_underlying_type(target->ctype))
		return norm_bool_storage(res, op_ctype);
	return norm_bitint_storage(res, target->ctype, op_ctype);
}

static struct storage *x86_assignment(struct expression *expr)
{
	struct expression *target = expr->left;
	struct storage *val, *addr;
	int bop = compound_assign_binop(expr->op);

	if (!expr->ctype || expr->ctype == &bad_ctype)
		return NULL;
	if (is_bitfield_lvalue(target))
		return emit_bitfield_assignment(expr);

	val = x86_expression(expr->right);
	if (!val)
		return NULL;
	if (is_indirect_lvalue(target)) {
		struct storage *ptr = x86_expression(target->unop);

		if (!ptr)
			return val;
		if (bop) {
			struct storage *old = emit_indir_load(ptr,
							      target->ctype);

			val = emit_compound_assign_val(expr, target, bop, old,
						       val);
			if (!val)
				return NULL;
		}
		emit_indir_store(ptr, val, target->ctype);
		return val;
	}
	addr = x86_address_gen(target);
	if (!addr)
		return val;
	if (bop) {
		val = emit_compound_assign_val(expr, target, bop, addr, val);
		if (!val)
			return NULL;
	}
	addr->norm_ctype = NULL;

	switch (val->type) {
	/* copy, where both operands are memory */
	case STOR_SYM:
		if (val->flags & STOR_LABEL_VAL) {
			emit_move(val, addr, expr->left->ctype, NULL);
			break;
		}
		/* fall through */
	case STOR_PSEUDO:
	case STOR_ARG:
		emit_copy(addr, val, expr->ctype);
		break;

	/* copy, one or zero operands are memory */
	case STOR_VALUE:
		if (expr->left->ctype && expr->left->ctype->bit_size > 32) {
			emit_copy(addr, val, expr->left->ctype);
			break;
		}
		/* fall through */
	case STOR_REG:
	case STOR_LABEL:
	case STOR_LABELSYM:
		emit_move(val, addr, expr->left->ctype, NULL);
		break;
	}
	return val;
}

static struct storage *x86_access(struct expression *expr)
{
	return x86_address_gen(expr);
}

static struct storage *x86_preop(struct expression *expr)
{
	/*
	 * '*' is an lvalue access, and is fundamentally different
	 * from an arithmetic operation. Maybe it should have an
	 * expression type of its own..
	 */
	if (expr->op == '*')
		return x86_access(expr);
	if (expr->op == SPECIAL_INCREMENT || expr->op == SPECIAL_DECREMENT)
		return emit_inc_dec(expr, 0);
	return emit_regular_preop(expr);
}

static void x86_symbol_init(struct symbol *sym)
{
	struct symbol_private *priv;
	struct expression *expr = sym->initializer;
	struct storage *new;

	if (is_unit_symbol(sym)) {
		stor_sym_init(sym);
		return;
	}
	if (emit_local_static_scalar(sym) || emit_local_static_array(sym))
		return;

	priv = sym->aux;
	if (priv && priv->addr)
		return;
	if (!priv) {
		priv = xcalloc(1, sizeof(*priv));
		sym->aux = priv;
		add_ptr_list(&current_func->sym_list, sym);
	}

	if (is_local_init_list(sym, expr)) {
		emit_local_init_list(priv, sym);
		return;
	}
	if (expr) {
		new = x86_expression(expr);
		if (!priv->addr && needs_local_slot(sym, expr, new)) {
			priv->addr = stack_alloc(store_alloc_bytes(sym->bit_size) ?: 4);
			priv->addr->ctype = sym;
		}
	} else {
		new = stack_alloc(sym->bit_size >= 0 ? store_alloc_bytes(sym->bit_size) : 0);
		new->ctype = sym;
	}

	assign_local_storage(priv, new, sym);
	if (priv->addr && priv->addr->type == STOR_PSEUDO) {
		priv->addr->flags |= STOR_SYM_SLOT;
		priv->addr->ctype = sym;
	}
}

static struct storage *x86_label_expr(struct expression *expr)
{
	struct storage *stor = new_labelsym(expr->label_symbol);

	if (stor) {
		stor->flags |= STOR_LABEL_VAL;
		stor->ctype = &ptr_ctype;
	}
	return stor;
}

static struct storage *x86_statement_expr(struct expression *expr)
{
	struct statement *stmt = expr->statement;

	if (stmt && stmt->type == STMT_COMPOUND && stmt->ret) {
		struct inline_ret_frame frame;
		struct symbol *ret_sym = stmt->ret;

		frame.ret_sym = ret_sym;
		frame.ret_label = new_label();
		frame.ret_slot = NULL;
		if (!is_void_type(ret_sym) && ret_sym->bit_size > 0) {
			frame.ret_slot = stack_alloc(store_alloc_bytes(ret_sym->bit_size));
			frame.ret_slot->ctype = ret_sym;
		}
		frame.next = current_func->inline_ret_stack;
		current_func->inline_ret_stack = &frame;

		x86_statement(stmt);

		current_func->inline_ret_stack = frame.next;
		emit_label(frame.ret_label, "end inline");
		invalidate_reg_cache();
		return frame.ret_slot;
	}
	return x86_statement(stmt);
}

static void emit_load_le32(struct storage *base, int off, unsigned int avail,
			   struct storage *dst)
{
	if (avail >= 4) {
		emit_move(offset_storage(base, off), dst, &uint_ctype, NULL);
	} else if (avail == 3) {
		struct storage *tmp = get_reg(&regclass_32);

		emit_move(offset_storage(base, off + 2), dst, &uchar_ctype, NULL);
		insn("shll", new_val(16), dst, NULL);
		clear_reg_cache(dst->reg);
		emit_move(offset_storage(base, off), tmp, &ushort_ctype, NULL);
		insn("orl", tmp, dst, NULL);
		clear_reg_cache(dst->reg);
		put_reg(tmp);
	} else if (avail == 2) {
		emit_move(offset_storage(base, off), dst, &ushort_ctype, NULL);
	} else if (avail == 1) {
		emit_move(offset_storage(base, off), dst, &uchar_ctype, NULL);
	} else {
		emit_move(new_val(0), dst, &uint_ctype, NULL);
	}
}

/*
 * Extract the bitfield or unaligned member of type ctype that starts at bit
 * bit_rem of byte byte_off of the memory storage base. base_size is the
 * size of base in bytes or 0 if unknown. Return a stack slot holding the
 * zero- or sign-extended value, or NULL if the width is not supported.
 */
static struct storage *emit_bitfield_extract(struct storage *base, int byte_off,
					     unsigned int bit_rem,
					     unsigned int base_size,
					     struct symbol *ctype)
{
	struct storage *res;
	int bf_bits = ctype->bit_size;

	if (bf_bits > 0 && bf_bits <= 32 &&
	    bit_rem + (unsigned int)bf_bits <= 32) {
		unsigned int base_bytes = base_size ? base_size : 4;
		unsigned int avail = (unsigned int)byte_off < base_bytes ?
				     base_bytes - (unsigned int)byte_off : 0;
		struct storage *reg = get_reg(&regclass_32);

		res = stack_alloc(4);
		res->ctype = ctype;
		emit_load_le32(base, byte_off, avail, reg);
		if (is_signed_type(ctype)) {
			unsigned int lsh = 32 - bit_rem - (unsigned int)bf_bits;
			unsigned int rsh = 32 - (unsigned int)bf_bits;

			if (lsh)
				insn("shll", new_val(lsh), reg, NULL);
			if (rsh)
				insn("sarl", new_val(rsh), reg, NULL);
		} else {
			if (bit_rem)
				insn("shrl", new_val(bit_rem), reg, NULL);
			if (bf_bits < 32)
				insn("andl", new_val((1ULL << bf_bits) - 1),
				     reg, NULL);
		}
		clear_reg_cache(reg->reg);
		emit_move(reg, res, &int_ctype, NULL);
		put_reg(reg);
		return res;
	}
	if (bf_bits > 0 && bf_bits <= 64 &&
	    bit_rem + (unsigned int)bf_bits <= 64) {
		unsigned int base_bytes = base_size ? base_size : 8;
		unsigned int avail = (unsigned int)byte_off < base_bytes ?
				     base_bytes - (unsigned int)byte_off : 0;
		struct storage *eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);

		res = stack_alloc(bf_bits > 32 ? 8 : 4);
		res->ctype = ctype;
		emit_load_le32(base, byte_off, avail, REG_EAX);
		emit_load_le32(base, byte_off + 4,
			       avail > 4 ? avail - 4 : 0, REG_EDX);
		if (bit_rem) {
			char s[48];

			sprintf(s, "\tshrdl\t$%u, %%edx, %%eax\n", bit_rem);
			push_text_atom(current_func, s);
			insn("shrl", new_val(bit_rem), REG_EDX, NULL);
			clear_reg_cache(REG_EAX->reg);
			clear_reg_cache(REG_EDX->reg);
		}
		if (bf_bits <= 32) {
			if (is_signed_type(ctype) && bf_bits < 32) {
				unsigned int sh = 32 - (unsigned int)bf_bits;

				insn("shll", new_val(sh), REG_EAX, NULL);
				insn("sarl", new_val(sh), REG_EAX, NULL);
			} else if (!is_signed_type(ctype) && bf_bits < 32) {
				insn("andl", new_val((1ULL << bf_bits) - 1),
				     REG_EAX, NULL);
			}
			clear_reg_cache(REG_EAX->reg);
			emit_move(REG_EAX, res, &int_ctype, NULL);
		} else {
			if (bf_bits < 64) {
				unsigned int rem = (unsigned int)bf_bits - 32;

				if (is_signed_type(ctype)) {
					insn("shll", new_val(32 - rem), REG_EDX, NULL);
					insn("sarl", new_val(32 - rem), REG_EDX, NULL);
				} else {
					insn("andl", new_val((1ULL << rem) - 1),
					     REG_EDX, NULL);
				}
				clear_reg_cache(REG_EDX->reg);
			}
			emit_move(REG_EAX, offset_storage(res, 0),
				  &uint_ctype, NULL);
			emit_move(REG_EDX, offset_storage(res, 4),
				  &uint_ctype, NULL);
		}
		put_reg(eax_edx);
		return res;
	}
	if ((bf_bits > 64 && bf_bits <= 128) ||
	    (bf_bits > 0 && bit_rem + (unsigned int)bf_bits > 64)) {
		/*
		 * Wide or unaligned bitfield: assemble each result word
		 * from two adjacent source words, then zero- or
		 * sign-extend the top result word.
		 */
		unsigned int base_bytes = base_size ? base_size : 16;
		unsigned int nwords = ((unsigned int)bf_bits + 31) / 32;
		unsigned int top_bits = (unsigned int)bf_bits - (nwords - 1) * 32;
		struct storage *eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);
		unsigned int w;

		res = stack_alloc(nwords * 4);
		res->ctype = ctype;
		for (w = 0; w < nwords; w++) {
			int off = byte_off + (int)(w * 4);
			unsigned int avail = (unsigned int)off < base_bytes ?
					     base_bytes - (unsigned int)off : 0;

			emit_load_le32(base, off, avail, REG_EAX);
			if (bit_rem) {
				char s[48];

				emit_load_le32(base, off + 4,
					       avail > 4 ? avail - 4 : 0, REG_EDX);
				sprintf(s, "\tshrdl\t$%u, %%edx, %%eax\n", bit_rem);
				push_text_atom(current_func, s);
				clear_reg_cache(REG_EAX->reg);
				clear_reg_cache(REG_EDX->reg);
			}
			if (w == nwords - 1 && top_bits < 32) {
				if (is_signed_type(ctype)) {
					insn("shll", new_val(32 - top_bits), REG_EAX, NULL);
					insn("sarl", new_val(32 - top_bits), REG_EAX, NULL);
				} else {
					insn("andl", new_val((1ULL << top_bits) - 1),
					     REG_EAX, NULL);
				}
				clear_reg_cache(REG_EAX->reg);
			}
			emit_move(REG_EAX, offset_storage(res, (int)(w * 4)),
				  &uint_ctype, NULL);
		}
		put_reg(eax_edx);
		return res;
	}
	return NULL;
}

static struct storage *emit_slice_expr(struct expression *expr)
{
	struct storage *base = x86_expression(expr->base);
	struct symbol *base_ctype = expr->base ? expr->base->ctype : NULL;
	struct symbol *ctype = expr->ctype;
	struct symbol *base_ct = ctype;
	unsigned int bit_off = expr->r_bitpos;
	unsigned int bit_rem = bit_off % 8;
	int byte_off = (int)(bit_off / 8);
	bool is_bf;
	struct storage *res;

	if (!base || !ctype)
		return NULL;

	if (base_ct->type == SYM_NODE)
		base_ct = base_ct->ctype.base_type;
	is_bf = base_ct && base_ct->type == SYM_BITFIELD;

	if (!is_mem_storage(base)) {
		unsigned int bbits = (base_ctype && base_ctype->bit_size > 0) ?
				     (unsigned int)base_ctype->bit_size : 32;
		struct storage *tmp = stack_alloc(store_alloc_bytes(bbits));

		tmp->ctype = base_ctype;
		if (bbits > 32)
			emit_copy(tmp, base, base_ctype);
		else
			emit_move(base, tmp, base_ctype, NULL);
		base = tmp;
	}

	if (is_bf || bit_rem != 0) {
		unsigned int base_size = (base_ctype && base_ctype->bit_size > 0) ?
					 bits_to_bytes(base_ctype->bit_size) : 0;

		res = emit_bitfield_extract(base, byte_off, bit_rem, base_size, ctype);
		if (res)
			return res;
	}

	res = new_storage(base->type);
	*res = *base;
	res->reg = NULL;
	res->norm_ctype = NULL;
	res->ctype = ctype;
	res->byte_offset += byte_off;
	if (ctype && ctype->bit_size > 32 && is_subcontainer_bitint(ctype))
		res = norm_bitint_storage(res, ctype, ctype);
	return res;
}

/*
 * Bitfield lvalues. The container of a bitfield are the bytes that hold
 * bits [0, bit_offset + bit_size) starting at the address of the access.
 * Loads copy the container to a stack slot and extract the field from it.
 * Stores copy the container to a stack slot, replace the bits of the field
 * and write the container back, which preserves the neighbouring fields.
 */
static bool is_bitfield_lvalue(struct expression *expr)
{
	struct symbol *ctype;

	if (!expr || expr->type != EXPR_PREOP || expr->op != '*' || !expr->unop)
		return false;
	ctype = expr->ctype;
	if (!ctype || !is_bitfield_type(ctype))
		return false;
	return ctype->bit_size > 0 && ctype->bit_size <= 128;
}

static unsigned int bitfield_container_bytes(struct symbol *ctype)
{
	return bits_to_bytes(ctype->bit_offset + ctype->bit_size);
}

/* Evaluate the address of a bitfield lvalue into a stack slot. */
static struct storage *bitfield_address(struct expression *expr)
{
	struct storage *addr = x86_expression(expr->unop);
	struct storage *ptr;

	if (!addr)
		return NULL;
	ptr = stack_alloc(4);
	ptr->ctype = &ptr_ctype;
	emit_move(addr, REG_EAX, &ptr_ctype, NULL);
	emit_move(REG_EAX, ptr, &ptr_ctype, NULL);
	return ptr;
}

/*
 * Copy nbytes bytes between the memory at ptr and the stack slot tmp. If
 * 'store' is true the copy goes from tmp to memory, otherwise from memory to
 * tmp. Only the bytes of the container are accessed in memory.
 */
static void bitfield_container_copy(struct storage *ptr, struct storage *tmp,
				    unsigned int nbytes, bool store)
{
	struct function *f = current_func;
	unsigned int off = 0;
	char s[48];

	while (off < nbytes) {
		unsigned int rem = nbytes - off;
		unsigned int chunk = rem >= 4 ? 4 : rem >= 2 ? 2 : 1;
		struct symbol *ct = chunk == 4 ? &uint_ctype :
				    chunk == 2 ? &ushort_ctype : &uchar_ctype;
		struct storage *reg = chunk == 4 ? REG_ECX :
				      chunk == 2 ? word_reg(REG_ECX) : byte_reg(REG_ECX);
		const char *suf = chunk == 4 ? "l" : chunk == 2 ? "w" : "b";
		const char *rname = chunk == 4 ? "%ecx" : chunk == 2 ? "%cx" : "%cl";

		clear_reg_cache(REG_EAX->reg);
		clear_reg_cache(REG_ECX->reg);
		emit_move(ptr, REG_EAX, &ptr_ctype, NULL);
		if (store) {
			emit_move(offset_storage(tmp, (int)off), REG_ECX, ct, NULL);
			sprintf(s, "\tmov%s\t%s, %u(%%eax)\n", suf, rname, off);
			push_text_atom(f, s);
		} else {
			if (chunk == 4)
				sprintf(s, "\tmovl\t%u(%%eax), %%ecx\n", off);
			else
				sprintf(s, "\tmovz%sl\t%u(%%eax), %%ecx\n", suf, off);
			push_text_atom(f, s);
			clear_reg_cache(REG_ECX->reg);
			emit_move(reg, offset_storage(tmp, (int)off), ct, NULL);
		}
		off += chunk;
	}
	clear_reg_cache(REG_EAX->reg);
	clear_reg_cache(REG_ECX->reg);
	if (store)
		invalidate_reg_cache();
}

static struct storage *bitfield_container_load(struct storage *ptr,
					       unsigned int nbytes)
{
	struct storage *tmp = stack_alloc((int)((nbytes + 3) / 4 * 4));

	bitfield_container_copy(ptr, tmp, nbytes, false);
	return tmp;
}

static struct storage *bitfield_extract_from(struct storage *tmp,
					     struct symbol *ctype)
{
	unsigned int boff = ctype->bit_offset;

	return emit_bitfield_extract(tmp, (int)(boff / 8), boff % 8,
				     bitfield_container_bytes(ctype), ctype);
}

/* Word w of the value val that is vbits wide; words above vbits read as 0. */
static struct storage *bitfield_value_word(struct storage *val, int vbits,
					   int w)
{
	if (w < 0 || w * 32 >= vbits)
		return new_val(0);
	if (vbits <= 32)
		return val;
	return select_word_32(val, (unsigned int)w);
}

/*
 * Replace bits [bit_offset, bit_offset + bit_size) of the container in tmp
 * with the low bits of val, a value that is vbits wide.
 */
static void bitfield_insert(struct storage *tmp, struct symbol *ctype,
			    struct storage *val, int vbits)
{
	unsigned int boff = ctype->bit_offset;
	unsigned int bits = ctype->bit_size;
	unsigned int q = boff / 32, r = boff % 32;
	unsigned int first = boff / 32, last = (boff + bits - 1) / 32;
	struct storage *eax_edx = get_hardreg(hardreg_storage_table + EAX_EDX, 1);
	struct storage *reg = get_reg(&regclass_32);
	unsigned int k;

	for (k = first; k <= last; k++) {
		unsigned int lo = (boff > k * 32 ? boff : k * 32) - k * 32;
		unsigned int hi = ((boff + bits < k * 32 + 32) ?
				   boff + bits : k * 32 + 32) - k * 32;
		unsigned int mask = (unsigned int)(((hi - lo) >= 32 ? ~0ULL :
						    (1ULL << (hi - lo)) - 1) << lo);

		emit_move(bitfield_value_word(val, vbits, (int)k - (int)q),
			  REG_EAX, &uint_ctype, NULL);
		if (r) {
			char s[48];

			emit_move(bitfield_value_word(val, vbits, (int)k - (int)q - 1),
				  REG_EDX, &uint_ctype, NULL);
			sprintf(s, "\tshldl\t$%u, %%edx, %%eax\n", r);
			push_text_atom(current_func, s);
			clear_reg_cache(REG_EDX->reg);
		}
		clear_reg_cache(REG_EAX->reg);
		if (mask != ~0U) {
			insn("andl", new_val((int)mask), REG_EAX, NULL);
			emit_move(offset_storage(tmp, (int)(k * 4)), reg,
				  &uint_ctype, NULL);
			insn("andl", new_val((int)~mask), reg, NULL);
			insn("orl", reg, REG_EAX, NULL);
			clear_reg_cache(reg->reg);
			clear_reg_cache(REG_EAX->reg);
		}
		emit_move(REG_EAX, offset_storage(tmp, (int)(k * 4)),
			  &uint_ctype, NULL);
	}
	put_reg(reg);
	put_reg(eax_edx);
}

/*
 * Copy the value val of type vtype into a stack slot of nwords words,
 * zero- or sign-extending it according to vtype.
 */
static struct storage *bitfield_widen(struct storage *val, struct symbol *vtype,
				      unsigned int nwords)
{
	int vbits = vtype->bit_size > 0 ? vtype->bit_size : 32;
	int vwidth = effective_int_width(vtype);
	unsigned int vwords, top_bits;
	struct storage *res = stack_alloc((int)(nwords * 4));
	struct storage *reg = get_reg(&regclass_32);
	unsigned int sv_w[4] = { 0 };
	bool is_signed = is_signed_type(vtype);
	bool need_norm;
	unsigned int w;

	if (vwidth <= 0)
		vwidth = vbits;
	vwords = ((unsigned int)vwidth + 31) / 32;
	top_bits = (unsigned int)vwidth - (vwords - 1) * 32;
	need_norm = !is_bitfield_type(vtype) && top_bits < 32 &&
		    (vwidth < vbits || val->type == STOR_REG);
	if (val->type == STOR_VALUE)
		stor_value_words(val, vtype, sv_w);

	for (w = 0; w < nwords; w++) {
		if (val->type == STOR_VALUE) {
			unsigned int word = w < 4 ? sv_w[w] :
				(is_signed && (int)sv_w[3] < 0 ? ~0U : 0U);

			emit_move(new_val((int)word), reg, &int_ctype, NULL);
		} else if (w < vwords) {
			if (vbits < 32 && !is_bitfield_type(vtype))
				emit_move(val, reg, vtype, NULL);
			else if (vbits <= 32)
				emit_move(val, reg, &uint_ctype, NULL);
			else
				emit_move(select_word_32(val, w), reg,
					  &uint_ctype, NULL);
			if (need_norm && w == vwords - 1) {
				if (is_signed) {
					unsigned int sh = 32 - top_bits;

					insn("shll", new_val(sh), reg, NULL);
					insn("sarl", new_val(sh), reg, NULL);
				} else {
					insn("andl",
					     new_val((1ULL << top_bits) - 1),
					     reg, NULL);
				}
				clear_reg_cache(reg->reg);
			}
		} else if (w == vwords) {
			if (is_signed)
				insn("sarl", new_val(31), reg, NULL);
			else
				emit_move(new_val(0), reg, &uint_ctype, NULL);
			clear_reg_cache(reg->reg);
		}
		emit_move(reg, offset_storage(res, (int)(w * 4)),
			  &uint_ctype, NULL);
	}
	put_reg(reg);
	return res;
}

static struct storage *emit_bitfield_load(struct expression *expr)
{
	struct storage *ptr = bitfield_address(expr);

	if (!ptr)
		return NULL;
	return bitfield_extract_from(
		bitfield_container_load(ptr, bitfield_container_bytes(expr->ctype)),
		expr->ctype);
}

static struct expression *strip_implied_cast(struct expression *expr,
					     struct symbol *ctype)
{
	while (expr && (expr->type == EXPR_IMPLIED_CAST ||
			expr->type == EXPR_CAST) &&
	       expr->ctype == ctype && expr->cast_expression &&
	       expr->cast_expression->ctype &&
	       !is_float_type(expr->cast_expression->ctype) &&
	       !is_ptr_type(expr->cast_expression->ctype))
		expr = expr->cast_expression;
	return expr;
}

static void store_bitfield_value(struct storage *ptr, struct storage *tmp,
				 struct storage *val, struct symbol *ctype,
				 struct symbol *vtype)
{
	unsigned int nbytes = bitfield_container_bytes(ctype);
	unsigned int nwords = ((unsigned int)ctype->bit_size + 31) / 32;

	if (is_bool_underlying_type(ctype)) {
		val = norm_bool_storage(val, vtype);
		vtype = &bool_ctype;
	}
	val = bitfield_widen(val, vtype, nwords);
	bitfield_insert(tmp, ctype, val, (int)(nwords * 32));
	bitfield_container_copy(ptr, tmp, nbytes, true);
}

static struct storage *emit_bitfield_assignment(struct expression *expr)
{
	struct expression *target = expr->left;
	struct symbol *ctype = target->ctype;
	struct expression *right = expr->right;
	unsigned int nbytes = bitfield_container_bytes(ctype);
	int bop = compound_assign_binop(expr->op);
	struct storage *val, *ptr, *tmp;
	struct symbol *vtype;

	if (!bop)
		right = strip_implied_cast(right, ctype);
	vtype = right->ctype;
	val = x86_expression(right);
	if (!val || !vtype)
		return NULL;
	ptr = bitfield_address(target);
	if (!ptr)
		return NULL;
	tmp = bitfield_container_load(ptr, nbytes);
	if (bop) {
		struct symbol *op_ctype = expr->op_ctype ?: vtype;
		unsigned int op_words = op_ctype->bit_size > 32 ?
					((unsigned int)op_ctype->bit_size + 31) / 32 : 1;
		struct storage *old = bitfield_extract_from(tmp, ctype);

		if (!old)
			return NULL;
		old = bitfield_widen(old, ctype, op_words);
		old->ctype = op_ctype;
		old = norm_bitint_storage(old, op_ctype, &uint_ctype);
		val = emit_binop_values(expr->pos, bop, op_ctype, op_ctype, old,
					vtype, val);
		if (!val)
			return NULL;
		vtype = op_ctype;
	}
	store_bitfield_value(ptr, tmp, val, ctype, vtype);
	return bitfield_extract_from(tmp, ctype);
}

static struct storage *emit_bitfield_inc_dec(struct expression *expr, int postop)
{
	struct expression *target = expr->unop;
	struct symbol *ctype = target->ctype;
	unsigned int nbytes = bitfield_container_bytes(ctype);
	unsigned int nwords = ((unsigned int)ctype->bit_size + 31) / 32;
	struct storage *ptr, *tmp, *old, *new;
	bool inc = expr->op == SPECIAL_INCREMENT;
	unsigned int w;

	ptr = bitfield_address(target);
	if (!ptr)
		return NULL;
	tmp = bitfield_container_load(ptr, nbytes);
	old = bitfield_extract_from(tmp, ctype);
	if (!old)
		return NULL;
	new = bitfield_widen(old, ctype, nwords);
	if (is_bool_underlying_type(ctype)) {
		if (inc)
			emit_move(new_val(1), new, &uint_ctype, NULL);
		else
			insn("xorl", new_val(1), new, NULL);
	} else {
		insn(inc ? "addl" : "subl", new_val(1), offset_storage(new, 0), NULL);
		for (w = 1; w < nwords; w++)
			insn(inc ? "adcl" : "sbbl", new_val(0),
			     offset_storage(new, (int)(w * 4)), NULL);
	}
	invalidate_reg_cache();
	bitfield_insert(tmp, ctype, new, (int)(nwords * 32));
	bitfield_container_copy(ptr, tmp, nbytes, true);
	return postop ? old : bitfield_extract_from(tmp, ctype);
}

/* Store the value val of type ctype at the memory location dst. */
static void emit_init_store(struct storage *dst, struct storage *val,
			    struct symbol *ctype)
{
	switch (val->type) {
	case STOR_SYM:
		if (val->flags & STOR_LABEL_VAL) {
			emit_move(val, dst, ctype, NULL);
			break;
		}
		/* fall through */
	case STOR_PSEUDO:
	case STOR_ARG:
		emit_copy(dst, val, ctype);
		break;
	case STOR_VALUE:
		if (ctype->bit_size > 32) {
			emit_copy(dst, val, ctype);
			break;
		}
		/* fall through */
	case STOR_REG:
	case STOR_LABEL:
	case STOR_LABELSYM:
		emit_move(val, dst, ctype, NULL);
		break;
	default:
		break;
	}
}

/* Set bytes [off, off + bytes) of the stack slot slot to zero. */
static void emit_init_zero(struct storage *slot, unsigned int off,
			   unsigned int bytes)
{
	unsigned int end = off + bytes;

	while (off < end) {
		unsigned int rem = end - off;
		struct symbol *ct = rem >= 4 ? &uint_ctype :
				    rem >= 2 ? &ushort_ctype : &uchar_ctype;

		emit_move(new_val(0), offset_storage(slot, (int)off), ct, NULL);
		off += bits_to_bytes(ct->bit_size);
	}
}

/*
 * Store the value of the initializer expression expr in the bit-field
 * ctype at byte offset off of the stack slot slot. Insert the value into
 * the container like emit_bitfield_assignment() does so that the
 * neighbouring fields are preserved.
 */
static void emit_init_bitfield(struct storage *slot, unsigned int off,
			       struct expression *expr, struct symbol *ctype)
{
	unsigned int nbytes = bitfield_container_bytes(ctype);
	struct expression *right = strip_implied_cast(expr, ctype);
	struct symbol *vtype = right->ctype;
	struct storage *val, *ptr, *tmp;

	val = x86_expression(right);
	if (!val || !vtype)
		return;
	ptr = stack_alloc(4);
	ptr->ctype = &ptr_ctype;
	clear_reg_cache(REG_EAX->reg);
	insn("leal", offset_storage(slot, (int)off), REG_EAX, NULL);
	emit_move(REG_EAX, ptr, &ptr_ctype, NULL);
	tmp = bitfield_container_load(ptr, nbytes);
	store_bitfield_value(ptr, tmp, val, ctype, vtype);
}

/*
 * Store the elements of the string literal str in the character array of
 * type ctype at byte offset off of the stack slot slot, and zero the
 * elements after the string.
 */
static void emit_init_string(struct storage *slot, unsigned int off,
			     struct string *str, struct symbol *ctype)
{
	struct symbol *chr = array_leaf_elem_type(ctype);
	unsigned int bytes = bits_to_bytes(ctype->bit_size);
	unsigned int elem_bytes, i;

	if (!chr || chr->bit_size <= 0)
		return;
	elem_bytes = bits_to_bytes(chr->bit_size);
	for (i = 0; (i + 1) * elem_bytes <= bytes; i++) {
		unsigned char c = i < (unsigned int)str->length ?
				  str->data[i] : 0;
		int pos = (int)(off + i * elem_bytes);
		struct storage *dst = offset_storage(slot, pos);

		emit_move(new_val(c), dst, chr, NULL);
	}
}

/* Store the initializer value expr of type ctype at offset off of slot. */
static void emit_init_value(struct storage *slot, unsigned int off,
			    struct expression *expr, struct symbol *ctype)
{
	struct storage *val;
	struct string *str;

	if (!ctype)
		ctype = expr->ctype;
	if (!ctype || ctype->bit_size <= 0)
		return;
	if (is_bitfield_type(ctype)) {
		if (ctype->bit_size <= 128)
			emit_init_bitfield(slot, off, expr, ctype);
		return;
	}
	if (is_array_type(ctype)) {
		str = array_init_string(expr);
		if (str) {
			emit_init_string(slot, off, str, ctype);
			return;
		}
	}
	val = x86_expression(expr);
	if (val)
		emit_init_store(offset_storage(slot, (int)off), val, ctype);
}

/* The member of a union of an automatic object that was initialized last. */
struct init_union {
	unsigned int off;
	struct symbol *union_type;
	struct symbol *member;
};

struct init_ctx {
	struct storage *slot;
	struct init_union *unions;
	unsigned int nr;
	unsigned int cap;
};

/*
 * Track the union members that the designators of an initializer entry
 * select. If an entry selects another member of a union than an earlier
 * entry, zero the union first so that no bytes of the earlier member
 * remain, and forget the members of the unions nested in it, as
 * linearize_initializer() and expand.c do.
 */
static void emit_init_union_steps(struct init_ctx *ctx, unsigned int off,
				  const struct init_union_step *step)
{
	for (; step; step = step->next) {
		unsigned int u_off = off + step->offset;
		unsigned int u_bytes, i, j, out;
		struct init_union *u;

		if (!step->union_type || step->union_type->bit_size <= 0)
			continue;
		u_bytes = bits_to_bytes(step->union_type->bit_size);
		for (i = 0; i < ctx->nr; i++) {
			u = &ctx->unions[i];
			if (u->off == u_off &&
			    u->union_type == step->union_type)
				break;
		}
		if (i == ctx->nr) {
			if (ctx->nr >= ctx->cap) {
				unsigned int cap = ctx->cap ? ctx->cap * 2 : 8;

				u = realloc(ctx->unions, cap * sizeof(*u));
				if (!u)
					die("OOM in emit_init_union_steps");
				ctx->unions = u;
				ctx->cap = cap;
			}
			u = &ctx->unions[ctx->nr++];
			u->off = u_off;
			u->union_type = step->union_type;
			u->member = step->member;
			continue;
		}
		if (ctx->unions[i].member == step->member)
			continue;
		ctx->unions[i].member = step->member;
		emit_init_zero(ctx->slot, u_off, u_bytes);
		for (j = out = i + 1; j < ctx->nr; j++) {
			u = &ctx->unions[j];
			if (u->off >= u_off &&
			    u->off + bits_to_bytes(u->union_type->bit_size) <=
			    u_off + u_bytes)
				continue;
			ctx->unions[out++] = *u;
		}
		ctx->nr = out;
	}
}

/*
 * Emit the stores of the initializer expr of a sub-object of type ctype at
 * byte offset off of the stack slot of ctx. The entries of an initializer
 * list carry offsets relative to the sub-object that contains the list.
 * Process the entries in order so that later designators override earlier
 * ones and zero a sub-object first if a later initializer list replaces
 * it, as linearize_initializer() does.
 */
static void emit_init_expr(struct init_ctx *ctx, unsigned int off,
			   struct expression *expr, struct symbol *ctype,
			   bool zero_nested)
{
	struct expression *entry;
	unsigned int nr, stride, i;
	bool seen = false;

	if (!expr)
		return;
	switch (expr->type) {
	case EXPR_INITIALIZER:
		emit_init_union_steps(ctx, off, expr->init_union_steps);
		if (zero_nested && expr->ctype && expr->ctype->bit_size > 0)
			emit_init_zero(ctx->slot, off + expr->init_base_offset,
				       bits_to_bytes(expr->ctype->bit_size));
		FOR_EACH_PTR(expr->expr_list, entry) {
			emit_init_expr(ctx, off, entry, NULL,
				       expr->init_unsorted && seen);
			seen = true;
		} END_FOR_EACH_PTR(entry);
		break;
	case EXPR_POS:
		emit_init_union_steps(ctx, off, expr->pos_union_steps);
		nr = expr->init_nr ? expr->init_nr : 1;
		stride = expr->ctype && expr->ctype->bit_size > 0 ?
			 bits_to_bytes(expr->ctype->bit_size) : 0;
		for (i = 0; i < nr; i++)
			emit_init_expr(ctx, off + expr->init_offset +
				       i * stride, expr->init_expr,
				       expr->ctype, zero_nested);
		break;
	case EXPR_IDENTIFIER:
	case EXPR_INDEX:
		break;
	default:
		emit_init_value(ctx->slot, off, expr, ctype);
		break;
	}
}

/*
 * Initialize the automatic object sym from its initializer list: give it a
 * stack slot, zero the slot [6.7.9.21] and store the values of the list.
 */
static void emit_local_init_list(struct symbol_private *priv,
				 struct symbol *sym)
{
	unsigned int bytes = store_alloc_bytes(sym->bit_size);
	struct init_ctx ctx = { NULL, };

	if (!priv->addr) {
		priv->addr = stack_alloc(bytes ?: 4);
		priv->addr->flags |= STOR_SYM_SLOT;
		priv->addr->ctype = sym;
	}
	if (priv->addr->type != STOR_PSEUDO)
		return;
	ctx.slot = priv->addr;
	emit_init_zero(ctx.slot, 0, bytes);
	emit_init_expr(&ctx, 0, sym->initializer, sym, false);
	free(ctx.unions);
	invalidate_reg_cache();
}

/*
 * Print out an expression. Return the pseudo that contains the
 * variable.
 */
static struct storage *x86_expression(struct expression *expr)
{
	if (!expr)
		return NULL;

	if (!expr->ctype) {
		struct position *pos = &expr->pos;
		printf("\tno type at %s:%d:%d\n",
			stream_name(pos->stream),
			pos->line, pos->pos);
		return NULL;
	}

	switch (expr->type) {
	default:
		return NULL;
	case EXPR_CALL:
		return x86_call_expression(expr);

	case EXPR_ASSIGNMENT:
		return x86_assignment(expr);

	case EXPR_SLICE:
		return emit_slice_expr(expr);

	case EXPR_COMPARE:
		return emit_compare(expr);
	case EXPR_BINOP:
		return emit_binop(expr);
	case EXPR_COMMA:
		x86_expression(expr->left);
		return x86_expression(expr->right);
	case EXPR_LOGICAL:
		return emit_logical_expr(expr);
	case EXPR_PREOP:
		return x86_preop(expr);
	case EXPR_POSTOP:
		return emit_postop(expr);
	case EXPR_SYMBOL:
		return emit_symbol_address(expr->symbol);
	case EXPR_DEREF:
	case EXPR_SIZEOF:
	case EXPR_ALIGNOF:
		warning(expr->pos, "invalid expression after evaluation");
		return NULL;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return emit_cast_expr(expr);
	case EXPR_VALUE:
		return emit_value(expr);
	case EXPR_STRING:
		return emit_string_expr(expr);
	case EXPR_INITIALIZER:
		warning(expr->pos, "unexpected initializer list");
		return NULL;
	case EXPR_SELECT:
		return emit_select_expr(expr);
	case EXPR_CONDITIONAL:
		return emit_conditional_expr(expr);
	case EXPR_STATEMENT:
		return x86_statement_expr(expr);
	case EXPR_LABEL:
		return x86_label_expr(expr);

	// None of these should exist as direct expressions: they are only
	// valid as sub-expressions of initializers.
	case EXPR_POS:
		warning(expr->pos, "unable to show plain initializer position expression");
		return NULL;
	case EXPR_IDENTIFIER:
		warning(expr->pos, "unable to show identifier expression");
		return NULL;
	case EXPR_INDEX:
		warning(expr->pos, "unable to show index expression");
		return NULL;
	case EXPR_TYPE:
		warning(expr->pos, "unable to show type expression");
		return NULL;
	case EXPR_FVALUE:
		warning(expr->pos, "floating point support is not implemented");
		return NULL;
	}
	return NULL;
}
