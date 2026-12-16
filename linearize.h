#ifndef LINEARIZE_H
#define LINEARIZE_H

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "opcode.h"
#include "parse.h"
#include "symbol.h"
#include "ieee754.h"
#include "ptrmap.h"

struct instruction;

struct pseudo_user {
	struct instruction *insn;
	pseudo_t *userp;
};

DECLARE_ALLOCATOR(pseudo_user);
DECLARE_PTR_LIST(pseudo_user_list, struct pseudo_user);
DECLARE_PTRMAP(phi_map, struct symbol *, struct instruction *);

struct deferred_warning {
	struct position pos;
	struct position info_pos;
	const char *msg;
	const char *info_msg;
};

DECLARE_ALLOCATOR(deferred_warning);
DECLARE_PTR_LIST(deferred_warning_list, struct deferred_warning);


enum pseudo_type {
	PSEUDO_VOID,
	PSEUDO_UNDEF,
	PSEUDO_PHI,
	PSEUDO_REG,
	PSEUDO_ARG,
	PSEUDO_SYM,
	PSEUDO_VAL,
};

struct pseudo {
	int nr;
	enum pseudo_type type;
	struct pseudo_user_list *users;
	struct ident *ident;
	union {
		struct symbol *sym;
		struct instruction *def;
		long long value;
	};
	void *priv;
};

extern struct pseudo void_pseudo;

#define VOID (&void_pseudo)

void defer_warning(struct basic_block *bb, struct position pos, const char *msg,
		   struct position info_pos, const char *info_msg);
void move_deferred_warnings(struct basic_block *dst, struct basic_block *src);
void free_deferred_warnings(struct basic_block *bb);

static inline bool is_zero(pseudo_t pseudo)
{
	return pseudo->type == PSEUDO_VAL && pseudo->value == 0;
}

static inline bool is_nonzero(pseudo_t pseudo)
{
	return pseudo->type == PSEUDO_VAL && pseudo->value != 0;
}

static inline bool is_positive(pseudo_t pseudo, unsigned size)
{
	return size && size <= 64 &&
	       pseudo->type == PSEUDO_VAL && !(pseudo->value & sign_bit(size));
}


struct multijmp {
	struct basic_block *target;
	long long begin, end;
	unsigned long long begin_hi, end_hi;
	unsigned int is_default:1;
	unsigned int is_signed:1;
};

static inline int multijmp_cmp_128(unsigned long long hi1, long long lo1,
				   unsigned long long hi2, long long lo2,
				   bool is_signed)
{
	return cmp_int_128(hi1, lo1, hi2, lo2, is_signed);
}

struct asm_constraint {
	pseudo_t pseudo;
	const char *constraint;
	const struct ident *ident;
	unsigned int is_memory:1;
};

DECLARE_ALLOCATOR(asm_constraint);
DECLARE_PTR_LIST(asm_constraint_list, struct asm_constraint);

struct asm_rules {
	struct asm_constraint_list *inputs;
	struct asm_constraint_list *outputs;
	struct asm_constraint_list *clobbers;
};

DECLARE_ALLOCATOR(asm_rules);

struct instruction {
	unsigned opcode:7,
		 tainted:1,
		 size:24;
	unsigned int cleanup:1,
		     shift_count_signed:1,
		     shift_count_bitint:1,
		     shift_count_width:8;
	struct basic_block *bb;
	struct position pos;
	struct symbol *type;
	pseudo_t target;
	union {
		struct /* entrypoint */ {
			struct pseudo_list *arg_list;
		};
		struct /* branch */ {
			pseudo_t cond;
			struct basic_block *bb_true, *bb_false;
		};
		struct /* switch */ {
			pseudo_t _cond;
			struct multijmp_list *multijmp_list;
		};
		struct /* phi_node */ {
			pseudo_t phi_var;		// used for SSA conversion
			struct pseudo_list *phi_list;
			unsigned int used:1;
		};
		struct /* phi source */ {
			pseudo_t phi_src;
			struct instruction *phi_node;
		};
		struct /* unops */ {
			pseudo_t src;
			unsigned from;			/* slice */
			struct symbol *orig_type;	/* casts */
		};
		struct /* memops */ {
			pseudo_t addr;			/* alias .src */
			long long offset;
			unsigned int is_volatile:1;
			unsigned int align:31;
		};
		struct /* binops and sel */ {
			pseudo_t src1, src2, src3;
		};
		struct /* compare */ {
			pseudo_t _src1, _src2;		// alias .src[12]
			struct symbol *itype;		// input operands' type
		};
		struct /* setval */ {
			struct expression *val;
		};
		struct /* setfval */ {
			long double fvalue;
			unsigned long long fvalue_b128_hi;
			unsigned long long fvalue_b128_lo;
			bool fvalue_b128;
			bool fvalue_dd;
		};
		struct /* call */ {
			pseudo_t func;
			struct pseudo_list *arguments;
			struct symbol_list *fntypes;
		};
		struct /* context */ {
			int increment;
			int check;
			struct expression *context_expr;
		};
		struct /* asm */ {
			const char *string;
			struct asm_rules *asm_rules;
			unsigned int clobber_memory:1;
			unsigned int output_memory:1;
		};
	};
};

static inline bool is_subcontainer_bitint(const struct symbol *type)
{
	int width;

	if (!type || !is_bitint_type(type))
		return false;
	width = effective_int_width(type);
	return width > 0 && width < type->bit_size;
}

static inline unsigned int type_effective_width(const struct symbol *type,
						unsigned int size)
{
	if (is_subcontainer_bitint(type) || is_bool_underlying_type(type))
		return effective_int_width(type);
	return size;
}

static inline unsigned int insn_effective_width(const struct instruction *insn)
{
	if (opcode_table[insn->opcode].flags & OPF_COMPARE) {
		struct symbol *itype = insn->itype;

		if (itype && itype->bit_size > 0)
			return type_effective_width(itype, itype->bit_size);
		return insn->size;
	}
	return type_effective_width(insn->type, insn->size);
}

static inline bool is_shift_opcode(int opcode)
{
	return opcode == OP_SHL || opcode == OP_LSR || opcode == OP_ASR;
}

static inline bool same_shift_count_meta(const struct instruction *a,
					  const struct instruction *b)
{
	return a->shift_count_signed == b->shift_count_signed &&
	       a->shift_count_bitint == b->shift_count_bitint &&
	       a->shift_count_width == b->shift_count_width;
}

static inline void clear_shift_count_meta(struct instruction *insn)
{
	insn->shift_count_signed = 0;
	insn->shift_count_bitint = 0;
	insn->shift_count_width = 0;
}

static inline bool shift_count_is_positive_overflow(const struct instruction *insn,
						    unsigned long long uval)
{
	return (insn->shift_count_width > 64 ||
		(insn->shift_count_bitint && !insn->shift_count_signed) ||
		(insn->shift_count_signed &&
		 insn->shift_count_width > bits_in_int)) &&
	       (!insn->shift_count_signed || (long long)uval >= 0);
}

static inline bool shift_count_is_negative(const struct instruction *insn,
					   unsigned long long uval,
					   long long *sval_out)
{
	if (insn->shift_count_signed && insn->shift_count_width > 0 &&
	    insn->shift_count_width <= 64) {
		long long sval = bits_extend(uval, insn->shift_count_width, 1);

		if (sval < 0) {
			if (sval_out)
				*sval_out = sval;
			return true;
		}
	}
	return false;
}

static inline struct symbol *unwrap_single_struct_field(struct symbol *type)
{
	int depth = 0;

	while (type && depth++ < 16) {
		if (type->type == SYM_NODE) {
			type = type->ctype.base_type;
			continue;
		}
		if (type->type == SYM_STRUCT || type->type == SYM_UNION) {
			struct symbol *m, *only = NULL;
			int n = 0;

			FOR_EACH_PTR(type->symbol_list, m) {
				if (m->bit_size == 0)
					continue;
				if (++n > 1)
					break;
				only = m;
			} END_FOR_EACH_PTR(m);
			if (n == 1 && only && !is_bitfield_type(only) &&
			    !only->offset && type->bit_size > 0 &&
			    only->bit_size > 0 &&
			    bytes_to_bits(bits_to_bytes(only->bit_size)) ==
			    (unsigned int)type->bit_size) {
				type = only;
				continue;
			}
		}
		if (type->type == SYM_ARRAY && type->ctype.base_type &&
		    type->bit_size > 0 && type->ctype.base_type->bit_size > 0) {
			unsigned int ebytes =
				bits_to_bytes(type->ctype.base_type->bit_size);

			if ((unsigned int)type->bit_size ==
			    bytes_to_bits(ebytes)) {
				type = type->ctype.base_type;
				continue;
			}
		}
		break;
	}
	return type;
}

static inline bool compatible_memop_types(struct symbol *a, struct symbol *b)
{
	if (!a || !b)
		return a == b;
	a = unwrap_single_struct_field(a);
	b = unwrap_single_struct_field(b);
	if (is_float_type(a) != is_float_type(b))
		return false;
	if (is_float_type(a) && is_float_type(b) && !same_float_format(a, b))
		return false;
	if (is_bool_underlying_type(a) != is_bool_underlying_type(b))
		return false;
	if (is_subcontainer_bitint(a) || is_subcontainer_bitint(b)) {
		if (!is_integral_type(a) || !is_integral_type(b))
			return false;
		if (effective_int_width(a) != effective_int_width(b) ||
		    is_signed_type(a) != is_signed_type(b))
			return false;
	}
	return true;
}

static inline bool compatible_memop_insn(struct instruction *def,
					 struct instruction *load)
{
	if (!compatible_memop_types(def->type, load->type))
		return false;
	if (def->opcode == OP_STORE && def->target &&
	    def->target->type == PSEUDO_VAL && load->type &&
	    is_float_type(unwrap_single_struct_field(load->type)))
		return false;
	return true;
}

struct basic_block_list;
struct instruction_list;

struct basic_block {
	struct position pos;
	unsigned long generation;
	struct entrypoint *ep;
	struct basic_block_list *parents; /* sources */
	struct basic_block_list *children; /* destinations */
	struct instruction_list *insns;	/* Linear list of instructions */
	struct deferred_warning_list *deferred_warnings;
	struct basic_block *idom;	/* link to the immediate dominator */
	unsigned int nr;		/* unique id for label's names */
	int dom_level;			/* level in the dominance tree */
	struct basic_block_list *doms;	/* list of BB idominated by this one */
	struct pseudo_list *needs, *defines;
	union {
		struct phi_map *phi_map;/* needed during SSA conversion */
		int postorder_nr;	/* postorder number */
		int context;		/* needed during context checking */
		void *priv;
	};
};


//
// return the opcode of the instruction defining ``SRC`` if existing
// and OP_BADOP if not. It also assigns the defining instruction
// to ``DEF``.
#define DEF_OPCODE(DEF, SRC)	\
	(((SRC) && (SRC)->type == PSEUDO_REG && (DEF = (SRC)->def)) ? DEF->opcode : OP_BADOP)


static inline void add_bb(struct basic_block_list **list, struct basic_block *bb)
{
	add_ptr_list(list, bb);
}

static inline void add_instruction(struct instruction_list **list, struct instruction *insn)
{
	add_ptr_list(list, insn);
}

static inline void insert_last_instruction(struct basic_block *bb, struct instruction *insn)
{
	struct instruction *last = delete_last_instruction(&bb->insns);
	add_instruction(&bb->insns, insn);
	add_instruction(&bb->insns, last);
	insn->bb = bb;
}

static inline void add_multijmp(struct multijmp_list **list, struct multijmp *multijmp)
{
	add_ptr_list(list, multijmp);
}

static inline pseudo_t *add_pseudo(struct pseudo_list **list, pseudo_t pseudo)
{
	return add_ptr_list(list, pseudo);
}

static inline int remove_pseudo(struct pseudo_list **list, pseudo_t pseudo)
{
	return delete_ptr_list_entry((struct ptr_list **)list, pseudo, 0) != 0;
}

static inline int pseudo_in_list(struct pseudo_list *list, pseudo_t pseudo)
{
	return lookup_ptr_list_entry((struct ptr_list *)list, pseudo);
}

static inline int bb_terminated(struct basic_block *bb)
{
	struct instruction *insn;
	if (!bb)
		return 0;
	insn = last_instruction(bb->insns);
	return insn && insn->opcode >= OP_TERMINATOR
	            && insn->opcode <= OP_TERMINATOR_END;
}

static inline int bb_reachable(struct basic_block *bb)
{
	return bb != NULL;
}

static inline int lookup_bb(struct basic_block_list *list, struct basic_block *bb)
{
	return lookup_ptr_list_entry((struct ptr_list *)list, bb);
}


static inline void add_pseudo_user_ptr(struct pseudo_user *user, struct pseudo_user_list **list)
{
	add_ptr_list(list, user);
}

static inline int has_use_list(pseudo_t p)
{
	return (p && p->type != PSEUDO_VOID && p->type != PSEUDO_UNDEF && p->type != PSEUDO_VAL);
}

static inline bool has_definition(pseudo_t p)
{
	return p->type == PSEUDO_REG || p->type == PSEUDO_PHI;
}

static inline int pseudo_user_list_size(struct pseudo_user_list *list)
{
	return ptr_list_size((struct ptr_list *)list);
}

static inline bool pseudo_user_list_empty(struct pseudo_user_list *list)
{
	return ptr_list_empty((struct ptr_list *)list);
}

static inline int has_users(pseudo_t p)
{
	return !pseudo_user_list_empty(p->users);
}

static inline bool one_use(pseudo_t p)
{
	return !ptr_list_multiple((struct ptr_list *)(p->users));
}

static inline int nbr_users(pseudo_t p)
{
	return pseudo_user_list_size(p->users);
}

static inline struct pseudo_user *alloc_pseudo_user(struct instruction *insn, pseudo_t *pp)
{
	struct pseudo_user *user = __alloc_pseudo_user(0);
	user->userp = pp;
	user->insn = insn;
	return user;
}

static inline void use_pseudo(struct instruction *insn, pseudo_t p, pseudo_t *pp)
{
	*pp = p;
	if (has_use_list(p))
		add_pseudo_user_ptr(alloc_pseudo_user(insn, pp), &p->users);
}

static inline void link_phi(struct instruction *node, pseudo_t phi)
{
	use_pseudo(node, phi, add_pseudo(&node->phi_list, phi));
	phi->def->phi_node = node;
}

static inline void remove_bb_from_list(struct basic_block_list **list, struct basic_block *entry, int count)
{
	delete_ptr_list_entry((struct ptr_list **)list, entry, count);
}

static inline void replace_bb_in_list(struct basic_block_list **list,
	struct basic_block *old, struct basic_block *new, int count)
{
	replace_ptr_list_entry((struct ptr_list **)list, old, new, count);
}

struct cleanup_scope;
DECLARE_ALLOCATOR(cleanup_scope);

struct entrypoint {
	struct symbol *name;
	struct symbol_list *syms;
	struct pseudo_list *accesses;
	struct basic_block_list *bbs;
	struct basic_block *active;
	struct instruction *entry;
	unsigned int dom_levels;	/* max levels in the dom tree */
	struct cleanup_scope *cleanup_scope;
	unsigned int in_return_cleanup:1;
};

/*
 * Return the sparse type of the value of @pseudo if it is known or NULL
 * otherwise.
 */
static inline struct symbol *pseudo_src_type(pseudo_t pseudo)
{
	struct instruction *def = pseudo->def;
	struct symbol *fn_type, *arg;
	int nr = 1;

	switch (pseudo->type) {
	case PSEUDO_REG:
	case PSEUDO_PHI:
		return def ? def->type : NULL;
	case PSEUDO_ARG:
		if (!def || !def->bb || !def->bb->ep || !def->bb->ep->name)
			return NULL;
		fn_type = def->bb->ep->name->ctype.base_type;
		if (!fn_type || fn_type->type != SYM_FN)
			return NULL;
		FOR_EACH_PTR(fn_type->arguments, arg) {
			if (nr++ == pseudo->nr)
				return arg;
		} END_FOR_EACH_PTR(arg);
		return NULL;
	default:
		return NULL;
	}
}

extern void insert_select(struct basic_block *bb, struct instruction *br, struct instruction *phi, pseudo_t if_true, pseudo_t if_false);

struct instruction *alloc_phisrc(pseudo_t pseudo, struct symbol *type);
struct instruction *alloc_phi_node(struct basic_block *bb, struct symbol *type, struct ident *ident);
struct instruction *insert_phi_node(struct basic_block *bb, struct symbol *var);
void add_phi_node(struct basic_block *bb, struct instruction *phi_node);

pseudo_t alloc_phi(struct basic_block *source, pseudo_t pseudo, struct symbol *type);
pseudo_t alloc_pseudo(struct instruction *def);
pseudo_t value_pseudo(long long val);
pseudo_t undef_pseudo(void);

struct entrypoint *linearize_symbol(struct symbol *sym);
bool defer_preamble_static_fn(struct entrypoint *ep);
int unssa(struct entrypoint *ep);
void show_entry(struct entrypoint *ep);
void show_insn_entry(struct instruction *insn);
const char *show_pseudo(pseudo_t pseudo);
void show_bb(struct basic_block *bb);
void show_insn_bb(struct instruction *insn);
const char *show_instruction(struct instruction *insn);
const char *show_label(struct basic_block *bb);

#endif /* LINEARIZE_H */

