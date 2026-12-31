/*
 * Example usage:
 *	./sparse-llvm hello.c | llc | as -o hello.o
 */

#include <llvm-c/Core.h>
#include <llvm-c/BitWriter.h>
#include <llvm-c/Analysis.h>
#include <llvm-c/Target.h>

#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <assert.h>
#include <math.h>

#include "bits.h"
#include "ieee754.h"
#include "scope.h"
#include "symbol.h"
#include "expression.h"
#include "linearize.h"
#include "evaluate.h"
#include "expand.h"
#include "flow.h"
#include "utils.h"

#define MAX_ARGS		64
#define MAX_LLVM_INT_BITS	((1U << 23) - 1)

struct dead_label {
	struct basic_block		*bb;
	LLVMBasicBlockRef		bbr;
};

struct function {
	LLVMBuilderRef			builder;
	LLVMValueRef			fn;
	LLVMModuleRef			module;
	struct entrypoint		*ep;
	LLVMBasicBlockRef		entry_bb;
	LLVMValueRef			norm_args[MAX_ARGS];
	struct dead_label		*dead_labels;
	unsigned int			nr_dead_labels;
	struct position			pos;	/* of the current instruction */
};

static LLVMContextRef context;
static LLVMModuleRef llvm_module;

static inline LLVMBuilderRef create_builder(LLVMModuleRef module)
{
#if LLVM_VERSION_MAJOR > 23
	return LLVMCreateBuilderForModule(module);
#else
	(void)module;
	return LLVMCreateBuilderInContext(context);
#endif
}

static inline LLVMValueRef const_string(const char *str, size_t len)
{
#if LLVM_VERSION_MAJOR > 18
	return LLVMConstStringInContext2(context, str, len, true);
#else
	return LLVMConstStringInContext(context, str, len, true);
#endif
}

static LLVMTypeRef symbol_type(struct symbol *sym);

static LLVMTypeRef func_return_type(struct symbol *sym)
{
	if (sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (!sym->ctype.base_type)
		return LLVMVoidTypeInContext(context);
	return symbol_type(sym->ctype.base_type);
}

static bool is_polymorphic_fn(struct symbol *sym)
{
	struct symbol *arg;

	if (!sym)
		return false;
	while (sym && sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (sym && sym->type == SYM_PTR)
		sym = sym->ctype.base_type;
	while (sym && sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (!sym || sym->type != SYM_FN)
		return false;
	if (!sym->ctype.base_type)
		return true;
	FOR_EACH_PTR(sym->arguments, arg) {
		struct symbol *arg_sym = arg->ctype.base_type;
		if (!arg_sym || arg_sym == &incomplete_ctype || is_void_type(arg_sym))
			return true;
	} END_FOR_EACH_PTR(arg);
	return false;
}

#if LLVM_VERSION_MAJOR > 14
// A call can be done either with a SYM_FN or a SYM_PTR (pointing to a SYM_FN).
// Return the type corresponding to the SYM_FN.
static LLVMTypeRef func_full_type(struct symbol *type)
{
	while (type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (type->type == SYM_PTR)
		type = type->ctype.base_type;
	return symbol_type(type);
}
#endif

static LLVMTypeRef *opaque_fn_types;
static size_t opaque_fn_types_nr;
static size_t opaque_fn_types_cap;
static bool fn_type_used_opaque;

static void record_opaque_fn_type(LLVMTypeRef type)
{
	size_t i;

	for (i = 0; i < opaque_fn_types_nr; i++) {
		if (opaque_fn_types[i] == type)
			return;
	}
	if (opaque_fn_types_nr == opaque_fn_types_cap) {
		size_t new_cap = opaque_fn_types_cap ?
				 opaque_fn_types_cap * 2 : 16;
		LLVMTypeRef *tmp = realloc(opaque_fn_types,
					   new_cap * sizeof(*opaque_fn_types));

		if (!tmp)
			die("out of memory");
		opaque_fn_types = tmp;
		opaque_fn_types_cap = new_cap;
	}
	opaque_fn_types[opaque_fn_types_nr++] = type;
}

static bool is_opaque_struct_type(LLVMTypeRef type)
{
	while (LLVMGetTypeKind(type) == LLVMArrayTypeKind)
		type = LLVMGetElementType(type);
	return LLVMGetTypeKind(type) == LLVMStructTypeKind &&
	       LLVMIsOpaqueStruct(type);
}

static LLVMTypeRef placeholder_for_opaque(LLVMTypeRef type)
{
	if (LLVMGetTypeKind(type) == LLVMArrayTypeKind)
		return LLVMArrayType(
			placeholder_for_opaque(LLVMGetElementType(type)),
			LLVMGetArrayLength(type));
	return LLVMStructTypeInContext(context, NULL, 0, 0);
}

static bool sym_fn_has_opaque_struct(struct symbol *sym)
{
	struct symbol *fn = sym;
	struct symbol *arg;

	while (fn && fn->type == SYM_NODE)
		fn = fn->ctype.base_type;
	if (!fn || fn->type != SYM_FN)
		return false;
	FOR_EACH_PTR(fn->arguments, arg) {
		struct symbol *b = arg ? arg->ctype.base_type : NULL;
		int depth = 0;

		while (b && depth++ < 64 &&
		       (b->type == SYM_NODE || b->type == SYM_RESTRICT ||
			b->type == SYM_ARRAY || b->type == SYM_TYPEOF ||
			b->type == SYM_TYPEOF_UNQUAL))
			b = b->ctype.base_type;
		if (b && b->aux && is_opaque_struct_type(b->aux))
			return true;
	} END_FOR_EACH_PTR(arg);
	return false;
}

static LLVMTypeRef sym_func_type(struct symbol *sym)
{
	int n_arg = symbol_list_size(sym->arguments);
	LLVMTypeRef *arg_type;
	LLVMTypeRef ret_type = func_return_type(sym);
	LLVMTypeRef fn_type;
	struct symbol *arg;
	int idx = 0;

	if (is_polymorphic_fn(sym))
		return LLVMFunctionType(ret_type, NULL, 0, 1);

	if (is_opaque_struct_type(ret_type))
		record_opaque_fn_type(ret_type);

	arg_type = xcalloc(n_arg, sizeof(LLVMTypeRef));

	FOR_EACH_PTR(sym->arguments, arg) {
		struct symbol *arg_sym = arg->ctype.base_type;
		struct symbol *promoted;
		LLVMTypeRef atype;

		if (sym->kr_args && (promoted = kr_promoted_param_type_abi(arg_sym)))
			arg_sym = promoted;
		atype = symbol_type(arg_sym);
		if (is_opaque_struct_type(atype)) {
			record_opaque_fn_type(atype);
			atype = placeholder_for_opaque(atype);
			fn_type_used_opaque = true;
		}
		arg_type[idx++] = atype;
	} END_FOR_EACH_PTR(arg);

	fn_type = LLVMFunctionType(ret_type, arg_type, n_arg, sym->variadic);
	free(arg_type);
	return fn_type;
}

static LLVMTypeRef sym_array_type(struct symbol *sym)
{
	LLVMTypeRef elem_type;
	struct symbol *base_type;
	unsigned int nr = 0;

	base_type = sym->ctype.base_type;
	elem_type = symbol_type(base_type);
	if (!elem_type)
		return NULL;

	if (sym->bit_size > 0 && base_type->bit_size > 0) {
		unsigned int elem_bits = bytes_to_bits(bits_to_bytes(base_type->bit_size));
		if (elem_bits)
			nr = sym->bit_size / elem_bits;
	}
	return LLVMArrayType(elem_type, nr);
}

static const struct sym_visit_frame *struct_fill_stack;
static unsigned int indirect_type_depth;
static struct symbol_list *deferred_agg_bodies;

static LLVMTypeRef cached_symbol_type(struct symbol *sym);

static void flush_deferred_agg_bodies(void)
{
	while (deferred_agg_bodies && !struct_fill_stack &&
	       !indirect_type_depth) {
		struct symbol_list *pending = deferred_agg_bodies;
		struct symbol *s;

		deferred_agg_bodies = NULL;
		FOR_EACH_PTR(pending, s) {
			cached_symbol_type(s);
		} END_FOR_EACH_PTR(s);
		free_ptr_list(&pending);
	}
}

/* Structs whose LLVM type was created without a body. */
static struct symbol_list *opaque_structs;

struct incomplete_enum_entry {
	struct symbol *sym;
	LLVMValueRef val;
	bool detached;
	struct incomplete_enum_entry *next;
};
static struct incomplete_enum_entry *incomplete_enum_globals;
static struct incomplete_enum_entry *incomplete_enum_fns;
static struct incomplete_enum_entry *incomplete_opaque_fns;

static void record_incomplete_enum_entry(struct incomplete_enum_entry **list,
					 struct symbol *sym, LLVMValueRef val)
{
	struct incomplete_enum_entry *e;

	if (!sym || !val)
		return;
	for (e = *list; e; e = e->next) {
		if (e->sym == sym && e->val == val)
			return;
	}
	e = xcalloc(1, sizeof(*e));
	e->sym = sym;
	e->val = val;
	e->next = *list;
	*list = e;
}

static void record_incomplete_enum_global(struct symbol *sym, LLVMValueRef val)
{
	record_incomplete_enum_entry(&incomplete_enum_globals, sym, val);
}

static void record_incomplete_enum_fn(struct symbol *sym, LLVMValueRef val)
{
	record_incomplete_enum_entry(&incomplete_enum_fns, sym, val);
}

static bool is_incomplete_opaque_fn(LLVMValueRef fn)
{
	struct incomplete_enum_entry *e;

	for (e = incomplete_opaque_fns; e; e = e->next) {
		if (e->val == fn)
			return true;
	}
	return false;
}

static bool is_incomplete_enum_fn(LLVMValueRef fn)
{
	struct incomplete_enum_entry *e;

	for (e = incomplete_enum_fns; e; e = e->next) {
		if (e->val == fn)
			return true;
	}
	return false;
}

static bool type_has_incomplete_enum(struct symbol *sym);

static void replace_incomplete_enum_global(struct symbol *new_sym,
					   LLVMValueRef old_gv,
					   LLVMValueRef new_gv)
{
	struct incomplete_enum_entry *e;

	for (e = incomplete_enum_globals; e; e = e->next) {
		if (e->val == old_gv) {
			if (e->sym->aux == old_gv)
				e->sym->aux = new_gv;
			if (!new_gv ||
			    (new_sym && !type_has_incomplete_enum(new_sym))) {
				e->val = NULL;
			} else {
				e->val = new_gv;
				if (new_sym && new_sym->bit_size > 0)
					e->sym = new_sym;
			}
		}
	}
}

static void replace_incomplete_enum_fn(LLVMValueRef old_fn,
				       LLVMValueRef new_fn)
{
	struct incomplete_enum_entry *e;

	for (e = incomplete_enum_fns; e; e = e->next) {
		if (e->val == old_fn) {
			if (e->sym->aux == old_fn)
				e->sym->aux = new_fn;
			e->val = NULL;
		}
	}
	for (e = incomplete_opaque_fns; e; e = e->next) {
		if (e->val == old_fn) {
			if (e->sym->aux == old_fn)
				e->sym->aux = new_fn;
			e->val = sym_fn_has_opaque_struct(e->sym) ?
				 new_fn : NULL;
		}
	}
}

static void free_incomplete_enum_entries(struct incomplete_enum_entry **list)
{
	struct incomplete_enum_entry *e = *list;

	while (e) {
		struct incomplete_enum_entry *next = e->next;

		free(e);
		e = next;
	}
	*list = NULL;
}

static bool struct_has_bitfield_rec(struct symbol *base,
				    const struct sym_visit_frame *active);

static bool type_has_bitfield(struct symbol *sym,
			      const struct sym_visit_frame *active)
{
	while (sym && (sym->type == SYM_NODE || sym->type == SYM_ARRAY))
		sym = sym->ctype.base_type;
	if (!sym)
		return false;
	if (sym->type == SYM_BITFIELD)
		return true;
	if (sym->type == SYM_STRUCT)
		return struct_has_bitfield_rec(sym, active);
	return false;
}

static bool struct_has_bitfield_rec(struct symbol *base,
				    const struct sym_visit_frame *active)
{
	struct sym_visit_frame frame = { .sym = base, .prev = active };
	struct symbol *member;

	/* Do not recurse forever into a struct that contains itself. */
	if (sym_visit_active(active, base))
		return false;
	FOR_EACH_PTR(base->symbol_list, member) {
		if (type_has_bitfield(member, &frame))
			return true;
	} END_FOR_EACH_PTR(member);
	return false;
}

static bool struct_has_bitfield(struct symbol *base)
{
	return struct_has_bitfield_rec(base, NULL);
}

static bool type_contains_cycle(struct symbol *sym,
				const struct sym_visit_frame *active);
static bool struct_layout_matches(LLVMModuleRef module, struct symbol *sym,
				  struct symbol *base, LLVMTypeRef dtype);

static void set_opaque_bytes_body(struct symbol *sym, LLVMTypeRef ret)
{
	unsigned size = sym->bit_size > 0 ? bits_to_bytes(sym->bit_size) : 0;
	LLVMTypeRef bytes;

	bytes = LLVMArrayType(LLVMInt8TypeInContext(context), size);
	LLVMStructSetBody(ret, &bytes, 1, 0 /* packed? */);
}

static bool type_needs_opaque_layout_fallback(struct symbol *sym,
					      const struct sym_visit_frame *active)
{
	const struct sym_visit_frame *f;
	struct sym_visit_frame frame;
	struct symbol *member;

	if (!sym)
		return false;
	if (sym->packed || sym->explicit_alignment || sym->typedef_alignment)
		return true;
	while (sym && sym->type == SYM_NODE) {
		sym = sym->ctype.base_type;
		if (sym && (sym->packed || sym->explicit_alignment ||
			    sym->typedef_alignment))
			return true;
	}
	if (!sym)
		return false;
	if (sym->type == SYM_ARRAY)
		return type_needs_opaque_layout_fallback(sym->ctype.base_type,
							 active);
	if (sym->type == SYM_PTR || sym == &nullptr_ctype)
		return sym->bit_size != 64;
	if (sym->type == SYM_ENUM || sym->type == SYM_RESTRICT ||
	    sym->type == SYM_FOULED)
		return type_needs_opaque_layout_fallback(sym->ctype.base_type,
							 active);
	if (is_bitint_type(sym))
		return sym->bit_size > 64 ||
		       (sym->bit_size == 64 && sym->ctype.alignment != 8);
	if (sym->type == SYM_BASETYPE) {
		if (sym->bit_size == 64 && sym->ctype.alignment != 8)
			return true;
		if (sym->bit_size > 64 &&
		    (sym->bit_size == 96 || sym->ctype.alignment != 16))
			return true;
		return false;
	}
	if (sym->type != SYM_STRUCT && sym->type != SYM_UNION)
		return false;
	for (f = active; f; f = f->prev) {
		if (f->sym == sym)
			return false;
	}
	frame.sym = sym;
	frame.prev = active;
	FOR_EACH_PTR(sym->symbol_list, member) {
		if (type_needs_opaque_layout_fallback(member, &frame))
			return true;
	} END_FOR_EACH_PTR(member);
	return false;
}

static void sym_struct_set_body(struct symbol *sym, LLVMTypeRef ret)
{
	unsigned n_memb = symbol_list_size(sym->symbol_list);
	LLVMTypeRef *elem_types;
	struct sym_visit_frame frame = {
		.sym = sym, .prev = struct_fill_stack
	};
	struct symbol *member;
	unsigned nr = 0;
	bool mismatch = false;

	/*
	 * Give structs with bitfields (including nested bitfield structs) an
	 * opaque byte-array body of the size computed by sparse instead of
	 * member types, since the LLVM integer types of bitfields, e.g. i3 or
	 * i0 for a zero-width bitfield, do not reflect the layout computed by
	 * sparse. Members are accessed through the byte offsets computed by
	 * sparse.
	 */
	if (struct_has_bitfield(sym)) {
		set_opaque_bytes_body(sym, ret);
		return;
	}

	{
		unsigned int saved_indirect = indirect_type_depth;

		indirect_type_depth = 0;
		elem_types = n_memb ? xcalloc(n_memb, sizeof(LLVMTypeRef)) : NULL;
		struct_fill_stack = &frame;
		FOR_EACH_PTR(sym->symbol_list, member) {
			LLVMTypeRef member_type = symbol_type(member);

			elem_types[nr++] = member_type;
		} END_FOR_EACH_PTR(member);
		struct_fill_stack = frame.prev;
		indirect_type_depth = saved_indirect;
	}

	if (sym->bit_size >= 0 && !type_contains_cycle(sym, NULL)) {
		const char *dl_str = llvm_module ?
			LLVMGetDataLayoutStr(llvm_module) : NULL;

		if (dl_str && dl_str[0]) {
			LLVMTypeRef probe = LLVMStructTypeInContext(context,
							elem_types, nr, 0);

			mismatch = !struct_layout_matches(llvm_module, sym,
							  sym, probe);
		} else {
			mismatch = type_needs_opaque_layout_fallback(sym, NULL);
		}
	}

	if (mismatch && (nr || sym->bit_size > 0))
		set_opaque_bytes_body(sym, ret);
	else
		LLVMStructSetBody(ret, elem_types, nr, 0 /* packed? */);
	free(elem_types);
}

static void sym_union_set_body(struct symbol *sym, LLVMTypeRef ret)
{
	unsigned union_size;
	LLVMTypeRef elements;

	/*
	 * There's no union support in the LLVM API so we treat unions as
	 * named structs containing a byte array of the union's size.
	 */
	union_size = sym->bit_size > 0 ? bits_to_bytes(sym->bit_size) : 0;
	elements = LLVMArrayType(LLVMInt8TypeInContext(context), union_size);
	LLVMStructSetBody(ret, &elements, 1, 0 /* packed? */);
}

static void sym_aggregate_set_body(struct symbol *sym, LLVMTypeRef ret)
{
	if (sym->type == SYM_UNION)
		sym_union_set_body(sym, ret);
	else
		sym_struct_set_body(sym, ret);
}

static bool type_has_incomplete_enum(struct symbol *sym);

static LLVMTypeRef sym_aggregate_type(struct symbol *sym)
{
	const char *prefix = sym->type == SYM_UNION ? "union" : "struct";
	char buffer[256];
	LLVMTypeRef ret;

	snprintf(buffer, sizeof(buffer), "%s.%s", prefix,
		 sym->ident ? sym->ident->name : "anno");
	ret = LLVMStructCreateNamed(context, buffer);
	/* set ->aux to avoid recursion */
	sym->aux = ret;

	if (!sym->defined || type_has_incomplete_enum(sym)) {
		add_symbol(&opaque_structs, sym);
		return ret;
	}

	if (struct_fill_stack && indirect_type_depth) {
		add_symbol(&deferred_agg_bodies, sym);
	} else {
		sym_aggregate_set_body(sym, ret);
		flush_deferred_agg_bodies();
	}
	return ret;
}

static LLVMTypeRef sym_ptr_type(struct symbol *sym)
{
	LLVMTypeRef type;

	/* 'void *' is treated like 'char *' */
	if (is_void_type(sym->ctype.base_type)) {
		type = LLVMInt8TypeInContext(context);
	} else {
		indirect_type_depth++;
		type = symbol_type(sym->ctype.base_type);
		indirect_type_depth--;
		if (!indirect_type_depth)
			flush_deferred_agg_bodies();
	}

	return LLVMPointerType(type, 0);
}

static LLVMTypeRef sym_basetype_type(struct symbol *sym)
{
	LLVMTypeRef ret = NULL;

	if (sym == &nullptr_ctype)
		return LLVMPointerType(LLVMInt8TypeInContext(context), 0);

	if (is_float_type(sym)) {
		switch (sym->bit_size) {
		case 32:
			ret = LLVMFloatTypeInContext(context);
			break;
		case 64:
			ret = LLVMDoubleTypeInContext(context);
			break;
		case 80:
			ret = LLVMX86FP80TypeInContext(context);
			break;
		case 96:
			if (is_x87_float_type(sym) ||
			    is_extended80_float_type(sym)) {
				ret = LLVMX86FP80TypeInContext(context);
				break;
			}
			/* fall through */
		case 128:
			if (is_binary128_float_type(sym)) {
				ret = LLVMFP128TypeInContext(context);
				break;
			}
			if (is_x87_float_type(sym)) {
				ret = LLVMX86FP80TypeInContext(context);
				break;
			}
			if (is_ibm_double_double_type(sym)) {
				ret = LLVMPPCFP128TypeInContext(context);
				break;
			}
			/* fall through */
		default:
			die("invalid bit size %d for type %d", sym->bit_size, sym->type);
			break;
		}
	} else {
		switch (sym->bit_size) {
		case -1:
			ret = LLVMVoidTypeInContext(context);
			break;
		case 1:
			ret = LLVMInt1TypeInContext(context);
			break;
		default:
			if (sym->bit_size >= 8 &&
			    (unsigned int)sym->bit_size <= MAX_LLVM_INT_BITS &&
			    (sym->bit_size & 7) == 0)
				ret = LLVMIntTypeInContext(context,
							   sym->bit_size);
			else
				die("invalid bit size %d for type %d",
				    sym->bit_size, sym->type);
			break;
		}
	}

	return ret;
}

static LLVMTypeRef cached_symbol_type(struct symbol *sym)
{
	if ((sym->type == SYM_STRUCT || sym->type == SYM_UNION) &&
	    sym->defined && LLVMIsOpaqueStruct(sym->aux) &&
	    !type_has_incomplete_enum(sym) &&
	    !sym_visit_active(struct_fill_stack, sym)) {
		if (struct_fill_stack && indirect_type_depth) {
			add_symbol(&deferred_agg_bodies, sym);
		} else {
			if (!sym->examined || sym->needs_reexam)
				examine_symbol_type(sym);
			sym_aggregate_set_body(sym, sym->aux);
			flush_deferred_agg_bodies();
		}
	}
	return sym->aux;
}

/*
 * Give the still opaque struct or union type @type a body: its completed
 * layout if the tag has been defined in the meantime and an empty body
 * otherwise.
 */
static void complete_opaque_struct(LLVMTypeRef type)
{
	struct symbol *sym, *def = NULL;

	while (LLVMGetTypeKind(type) == LLVMArrayTypeKind)
		type = LLVMGetElementType(type);
	if (LLVMGetTypeKind(type) != LLVMStructTypeKind ||
	    !LLVMIsOpaqueStruct(type))
		return;
	FOR_EACH_PTR(opaque_structs, sym) {
		if (sym->aux == type && sym->defined) {
			def = sym;
			break;
		}
	} END_FOR_EACH_PTR(sym);
	if (def) {
		if (!def->examined || def->needs_reexam)
			examine_symbol_type(def);
		sym_aggregate_set_body(def, type);
	} else {
		LLVMStructSetBody(type, NULL, 0, 0 /* packed? */);
	}
}

/*
 * Forward-declared structs are kept opaque so that a later definition, e.g.
 * in a translation unit after an -include preamble, can still complete
 * them. LLVM however requires sized, first-class types for function
 * parameters and return values and for the value type of global variable
 * definitions. Complete the opaque struct types used in such a way once
 * all translation units have been compiled. Opaque types only used through
 * pointers or by external global declarations are left alone.
 */
static LLVMValueRef replace_decl_fn(LLVMModuleRef module, struct symbol *sym,
				    LLVMValueRef old_fn, LLVMTypeRef type);

static void complete_by_value_structs(LLVMModuleRef module)
{
	LLVMValueRef fn, global;
	struct incomplete_enum_entry *e;
	size_t i;

	for (i = 0; i < opaque_fn_types_nr; i++)
		complete_opaque_struct(opaque_fn_types[i]);

	for (fn = LLVMGetFirstFunction(module); fn;
	     fn = LLVMGetNextFunction(fn)) {
		LLVMTypeRef fn_type = LLVMGlobalGetValueType(fn);
		unsigned int j, n = LLVMCountParamTypes(fn_type);
		LLVMTypeRef *params;

		complete_opaque_struct(LLVMGetReturnType(fn_type));
		if (!n)
			continue;
		params = xcalloc(n, sizeof(*params));
		LLVMGetParamTypes(fn_type, params);
		for (j = 0; j < n; j++)
			complete_opaque_struct(params[j]);
		free(params);
	}
	for (global = LLVMGetFirstGlobal(module); global;
	     global = LLVMGetNextGlobal(global)) {
		if (LLVMGetInitializer(global))
			complete_opaque_struct(LLVMGlobalGetValueType(global));
	}
	{
		struct symbol *sym;

		FOR_EACH_PTR(opaque_structs, sym) {
			if (sym->defined && sym->aux &&
			    LLVMGetTypeKind(sym->aux) == LLVMStructTypeKind &&
			    LLVMIsOpaqueStruct(sym->aux)) {
				if (!sym->examined || sym->needs_reexam)
					examine_symbol_type(sym);
				sym_aggregate_set_body(sym, sym->aux);
			}
		} END_FOR_EACH_PTR(sym);
	}
	for (e = incomplete_opaque_fns; e; e = e->next) {
		struct symbol *sym = e->sym;
		LLVMValueRef old = e->val;
		LLVMTypeRef ftype;

		if (!sym || !old || LLVMCountBasicBlocks(old) > 0) {
			e->val = NULL;
			continue;
		}
		ftype = symbol_type(sym);
		if (ftype && LLVMGlobalGetValueType(old) != ftype)
			replace_decl_fn(module, sym, old, ftype);
		e->val = NULL;
	}
}

static bool type_has_incomplete_enum_vis(struct symbol *sym, int depth,
					 struct sym_visit_set *vis)
{
	struct symbol *arg;

	if (!sym || depth > 32)
		return false;
	while (sym && (sym->type == SYM_NODE || sym->type == SYM_RESTRICT ||
		       sym->type == SYM_ARRAY)) {
		sym = sym->ctype.base_type;
		if (++depth > 32)
			return false;
	}
	if (!sym)
		return false;
	if (sym->type == SYM_ENUM)
		return !sym->ctype.base_type ||
		       sym->ctype.base_type == &incomplete_ctype;
	if (sym->type == SYM_STRUCT || sym->type == SYM_UNION) {
		if (!sym->defined || !sym_visit_insert(vis, sym))
			return false;
		FOR_EACH_PTR(sym->symbol_list, arg) {
			if (type_has_incomplete_enum_vis(arg, depth + 1, vis))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	}
	if (sym->type == SYM_FN) {
		if (!sym_visit_insert(vis, sym))
			return false;
		if (type_has_incomplete_enum_vis(sym->ctype.base_type,
						 depth + 1, vis))
			return true;
		FOR_EACH_PTR(sym->arguments, arg) {
			if (type_has_incomplete_enum_vis(arg, depth + 1, vis))
				return true;
		} END_FOR_EACH_PTR(arg);
	}
	return false;
}

static bool type_has_incomplete_enum(struct symbol *sym)
{
	struct sym_visit_set vis;
	bool res;

	sym_visit_init(&vis);
	res = type_has_incomplete_enum_vis(sym, 0, &vis);
	sym_visit_free(&vis);
	return res;
}

static LLVMTypeRef try_cached_symbol_type(struct symbol *sym)
{
	if (!sym->aux)
		return NULL;
	if (sym->type == SYM_ARRAY) {
		if (!sym->examined)
			examine_symbol_type(sym);
		if (sym->bit_size > 0 &&
		    LLVMGetTypeKind(sym->aux) == LLVMArrayTypeKind &&
		    LLVMGetArrayLength(sym->aux) == 0) {
			sym->aux = NULL;
			return NULL;
		}
	}
	return cached_symbol_type(sym);
}

static LLVMTypeRef symbol_type(struct symbol *sym)
{
	LLVMTypeRef ret = NULL;

	if (sym->type != SYM_NODE && sym->aux) {
		ret = try_cached_symbol_type(sym);
		if (ret)
			return ret;
	}
	if (!sym->examined)
		examine_symbol_type(sym);

	/* don't cache the result for SYM_NODE */
	{
		int depth = 0;

		while (sym->type == SYM_NODE && depth++ < 64) {
			sym = sym->ctype.base_type;
			if (!sym)
				return NULL;
			if (sym->type != SYM_NODE && sym->aux) {
				ret = try_cached_symbol_type(sym);
				if (ret)
					return ret;
			}
			if (!sym->examined)
				examine_symbol_type(sym);
		}
		if (sym->type == SYM_NODE)
			return NULL;
	}

	if (sym->aux) {
		ret = try_cached_symbol_type(sym);
		if (ret)
			return ret;
	}

	switch (sym->type) {
	case SYM_BITFIELD:
		/* LLVM does not support zero-width integer types. */
		if (sym->bit_size == 0) {
			ret = LLVMArrayType(LLVMInt8TypeInContext(context), 0);
			break;
		}
		/* fall through */
	case SYM_FOULED:
		ret = LLVMIntTypeInContext(context, sym->bit_size);
		break;
	case SYM_RESTRICT:
		ret = symbol_type(sym->ctype.base_type);
		break;
	case SYM_ENUM:
		if (!sym->ctype.base_type ||
		    sym->ctype.base_type == &incomplete_ctype)
			return LLVMIntTypeInContext(context, bits_in_int);
		ret = symbol_type(sym->ctype.base_type);
		break;
	case SYM_BASETYPE:
		ret = sym_basetype_type(sym);
		break;
	case SYM_PTR:
		ret = sym_ptr_type(sym);
		break;
	case SYM_UNION:
	case SYM_STRUCT:
		ret = sym_aggregate_type(sym);
		break;
	case SYM_ARRAY:
		ret = sym_array_type(sym);
		break;
	case SYM_FN: {
		bool saved_opaque = fn_type_used_opaque;

		fn_type_used_opaque = false;
		ret = sym_func_type(sym);
		if (fn_type_used_opaque) {
			fn_type_used_opaque = saved_opaque;
			return ret;
		}
		fn_type_used_opaque = saved_opaque;
		break;
	}
	default:
		assert(0);
	}

	/* cache the result unless it depends on an incomplete enum */
	if ((sym->type == SYM_FN || sym->type == SYM_RESTRICT ||
	     sym->type == SYM_ARRAY) &&
	    type_has_incomplete_enum(sym))
		return ret;
	sym->aux = ret;
	return ret;
}

static LLVMTypeRef insn_symbol_type(struct instruction *insn)
{
	if (insn->type)
		return symbol_type(insn->type);

	switch (insn->size) {
		case 1:		return LLVMInt1TypeInContext(context);
		case 8:		return LLVMInt8TypeInContext(context);
		case 16:	return LLVMInt16TypeInContext(context);
		case 32:	return LLVMInt32TypeInContext(context);
		case 64:	return LLVMInt64TypeInContext(context);
		case 96:
		case 128:	return LLVMIntTypeInContext(context, insn->size);

		default:
			if (insn->size >= 8 &&
			    (unsigned int)insn->size <= MAX_LLVM_INT_BITS &&
			    (insn->size & 7) == 0)
				return LLVMIntTypeInContext(context,
							    insn->size);
			die("invalid bit size %d", insn->size);
			break;
	}

	return NULL;	/* not reached */
}

static LLVMLinkage data_linkage(struct symbol *sym)
{
	if ((sym->ctype.modifiers & MOD_STATIC) || !sym->ident)
		return LLVMPrivateLinkage;

	return LLVMExternalLinkage;
}

static LLVMLinkage function_linkage(struct symbol *sym)
{
	if (sym->ctype.modifiers & MOD_STATIC)
		return LLVMInternalLinkage;

	return LLVMExternalLinkage;
}

#define MAX_PSEUDO_NAME 64

static const char *pseudo_name(pseudo_t pseudo, char *buf)
{
	switch (pseudo->type) {
	case PSEUDO_REG:
		snprintf(buf, MAX_PSEUDO_NAME, "R%d.", pseudo->nr);
		break;
	case PSEUDO_PHI:
		snprintf(buf, MAX_PSEUDO_NAME, "PHI%d.", pseudo->nr);
		break;
	case PSEUDO_SYM:
	case PSEUDO_VAL:
	case PSEUDO_ARG:
	case PSEUDO_VOID:
		buf[0] = '\0';
		break;
	case PSEUDO_UNDEF:
		assert(0);
		break;
	default:
		assert(0);
	}

	return buf;
}

static LLVMValueRef output_data(LLVMModuleRef module, struct symbol *sym);
static void apply_global_attrs(LLVMValueRef data, struct symbol *sym);

static void apply_global_attrs_align(LLVMValueRef data, struct symbol *sym,
				     unsigned int max_align)
{
	apply_global_attrs(data, sym);
	if (max_align)
		LLVMSetAlignment(data, max_align);
}
static LLVMValueRef upgrade_prior_global(LLVMModuleRef module,
					 struct symbol *sym,
					 LLVMValueRef existing);
DECLARE_PTR_LIST(llvm_value_list, struct LLVMOpaqueValue);
static struct llvm_value_list *static_fn_vals;
/* Non-toplevel static objects (locals, block externs) in the preamble. */
static struct symbol_list *preamble_local_statics;
/* Static globals discarded due to failed initialization (to avoid re-warn). */
static struct symbol_list *failed_static_globals;
/* Static functions created while compiling the current translation unit. */
static struct llvm_value_list *tu_static_fn_vals;

struct interned_str_global {
	char *data;
	unsigned int length;
	bool wide;
	LLVMTypeRef type;
	unsigned int align;
	LLVMValueRef gv;
	struct interned_str_global *next;
};
static struct interned_str_global *interned_str_globals;

static LLVMValueRef find_interned_str_global(struct symbol *sym,
					     LLVMTypeRef type,
					     unsigned int align)
{
	struct interned_str_global *e;
	struct string *str;
	bool wide;

	if (!sym || sym->ident || !sym->string || !sym->initializer ||
	    sym->initializer->type != EXPR_STRING || !sym->initializer->string)
		return NULL;
	str = sym->initializer->string;
	wide = !!sym->initializer->wide;
	for (e = interned_str_globals; e; e = e->next) {
		if (e->type == type && e->align == align && e->wide == wide &&
		    e->length == (unsigned int)str->length &&
		    (!e->length || !memcmp(e->data, str->data, e->length)))
			return e->gv;
	}
	return NULL;
}

static void record_interned_str_global(struct symbol *sym, LLVMTypeRef type,
				       unsigned int align, LLVMValueRef gv)
{
	struct interned_str_global *e;
	struct string *str;

	if (!sym || sym->ident || !sym->string || !sym->initializer ||
	    sym->initializer->type != EXPR_STRING || !sym->initializer->string ||
	    !gv)
		return;
	str = sym->initializer->string;
	e = xcalloc(1, sizeof(*e));
	e->length = (unsigned int)str->length;
	e->data = e->length ? xcalloc(1, e->length) : NULL;
	if (e->length)
		memcpy(e->data, str->data, e->length);
	e->wide = !!sym->initializer->wide;
	e->type = type;
	e->align = align;
	e->gv = gv;
	e->next = interned_str_globals;
	interned_str_globals = e;
}

static void free_interned_str_globals(void)
{
	struct interned_str_global *e = interned_str_globals;

	while (e) {
		struct interned_str_global *next = e->next;

		free(e->data);
		free(e);
		e = next;
	}
	interned_str_globals = NULL;
}

static bool same_decl_chain(const struct symbol *a, const struct symbol *b);

static bool is_failed_static_global(struct symbol *sym)
{
	struct symbol *s;

	if (!sym || !sym->ident ||
	    !(sym->ctype.modifiers & (MOD_STATIC | MOD_EXTERN)))
		return false;
	FOR_EACH_PTR(failed_static_globals, s) {
		if (s == sym ||
		    (!in_earlier_translation_unit(s) &&
		     !in_earlier_translation_unit(sym) &&
		     same_decl_chain(sym, s)))
			return true;
	} END_FOR_EACH_PTR(s);
	return false;
}

static LLVMValueRef find_prior_global(struct symbol *sym);
static LLVMValueRef find_prior_symbol(struct symbol *sym, bool is_fn);
static void propagate_static_global_aux(struct symbol *sym, LLVMValueRef val);
static void set_global_aux(struct symbol *sym, LLVMValueRef val);
static unsigned int max_decl_alignment(struct symbol *sym);
static bool is_unsized_llvm_type(LLVMTypeRef type);

static struct symbol *sized_decl_in_chain(struct symbol *sym)
{
	struct symbol *best = NULL, *p;
	bool is_static;

	if (!sym)
		return NULL;
	if (sym->bit_size > 0)
		best = sym;
	if (!sym->ident ||
	    !(sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)))
		return best;
	is_static = !!(sym->ctype.modifiers & MOD_STATIC) ||
		    is_failed_static_global(sym);
	for (p = sym->same_symbol; p; p = p->same_symbol) {
		if ((is_static || (p->ctype.modifiers & MOD_STATIC)) &&
		    in_earlier_translation_unit(p))
			break;
		if (p->bit_size > 0 && (!best || p->bit_size > best->bit_size))
			best = p;
	}
	for (p = sym->ident->symbols; p; p = p->next_id) {
		if (p == sym || p->namespace != NS_SYMBOL)
			continue;
		if ((is_static || (p->ctype.modifiers & MOD_STATIC)) &&
		    in_earlier_translation_unit(p))
			continue;
		if (!same_decl_chain(sym, p))
			continue;
		if (p->bit_size > 0 && (!best || p->bit_size > best->bit_size))
			best = p;
	}
	return best;
}

static LLVMValueRef add_llvm_global(LLVMModuleRef module, LLVMTypeRef type,
				    const char *name)
{
	return LLVMAddGlobal(module, type, (name && name[0]) ? name : ".anon");
}

static LLVMValueRef symbol_global_initializer_fallback(LLVMModuleRef module,
						       struct symbol *sym)
{
	struct symbol *sized;
	LLVMValueRef data;
	LLVMTypeRef dtype;

	data = find_prior_global(sym);
	if (data) {
		unsigned int al = max_decl_alignment(sym);

		if (al > LLVMGetAlignment(data))
			LLVMSetAlignment(data, al);
		return data;
	}
	if (!sym || !sym->ident)
		return NULL;
	sized = sized_decl_in_chain(sym);
	if (!sized)
		return NULL;
	dtype = symbol_type(sized);
	if (!dtype || is_unsized_llvm_type(dtype))
		return NULL;
	data = add_llvm_global(module, dtype, show_ident(sym->ident));
	LLVMSetLinkage(data, data_linkage(sized));
	apply_global_attrs_align(data, sized, max_decl_alignment(sym));
	LLVMSetInitializer(data, LLVMConstNull(dtype));
	set_global_aux(sym, data);
	propagate_static_global_aux(sym, data);
	if (sized != sym) {
		set_global_aux(sized, data);
		propagate_static_global_aux(sized, data);
	}
	return data;
}

static void record_preamble_local_static(struct symbol *sym)
{
	struct symbol *base, *s;

	if (!sym || !in_preamble(sym))
		return;
	base = sym->type == SYM_NODE ? sym->ctype.base_type : sym;
	if (base && base->type == SYM_FN)
		return;
	if (sym->ident && (!(sym->ctype.modifiers & MOD_STATIC) ||
			   (sym->ctype.modifiers & MOD_TOPLEVEL)))
		return;
	FOR_EACH_PTR(preamble_local_statics, s) {
		if (s == sym)
			return;
	} END_FOR_EACH_PTR(s);
	add_symbol(&preamble_local_statics, sym);
}

static void set_global_aux(struct symbol *sym, LLVMValueRef val)
{
	sym->aux = val;
	if (val)
		record_preamble_local_static(sym);
}

static void propagate_static_global_aux(struct symbol *sym, LLVMValueRef val)
{
	struct symbol *p;

	if (!sym->ident || !(sym->ctype.modifiers & MOD_STATIC))
		return;
	for (p = sym->same_symbol; p; p = p->same_symbol) {
		if (in_earlier_translation_unit(p))
			break;
		if (!p->aux)
			set_global_aux(p, val);
	}
}

static bool same_decl_chain(const struct symbol *a, const struct symbol *b)
{
	return in_decl_chain(a, b) || in_decl_chain(b, a);
}

static unsigned int decl_natural_alignment(const struct symbol *p)
{
	const struct symbol *s = p;

	while (s && (s->type == SYM_NODE || s->type == SYM_ARRAY))
		s = s->ctype.base_type;
	return s ? s->ctype.alignment : 0;
}

static bool decl_has_explicit_alignment(const struct symbol *p)
{
	const struct symbol *s;

	for (s = p; s; s = s->ctype.base_type) {
		if (s->explicit_alignment || s->typedef_alignment ||
		    s->has_aligned || s->has_alignas)
			return true;
		if (s->type != SYM_NODE && s->type != SYM_ARRAY)
			break;
	}
	return false;
}

static unsigned int decl_effective_alignment(const struct symbol *p)
{
	unsigned int align = p->ctype.alignment;

	if (!decl_has_explicit_alignment(p) && p->container_align &&
	    (!align || p->container_align < align))
		align = p->container_align;
	return align;
}

static bool decl_has_reduced_alignment(const struct symbol *p)
{
	unsigned int nat = decl_natural_alignment(p);
	unsigned int align = decl_effective_alignment(p);

	if (nat && align && align < nat)
		return true;
	return false;
}

static unsigned int max_decl_alignment(struct symbol *sym)
{
	unsigned int align = decl_effective_alignment(sym);
	unsigned int explicit_max = decl_has_explicit_alignment(sym) ?
				    sym->ctype.alignment : 0;
	struct symbol *p;

	if (!sym->ident ||
	    !(sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)))
		return explicit_max ? explicit_max : align;
	for (p = sym->ident->symbols; p; p = p->next_id) {
		unsigned int pa;

		if (p->namespace != NS_SYMBOL || in_earlier_translation_unit(p))
			continue;
		if (!same_decl_chain(sym, p))
			continue;
		pa = decl_effective_alignment(p);
		if (pa > align)
			align = pa;
		if (decl_has_explicit_alignment(p) &&
		    p->ctype.alignment > explicit_max)
			explicit_max = p->ctype.alignment;
	}
	if (explicit_max)
		return explicit_max;
	return align;
}

static bool is_static_llvm_fn(LLVMValueRef fn)
{
	LLVMValueRef p;

	if (LLVMGetLinkage(fn) == LLVMInternalLinkage)
		return true;
	FOR_EACH_PTR(static_fn_vals, p) {
		if (p == fn)
			return true;
	} END_FOR_EACH_PTR(p);
	return false;
}

/*
 * A static function declared in the -include preamble has internal linkage
 * in each translation unit. Ignore LLVM functions created for it while
 * compiling an earlier translation unit.
 */
static bool is_earlier_tu_static_fn(LLVMValueRef fn)
{
	LLVMValueRef p;

	if (!is_static_llvm_fn(fn))
		return false;
	FOR_EACH_PTR(tu_static_fn_vals, p) {
		if (p == fn)
			return false;
	} END_FOR_EACH_PTR(p);
	return true;
}

static bool valid_prior_val(bool is_fn, bool is_static, LLVMValueRef val)
{
	if (!val)
		return false;
	if (!is_fn)
		return !(!is_static &&
			 LLVMGetLinkage(val) == LLVMPrivateLinkage);
	if (!is_static && is_static_llvm_fn(val))
		return false;
	if (is_static && is_earlier_tu_static_fn(val))
		return false;
	return true;
}

static LLVMValueRef find_prior_symbol(struct symbol *sym, bool is_fn)
{
	struct symbol *p;
	bool is_static = !!(sym->ctype.modifiers & MOD_STATIC);

	if (is_fn) {
		if (!sym->ident)
			return NULL;
		if (sym->aux &&
		    !(is_static && is_earlier_tu_static_fn(sym->aux)))
			return sym->aux;
	} else {
		if (sym->aux)
			return sym->aux;
		if (!sym->ident ||
		    !(sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)))
			return NULL;
	}
	for (p = sym->same_symbol; p; p = p->same_symbol) {
		if (is_static && in_earlier_translation_unit(p))
			break;
		if (valid_prior_val(is_fn, is_static, p->aux))
			return p->aux;
	}
	for (p = sym->ident->symbols; p; p = p->next_id) {
		if (p->namespace != NS_SYMBOL)
			continue;
		if (is_static && in_earlier_translation_unit(p))
			continue;
		if (!same_decl_chain(sym, p))
			continue;
		if (valid_prior_val(is_fn, is_static, p->aux))
			return p->aux;
	}
	return NULL;
}

static LLVMValueRef find_prior_function(struct symbol *sym)
{
	return find_prior_symbol(sym, true);
}

static LLVMValueRef find_prior_global(struct symbol *sym)
{
	return find_prior_symbol(sym, false);
}

static void set_fn_aux(struct symbol *sym, LLVMValueRef fn)
{
	sym->aux = fn;
}

/*
 * Call @set_aux to replace @old_val with @new_val in the aux pointer of all
 * other declarations of the object or function @sym. Skip declarations from
 * earlier translation units if @this_tu_only is set.
 */
static void replace_decl_chain_aux(struct symbol *sym, LLVMValueRef old_val,
				   LLVMValueRef new_val, bool this_tu_only,
				   void (*set_aux)(struct symbol *,
						   LLVMValueRef))
{
	struct symbol *p;

	for (p = sym->same_symbol; p; p = p->same_symbol) {
		if (this_tu_only && in_earlier_translation_unit(p))
			break;
		if (p->aux == old_val)
			set_aux(p, new_val);
	}
	if (!sym->ident)
		return;
	for (p = sym->ident->symbols; p; p = p->next_id) {
		if (p->namespace != NS_SYMBOL)
			continue;
		if (this_tu_only && in_earlier_translation_unit(p))
			continue;
		if (p->aux == old_val && same_decl_chain(sym, p))
			set_aux(p, new_val);
	}
}

static void update_prior_functions(struct symbol *sym, LLVMValueRef old_fn,
				   LLVMValueRef new_fn)
{
	bool is_static = !!(sym->ctype.modifiers & MOD_STATIC);

	sym->aux = new_fn;
	replace_decl_chain_aux(sym, old_fn, new_fn, is_static, set_fn_aux);
	replace_incomplete_enum_fn(old_fn, new_fn);
	if (is_static) {
		/*
		 * @old_fn is not in the list if it was created for a
		 * declaration with external linkage.
		 */
		delete_ptr_list_entry((struct ptr_list **)&static_fn_vals, old_fn, 0);
		add_ptr_list(&static_fn_vals, new_fn);
		delete_ptr_list_entry((struct ptr_list **)&tu_static_fn_vals,
				      old_fn, 0);
		add_ptr_list(&tu_static_fn_vals, new_fn);
	}
}

static void evict_static_llvm_name(LLVMModuleRef module, const char *name)
{
	char local_name[256];
	LLVMValueRef fn, gv;

	fn = LLVMGetNamedFunction(module, name);
	if (fn && (is_static_llvm_fn(fn) ||
		   LLVMGetLinkage(fn) == LLVMInternalLinkage ||
		   LLVMGetLinkage(fn) == LLVMPrivateLinkage)) {
		snprintf(local_name, sizeof(local_name), "%s.static", name);
		LLVMSetValueName(fn, local_name);
	}
	gv = LLVMGetNamedGlobal(module, name);
	if (gv && (LLVMGetLinkage(gv) == LLVMPrivateLinkage ||
		   LLVMGetLinkage(gv) == LLVMInternalLinkage)) {
		snprintf(local_name, sizeof(local_name), "%s.static", name);
		LLVMSetValueName(gv, local_name);
	}
}

/* Make all declarations of @sym forget the LLVM function @old. */
static void clear_prior_static_fn_aux(struct symbol *sym, LLVMValueRef old)
{
	if (sym->aux == old)
		sym->aux = NULL;
	replace_decl_chain_aux(sym, old, NULL, false, set_fn_aux);
}

static int is_prototype(struct symbol *sym);

/*
 * If @sym is the definition of a static function and the LLVM function found
 * for it already has a body that was emitted for an earlier translation unit,
 * make @sym and its other declarations forget that LLVM function such that a
 * new LLVM function is created for @sym.
 */
static void forget_earlier_tu_static_fn(struct symbol *sym)
{
	LLVMValueRef old;

	if (is_prototype(sym) || !sym->ctype.base_type ||
	    sym->ctype.base_type->type != SYM_FN ||
	    !(sym->ctype.modifiers & MOD_STATIC))
		return;
	old = find_prior_function(sym);
	if (old && LLVMCountBasicBlocks(old) > 0 &&
	    (input_stream_tu_gen > 1 ||
	     (input_stream_tu_gen > 0 && !sym->ep &&
	      sym->reuninline_tag_changed))) {
		delete_ptr_list_entry((struct ptr_list **)&tu_static_fn_vals,
				      old, 0);
		clear_prior_static_fn_aux(sym, old);
	}
}

static LLVMValueRef replace_decl_fn(LLVMModuleRef module, struct symbol *sym,
				    LLVMValueRef old_fn, LLVMTypeRef type)
{
	const char *ename = LLVMGetValueName(old_fn);
	char *fname = strdup(ename && ename[0] ? ename : show_ident(sym->ident));
	LLVMLinkage linkage = LLVMGetLinkage(old_fn);
	LLVMValueRef new_fn, repl;

	LLVMSetValueName(old_fn, "");
	new_fn = LLVMAddFunction(module, fname, type);
	free(fname);
	LLVMSetLinkage(new_fn, linkage);
	repl = LLVMTypeOf(new_fn) == LLVMTypeOf(old_fn) ?
	       new_fn : LLVMConstBitCast(new_fn, LLVMTypeOf(old_fn));
	LLVMReplaceAllUsesWith(old_fn, repl);
	LLVMDeleteFunction(old_fn);
	update_prior_functions(sym, old_fn, new_fn);
	return new_fn;
}

static LLVMValueRef get_fn_value(LLVMModuleRef module, struct symbol *sym,
				 LLVMTypeRef type)
{
	const char *name = show_ident(sym->ident);
	bool is_static = !!(sym->ctype.modifiers & MOD_STATIC);
	LLVMValueRef fn;

	if (!(sym->ctype.modifiers & MOD_TOPLEVEL)) {
		struct symbol *def = current_tu_definition(sym);
		struct symbol *p;

		if (def && (def->ctype.modifiers & MOD_TOPLEVEL) &&
		    !(is_static && in_earlier_translation_unit(def)) &&
		    !(!is_static && (def->ctype.modifiers & MOD_STATIC))) {
			sym = def;
		} else {
			for (p = sym->same_symbol; p; p = p->same_symbol) {
				if (is_static && in_earlier_translation_unit(p))
					break;
				if (!is_static && (p->ctype.modifiers & MOD_STATIC))
					continue;
				if (p->ctype.modifiers & MOD_TOPLEVEL) {
					sym = p;
					break;
				}
			}
		}
	}
	if (is_static && input_stream_tu_gen > 0 && !sym->ep &&
	    sym->reuninline_tag_changed)
		forget_earlier_tu_static_fn(sym);
	fn = find_prior_function(sym);
	if (!fn && !is_static) {
		evict_static_llvm_name(module, name);
		fn = LLVMGetNamedFunction(module, name);
	}
	if (!fn) {
		fn = LLVMAddFunction(module, name, type);
		if (is_static) {
			add_ptr_list(&static_fn_vals, fn);
			add_ptr_list(&tu_static_fn_vals, fn);
		}
		if (type_has_incomplete_enum(sym))
			record_incomplete_enum_fn(sym, fn);
		if (sym_fn_has_opaque_struct(sym))
			record_incomplete_enum_entry(&incomplete_opaque_fns,
						     sym, fn);
	} else if (LLVMCountBasicBlocks(fn) == 0 &&
		   LLVMGlobalGetValueType(fn) != type &&
		   ((!type_has_incomplete_enum(sym) &&
		     is_incomplete_enum_fn(fn)) ||
		    (!sym_fn_has_opaque_struct(sym) &&
		     is_incomplete_opaque_fn(fn)))) {
		fn = replace_decl_fn(module, sym, fn, type);
	}
	sym->aux = fn;
	if (is_static) {
		struct symbol *p;

		for (p = sym->same_symbol; p; p = p->same_symbol) {
			if (in_earlier_translation_unit(p))
				break;
			if (!p->aux || is_earlier_tu_static_fn(p->aux))
				p->aux = fn;
		}
	}
	return fn;
}

static bool is_preamble_toplevel(struct symbol *sym)
{
	return in_preamble(sym) && (sym->ctype.modifiers & MOD_TOPLEVEL);
}

/*
 * Return @p instead of @best if @p is a file-scope declaration in the
 * -include preamble with a larger size than @best.
 */
static struct symbol *larger_preamble_decl(struct symbol *best,
					   struct symbol *p)
{
	if (!is_preamble_toplevel(p))
		return best;
	if (!best || p->bit_size > best->bit_size)
		return p;
	return best;
}

/*
 * Return the declaration that carries the initializer of the file-scope
 * static object @sym if that declaration is in the -include preamble. Such
 * definitions are not compiled again for each translation unit, so a later
 * declaration without initializer must not emit a zero-initialized object.
 * If no declaration of @sym in the current translation unit has an
 * initializer and if @sym itself is not a file-scope declaration in the
 * preamble, return the file-scope tentative definition in the preamble
 * with the largest size, e.g. 'static int a[4];' for 'extern int a[];'.
 */
static struct symbol *preamble_static_def(struct symbol *sym)
{
	struct symbol *p, *tentative = NULL;
	bool has_init = false;

	if (!sym->ident || sym->initializer ||
	    !(sym->ctype.modifiers & MOD_STATIC) ||
	    !(sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)))
		return NULL;
	for (p = sym->same_symbol; p; p = p->same_symbol) {
		if (in_earlier_translation_unit(p))
			break;
		if (p->initializer)
			return in_preamble(p) ? p : NULL;
		tentative = larger_preamble_decl(tentative, p);
	}
	for (p = sym->ident->symbols; p; p = p->next_id) {
		if (p == sym || p->namespace != NS_SYMBOL ||
		    in_earlier_translation_unit(p))
			continue;
		if (!same_decl_chain(sym, p))
			continue;
		if (p->initializer) {
			if (in_preamble(p))
				return p;
			has_init = true;
			continue;
		}
		tentative = larger_preamble_decl(tentative, p);
	}
	if (has_init || is_preamble_toplevel(sym))
		return NULL;
	return tentative;
}

static LLVMValueRef expr_to_const_val(LLVMModuleRef module, struct symbol *sym,
				      struct expression *initializer);
static LLVMValueRef output_data(LLVMModuleRef module, struct symbol *sym);
static LLVMValueRef output_data_init(LLVMModuleRef module, struct symbol *sym,
				     bool have_init, LLVMValueRef initial_value);

static LLVMValueRef get_static_cl_global(LLVMModuleRef module,
					 struct symbol *sym)
{
	struct symbol *partner;
	LLVMValueRef g = NULL;

	if (sym->aux)
		return sym->aux;
	expand_symbol(sym);
	partner = tu_static_cl_partner(sym);
	if (partner && partner->aux) {
		LLVMValueRef pg = partner->aux;
		LLVMTypeRef dtype = symbol_type(sym);
		LLVMValueRef init = sym->initializer ?
			expr_to_const_val(module, sym, sym->initializer) :
			LLVMConstNull(dtype);
		LLVMTypeRef etype = init ? LLVMTypeOf(init) : dtype;
		LLVMValueRef pinit = LLVMGetInitializer(pg);

		if (LLVMGlobalGetValueType(pg) == etype &&
		    pinit && init && pinit == init &&
		    !!LLVMIsThreadLocal(pg) == !!(sym->ctype.modifiers & MOD_TLS) &&
		    !!LLVMIsGlobalConstant(pg) == !!(sym->ctype.modifiers & MOD_CONST) &&
		    LLVMGetAlignment(pg) >= max_decl_alignment(sym)) {
			set_global_aux(sym, pg);
			return pg;
		}
		g = output_data_init(module, sym, true, init);
	} else {
		g = output_data(module, sym);
	}
	if (!g) {
		LLVMTypeRef type = symbol_type(sym);

		g = add_llvm_global(module, type, "");
		apply_global_attrs_align(g, sym, max_decl_alignment(sym));
		LLVMSetInitializer(g, LLVMConstNull(type));
	}
	set_global_aux(sym, g);
	return g;
}

static LLVMValueRef get_interned_str_global(LLVMModuleRef module,
					    struct symbol *sym)
{
	LLVMTypeRef stype = symbol_type(sym);
	unsigned int salign = max_decl_alignment(sym);
	LLVMValueRef res;

	res = sym->aux;
	if (!res)
		res = find_interned_str_global(sym, stype, salign);
	if (res) {
		set_global_aux(sym, res);
		return res;
	}
	res = output_data(module, sym);
	if (!res && stype) {
		res = add_llvm_global(module, stype, "");
		apply_global_attrs_align(res, sym, salign);
		LLVMSetGlobalConstant(res, 1);
		LLVMSetInitializer(res, LLVMConstNull(stype));
		record_interned_str_global(sym, stype, salign, res);
		set_global_aux(sym, res);
	}
	return res;
}

static LLVMValueRef get_sym_value(LLVMModuleRef module, struct symbol *sym)
{
	const char *name = show_ident(sym->ident);
	LLVMTypeRef type = symbol_type(sym);
	LLVMValueRef result = NULL;
	struct expression *expr;

	assert(sym->namespace != NS_LABEL);

	expr = sym->initializer;
	if (expr && !sym->ident && sym->string) {
		switch (expr->type) {
		case EXPR_STRING: {
#if LLVM_VERSION_MAJOR <= 14
			LLVMValueRef indices[] = { LLVMConstInt(LLVMInt64TypeInContext(context), 0, 0), LLVMConstInt(LLVMInt64TypeInContext(context), 0, 0) };
#endif
			LLVMValueRef data = get_interned_str_global(module, sym);

#if LLVM_VERSION_MAJOR > 14
			result = data;
#else
			result = LLVMConstGEP(data, indices, ARRAY_SIZE(indices));
#endif
			return result;
		}
		default:
			break;
		}
	}

	if (!sym->ident && (sym->ctype.modifiers & (MOD_STATIC | MOD_TOPLEVEL | MOD_TLS)))
		return get_static_cl_global(module, sym);

	if (LLVMGetTypeKind(type) == LLVMFunctionTypeKind) {
		result = get_fn_value(module, sym, type);
	} else {
		bool is_static = !!(sym->ctype.modifiers & MOD_STATIC);
		bool is_global = !!(sym->ctype.modifiers &
				    (MOD_TOPLEVEL | MOD_EXTERN | MOD_STATIC));

		if (sym->aux)
			return sym->aux;
		if (is_static && !(sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN))) {
			LLVMValueRef res;

			result = add_llvm_global(module, type, name);
			apply_global_attrs(result, sym);
			set_global_aux(sym, result);
			expand_symbol(sym);
			res = output_data(module, sym);
			if (!res)
				res = sym->aux;
			if (!LLVMGetInitializer(res))
				LLVMSetInitializer(res,
					LLVMConstNull(LLVMGlobalGetValueType(res)));
			set_global_aux(sym, res);
			return res;
		}
		result = find_prior_global(sym);
		if (!result && is_global && !is_static) {
			evict_static_llvm_name(module, name);
			result = LLVMGetNamedGlobal(module, name);
		}
		if (result) {
			result = upgrade_prior_global(module, sym, result);
		} else {
			if (is_failed_static_global(sym)) {
				result = symbol_global_initializer_fallback(
					module, sym);
			} else if (is_static &&
				   (sym->initializer ? in_preamble(sym) :
				    !!preamble_static_def(sym))) {
				expand_symbol(sym);
				result = output_data(module, sym);
			}
			if (!result) {
				if (is_unsized_llvm_type(type)) {
					struct symbol *sized =
						sized_decl_in_chain(sym);
					LLVMTypeRef stype =
						sized ? symbol_type(sized) : NULL;

					if (stype && !is_unsized_llvm_type(stype))
						type = stype;
				}
				result = add_llvm_global(module, type, name);
				if (is_static) {
					apply_global_attrs_align(result, sym,
								 max_decl_alignment(sym));
					LLVMSetInitializer(result, LLVMConstNull(type));
				} else if (is_global) {
					unsigned int al = max_decl_alignment(sym);

					apply_global_attrs_align(result, sym,
								 al);
					if (!(sym->ctype.modifiers & MOD_EXTERN) &&
					    sym->initializer)
						LLVMSetInitializer(result,
							LLVMConstNull(type));
				} else {
					LLVMSetLinkage(result, LLVMPrivateLinkage);
					if (sym->ctype.alignment)
						LLVMSetAlignment(result,
								 sym->ctype.alignment);
					LLVMSetInitializer(result, LLVMConstNull(type));
				}
			}
		}
		set_global_aux(sym, result);
		if (type_has_incomplete_enum(sym))
			record_incomplete_enum_global(sym, result);
		if (is_static && (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)))
			propagate_static_global_aux(sym, result);
	}

	return result;
}

static LLVMValueRef llvm_const_int(LLVMTypeRef dtype, unsigned long long val,
				   bool is_signed)
{
	unsigned int width = LLVMGetIntTypeWidth(dtype);

	if (width > 0 && width < 64)
		return LLVMConstInt(dtype, val & ((1ULL << width) - 1), false);
	return LLVMConstInt(dtype, val, is_signed);
}

static LLVMValueRef constant_value_sign(unsigned long long val, LLVMTypeRef dtype,
					  bool is_signed)
{
	LLVMValueRef result;

	switch (LLVMGetTypeKind(dtype)) {
	case LLVMPointerTypeKind:
		if (val != 0) {	 // for example: ... = (void*) 0x123;
			LLVMTypeRef itype = LLVMIntTypeInContext(context, bits_in_pointer);
			result = llvm_const_int(itype, val, true);
			result = LLVMConstIntToPtr(result, dtype);
		} else {
			result = LLVMConstPointerNull(dtype);
		}
		break;
	case LLVMIntegerTypeKind:
		result = llvm_const_int(dtype, val, is_signed);
		break;
	case LLVMArrayTypeKind:
	case LLVMStructTypeKind:
		if (val != 0)
			return NULL;
		result = LLVMConstNull(dtype);
		break;
	default:
		return NULL;
	}
	return result;
}

static LLVMValueRef constant_value(unsigned long long val, LLVMTypeRef dtype)
{
	return constant_value_sign(val, dtype, true);
}

static struct symbol *strip_int_type_nodes(struct symbol *type)
{
	while (type) {
		if (type->type == SYM_NODE || type->type == SYM_RESTRICT) {
			type = type->ctype.base_type;
			continue;
		}
		if (type->type == SYM_ENUM && type->ctype.base_type &&
		    type->ctype.base_type != &incomplete_ctype) {
			type = type->ctype.base_type;
			continue;
		}
		break;
	}
	return type;
}

static unsigned long long extend_const_value(unsigned long long val,
					     struct symbol *ctype)
{
	struct symbol *base = ctype;
	int width;

	while (base && (base->type == SYM_NODE || base->type == SYM_RESTRICT))
		base = base->ctype.base_type;
	if (!base)
		return val;
	width = effective_int_width(base);
	if (width > 0 && width < 64 && width < base->bit_size)
		return (unsigned long long)bits_extend((long long)val, width,
						       is_signed_type(base));
	return val;
}

static LLVMValueRef val_to_value(unsigned long long val, struct symbol *ctype)
{
	LLVMValueRef result;
	LLVMTypeRef dtype;

	assert(ctype);
	dtype = symbol_type(ctype);
	if (LLVMGetTypeKind(dtype) == LLVMFunctionTypeKind)
		dtype = LLVMPointerType(dtype, 0);
	result = constant_value(extend_const_value(val, ctype), dtype);
	if (result)
		return result;
	if (is_aggregate_type(ctype) && ctype->bit_size > 0 &&
	    ctype->bit_size <= 128) {
		unsigned int bytes = bits_to_bytes(ctype->bit_size);
		LLVMTypeRef itype = LLVMIntTypeInContext(context,
						bytes_to_bits(bytes));

		return llvm_const_int(itype, val, true);
	}
	sparse_error(ctype->pos, "no value possible for %s", show_typename(ctype));
	return LLVMGetUndef(dtype);
}

static LLVMValueRef normalize_arg_value(struct function *fn, pseudo_t pseudo,
					LLVMValueRef val);

static LLVMValueRef pseudo_to_value(struct function *fn, struct symbol *ctype, pseudo_t pseudo)
{
	LLVMValueRef result = NULL;

	switch (pseudo->type) {
	case PSEUDO_REG:
		result = pseudo->priv;
		break;
	case PSEUDO_SYM:
		result = get_sym_value(fn->module, pseudo->sym);
		break;
	case PSEUDO_VAL:
		result = val_to_value(pseudo->value, ctype);
		break;
	case PSEUDO_ARG: {
		result = LLVMGetParam(fn->fn, pseudo->nr - 1);
		result = normalize_arg_value(fn, pseudo, result);
		break;
	}
	case PSEUDO_PHI:
		result = pseudo->priv;
		break;
	case PSEUDO_VOID:
		/*
		 * Invalid code (e.g. an argument whose type cannot be
		 * converted to the parameter type) may leave VOID as an
		 * instruction operand. Use undef for it, like for
		 * PSEUDO_UNDEF, instead of returning NULL.
		 */
		if (!ctype || is_void_type(ctype)) {
			/*
			 * The frontend does not reject all uses of a void
			 * expression, e.g. '!f()' with f() returning void.
			 */
			sparse_error(fn->pos, "invalid use of void expression");
			result = LLVMGetUndef(LLVMInt32TypeInContext(context));
			break;
		}
		/* fall through */
	case PSEUDO_UNDEF: {
		LLVMTypeRef dtype = symbol_type(ctype);
		if (LLVMGetTypeKind(dtype) == LLVMFunctionTypeKind)
			dtype = LLVMPointerType(dtype, 0);
		result = LLVMGetUndef(dtype);
		break;
	}
	default:
		assert(0);
	}

	return result;
}

static inline bool is_llvm_int_type(struct symbol *type)
{
	if (!type)
		return false;
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (type && type->type == SYM_ENUM) {
		if (!type->ctype.base_type ||
		    type->ctype.base_type == &incomplete_ctype)
			return true;
		type = type->ctype.base_type;
	}
	if (!type)
		return false;
	return is_int_type(type) || is_restricted_type(type) || is_fouled_type(type);
}

static bool is_bitint_normalized(LLVMValueRef val, int width, bool is_signed)
{
	LLVMValueRef op;
	LLVMTypeRef otype;
	unsigned int obits;

	if (LLVMIsASExtInst(val)) {
		if (!is_signed)
			return false;
		op = LLVMGetOperand(val, 0);
		otype = LLVMTypeOf(op);
		return LLVMGetTypeKind(otype) == LLVMIntegerTypeKind &&
		       LLVMGetIntTypeWidth(otype) <= (unsigned int)width;
	}
	if (LLVMIsAZExtInst(val)) {
		op = LLVMGetOperand(val, 0);
		otype = LLVMTypeOf(op);
		if (LLVMGetTypeKind(otype) != LLVMIntegerTypeKind)
			return false;
		obits = LLVMGetIntTypeWidth(otype);
		return is_signed ? obits < (unsigned int)width
				 : obits <= (unsigned int)width;
	}
	return false;
}

static LLVMValueRef normalize_bitint_builder_sign(LLVMBuilderRef builder,
						  struct symbol *type,
						  LLVMValueRef val,
						  bool is_signed)
{
	struct symbol *base = strip_int_type_nodes(type);
	LLVMTypeRef vtype = LLVMTypeOf(val);
	LLVMTypeRef narrow;
	LLVMValueRef t;
	unsigned int bits;
	int width;

	if (!base || !is_bitint_type(base))
		return val;
	if (LLVMGetTypeKind(vtype) != LLVMIntegerTypeKind)
		return val;
	bits = LLVMGetIntTypeWidth(vtype);
	width = effective_int_width(base);
	if (width <= 0 || (unsigned int)width >= bits)
		return val;
	if (is_bitint_normalized(val, width, is_signed))
		return val;
	narrow = LLVMIntTypeInContext(context, width);
	t = LLVMBuildTrunc(builder, val, narrow, "");
	if (is_signed)
		return LLVMBuildSExt(builder, t, vtype, "");
	return LLVMBuildZExt(builder, t, vtype, "");
}

static LLVMValueRef normalize_bitint_builder(LLVMBuilderRef builder,
					     struct symbol *type,
					     LLVMValueRef val)
{
	struct symbol *base = strip_int_type_nodes(type);

	if (!base || !is_bitint_type(base))
		return val;
	return normalize_bitint_builder_sign(builder, base, val,
					     is_signed_type(base));
}

static LLVMValueRef normalize_bitint_value(struct function *fn,
					   struct symbol *type,
					   LLVMValueRef val)
{
	return normalize_bitint_builder(fn->builder, type, val);
}

static LLVMValueRef normalize_bitint_value_sign(struct function *fn,
						struct symbol *type,
						LLVMValueRef val,
						bool is_signed)
{
	return normalize_bitint_builder_sign(fn->builder, type, val,
					     is_signed);
}


static struct symbol *unwrap_single_agg_ctype(struct symbol *ctype)
{
	int depth = 0;

	while (ctype && depth++ < 64) {
		struct symbol *base = ctype;

		while (base && base->type == SYM_NODE)
			base = base->ctype.base_type;
		if (!base)
			break;
		if (base->type == SYM_STRUCT &&
		    !struct_has_bitfield(base) &&
		    symbol_list_size(base->symbol_list) == 1) {
			ctype = first_ptr_list((struct ptr_list *)base->symbol_list);
			continue;
		}
		if (base->type == SYM_ARRAY && base->ctype.base_type &&
		    base->bit_size > 0 && base->ctype.base_type->bit_size > 0) {
			unsigned int ebits = bits_to_bytes(
				base->ctype.base_type->bit_size);

			if ((unsigned int)base->bit_size ==
			    bytes_to_bits(ebits)) {
				ctype = base->ctype.base_type;
				continue;
			}
		}
		break;
	}
	return ctype;
}

static LLVMValueRef unwrap_single_agg_value(struct function *fn,
					  LLVMValueRef val)
{
	int depth = 0;

	while (val && depth++ < 64) {
		LLVMTypeRef type = LLVMTypeOf(val);
		LLVMTypeKind kind = LLVMGetTypeKind(type);

		if (kind == LLVMStructTypeKind &&
		    !LLVMIsOpaqueStruct(type) &&
		    LLVMCountStructElementTypes(type) == 1) {
			val = LLVMBuildExtractValue(fn->builder, val, 0, "");
			continue;
		}
		if (kind == LLVMArrayTypeKind &&
		    LLVMGetArrayLength(type) == 1) {
			val = LLVMBuildExtractValue(fn->builder, val, 0, "");
			continue;
		}
		break;
	}
	return val;
}

/*
 * Sub-container _BitInt(N) ABI arguments may contain unspecified upper padding
 * bits. Normalize them once on demand in the entry block so every use sees
 * canonical sign- or zero-extended values without emitting dead instructions
 * for unused parameters.
 */
static LLVMValueRef normalize_arg_value(struct function *fn, pseudo_t pseudo,
					LLVMValueRef val)
{
	struct symbol *arg_type = pseudo_src_type(pseudo);
	struct symbol *base = strip_int_type_nodes(arg_type);
	LLVMTypeRef vtype = LLVMTypeOf(val);
	LLVMValueRef res;
	int idx = pseudo->nr - 1;
	int width;

	if (!base || !is_bitint_type(base) ||
	    LLVMGetTypeKind(vtype) != LLVMIntegerTypeKind)
		return val;
	width = effective_int_width(base);
	if (width <= 0 || (unsigned int)width >= LLVMGetIntTypeWidth(vtype))
		return val;
	if (idx >= 0 && idx < MAX_ARGS && fn->norm_args[idx])
		return fn->norm_args[idx];
	if (fn->entry_bb && LLVMGetInsertBlock(fn->builder) != fn->entry_bb) {
		LLVMValueRef term = LLVMGetBasicBlockTerminator(fn->entry_bb);

		if (term) {
			LLVMBuilderRef b = create_builder(fn->module);

			LLVMPositionBuilderBefore(b, term);
			res = normalize_bitint_builder(b, arg_type, val);
			LLVMDisposeBuilder(b);
			if (idx >= 0 && idx < MAX_ARGS)
				fn->norm_args[idx] = res;
			return res;
		}
		return normalize_bitint_value(fn, arg_type, val);
	}
	res = normalize_bitint_value(fn, arg_type, val);
	if (idx >= 0 && idx < MAX_ARGS && fn->entry_bb &&
	    LLVMGetInsertBlock(fn->builder) == fn->entry_bb)
		fn->norm_args[idx] = res;
	return res;
}

static bool is_llvm_fp_type(LLVMTypeRef type)
{
	switch (LLVMGetTypeKind(type)) {
	case LLVMHalfTypeKind:
#if LLVM_VERSION_MAJOR >= 11
	case LLVMBFloatTypeKind:
#endif
	case LLVMFloatTypeKind:
	case LLVMDoubleTypeKind:
	case LLVMX86_FP80TypeKind:
	case LLVMFP128TypeKind:
	case LLVMPPC_FP128TypeKind:
		return true;
	default:
		return false;
	}
}

static inline bool is_llvm_agg_type(LLVMTypeRef type)
{
	LLVMTypeKind kind = LLVMGetTypeKind(type);

	return kind == LLVMStructTypeKind || kind == LLVMArrayTypeKind;
}

static bool is_unsized_llvm_type(LLVMTypeRef type)
{
	LLVMTypeKind kind = LLVMGetTypeKind(type);

	if (kind == LLVMVoidTypeKind || kind == LLVMFunctionTypeKind)
		return true;
	return kind == LLVMStructTypeKind && LLVMIsOpaqueStruct(type);
}

static LLVMValueRef build_entry_alloca(struct function *fn, LLVMTypeRef type,
				       unsigned int align)
{
	LLVMValueRef first = fn->entry_bb ?
			     LLVMGetFirstInstruction(fn->entry_bb) : NULL;
	LLVMBuilderRef b;
	LLVMValueRef slot;

	if (!fn->entry_bb ||
	    (!first && LLVMGetInsertBlock(fn->builder) == fn->entry_bb)) {
		slot = LLVMBuildAlloca(fn->builder, type, "");
		if (align)
			LLVMSetAlignment(slot, align);
		return slot;
	}
	b = create_builder(fn->module);
	if (first)
		LLVMPositionBuilderBefore(b, first);
	else
		LLVMPositionBuilderAtEnd(b, fn->entry_bb);
	slot = LLVMBuildAlloca(b, type, "");
	if (align)
		LLVMSetAlignment(slot, align);
	LLVMDisposeBuilder(b);
	return slot;
}

static LLVMValueRef build_load_typed(LLVMBuilderRef builder, LLVMTypeRef type,
				     LLVMValueRef ptr, const char *name)
{
#if LLVM_VERSION_MAJOR > 14
	return LLVMBuildLoad2(builder, type, ptr, name);
#else
	LLVMValueRef cast = ptr;
	LLVMTypeRef ptype = LLVMPointerType(type, 0);

	if (LLVMTypeOf(ptr) != ptype)
		cast = LLVMBuildBitCast(builder, ptr, ptype, "");
	return LLVMBuildLoad(builder, cast, name);
#endif
}

/*
 * Reinterpret @val as @dtype via a stack slot in @fn->entry_bb when @val and
 * @dtype differ across aggregate or floating-point representations.
 */
static LLVMValueRef alloca_cast_value(struct function *fn, LLVMValueRef val,
				      LLVMTypeRef dtype)
{
	LLVMTypeRef stype = LLVMTypeOf(val);
	LLVMTargetDataRef td;
	unsigned long long src_bytes, dst_bytes, slot_bytes;
	unsigned int src_align, dst_align, align;
	LLVMTypeRef slot_type;
	LLVMValueRef slot, sptr, st, ld;

	if (stype == dtype)
		return val;
	if (is_unsized_llvm_type(stype) || is_unsized_llvm_type(dtype))
		return LLVMGetTypeKind(dtype) == LLVMVoidTypeKind ?
		       val : LLVMGetUndef(dtype);

	td = LLVMGetModuleDataLayout(fn->module);
	src_bytes = LLVMABISizeOfType(td, stype);
	dst_bytes = LLVMABISizeOfType(td, dtype);
	if (dst_bytes == 0)
		return LLVMConstNull(dtype);
	slot_bytes = src_bytes > dst_bytes ? src_bytes : dst_bytes;
	src_align = LLVMABIAlignmentOfType(td, stype);
	dst_align = LLVMABIAlignmentOfType(td, dtype);
	align = src_align > dst_align ? src_align : dst_align;
	if (align < 1)
		align = 1;

	slot_type = LLVMArrayType(LLVMInt8TypeInContext(context),
				  (unsigned int)slot_bytes);
	slot = build_entry_alloca(fn, slot_type, align);
	if (src_bytes < slot_bytes) {
		LLVMValueRef zero;

		zero = LLVMBuildStore(fn->builder, LLVMConstNull(slot_type),
				      slot);
		LLVMSetAlignment(zero, align);
	}
	sptr = slot;
#if LLVM_VERSION_MAJOR <= 14
	{
		LLVMTypeRef sptype = LLVMPointerType(stype, 0);

		if (LLVMTypeOf(sptr) != sptype)
			sptr = LLVMBuildBitCast(fn->builder, sptr, sptype, "");
	}
#endif
	st = LLVMBuildStore(fn->builder, val, sptr);
	LLVMSetAlignment(st, src_align ? src_align : 1);
	ld = build_load_typed(fn->builder, dtype, slot, LLVMGetValueName(val));
	LLVMSetAlignment(ld, dst_align ? dst_align : 1);
	return ld;
}

/*
 * Wrap a scalar (or nested inner) @val into a single-element struct or array
 * @dtype using insertvalue when possible; return NULL if @dtype cannot be
 * constructed by single-element wrapping.
 */
static LLVMValueRef wrap_single_agg_value(struct function *fn,
					  LLVMTypeRef dtype, LLVMValueRef val,
					  struct symbol *src_type)
{
	LLVMTypeKind kind = LLVMGetTypeKind(dtype);
	LLVMTypeRef elem_type, vtype;
	LLVMValueRef inner;

	if (LLVMTypeOf(val) == dtype)
		return val;
	if (kind == LLVMStructTypeKind && !LLVMIsOpaqueStruct(dtype) &&
	    LLVMCountStructElementTypes(dtype) == 1)
		LLVMGetStructElementTypes(dtype, &elem_type);
	else if (kind == LLVMArrayTypeKind && LLVMGetArrayLength(dtype) == 1)
		elem_type = LLVMGetElementType(dtype);
	else
		return NULL;

	if (is_llvm_agg_type(elem_type)) {
		inner = wrap_single_agg_value(fn, elem_type, val, src_type);
		if (!inner)
			return NULL;
		return LLVMBuildInsertValue(fn->builder, LLVMGetUndef(dtype),
					    inner, 0, "");
	}

	vtype = LLVMTypeOf(val);
	if (vtype != elem_type) {
		if (LLVMGetTypeKind(elem_type) == LLVMIntegerTypeKind &&
		    LLVMGetTypeKind(vtype) == LLVMIntegerTypeKind) {
			bool is_signed = LLVMGetIntTypeWidth(vtype) != 1 &&
					 src_type &&
					 !is_aggregate_type(src_type) &&
					 is_signed_type(src_type);

			val = LLVMBuildIntCast2(fn->builder, val, elem_type,
						is_signed,
						LLVMGetValueName(val));
		} else if (LLVMGetTypeKind(elem_type) == LLVMPointerTypeKind &&
			   !is_llvm_agg_type(vtype)) {
			if (LLVMGetTypeKind(vtype) == LLVMIntegerTypeKind)
				val = LLVMBuildIntToPtr(fn->builder, val,
							elem_type,
							LLVMGetValueName(val));
			else if (LLVMGetTypeKind(vtype) == LLVMPointerTypeKind)
				val = LLVMBuildBitCast(fn->builder, val,
						       elem_type,
						       LLVMGetValueName(val));
			else
				val = alloca_cast_value(fn, val, elem_type);
		} else if (!is_llvm_agg_type(vtype)) {
			val = alloca_cast_value(fn, val, elem_type);
		} else {
			return NULL;
		}
	}
	return LLVMBuildInsertValue(fn->builder, LLVMGetUndef(dtype), val, 0,
				    "");
}

/*
 * Convert @val into a value of the integer type @ctype. @src_type is the
 * sparse type of @val or NULL if it is not known, in which case @val is
 * extended according to the signedness of @ctype. Pointers and _Bool
 * values (i1) are always zero-extended.
 */
static LLVMValueRef value_to_ivalue(struct function *fn, struct symbol *ctype,
				    LLVMValueRef val, struct symbol *src_type)
{
	const char *name = LLVMGetValueName(val);
	LLVMTypeRef dtype = ctype ? symbol_type(ctype) : NULL;
	bool is_signed;

	if (!ctype || !is_aggregate_type(ctype)) {
		val = unwrap_single_agg_value(fn, val);
		src_type = unwrap_single_agg_ctype(src_type);
	}
	if (is_llvm_agg_type(LLVMTypeOf(val)) ||
	    is_llvm_fp_type(LLVMTypeOf(val))) {
		LLVMTargetDataRef td = LLVMGetModuleDataLayout(fn->module);
		unsigned long long bytes;
		unsigned int abits, dbits;
		LLVMTypeRef cast_type;

		bytes = LLVMABISizeOfType(td, LLVMTypeOf(val));
		abits = bytes ? bytes_to_bits(bytes) : 0;
		dbits = (dtype &&
			 LLVMGetTypeKind(dtype) == LLVMIntegerTypeKind) ?
			LLVMGetIntTypeWidth(dtype) : 0;

		if (abits && (!dbits || dbits < abits))
			cast_type = LLVMIntTypeInContext(context, abits);
		else if (dtype && LLVMGetTypeKind(dtype) == LLVMIntegerTypeKind)
			cast_type = dtype;
		else
			cast_type = LLVMIntTypeInContext(context,
					abits ? abits : bits_in_int);
		val = alloca_cast_value(fn, val, cast_type);
		src_type = NULL;
	}
	if (LLVMGetTypeKind(LLVMTypeOf(val)) == LLVMPointerTypeKind) {
		LLVMTypeRef itype = LLVMIntTypeInContext(context, bits_in_pointer);
		val = LLVMBuildPtrToInt(fn->builder, val, itype, name);
		src_type = uintptr_ctype;
	}
	if (src_type && !is_aggregate_type(src_type))
		val = normalize_bitint_value(fn, src_type, val);
	if (ctype && is_llvm_int_type(ctype) &&
	    LLVMGetTypeKind(LLVMTypeOf(val)) == LLVMIntegerTypeKind) {
		if (LLVMTypeOf(val) != dtype) {
			if (LLVMGetIntTypeWidth(LLVMTypeOf(val)) == 1)
				is_signed = false;
			else if (src_type && !is_aggregate_type(src_type))
				is_signed = is_signed_type(src_type);
			else
				is_signed = is_signed_type(ctype);
			val = LLVMBuildIntCast2(fn->builder, val, dtype, is_signed,
						name);
		}
		val = normalize_bitint_value(fn, ctype, val);
	}
	return val;
}

static inline bool is_llvm_ptr_type(struct symbol *type)
{
	return is_ptr_type(type) || is_nullptr_type(type);
}

static LLVMValueRef value_to_pvalue(struct function *fn, struct symbol *ctype, LLVMValueRef val)
{
	const char *name = LLVMGetValueName(val);
	LLVMTypeRef dtype = symbol_type(ctype);

	assert(is_llvm_ptr_type(ctype));
	val = unwrap_single_agg_value(fn, val);
	if (LLVMGetTypeKind(dtype) == LLVMFunctionTypeKind)
		dtype = LLVMPointerType(dtype, 0);
	switch (LLVMGetTypeKind(LLVMTypeOf(val))) {
	case LLVMIntegerTypeKind:
		val = LLVMBuildIntToPtr(fn->builder, val, dtype, name);
		break;
	case LLVMPointerTypeKind:
		if (LLVMTypeOf(val) != dtype)
			val = LLVMBuildBitCast(fn->builder, val, dtype, name);
		break;
	default:
		if (LLVMTypeOf(val) != dtype)
			val = alloca_cast_value(fn, val, dtype);
		break;
	}
	return val;
}

static LLVMValueRef adjust_type(struct function *fn, struct symbol *ctype,
				LLVMValueRef val, struct symbol *src_type)
{
	LLVMTypeRef dtype;

	if (!ctype || is_void_type(ctype))
		return val;
	if (is_aggregate_type(ctype)) {
		LLVMValueRef wrapped;

		dtype = symbol_type(ctype);
		if (LLVMTypeOf(val) == dtype)
			return val;
		wrapped = wrap_single_agg_value(fn, dtype, val, src_type);
		if (wrapped)
			return wrapped;
		return alloca_cast_value(fn, val, dtype);
	}
	if (is_llvm_int_type(ctype))
		return value_to_ivalue(fn, ctype, val, src_type);
	if (is_llvm_ptr_type(ctype))
		return value_to_pvalue(fn, ctype, val);
	val = unwrap_single_agg_value(fn, val);
	dtype = symbol_type(ctype);
	if (LLVMGetTypeKind(dtype) == LLVMFunctionTypeKind)
		dtype = LLVMPointerType(dtype, 0);
	if (LLVMTypeOf(val) == dtype)
		return val;
	return alloca_cast_value(fn, val, dtype);
}

static LLVMValueRef get_operand(struct function *fn, struct symbol *ctype,
				pseudo_t pseudo);

static LLVMValueRef pseudo_to_rvalue(struct function *fn, struct symbol *ctype,
				     pseudo_t pseudo)
{
	return get_operand(fn, ctype, pseudo);
}

/*
 * Get the LLVMValue corresponding to the pseudo
 * and force the type corresponding to ctype.
 */
static LLVMValueRef get_operand(struct function *fn, struct symbol *ctype, pseudo_t pseudo)
{
	LLVMValueRef target = pseudo_to_value(fn, ctype, pseudo);
	return adjust_type(fn, ctype, target, pseudo_src_type(pseudo));
}

/*
 * Get the LLVMValue corresponding to the pseudo
 * and force the type corresponding to ctype but
 * map all pointers to intptr_t.
 */
static LLVMValueRef get_ioperand(struct function *fn, struct symbol *ctype, pseudo_t pseudo)
{
	LLVMValueRef target = pseudo_to_value(fn, ctype, pseudo);
	return value_to_ivalue(fn, ctype, target, pseudo_src_type(pseudo));
}

static LLVMValueRef calc_gep(LLVMBuilderRef builder, LLVMValueRef base, LLVMValueRef off)
{
	LLVMTypeRef type = LLVMTypeOf(base);
	unsigned int as = LLVMGetPointerAddressSpace(type);
	LLVMTypeRef bytep = LLVMPointerType(LLVMInt8TypeInContext(context), as);
	LLVMValueRef addr;
	const char *name = LLVMGetValueName(off);

	/* convert base to char* type */
	base = LLVMBuildPointerCast(builder, base, bytep, name);
	/* addr = base + off */
#if LLVM_VERSION_MAJOR > 14
	addr = LLVMBuildInBoundsGEP2(builder, LLVMInt8TypeInContext(context),
				     base, &off, 1, name);
#else
	addr = LLVMBuildInBoundsGEP(builder, base, &off, 1, name);
#endif
	/* convert back to the actual pointer type */
	addr = LLVMBuildPointerCast(builder, addr, type, name);
	return addr;
}

static LLVMRealPredicate translate_fop(int opcode)
{
	static const LLVMRealPredicate trans_tbl[] = {
		[OP_FCMP_ORD]	= LLVMRealORD,
		[OP_FCMP_OEQ]	= LLVMRealOEQ,
		[OP_FCMP_ONE]	= LLVMRealONE,
		[OP_FCMP_OLE]	= LLVMRealOLE,
		[OP_FCMP_OGE]	= LLVMRealOGE,
		[OP_FCMP_OLT]	= LLVMRealOLT,
		[OP_FCMP_OGT]	= LLVMRealOGT,
		[OP_FCMP_UEQ]	= LLVMRealUEQ,
		[OP_FCMP_UNE]	= LLVMRealUNE,
		[OP_FCMP_ULE]	= LLVMRealULE,
		[OP_FCMP_UGE]	= LLVMRealUGE,
		[OP_FCMP_ULT]	= LLVMRealULT,
		[OP_FCMP_UGT]	= LLVMRealUGT,
		[OP_FCMP_UNO]	= LLVMRealUNO,
	};

	return trans_tbl[opcode];
}

static LLVMIntPredicate translate_op(int opcode)
{
	static const LLVMIntPredicate trans_tbl[] = {
		[OP_SET_EQ]	= LLVMIntEQ,
		[OP_SET_NE]	= LLVMIntNE,
		[OP_SET_LE]	= LLVMIntSLE,
		[OP_SET_GE]	= LLVMIntSGE,
		[OP_SET_LT]	= LLVMIntSLT,
		[OP_SET_GT]	= LLVMIntSGT,
		[OP_SET_B]	= LLVMIntULT,
		[OP_SET_A]	= LLVMIntUGT,
		[OP_SET_BE]	= LLVMIntULE,
		[OP_SET_AE]	= LLVMIntUGE,
	};

	return trans_tbl[opcode];
}

static void output_op_binary(struct function *fn, struct instruction *insn)
{
	LLVMValueRef lhs, rhs, target;
	char target_name[64];

	if (insn->opcode >= OP_FADD && insn->opcode <= OP_FDIV) {
		lhs = get_operand(fn, insn->type, insn->src1);
		rhs = get_operand(fn, insn->type, insn->src2);
	} else {
		lhs = get_ioperand(fn, insn->type, insn->src1);
		rhs = get_ioperand(fn, insn->type, insn->src2);
	}

	pseudo_name(insn->target, target_name);

	switch (insn->opcode) {
	/* Binary */
	case OP_ADD:
		target = LLVMBuildAdd(fn->builder, lhs, rhs, target_name);
		break;
	case OP_SUB:
		target = LLVMBuildSub(fn->builder, lhs, rhs, target_name);
		break;
	case OP_MUL:
		target = LLVMBuildMul(fn->builder, lhs, rhs, target_name);
		break;
	case OP_DIVU:
		target = LLVMBuildUDiv(fn->builder, lhs, rhs, target_name);
		break;
	case OP_DIVS:
		assert(!is_float_type(insn->type));
		target = LLVMBuildSDiv(fn->builder, lhs, rhs, target_name);
		break;
	case OP_MODU:
		assert(!is_float_type(insn->type));
		target = LLVMBuildURem(fn->builder, lhs, rhs, target_name);
		break;
	case OP_MODS:
		assert(!is_float_type(insn->type));
		target = LLVMBuildSRem(fn->builder, lhs, rhs, target_name);
		break;
	case OP_SHL:
		assert(!is_float_type(insn->type));
		target = LLVMBuildShl(fn->builder, lhs, rhs, target_name);
		break;
	case OP_LSR:
		assert(!is_float_type(insn->type));
		target = LLVMBuildLShr(fn->builder, lhs, rhs, target_name);
		break;
	case OP_ASR:
		assert(!is_float_type(insn->type));
		target = LLVMBuildAShr(fn->builder, lhs, rhs, target_name);
		break;

	/* floating-point */
	case OP_FADD:
		target = LLVMBuildFAdd(fn->builder, lhs, rhs, target_name);
		break;
	case OP_FSUB:
		target = LLVMBuildFSub(fn->builder, lhs, rhs, target_name);
		break;
	case OP_FMUL:
		target = LLVMBuildFMul(fn->builder, lhs, rhs, target_name);
		break;
	case OP_FDIV:
		target = LLVMBuildFDiv(fn->builder, lhs, rhs, target_name);
		break;
	
	/* Logical */
	case OP_AND:
		assert(!is_float_type(insn->type));
		target = LLVMBuildAnd(fn->builder, lhs, rhs, target_name);
		break;
	case OP_OR:
		assert(!is_float_type(insn->type));
		target = LLVMBuildOr(fn->builder, lhs, rhs, target_name);
		break;
	case OP_XOR:
		assert(!is_float_type(insn->type));
		target = LLVMBuildXor(fn->builder, lhs, rhs, target_name);
		break;
	default:
		assert(0);
		break;
	}

	target = adjust_type(fn, insn->type, target, insn->type);
	target = normalize_bitint_value(fn, insn->type, target);
	insn->target->priv = target;
}

static LLVMValueRef cmp_adjust_operand(struct function *fn,
				       struct symbol *itype,
				       struct symbol *stype, pseudo_t p)
{
	LLVMValueRef val = unwrap_single_agg_value(fn,
				pseudo_to_value(fn, itype, p));
	LLVMTypeRef vtype = LLVMTypeOf(val);

	if (is_llvm_agg_type(vtype) ||
	    (itype && (is_float_type(itype) ? vtype != symbol_type(itype) :
					       is_llvm_fp_type(vtype))))
		return itype ? adjust_type(fn, itype, val, stype) :
			       value_to_ivalue(fn, NULL, val, stype);
	return val;
}

static void output_op_compare(struct function *fn, struct instruction *insn)
{
	struct symbol *itype = insn->itype;
	struct symbol *ltype = unwrap_single_agg_ctype(pseudo_src_type(insn->src1));
	struct symbol *rtype = unwrap_single_agg_ctype(pseudo_src_type(insn->src2));
	LLVMValueRef lhs, rhs, target;
	char target_name[64];

	lhs = cmp_adjust_operand(fn, itype, ltype, insn->src1);
	if (itype && is_llvm_int_type(itype) &&
	    LLVMGetTypeKind(LLVMTypeOf(lhs)) == LLVMIntegerTypeKind &&
	    LLVMGetIntTypeWidth(LLVMTypeOf(lhs)) <
	    LLVMGetIntTypeWidth(symbol_type(itype)))
		lhs = value_to_ivalue(fn, itype, lhs, ltype);
	if (insn->src2->type == PSEUDO_VAL)
		rhs = constant_value(extend_const_value(insn->src2->value,
							itype),
				     LLVMTypeOf(lhs));
	else {
		rhs = cmp_adjust_operand(fn, itype, rtype, insn->src2);
		if (itype && is_llvm_int_type(itype) &&
		    LLVMGetTypeKind(LLVMTypeOf(rhs)) == LLVMIntegerTypeKind &&
		    LLVMGetIntTypeWidth(LLVMTypeOf(rhs)) <
		    LLVMGetIntTypeWidth(symbol_type(itype)))
			rhs = value_to_ivalue(fn, itype, rhs, rtype);
	}
	if (!rhs)
		rhs = LLVMGetUndef(LLVMTypeOf(lhs));

	pseudo_name(insn->target, target_name);

	LLVMTypeRef dst_type = insn_symbol_type(insn);

	switch  (LLVMGetTypeKind(LLVMTypeOf(lhs))) {
	case LLVMPointerTypeKind:
		lhs = value_to_pvalue(fn, &ptr_ctype, lhs);
		rhs = value_to_pvalue(fn, &ptr_ctype, rhs);
		/* fall through */

	case LLVMIntegerTypeKind: {
		LLVMIntPredicate op = translate_op(insn->opcode);
		bool cmp_signed_known = false;
		bool cmp_signed = false;

		switch (op) {
		case LLVMIntSLT:
		case LLVMIntSLE:
		case LLVMIntSGT:
		case LLVMIntSGE:
			cmp_signed_known = true;
			cmp_signed = true;
			break;
		case LLVMIntULT:
		case LLVMIntULE:
		case LLVMIntUGT:
		case LLVMIntUGE:
			cmp_signed_known = true;
			cmp_signed = false;
			break;
		default:
			break;
		}

		if (LLVMGetTypeKind(LLVMTypeOf(lhs)) == LLVMIntegerTypeKind) {
			if (ltype)
				lhs = normalize_bitint_value(fn, ltype, lhs);
			lhs = cmp_signed_known ?
			      normalize_bitint_value_sign(fn, itype, lhs,
							  cmp_signed) :
			      normalize_bitint_value(fn, itype, lhs);
		}
		if (LLVMGetTypeKind(LLVMTypeOf(rhs)) == LLVMPointerTypeKind) {
			LLVMTypeRef ltype_llvm = LLVMTypeOf(lhs);
			rhs = LLVMBuildPtrToInt(fn->builder, rhs, ltype_llvm, "");
		} else if (LLVMGetTypeKind(LLVMTypeOf(rhs)) == LLVMIntegerTypeKind &&
			   LLVMGetTypeKind(LLVMTypeOf(lhs)) == LLVMIntegerTypeKind) {
			if (rtype)
				rhs = normalize_bitint_value(fn, rtype, rhs);
			rhs = cmp_signed_known ?
			      normalize_bitint_value_sign(fn, itype, rhs,
							  cmp_signed) :
			      normalize_bitint_value(fn, itype, rhs);
		}
		if (LLVMGetTypeKind(LLVMTypeOf(lhs)) == LLVMIntegerTypeKind &&
		    LLVMTypeOf(lhs) != LLVMTypeOf(rhs)) {
			unsigned int lw = LLVMGetIntTypeWidth(LLVMTypeOf(lhs));
			unsigned int rw = LLVMGetIntTypeWidth(LLVMTypeOf(rhs));
			unsigned int iw = (itype && is_llvm_int_type(itype)) ?
					  LLVMGetIntTypeWidth(symbol_type(itype)) : 0;

			if (iw && iw >= lw && iw >= rw) {
				lhs = value_to_ivalue(fn, itype, lhs, ltype);
				rhs = value_to_ivalue(fn, itype, rhs, rtype);
			} else if (lw < rw) {
				lhs = LLVMBuildIntCast2(fn->builder, lhs,
							LLVMTypeOf(rhs),
							ltype ? is_signed_type(ltype) :
								(itype && is_signed_type(itype)),
							"");
			} else {
				rhs = LLVMBuildIntCast2(fn->builder, rhs,
							LLVMTypeOf(lhs),
							rtype ? is_signed_type(rtype) :
								(itype && is_signed_type(itype)),
							"");
			}
		}
		target = LLVMBuildICmp(fn->builder, op, lhs, rhs, target_name);
		break;
	}
	case LLVMHalfTypeKind:
	case LLVMFloatTypeKind:
	case LLVMDoubleTypeKind:
	case LLVMX86_FP80TypeKind:
	case LLVMFP128TypeKind:
	case LLVMPPC_FP128TypeKind: {
		LLVMRealPredicate op = translate_fop(insn->opcode);

		if (LLVMTypeOf(rhs) != LLVMTypeOf(lhs))
			rhs = alloca_cast_value(fn, rhs, LLVMTypeOf(lhs));
		target = LLVMBuildFCmp(fn->builder, op, lhs, rhs, target_name);
		break;
	}
	default:
		assert(0);
	}

	target = LLVMBuildZExt(fn->builder, target, dst_type, target_name);

	insn->target->priv = target;
}

static void output_op_ret(struct function *fn, struct instruction *insn)
{
	pseudo_t pseudo = insn->src;
	LLVMTypeRef rtype;

	if (pseudo && pseudo != VOID) {
		LLVMValueRef result = get_operand(fn, insn->type, pseudo);
		LLVMBuildRet(fn->builder, result);
		return;
	}
	/*
	 * A missing or VOID return value in a function that returns a
	 * value (invalid code) must still yield a value of the return
	 * type, otherwise the generated IR does not verify.
	 */
	rtype = LLVMGetReturnType(LLVMGlobalGetValueType(fn->fn));
	if (LLVMGetTypeKind(rtype) != LLVMVoidTypeKind)
		LLVMBuildRet(fn->builder, LLVMGetUndef(rtype));
	else
		LLVMBuildRetVoid(fn->builder);
}

static LLVMValueRef calc_memop_addr(struct function *fn, struct instruction *insn)
{
	LLVMTypeRef int_type, addr_type;
	LLVMValueRef src, off, addr;
	unsigned int as;

	/* int type large enough to hold a pointer */
	int_type = LLVMIntTypeInContext(context, bits_in_pointer);
	off = LLVMConstInt(int_type, insn->offset, 0);

	/* convert src to the effective pointer type */
	src = pseudo_to_value(fn, &ptr_ctype, insn->src);
	if (LLVMGetTypeKind(LLVMTypeOf(src)) != LLVMPointerTypeKind)
		src = value_to_pvalue(fn, &ptr_ctype, src);
	as = LLVMGetPointerAddressSpace(LLVMTypeOf(src));
	addr_type = LLVMPointerType(insn_symbol_type(insn), as);
	src = LLVMBuildPointerCast(fn->builder, src, addr_type, LLVMGetValueName(src));

	/* addr = src + off */
	addr = calc_gep(fn->builder, src, off);
	return addr;
}

/*
 * The alignment of wide integer or aggregate types in the LLVM data layout
 * need not match the alignment used by sparse, e.g. 8 bytes instead of 16
 * bytes for _BitInt(65..128) on x86_64 or reduced-alignment typedef aliases.
 * Use the alignment of the sparse type @ctype for the load or store @insn
 * when the LLVM ABI alignment is stricter.
 */
static unsigned long sym_natural_align(const struct symbol *ctype)
{
	while (ctype && ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;
	if (!ctype)
		return 0;
	return ctype->ctype.alignment > 0 ? ctype->ctype.alignment : 0;
}

static void set_wide_int_alignment(LLVMValueRef val, LLVMTypeRef type,
				   LLVMValueRef addr,
				   const struct instruction *insn)
{
	struct symbol *ctype = insn->type;
	unsigned long align;
	bool wide_int;

	if (!ctype)
		return;
	wide_int = LLVMGetTypeKind(type) == LLVMIntegerTypeKind &&
		   LLVMGetIntTypeWidth(type) > 64;
	align = sym_access_align(ctype);
	if (insn->align && (!align || insn->align < align))
		align = insn->align;
	if (addr && LLVMIsAGlobalVariable(addr)) {
		unsigned int gva = LLVMGetAlignment(addr);

		if (gva && (!align || gva < align))
			align = gva;
	}
	if (!align)
		return;
	while (align > 1 && insn->offset &&
	       ((unsigned long long)insn->offset & (align - 1)))
		align >>= 1;
	if (!wide_int) {
		const char *dl_str = llvm_module ?
			LLVMGetDataLayoutStr(llvm_module) : NULL;

		if (dl_str && dl_str[0]) {
			if (LLVMABIAlignmentOfType(
				    LLVMGetModuleDataLayout(llvm_module),
				    type) <= align)
				return;
		} else {
			unsigned long nat = sym_natural_align(ctype);
			LLVMTypeKind kind = LLVMGetTypeKind(type);
			unsigned long assumed = nat;

			if (kind == LLVMPointerTypeKind ||
			    kind == LLVMDoubleTypeKind ||
			    (kind == LLVMIntegerTypeKind &&
			     LLVMGetIntTypeWidth(type) == 64))
				assumed = 8;
			else if (kind == LLVMFP128TypeKind ||
				 kind == LLVMX86_FP80TypeKind ||
				 (kind == LLVMIntegerTypeKind &&
				  LLVMGetIntTypeWidth(type) > 64))
				assumed = 16;
			if (!assumed || align >= assumed)
				return;
		}
	}
	LLVMSetAlignment(val, align);
}

static void output_op_load(struct function *fn, struct instruction *insn)
{
	LLVMValueRef addr, target;
	char name[MAX_PSEUDO_NAME];

	addr = calc_memop_addr(fn, insn);

	/* perform load */
	pseudo_name(insn->target, name);
#if LLVM_VERSION_MAJOR > 14
	target = LLVMBuildLoad2(fn->builder, insn_symbol_type(insn), addr,
				name);
#else
	target = LLVMBuildLoad(fn->builder, addr, name);
#endif
	set_wide_int_alignment(target, LLVMTypeOf(target), addr, insn);
	target = normalize_bitint_value(fn, insn->type, target);

	insn->target->priv = target;
}

static void output_op_store(struct function *fn, struct instruction *insn)
{
	LLVMValueRef addr, target_in, store;

	addr = calc_memop_addr(fn, insn);

	target_in = pseudo_to_rvalue(fn, insn->type, insn->target);

	/* perform store */
	store = LLVMBuildStore(fn->builder, target_in, addr);
	set_wide_int_alignment(store, LLVMTypeOf(target_in), addr, insn);
}

static LLVMValueRef bool_value(struct function *fn, LLVMValueRef value)
{
	LLVMTypeRef type;

	value = unwrap_single_agg_value(fn, value);
	type = LLVMTypeOf(value);
	if (is_llvm_agg_type(type)) {
		LLVMTargetDataRef td = LLVMGetModuleDataLayout(fn->module);
		unsigned long long bytes = LLVMABISizeOfType(td, type);
		LLVMTypeRef itype;

		if (bytes == 0)
			return LLVMConstInt(LLVMInt1TypeInContext(context),
					    0, 0);
		itype = LLVMIntTypeInContext(context, bytes_to_bits(bytes));
		value = alloca_cast_value(fn, value, itype);
		type = itype;
	}
	if (is_llvm_fp_type(type))
		return LLVMBuildFCmp(fn->builder, LLVMRealUNE, value,
				     LLVMConstNull(type),
				     LLVMGetValueName(value));
	if (type != LLVMInt1TypeInContext(context))
		value = LLVMBuildIsNotNull(fn->builder, value,
					   LLVMGetValueName(value));

	return value;
}

static LLVMValueRef bool_pseudo_value(struct function *fn,
				      struct symbol *fallback, pseudo_t p)
{
	struct symbol *src_type = unwrap_single_agg_ctype(pseudo_src_type(p));
	struct symbol *ctype = src_type ? src_type : fallback;
	LLVMValueRef val = pseudo_to_value(fn, ctype, p);

	val = unwrap_single_agg_value(fn, val);
	if ((src_type && !is_aggregate_type(src_type) &&
	     is_llvm_agg_type(LLVMTypeOf(val))) ||
	    (ctype && is_float_type(ctype) &&
	     LLVMTypeOf(val) != symbol_type(ctype)))
		val = adjust_type(fn, ctype, val, src_type);
	if (ctype)
		val = normalize_bitint_value(fn, ctype, val);
	return bool_value(fn, val);
}

static void output_op_cbr(struct function *fn, struct instruction *br)
{
	LLVMValueRef cond = bool_pseudo_value(fn,
			br->type ? br->type : &int_ctype, br->cond);

	LLVMBuildCondBr(fn->builder, cond,
			br->bb_true->priv,
			br->bb_false->priv);
}

static void output_op_br(struct function *fn, struct instruction *br)
{
	LLVMBuildBr(fn->builder, br->bb_true->priv);
}

static void output_op_sel(struct function *fn, struct instruction *insn)
{
	LLVMValueRef target, src1, src2, src3;
	char name[MAX_PSEUDO_NAME];

	src1 = bool_pseudo_value(fn, &int_ctype, insn->src1);
	src2 = get_operand(fn, insn->type, insn->src2);
	src3 = get_operand(fn, insn->type, insn->src3);

	pseudo_name(insn->target, name);
	target = LLVMBuildSelect(fn->builder, src1, src2, src3, name);

	insn->target->priv = adjust_type(fn, insn->type, target, insn->type);
}

static void extend_int128(unsigned long long *lo, unsigned long long *hi,
			  int width, bool is_signed);

static bool multijmp_is_default(const struct multijmp *jmp)
{
	if (jmp->is_default)
		return true;
	return multijmp_cmp_128(jmp->begin_hi, jmp->begin,
				jmp->end_hi, jmp->end, jmp->is_signed) > 0;
}

static bool multijmp_span(const struct multijmp *jmp, unsigned long long *span)
{
	unsigned long long lo1 = (unsigned long long)jmp->begin;
	unsigned long long lo2 = (unsigned long long)jmp->end;
	unsigned long long hi1 = jmp->begin_hi;
	unsigned long long hi2 = jmp->end_hi;
	unsigned long long dlo, dhi;

	if (multijmp_cmp_128(hi1, jmp->begin, hi2, jmp->end, jmp->is_signed) > 0)
		return false;
	dlo = lo2 - lo1;
	dhi = hi2 - hi1 - (lo2 < lo1 ? 1ULL : 0ULL);
	if (dhi != 0 || dlo >= (1ULL << 16))
		return false;
	*span = dlo + 1;
	return true;
}

static void output_op_switch(struct function *fn, struct instruction *insn)
{
	LLVMValueRef sw_val, target;
	LLVMTypeRef dtype;
	struct basic_block *def = NULL;
	struct multijmp *jmp;
	unsigned long long n_jmp = 0;
	unsigned int width;
	bool too_large = false;

	FOR_EACH_PTR(insn->multijmp_list, jmp) {
		unsigned long long span;

		if (multijmp_is_default(jmp)) {
			def = jmp->target;
			continue;
		}
		if (!multijmp_span(jmp, &span) ||
		    n_jmp > (1ULL << 20) - span) {
			too_large = true;
			continue;
		}
		n_jmp += span;
	} END_FOR_EACH_PTR(jmp);

	sw_val = get_ioperand(fn, insn->type, insn->cond);
	if (too_large) {
		sparse_error(insn->pos, "switch case range too large");
		if (def)
			LLVMBuildBr(fn->builder, def->priv);
		return;
	}

	dtype = LLVMTypeOf(sw_val);
	width = LLVMGetIntTypeWidth(dtype);
	target = LLVMBuildSwitch(fn->builder, sw_val,
				 def ? def->priv : NULL, (unsigned int)n_jmp);

	FOR_EACH_PTR(insn->multijmp_list, jmp) {
		unsigned long long lo = (unsigned long long)jmp->begin;
		unsigned long long hi = jmp->begin_hi;
		unsigned long long span, i;

		if (multijmp_is_default(jmp) || !multijmp_span(jmp, &span))
			continue;
		for (i = 0; i < span; i++) {
			LLVMValueRef Val;

			if (width > 64) {
				unsigned long long clo = lo, chi = hi;
				uint64_t words[2];

				if (insn->type)
					extend_int128(&clo, &chi,
						      effective_int_width(insn->type),
						      is_signed_type(insn->type));
				words[0] = clo;
				words[1] = chi;
				Val = LLVMConstIntOfArbitraryPrecision(dtype, 2,
								       words);
			} else if (insn->type) {
				Val = val_to_value(lo, insn->type);
			} else {
				Val = constant_value_sign(lo, dtype,
							  jmp->is_signed);
			}
			LLVMAddCase(target, Val, jmp->target->priv);
			lo++;
			if (lo == 0)
				hi++;
		}
	} END_FOR_EACH_PTR(jmp);
}

static void output_op_call(struct function *fn, struct instruction *insn)
{
	LLVMValueRef target, func;
	LLVMTypeRef *arg_types = NULL;
	LLVMTypeRef call_type = NULL;
	struct symbol *fntype;
	struct symbol *ctype;
	bool poly;
	int n_arg = 0, i;
	struct pseudo *arg;
	LLVMValueRef *args;
	char name[64];

	n_arg = pseudo_list_size(insn->arguments);
	args = xcalloc(n_arg, sizeof(LLVMValueRef));

	PREPARE_PTR_LIST(insn->fntypes, ctype);
	fntype = ctype;			// first symbol in the list is the function 'true' type
	poly = is_polymorphic_fn(fntype);
	if (poly)
		arg_types = xcalloc(n_arg, sizeof(LLVMTypeRef));

	i = 0;
	FOR_EACH_PTR(insn->arguments, arg) {
		NEXT_PTR_LIST(ctype);	// the remaining ones are the arguments' type
		if (!ctype || is_void_type(ctype)) {
			/* E.g. a void expression passed to a variadic function. */
			sparse_error(insn->pos, "argument %d has void type", i + 1);
			args[i] = LLVMGetUndef(LLVMInt32TypeInContext(context));
		} else {
			args[i] = pseudo_to_rvalue(fn, ctype, arg);
		}
		if (poly)
			arg_types[i] = LLVMTypeOf(args[i]);
		i++;
	} END_FOR_EACH_PTR(arg);
	FINISH_PTR_LIST(ctype);

	if (poly) {
		LLVMTypeRef ret_type = insn->type ? symbol_type(insn->type)
						  : LLVMVoidTypeInContext(context);
		call_type = LLVMFunctionType(ret_type, arg_types, n_arg, 0);
		if (insn->func->type == PSEUDO_SYM) {
			const char *fname = show_ident(insn->func->sym->ident);
			func = LLVMGetNamedFunction(fn->module, fname);
			if (!func)
				func = LLVMAddFunction(fn->module, fname, call_type);
		} else {
			func = get_operand(fn, fntype, insn->func);
		}
#if LLVM_VERSION_MAJOR <= 14
		{
			LLVMTypeRef fptr_type = LLVMPointerType(call_type, 0);
			if (LLVMTypeOf(func) != fptr_type)
				func = LLVMBuildBitCast(fn->builder, func, fptr_type, "");
		}
#endif
	} else {
		func = get_operand(fn, fntype, insn->func);
#if LLVM_VERSION_MAJOR > 14
		call_type = func_full_type(fntype);
#endif
	}

	pseudo_name(insn->target, name);
#if LLVM_VERSION_MAJOR > 14
	if (LLVMGetTypeKind(LLVMGetReturnType(call_type)) == LLVMVoidTypeKind)
		name[0] = '\0';
	target = LLVMBuildCall2(fn->builder, call_type, func, args, n_arg, name);
#else
	if (LLVMGetTypeKind(LLVMGetReturnType(
		LLVMGetElementType(LLVMTypeOf(func)))) == LLVMVoidTypeKind)
		name[0] = '\0';
	(void)call_type;
	target = LLVMBuildCall(fn->builder, func, args, n_arg, name);
#endif
	free(arg_types);
	free(args);

	if (insn->type && !is_void_type(insn->type))
		target = normalize_bitint_value(fn, insn->type, target);
	insn->target->priv = target;
}

static void output_op_phisrc(struct function *fn, struct instruction *insn)
{
	struct symbol *ctype = (insn->phi_node && insn->phi_node->type) ?
			       insn->phi_node->type : insn->type;

	insn->target->priv = get_operand(fn, ctype, insn->src);
}

static void output_op_phi(struct function *fn, struct instruction *insn)
{
	LLVMTypeRef dst_type = insn_symbol_type(insn);

	insn->target->priv = LLVMBuildPhi(fn->builder, dst_type, "");
}

static void output_op_ptrcast(struct function *fn, struct instruction *insn)
{
	LLVMValueRef src, target;
	LLVMTypeRef dtype;
	struct symbol *otype = insn->orig_type;
	LLVMOpcode op;
	char target_name[64];

	src = get_operand(fn, otype, insn->src);
	pseudo_name(insn->target, target_name);

	dtype = symbol_type(insn->type);
	switch (insn->opcode) {
	case OP_SEXT:
		assert(is_llvm_int_type(otype));
		assert(is_llvm_ptr_type(insn->type));
		if (LLVMGetTypeKind(LLVMTypeOf(src)) == LLVMIntegerTypeKind &&
		    LLVMGetIntTypeWidth(LLVMTypeOf(src)) < insn->size) {
			LLVMTypeRef puint = LLVMIntTypeInContext(context,
								 insn->size);
			src = LLVMBuildSExt(fn->builder, src, puint, "");
		}
		op = LLVMIntToPtr;
		break;
	case OP_UTPTR:
	case OP_TRUNC:
		assert(is_llvm_int_type(otype));
		assert(is_llvm_ptr_type(insn->type));
		op = LLVMIntToPtr;
		break;
	case OP_PTRTU:
		assert(is_llvm_ptr_type(otype));
		assert(is_llvm_int_type(insn->type));
		op = LLVMPtrToInt;
		break;
	case OP_PTRCAST:
		assert(is_llvm_ptr_type(otype));
		assert(is_llvm_ptr_type(insn->type));
		op = LLVMBitCast;
		break;
	case OP_ZEXT:
		assert(is_llvm_ptr_type(insn->type));
		if (is_llvm_int_type(otype)) {
			op = LLVMIntToPtr;
		} else {
			assert(is_llvm_ptr_type(otype));
			op = LLVMBitCast;
		}
		break;
	default:
		assert(0);
	}

	target = LLVMBuildCast(fn->builder, op, src, dtype, target_name);
	target = normalize_bitint_value(fn, insn->type, target);
	insn->target->priv = target;
}

static void output_op_cast(struct function *fn, struct instruction *insn, LLVMOpcode op)
{
	LLVMValueRef src, target;
	LLVMTypeRef dtype;
	struct symbol *otype = insn->orig_type;
	char target_name[64];

	if (is_llvm_ptr_type(insn->type))	// cast to void* is OP_CAST ...
		return output_op_ptrcast(fn, insn);

	assert(is_llvm_int_type(insn->type));

	src = get_operand(fn, otype, insn->src);
	pseudo_name(insn->target, target_name);

	dtype = symbol_type(insn->type);
	if (is_llvm_ptr_type(otype)) {
		op = LLVMPtrToInt;
	} else if (is_float_type(otype)) {
		assert(op == LLVMFPToUI || op == LLVMFPToSI);
	} else if (is_llvm_int_type(otype)) {
		unsigned int dst_width = LLVMGetIntTypeWidth(dtype);
		unsigned int src_width = LLVMGetIntTypeWidth(LLVMTypeOf(src));

		if (dst_width < src_width)
			op = LLVMTrunc;
		else if (dst_width == src_width)
			op = LLVMBitCast;
		else if (op != LLVMZExt && op != LLVMSExt)
			op = is_signed_type(otype) ? LLVMSExt : LLVMZExt;
	} else {
		assert(0);
	}

	target = LLVMBuildCast(fn->builder, op, src, dtype, target_name);
	target = normalize_bitint_value(fn, insn->type, target);
	insn->target->priv = target;
}

static LLVMValueRef build_ppc_fp128_cast(struct function *fn, LLVMValueRef src,
					 LLVMTypeRef dtype, const char *name)
{
	LLVMTypeRef stype = LLVMTypeOf(src);
	LLVMTypeRef f64 = LLVMDoubleTypeInContext(context);
	LLVMValueRef zero = LLVMConstReal(f64, 0.0);
	LLVMValueRef hi = LLVMBuildFPTrunc(fn->builder, src, f64, "");
	LLVMValueRef hi_ext = LLVMBuildFPExt(fn->builder, hi, stype, "");
	LLVMValueRef rem = LLVMBuildFSub(fn->builder, src, hi_ext, "");
	LLVMValueRef lo = LLVMBuildFPTrunc(fn->builder, rem, f64, "");
	LLVMValueRef d_hi = LLVMBuildFPExt(fn->builder, hi, dtype, "");
	LLVMValueRef d_lo = LLVMBuildFPExt(fn->builder, lo, dtype, "");
	LLVMValueRef sum = LLVMBuildFAdd(fn->builder, d_hi, d_lo, "");
	LLVMValueRef has_lo = LLVMBuildFCmp(fn->builder, LLVMRealONE,
					    lo, zero, "");
	LLVMValueRef use_sum = has_lo;

	if (LLVMGetTypeKind(stype) == LLVMFP128TypeKind) {
		LLVMValueRef finite_check = LLVMBuildFSub(fn->builder,
							  hi, hi, "");
		LLVMValueRef is_finite = LLVMBuildFCmp(fn->builder, LLVMRealOEQ,
						       finite_check, zero, "");
		use_sum = LLVMBuildAnd(fn->builder, has_lo, is_finite, "");
	}
	return LLVMBuildSelect(fn->builder, use_sum, sum, d_hi, name);
}

static LLVMValueRef build_fp_cast(struct function *fn, LLVMValueRef src,
				  LLVMTypeRef dtype, const char *name)
{
	LLVMTypeRef stype = LLVMTypeOf(src);
	LLVMTypeKind skind, dkind;

	if (stype == dtype)
		return src;
	skind = LLVMGetTypeKind(stype);
	dkind = LLVMGetTypeKind(dtype);
	if ((skind == LLVMPPC_FP128TypeKind && dkind == LLVMFP128TypeKind) ||
	    (skind == LLVMFP128TypeKind && dkind == LLVMPPC_FP128TypeKind))
		return build_ppc_fp128_cast(fn, src, dtype, name);
	return LLVMBuildFPCast(fn->builder, src, dtype, name);
}

static void output_op_fpcast(struct function *fn, struct instruction *insn)
{
	LLVMTypeRef dtype = symbol_type(insn->type);
	LLVMValueRef src, target;
	struct symbol *otype = insn->orig_type;
	char name[64];

	assert(is_float_type(insn->type));

	pseudo_name(insn->target, name);
	src = get_operand(fn, otype, insn->src);
	src = unwrap_single_agg_value(fn, src);
	switch (insn->opcode) {
	case OP_FCVTF:
		target = build_fp_cast(fn, src, dtype, name);
		break;
	case OP_SCVTF:
		target = LLVMBuildSIToFP(fn->builder, src, dtype, name);
		break;
	case OP_UCVTF:
		target = LLVMBuildUIToFP(fn->builder, src, dtype, name);
		break;
	default:
		assert(0);
	}
	insn->target->priv = target;
}

static bool bb_in_ep(struct entrypoint *ep, const struct basic_block *bb)
{
	struct basic_block *cur;

	if (!ep || !bb)
		return false;
	FOR_EACH_PTR(ep->bbs, cur) {
		if (cur == bb)
			return true;
	} END_FOR_EACH_PTR(cur);
	return false;
}

static LLVMBasicBlockRef get_label_bb(struct function *fn,
				      struct basic_block *bb)
{
	struct dead_label *tmp;
	LLVMBasicBlockRef dead;
	LLVMBuilderRef b;
	unsigned int i;

	if (!bb)
		return NULL;
	if (bb_in_ep(fn->ep, bb))
		return bb->priv;
	for (i = 0; i < fn->nr_dead_labels; i++) {
		if (fn->dead_labels[i].bb == bb)
			return fn->dead_labels[i].bbr;
	}

	dead = LLVMAppendBasicBlockInContext(context, fn->fn, "label.dead");
	b = create_builder(fn->module);
	LLVMPositionBuilderAtEnd(b, dead);
	LLVMBuildUnreachable(b);
	LLVMDisposeBuilder(b);

	tmp = realloc(fn->dead_labels,
		      (fn->nr_dead_labels + 1) * sizeof(*tmp));
	if (!tmp)
		die("out of memory allocating dead label block");
	fn->dead_labels = tmp;
	fn->dead_labels[fn->nr_dead_labels].bb = bb;
	fn->dead_labels[fn->nr_dead_labels].bbr = dead;
	fn->nr_dead_labels++;
	return dead;
}

static LLVMValueRef block_address_value(struct function *fn,
					struct basic_block *bb)
{
	LLVMBasicBlockRef bbr = get_label_bb(fn, bb);

	if (bbr)
		return LLVMBlockAddress(fn->fn, bbr);
	return LLVMConstPointerNull(LLVMPointerType(LLVMInt8TypeInContext(context), 0));
}

static void output_op_label(struct function *fn, struct instruction *insn)
{
	insn->target->priv = block_address_value(fn, insn->bb_true);
}

static void output_op_setval(struct function *fn, struct instruction *insn)
{
	struct expression *val = insn->val;
	LLVMValueRef target;

	switch (val->type) {
	case EXPR_LABEL:
		target = block_address_value(fn, val->label_symbol->bb_target);
		break;
	default:
		assert(0);
	}

	insn->target->priv = target;
}

/*
 * Return the floating-point constant @v of type @dtype. LLVMConstReal()
 * takes a double, so pass a finite fp128 value as a hexadecimal string
 * instead: that string represents the host long double exactly and fp128
 * can represent every host long double value.
 */
static LLVMValueRef const_real(LLVMTypeRef dtype, long double v)
{
	char buf[64];

	if (LLVMGetTypeKind(dtype) == LLVMX86_FP80TypeKind) {
		unsigned long long hi, lo, mant;
		unsigned int sexp;
		uint64_t words[2];
		LLVMTypeRef i80 = LLVMIntTypeInContext(context, 80);
		LLVMValueRef bits;

		encode_binary128(v, &hi, &lo);
		encode_x87(hi, lo, &mant, &sexp);
		words[0] = mant;
		words[1] = sexp;
		bits = LLVMConstIntOfArbitraryPrecision(i80, 2, words);
		return LLVMConstBitCast(bits, dtype);
	}
	if (LLVMGetTypeKind(dtype) != LLVMFP128TypeKind || !isfinite(v))
		return LLVMConstReal(dtype, v);
	snprintf(buf, sizeof(buf), "%La", v);
	return LLVMConstRealOfString(dtype, buf);
}

static LLVMValueRef const_real_b128(LLVMTypeRef dtype, unsigned long long hi,
				    unsigned long long lo)
{
	if (LLVMGetTypeKind(dtype) == LLVMFP128TypeKind) {
		uint64_t words[2] = { lo, hi };
		LLVMTypeRef i128 = LLVMIntTypeInContext(context, 128);
		LLVMValueRef bits = LLVMConstIntOfArbitraryPrecision(i128, 2,
								     words);

		return LLVMConstBitCast(bits, dtype);
	}
	return const_real(dtype, decode_binary128_ld(hi, lo));
}

static LLVMValueRef const_real_dd(LLVMModuleRef module, LLVMTypeRef dtype,
				  unsigned long long hi, unsigned long long lo)
{
	if (LLVMGetTypeKind(dtype) == LLVMPPC_FP128TypeKind) {
		double dhi, dlo;
		LLVMValueRef vhi, vlo, res;
		LLVMBuilderRef b;

		memcpy(&dhi, &hi, sizeof(dhi));
		memcpy(&dlo, &lo, sizeof(dlo));
		vhi = LLVMConstReal(dtype, dhi);
		if (!isfinite(dhi) || !(lo & 0x7fffffffffffffffULL))
			return vhi;
		vlo = LLVMConstReal(dtype, dlo);
		b = create_builder(module);
		res = LLVMBuildFAdd(b, vhi, vlo, "");
		LLVMDisposeBuilder(b);
		return res;
	}
	return const_real(dtype, decode_ibm_dd_ld(hi, lo));
}

static void output_op_setfval(struct function *fn, struct instruction *insn)
{
	LLVMTypeRef dtype = symbol_type(insn->type);
	LLVMValueRef target;

	if (insn->fvalue_dd)
		target = const_real_dd(fn->module, dtype, insn->fvalue_b128_hi,
				       insn->fvalue_b128_lo);
	else if (insn->fvalue_b128)
		target = const_real_b128(dtype, insn->fvalue_b128_hi,
					 insn->fvalue_b128_lo);
	else
		target = const_real(dtype, insn->fvalue);
	insn->target->priv = target;
}

static void output_insn(struct function *fn, struct instruction *insn)
{
	fn->pos = insn->pos;
	switch (insn->opcode) {
	case OP_RET:
		output_op_ret(fn, insn);
		break;
	case OP_BR:
		output_op_br(fn, insn);
		break;
	case OP_CBR:
		output_op_cbr(fn, insn);
		break;
	case OP_SYMADDR:
		assert(0);
		break;
	case OP_LABEL:
		output_op_label(fn, insn);
		break;
	case OP_SETVAL:
		output_op_setval(fn, insn);
		break;
	case OP_SETFVAL:
		output_op_setfval(fn, insn);
		break;
	case OP_SWITCH:
		output_op_switch(fn, insn);
		break;
	case OP_COMPUTEDGOTO:
		assert(0);
		break;
	case OP_PHISOURCE:
		output_op_phisrc(fn, insn);
		break;
	case OP_PHI:
		output_op_phi(fn, insn);
		break;
	case OP_LOAD:
		output_op_load(fn, insn);
		break;
	case OP_STORE:
		output_op_store(fn, insn);
		break;
	case OP_INLINED_CALL:
		break;
	case OP_CALL:
		output_op_call(fn, insn);
		break;
	case OP_ZEXT:
		output_op_cast(fn, insn, LLVMZExt);
		break;
	case OP_SEXT:
		output_op_cast(fn, insn, LLVMSExt);
		break;
	case OP_TRUNC:
		output_op_cast(fn, insn, LLVMTrunc);
		break;
	case OP_FCVTU:
		output_op_cast(fn, insn, LLVMFPToUI);
		break;
	case OP_FCVTS:
		output_op_cast(fn, insn, LLVMFPToSI);
		break;
	case OP_UCVTF: case OP_SCVTF:
	case OP_FCVTF:
		output_op_fpcast(fn, insn);
		break;
	case OP_UTPTR:
	case OP_PTRTU:
	case OP_PTRCAST:
		output_op_ptrcast(fn, insn);
		break;
	case OP_BINARY ... OP_BINARY_END:
		output_op_binary(fn, insn);
		break;
	case OP_FPCMP ... OP_BINCMP_END:
		output_op_compare(fn, insn);
		break;
	case OP_SEL:
		output_op_sel(fn, insn);
		break;
	case OP_SLICE:
		assert(0);
		break;
	case OP_NOT:
	case OP_NEG: {
		LLVMValueRef src, target;
		char target_name[64];

		src = get_ioperand(fn, insn->type, insn->src);
		if (LLVMGetTypeKind(LLVMTypeOf(src)) != LLVMIntegerTypeKind)
			src = LLVMGetUndef(LLVMInt32TypeInContext(context));

		pseudo_name(insn->target, target_name);

		if (insn->opcode == OP_NOT)
			target = LLVMBuildNot(fn->builder, src, target_name);
		else
			target = LLVMBuildNeg(fn->builder, src, target_name);

		target = normalize_bitint_value(fn, insn->type, target);
		insn->target->priv = target;
		break;
	}
	case OP_FNEG: {
		LLVMValueRef src, target;
		char target_name[64];

		src = get_operand(fn, insn->type, insn->src);
		pseudo_name(insn->target, target_name);

		if (LLVMGetTypeKind(LLVMTypeOf(src)) != LLVMHalfTypeKind &&
		    LLVMGetTypeKind(LLVMTypeOf(src)) != LLVMFloatTypeKind &&
		    LLVMGetTypeKind(LLVMTypeOf(src)) != LLVMDoubleTypeKind &&
		    LLVMGetTypeKind(LLVMTypeOf(src)) != LLVMX86_FP80TypeKind &&
		    LLVMGetTypeKind(LLVMTypeOf(src)) != LLVMFP128TypeKind &&
		    LLVMGetTypeKind(LLVMTypeOf(src)) != LLVMPPC_FP128TypeKind) {
			LLVMTypeRef dtype = insn->type && is_float_type(insn->type) ?
					    symbol_type(insn->type) :
					    LLVMDoubleTypeInContext(context);
			target = LLVMGetUndef(dtype);
		} else {
			target = LLVMBuildFNeg(fn->builder, src, target_name);
		}

		insn->target->priv = target;
		break;
	}
	case OP_CONTEXT:
		break;
	case OP_RANGE:
		assert(0);
		break;
	case OP_NOP:
		assert(0);
		break;
	case OP_DEATHNOTE:
		break;
	case OP_ASM:
		assert(0);
		break;
	case OP_COPY:
		assert(0);
		break;
	default:
		break;
	}
}

static void output_bb(struct function *fn, struct basic_block *bb)
{
	struct instruction *insn;

	FOR_EACH_PTR(bb->insns, insn) {
		if (!insn->bb)
			continue;

		output_insn(fn, insn);
	}
	END_FOR_EACH_PTR(insn);

	if (!LLVMGetBasicBlockTerminator(bb->priv))
		LLVMBuildUnreachable(fn->builder);
}

static void output_fn(LLVMModuleRef module, struct entrypoint *ep)
{
	struct symbol *sym = ep->name;
	struct symbol *base_type = sym->ctype.base_type;
	struct function function = { .module = module, .ep = ep };
	struct basic_block *bb;
	int nr_args = 0;
	int i;

	function.fn = get_sym_value(module, sym);
	if (LLVMCountBasicBlocks(function.fn) > 0)
		return;
	nr_args = symbol_list_size(base_type->arguments);
	if (LLVMCountBasicBlocks(function.fn) == 0) {
		LLVMTypeRef fntype = symbol_type(sym);

		if (LLVMGlobalGetValueType(function.fn) != fntype) {
			LLVMValueRef old_fn = function.fn;
			LLVMValueRef repl;
			const char *fname = show_ident(sym->ident);

			LLVMSetValueName(old_fn, "");
			function.fn = LLVMAddFunction(module, fname, fntype);
			repl = function.fn;
			if (LLVMTypeOf(old_fn) != LLVMTypeOf(function.fn))
				repl = LLVMConstBitCast(function.fn, LLVMTypeOf(old_fn));
			LLVMReplaceAllUsesWith(old_fn, repl);
			update_prior_functions(sym, old_fn, function.fn);
			LLVMDeleteFunction(old_fn);
		}
	}
	LLVMSetFunctionCallConv(function.fn, LLVMCCallConv);
	LLVMSetLinkage(function.fn, function_linkage(sym));

	function.builder = create_builder(module);

	/* give a name to each argument */
	for (i = 0; i < nr_args && i < (int)LLVMCountParams(function.fn); i++) {
		char name[MAX_PSEUDO_NAME];
		LLVMValueRef arg;

		arg = LLVMGetParam(function.fn, i);
		snprintf(name, sizeof(name), "ARG%d.", i+1);
		LLVMSetValueName(arg, name);
	}

	/* create the BBs */
	FOR_EACH_PTR(ep->bbs, bb) {
		static int nr_bb;
		LLVMBasicBlockRef bbr;
		char bbname[32];

		sprintf(bbname, "L%d", nr_bb++);
		bbr = LLVMAppendBasicBlockInContext(context, function.fn, bbname);

		bb->priv = bbr;
		if (!function.entry_bb)
			function.entry_bb = bbr;
	}
	END_FOR_EACH_PTR(bb);

	FOR_EACH_PTR(ep->bbs, bb) {
		LLVMPositionBuilderAtEnd(function.builder, bb->priv);

		output_bb(&function, bb);
	}
	END_FOR_EACH_PTR(bb);

	FOR_EACH_PTR(ep->bbs, bb) {	// complete the OP_PHIs
		struct instruction *insn;

		FOR_EACH_PTR(bb->insns, insn) {
			pseudo_t phi;

			if (!insn->bb || insn->opcode != OP_PHI)
				continue;

			FOR_EACH_PTR(insn->phi_list, phi) {
				struct instruction *phisrc;
				LLVMBasicBlockRef bref;
				LLVMValueRef vref;

				if (phi == VOID)
					continue;

				phisrc = phi->def;
				bref = phisrc->bb->priv;
				vref = phi->priv;
				LLVMAddIncoming(insn->target->priv, &vref, &bref, 1);
			} END_FOR_EACH_PTR(phi);
		} END_FOR_EACH_PTR(insn);
	} END_FOR_EACH_PTR(bb);

	free(function.dead_labels);
	LLVMDisposeBuilder(function.builder);
}

static LLVMValueRef expr_to_const_val(LLVMModuleRef module, struct symbol *sym,
				      struct expression *initializer);

/*
 * Whether @sym (directly or through by-value members and array elements)
 * contains a struct or union that contains itself. Such invalid types
 * produce self-containing LLVM struct types that LLVM cannot lay out.
 */
static bool type_contains_cycle(struct symbol *sym,
				const struct sym_visit_frame *active)
{
	struct sym_visit_frame frame = { .prev = active };
	struct symbol *member;

	while (sym && (sym->type == SYM_NODE || sym->type == SYM_ARRAY))
		sym = sym->ctype.base_type;
	if (!sym || (sym->type != SYM_STRUCT && sym->type != SYM_UNION))
		return false;
	if (sym_visit_active(active, sym))
		return true;
	frame.sym = sym;
	FOR_EACH_PTR(sym->symbol_list, member) {
		if (type_contains_cycle(member, &frame))
			return true;
	} END_FOR_EACH_PTR(member);
	return false;
}

static bool struct_layout_matches(LLVMModuleRef module, struct symbol *sym,
				  struct symbol *base, LLVMTypeRef dtype)
{
	LLVMTargetDataRef td;
	const char *dl_str;
	struct symbol *member;
	unsigned int i = 0;

	if (sym->packed || base->packed)
		return false;
	if (LLVMGetTypeKind(dtype) != LLVMStructTypeKind ||
	    LLVMIsOpaqueStruct(dtype) || !LLVMTypeIsSized(dtype))
		return false;
	if (LLVMCountStructElementTypes(dtype) !=
	    (unsigned int)symbol_list_size(base->symbol_list))
		return false;
	FOR_EACH_PTR(base->symbol_list, member) {
		if (member->packed)
			return false;
	} END_FOR_EACH_PTR(member);

	/*
	 * Without a data layout, the layout of @dtype cannot be compared
	 * with the layout computed by sparse.
	 */
	dl_str = LLVMGetDataLayoutStr(module);
	if (!dl_str || !dl_str[0])
		return false;
	td = LLVMGetModuleDataLayout(module);
	if (base->ctype.alignment > 0 &&
	    LLVMABIAlignmentOfType(td, dtype) >
	    (unsigned long long)base->ctype.alignment)
		return false;
	if (sym->bit_size >= 0 &&
	    LLVMABISizeOfType(td, dtype) !=
	    (unsigned long long)bits_to_bytes(sym->bit_size))
		return false;
	FOR_EACH_PTR(base->symbol_list, member) {
		if (LLVMStructGetTypeAtIndex(dtype, i) != symbol_type(member) ||
		    LLVMOffsetOfElement(td, dtype, i) !=
		    (unsigned long long)member->offset)
			return false;
		i++;
	} END_FOR_EACH_PTR(member);
	return true;
}

static void update_prior_globals(struct symbol *sym, LLVMValueRef old_gv,
				 LLVMValueRef new_gv)
{
	bool is_static = !!(sym->ctype.modifiers & MOD_STATIC);

	set_global_aux(sym, new_gv);
	replace_decl_chain_aux(sym, old_gv, new_gv, is_static, set_global_aux);
	replace_incomplete_enum_global(sym, old_gv, new_gv);
}

static void apply_global_attrs(LLVMValueRef data, struct symbol *sym)
{
	unsigned int align = decl_effective_alignment(sym);

	LLVMSetLinkage(data, data_linkage(sym));
	LLVMSetGlobalConstant(data, !!(sym->ctype.modifiers & MOD_CONST));
	if (sym->ctype.modifiers & MOD_TLS)
		LLVMSetThreadLocal(data, 1);
	if (align)
		LLVMSetAlignment(data, align);
}

static bool is_byte_array_type(struct symbol *sym, LLVMTypeRef dtype)
{
	struct symbol *base = sym && sym->type == SYM_NODE ?
			      sym->ctype.base_type : sym;

	return base && base->type == SYM_ARRAY &&
	       LLVMGetTypeKind(dtype) == LLVMArrayTypeKind &&
	       LLVMGetElementType(dtype) == LLVMInt8TypeInContext(context);
}

static bool is_array_expr_ctype(const struct expression *expr)
{
	struct symbol *t = expr ? expr->ctype : NULL;

	while (t && t->type == SYM_NODE)
		t = t->ctype.base_type;
	return t && t->type == SYM_ARRAY;
}

static bool extract_const_string(struct expression *expr, const char **out_s,
				 size_t *out_len)
{
	if (!expr)
		return false;
	if (expr->type == EXPR_PREOP && expr->op == '*') {
		if (!is_array_expr_ctype(expr))
			return false;
		expr = expr->unop;
		if (expr && expr->type == EXPR_SYMBOL && expr->symbol)
			expr = expr->symbol->initializer;
	}
	if (!expr || expr->type != EXPR_STRING || !expr->string || expr->wide)
		return false;
	*out_s = expr->string->data;
	*out_len = expr->string->length;
	return true;
}

struct agg_node {
	struct symbol *sym;
	LLVMTypeRef dtype;
	LLVMValueRef leaf;
	char *str_buf;
	struct agg_node **elems;
	unsigned int nr;
	bool is_flex_array;
	bool allow_flex;
};

static struct agg_node *agg_node_new(struct symbol *sym, LLVMTypeRef dtype)
{
	struct agg_node *node = xcalloc(1, sizeof(*node));

	node->sym = sym;
	node->dtype = dtype;
	return node;
}

static void agg_node_free(struct agg_node *node);

static void agg_node_reset(struct agg_node *node)
{
	unsigned int i;

	if (node->elems) {
		for (i = 0; i < node->nr; i++)
			agg_node_free(node->elems[i]);
		free(node->elems);
		node->elems = NULL;
	}
	node->nr = 0;
	free(node->str_buf);
	node->str_buf = NULL;
	node->leaf = NULL;
}

static void agg_node_free(struct agg_node *node)
{
	if (!node)
		return;
	agg_node_reset(node);
	free(node);
}

static void agg_set_byte_string(struct agg_node *node, const char *s, size_t len)
{
	unsigned int arr_len = node->is_flex_array ? (unsigned int)len :
			       LLVMGetArrayLength(node->dtype);
	char *buf = xcalloc(arr_len ? arr_len : 1, 1);
	size_t copy = len < arr_len ? len : arr_len;
	bool flex = node->is_flex_array;

	if (copy)
		memcpy(buf, s, copy);
	agg_node_reset(node);
	node->is_flex_array = flex;
	node->str_buf = buf;
	if (flex)
		node->nr = arr_len;
	node->leaf = const_string(buf, arr_len);
}

static bool agg_flex_grow(struct agg_node *node, unsigned int new_nr)
{
	struct symbol *base = node->sym->type == SYM_NODE ?
			      node->sym->ctype.base_type : node->sym;
	struct symbol *elem_sym = base->ctype.base_type;
	LLVMTypeRef elem_type = symbol_type(elem_sym);
	struct agg_node **elems;
	unsigned int i;

	if (new_nr <= node->nr && !node->str_buf)
		return true;
	if (new_nr > (1U << 24))
		return false;
	if (node->str_buf) {
		unsigned int old_nr = node->nr;
		unsigned int alloc_nr = new_nr > old_nr ? new_nr : old_nr;

		elems = xcalloc(alloc_nr, sizeof(*elems));
		for (i = 0; i < old_nr; i++) {
			unsigned char ch = (unsigned char)node->str_buf[i];

			elems[i] = agg_node_new(elem_sym, elem_type);
			elems[i]->leaf = LLVMConstInt(elem_type, ch, 0);
		}
		for (i = old_nr; i < alloc_nr; i++)
			elems[i] = agg_node_new(elem_sym, elem_type);
		free(node->str_buf);
		node->str_buf = NULL;
		node->leaf = NULL;
		node->elems = elems;
		node->nr = alloc_nr;
		return true;
	}
	elems = realloc(node->elems, new_nr * sizeof(*elems));
	if (!elems)
		return false;
	for (i = node->nr; i < new_nr; i++)
		elems[i] = agg_node_new(elem_sym, elem_type);
	node->elems = elems;
	node->nr = new_nr;
	return true;
}

static bool agg_ensure_index(struct agg_node *node, unsigned int need)
{
	if (need <= node->nr && !node->str_buf)
		return true;
	if (!node->is_flex_array)
		return false;
	return agg_flex_grow(node, need);
}

static bool agg_ensure_range(struct agg_node *node, unsigned int idx,
			     unsigned int cnt)
{
	if (!cnt || cnt > UINT_MAX - idx)
		return false;
	return agg_ensure_index(node, idx + cnt);
}

static bool agg_sym_has_flex_member_depth(struct symbol *sym, int depth)
{
	struct symbol *last = NULL, *m;

	if (!sym || sym->type != SYM_STRUCT || depth > 32)
		return false;
	FOR_EACH_PTR(sym->symbol_list, m) {
		last = m;
	} END_FOR_EACH_PTR(m);
	if (!last)
		return false;
	m = last->type == SYM_NODE ? last->ctype.base_type : last;
	if (!m)
		return false;
	if (last->bit_size <= 0 && m->type == SYM_ARRAY)
		return true;
	if (m->type == SYM_STRUCT)
		return agg_sym_has_flex_member_depth(m, depth + 1);
	return false;
}

static bool agg_sym_has_flex_member(struct symbol *sym)
{
	return agg_sym_has_flex_member_depth(sym, 0);
}

static bool agg_node_ensure_children(LLVMModuleRef module, struct agg_node *node)
{
	struct symbol *base = node->sym->type == SYM_NODE ?
			      node->sym->ctype.base_type : node->sym;
	unsigned int i;

	if (node->elems)
		return true;
	if (!base)
		return false;

	if (base->type == SYM_ARRAY &&
	    LLVMGetTypeKind(node->dtype) == LLVMArrayTypeKind) {
		struct symbol *elem_sym = base->ctype.base_type;
		struct symbol *elem_base = elem_sym && elem_sym->type == SYM_NODE ?
					   elem_sym->ctype.base_type : elem_sym;
		LLVMTypeRef elem_type = symbol_type(elem_sym);
		unsigned long agg_bytes = node->sym->bit_size > 0 ?
					  bits_to_bytes(node->sym->bit_size) : 0;
		unsigned int elem_bytes = elem_sym && elem_sym->bit_size > 0 ?
					  bits_to_bytes(elem_sym->bit_size) : 0;
		unsigned int nr = elem_bytes ? agg_bytes / elem_bytes : 0;

		if (elem_base && elem_base->type == SYM_UNION)
			return false;
		if (node->is_flex_array)
			return true;
		if (!nr)
			return true;
		node->elems = xcalloc(nr, sizeof(*node->elems));
		node->nr = nr;
		for (i = 0; i < nr; i++) {
			node->elems[i] = agg_node_new(elem_sym, elem_type);
			if (node->str_buf)
				node->elems[i]->leaf =
					LLVMConstInt(elem_type,
						     (unsigned char)node->str_buf[i],
						     0);
			else if (node->leaf)
				node->elems[i]->leaf =
					LLVMGetAggregateElement(node->leaf, i);
		}
		free(node->str_buf);
		node->str_buf = NULL;
		node->leaf = NULL;
		return true;
	}

	if (base->type == SYM_STRUCT &&
	    LLVMGetTypeKind(node->dtype) == LLVMStructTypeKind) {
		unsigned int nr = symbol_list_size(base->symbol_list);
		struct symbol *member;

		if (struct_has_bitfield(base) ||
		    !struct_layout_matches(module, node->sym, base, node->dtype))
			return false;
		if (!nr)
			return true;
		node->elems = xcalloc(nr, sizeof(*node->elems));
		node->nr = nr;
		i = 0;
		FOR_EACH_PTR(base->symbol_list, member) {
			struct symbol *mb = member->type == SYM_NODE ?
					    member->ctype.base_type : member;

			node->elems[i] = agg_node_new(member, symbol_type(member));
			if (node->allow_flex && i == nr - 1) {
				node->elems[i]->allow_flex = true;
				if (member->bit_size <= 0 &&
				    mb && mb->type == SYM_ARRAY)
					node->elems[i]->is_flex_array = true;
			}
			if (node->leaf)
				node->elems[i]->leaf =
					LLVMGetAggregateElement(node->leaf, i);
			i++;
		} END_FOR_EACH_PTR(member);
		node->leaf = NULL;
		return true;
	}

	return false;
}

static LLVMValueRef agg_node_to_llvm(struct agg_node *node)
{
	struct symbol *base = node->sym->type == SYM_NODE ?
			      node->sym->ctype.base_type : node->sym;
	LLVMValueRef *vals, res;
	bool custom_layout = false;
	unsigned int i;

	if (node->leaf)
		return node->leaf;
	if (!node->elems || !node->nr)
		return LLVMConstNull(node->dtype);
	vals = xcalloc(node->nr, sizeof(*vals));
	for (i = 0; i < node->nr; i++) {
		vals[i] = agg_node_to_llvm(node->elems[i]);
		if (!vals[i]) {
			free(vals);
			return NULL;
		}
		if (base->type == SYM_ARRAY &&
		    LLVMTypeOf(vals[i]) != LLVMGetElementType(node->dtype)) {
			free(vals);
			return NULL;
		}
		if (base->type == SYM_STRUCT &&
		    LLVMTypeOf(vals[i]) != node->elems[i]->dtype)
			custom_layout = true;
	}
	if (base->type == SYM_ARRAY)
#if LLVM_VERSION_MAJOR > 18
		res = LLVMConstArray2(LLVMGetElementType(node->dtype), vals,
				      node->nr);
#else
		res = LLVMConstArray(LLVMGetElementType(node->dtype), vals,
				     node->nr);
#endif
	else if (custom_layout)
		res = LLVMConstStructInContext(context, vals, node->nr, 0);
	else
		res = LLVMConstNamedStruct(node->dtype, vals, node->nr);
	free(vals);
	return res;
}

static bool agg_same_type(struct symbol *a, struct symbol *b)
{
	if (!a || !b)
		return false;
	while (a->type == SYM_NODE)
		a = a->ctype.base_type;
	while (b->type == SYM_NODE)
		b = b->ctype.base_type;
	if (!a || !b)
		return false;
	if (a == b)
		return true;
	if (a->type != b->type || a->bit_size != b->bit_size)
		return false;
	if (a->type == SYM_ARRAY)
		return agg_same_type(a->ctype.base_type, b->ctype.base_type);
	return false;
}

static bool agg_apply_list(LLVMModuleRef module, struct agg_node *node,
			   struct expression_list *list,
			   unsigned long base_off);

static bool agg_apply_entry(LLVMModuleRef module, struct agg_node *node,
			    struct expression *entry, unsigned long base_off)
{
	struct symbol *base = node->sym->type == SYM_NODE ?
			      node->sym->ctype.base_type : node->sym;
	unsigned long agg_bytes = node->sym->bit_size > 0 ?
				  bits_to_bytes(node->sym->bit_size) : 0;

	if (!base || !entry)
		return false;

	if (entry->type == EXPR_INITIALIZER) {
		unsigned long sub_off = entry->init_base_offset;
		unsigned long sub_bytes = (entry->ctype && entry->ctype->bit_size > 0) ?
					  bits_to_bytes(entry->ctype->bit_size) : 0;

		if (!entry->ctype)
			return agg_apply_list(module, node, entry->expr_list, base_off);
		if (sub_off == base_off && sub_bytes == agg_bytes &&
		    !node->is_flex_array &&
		    agg_same_type(entry->ctype, node->sym)) {
			if (base->type == SYM_STRUCT &&
			    (struct_has_bitfield(base) ||
			     !struct_layout_matches(module, node->sym, base,
						    node->dtype)))
				return false;
			agg_node_reset(node);
			return agg_apply_list(module, node, entry->expr_list,
					      base_off);
		}
		if (base->type == SYM_STRUCT &&
		    LLVMGetTypeKind(node->dtype) == LLVMStructTypeKind &&
		    agg_node_ensure_children(module, node) &&
		    node->nr > 0) {
			struct agg_node *last = node->elems[node->nr - 1];
			struct symbol *lm = last->sym;
			struct symbol *lmb = lm->type == SYM_NODE ?
					     lm->ctype.base_type : lm;
			bool last_has_flex = last->is_flex_array ||
				(last->allow_flex && lmb &&
				 lmb->type == SYM_STRUCT &&
				 agg_sym_has_flex_member(lmb));

			if (last_has_flex) {
				unsigned long fms = base_off + lm->offset;

				if (sub_off >= fms) {
					if (last->is_flex_array &&
					    sub_off == fms && sub_bytes == 0) {
						if (is_array_type(entry->ctype)) {
							agg_node_reset(last);
							last->is_flex_array = true;
						}
						return agg_apply_list(module, last,
								      entry->expr_list,
								      sub_off);
					}
					return agg_apply_entry(module, last,
							       entry, fms);
				}
			}
		}
		if (node->is_flex_array) {
			if (sub_bytes == 0 ||
			    (sub_off == base_off &&
			     is_array_type(entry->ctype) &&
			     !agg_same_type(entry->ctype,
					    base->ctype.base_type))) {
				if (sub_off == base_off &&
				    is_array_type(entry->ctype)) {
					agg_node_reset(node);
					node->is_flex_array = true;
				}
				return agg_apply_list(module, node,
						      entry->expr_list,
						      sub_off);
			}
		} else if (sub_bytes == 0) {
			return ptr_list_empty((struct ptr_list *)entry->expr_list);
		}
		if (sub_off == base_off && sub_bytes == agg_bytes) {
			if (base->type == SYM_STRUCT &&
			    (struct_has_bitfield(base) ||
			     !struct_layout_matches(module, node->sym, base, node->dtype)))
				return false;
			agg_node_reset(node);
			return agg_apply_list(module, node, entry->expr_list, base_off);
		}
		if (!node->is_flex_array &&
		    (sub_off < base_off ||
		     sub_off + sub_bytes > base_off + agg_bytes))
			return false;
		if (!agg_node_ensure_children(module, node))
			return false;

		if (base->type == SYM_ARRAY) {
			struct symbol *elem_sym = base->ctype.base_type;
			unsigned int elem_bytes = elem_sym && elem_sym->bit_size > 0 ?
						  bits_to_bytes(elem_sym->bit_size) : 0;
			unsigned int idx;
			unsigned long es;

			if (!elem_bytes || sub_off < base_off)
				return false;
			idx = (sub_off - base_off) / elem_bytes;
			es = base_off + (unsigned long)idx * elem_bytes;
			if (sub_off + sub_bytes > es + elem_bytes)
				return false;
			if (!agg_ensure_range(node, idx, 1))
				return false;
			return agg_apply_entry(module, node->elems[idx], entry, es);
		}
		if (base->type == SYM_STRUCT) {
			unsigned int i;

			for (i = 0; i < node->nr; i++) {
				struct symbol *m = node->elems[i]->sym;
				struct symbol *mb = m->type == SYM_NODE ?
						    m->ctype.base_type : m;
				unsigned long ms, me;

				if (m->bit_size <= 0)
					continue;
				ms = base_off + m->offset;
				me = ms + bits_to_bytes(m->bit_size);
				if (sub_off >= ms && sub_off + sub_bytes <= me) {
					if (mb && mb->type == SYM_UNION) {
						if (!ptr_list_empty((struct ptr_list *)entry->expr_list))
							return false;
						agg_node_reset(node->elems[i]);
						return true;
					}
					return agg_apply_entry(module, node->elems[i],
							       entry, ms);
				}
			}
		}
		return false;
	}

	if (entry->type != EXPR_POS)
		return false;

	{
		unsigned long off = entry->init_offset;
		unsigned int cnt = entry->init_nr ? entry->init_nr : 1;
		struct expression *val_expr = entry->init_expr;
		const char *str_s;
		size_t str_len;

		if (!val_expr || off < base_off ||
		    (!node->is_flex_array &&
		     !(node->allow_flex && agg_sym_has_flex_member(base)) &&
		     off >= base_off + agg_bytes))
			return false;

		if (base->type == SYM_ARRAY &&
		    LLVMGetTypeKind(node->dtype) == LLVMArrayTypeKind) {
			struct symbol *elem_sym = base->ctype.base_type;
			struct symbol *elem_base = elem_sym && elem_sym->type == SYM_NODE ?
						   elem_sym->ctype.base_type : elem_sym;
			LLVMTypeRef elem_type = symbol_type(elem_sym);
			unsigned int elem_bytes = elem_sym && elem_sym->bit_size > 0 ?
						  bits_to_bytes(elem_sym->bit_size) : 0;
			unsigned long rel = off - base_off;
			unsigned int idx, rem, k;

			if (elem_base && elem_base->type == SYM_UNION)
				return false;
			if (rel == 0 && cnt == 1 &&
			    is_byte_array_type(node->sym, node->dtype) &&
			    extract_const_string(val_expr, &str_s, &str_len)) {
				agg_set_byte_string(node, str_s, str_len);
				return true;
			}
			if (!elem_bytes || !agg_node_ensure_children(module, node))
				return false;
			idx = rel / elem_bytes;
			rem = rel % elem_bytes;
			if (!agg_ensure_range(node, idx, 1))
				return false;

			if (elem_base && (elem_base->type == SYM_STRUCT ||
					  elem_base->type == SYM_ARRAY)) {
				bool targets_elem = !entry->ctype ||
						    agg_same_type(entry->ctype, elem_sym);

				if (rem == 0 && targets_elem &&
				    val_expr->type == EXPR_INITIALIZER) {
					bool whole_elem = !val_expr->ctype ||
							  (!val_expr->init_base_offset &&
							   agg_same_type(val_expr->ctype, elem_sym));

					if (!agg_ensure_range(node, idx, cnt))
						return false;
					if (whole_elem) {
						struct agg_node *tmp;
						LLVMValueRef v = NULL;

						if (elem_base->type == SYM_STRUCT &&
						    (struct_has_bitfield(elem_base) ||
						     !struct_layout_matches(module, elem_sym,
									    elem_base, elem_type)))
							return false;
						tmp = agg_node_new(elem_sym, elem_type);
						if (agg_apply_list(
								module, tmp,
								val_expr->expr_list,
								val_expr->init_base_offset))
							v = agg_node_to_llvm(tmp);
						agg_node_free(tmp);
						if (!v || LLVMTypeOf(v) != elem_type)
							return false;
						for (k = 0; k < cnt; k++) {
							agg_node_reset(node->elems[idx + k]);
							node->elems[idx + k]->leaf = v;
						}
						return true;
					}
					for (k = 0; k < cnt; k++) {
						if (!agg_apply_entry(module,
								     node->elems[idx + k],
								     val_expr, 0))
							return false;
					}
					return true;
				}
				if (rem == 0 && targets_elem &&
				    val_expr->type == EXPR_POS) {
					if (!agg_ensure_range(node, idx, cnt))
						return false;
					for (k = 0; k < cnt; k++) {
						if (!agg_apply_entry(module,
								     node->elems[idx + k],
								     val_expr, 0))
							return false;
					}
					return true;
				}
				if (rem == 0 && targets_elem &&
				    is_byte_array_type(elem_sym, elem_type) &&
				    extract_const_string(val_expr, &str_s, &str_len)) {
					if (!agg_ensure_range(node, idx, cnt))
						return false;
					for (k = 0; k < cnt; k++)
						agg_set_byte_string(node->elems[idx + k],
								    str_s, str_len);
					return true;
				}
				return agg_apply_entry(module, node->elems[idx], entry,
						       base_off + (unsigned long)idx * elem_bytes);
			}

			if (rem != 0 || !agg_ensure_range(node, idx, cnt))
				return false;
			{
				LLVMValueRef v = expr_to_const_val(module, elem_sym, val_expr);

				if (!v || LLVMTypeOf(v) != elem_type)
					return false;
				for (k = 0; k < cnt; k++) {
					agg_node_reset(node->elems[idx + k]);
					node->elems[idx + k]->leaf = v;
				}
				return true;
			}
		}

		if (base->type == SYM_STRUCT &&
		    LLVMGetTypeKind(node->dtype) == LLVMStructTypeKind) {
			unsigned int i;

			if (!agg_node_ensure_children(module, node))
				return false;
			for (i = 0; i < node->nr; i++) {
				struct symbol *m = node->elems[i]->sym;
				struct symbol *mb = m->type == SYM_NODE ?
						    m->ctype.base_type : m;
				LLVMTypeRef mtype = node->elems[i]->dtype;
				unsigned long ms, me;
				bool is_flex_child = node->elems[i]->is_flex_array ||
					(node->elems[i]->allow_flex &&
					 mb && mb->type == SYM_STRUCT &&
					 agg_sym_has_flex_member(mb));

				if (m->bit_size <= 0 && !is_flex_child)
					continue;
				ms = base_off + m->offset;
				if (is_flex_child) {
					if (off < ms)
						continue;
				} else {
					me = ms + bits_to_bytes(m->bit_size);
					if (off < ms || off >= me)
						continue;
				}
				if (mb && mb->type == SYM_UNION)
					return false;
				if (mb && (mb->type == SYM_STRUCT || mb->type == SYM_ARRAY)) {
					struct agg_node *el = node->elems[i];

					if (el->is_flex_array &&
					    off == ms && cnt == 1 &&
					    val_expr->type ==
							EXPR_INITIALIZER) {
						agg_node_reset(el);
						el->is_flex_array = true;
						return agg_apply_list(
							module, el,
							val_expr->expr_list,
							val_expr->init_base_offset);
					}
					if (off == ms && cnt == 1 &&
					    val_expr->type == EXPR_INITIALIZER &&
					    (!val_expr->ctype ||
					     (!val_expr->init_base_offset &&
					      agg_same_type(val_expr->ctype, m)))) {
						if (mb->type == SYM_STRUCT &&
						    (struct_has_bitfield(mb) ||
						     !struct_layout_matches(module, m, mb, mtype)))
							return false;
						agg_node_reset(node->elems[i]);
						return agg_apply_list(module, node->elems[i],
								      val_expr->expr_list, 0);
					}
					if (off == ms && cnt == 1 &&
					    val_expr->type == EXPR_INITIALIZER)
						return agg_apply_entry(module, node->elems[i],
								       val_expr, 0);
					return agg_apply_entry(module, node->elems[i],
							       entry, ms);
				}
				if (off != ms || cnt != 1)
					return false;
				{
					LLVMValueRef v = expr_to_const_val(module, m, val_expr);

					if (!v || LLVMTypeOf(v) != mtype)
						return false;
					node->elems[i]->leaf = v;
					return true;
				}
			}
		}
	}

	return false;
}

static bool agg_apply_list(LLVMModuleRef module, struct agg_node *node,
			   struct expression_list *list,
			   unsigned long base_off)
{
	struct expression *entry;

	FOR_EACH_PTR(list, entry) {
		if (!agg_apply_entry(module, node, entry, base_off))
			return false;
	} END_FOR_EACH_PTR(entry);
	return true;
}

/*
 * Extend the 128-bit value (*@lo, *@hi) from @width bits to 128 bits.
 */
static void extend_int128(unsigned long long *lo, unsigned long long *hi,
			  int width, bool is_signed)
{
	if (width <= 0 || width >= 128)
		return;
	if (width > 64) {
		*hi = bits_extend(*hi, width - 64, is_signed);
		return;
	}
	if (width < 64)
		*lo = bits_extend(*lo, width, is_signed);
	*hi = is_signed && (long long)*lo < 0 ? ~0ULL : 0;
}

/*
 * Return the constant for a cast of the integer constant @expr to the
 * integer type @sym that is wider than 64 bits or NULL if @expr is not such
 * a cast. expand_cast() does not fold casts of negative values to unsigned
 * types wider than 64 bits outside constant expressions.
 */
static bool eval_wide_int_const(struct expression *expr,
				unsigned long long *lo,
				unsigned long long *hi)
{
	struct symbol *src_type;
	unsigned long long inner_lo = 0, inner_hi = 0;

	if (!expr)
		return false;
	switch (expr->type) {
	case EXPR_VALUE: {
		int width;

		src_type = strip_int_type_nodes(expr->ctype);
		if (!src_type || !is_int_type(src_type))
			return false;
		inner_lo = expr->value;
		width = effective_int_width(src_type);
		if (width > 64) {
			inner_hi = expr->value_hi;
			if (expr->value_neg && !inner_hi &&
			    (long long)inner_lo < 0)
				inner_hi = ~0ULL;
		}
		extend_int128(&inner_lo, &inner_hi, width,
			      is_signed_type(src_type));
		*lo = inner_lo;
		*hi = inner_hi;
		return true;
	}
	case EXPR_CAST:
	case EXPR_IMPLIED_CAST:
	case EXPR_FORCE_CAST: {
		struct symbol *dst_type = strip_int_type_nodes(expr->cast_type ?: expr->ctype);

		if (!dst_type || dst_type->type == SYM_PTR || !is_int_type(dst_type))
			return false;
		if (!eval_wide_int_const(expr->cast_expression, &inner_lo,
					 &inner_hi))
			return false;
		if (is_bool_underlying_type(dst_type)) {
			*lo = (inner_lo || inner_hi) ? 1 : 0;
			*hi = 0;
			return true;
		}
		extend_int128(&inner_lo, &inner_hi,
			      effective_int_width(dst_type),
			      is_signed_type(dst_type));
		*lo = inner_lo;
		*hi = inner_hi;
		return true;
	}
	default:
		return false;
	}
}

static LLVMValueRef wide_int_cast_const(struct symbol *sym, LLVMTypeRef dtype,
					struct expression *expr)
{
	struct symbol *dst_type = strip_int_type_nodes(sym);
	unsigned long long lo = 0, hi = 0;
	uint64_t words[2];

	if (!dst_type || dst_type->type == SYM_PTR)
		return NULL;
	if (!eval_wide_int_const(expr->cast_expression, &lo, &hi))
		return NULL;
	if (is_bool_underlying_type(dst_type)) {
		lo = (lo || hi) ? 1 : 0;
		hi = 0;
	} else {
		extend_int128(&lo, &hi, effective_int_width(dst_type),
			      is_signed_type(dst_type));
	}
	if (LLVMGetIntTypeWidth(dtype) <= 64)
		return constant_value(extend_const_value(lo, sym), dtype);
	words[0] = lo;
	words[1] = hi;
	return LLVMConstIntOfArbitraryPrecision(dtype, 2, words);
}

static bool resolve_const_ptr_addr(struct expression *expr,
				   struct expression **sym_out,
				   long long *off_out, int depth)
{
	if (!expr || depth > 64)
		return false;
	while (expr) {
		if (expr->type == EXPR_CAST ||
		    expr->type == EXPR_IMPLIED_CAST ||
		    expr->type == EXPR_FORCE_CAST) {
			struct symbol *ct = expr->cast_type ?: expr->ctype;

			if (!ct || !is_ptr_type(ct))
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
	if (expr->type == EXPR_SYMBOL) {
		*sym_out = expr;
		*off_out = 0;
		return true;
	}
	if (expr->type == EXPR_BINOP && (expr->op == '+' || expr->op == '-')) {
		long long sub_off = 0;

		if (expr->right && expr->right->type == EXPR_VALUE &&
		    resolve_const_ptr_addr(expr->left, sym_out, &sub_off,
					   depth + 1)) {
			unsigned long long u = (unsigned long long)sub_off;
			unsigned long long r = expr->right->value;

			*off_out = (long long)(expr->op == '+' ? u + r : u - r);
			return true;
		}
		if (expr->op == '+' &&
		    expr->left && expr->left->type == EXPR_VALUE &&
		    resolve_const_ptr_addr(expr->right, sym_out, &sub_off,
					   depth + 1)) {
			*off_out = (long long)((unsigned long long)sub_off +
					       expr->left->value);
			return true;
		}
	}
	return false;
}

static LLVMValueRef fold_const_initializer(LLVMModuleRef module,
					   struct symbol *sym,
					   struct expression *initializer)
{
	struct expression folded = *initializer;
	LLVMTypeRef dtype = symbol_type(sym);
	LLVMTypeKind kind = LLVMGetTypeKind(dtype);

	expand_constexpr_initializer(&folded);
	if ((folded.type == EXPR_VALUE &&
	     (kind == LLVMIntegerTypeKind || kind == LLVMPointerTypeKind)) ||
	    (folded.type == EXPR_FVALUE && is_llvm_fp_type(dtype)))
		return expr_to_const_val(module, sym, &folded);
	if (kind == LLVMPointerTypeKind) {
		struct expression *sym_expr = NULL;
		long long off = 0;

		if (resolve_const_ptr_addr(&folded, &sym_expr, &off, 0)) {
			LLVMValueRef base = expr_to_const_val(module, sym,
							      sym_expr);

			if (!base || !off)
				return base;
			{
				LLVMTypeRef i8 = LLVMInt8TypeInContext(context);
				unsigned int as = LLVMGetPointerAddressSpace(
							LLVMTypeOf(base));
				LLVMTypeRef bytep = LLVMPointerType(i8, as);
				LLVMTypeRef idx_ty = LLVMIntTypeInContext(
							context, bits_in_pointer);
				LLVMValueRef idx = LLVMConstInt(idx_ty,
						(unsigned long long)off, 1);
				LLVMValueRef gep;

				if (LLVMTypeOf(base) != bytep)
					base = LLVMConstBitCast(base, bytep);
#if LLVM_VERSION_MAJOR > 23
				gep = LLVMConstPtrAdd(base, idx, 0);
#elif LLVM_VERSION_MAJOR > 14
				gep = LLVMConstGEP2(i8, base, &idx, 1);
#else
				gep = LLVMConstGEP(base, &idx, 1);
#endif
				if (LLVMTypeOf(gep) != dtype)
					gep = LLVMConstBitCast(gep, dtype);
				return gep;
			}
		}
	}
	warning(initializer->pos, "can't initialize type: %s",
		show_typename(sym));
	return NULL;
}

static LLVMValueRef expr_to_const_val(LLVMModuleRef module, struct symbol *sym,
				      struct expression *initializer)
{
	LLVMTypeRef dtype = symbol_type(sym);

	if (!initializer)
		return LLVMConstNull(dtype);

	switch (initializer->type) {
	case EXPR_VALUE:
		if (LLVMGetTypeKind(dtype) == LLVMIntegerTypeKind &&
		    is_bool_underlying_type(sym))
			return constant_value((initializer->value ||
					       initializer->value_hi) ? 1 : 0,
					      dtype);
		if (LLVMGetTypeKind(dtype) == LLVMIntegerTypeKind &&
		    LLVMGetIntTypeWidth(dtype) > 64) {
			unsigned long long lo = initializer->value, hi = 0;
			struct symbol *ctype = strip_int_type_nodes(initializer->ctype);
			int width = ctype ? effective_int_width(ctype) :
				    effective_int_width(sym);
			bool is_signed = ctype ? is_signed_type(ctype) :
					 is_signed_type(sym);
			uint64_t words[2];

			if (width > 64) {
				hi = initializer->value_hi;
				if (initializer->value_neg && !hi &&
				    (long long)lo < 0)
					hi = ~0ULL;
			}
			extend_int128(&lo, &hi, width, is_signed);
			extend_int128(&lo, &hi, effective_int_width(sym),
				      is_signed_type(sym));
			words[0] = lo;
			words[1] = hi;
			return LLVMConstIntOfArbitraryPrecision(dtype, 2, words);
		}
		return constant_value(extend_const_value(initializer->value, sym),
				      dtype);
	case EXPR_IMPLIED_CAST:
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
		if (LLVMGetTypeKind(dtype) == LLVMIntegerTypeKind) {
			LLVMValueRef res = wide_int_cast_const(sym, dtype,
							       initializer);

			if (res)
				return res;
		}
		return fold_const_initializer(module, sym, initializer);
	case EXPR_BINOP:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return fold_const_initializer(module, sym, initializer);
	case EXPR_FVALUE:
		if (!is_llvm_fp_type(dtype)) {
			warning(initializer->pos, "can't initialize type: %s", show_typename(sym));
			return NULL;
		}
		if (initializer->fvalue_dd)
			return const_real_dd(module, dtype,
					     initializer->fvalue_b128_hi,
					     initializer->fvalue_b128_lo);
		if (initializer->fvalue_b128)
			return const_real_b128(dtype,
					       initializer->fvalue_b128_hi,
					       initializer->fvalue_b128_lo);
		return const_real(dtype, initializer->fvalue);
	case EXPR_SYMBOL: {
		struct symbol *isym = initializer->symbol;
		LLVMTypeRef itype = symbol_type(isym);
		LLVMValueRef res;

		if (!isym->ident) {
			if (isym->string)
				res = get_interned_str_global(module, isym);
			else
				res = get_static_cl_global(module, isym);
		} else if (LLVMGetTypeKind(itype) == LLVMFunctionTypeKind) {
			res = get_fn_value(module, isym, itype);
		} else if (isym->aux) {
			res = isym->aux;
		} else if ((isym->ctype.modifiers & MOD_STATIC) &&
			   !(isym->ctype.modifiers &
			     (MOD_TOPLEVEL | MOD_EXTERN))) {
			res = get_sym_value(module, isym);
		} else {
			res = find_prior_global(isym);
			if (!res) {
				if (is_failed_static_global(isym))
					res = symbol_global_initializer_fallback(
						module, isym);
				else
					res = output_data(module, isym);
				if (!res && is_failed_static_global(isym))
					res = symbol_global_initializer_fallback(
						module, isym);
			}
		}
		if (res && LLVMGetTypeKind(dtype) == LLVMPointerTypeKind &&
		    LLVMGetTypeKind(LLVMTypeOf(res)) == LLVMPointerTypeKind &&
		    LLVMTypeOf(res) != dtype)
			res = LLVMConstBitCast(res, dtype);
		return res;
	}
	case EXPR_PREOP:
		if (initializer->op == '*' && initializer->unop &&
		    initializer->unop->type == EXPR_SYMBOL &&
		    initializer->unop->symbol &&
		    initializer->unop->symbol->initializer &&
		    initializer->unop->symbol->initializer->type == EXPR_STRING &&
		    !initializer->unop->symbol->initializer->wide) {
			struct expression *se = initializer->unop->symbol->initializer;

			if (is_array_expr_ctype(initializer) &&
			    LLVMGetTypeKind(dtype) == LLVMArrayTypeKind &&
			    LLVMGetElementType(dtype) == LLVMInt8TypeInContext(context))
				return expr_to_const_val(module, sym, se);
			if (!is_array_expr_ctype(initializer) &&
			    LLVMGetTypeKind(dtype) == LLVMIntegerTypeKind &&
			    se->string && se->string->length > 0) {
				long long ch = (char_ctype.ctype.modifiers & MOD_UNSIGNED) ?
					(unsigned char)se->string->data[0] :
					(signed char)se->string->data[0];
				return LLVMConstInt(dtype, (unsigned long long)ch, 0);
			}
		}
		return fold_const_initializer(module, sym, initializer);
	case EXPR_STRING: {
		const char *s = initializer->string->data;
		size_t len = initializer->string->length;

		if (LLVMGetTypeKind(dtype) == LLVMArrayTypeKind) {
			unsigned int arr_len = LLVMGetArrayLength(dtype);
			if (initializer->wide ||
			    LLVMGetElementType(dtype) != LLVMInt8TypeInContext(context)) {
				warning(initializer->pos, "can't initialize type: %s",
					show_typename(sym));
				return NULL;
			}
			if (arr_len != len) {
				char *buf = xcalloc(arr_len ? arr_len : 1, 1);
				size_t copy = len < arr_len ? len : arr_len;
				LLVMValueRef res;

				if (copy)
					memcpy(buf, s, copy);
				res = const_string(buf, arr_len);
				free(buf);
				return res;
			}
		}
		return const_string(s, len);
	}
	case EXPR_INITIALIZER: {
		struct symbol *base = sym->type == SYM_NODE ? sym->ctype.base_type : sym;

		if (ptr_list_empty((struct ptr_list *)initializer->expr_list))
			return LLVMConstNull(dtype);
		if (base && !type_contains_cycle(base, NULL) &&
		    ((base->type == SYM_STRUCT &&
		      LLVMGetTypeKind(dtype) == LLVMStructTypeKind) ||
		     (base->type == SYM_ARRAY &&
		      LLVMGetTypeKind(dtype) == LLVMArrayTypeKind))) {
			struct agg_node *root = agg_node_new(sym, dtype);
			LLVMValueRef res = NULL;

			root->allow_flex = true;
			if (agg_apply_list(module, root,
					   initializer->expr_list, 0))
				res = agg_node_to_llvm(root);
			agg_node_free(root);
			if (res)
				return res;
		}
		warning(initializer->pos, "can't initialize type: %s", show_typename(sym));
		return NULL;
	}
	default:
		warning(initializer->pos, "can't initialize type: %s", show_typename(sym));
		return NULL;
	}
}

static LLVMValueRef upgrade_prior_global(LLVMModuleRef module,
					 struct symbol *sym,
					 LLVMValueRef existing)
{
	struct symbol *base;
	LLVMTypeRef dtype;
	unsigned int prev_align, max_align;

	if (!existing || !sym->ident || sym->initializer)
		return existing;
	if (!(sym->ctype.modifiers & MOD_EXTERN))
		return existing;
	if (!sym->examined)
		examine_symbol_type(sym);
	base = sym->type == SYM_NODE ? sym->ctype.base_type : sym;
	if (base && base->type == SYM_FN)
		return existing;
	prev_align = LLVMGetAlignment(existing);
	max_align = max_decl_alignment(sym);
	if (prev_align > max_align && !decl_has_reduced_alignment(sym))
		max_align = prev_align;
	dtype = symbol_type(sym);
	if (sym->bit_size > 0 && base && base->type == SYM_ARRAY &&
	    LLVMGetInitializer(existing) &&
	    LLVMIsNull(LLVMGetInitializer(existing)) &&
	    LLVMGetTypeKind(LLVMGlobalGetValueType(existing)) == LLVMArrayTypeKind &&
	    LLVMGetArrayLength(LLVMGlobalGetValueType(existing)) == 0 &&
	    LLVMGlobalGetValueType(existing) != dtype) {
		const char *name = show_ident(sym->ident);
		LLVMLinkage linkage = LLVMGetLinkage(existing);
		bool was_const = LLVMIsGlobalConstant(existing);
		bool was_tls = LLVMIsThreadLocal(existing);
		LLVMValueRef data, repl;

		LLVMSetValueName(existing, "");
		data = add_llvm_global(module, dtype, name);
		apply_global_attrs_align(data, sym, max_align);
		if (was_const)
			LLVMSetGlobalConstant(data, 1);
		if (was_tls)
			LLVMSetThreadLocal(data, 1);
		LLVMSetLinkage(data, linkage);
		LLVMSetInitializer(data, LLVMConstNull(dtype));
		repl = LLVMTypeOf(existing) == LLVMTypeOf(data) ?
		       data : LLVMConstBitCast(data, LLVMTypeOf(existing));
		LLVMReplaceAllUsesWith(existing, repl);
		LLVMDeleteGlobal(existing);
		update_prior_globals(sym, existing, data);
		set_global_aux(sym, data);
		return data;
	}
	if (sym->ctype.modifiers & MOD_CONST)
		LLVMSetGlobalConstant(existing, 1);
	if (sym->ctype.modifiers & MOD_TLS)
		LLVMSetThreadLocal(existing, 1);
	if (max_align && max_align != prev_align)
		LLVMSetAlignment(existing, max_align);
	set_global_aux(sym, existing);
	return existing;
}

static LLVMValueRef output_data_init(LLVMModuleRef module, struct symbol *sym,
				     bool have_init, LLVMValueRef initial_value)
{
	struct expression *initializer = sym->initializer;
	struct symbol *base = sym->type == SYM_NODE ? sym->ctype.base_type : sym;
	LLVMTypeRef dtype = symbol_type(sym);
	LLVMValueRef existing = find_prior_global(sym);
	LLVMValueRef data = NULL;
	const char *name = sym->ident ? show_ident(sym->ident) : "";
	int dtype_bits = sym->bit_size;
	unsigned int prev_align = 0;
	unsigned int max_align = max_decl_alignment(sym);
	bool precreated = false;
	bool reused = false;
	struct symbol *def = preamble_static_def(sym);

	if (def) {
		expand_symbol(def);
		data = output_data(module, def);
		if (data) {
			set_global_aux(sym, data);
			propagate_static_global_aux(sym, data);
			return data;
		}
	}
	if (!existing && !(sym->ctype.modifiers & MOD_STATIC) && *name) {
		evict_static_llvm_name(module, name);
		existing = LLVMGetNamedGlobal(module, name);
	}
	if (existing) {
		prev_align = LLVMGetAlignment(existing);
		if (prev_align > max_align)
			max_align = prev_align;
	}

	if ((sym->ctype.modifiers & MOD_EXTERN) && !initializer) {
		if (existing)
			return upgrade_prior_global(module, sym, existing);
		if (!(sym->ctype.modifiers & MOD_STATIC)) {
			data = add_llvm_global(module, dtype, name);
			apply_global_attrs_align(data, sym, max_align);
			sym->aux = data;
			if (type_has_incomplete_enum(sym))
				record_incomplete_enum_global(sym, data);
			return data;
		}
	}

	if (!initializer && base && base->type == SYM_ARRAY && sym->bit_size <= 0) {
		struct symbol *p;
		bool is_static = !!(sym->ctype.modifiers & MOD_STATIC);

		for (p = sym->same_symbol; p; p = p->same_symbol) {
			if (is_static && in_earlier_translation_unit(p))
				break;
			if (p->bit_size > 0) {
				dtype = symbol_type(p);
				dtype_bits = p->bit_size;
				break;
			}
		}
		if (dtype_bits <= 0 && sym->ident) {
			for (p = sym->ident->symbols; p; p = p->next_id) {
				if (p->namespace != NS_SYMBOL ||
				    in_earlier_translation_unit(p))
					continue;
				if (!same_decl_chain(sym, p))
					continue;
				if (p->bit_size > 0) {
					dtype = symbol_type(p);
					dtype_bits = p->bit_size;
					break;
				}
			}
		}
	}

	if (!initializer && existing && LLVMGetInitializer(existing)) {
		LLVMTypeRef etype = LLVMGlobalGetValueType(existing);

		if (!(dtype_bits > 0 && etype != dtype &&
		      LLVMIsNull(LLVMGetInitializer(existing)))) {
			if (max_align > prev_align)
				LLVMSetAlignment(existing, max_align);
			set_global_aux(sym, existing);
			propagate_static_global_aux(sym, existing);
			return existing;
		}
	}

	if (!initializer && existing && sym->bit_size <= 0 &&
	    LLVMGetTypeKind(LLVMGlobalGetValueType(existing)) == LLVMArrayTypeKind &&
	    LLVMGetArrayLength(LLVMGlobalGetValueType(existing)) > 0) {
		LLVMTypeRef etype = LLVMGlobalGetValueType(existing);

		apply_global_attrs_align(existing, sym, max_align);
		LLVMSetInitializer(existing, LLVMConstNull(etype));
		set_global_aux(sym, existing);
		propagate_static_global_aux(sym, existing);
		return existing;
	}

	if (!have_init && base &&
	    ((base->type == SYM_STRUCT &&
	      LLVMGetTypeKind(dtype) == LLVMStructTypeKind) ||
	     (base->type == SYM_ARRAY && dtype_bits > 0 &&
	      LLVMGetTypeKind(dtype) == LLVMArrayTypeKind))) {
		if (existing && LLVMGlobalGetValueType(existing) == dtype) {
			data = existing;
			reused = true;
		} else if (!existing) {
			data = add_llvm_global(module, dtype, name);
		}
		if (data) {
			apply_global_attrs_align(data, sym, max_align);
			set_global_aux(sym, data);
			precreated = true;
		}
	}

	if (!have_init)
		initial_value = initializer ?
			expr_to_const_val(module, sym, initializer) :
			LLVMConstNull(dtype);
	if (!initial_value) {
		if (precreated) {
			if (reused) {
				if (!LLVMGetInitializer(data) &&
				    !(sym->ctype.modifiers & MOD_EXTERN))
					LLVMSetInitializer(data, LLVMConstNull(dtype));
				return data;
			}
			if (!LLVMGetFirstUse(data) &&
			    (sym->ctype.modifiers & MOD_STATIC)) {
				LLVMDeleteGlobal(data);
				replace_incomplete_enum_global(NULL, data, NULL);
				sym->aux = NULL;
				return NULL;
			}
			LLVMSetInitializer(data, LLVMConstNull(dtype));
			propagate_static_global_aux(sym, data);
			return data;
		}
		if (dtype && dtype_bits > 0 &&
		    !(sym->ctype.modifiers & MOD_EXTERN)) {
			if (existing &&
			    LLVMGlobalGetValueType(existing) == dtype) {
				data = existing;
				apply_global_attrs_align(data, sym, max_align);
				if (!LLVMGetInitializer(data))
					LLVMSetInitializer(data,
							   LLVMConstNull(dtype));
				set_global_aux(sym, data);
				propagate_static_global_aux(sym, data);
				return data;
			}
			if (existing &&
			    (!LLVMGetInitializer(existing) ||
			     LLVMIsNull(LLVMGetInitializer(existing)))) {
				const char *ename = LLVMGetValueName(existing);
				char *gname = xstrdup(ename && ename[0] ? ename :
						      show_ident(sym->ident));
				LLVMValueRef repl;

				data = add_llvm_global(module, dtype, "");
				LLVMSetLinkage(data, data_linkage(sym));
				apply_global_attrs_align(data, sym, max_align);
				LLVMSetInitializer(data, LLVMConstNull(dtype));
				repl = LLVMTypeOf(data) == LLVMTypeOf(existing) ?
				       data :
				       LLVMConstBitCast(data,
							LLVMTypeOf(existing));
				LLVMReplaceAllUsesWith(existing, repl);
				LLVMDeleteGlobal(existing);
				if (gname && gname[0])
					LLVMSetValueName(data, gname);
				update_prior_globals(sym, existing, data);
				propagate_static_global_aux(sym, data);
				return data;
			}
			if (!existing && !(sym->ctype.modifiers & MOD_STATIC)) {
				data = add_llvm_global(module, dtype, name);
				apply_global_attrs_align(data, sym, max_align);
				LLVMSetInitializer(data, LLVMConstNull(dtype));
				set_global_aux(sym, data);
				propagate_static_global_aux(sym, data);
				return data;
			}
		}
		return NULL;
	}

	{
		LLVMTypeRef vtype = LLVMTypeOf(initial_value);
		LLVMValueRef old = precreated ? data : existing;

		if (old && LLVMGlobalGetValueType(old) == vtype) {
			data = old;
			if (!precreated)
				apply_global_attrs_align(data, sym, max_align);
		} else if (old) {
			LLVMValueRef repl;

			LLVMSetValueName(old, "");
			data = add_llvm_global(module, vtype, name);
			apply_global_attrs_align(data, sym, max_align);
			LLVMSetInitializer(data, initial_value);
			repl = LLVMTypeOf(old) == LLVMTypeOf(data) ?
			       data : LLVMConstBitCast(data, LLVMTypeOf(old));
			LLVMReplaceAllUsesWith(old, repl);
			LLVMDeleteGlobal(old);
			update_prior_globals(sym, old, data);
			initial_value = NULL;
		} else {
			data = add_llvm_global(module, vtype, name);
			apply_global_attrs_align(data, sym, max_align);
		}
	}
	if (!sym->ident && sym->string && initial_value) {
		LLVMTypeRef str_type = LLVMGlobalGetValueType(data);
		LLVMValueRef interned;

		interned = find_interned_str_global(sym, str_type, max_align);
		if (interned) {
			LLVMDeleteGlobal(data);
			set_global_aux(sym, interned);
			return interned;
		}
		LLVMSetGlobalConstant(data, 1);
		record_interned_str_global(sym, str_type, max_align, data);
		set_global_aux(sym, data);
	}
	if (sym->ident && (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC))) {
		set_global_aux(sym, data);
		propagate_static_global_aux(sym, data);
	}

	if (initial_value)
		LLVMSetInitializer(data, initial_value);
	if (data && type_has_incomplete_enum(sym))
		record_incomplete_enum_global(sym, data);
	return data;
}

static LLVMValueRef output_data(LLVMModuleRef module, struct symbol *sym)
{
	LLVMValueRef data;

	if (is_failed_static_global(sym))
		return symbol_global_initializer_fallback(module, sym);
	data = output_data_init(module, sym, false, NULL);
	if (!data && sym->ident && (sym->ctype.modifiers & MOD_STATIC) &&
	    !(sym->ctype.modifiers & MOD_EXTERN) && sym->initializer)
		add_symbol(&failed_static_globals, sym);
	return data;
}

static int is_prototype(struct symbol *sym)
{
	if (sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	return sym && sym->type == SYM_FN && !sym->stmt;
}

static void reset_preamble_static_globals(void)
{
	struct symbol *sym;

	FOR_EACH_PTR(global_scope->symbols, sym) {
		struct symbol *base;

		if (!sym || !in_preamble(sym) || !sym->aux)
			continue;
		if (!(sym->ctype.modifiers & MOD_STATIC))
			continue;
		base = sym->type == SYM_NODE ? sym->ctype.base_type : sym;
		if (base && base->type == SYM_FN)
			continue;
		sym->aux = NULL;
	} END_FOR_EACH_PTR(sym);
	FOR_EACH_PTR(preamble_local_statics, sym) {
		sym->aux = NULL;
	} END_FOR_EACH_PTR(sym);
	free_ptr_list(&preamble_local_statics);
	free_ptr_list(&tu_static_fn_vals);
}

static void upgrade_scope_extern_globals(LLVMModuleRef module,
					 struct scope *scope)
{
	struct symbol *sym;

	if (!scope)
		return;
	FOR_EACH_PTR(scope->symbols, sym) {
		struct symbol *base;
		LLVMValueRef existing;

		if (!sym || sym->namespace != NS_SYMBOL || !sym->ident)
			continue;
		if (in_preamble(sym) || in_earlier_translation_unit(sym))
			continue;
		if (sym->enum_member || (sym->ctype.modifiers & MOD_USERTYPE))
			continue;
		if (!(sym->ctype.modifiers & MOD_EXTERN) || sym->initializer)
			continue;
		base = sym->type == SYM_NODE ? sym->ctype.base_type : sym;
		if (base && base->type == SYM_FN)
			continue;
		existing = find_prior_global(sym);
		if (!existing && !(sym->ctype.modifiers & MOD_STATIC)) {
			LLVMValueRef gv = LLVMGetNamedGlobal(module,
						show_ident(sym->ident));
			if (gv && LLVMGetLinkage(gv) != LLVMPrivateLinkage)
				existing = gv;
		}
		if (existing)
			upgrade_prior_global(module, sym, existing);
	} END_FOR_EACH_PTR(sym);
}

/*
 * Forget the pseudos of the local symbols and arguments of @sym created by
 * an earlier linearization such that the function body can be linearized
 * again.
 */
static void reset_local_pseudos(struct symbol *sym)
{
	pseudo_t pseudo;

	if (!sym->ep)
		return;
	FOR_EACH_PTR(sym->ep->accesses, pseudo) {
		struct symbol *s = pseudo->sym;

		if (!s)
			continue;
		if (s->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC | MOD_EXTERN | MOD_TLS))
			continue;
		if (s->pseudo == pseudo)
			s->pseudo = NULL;
		s->initialized = 0;
		if (s->type == SYM_NODE)
			s->aux = NULL;
	} END_FOR_EACH_PTR(pseudo);
}

/*
 * Static functions defined in the -include preamble have internal linkage
 * in each translation unit, but they are only compiled once, together with
 * the preamble. Emit the body of such functions that are referenced by the
 * current translation unit but that have not yet been defined in it, e.g.
 * because they are only called recursively from an inlined function body
 * or because the copy emitted for an earlier translation unit must not be
 * used by the current translation unit.
 */
static void emit_preamble_static_fns(LLVMModuleRef module)
{
	bool again;

	do {
		struct symbol *sym;

		again = false;
		FOR_EACH_PTR(global_scope->symbols, sym) {
			struct symbol *base;
			struct entrypoint *ep;
			LLVMValueRef fn;

			if (!sym || !in_preamble(sym) ||
			    !(sym->ctype.modifiers & MOD_STATIC))
				continue;
			base = sym->ctype.base_type;
			if (!base || base->type != SYM_FN ||
			    (!base->stmt && !base->inline_stmt))
				continue;
			fn = find_prior_function(sym);
			if (!fn || LLVMCountBasicBlocks(fn) > 0 ||
			    !LLVMGetFirstUse(fn))
				continue;
			start_symbol_expansion();
			if (base->inline_stmt) {
				reuninline_preamble_symbol(sym);
				expand_symbol(sym);
			} else {
				reset_local_pseudos(sym);
			}
			ep = linearize_symbol(sym);
			if (!ep || defer_preamble_static_fn(ep))
				continue;
			output_fn(module, ep);
			again = true;
		} END_FOR_EACH_PTR(sym);
	} while (again);
}

static int compile(LLVMModuleRef module, struct symbol_list *list)
{
	struct symbol *sym;

	FOR_EACH_PTR(list, sym) {
		forget_earlier_tu_static_fn(sym);
	} END_FOR_EACH_PTR(sym);

	upgrade_scope_extern_globals(module, global_scope);
	if (file_scope != global_scope)
		upgrade_scope_extern_globals(module, file_scope);

	FOR_EACH_PTR(list, sym) {
		struct entrypoint *ep;
		struct symbol *tail = last_ptr_list((struct ptr_list *)list);

		start_symbol_expansion();
		expand_symbol(sym);
		if (last_ptr_list((struct ptr_list *)list) != tail) {
			struct symbol *s;
			bool after = false;

			FOR_EACH_PTR(list, s) {
				if (!after) {
					if (s == tail)
						after = true;
					continue;
				}
				forget_earlier_tu_static_fn(s);
			} END_FOR_EACH_PTR(s);
		}

		if (is_prototype(sym) || is_inline_only_in_current_tu(sym)) {
			// this will do the LLVMAddFunction() we want
			get_sym_value(module, sym);
			continue;
		}

		ep = linearize_symbol(sym);
		if (ep && defer_preamble_static_fn(ep))
			get_sym_value(module, sym);
		else if (ep)
			output_fn(module, ep);
		else
			output_data(module, sym);
	}
	END_FOR_EACH_PTR(sym);

	emit_preamble_static_fns(module);
	return 0;
}

#ifndef LLVM_DEFAULT_TARGET_TRIPLE
#define LLVM_DEFAULT_TARGET_TRIPLE LLVM_HOSTTRIPLE
#endif

#define X86_LINUX_LAYOUT \
	"e-p:32:32:32-i1:8:8-i8:8:8-i16:16:16-i32:32:32-" \
	"i64:32:64-i128:128-f32:32:32-f64:32:64-" \
	"v64:64:64-v128:128:128-a0:0:64-f80:32:32-n8:16:32-S128"

#define X86_X32_LINUX_LAYOUT \
	"e-m:e-p:32:32-p270:32:32-p271:32:32-p272:64:64-" \
	"i64:64-i128:128-f80:128-n8:16:32:64-S128"

#define X86_64_LINUX_LAYOUT \
	"e-p:64:64:64-i1:8:8-i8:8:8-i16:16:16-i32:32:32-" \
	"i64:64:64-i128:128-f32:32:32-f64:64:64-" \
	"v64:64:64-v128:128:128-a0:0:64-s0:64:64-f80:128:128-" \
	"n8:16:32:64-S128"

static void format_sparse_datalayout(char *buf, size_t len)
{
	int fp64_align = (max_fp_alignment > 0 && max_fp_alignment < 8) ?
			 max_fp_alignment * 8 : 64;
	const char *f80_spec = "";

	if (bits_in_longdouble == 96 && max_fp_alignment == 4)
		f80_spec = "-f80:32:32";
	else if (bits_in_longdouble == 128 && max_fp_alignment >= 16)
		f80_spec = "-f80:128:128";
	snprintf(buf, len,
		 "%c-m:e-p:%d:%d-i64:%d:64-i128:%d-f64:%d:64%s-f128:%d",
		 arch_big_endian ? 'E' : 'e',
		 bits_in_pointer, pointer_alignment * 8,
		 max_int_alignment * 8,
		 int128_alignment * 8,
		 fp64_align,
		 f80_spec,
		 float128_alignment * 8);
}

static void set_target(LLVMModuleRef module)
{
	char target[] = LLVM_DEFAULT_TARGET_TRIPLE;
	const char *arch, *vendor, *os, *env, *layout = NULL;
	bool has_triple = true;
	bool is_linux = false;
	char layout_buf[256];
	char triple[256];

	if (arch_os == OS_LINUX) {
		arch = NULL;
		vendor = "unknown";
		os = "linux";
		env = "gnu";
		is_linux = true;
	} else {
		arch = strtok(target, "-");
		vendor = strtok(NULL, "-");
		os = strtok(NULL, "-");
		env = strtok(NULL, "-");

		if (!vendor || !os) {
			format_sparse_datalayout(layout_buf, sizeof(layout_buf));
			LLVMSetDataLayout(module, layout_buf);
			return;
		}
		if (!env)
			env = "unknown";
		is_linux = (arch_os == OS_NATIVE && !strcmp(os, "linux"));
	}

	switch (arch_target->mach) {
	case MACH_I386:
		arch = "i386";
		if (!arch_big_endian && is_linux &&
		    bits_in_pointer == 32 && max_int_alignment == 4)
			layout = X86_LINUX_LAYOUT;
		break;
	case MACH_X86_64:
		switch (arch_m64) {
		case ARCH_LP32:
			arch = "i386";
			if (!arch_big_endian && is_linux &&
			    bits_in_pointer == 32 && max_int_alignment == 4)
				layout = X86_LINUX_LAYOUT;
			break;
		case ARCH_X32:
			arch = "x86_64";
			if (!arch_big_endian && is_linux &&
			    bits_in_pointer == 32 && max_int_alignment == 8) {
				env = "gnux32";
				layout = X86_X32_LINUX_LAYOUT;
			}
			break;
		default:
			arch = "x86_64";
			if (!arch_big_endian && is_linux &&
			    bits_in_pointer == 64 && max_int_alignment == 8)
				layout = X86_64_LINUX_LAYOUT;
			break;
		}
		break;
	case MACH_PPC32:
		arch = arch_big_endian ? "powerpc" : "powerpcle";
		if (is_linux && bits_in_pointer == 32 && max_int_alignment == 4)
			layout = arch_big_endian ?
				"E-m:e-p:32:32-i64:32:64-i128:32-n32" :
				"e-m:e-p:32:32-i64:32:64-i128:32-n32";
		break;
	case MACH_PPC64:
		arch = arch_big_endian ? "powerpc64" : "powerpc64le";
		if (is_linux && bits_in_pointer == 64 && max_int_alignment == 8)
			layout = arch_big_endian ?
				"E-m:e-i64:64-i128:128-n32:64-S128" :
				"e-m:e-i64:64-i128:128-n32:64-S128";
		break;
	case MACH_ARM:
		arch = arch_big_endian ? "armv7eb" : "armv7";
		if (is_linux && bits_in_pointer == 32 && max_int_alignment == 4)
			layout = arch_big_endian ?
				"E-m:e-p:32:32-i64:32:64-i128:32-v128:64:128-a:0:32-n32-S64" :
				"e-m:e-p:32:32-i64:32:64-i128:32-v128:64:128-a:0:32-n32-S64";
		break;
	case MACH_ARM64:
		arch = arch_big_endian ? "aarch64_be" : "aarch64";
		if (is_linux && bits_in_pointer == 64 && max_int_alignment == 8)
			layout = arch_big_endian ?
				"E-m:e-i8:8:32-i16:16:32-i64:64-i128:128-n32:64-S128" :
				"e-m:e-i8:8:32-i16:16:32-i64:64-i128:128-n32:64-S128";
		break;
	case MACH_S390X:
		arch = "s390x";
		if (is_linux && arch_big_endian &&
		    bits_in_pointer == 64 && max_int_alignment == 8)
			layout = "E-m:e-i1:8:16-i8:8:16-i64:64-i128:64-f128:64-v128:64-a:8:16-n32:64";
		break;
	case MACH_SPARC64:
		arch = "sparc64";
		if (is_linux && arch_big_endian &&
		    bits_in_pointer == 64 && max_int_alignment == 8)
			layout = "E-m:e-i64:64-i128:128-n32:64-S128";
		break;
	case MACH_RISCV32:
		arch = "riscv32";
		if (is_linux && !arch_big_endian &&
		    bits_in_pointer == 32 && max_int_alignment == 4)
			layout = "e-m:e-p:32:32-i64:32:64-i128:32-n32-S128";
		break;
	case MACH_RISCV64:
		arch = "riscv64";
		if (is_linux && !arch_big_endian &&
		    bits_in_pointer == 64 && max_int_alignment == 8)
			layout = "e-m:e-p:64:64-i64:64-i128:128-n32:64-S128";
		break;
	case MACH_UNKNOWN:
	default:
		has_triple = false;
		break;
	}

	if (!layout) {
		format_sparse_datalayout(layout_buf, sizeof(layout_buf));
		layout = layout_buf;
		has_triple = false;
	}

	if (has_triple) {
		snprintf(triple, sizeof(triple), "%s-%s-%s-%s",
			 arch, vendor, os, env);
		LLVMSetTarget(module, triple);
	}
	LLVMSetDataLayout(module, layout);
}

static void reexamine_completed_enum_sym_rec(struct symbol *sym, int depth)
{
	struct symbol *cur = sym;

	while (cur && depth++ < 32) {
		if (cur->type == SYM_NODE || cur->type == SYM_ARRAY ||
		    cur->type == SYM_RESTRICT || cur->type == SYM_FN) {
			cur->examined = 0;
			cur->bit_size = -1;
			if ((cur->type == SYM_NODE || cur->type == SYM_ARRAY) &&
			    !cur->has_aligned && !cur->has_alignas &&
			    !cur->packed && !cur->typedef_alignment)
				cur->ctype.alignment = 0;
			if (cur->type == SYM_FN) {
				struct symbol *arg;

				FOR_EACH_PTR(cur->arguments, arg) {
					reexamine_completed_enum_sym_rec(arg,
									 depth);
				} END_FOR_EACH_PTR(arg);
			}
			cur = cur->ctype.base_type;
			continue;
		}
		break;
	}
	if (sym)
		examine_symbol_type(sym);
}

static void complete_incomplete_enum_decls(LLVMModuleRef module,
					   bool tu_boundary)
{
	struct incomplete_enum_entry *e;

	for (e = incomplete_enum_globals; e; e = e->next) {
		struct symbol *sym = e->sym;
		LLVMValueRef old = e->val, init;
		LLVMTypeRef dtype, old_type;
		unsigned int prev_align, new_align;

		if (!sym || !old)
			continue;
		if (type_has_incomplete_enum(sym)) {
			if (tu_boundary && (sym->ctype.modifiers & MOD_STATIC))
				e->detached = true;
			continue;
		}
		reexamine_completed_enum_sym_rec(sym, 0);
		dtype = symbol_type(sym);
		if (!dtype)
			continue;
		prev_align = LLVMGetAlignment(old);
		new_align = max_decl_alignment(sym);
		if (prev_align > new_align)
			new_align = prev_align;
		old_type = LLVMGlobalGetValueType(old);
		if (old_type == dtype) {
			if (new_align > prev_align)
				LLVMSetAlignment(old, new_align);
			e->val = NULL;
			continue;
		}
		init = LLVMGetInitializer(old);
		if (!init || LLVMIsNull(init)) {
			const char *ename = LLVMGetValueName(old);
			char *gname = strdup(ename && ename[0] ? ename :
					     (sym->ident ?
					      show_ident(sym->ident) : ""));
			LLVMLinkage linkage = LLVMGetLinkage(old);
			bool was_const = LLVMIsGlobalConstant(old);
			bool was_tls = LLVMIsThreadLocal(old);
			LLVMValueRef data, repl;

			LLVMSetValueName(old, "");
			data = add_llvm_global(module, dtype, gname);
			free(gname);
			LLVMSetLinkage(data, linkage);
			if (was_const)
				LLVMSetGlobalConstant(data, 1);
			if (was_tls)
				LLVMSetThreadLocal(data, 1);
			if (new_align)
				LLVMSetAlignment(data, new_align);
			if (init)
				LLVMSetInitializer(data, LLVMConstNull(dtype));
			repl = LLVMTypeOf(old) == LLVMTypeOf(data) ?
			       data :
			       LLVMConstBitCast(data, LLVMTypeOf(old));
			LLVMReplaceAllUsesWith(old, repl);
			LLVMDeleteGlobal(old);
			if (!e->detached) {
				update_prior_globals(sym, old, data);
				propagate_static_global_aux(sym, data);
			}
		}
		e->val = NULL;
	}

	for (e = incomplete_enum_fns; e; e = e->next) {
		struct symbol *sym = e->sym;
		LLVMValueRef old = e->val;
		LLVMTypeRef ftype;

		if (!sym || !old || type_has_incomplete_enum(sym))
			continue;
		if (LLVMCountBasicBlocks(old) > 0) {
			e->val = NULL;
			continue;
		}
		reexamine_completed_enum_sym_rec(sym, 0);
		ftype = symbol_type(sym);
		if (!ftype || LLVMGlobalGetValueType(old) == ftype) {
			e->val = NULL;
			continue;
		}
		replace_decl_fn(module, sym, old, ftype);
		e->val = NULL;
	}
}

int main(int argc, char **argv)
{
	struct string_list *filelist = NULL;
	struct symbol_list *symlist;
	LLVMModuleRef module = NULL;
	int ret = 0;
	char *file;

	symlist = sparse_initialize(argc, argv, &filelist);
	if (die_if_error)
		goto err;

	context = LLVMContextCreate();
	module = LLVMModuleCreateWithNameInContext("sparse", context);
	set_target(module);
	llvm_module = module;

	int tu_idx = 0;

	compile(module, symlist);
	if (die_if_error)
		goto err;

	FOR_EACH_PTR(filelist, file) {
		if (tu_idx > 0) {
			complete_incomplete_enum_decls(module, true);
			reset_preamble_static_globals();
		}
		tu_idx++;
		symlist = sparse(file);
		if (die_if_error)
			goto err;
		compile(module, symlist);
		/* Errors may also be reported while expanding or linearizing. */
		if (die_if_error)
			goto err;
	} END_FOR_EACH_PTR(file);

	complete_by_value_structs(module);
	complete_incomplete_enum_decls(module, false);
	if (die_if_error)
		goto err;
	if (LLVMVerifyModule(module, LLVMPrintMessageAction, NULL))
		goto err;

	if (LLVMWriteBitcodeToFD(module, STDOUT_FILENO, 0, 0))
		goto err;
	goto out;

err:
	ret = 1;
out:
	free_interned_str_globals();
	free_ptr_list(&failed_static_globals);
	free_ptr_list(&preamble_local_statics);
	free_ptr_list(&tu_static_fn_vals);
	free_ptr_list(&static_fn_vals);
	free_ptr_list(&deferred_agg_bodies);
	free(opaque_fn_types);
	opaque_fn_types = NULL;
	opaque_fn_types_nr = 0;
	opaque_fn_types_cap = 0;
	free_ptr_list(&opaque_structs);
	free_incomplete_enum_entries(&incomplete_opaque_fns);
	free_incomplete_enum_entries(&incomplete_enum_globals);
	free_incomplete_enum_entries(&incomplete_enum_fns);
	llvm_module = NULL;
	if (module)
		LLVMDisposeModule(module);
	if (context)
		LLVMContextDispose(context);

	report_stats();
	return ret;
}
