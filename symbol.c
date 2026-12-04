/*
 * Symbol lookup and handling.
 *
 * Copyright (C) 2003 Transmeta Corp.
 *               2003-2004 Linus Torvalds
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
 */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "parse.h"
#include "symbol.h"
#include "scope.h"
#include "expression.h"
#include "evaluate.h"

#include "target.h"
#include "diag.h"
#include "thread-safety.h"

/*
 * Secondary symbol list for stuff that needs to be output because it
 * was used. 
 */
struct symbol_list *translation_unit_used_list = NULL;

/*
 * If the symbol is an inline symbol, add it to the list of symbols to parse
 */
void access_symbol(struct symbol *sym)
{
	if (sym->ctype.modifiers & MOD_INLINE) {
		if (!sym->accessed) {
			add_symbol(&translation_unit_used_list, sym);
			sym->accessed = 1;
		}
	}
}

struct symbol *lookup_symbol(struct ident *ident, enum namespace ns)
{
	struct symbol *sym;

	for (sym = ident->symbols; sym; sym = sym->next_id) {
		if (sym->namespace & ns) {
			sym->used = 1;
			return sym;
		}
	}
	return NULL;
}

struct context *alloc_context(void)
{
	return __alloc_context(0);
}

struct symbol *alloc_symbol(struct position pos, int type)
{
	struct symbol *sym = __alloc_symbol(0);
	sym->type = type;
	sym->pos = pos;
	sym->endpos.type = 0;
	return sym;
}

struct struct_union_info {
	unsigned long max_align;
	unsigned long bit_size;
	int align_size;
	char has_flex_array;
	bool packed;
	struct symbol *flex_array;
};

/*
 * Unions are fairly easy to lay out ;)
 */
static void lay_out_union(struct symbol *sym, struct struct_union_info *info)
{
	if (sym->bit_size < 0 && is_array_type(sym))
		sparse_error(sym->pos, "flexible array member '%s' in a union", show_ident(sym->ident));

	if (sym->bit_size > info->bit_size)
		info->bit_size = sym->bit_size;

	sym->offset = 0;
}

static int bitfield_base_size(struct symbol *sym)
{
	if (sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (sym->type == SYM_BITFIELD)
		sym = sym->ctype.base_type;
	if (sym->bit_size < bits_in_char)
		return bits_in_char;
	return sym->bit_size;
}

/*
 * Structures are a bit more interesting to lay out
 */
static void lay_out_struct(struct symbol *sym, struct struct_union_info *info)
{
	unsigned long bit_size, align_bit_mask;
	unsigned long alignment;
	int base_size;

	bit_size = info->bit_size;
	base_size = sym->bit_size; 

	/*
	 * If the member is unsized, either it's a flexible array or
	 * it's invalid and a warning has already been issued.
	 */
	if (base_size < 0) {
		if (!is_array_type(sym))
			return;
		base_size = 0;
		info->flex_array = sym;
	}

	bool packed = info->packed || sym->packed;

	alignment = packed ? (sym->explicit_alignment ? : 1) : sym->ctype.alignment;
	align_bit_mask = bytes_to_bits(alignment) - 1;

	/*
	 * Bitfields have some very special rules..
	 */
	if (is_bitfield_type (sym)) {
		if (sym->explicit_alignment)
			bit_size = (bit_size + align_bit_mask) & ~align_bit_mask;
		unsigned long bit_offset = bit_size & align_bit_mask;
		int room = bitfield_base_size(sym) - bit_offset;
		// Zero-width fields just fill up the unit.
		int width = base_size ? : (bit_offset ? room : 0);

		if (width > room && !packed) {
			bit_size = (bit_size + align_bit_mask) & ~align_bit_mask;
			bit_offset = 0;
		}
		sym->offset = bits_to_bytes(bit_size - bit_offset);
		sym->bit_offset = bit_offset;
		sym->ctype.base_type->bit_offset = bit_offset;
		info->bit_size = bit_size + width;
		// warning (sym->pos, "bitfield: offset=%d:%d  size=:%d", sym->offset, sym->bit_offset, width);

		if (packed && sym->type == SYM_NODE)
			sym->packed = 1;
		return;
	}

	/*
	 * Otherwise, just align it right and add it up..
	 */
	bit_size = (bit_size + align_bit_mask) & ~align_bit_mask;
	sym->offset = bits_to_bytes(bit_size);

	info->bit_size = bit_size + base_size;
	// warning (sym->pos, "regular: offset=%d", sym->offset);
}

///
// propagate properties of anonymous structs or unions into their members.
//
// :note: GCC seems to only propagate the qualifiers.
// :note: clang doesn't propagate anything at all.
static void examine_anonymous_member(struct symbol *sym)
{
	unsigned long mod = sym->ctype.modifiers & MOD_QUALIFIER;
	struct symbol *sub;

	if (sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (sym->type != SYM_STRUCT && sym->type != SYM_UNION)
		return;

	FOR_EACH_PTR(sym->symbol_list, sub) {
		assert(sub->type == SYM_NODE);
		sub->ctype.modifiers |= mod;

		// if nested, propagate all the way down
		if (!sub->ident)
			examine_anonymous_member(sub);
	} END_FOR_EACH_PTR(sub);
}

static struct symbol * examine_struct_union_type(struct symbol *sym, int advance)
{
	struct struct_union_info info = {
		.packed = sym->packed,
		.max_align = 1,
		.bit_size = 0,
		.align_size = 1
	};
	unsigned long bit_size, bit_align;
	void (*fn)(struct symbol *, struct struct_union_info *);
	struct symbol *member;

	if (!sym->defined) {
		sym->bit_size = -1;
		return sym;
	}

	fn = advance ? lay_out_struct : lay_out_union;
	FOR_EACH_PTR(sym->symbol_list, member) {
		if (member->ctype.base_type == &autotype_ctype) {
			sparse_error(member->pos, "member '%s' has __auto_type", show_ident(member->ident));
			member->ctype.base_type = &incomplete_ctype;
		}
		if (info.flex_array)
			sparse_error(info.flex_array->pos, "flexible array member '%s' is not last", show_ident(info.flex_array->ident));
		examine_symbol_type(member);
		if (!member->ident)
			examine_anonymous_member(member);

		unsigned long member_align = (sym->packed || member->packed)
			? (member->explicit_alignment ? : 1)
			: member->ctype.alignment;
		if (member_align > info.max_align) {
			// Unnamed bitfields do not affect alignment.
			if (member->ident || !is_bitfield_type(member))
				info.max_align = member_align;
		}

		if (has_flexible_array(member))
			info.has_flex_array = 1;
		if (has_flexible_array(member) && Wflexible_array_nested)
			warning(member->pos, "nested flexible array");
		fn(member, &info);
	} END_FOR_EACH_PTR(member);

	if (sym->ctype.alignment < info.max_align)
		sym->ctype.alignment = info.max_align;
	bit_size = info.bit_size;
	if (info.align_size) {
		bit_align = bytes_to_bits(sym->ctype.alignment)-1;
		bit_size = (bit_size + bit_align) & ~bit_align;
	}
	if (info.flex_array) {
		info.has_flex_array = 1;
	}
	if (info.has_flex_array && (!is_union_type(sym) || Wflexible_array_union))
		sym->has_flex_array = 1;
	sym->bit_size = bit_size;
	return sym;
}

/*
 * null_ctype is the type of the expression '(void *)0'. It is only used to
 * recognize null pointer constants and must not become the type of an
 * object. The type of such an object is 'void *'.
 */
static struct symbol *unnull_type(struct symbol *type)
{
	return type == &null_ctype ? &ptr_ctype : type;
}

static struct symbol *examine_base_type(struct symbol *sym)
{
	struct symbol *base_type;

	if (sym->ctype.base_type == &autotype_ctype) {
		struct symbol *type;
		sym->ctype.base_type = &bad_ctype;
		if (!sym->initializer || sym->initializer->type == EXPR_INITIALIZER) {
			type = &bad_ctype;
		} else {
			if (sym->c23_auto)
				sym->underspecified = 1;
			type = evaluate_expression(sym->initializer);
			if (sym->c23_auto)
				sym->underspecified = 0;
			if (type) {
				if (!check_unresolved_fn_expr(sym->initializer, false)) {
					type = &bad_ctype;
					sym->initializer->ctype = &bad_ctype;
				} else {
					type = sym->initializer->ctype;
				}
			}
		}
		if (!type || type == sym || type->ctype.base_type == &autotype_ctype)
			type = &bad_ctype;
		type = unnull_type(type);
		if (is_bitfield_type(type)) {
			if (!sym->c23_auto)
				warning(sym->pos, "__auto_type on bitfield");
			if (type->type == SYM_NODE)
				type = type->ctype.base_type;
			type = type->ctype.base_type;
		}
		if (type->type == SYM_NODE &&
		    type->ctype.base_type->type == SYM_ARRAY) {
			struct symbol *array = type->ctype.base_type;
			struct symbol *ptr = alloc_symbol(sym->pos, SYM_PTR);
			ptr->ctype.base_type = array->ctype.base_type;
			combine_address_space(sym->pos, &ptr->ctype.as, type->ctype.as);
			combine_address_space(sym->pos, &ptr->ctype.as, array->ctype.as);
			ptr->ctype.modifiers |= (type->ctype.modifiers | array->ctype.modifiers) & MOD_PTRINHERIT;
			ptr->ctype.ts_cap = array->ctype.ts_cap ? array->ctype.ts_cap : type->ctype.ts_cap;
			ptr->bit_size = bits_in_pointer;
			ptr->ctype.alignment = pointer_alignment;
			type = ptr;
		} else if (type->type == SYM_ARRAY) {
			struct symbol *ptr = alloc_symbol(sym->pos, SYM_PTR);
			ptr->ctype.base_type = type->ctype.base_type;
			combine_address_space(sym->pos, &ptr->ctype.as, type->ctype.as);
			ptr->ctype.modifiers |= type->ctype.modifiers & MOD_PTRINHERIT;
			ptr->ctype.ts_cap = type->ctype.ts_cap;
			ptr->bit_size = bits_in_pointer;
			ptr->ctype.alignment = pointer_alignment;
			type = ptr;
		} else if (type->type == SYM_NODE &&
			   type->ctype.base_type->type == SYM_FN) {
			struct symbol *ptr = alloc_symbol(sym->pos, SYM_PTR);
			ptr->ctype.base_type = type->ctype.base_type;
			ptr->bit_size = bits_in_pointer;
			ptr->ctype.alignment = pointer_alignment;
			type = ptr;
		} else if (type->type == SYM_FN) {
			struct symbol *ptr = alloc_symbol(sym->pos, SYM_PTR);
			ptr->ctype.base_type = type;
			ptr->bit_size = bits_in_pointer;
			ptr->ctype.alignment = pointer_alignment;
			type = ptr;
		} else if (sym->c23_auto) {
			/*
			 * C23 6.7.10p2: inferred type is the type of the
			 * assignment expression after lvalue, array-to-pointer,
			 * or function-to-pointer conversion (stripping top-level
			 * qualifiers and atomic).
			 */
			while (type->type == SYM_NODE) {
				if (!sym->ctype.ts_cap && type->ctype.ts_cap)
					sym->ctype.ts_cap = type->ctype.ts_cap;
				type = type->ctype.base_type;
			}
		}
		sym->ctype.base_type = type;
	}

	/* Check the base type */
	base_type = examine_symbol_type(sym->ctype.base_type);
	if (!base_type || base_type->type == SYM_PTR)
		return base_type;
	combine_address_space(sym->pos, &sym->ctype.as, base_type->ctype.as);
	sym->ctype.modifiers |= base_type->ctype.modifiers & MOD_PTRINHERIT;
	concat_ptr_list((struct ptr_list *)base_type->ctype.contexts,
			(struct ptr_list **)&sym->ctype.contexts);
	if (base_type->type == SYM_NODE) {
		if (!sym->ctype.ts_cap && base_type->ctype.ts_cap)
			sym->ctype.ts_cap = base_type->ctype.ts_cap;
		base_type = base_type->ctype.base_type;
		sym->ctype.base_type = base_type;
		sym->rank = base_type->rank;
	}
	return base_type;
}

static struct symbol * examine_array_type(struct symbol *sym)
{
	struct symbol *base_type = examine_base_type(sym);
	unsigned long bit_size = -1, alignment;
	struct expression *array_size = sym->array_size;
	int elem_size;

	if (!base_type)
		return sym;

	if (array_size) {
		unsigned long count = get_expression_value_silent(array_size);
		if (base_type->bit_size >= 0)
			bit_size = array_element_offset(base_type->bit_size, count);
		if (valid_type(array_size->ctype) &&
		    !is_int_type(array_size->ctype) &&
		    !is_restricted_type(array_size->ctype) &&
		    !is_fouled_type(array_size->ctype)) {
			sparse_error(array_size->pos,
				     "size of array has non-integer type");
			bit_size = 0;
		} else if (array_size->type != EXPR_VALUE) {
			if (Wvla)
				warning(array_size->pos, "Variable length array is used.");
			bit_size = -1;
		}
	}
	if (has_flexible_array(base_type) && Wflexible_array_array)
		warning(sym->pos, "array of flexible structures");
	alignment = base_type->ctype.alignment;
	if (!sym->ctype.alignment || sym->ctype.alignment < alignment)
		sym->ctype.alignment = alignment;
	elem_size = bits_to_bytes(base_type->bit_size);
	if (elem_size > 0 && sym->ctype.alignment &&
	    (elem_size % sym->ctype.alignment))
		sparse_error(sym->pos,
			     "size of array element is not a multiple of its alignment");
	sym->bit_size = bit_size;
	return sym;
}

static struct symbol *examine_bitfield_type(struct symbol *sym)
{
	struct symbol *base_type = examine_base_type(sym);
	unsigned long alignment, modifiers;

	if (!base_type)
		return sym;
	if (sym->bit_size > effective_int_width(base_type)) {
		sparse_error(sym->pos, "bitfield '%s' is wider (%d) than its type (%s)",
			show_ident(sym->ident), sym->bit_size, show_typename(base_type));
		sym->bit_size = -1;
	}

	alignment = base_type->ctype.alignment;
	if (!sym->ctype.alignment)
		sym->ctype.alignment = alignment;
	modifiers = base_type->ctype.modifiers;

	/* use -funsigned-bitfields to determine the sign if not explicit */
	if (!(modifiers & MOD_EXPLICITLY_SIGNED) &&
	    !is_bitint_type(base_type) && funsigned_bitfields)
		modifiers = (modifiers & ~MOD_SIGNED) | MOD_UNSIGNED;
	sym->ctype.modifiers |= modifiers & MOD_SIGNEDNESS;
	return sym;
}

/*
 * "typeof" will have to merge the types together
 */
void merge_type(struct symbol *sym, struct symbol *base_type)
{
	combine_address_space(sym->pos, &sym->ctype.as, base_type->ctype.as);
	sym->ctype.modifiers |= (base_type->ctype.modifiers & ~MOD_STORAGE);
	concat_ptr_list((struct ptr_list *)base_type->ctype.contexts,
	                (struct ptr_list **)&sym->ctype.contexts);
	if (!sym->ctype.ts_cap && base_type->ctype.ts_cap)
		sym->ctype.ts_cap = base_type->ctype.ts_cap;
	sym->ctype.base_type = base_type->ctype.base_type;
	if (sym->ctype.base_type->type == SYM_NODE)
		merge_type(sym, sym->ctype.base_type);
}

/*
 * Returns true if @expr is a string literal, possibly in braces or
 * parentheses, that can initialize an array with element type @t.
 */
static bool is_wstring_expr(struct symbol *t, struct expression *expr)
{
	while (expr) {
		switch (expr->type) {
		case EXPR_STRING:
			return is_wide_string_elem(t, expr->wide);
		case EXPR_INITIALIZER:
			if (expression_list_size(expr->expr_list) != 1)
				return 0;
			expr = first_expression(expr->expr_list);
			break;
		case EXPR_PREOP:
			if (expr->op == '(') {
				expr = expr->unop;
				break;
			}
		default:
			return 0;
		}
	}
	return 0;
}

static int count_array_initializer(struct symbol *t, struct expression *expr)
{
	int nr = 0;
	int is_char = 0;

	/*
	 * Arrays of character types are special; they can be initialized by
	 * string literal _or_ by string literal in braces.  The latter means
	 * that with T x[] = {<string literal>} number of elements in x depends
	 * on T - if it's a character type, we get the length of string literal
	 * (including NUL), otherwise we have one element here.
	 */
	if (t->ctype.base_type == &int_type && t->rank == -2 && !is_bitint_type(t))
		is_char = 1;
	else if ((t == wchar_ctype || t == &ushort_ctype || t == uint32_ctype) &&
		 is_wstring_expr(t, expr))
		is_char = 1;

	switch (expr->type) {
	case EXPR_INITIALIZER: {
		struct expression *entry;
		int count = 0;
		int str_len = 0;
		FOR_EACH_PTR(expr->expr_list, entry) {
			count++;
			switch (entry->type) {
			case EXPR_INDEX:
				if (entry->idx_to >= nr)
					nr = entry->idx_to+1;
				break;
			case EXPR_PREOP: {
				struct expression *e = entry;
				if (is_char) {
					while (e && e->type == EXPR_PREOP && e->op == '(')
						e = e->unop;
					if (e && e->type == EXPR_STRING) {
						entry = e;
			case EXPR_STRING:
						if (is_char)
							str_len = entry->string->length;
					}


				}
			}
			default:
				nr++;
			}
		} END_FOR_EACH_PTR(entry);
		if (count == 1 && str_len)
			nr = str_len;
		break;
	}
	case EXPR_PREOP:
		if (is_char) { 
			struct expression *e = expr;
			while (e && e->type == EXPR_PREOP && e->op == '(')
				e = e->unop;
			if (e && e->type == EXPR_STRING) {
				expr = e;
	case EXPR_STRING:
				if (is_char)
					nr = expr->string->length;
			}
		}
		break;
	default:
		break;
	}
	return nr;
}

static struct expression *get_symbol_initializer(struct symbol *sym)
{
	do {
		if (sym->initializer)
			return sym->initializer;
	} while ((sym = sym->same_symbol) != NULL);
	return NULL;
}

static unsigned int implicit_array_size(struct symbol *node, unsigned int count)
{
	struct symbol *arr_ori = node->ctype.base_type;
	struct symbol *arr_new = alloc_symbol(node->pos, SYM_ARRAY);
	struct symbol *elem_type = arr_ori->ctype.base_type;
	struct expression *size = alloc_const_expression(node->pos, count);
	unsigned int bit_size = array_element_offset(elem_type->bit_size, count);

	*arr_new = *arr_ori;
	arr_new->bit_size = bit_size;
	arr_new->array_size = size;
	node->array_size = size;
	node->ctype.base_type = arr_new;

	return bit_size;
}

/*
 * If @sym is a redeclaration of a symbol with typeof() of that same symbol,
 * e.g. 'extern typeof(x) x;', return its previous declaration in the current
 * translation unit or preamble; otherwise return NULL.
 */
static struct symbol *typeof_self_redecl_prev(struct symbol *sym)
{
	struct symbol *type = sym->ctype.base_type;
	struct symbol *prev = sym->same_symbol;
	struct symbol *first = NULL;
	struct expression *expr;

	if (sym->namespace != NS_SYMBOL || !type || type->type != SYM_TYPEOF)
		return NULL;
	expr = type->initializer;
	while (expr && expr->type == EXPR_PREOP && expr->op == '(')
		expr = expr->unop;
	if (!expr || expr->type != EXPR_SYMBOL)
		return NULL;
	for (; prev; prev = prev->same_symbol) {
		if (in_earlier_translation_unit(prev))
			continue;
		if (!first)
			first = prev;
		if (prev == expr->symbol)
			return first;
	}
	return NULL;
}

static struct symbol * examine_node_type(struct symbol *sym)
{
	struct symbol *typeof_prev = NULL;
	struct symbol *base_type;
	int bit_size;
	unsigned long alignment;

	if (sym->type == SYM_NODE) {
		if (sym->typeof_self_redecl) {
			struct symbol *prev;

			for (prev = sym->same_symbol; prev; prev = prev->same_symbol) {
				if (!in_earlier_translation_unit(prev)) {
					typeof_prev = prev;
					break;
				}
			}
		} else {
			typeof_prev = typeof_self_redecl_prev(sym);
		}
	}
	if (typeof_prev)
		examine_symbol_type(typeof_prev);
	base_type = examine_base_type(sym);

	/* SYM_NODE - figure out what the type of the node was.. */
	bit_size = 0;
	alignment = 0;
	if (!base_type)
		return sym;

	/*
	 * The address space of an object is a property of the object.
	 * typeof() drops the address space. Hence, let a redeclaration of
	 * an object with typeof() of that same object, e.g.
	 * 'extern typeof(x) x;', inherit the address space once the type
	 * has been examined and is known not to be a function. Do not do
	 * this for other redeclarations, such that a redeclaration that
	 * omits the address space is reported.
	 */
	if (typeof_prev && !sym->ctype.as && !is_fn_sym(sym) &&
	    typeof_prev->ctype.as) {
		sym->ctype.as = typeof_prev->ctype.as;
		sym->ctype.modifiers |= typeof_prev->ctype.modifiers & MOD_NODEREF;
	}

	bit_size = base_type->bit_size;
	alignment = base_type->ctype.alignment;

	/* Pick up signedness information into the node */
	sym->ctype.modifiers |= (MOD_SIGNEDNESS & base_type->ctype.modifiers);

	if (!sym->ctype.alignment || (!sym->packed && sym->ctype.alignment < alignment))
		sym->ctype.alignment = alignment;

	/* Unsized array? The size might come from the initializer.. */
	if (bit_size < 0 && base_type->type == SYM_ARRAY && !base_type->array_size) {
		struct expression *initializer = get_symbol_initializer(sym);
		if (initializer) {
			struct symbol *node_type = base_type->ctype.base_type;
			int count = count_array_initializer(node_type, initializer);

			if (standard >= STANDARD_C23 &&
			    initializer->type == EXPR_INITIALIZER &&
			    ptr_list_empty((struct ptr_list *)initializer->expr_list))
				sparse_error(sym->pos,
					     "empty initializer for incomplete array");

			if (node_type && node_type->bit_size >= 0)
				bit_size = implicit_array_size(sym, count);
		}
	}
	
	sym->bit_size = bit_size;
	sym->bitint_width = base_type->bitint_width;
	sym->rank = base_type->rank;
	return sym;
}

static unsigned long long rshift(unsigned long long val, unsigned int n)
{
	if (n >= (sizeof(val) * 8))
		return 0;
	return val >> n;
}

static int type_is_ok(struct symbol *type, struct range range)
{
	int shift = type->bit_size;
	int is_unsigned = type->ctype.modifiers & MOD_UNSIGNED;

	if (!is_unsigned)
		shift--;
	if (rshift(range.pos, shift))
		return 0;
	if (range.neg == 0)
		return 1;
	if (is_unsigned)
		return 0;
	if (rshift(~range.neg, shift))
		return 0;
	return 1;
}

struct symbol *get_enum_base_type(struct range range, int packed)
{
	if (packed) {
		if (type_is_ok(&uchar_ctype, range))
			return &uchar_ctype;
		if (type_is_ok(&schar_ctype, range))
			return &schar_ctype;
		if (type_is_ok(&ushort_ctype, range))
			return &ushort_ctype;
		if (type_is_ok(&short_ctype, range))
			return &short_ctype;
	}
	if (type_is_ok(&uint_ctype, range))
		return &uint_ctype;
	if (type_is_ok(&int_ctype, range))
		return &int_ctype;
	if (type_is_ok(&ulong_ctype, range))
		return &ulong_ctype;
	if (type_is_ok(&long_ctype, range))
		return &long_ctype;
	if (type_is_ok(&ullong_ctype, range))
		return &ullong_ctype;
	if (type_is_ok(&llong_ctype, range))
		return &llong_ctype;
	return &bad_ctype;
}

static struct symbol *examine_enum_type(struct symbol *sym)
{
	struct symbol *base_type;
	unsigned long alignment;

	if (sym->packed && !sym->fixed_type && !sym->has_mode &&
	    sym->ctype.base_type && is_int_type(sym->ctype.base_type) &&
	    sym->ctype.base_type != &incomplete_ctype) {
		base_type = get_enum_base_type(sym->range, 1);
		if (base_type && base_type != &bad_ctype) {
			sym->ctype.base_type = base_type;
			sym->ctype.modifiers &= ~MOD_SIGNEDNESS;
			sym->ctype.modifiers |= (base_type->ctype.modifiers & MOD_SIGNEDNESS);
		}
	}
	base_type = examine_base_type(sym);

	sym->ctype.modifiers |= (base_type->ctype.modifiers & MOD_SIGNEDNESS);
	if (sym->fixed_type || sym->packed || sym->has_mode) {
		if (base_type == &bool_ctype)
			sym->bit_size = bits_to_bytes(bits_in_bool) * bits_in_char;
		else
			sym->bit_size = base_type->bit_size;
		alignment = base_type->ctype.alignment;
	} else {
		sym->bit_size = bits_in_enum;
		if (base_type->bit_size > sym->bit_size)
			sym->bit_size = base_type->bit_size;
		alignment = enum_alignment;
		if (base_type->ctype.alignment > alignment)
			alignment = base_type->ctype.alignment;
	}
	if (sym->ctype.alignment < alignment)
		sym->ctype.alignment = alignment;
	sym->rank = base_type->rank;
	return sym;
}

static struct symbol *examine_pointer_type(struct symbol *sym)
{
	/*
	 * Since pointers to incomplete types can be used,
	 * for example in a struct-declaration-list,
	 * the base type must *not* be examined here.
	 * It thus means that it needs to be done later,
	 * when the base type of the pointer is looked at.
	 */
	if (!sym->bit_size)
		sym->bit_size = bits_in_pointer;
	if (!sym->ctype.alignment)
		sym->ctype.alignment = pointer_alignment;
	return sym;
}

struct symbol *strip_array_qualifiers(struct symbol *type)
{
	struct symbol *elem, *copy;
	unsigned long strip;

	if (!type)
		return NULL;
	if (type->type != SYM_ARRAY && type->type != SYM_NODE)
		return type;
	elem = strip_array_qualifiers(type->ctype.base_type);
	strip = type->ctype.modifiers & MOD_QUALIFIER;
	if (elem == type->ctype.base_type && !strip && !type->ctype.as)
		return type;
	copy = alloc_symbol(type->pos, type->type);
	*copy = *type;
	copy->ctype.base_type = elem;
	copy->ctype.modifiers &= ~MOD_QUALIFIER;
	copy->ctype.as = NULL;
	return copy;
}

static struct symbol *examine_typeof_helper(struct symbol *sym, bool qual)
{
	struct expression *init = sym->initializer;
	struct symbol *base;
	unsigned long mod = 0;

	if (init && input_stream_tu_gen != 0 &&
	    stream_tu_gen(sym->pos.stream) == 0)
		init = copy_gen0_expression(init);
	base = evaluate_expression(init);
	ts_note_typeof_operand(init);

	if (base) {
		if (!check_unresolved_fn_expr(init, true))
			base = &bad_ctype;
		else
			base = init->ctype;
	}
	if (!base)
		base = &bad_ctype;
	while (base->type == SYM_NODE) {
		mod |= base->ctype.modifiers & MOD_TYPEOF;
		if (!sym->ctype.ts_cap && base->ctype.ts_cap)
			sym->ctype.ts_cap = base->ctype.ts_cap;
		base = base->ctype.base_type;
	}
	if (!qual) {
		mod &= ~MOD_QUALIFIER;
		if (base->type != SYM_ARRAY)
			mod &= ~MOD_ATOMIC;
		sym->ctype.as = NULL;
		base = strip_array_qualifiers(base);
	}
	base = unnull_type(base);
	if (base->type == SYM_BITFIELD)
		warning(base->pos, "typeof applied to bitfield type");
	sym->type = SYM_NODE;
	sym->ctype.modifiers = mod;
	sym->ctype.base_type = base;
	return examine_node_type(sym);
}

static struct symbol *examine_typeof(struct symbol *sym)
{
	return examine_typeof_helper(sym, true);
}

static struct symbol *examine_typeof_unqual(struct symbol *sym)
{
	return examine_typeof_helper(sym, false);
}

/*
 * Fill in type size and alignment information for
 * regular SYM_TYPE things.
 */
struct symbol *examine_symbol_type(struct symbol * sym)
{
	if (!sym)
		return sym;

	/* Already done? */
	if (sym->examined)
		return sym;
	if (sym->type == SYM_NODE || sym->type == SYM_ARRAY ||
	    sym->type == SYM_TYPEOF || sym->type == SYM_TYPEOF_UNQUAL)
		ts_save_gen0_type_node(sym);
	sym->examined = 1;

	switch (sym->type) {
	case SYM_FN:
	case SYM_NODE:
		return examine_node_type(sym);
	case SYM_ARRAY:
		return examine_array_type(sym);
	case SYM_STRUCT:
		return examine_struct_union_type(sym, 1);
	case SYM_UNION:
		return examine_struct_union_type(sym, 0);
	case SYM_PTR:
		return examine_pointer_type(sym);
	case SYM_ENUM:
		return examine_enum_type(sym);
	case SYM_BITFIELD:
		return examine_bitfield_type(sym);
	case SYM_BASETYPE:
		/* Size and alignment had better already be set up */
		return sym;
	case SYM_TYPEOF:
		return examine_typeof(sym);
	case SYM_TYPEOF_UNQUAL:
		return examine_typeof_unqual(sym);
	case SYM_PREPROCESSOR:
		sparse_error(sym->pos, "ctype on preprocessor command? (%s)", show_ident(sym->ident));
		return NULL;
	case SYM_UNINITIALIZED:
		sparse_error(sym->pos, "ctype on uninitialized symbol '%s'", show_typename(sym));
		return NULL;
	case SYM_RESTRICT:
	case SYM_FOULED: {
		struct symbol *base = examine_base_type(sym);
		if (base) {
			struct symbol *ubase = base;
			if (sym->bit_size <= 0)
				sym->bit_size = base->bit_size;
			if (!sym->ctype.alignment)
				sym->ctype.alignment = base->ctype.alignment;
			while ((ubase->type == SYM_NODE ||
				ubase->type == SYM_RESTRICT) &&
			       ubase->ctype.base_type)
				ubase = ubase->ctype.base_type;
			if (ubase->ctype.modifiers & MOD_BITINT) {
				sym->ctype.modifiers |= MOD_BITINT;
				sym->bitint_width = ubase->bitint_width;
			}
			if (sym->type == SYM_RESTRICT) {
				sym->ctype.modifiers |= base->ctype.modifiers & MOD_SIGNEDNESS;
				sym->rank = base->rank;
			} else if (sym->ctype.modifiers & MOD_BITINT) {
				sym->ctype.modifiers |= base->ctype.modifiers & MOD_SIGNEDNESS;
			} else {
				sym->ctype.modifiers &= ~MOD_SIGNEDNESS;
				sym->ctype.modifiers |= MOD_SIGNED;
			}
		}
		return sym;
	}
	default:
		sparse_error(sym->pos, "Examining unknown symbol type %d", sym->type);
		break;
	}
	return sym;
}

const char* get_type_name(enum type type)
{
	const char *type_lookup[] = {
	[SYM_UNINITIALIZED] = "uninitialized",
	[SYM_PREPROCESSOR] = "preprocessor",
	[SYM_BASETYPE] = "basetype",
	[SYM_NODE] = "node",
	[SYM_PTR] = "pointer",
	[SYM_FN] = "function",
	[SYM_ARRAY] = "array",
	[SYM_STRUCT] = "struct",
	[SYM_UNION] = "union",
	[SYM_ENUM] = "enum",
	[SYM_TYPEOF] = "typeof",
	[SYM_TYPEOF_UNQUAL] = "typeof_unqual",
	[SYM_BITFIELD] = "bitfield",
	[SYM_LABEL] = "label",
	[SYM_RESTRICT] = "restrict",
	[SYM_FOULED] = "fouled",
	[SYM_KEYWORD] = "keyword",
	[SYM_BAD] = "bad"};

	if (type <= SYM_BAD)
		return type_lookup[type];
	else
		return NULL;
}

struct symbol *examine_pointer_target(struct symbol *sym)
{
	return examine_base_type(sym);
}

static struct symbol_list *restr, *fouled;

void create_fouled(struct symbol *type)
{
	if (type->bit_size < bits_in_int) {
		struct symbol *new = alloc_symbol(type->pos, type->type);
		*new = *type;
		new->bit_size = bits_in_int;
		new->rank = 0;
		new->type = SYM_FOULED;
		new->examined = 0;
		new->ctype.base_type = type;
		add_symbol(&restr, type);
		add_symbol(&fouled, new);
	}
}

struct symbol *befoul(struct symbol *type)
{
	struct symbol *t1, *t2;
	while (type->type == SYM_NODE)
		type = type->ctype.base_type;
	PREPARE_PTR_LIST(restr, t1);
	PREPARE_PTR_LIST(fouled, t2);
	for (;;) {
		if (t1 == type)
			return examine_symbol_type(t2);
		if (!t1)
			break;
		NEXT_PTR_LIST(t1);
		NEXT_PTR_LIST(t2);
	}
	FINISH_PTR_LIST(t2);
	FINISH_PTR_LIST(t1);
	return NULL;
}

static void inherit_declaration(struct symbol *sym, struct symbol *prev)
{
	unsigned long mods;

	while (prev && !same_tu_pos(sym->pos, prev->pos))
		prev = prev->same_symbol;
	if (!prev)
		return;
	mods = prev->ctype.modifiers;

	// inherit function and declaration attributes
	sym->ctype.modifiers |= mods & (MOD_FUN_ATTR | MOD_WEAK | MOD_ALIGNED | MOD_NONSTRING);
	if ((mods & MOD_ALIGNED) && prev->ctype.alignment > sym->ctype.alignment)
		sym->ctype.alignment = prev->ctype.alignment;
	if (prev->explicit_alignment > sym->explicit_alignment)
		sym->explicit_alignment = prev->explicit_alignment;
	ts_inherit_attrs(sym, prev);
}

static bool is_fn_or_typeof(struct symbol *sym)
{
	struct symbol *bt = sym ? sym->ctype.base_type : NULL;

	while (bt && bt->type == SYM_NODE)
		bt = bt->ctype.base_type;
	return bt && (bt->type == SYM_FN ||
		      bt->type == SYM_TYPEOF ||
		      bt->type == SYM_TYPEOF_UNQUAL);
}

static bool fn_has_untyped_kr_args(struct symbol *sym)
{
	struct symbol *fn = sym ? sym->ctype.base_type : NULL;
	struct symbol *arg;

	while (fn && fn->type == SYM_NODE)
		fn = fn->ctype.base_type;
	if (!fn || fn->type != SYM_FN || !fn->kr_args)
		return false;
	FOR_EACH_PTR(fn->arguments, arg) {
		if (arg->ctype.base_type == &incomplete_ctype)
			return true;
	} END_FOR_EACH_PTR(arg);
	return false;
}

/*
 * A function can be declared via typeof(), e.g. 'extern typeof(f) g;'. Resolve
 * such a declaration such that the overloadable checks see a function type.
 */
void resolve_typeof_fn_decl(struct symbol *sym)
{
	struct symbol *base;
	unsigned long extra_mods = 0;
	struct ts_capability *extra_cap = NULL;

	if (!sym || sym->type != SYM_NODE)
		return;
	base = sym->ctype.base_type;
	if (!base || (base->type != SYM_NODE &&
		      base->type != SYM_TYPEOF &&
		      base->type != SYM_TYPEOF_UNQUAL))
		return;
	while (base && (base->type == SYM_NODE ||
			base->type == SYM_TYPEOF ||
			base->type == SYM_TYPEOF_UNQUAL)) {
		if (base->type == SYM_TYPEOF || base->type == SYM_TYPEOF_UNQUAL)
			examine_symbol_type(base);
		extra_mods |= base->ctype.modifiers & ~MOD_STORAGE;
		if (!extra_cap && base->ctype.ts_cap)
			extra_cap = base->ctype.ts_cap;
		base = base->ctype.base_type;
	}
	if (base && base->type == SYM_FN) {
		sym->ctype.base_type = base;
		sym->ctype.modifiers |= extra_mods;
		if (!sym->ctype.ts_cap && extra_cap)
			sym->ctype.ts_cap = extra_cap;
	}
}

static void check_pass_obj_size_conflict(struct symbol *sym, struct symbol *prev)
{
	struct symbol *fn1 = NULL, *fn2 = NULL;
	struct symbol *a1, *a2;

	if (!is_fn_or_typeof(sym) || sym->context_dependent)
		return;
	for (; prev; prev = prev->same_symbol) {
		if (!same_tu_pos(sym->pos, prev->pos))
			continue;
		if (!is_fn_or_typeof(prev) || prev->context_dependent)
			return;
		resolve_typeof_fn_decl(sym);
		resolve_typeof_fn_decl(prev);
		fn1 = sym->ctype.base_type;
		fn2 = prev->ctype.base_type;
		while (fn1 && fn1->type == SYM_NODE)
			fn1 = fn1->ctype.base_type;
		while (fn2 && fn2->type == SYM_NODE)
			fn2 = fn2->ctype.base_type;
		if (!fn1 || !fn2 || fn1->type != SYM_FN || fn2->type != SYM_FN)
			return;
		if (fn2->no_proto && !fn2->kr_args)
			continue;
		break;
	}
	if (!prev || !fn1 || !fn2)
		return;
	PREPARE_PTR_LIST(fn1->arguments, a1);
	PREPARE_PTR_LIST(fn2->arguments, a2);
	for (;;) {
		if (!a1 || !a2)
			break;
		if (a1->pass_obj_size != a2->pass_obj_size) {
			sparse_error(sym->pos,
				     "conflicting 'pass_object_size' attribute on redeclaration of '%s'",
				     show_ident(sym->ident));
			info(prev->pos, "previous declaration is here");
			break;
		}
		NEXT_PTR_LIST(a1);
		NEXT_PTR_LIST(a2);
	}
	FINISH_PTR_LIST(a2);
	FINISH_PTR_LIST(a1);
}

static bool extern_matches_toplevel(struct symbol *sym, struct symbol *next,
				    bool block_shadow)
{
	if (!(sym->ctype.modifiers & MOD_EXTERN))
		return false;
	if (!(next->ctype.modifiers & MOD_TOPLEVEL))
		return false;
	if (in_earlier_translation_unit(next))
		return false;
	if (!(next->ctype.modifiers & MOD_STATIC))
		return true;
	/* C11 6.2.2p4: extern links to visible prior file-scope static */
	return !block_shadow && same_tu_pos(sym->pos, next->pos);
}

bool same_overload_scope(struct symbol *a, struct symbol *b)
{
	if (a->scope == b->scope)
		return true;
	if (toplevel(a->scope) && toplevel(b->scope))
		return true;
	return false;
}

/*
 * A declaration with 'extern' at block scope declares an object or a
 * function with external linkage if no declaration at file scope is
 * visible. All such declarations and also later declarations at file scope
 * refer to the same object or function, although a declaration at block
 * scope is no longer visible after the end of its block. Hence, remember
 * the first such declaration in the NS_BLOCK_EXTERN namespace of the file
 * scope and let the later declarations refer to it, such that these are
 * checked against it without leaking across translation units.
 */
static void check_block_extern(struct symbol *sym)
{
	unsigned long mods = sym->ctype.modifiers;
	struct symbol *ext;

	if (sym->namespace != NS_SYMBOL)
		return;
	if (mods & MOD_TOPLEVEL) {
		if (mods & MOD_STATIC)
			return;
	} else if (!(mods & MOD_EXTERN)) {
		return;
	}
	ext = lookup_symbol(sym->ident, NS_BLOCK_EXTERN);
	if (ext) {
		sym->same_symbol = ext;
		inherit_declaration(sym, ext);
		return;
	}
	if (mods & MOD_TOPLEVEL)
		return;
	ext = alloc_symbol(sym->pos, SYM_NODE);
	ext->endpos = sym->endpos;
	ext->ctype = sym->ctype;
	ext->context_dependent = sym->context_dependent;
	bind_symbol_with_scope(ext, sym->ident, NS_BLOCK_EXTERN, file_scope);
}

void check_declaration(struct symbol *sym)
{
	int warned = 0;
	struct symbol *next = sym;
	bool sym_is_fn;
	bool overload_ctx = false;
	bool block_shadow = false;
	bool file_scope_decl = false;

	if (sym->ident && sym->ident->has_overloadable) {
		struct symbol *scan;

		resolve_typeof_fn_decl(sym);
		for (scan = sym->next_id; scan; scan = scan->next_id) {
			if (scan->namespace == sym->namespace &&
			    same_tu_pos(sym->pos, scan->pos))
				resolve_typeof_fn_decl(scan);
		}
	}
	sym_is_fn = is_fn_sym(sym);

	if (sym_is_fn && sym->ident && sym->ident->has_overloadable) {
		if (sym->overloadable) {
			overload_ctx = true;
		} else {
			struct symbol *scan = sym;
			bool scan_shadow = false;
			while ((scan = scan->next_id) != NULL) {
				bool match_scope = same_overload_scope(sym, scan);
				if (scan->namespace != sym->namespace)
					continue;
				if (!same_tu_pos(sym->pos, scan->pos))
					continue;
				if (!match_scope && extern_matches_toplevel(sym, scan, scan_shadow))
					match_scope = true;
				if (!match_scope) {
					if (!toplevel(scan->scope) &&
					    !(scan->ctype.modifiers & MOD_EXTERN))
						scan_shadow = true;
					continue;
				}
				if (is_fn_sym(scan) && scan->overloadable) {
					overload_ctx = true;
					break;
				}
			}
		}
	}

	if (overload_ctx) {
		struct symbol *other_unmarked = NULL;
		struct symbol *stack_cands[16];
		struct symbol **cands = stack_cands;
		unsigned int nr_cands = 0, cap_cands = 16, i;

		/*
		 * Pass 1: collect non-superseded matching-scope declarations
		 * and check shadowing in O(N) without calling fn_params_same()
		 * while ov_seen marks are live.
		 */
		while ((next = next->next_id) != NULL) {
			bool match_scope;

			if (next->namespace != sym->namespace)
				continue;
			if (!same_tu_pos(sym->pos, next->pos))
				continue;
			match_scope = same_overload_scope(sym, next);
			if (!match_scope && extern_matches_toplevel(sym, next, block_shadow))
				match_scope = true;
			if (match_scope) {
				if (!next->ov_seen) {
					struct symbol *p;
					if (nr_cands == cap_cands) {
						unsigned int ncap = cap_cands * 2;
						struct symbol **nc = (cands == stack_cands)
							? malloc(ncap * sizeof(*nc))
							: realloc(cands, ncap * sizeof(*nc));
						if (!nc)
							die("out of memory");
						if (cands == stack_cands)
							memcpy(nc, stack_cands, nr_cands * sizeof(*nc));
						cands = nc;
						cap_cands = ncap;
					}
					cands[nr_cands++] = next;
					for (p = next->same_symbol; p; p = p->same_symbol)
						p->ov_seen = 1;
				}
				continue;
			}
			if (!toplevel(next->scope) && !(next->ctype.modifiers & MOD_EXTERN))
				block_shadow = true;
			if (warned || is_fn_sym(next))
				continue;
			{
				enum diag_action act = diag_resolve(sym->pos, DIAG_SHADOW, Wshadow);
				if (act == DIAG_IGNORED)
					continue;
				warned = 1;
				diag_emit(sym->pos, act, "symbol '%s' shadows an earlier one", show_ident(sym->ident));
				info(next->pos, "originally declared here");
			}
		}
		for (i = 0; i < nr_cands; i++) {
			struct symbol *p;
			for (p = cands[i]->same_symbol; p; p = p->same_symbol)
				p->ov_seen = 0;
		}

		for (i = 0; i < nr_cands; i++) {
			next = cands[i];
			if (!is_fn_sym(next)) {
				sym->same_symbol = next;
				inherit_declaration(sym, next);
				sym->decl_checked = 1;
				if (cands != stack_cands)
					free(cands);
				return;
			}
			if (fn_params_same(sym, next)) {
				if (sym->overloadable && !next->overloadable) {
					sparse_error(sym->pos,
						     "redeclaration of '%s' must not have the 'overloadable' attribute",
						     show_ident(sym->ident));
					sym->overloadable = next->overloadable;
				} else if (!sym->overloadable && next->overloadable) {
					sparse_error(sym->pos,
						     "redeclaration of '%s' must have the 'overloadable' attribute",
						     show_ident(sym->ident));
					sym->overloadable = next->overloadable;
				}
				check_pass_obj_size_conflict(sym, next);
				sym->same_symbol = next;
				inherit_declaration(sym, next);
				sym->decl_checked = 1;
				if (cands != stack_cands)
					free(cands);
				return;
			}
			if (!sym->overloadable && !next->overloadable && !other_unmarked)
				other_unmarked = next;
		}
		if (cands != stack_cands)
			free(cands);
		if (!sym->overloadable && other_unmarked) {
			sparse_error(sym->pos,
				     "at most one overload for a given name may lack the 'overloadable' attribute");
			info(other_unmarked->pos, "previous unmarked overload is here");
		}
		sym->decl_checked = 1;
		return;
	}

	while ((next = next->next_id) != NULL) {
		if (next->namespace != sym->namespace)
			continue;
		if (!same_tu_pos(sym->pos, next->pos) && next->overloadable)
			continue;
		if (sym->scope == next->scope ||
		    (sym->namespace == NS_TYPEDEF &&
		     same_tu_pos(sym->pos, next->pos) &&
		     toplevel(sym->scope) && toplevel(next->scope))) {
			sym->same_symbol = next;
			if (sym->namespace == NS_SYMBOL) {
				if (typeof_self_redecl_prev(sym))
					sym->typeof_self_redecl = 1;
				check_pass_obj_size_conflict(sym, next);
			}
			inherit_declaration(sym, next);
			sym->decl_checked = 1;
			return;
		}
		/* Extern in block level matches a visible TOPLEVEL symbol */
		if (extern_matches_toplevel(sym, next, block_shadow)) {
			sym->same_symbol = next;
			if (sym->namespace == NS_SYMBOL) {
				if (typeof_self_redecl_prev(sym))
					sym->typeof_self_redecl = 1;
				check_pass_obj_size_conflict(sym, next);
			}
			inherit_declaration(sym, next);
			sym->decl_checked = 1;
			return;
		}
		if ((next->ctype.modifiers & MOD_TOPLEVEL) &&
		    !in_earlier_translation_unit(next))
			file_scope_decl = true;
		if (!toplevel(next->scope) && !(next->ctype.modifiers & MOD_EXTERN))
			block_shadow = true;

		if (warned)
			continue;
		if (is_fn_sym(next))
			continue;
		{
			enum diag_action act = diag_resolve(sym->pos, DIAG_SHADOW, Wshadow);
			if (act == DIAG_IGNORED)
				continue;
			warned = 1;
			diag_emit(sym->pos, act, "symbol '%s' shadows an earlier one", show_ident(sym->ident));
			info(next->pos, "originally declared here");
		}
	}
	if (!file_scope_decl)
		check_block_extern(sym);
	sym->decl_checked = 1;
}

static void inherit_static(struct symbol *sym)
{
	struct symbol *prev;

	// only 'plain' symbols are concerned
	if (sym->ctype.modifiers & (MOD_STATIC|MOD_EXTERN))
		return;

	if (sym->ident && sym->ident->has_overloadable) {
		struct symbol *stack_cands[16];
		struct symbol **cands = stack_cands;
		unsigned int nr_cands = 0, cap_cands = 16, i;

		resolve_typeof_fn_decl(sym);
		if (fn_has_untyped_kr_args(sym))
			return;
		for (prev = sym->next_id; prev; prev = prev->next_id) {
			struct symbol *p;
			if (prev->namespace != NS_SYMBOL || !toplevel(prev->scope))
				continue;
			if (!same_tu_pos(sym->pos, prev->pos))
				continue;
			if (prev->ov_seen)
				continue;
			if (nr_cands == cap_cands) {
				unsigned int ncap = cap_cands * 2;
				struct symbol **nc = (cands == stack_cands)
					? malloc(ncap * sizeof(*nc))
					: realloc(cands, ncap * sizeof(*nc));
				if (!nc)
					die("out of memory");
				if (cands == stack_cands)
					memcpy(nc, stack_cands, nr_cands * sizeof(*nc));
				cands = nc;
				cap_cands = ncap;
			}
			cands[nr_cands++] = prev;
			for (p = prev->same_symbol; p; p = p->same_symbol)
				p->ov_seen = 1;
		}
		for (i = 0; i < nr_cands; i++) {
			struct symbol *p;
			for (p = cands[i]->same_symbol; p; p = p->same_symbol)
				p->ov_seen = 0;
		}
		for (i = 0; i < nr_cands; i++) {
			struct symbol *p;
			prev = cands[i];
			resolve_typeof_fn_decl(prev);
			if (is_fn_sym(sym) && is_fn_sym(prev) &&
			    (sym->overloadable || prev->overloadable) &&
			    (fn_has_untyped_kr_args(prev) || !fn_params_same(sym, prev)))
				continue;
			for (p = prev; p; p = p->same_symbol) {
				if (same_tu_pos(sym->pos, p->pos) &&
				    (p->ctype.modifiers & MOD_STATIC)) {
					sym->ctype.modifiers |= MOD_STATIC;
					break;
				}
			}
			break;
		}
		if (cands != stack_cands)
			free(cands);
		return;
	}

	for (prev = sym->next_id; prev; prev = prev->next_id) {
		if (prev->namespace != NS_SYMBOL)
			continue;
		if (prev->scope != file_scope)
			continue;

		sym->ctype.modifiers |= prev->ctype.modifiers & MOD_STATIC;

		// previous declarations are already converted
		return;
	}
}

void bind_symbol_with_scope(struct symbol *sym, struct ident *ident, enum namespace ns, struct scope *scope)
{
	if (sym->bound) {
		sparse_error(sym->pos, "internal error: symbol type already bound");
		return;
	}
	if (ident->reserved && (ns & (NS_TYPEDEF | NS_STRUCT | NS_LABEL | NS_SYMBOL))) {
		sparse_error(sym->pos, "Trying to use reserved word '%s' as identifier", show_ident(ident));
		return;
	}
	sym->namespace = ns;
	sym->next_id = ident->symbols;
	ident->symbols = sym;
	if (sym->ident && sym->ident != ident)
		warning(sym->pos, "Symbol '%s' already bound", show_ident(sym->ident));
	sym->ident = ident;
	sym->bound = 1;

	if (ns == NS_SYMBOL && toplevel(scope)) {
		unsigned mod = MOD_ADDRESSABLE | MOD_TOPLEVEL;

		if ((sym->ctype.modifiers & MOD_CONSTEXPR) &&
		    !(sym->ctype.modifiers & MOD_EXTERN))
			sym->ctype.modifiers |= MOD_STATIC;

		inherit_static(sym);

		scope = global_scope;
		if (sym->ctype.modifiers & MOD_STATIC ||
		    is_extern_inline(sym)) {
			scope = file_scope;
			mod = MOD_TOPLEVEL;
		}
		sym->ctype.modifiers |= mod;
	}
	bind_scope(sym, scope);
}

void bind_symbol(struct symbol *sym, struct ident *ident, enum namespace ns)
{
	struct scope *scope = block_scope;;

	if (ns == NS_MACRO)
		scope = file_scope;
	if (ns == NS_LABEL)
		scope = function_scope;
	bind_symbol_with_scope(sym, ident, ns, scope);
}

struct symbol *create_symbol(int stream, const char *name, int type, int namespace)
{
	struct ident *ident = built_in_ident(name);
	struct symbol *sym = lookup_symbol(ident, namespace);

	if (sym && sym->type != type)
		die("symbol %s created with different types: %d old %d", name,
				type, sym->type);

	if (!sym) {
		struct token *token = built_in_token(stream, ident);

		sym = alloc_symbol(token->pos, type);
		bind_symbol(sym, token->ident, namespace);
	}
	return sym;
}


/*
 * Abstract types
 */
struct symbol	int_type,
		fp_type;

/*
 * C types (i.e. actual instances that the abstract types
 * can map onto)
 */
struct symbol	bool_ctype, void_ctype, type_ctype,
		char_ctype, schar_ctype, uchar_ctype,
		short_ctype, sshort_ctype, ushort_ctype,
		int_ctype, sint_ctype, uint_ctype,
		long_ctype, slong_ctype, ulong_ctype,
		llong_ctype, sllong_ctype, ullong_ctype,
		int128_ctype, sint128_ctype, uint128_ctype,
		float_ctype, double_ctype, ldouble_ctype,
		string_ctype, ptr_ctype, lazy_ptr_ctype,
		incomplete_ctype, label_ctype, bad_ctype,
		null_ctype, nullptr_ctype;
struct symbol	autotype_ctype;
struct symbol	schar_ptr_ctype, short_ptr_ctype;
struct symbol	int_ptr_ctype, uint_ptr_ctype;
struct symbol	long_ptr_ctype, ulong_ptr_ctype;
struct symbol	llong_ptr_ctype, ullong_ptr_ctype;
struct symbol	size_t_ptr_ctype, intmax_ptr_ctype, ptrdiff_ptr_ctype;
struct symbol	float32_ctype, float32x_ctype;
struct symbol	float64_ctype, float64x_ctype;
struct symbol	float128_ctype;
struct symbol	const_void_ctype, const_char_ctype;
struct symbol	const_ptr_ctype, const_string_ctype;
struct symbol	const_wchar_ctype, const_wstring_ctype;
struct symbol	volatile_void_ctype, volatile_ptr_ctype;
struct symbol	const_volatile_void_ctype, const_volatile_ptr_ctype;
struct symbol	volatile_bool_ctype, volatile_bool_ptr_ctype;

struct symbol	zero_int;

#define __INIT_IDENT(str, res) { .len = sizeof(str)-1, .name = str, .reserved = res }
#define __IDENT(n,str,res) \
	struct ident n  = __INIT_IDENT(str,res)

#include "ident-list.h"

void init_symbols(void)
{
	int stream = init_stream(NULL, "builtin", -1, includepath);

#define __IDENT(n,str,res) \
	hash_ident(&n)
#include "ident-list.h"

	init_parser(stream);
}

// For fix-sized types
static int bits_in_type32 = 32;
static int bits_in_type64 = 64;
static int bits_in_type128 = 128;

#define T_BASETYPE      SYM_BASETYPE, 0, 0, NULL, NULL, NULL
#define T_INT(R, S, M)  SYM_BASETYPE, M, R, &bits_in_##S, &max_int_alignment, &int_type
#define T__INT(R, S)    T_INT(R, S, MOD_SIGNED)
#define T_SINT(R, S)    T_INT(R, S, MOD_ESIGNED)
#define T_UINT(R,S)     T_INT(R, S, MOD_UNSIGNED)
#define T_FLOAT_(R,S,A) SYM_BASETYPE, 0, R, &bits_in_##S, A, &fp_type
#define T_FLOAT(R, S)   T_FLOAT_(R, S, &max_fp_alignment)
#define T_PTR(B)        SYM_PTR, 0, 0, &bits_in_pointer, &pointer_alignment, B
#define T_NODE(M,B,S,A) SYM_NODE, M, 0, S, A, B
#define T_CONST(B,S,A)  T_NODE(MOD_CONST, B, S, A)

static const struct ctype_declare {
	struct symbol *ptr;
	enum type type;
	unsigned long modifiers;
	int rank;
	int *bit_size;
	int *maxalign;
	struct symbol *base_type;
} ctype_declaration[] = {
	{ &bool_ctype,         T_INT(-3, bool, MOD_UNSIGNED) },
	{ &void_ctype,         T_BASETYPE },
	{ &type_ctype,         T_BASETYPE },
	{ &incomplete_ctype,   T_BASETYPE },
	{ &autotype_ctype,     T_BASETYPE },
	{ &bad_ctype,          T_BASETYPE },
	{ &nullptr_ctype,      SYM_BASETYPE, 0, 0, &bits_in_pointer, &pointer_alignment, NULL },

	{ &char_ctype,         T__INT(-2, char) },
	{ &schar_ctype,        T_SINT(-2, char) },
	{ &uchar_ctype,        T_UINT(-2, char) },
	{ &short_ctype,        T__INT(-1, short) },
	{ &sshort_ctype,       T_SINT(-1, short) },
	{ &ushort_ctype,       T_UINT(-1, short) },
	{ &int_ctype,          T__INT( 0, int) },
	{ &sint_ctype,         T_SINT( 0, int) },
	{ &uint_ctype,         T_UINT( 0, int) },
	{ &long_ctype,         T__INT( 1, long) },
	{ &slong_ctype,        T_SINT( 1, long) },
	{ &ulong_ctype,        T_UINT( 1, long) },
	{ &llong_ctype,        T__INT( 2, longlong) },
	{ &sllong_ctype,       T_SINT( 2, longlong) },
	{ &ullong_ctype,       T_UINT( 2, longlong) },
	{ &int128_ctype,       T__INT( 3, type128) },
	{ &sint128_ctype,      T_SINT( 3, type128) },
	{ &uint128_ctype,      T_UINT( 3, type128) },

	{ &float_ctype,        T_FLOAT(-1, float) },
	{ &double_ctype,       T_FLOAT( 0, double) },
	{ &ldouble_ctype,      T_FLOAT( 1, longdouble) },

	{ &float32_ctype,      T_FLOAT(-1, type32) },
	{ &float32x_ctype,     T_FLOAT(-1, double) },
	{ &float64_ctype,      T_FLOAT( 0, type64) },
	{ &float64x_ctype,     T_FLOAT( 1, longdouble) },
	{ &float128_ctype,     T_FLOAT_(2, type128, &max_alignment) },

	{ &string_ctype,       T_PTR(&char_ctype) },
	{ &ptr_ctype,          T_PTR(&void_ctype) },
	{ &null_ctype,         T_PTR(&void_ctype) },
	{ &label_ctype,        T_PTR(&void_ctype) },
	{ &lazy_ptr_ctype,     T_PTR(&void_ctype) },
	{ &schar_ptr_ctype,    T_PTR(&schar_ctype) },
	{ &short_ptr_ctype,    T_PTR(&short_ctype) },
	{ &int_ptr_ctype,      T_PTR(&int_ctype) },
	{ &uint_ptr_ctype,     T_PTR(&uint_ctype) },
	{ &long_ptr_ctype,     T_PTR(&long_ctype) },
	{ &ulong_ptr_ctype,    T_PTR(&ulong_ctype) },
	{ &llong_ptr_ctype,    T_PTR(&llong_ctype) },
	{ &ullong_ptr_ctype,   T_PTR(&ullong_ctype) },
	{ &size_t_ptr_ctype,   T_PTR(&void_ctype) },	// will be adjusted
	{ &intmax_ptr_ctype,   T_PTR(&void_ctype) },	// will be adjusted
	{ &ptrdiff_ptr_ctype,  T_PTR(&void_ctype) },	// will be adjusted
	{ &const_ptr_ctype,    T_PTR(&const_void_ctype) },
	{ &const_string_ctype, T_PTR(&const_char_ctype) },
	{ &const_wstring_ctype,T_PTR(&const_wchar_ctype) },

	{ &const_void_ctype,   T_CONST(&void_ctype, NULL, NULL) },
	{ &const_char_ctype,   T_CONST(&char_ctype, &bits_in_char, &max_int_alignment)},
	{ &const_wchar_ctype,  T_CONST(&int_ctype, NULL, NULL) },
	{ &volatile_void_ctype,T_NODE(MOD_VOLATILE, &void_ctype, NULL, NULL) },
	{ &volatile_ptr_ctype, T_PTR(&volatile_void_ctype) },
	{ &const_volatile_void_ctype, T_NODE(MOD_CONST | MOD_VOLATILE, &void_ctype, NULL, NULL) },
	{ &const_volatile_ptr_ctype, T_PTR(&const_volatile_void_ctype) },
	{ &volatile_bool_ctype,T_NODE(MOD_VOLATILE, &bool_ctype, NULL, NULL) },
	{ &volatile_bool_ptr_ctype, T_PTR(&volatile_bool_ctype) },
	{ NULL, }
};

void init_ctype(void)
{
	const struct ctype_declare *ctype;

	for (ctype = ctype_declaration ; ctype->ptr; ctype++) {
		struct symbol *sym = ctype->ptr;
		unsigned long bit_size = ctype->bit_size ? *ctype->bit_size : -1;
		unsigned long maxalign = ctype->maxalign ? *ctype->maxalign : 0;
		unsigned long alignment = bits_to_bytes(bit_size);

		if (alignment > maxalign)
			alignment = maxalign;
		sym->type = ctype->type;
		sym->rank = ctype->rank;
		sym->bit_size = bit_size;
		sym->ctype.alignment = alignment;
		sym->ctype.base_type = ctype->base_type;
		sym->ctype.modifiers = ctype->modifiers;

		if (sym->type == SYM_NODE) {
			struct symbol *base = sym->ctype.base_type;
			sym->rank = base->rank;
			if (!ctype->bit_size)
				sym->bit_size = base->bit_size;
			if (!ctype->maxalign)
				sym->ctype.alignment = base->ctype.alignment;
		}
	}

	// and now some adjustments
	if (funsigned_char) {
		char_ctype.ctype.modifiers |= MOD_UNSIGNED;
		char_ctype.ctype.modifiers &= ~MOD_SIGNED;
	}

	if (!ptrdiff_ctype)
		ptrdiff_ctype = ssize_t_ctype;
	if (!intptr_ctype)
		intptr_ctype = ssize_t_ctype;
	if (!uintptr_ctype)
		uintptr_ctype = size_t_ctype;

	size_t_ptr_ctype.ctype.base_type = size_t_ctype;
	intmax_ptr_ctype.ctype.base_type = intmax_ctype;
	ptrdiff_ptr_ctype.ctype.base_type = ptrdiff_ctype;

	const_wchar_ctype.ctype.base_type = wchar_ctype;
	const_wchar_ctype.rank = wchar_ctype->rank;
	const_wchar_ctype.ctype.alignment = wchar_ctype->ctype.alignment;
	const_wchar_ctype.bit_size = wchar_ctype->bit_size;
}

struct symbol *get_bitint_type(int width, int is_signed)
{
	static struct symbol *bitint_types[2][129];
	struct position pos = { .stream = 0 };
	struct symbol *sym;
	int u = !is_signed;

	if (width < 1 || width > 128)
		return &bad_ctype;

	sym = bitint_types[u][width];
	if (sym)
		return sym;

	sym = alloc_symbol(pos, SYM_BASETYPE);
	sym->ctype.base_type = &int_type;
	sym->ctype.modifiers = (is_signed ? MOD_SIGNED : MOD_UNSIGNED) |
			       MOD_BITINT;
	sym->bitint_width = width;

	if (width <= 8) {
		sym->bit_size = 8;
		sym->ctype.alignment = 1;
		sym->rank = -2;
	} else if (width <= 16) {
		sym->bit_size = 16;
		sym->ctype.alignment = 2;
		sym->rank = -1;
	} else if (width <= 32) {
		sym->bit_size = 32;
		sym->ctype.alignment = 4;
		sym->rank = 0;
	} else if (width <= 64) {
		sym->bit_size = 64;
		sym->ctype.alignment = 8;
		sym->rank = 2;
	} else {
		sym->bit_size = 128;
		sym->ctype.alignment = 8;
		sym->rank = 3;
	}

	bitint_types[u][width] = sym;
	return sym;
}
