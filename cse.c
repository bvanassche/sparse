/*
 * CSE - walk the linearized instruction flow, and
 * see if we can simplify it and apply CSE on it.
 *
 * Copyright (C) 2004 Linus Torvalds
 */

#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <assert.h>

#include "parse.h"
#include "expression.h"
#include "flowgraph.h"
#include "linearize.h"
#include "flow.h"
#include "cse.h"
#include "ieee754.h"

#define INSN_HASH_SIZE 256
static struct instruction_list *insn_hash_table[INSN_HASH_SIZE];

static void setfval_128_bits(const struct instruction *insn,
			     unsigned long long *hi,
			     unsigned long long *lo)
{
	if (insn->fvalue_b128 || insn->fvalue_dd) {
		*hi = insn->fvalue_b128_hi;
		*lo = insn->fvalue_b128_lo;
		return;
	}
	if (is_ibm_double_double_type(insn->type)) {
		unsigned long long b128_hi, b128_lo;

		encode_binary128((double)insn->fvalue, &b128_hi, &b128_lo);
		binary128_to_ibm_dd(b128_hi, b128_lo, hi, lo);
		return;
	}
	encode_binary128(insn->fvalue, hi, lo);
}

static unsigned long fold_hash64(unsigned long long v)
{
	v ^= v >> 32;
	v ^= v >> 16;
	return (unsigned long)v;
}

static int phi_compare(pseudo_t phi1, pseudo_t phi2)
{
	const struct instruction *def1 = phi1->def;
	const struct instruction *def2 = phi2->def;

	if (def1->src1 != def2->src1)
		return (uintptr_t)def1->src1 < (uintptr_t)def2->src1 ? -1 : 1;
	if (def1->bb != def2->bb)
		return (uintptr_t)def1->bb < (uintptr_t)def2->bb ? -1 : 1;
	return 0;
}


static struct symbol *unwrap_bitint_type(struct symbol *type, int *width)
{
	int w;

	if (!type || !is_bitint_type(type))
		return NULL;
	while (type && (type->type == SYM_NODE || type->type == SYM_RESTRICT))
		type = type->ctype.base_type;
	if (!type)
		return NULL;
	w = effective_int_width(type);
	if (w <= 0 || w >= type->bit_size)
		return NULL;
	if (width)
		*width = w;
	return type;
}

static unsigned long hash_bitint_type(struct symbol *type)
{
	struct symbol *base;
	int w;

	base = unwrap_bitint_type(type, &w);
	if (!base)
		return 0;
	return hashval((w << 1) + is_signed_type(base));
}

static int cmp_bitint_type(struct symbol *t1, struct symbol *t2)
{
	int w1 = 0, w2 = 0;
	struct symbol *b1 = unwrap_bitint_type(t1, &w1);
	struct symbol *b2 = unwrap_bitint_type(t2, &w2);
	int s1, s2;

	if (!!b1 != !!b2)
		return b1 ? 1 : -1;
	if (!b1)
		return 0;
	if (w1 != w2)
		return w1 < w2 ? -1 : 1;
	s1 = !!is_signed_type(b1);
	s2 = !!is_signed_type(b2);
	if (s1 != s2)
		return s1 < s2 ? -1 : 1;
	return 0;
}


static unsigned long hash_cmp_type(struct symbol *type)
{
	unsigned long h;

	if (!type)
		return 0;
	h = hash_bitint_type(type);
	h += hashval(((unsigned long)type->bit_size << 4) |
		     ((unsigned long)float_format_tag(type) << 1) |
		     (is_float_type(type) ? 1UL : 0UL));
	return h;
}

static int cmp_cmp_type(struct symbol *t1, struct symbol *t2)
{
	int cmp, f1, f2, fmt1, fmt2;

	if (!t1 || !t2)
		return t1 == t2 ? 0 : (t1 ? 1 : -1);
	cmp = cmp_bitint_type(t1, t2);
	if (cmp)
		return cmp;
	if (t1->bit_size != t2->bit_size)
		return t1->bit_size < t2->bit_size ? -1 : 1;
	f1 = is_float_type(t1) ? 1 : 0;
	f2 = is_float_type(t2) ? 1 : 0;
	if (f1 != f2)
		return f1 < f2 ? -1 : 1;
	fmt1 = float_format_tag(t1);
	fmt2 = float_format_tag(t2);
	if (fmt1 != fmt2)
		return fmt1 < fmt2 ? -1 : 1;
	return 0;
}

/*
 * CSE key for shift-count metadata. Identical non-negative in-range/overflow
 * 64-bit constants (such as 1L << 32 and 1UL << 32 in shift-undef-long.c) can
 * share a bucket, while non-constant counts, negative counts, and >64-bit
 * unsigned ~0ULL must stay distinct so VRP and tainted checks preserve exact
 * signedness and width semantics.
 */
static unsigned int shift_cse_meta_key(const struct instruction *insn)
{
	unsigned long long uval;
	long long sval;

	if (!insn->src2 || insn->src2->type != PSEUDO_VAL)
		return 0x10000U |
		       ((unsigned int)insn->shift_count_bitint << 9) |
		       ((unsigned int)insn->shift_count_signed << 8) |
		       insn->shift_count_width;
	uval = insn->src2->value;
	if (shift_count_is_negative(insn, uval, &sval))
		return 0x20000U |
		       ((unsigned int)insn->shift_count_bitint << 9) |
		       ((unsigned int)insn->shift_count_signed << 8) |
		       insn->shift_count_width;
	if (shift_count_is_positive_overflow(insn, uval) &&
	    uval >= 0x80000000ULL &&
	    (insn->shift_count_width > 64 || uval <= 0xffffffffULL ||
	     (insn->shift_count_bitint && !insn->shift_count_signed &&
	      (long long)uval < 0)))
		return 0x40000U;
	return 0;
}

void cse_collect(struct instruction *insn)
{
	unsigned long hash;

	hash = (insn->opcode << 3) + (insn->size >> 3);
	hash += hash_bitint_type(insn->type);
	hash += float_format_tag(insn->type);
	switch (insn->opcode) {
	case OP_BINCMP ... OP_BINCMP_END:
	case OP_FPCMP ... OP_FPCMP_END:
		hash += hash_cmp_type(insn->itype);
		hash += hashval(insn->src2);
		hash += hashval(insn->src1);
		break;

	case OP_SEL:
		hash += hashval(insn->src3);
		/* Fall through */	

	/* Binary arithmetic */
	case OP_SHL:
	case OP_LSR: case OP_ASR:
		hash += shift_cse_meta_key(insn);
		/* Fall through */
	case OP_ADD: case OP_SUB:
	case OP_MUL:
	case OP_DIVU: case OP_DIVS:
	case OP_MODU: case OP_MODS:
	case OP_AND: case OP_OR:

	/* Binary logical */
	case OP_XOR:

	/* floating-point arithmetic */
	case OP_FADD:
	case OP_FSUB:
	case OP_FMUL:
	case OP_FDIV:
		hash += hashval(insn->src2);
		/* Fall through */
	
	/* Unary */
	case OP_NOT: case OP_NEG:
	case OP_FNEG:
	case OP_SYMADDR:
		hash += hashval(insn->src1);
		break;

	case OP_LABEL:
		hash += hashval(insn->bb_true);
		break;

	case OP_SETVAL:
		hash += hashval(insn->val);
		break;

	case OP_SETFVAL: {
		unsigned long long hi, lo;

		setfval_128_bits(insn, &hi, &lo);
		hash += fold_hash64(hi);
		hash += fold_hash64(lo);
		break;
	}

	case OP_SEXT: case OP_ZEXT:
	case OP_TRUNC:
	case OP_PTRCAST:
	case OP_UTPTR: case OP_PTRTU:
		if (!insn->orig_type || insn->orig_type->bit_size < 0)
			return;
		hash += hashval(insn->src);

		// Note: see corresponding line in insn_compare()
		hash += hashval(insn->orig_type->bit_size);
		hash += hashval(effective_int_width(insn->orig_type));
		hash += hash_bitint_type(insn->orig_type);
		break;

	/* Other */
	case OP_PHI: {
		pseudo_t phi;
		FOR_EACH_PTR(insn->phi_list, phi) {
			struct instruction *def;
			if (phi == VOID || !phi->def)
				continue;
			def = phi->def;
			hash += hashval(def->src1);
			hash += hashval(def->bb);
		} END_FOR_EACH_PTR(phi);
		break;
	}

	default:
		/*
		 * Nothing to do, don't even bother hashing them,
		 * we're not going to try to CSE them
		 */
		return;
	}
	hash += hash >> 16;
	hash &= INSN_HASH_SIZE-1;
	add_instruction(insn_hash_table + hash, insn);
}

/* Compare two (sorted) phi-lists */
static int phi_list_compare(struct pseudo_list *l1, struct pseudo_list *l2)
{
	pseudo_t phi1, phi2;

	PREPARE_PTR_LIST(l1, phi1);
	PREPARE_PTR_LIST(l2, phi2);
	for (;;) {
		int cmp;

		while (phi1 && (phi1 == VOID || !phi1->def))
			NEXT_PTR_LIST(phi1);
		while (phi2 && (phi2 == VOID || !phi2->def))
			NEXT_PTR_LIST(phi2);

		if (!phi1)
			return phi2 ? -1 : 0;
		if (!phi2)
			return phi1 ? 1 : 0;
		cmp = phi_compare(phi1, phi2);
		if (cmp)
			return cmp;
		NEXT_PTR_LIST(phi1);
		NEXT_PTR_LIST(phi2);
	}
	/* Not reached, but we need to make the nesting come out right */
	FINISH_PTR_LIST(phi2);
	FINISH_PTR_LIST(phi1);
}

static int insn_compare(const void *_i1, const void *_i2)
{
	const struct instruction *i1 = _i1;
	const struct instruction *i2 = _i2;
	int size1, size2, cmp;

	if (i1->opcode != i2->opcode)
		return i1->opcode < i2->opcode ? -1 : 1;

	switch (i1->opcode) {

	/* commutative binop */
	case OP_ADD:
	case OP_MUL:
	case OP_AND: case OP_OR:
	case OP_XOR:
	case OP_SET_EQ: case OP_SET_NE:
		if (i1->src1 == i2->src2 && i1->src2 == i2->src1)
			break;
		goto case_binops;

	case OP_SEL:
		if (i1->src3 != i2->src3)
			return (uintptr_t)i1->src3 < (uintptr_t)i2->src3 ? -1 : 1;
		/* Fall-through to binops */

	/* Binary arithmetic */
	case OP_SHL:
	case OP_LSR: case OP_ASR: {
		unsigned int k1 = shift_cse_meta_key(i1);
		unsigned int k2 = shift_cse_meta_key(i2);

		if (k1 != k2)
			return k1 < k2 ? -1 : 1;
		/* Fall through */
	}
	case OP_SUB:
	case OP_DIVU: case OP_DIVS:
	case OP_MODU: case OP_MODS:

	/* Binary comparison */
	case OP_SET_LE: case OP_SET_GE:
	case OP_SET_LT: case OP_SET_GT:
	case OP_SET_B:  case OP_SET_A:
	case OP_SET_BE: case OP_SET_AE:

	/* floating-point arithmetic */
	case OP_FPCMP ... OP_FPCMP_END:
	case OP_FADD:
	case OP_FSUB:
	case OP_FMUL:
	case OP_FDIV:
	case_binops:
		if (i1->src2 != i2->src2)
			return (uintptr_t)i1->src2 < (uintptr_t)i2->src2 ? -1 : 1;
		/* Fall through to unops */

	/* Unary */
	case OP_NOT: case OP_NEG:
	case OP_FNEG:
	case OP_SYMADDR:
		if (i1->src1 != i2->src1)
			return (uintptr_t)i1->src1 < (uintptr_t)i2->src1 ? -1 : 1;
		break;

	case OP_LABEL:
		if (i1->bb_true != i2->bb_true)
			return (uintptr_t)i1->bb_true < (uintptr_t)i2->bb_true ? -1 : 1;
		break;

	case OP_SETVAL:
		if (i1->val != i2->val)
			return (uintptr_t)i1->val < (uintptr_t)i2->val ? -1 : 1;
		break;

	case OP_SETFVAL: {
		int fmt1 = float_format_tag(i1->type);
		int fmt2 = float_format_tag(i2->type);
		unsigned long long hi1, lo1, hi2, lo2;

		if (fmt1 != fmt2)
			return fmt1 < fmt2 ? -1 : 1;
		setfval_128_bits(i1, &hi1, &lo1);
		setfval_128_bits(i2, &hi2, &lo2);
		if (hi1 != hi2)
			return hi1 < hi2 ? -1 : 1;
		if (lo1 != lo2)
			return lo1 < lo2 ? -1 : 1;
		break;
	}

	/* Other */
	case OP_PHI:
		cmp = phi_list_compare(i1->phi_list, i2->phi_list);
		if (cmp)
			return cmp;
		break;

	case OP_SEXT: case OP_ZEXT:
	case OP_TRUNC:
	case OP_PTRCAST:
	case OP_UTPTR: case OP_PTRTU: {
		int ew1, ew2;

		if (i1->src != i2->src)
			return (uintptr_t)i1->src < (uintptr_t)i2->src ? -1 : 1;

		// Note: if it can be guaranted that identical ->src
		// implies identical orig_type->bit_size, then this
		// test and the hashing of the original size in
		// cse_collect() are not needed.
		// It must be generaly true but it isn't guaranted (yet).
		size1 = i1->orig_type->bit_size;
		size2 = i2->orig_type->bit_size;
		if (size1 != size2)
			return size1 < size2 ? -1 : 1;
		ew1 = effective_int_width(i1->orig_type);
		ew2 = effective_int_width(i2->orig_type);
		if (ew1 != ew2)
			return ew1 < ew2 ? -1 : 1;
		cmp = cmp_bitint_type(i1->orig_type, i2->orig_type);
		if (cmp)
			return cmp;
		break;
	}

	default:
		warning(i1->pos, "bad instruction on hash chain");
	}
	if (i1->size != i2->size)
		return i1->size < i2->size ? -1 : 1;
	cmp = cmp_bitint_type(i1->type, i2->type);
	if (cmp)
		return cmp;
	{
		int fmt1 = float_format_tag(i1->type);
		int fmt2 = float_format_tag(i2->type);

		if (fmt1 != fmt2)
			return fmt1 < fmt2 ? -1 : 1;
	}
	if ((opcode_table[i1->opcode].flags & OPF_COMPARE) ||
	    (i1->opcode >= OP_FPCMP && i1->opcode <= OP_FPCMP_END))
		return cmp_cmp_type(i1->itype, i2->itype);
	return 0;
}

static void sort_instruction_list(struct instruction_list **list)
{
	sort_list((struct ptr_list **)list , insn_compare);
}

static struct instruction * cse_one_instruction(struct instruction *insn, struct instruction *def)
{
	convert_instruction_target(insn, def->target);

	kill_instruction(insn);
	repeat_phase |= REPEAT_CSE;
	return def;
}

static struct basic_block *trivial_common_parent(struct basic_block *bb1, struct basic_block *bb2)
{
	struct basic_block *parent;

	if (bb_list_size(bb1->parents) != 1)
		return NULL;
	parent = first_basic_block(bb1->parents);
	if (bb_list_size(bb2->parents) != 1)
		return NULL;
	if (first_basic_block(bb2->parents) != parent)
		return NULL;
	return parent;
}

static inline void remove_instruction(struct instruction_list **list, struct instruction *insn, int count)
{
	delete_ptr_list_entry((struct ptr_list **)list, insn, count);
}

static struct instruction * try_to_cse(struct entrypoint *ep, struct instruction *i1, struct instruction *i2)
{
	struct basic_block *b1, *b2, *common;

	/*
	 * OK, i1 and i2 are the same instruction, modulo "target".
	 * We should now see if we can combine them.
	 */
	b1 = i1->bb;
	b2 = i2->bb;

	/*
	 * Currently we only handle the uninteresting degenerate case where
	 * the CSE is inside one basic-block.
	 */
	if (b1 == b2) {
		struct instruction *insn;
		FOR_EACH_PTR(b1->insns, insn) {
			if (insn == i1)
				return cse_one_instruction(i2, i1);
			if (insn == i2)
				return cse_one_instruction(i1, i2);
		} END_FOR_EACH_PTR(insn);
		warning(b1->pos, "Whaa? unable to find CSE instructions");
		return i1;
	}
	if (domtree_dominates(b1, b2))
		return cse_one_instruction(i2, i1);

	if (domtree_dominates(b2, b1))
		return cse_one_instruction(i1, i2);

	/* No direct dominance - but we could try to find a common ancestor.. */
	common = trivial_common_parent(b1, b2);
	if (common) {
		i1 = cse_one_instruction(i2, i1);
		remove_instruction(&b1->insns, i1, 1);
		insert_last_instruction(common, i1);
	} else {
		i1 = i2;
	}

	return i1;
}

void cse_eliminate(struct entrypoint *ep)
{
	int i;

	for (i = 0; i < INSN_HASH_SIZE; i++) {
		struct instruction_list **list = insn_hash_table + i;
		if (*list) {
			if (instruction_list_size(*list) > 1) {
				struct instruction *insn, *last;

				sort_instruction_list(list);

				last = NULL;
				FOR_EACH_PTR(*list, insn) {
					if (!insn->bb)
						continue;
					if (last) {
						if (!insn_compare(last, insn))
							insn = try_to_cse(ep, last, insn);
					}
					last = insn;
				} END_FOR_EACH_PTR(insn);
			}
			free_ptr_list(list);
		}
	}
}
