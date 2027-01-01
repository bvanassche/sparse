/*
 * memops - try to combine memory ops.
 *
 * Copyright (C) 2004 Linus Torvalds
 */

#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <stddef.h>
#include <limits.h>
#include <assert.h>

#include "parse.h"
#include "expression.h"
#include "linearize.h"
#include "simplify.h"
#include "flow.h"
#include "utils.h"

static bool rewrite_load_instruction(struct instruction *insn, struct pseudo_list *dominators)
{
	pseudo_t new = NULL;
	pseudo_t phi;

	/*
	 * Check for somewhat common case of duplicate
	 * phi nodes.
	 */
	FOR_EACH_PTR(dominators, phi) {
		if (!new)
			new = phi->def->phi_src;
		else if (new != phi->def->phi_src)
			goto complex_phi;
	} END_FOR_EACH_PTR(phi);

	/*
	 * All the same pseudo - mark the phi-nodes unused
	 * and convert the load into a LNOP and replace the
	 * pseudo.
	 */
	replace_with_pseudo(insn, new);
	FOR_EACH_PTR(dominators, phi) {
		kill_instruction(phi->def);
	} END_FOR_EACH_PTR(phi);
	repeat_phase |= REPEAT_CSE;
	return false;

complex_phi:
	kill_use(&insn->src);
	insn->opcode = OP_PHI;
	insn->phi_list = dominators;
	repeat_phase |= REPEAT_CSE;
	return true;
}

static bool compatible_loads(struct instruction *a, struct instruction *b)
{
	return compatible_memop_insn(b, a);
}

static int address_taken(pseudo_t pseudo)
{
	struct pseudo_user *pu;
	FOR_EACH_PTR(pseudo->users, pu) {
		struct instruction *insn = pu->insn;
		if (insn->bb && (insn->opcode != OP_LOAD && insn->opcode != OP_STORE))
			return 1;
		if (pu->userp != &insn->src)
			return 1;
	} END_FOR_EACH_PTR(pu);
	return 0;
}

static int local_pseudo(pseudo_t pseudo)
{
	return pseudo->type == PSEUDO_SYM
		&& !(pseudo->sym->ctype.modifiers & (MOD_STATIC | MOD_NONLOCAL))
		&& !address_taken(pseudo);
}

static bool store_covers_range(struct instruction *store, long long off,
			       unsigned int sz)
{
	unsigned long long dist, off_bits;

	if (!sz || off < store->offset)
		return false;
	dist = (unsigned long long)(off - store->offset);
	if (dist > ULLONG_MAX / 8)
		return false;
	off_bits = dist * 8;
	return sz <= store->size &&
	       off_bits <= (unsigned long long)store->size - sz;
}

static bool zero_store_compatible(struct instruction *store, struct symbol *type,
				  unsigned int sz)
{
	if (!type)
		return false;
	if (is_float_type(unwrap_single_struct_field(type)))
		return false;
	if (store && store->type &&
	    is_float_type(unwrap_single_struct_field(store->type)))
		return false;
	if (is_aggregate_type(type) && sz > 128)
		return false;
	return true;
}

/*
 * Check whether copying src_load -> store with `type` preserves the
 * subrange [bit_off, bit_off + sz) intact for a later load of `probe_type`.
 */
static bool subrange_preserved_by_type(struct symbol *type,
				       unsigned long long bit_off,
				       unsigned int sz,
				       struct symbol *probe_type)
{
	struct symbol *unwrapped_probe = probe_type;
	int depth = 0;

	while (unwrapped_probe && unwrapped_probe->type == SYM_NODE)
		unwrapped_probe = unwrapped_probe->ctype.base_type;

	while (type && depth++ < 16) {
		if (type->type == SYM_NODE) {
			type = type->ctype.base_type;
			continue;
		}
		if (type->bit_size <= 0 || !sz ||
		    bit_off > (unsigned long long)type->bit_size ||
		    sz > (unsigned long long)type->bit_size - bit_off)
			return false;

		switch (type->type) {
		case SYM_UNION:
			return true;

		case SYM_STRUCT: {
			struct symbol *m, *hit = NULL;
			unsigned long long m_off = 0;

			if (bit_off == 0 && sz == (unsigned int)type->bit_size &&
			    type == unwrapped_probe)
				return true;

			FOR_EACH_PTR(type->symbol_list, m) {
				unsigned long long cur_off;

				if (m->bit_size <= 0 || is_bitfield_type(m))
					continue;
				cur_off = (unsigned long long)m->offset *
					  bits_in_char;
				if (bit_off >= cur_off &&
				    cur_off <= ULLONG_MAX -
					       (unsigned long long)m->bit_size &&
				    bit_off + sz <= cur_off +
						    (unsigned long long)m->bit_size) {
					hit = m;
					m_off = cur_off;
					break;
				}
			} END_FOR_EACH_PTR(m);
			if (!hit)
				return false;
			type = hit;
			bit_off -= m_off;
			continue;
		}

		case SYM_ARRAY: {
			struct symbol *elem = type->ctype.base_type;
			unsigned long long stride, elem_idx, rel_off;

			if (!elem || elem->bit_size <= 0)
				return false;
			stride = (unsigned long long)bits_to_bytes(elem->bit_size) *
				 bits_in_char;
			if (!stride)
				return false;
			elem_idx = bit_off / stride;
			rel_off = bit_off - elem_idx * stride;
			if (sz > stride - rel_off)
				return false;
			type = elem;
			bit_off = rel_off;
			continue;
		}

		default:
			if (is_float_type(type) ||
			    is_subcontainer_bitint(type) ||
			    is_bool_underlying_type(type)) {
				struct symbol *unwrapped_sub;

				if (bit_off != 0 ||
				    sz != (unsigned int)type->bit_size ||
				    !compatible_memop_types(type, probe_type))
					return false;
				unwrapped_sub = probe_type ?
					unwrap_single_struct_field(probe_type) :
					NULL;
				return is_bool_underlying_type(type) ==
				       (unwrapped_sub &&
					is_bool_underlying_type(unwrapped_sub));
			}
			return true;
		}
	}
	return false;
}

/*
 * Walk backwards through intra-block aggregate copies and covering zero stores
 * without a fixed depth or 64-bit scalar size cap.
 */
static pseudo_t resolve_stored_subload(struct instruction *store, long long off,
				       unsigned int sz, struct symbol *type)
{
	bool at_root = true;

	for (;;) {
		struct instruction *src_load, *mid, *dom_hit = NULL;
		struct instruction probe = { .opcode = OP_LOAD };
		bool seen_store = false;
		bool seen_load = false;
		struct basic_block *bb;
		unsigned long long rel_bit_off;
		long long sub_off = 0;
		int src_local, sub_local = 0;

		if (!store || !store->bb || store->opcode != OP_STORE ||
		    store->is_volatile)
			return NULL;
		if (!store_covers_range(store, off, sz))
			return NULL;
		if (store->target == value_pseudo(0)) {
			if (at_root && store->size <= 64)
				return NULL;
			if (!zero_store_compatible(store, type, sz))
				return NULL;
			return value_pseudo(0);
		}
		if (!store->target || store->target->type != PSEUDO_REG)
			return NULL;

		src_load = store->target->def;
		if (!src_load || src_load->bb != store->bb ||
		    src_load->opcode != OP_LOAD || src_load->is_volatile ||
		    src_load->size != store->size || !src_load->src)
			return NULL;
		rel_bit_off = (unsigned long long)(off - store->offset) *
			      bits_in_char;
		if (!subrange_preserved_by_type(store->type, rel_bit_off, sz,
						type) ||
		    !subrange_preserved_by_type(src_load->type, rel_bit_off, sz,
						type))
			return NULL;

		bb = store->bb;
		src_local = local_pseudo(src_load->src);
		FOR_EACH_PTR_REVERSE(bb->insns, mid) {
			if (!seen_store) {
				if (mid == store)
					seen_store = true;
				continue;
			}
			if (!mid->bb)
				continue;
			if (!seen_load) {
				if (mid == src_load) {
					sub_off = src_load->offset +
						  (off - store->offset);
					probe = (struct instruction){
						.opcode = OP_LOAD,
						.addr = src_load->src,
						.offset = sub_off,
						.size = sz,
						.type = type,
					};
					sub_local = local_pseudo(src_load->src);
					seen_load = true;
					continue;
				}
				if (mid->opcode == OP_LOAD)
					continue;
				if (dominates(src_load, mid, src_local))
					return NULL;
				continue;
			}
			{
				int dominance = dominates(&probe, mid, sub_local);
				if (!dominance)
					continue;
				if (dominance < 0) {
					if (mid->opcode == OP_LOAD)
						continue;
					if (mid->opcode == OP_STORE &&
					    mid->src == src_load->src) {
						dom_hit = mid;
						goto next_store;
					}
					return NULL;
				}
				if (mid->is_volatile ||
				    !compatible_loads(&probe, mid))
					return NULL;
				if (mid->opcode == OP_STORE &&
				    mid->target == value_pseudo(0) &&
				    !zero_store_compatible(mid, probe.type,
							   probe.size))
					return NULL;
				return mid->target;
			}
		} END_FOR_EACH_PTR_REVERSE(mid);
next_store:
		if (!seen_load || !dom_hit)
			return NULL;

		store = dom_hit;
		off = sub_off;
		at_root = false;
	}
}

struct memop_bb_info {
	void *saved_priv;
	struct basic_block *bb;
	unsigned int mem_off;
	unsigned int mem_nr;
	unsigned int parent_off;
	unsigned int parent_nr;
	unsigned int visit_gen;
	unsigned int scan_gen;
	pseudo_t scan_val;
	struct symbol *scan_ptype;
	unsigned char scan_res;
	unsigned char ends_with_nonlocal_kill:1;
	unsigned char ends_with_local_kill:1;
};

enum {
	MEMOP_SCAN_TRANSPARENT = 0,
	MEMOP_SCAN_STOP_FOUND = 1,
};

struct memop_ctx {
	bool initialized;
	struct memop_bb_info *infos;
	unsigned int infos_nr;
	struct instruction **mem_insns;
	unsigned int mem_nr;
	unsigned int mem_cap;
	unsigned int *parents;
	unsigned int parents_nr;
	unsigned int parents_cap;
	unsigned int visit_gen;
	unsigned int load_gen;
	struct memop_bb_info inline_infos[64];
	struct instruction *inline_mem[256];
	unsigned int inline_parents[256];
};

static bool is_mem_kill_asm(const struct instruction *insn)
{
	return insn->clobber_memory || insn->output_memory;
}

static void memop_ctx_init(struct memop_ctx *ctx, struct entrypoint *ep)
{
	struct basic_block *bb;
	unsigned int i, count = 0;

	ctx->initialized = true;
	ctx->infos = ctx->inline_infos;
	ctx->infos_nr = 0;
	ctx->mem_insns = ctx->inline_mem;
	ctx->mem_nr = 0;
	ctx->mem_cap = ARRAY_SIZE(ctx->inline_mem);
	ctx->parents = ctx->inline_parents;
	ctx->parents_nr = 0;
	ctx->parents_cap = ARRAY_SIZE(ctx->inline_parents);
	ctx->visit_gen = 0;
	ctx->load_gen = 0;

	FOR_EACH_PTR(ep->bbs, bb) {
		count++;
	} END_FOR_EACH_PTR(bb);
	if (count > ARRAY_SIZE(ctx->inline_infos)) {
		ctx->infos = malloc(count * sizeof(*ctx->infos));
		if (!ctx->infos)
			die("out of memory");
	}
	ctx->infos_nr = count;

	/* Pass 1: assign dense IDs and save bb->priv. */
	i = 0;
	FOR_EACH_PTR(ep->bbs, bb) {
		struct memop_bb_info *bi = &ctx->infos[i];

		bi->saved_priv = bb->priv;
		bi->bb = bb;
		bi->mem_off = 0;
		bi->mem_nr = 0;
		bi->parent_off = 0;
		bi->parent_nr = 0;
		bi->visit_gen = 0;
		bi->scan_gen = 0;
		bi->scan_val = NULL;
		bi->scan_ptype = NULL;
		bi->scan_res = MEMOP_SCAN_TRANSPARENT;
		bi->ends_with_nonlocal_kill = 0;
		bi->ends_with_local_kill = 0;
		bb->priv = bi;
		i++;
	} END_FOR_EACH_PTR(bb);

	/* Pass 2: pack reverse memory-relevant insns and parent IDs. */
	for (i = 0; i < count; i++) {
		struct memop_bb_info *bi = &ctx->infos[i];
		struct basic_block *parent;
		struct instruction *one;
		bool seen_any = false;

		bi->mem_off = ctx->mem_nr;
		FOR_EACH_PTR_REVERSE(bi->bb->insns, one) {
			bool keep = false;

			if (!one->bb)
				continue;
			switch (one->opcode) {
			case OP_ASM:
				if (is_mem_kill_asm(one)) {
					if (!seen_any) {
						bi->ends_with_local_kill = 1;
						bi->ends_with_nonlocal_kill = 1;
					}
					keep = true;
				}
				break;
			case OP_CALL:
			case OP_ENTRY:
				if (!seen_any)
					bi->ends_with_nonlocal_kill = 1;
				keep = true;
				break;
			case OP_LOAD:
			case OP_STORE:
				keep = true;
				break;
			default:
				break;
			}
			if (!keep)
				continue;
			seen_any = true;
			if (ctx->mem_nr == ctx->mem_cap) {
				unsigned int ncap = ctx->mem_cap * 2;
				struct instruction **nb;

				if (ncap <= ctx->mem_cap ||
				    ncap > SIZE_MAX / sizeof(*nb))
					die("out of memory");
				if (ctx->mem_insns == ctx->inline_mem) {
					nb = malloc(ncap * sizeof(*nb));
					if (nb)
						memcpy(nb, ctx->mem_insns,
						       ctx->mem_nr * sizeof(*nb));
				} else {
					nb = realloc(ctx->mem_insns,
						     ncap * sizeof(*nb));
				}
				if (!nb)
					die("out of memory");
				ctx->mem_insns = nb;
				ctx->mem_cap = ncap;
			}
			ctx->mem_insns[ctx->mem_nr++] = one;
		} END_FOR_EACH_PTR_REVERSE(one);
		bi->mem_nr = ctx->mem_nr - bi->mem_off;

		bi->parent_off = ctx->parents_nr;
		FOR_EACH_PTR(bi->bb->parents, parent) {
			struct memop_bb_info *pi = parent->priv;
			unsigned int pid = (unsigned int)(pi - ctx->infos);

			if (ctx->parents_nr == ctx->parents_cap) {
				unsigned int ncap = ctx->parents_cap * 2;
				unsigned int *nb;

				if (ncap <= ctx->parents_cap ||
				    ncap > SIZE_MAX / sizeof(*nb))
					die("out of memory");
				if (ctx->parents == ctx->inline_parents) {
					nb = malloc(ncap * sizeof(*nb));
					if (nb)
						memcpy(nb, ctx->parents,
						       ctx->parents_nr * sizeof(*nb));
				} else {
					nb = realloc(ctx->parents,
						     ncap * sizeof(*nb));
				}
				if (!nb)
					die("out of memory");
				ctx->parents = nb;
				ctx->parents_cap = ncap;
			}
			ctx->parents[ctx->parents_nr++] = pid;
		} END_FOR_EACH_PTR(parent);
		bi->parent_nr = ctx->parents_nr - bi->parent_off;
	}
}

static void memop_ctx_free(struct memop_ctx *ctx)
{
	unsigned int i;

	if (!ctx->initialized)
		return;
	for (i = 0; i < ctx->infos_nr; i++)
		ctx->infos[i].bb->priv = ctx->infos[i].saved_priv;
	if (ctx->infos && ctx->infos != ctx->inline_infos)
		free(ctx->infos);
	if (ctx->mem_insns != ctx->inline_mem)
		free(ctx->mem_insns);
	if (ctx->parents != ctx->inline_parents)
		free(ctx->parents);
}

struct memop_pred_info {
	struct basic_block *pred;
	pseudo_t val;
	struct symbol *ptype;
	bool found;
	bool saw_self;
	bool saw_entry;
};

static bool scan_bb_for_dominator_raw(struct instruction *insn,
				      struct basic_block *bb, int local,
				      pseudo_t *val, struct symbol **ptype,
				      bool *found, bool *hit_self, bool *stop)
{
	struct instruction *one;

	FOR_EACH_PTR_REVERSE(bb->insns, one) {
		int dominance;

		if (!one->bb)
			continue;
		if (one == insn) {
			*hit_self = true;
			*stop = true;
			return true;
		}
		dominance = dominates(insn, one, local);
		if (dominance < 0) {
			if (one->opcode == OP_LOAD)
				continue;
			if (one->opcode == OP_STORE && one->src == insn->src) {
				pseudo_t sub = resolve_stored_subload(
					one, insn->offset, insn->size,
					insn->type);
				if (sub) {
					if (*found && *val != sub)
						return false;
					*val = sub;
					*ptype = insn->type;
					*found = true;
					*stop = true;
					return true;
				}
			}
			return false;
		}
		if (!dominance)
			continue;
		if (!compatible_loads(insn, one))
			return false;
		if (*found && *val != one->target)
			return false;
		*val = one->target;
		*ptype = one->type;
		*found = true;
		*stop = true;
		return true;
	} END_FOR_EACH_PTR_REVERSE(one);

	*stop = false;
	return true;
}

static bool scan_bb_for_dominator(struct memop_ctx *ctx,
				  struct instruction *insn,
				  struct memop_bb_info *bi, int local,
				  pseudo_t *val, struct symbol **ptype,
				  bool *found, bool *hit_self, bool *stop)
{
	unsigned int i, end;
	bool src_is_sym;

	if (bi->bb == insn->bb)
		return scan_bb_for_dominator_raw(insn, bi->bb, local, val,
						 ptype, found, hit_self, stop);
	if (bi->scan_gen == ctx->load_gen) {
		if (bi->scan_res == MEMOP_SCAN_TRANSPARENT) {
			*stop = false;
			return true;
		}
		if (*found && *val != bi->scan_val)
			return false;
		*val = bi->scan_val;
		*ptype = bi->scan_ptype;
		*found = true;
		*stop = true;
		return true;
	}
	if (bi->ends_with_local_kill ||
	    (!local && bi->ends_with_nonlocal_kill))
		return false;

	src_is_sym = insn->src->type == PSEUDO_SYM;
	end = bi->mem_off + bi->mem_nr;
	for (i = bi->mem_off; i < end; i++) {
		struct instruction *one = ctx->mem_insns[i];
		int dominance;

		if (!one->bb || one->opcode == OP_PHI)
			continue;
		if (one->opcode == OP_ASM)
			return false;
		if (one->opcode == OP_CALL || one->opcode == OP_ENTRY) {
			if (!local)
				return false;
			continue;
		}
		if (one->src != insn->src) {
			if (local ||
			    (src_is_sym && one->src->type == PSEUDO_SYM &&
			     insn->src->sym != one->src->sym))
				continue;
			if (one->opcode == OP_LOAD)
				continue;
			return false;
		}
		dominance = dominates(insn, one, local);
		if (dominance < 0) {
			if (one->opcode == OP_LOAD)
				continue;
			if (one->opcode == OP_STORE) {
				pseudo_t sub = resolve_stored_subload(
					one, insn->offset, insn->size,
					insn->type);
				if (sub) {
					bi->scan_gen = ctx->load_gen;
					bi->scan_res = MEMOP_SCAN_STOP_FOUND;
					bi->scan_val = sub;
					bi->scan_ptype = insn->type;
					if (*found && *val != sub)
						return false;
					*val = sub;
					*ptype = insn->type;
					*found = true;
					*stop = true;
					return true;
				}
			}
			return false;
		}
		if (!dominance)
			continue;
		if (!compatible_loads(insn, one))
			return false;
		bi->scan_gen = ctx->load_gen;
		bi->scan_res = MEMOP_SCAN_STOP_FOUND;
		bi->scan_val = one->target;
		bi->scan_ptype = one->type;
		if (*found && *val != one->target)
			return false;
		*val = one->target;
		*ptype = one->type;
		*found = true;
		*stop = true;
		return true;
	}

	bi->scan_gen = ctx->load_gen;
	bi->scan_res = MEMOP_SCAN_TRANSPARENT;
	*stop = false;
	return true;
}

static bool find_pred_dominator_rec(struct memop_ctx *ctx,
				    struct instruction *insn,
				    struct memop_bb_info *bi, int local,
				    unsigned int gen,
				    struct memop_pred_info *info)
{
	unsigned int i, end;

	if (!bi->parent_nr) {
		if (!local)
			return false;
		info->saw_entry = true;
		return true;
	}

	end = bi->parent_off + bi->parent_nr;
	for (i = bi->parent_off; i < end; i++) {
		struct memop_bb_info *pi = &ctx->infos[ctx->parents[i]];
		bool stop = false;

		if (pi->visit_gen == gen)
			continue;
		pi->visit_gen = gen;
		if (!scan_bb_for_dominator(ctx, insn, pi, local,
					   &info->val, &info->ptype,
					   &info->found, &info->saw_self,
					   &stop))
			return false;
		if (stop)
			continue;
		if (!find_pred_dominator_rec(ctx, insn, pi, local, gen, info))
			return false;
	}
	return true;
}

static bool find_pred_dominator(struct memop_ctx *ctx,
				struct instruction *insn,
				struct memop_bb_info *pi, int local,
				struct memop_pred_info *info)
{
	unsigned int gen = ++ctx->visit_gen;
	bool stop = false;

	if (!gen) {
		unsigned int i;

		for (i = 0; i < ctx->infos_nr; i++)
			ctx->infos[i].visit_gen = 0;
		gen = ++ctx->visit_gen;
	}
	info->pred = pi->bb;
	if (!scan_bb_for_dominator(ctx, insn, pi, local, &info->val,
				   &info->ptype, &info->found, &info->saw_self,
				   &stop))
		return false;
	if (stop)
		return true;
	pi->visit_gen = gen;
	return find_pred_dominator_rec(ctx, insn, pi, local, gen, info);
}

static bool reaches_entry_without(struct basic_block *bb,
				  struct basic_block *avoid,
				  unsigned long gen)
{
	struct basic_block *parent;

	if (!bb->parents || bb_list_size(bb->parents) == 0)
		return true;
	FOR_EACH_PTR(bb->parents, parent) {
		if (parent == avoid || parent->generation == gen)
			continue;
		parent->generation = gen;
		if (reaches_entry_without(parent, avoid, gen))
			return true;
	} END_FOR_EACH_PTR(parent);
	return false;
}

static bool pseudo_dominates_bb(pseudo_t val, struct basic_block *bb)
{
	struct basic_block *def_bb;
	unsigned long gen;

	if (!val || (val->type != PSEUDO_REG && val->type != PSEUDO_PHI))
		return true;
	if (!val->def || !val->def->bb)
		return false;
	def_bb = val->def->bb;
	if (def_bb == bb)
		return false;
	gen = ++bb_generation;
	bb->generation = gen;
	return !reaches_entry_without(bb, def_bb, gen);
}

static bool bb_reaches_target(struct basic_block *bb,
			      struct basic_block *target,
			      unsigned long gen)
{
	struct basic_block *parent;

	FOR_EACH_PTR(bb->parents, parent) {
		if (parent == target)
			return true;
		if (parent->generation == gen)
			continue;
		parent->generation = gen;
		if (bb_reaches_target(parent, target, gen))
			return true;
	} END_FOR_EACH_PTR(parent);
	return false;
}

static bool pseudo_redefined_in_loop(pseudo_t val)
{
	struct basic_block *def_bb;
	unsigned long gen;

	if (!val || (val->type != PSEUDO_REG && val->type != PSEUDO_PHI))
		return false;
	if (!val->def || !val->def->bb)
		return false;
	def_bb = val->def->bb;
	gen = ++bb_generation;
	return bb_reaches_target(def_bb, def_bb, gen);
}

static bool simplify_load_parents(struct entrypoint *ep,
				  struct memop_ctx *ctx,
				  struct instruction *insn,
				  struct basic_block *bb, int local)
{
	struct memop_bb_info *bi;
	struct memop_pred_info preds_buf[16];
	struct memop_pred_info *preds = preds_buf;
	struct pseudo_list *dominators = NULL;
	pseudo_t common_val = NULL;
	bool all_same = true;
	bool any_found = false;
	bool any_entry = false;
	bool created_phi = false;
	unsigned int npreds, i;

	if (!bb->parents || ptr_list_empty((struct ptr_list *)bb->parents)) {
		if (local && zero_store_compatible(NULL, insn->type, insn->size)) {
			assert(insn->src->type != PSEUDO_ARG);
			replace_with_pseudo(insn, value_pseudo(0));
		}
		return false;
	}
	if (!ctx->initialized)
		memop_ctx_init(ctx, ep);
	bi = bb->priv;
	npreds = bi->parent_nr;

	if (npreds > ARRAY_SIZE(preds_buf)) {
		preds = calloc(npreds, sizeof(*preds));
		if (!preds)
			return false;
	} else {
		memset(preds, 0, npreds * sizeof(*preds));
	}

	if (!++ctx->load_gen) {
		for (i = 0; i < ctx->infos_nr; i++)
			ctx->infos[i].scan_gen = 0;
		ctx->load_gen = 1;
	}

	for (i = 0; i < npreds; i++) {
		struct memop_bb_info *pi = &ctx->infos[ctx->parents[bi->parent_off + i]];

		if (!find_pred_dominator(ctx, insn, pi, local, &preds[i]))
			goto out;
		if (preds[i].found) {
			if (!any_found) {
				common_val = preds[i].val;
				any_found = true;
			} else if (preds[i].val != common_val) {
				all_same = false;
			}
		}
		if (preds[i].saw_entry)
			any_entry = true;
	}

	if (!any_found) {
		if (local && any_entry &&
		    zero_store_compatible(NULL, insn->type, insn->size)) {
			assert(insn->src->type != PSEUDO_ARG);
			replace_with_pseudo(insn, value_pseudo(0));
		}
		goto out;
	}

	if (!local && any_entry)
		goto out;

	if (all_same) {
		if (!pseudo_dominates_bb(common_val, bb))
			goto out;
		if (any_entry && pseudo_redefined_in_loop(common_val))
			goto out;
		replace_with_pseudo(insn, common_val);
		repeat_phase |= REPEAT_CSE;
		goto out;
	}

	for (i = 0; i < npreds; i++) {
		if (preds[i].saw_entry)
			goto out;
		if (preds[i].found && preds[i].saw_self)
			goto out;
		if (!preds[i].found && !preds[i].saw_self)
			goto out;
	}

	for (i = 0; i < npreds; i++) {
		pseudo_t val = preds[i].found ? preds[i].val : insn->target;
		struct symbol *ptype = preds[i].found ?
				       preds[i].ptype : insn->type;
		struct instruction *phisrc = alloc_phisrc(val, ptype);
		pseudo_t phi = phisrc->target;

		phisrc->phi_node = insn;
		insert_last_instruction(preds[i].pred, phisrc);
		phi->ident = phi->ident ? : val->ident;
		use_pseudo(insn, phi, add_pseudo(&dominators, phi));
	}
	created_phi = rewrite_load_instruction(insn, dominators);
out:
	if (preds != preds_buf)
		free(preds);
	return created_phi;
}

static void hoist_phi_nodes(struct basic_block *bb)
{
	struct instruction *insn;
	struct instruction_list *hoisted = NULL;
	bool seen_non_phi = false;

	FOR_EACH_PTR(bb->insns, insn) {
		if (!insn->bb)
			continue;
		if (insn->opcode != OP_PHI) {
			seen_non_phi = true;
			continue;
		}
		if (seen_non_phi) {
			DELETE_CURRENT_PTR(insn);
			add_instruction(&hoisted, insn);
		}
	} END_FOR_EACH_PTR(insn);
	if (!hoisted)
		return;
	PACK_PTR_LIST(&bb->insns);
	FOR_EACH_PTR(hoisted, insn) {
		add_phi_node(bb, insn);
	} END_FOR_EACH_PTR(insn);
	free_ptr_list(&hoisted);
}

static void simplify_loads(struct entrypoint *ep, struct memop_ctx *ctx,
			   struct basic_block *bb)
{
	struct instruction *insn;
	bool created_phi = false;

	FOR_EACH_PTR_REVERSE(bb->insns, insn) {
		if (!insn->bb)
			continue;
		if (insn->opcode == OP_LOAD) {
			struct instruction *dom;
			pseudo_t pseudo = insn->src;
			int local = local_pseudo(pseudo);

			if (insn->is_volatile)
				continue;

			if (!has_users(insn->target)) {
				kill_instruction(insn);
				continue;
			}

			RECURSE_PTR_REVERSE(insn, dom) {
				int dominance;
				if (!dom->bb)
					continue;
				dominance = dominates(insn, dom, local);
				if (dominance) {
					/* possible partial dominance? */
					if (dominance < 0)  {
						pseudo_t val;

						if (dom->opcode == OP_LOAD)
							continue;
						if (dom->opcode == OP_STORE &&
						    dom->src == insn->src) {
							val = resolve_stored_subload(
								dom, insn->offset,
								insn->size,
								insn->type);
							if (val)
								replace_with_pseudo(insn, val);
						}
						goto next_load;
					}
					if (!compatible_loads(insn, dom))
						goto next_load;
					/* Yeehaa! Found one! */
					replace_with_pseudo(insn, dom->target);
					goto next_load;
				}
			} END_FOR_EACH_PTR_REVERSE(dom);

			/* OK, go find the parents */
			if (simplify_load_parents(ep, ctx, insn, bb, local))
				created_phi = true;
		}
next_load:
		/* Do the next one */;
	} END_FOR_EACH_PTR_REVERSE(insn);

	if (created_phi)
		hoist_phi_nodes(bb);
}

static bool try_to_kill_store(struct instruction *insn,
			     struct instruction *dom, int local)
{
	int dominance = dominates(insn, dom, local);

	if (dominance) {
		/* possible partial dominance? */
		if (dominance < 0)
			return false;
		if (insn->target == dom->target && insn->bb == dom->bb) {
			// found a memop which makes the store redundant
			kill_instruction_force(insn);
			return false;
		}
		if (dom->opcode == OP_LOAD)
			return false;
		if (dom->is_volatile)
			return false;
		/* Yeehaa! Found one! */
		kill_instruction_force(dom);
	}
	return true;
}

static void kill_dominated_stores(struct basic_block *bb)
{
	struct instruction *insn;

	FOR_EACH_PTR_REVERSE(bb->insns, insn) {
		if (!insn->bb)
			continue;
		if (insn->opcode == OP_STORE) {
			struct basic_block *par;
			struct instruction *dom;
			pseudo_t pseudo = insn->src;
			int local;

			if (!insn->type)
				continue;
			if (insn->is_volatile)
				continue;

			local = local_pseudo(pseudo);
			RECURSE_PTR_REVERSE(insn, dom) {
				if (!dom->bb)
					continue;
				if (!try_to_kill_store(insn, dom, local))
					goto next_store;
			} END_FOR_EACH_PTR_REVERSE(dom);

			/* OK, we should check the parents now */
			FOR_EACH_PTR(bb->parents, par) {

				if (bb_list_size(par->children) != 1)
					goto next_parent;
				FOR_EACH_PTR_REVERSE(par->insns, dom) {
					if (!dom->bb)
						continue;
					if (dom == insn)
						goto next_parent;
					if (!try_to_kill_store(insn, dom, local))
						goto next_parent;
				} END_FOR_EACH_PTR_REVERSE(dom);
next_parent:
				;
			} END_FOR_EACH_PTR(par);
		}
next_store:
		/* Do the next one */;
	} END_FOR_EACH_PTR_REVERSE(insn);
}

void simplify_memops(struct entrypoint *ep)
{
	struct memop_ctx ctx;
	struct basic_block *bb;
	pseudo_t pseudo;

	ctx.initialized = false;
	FOR_EACH_PTR_REVERSE(ep->bbs, bb) {
		simplify_loads(ep, &ctx, bb);
	} END_FOR_EACH_PTR_REVERSE(bb);
	memop_ctx_free(&ctx);

	FOR_EACH_PTR_REVERSE(ep->bbs, bb) {
		kill_dominated_stores(bb);
	} END_FOR_EACH_PTR_REVERSE(bb);

	FOR_EACH_PTR(ep->accesses, pseudo) {
		struct symbol *var = pseudo->sym;
		unsigned long mod;
		if (!var)
			continue;
		mod = var->ctype.modifiers;
		if (mod & (MOD_VOLATILE | MOD_NONLOCAL | MOD_STATIC))
			continue;
		kill_dead_stores(ep, pseudo, local_pseudo(pseudo));
	} END_FOR_EACH_PTR(pseudo);
}
