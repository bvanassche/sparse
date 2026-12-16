/*
 * Example trivial client program that uses the sparse library
 * to tokenize, preprocess and parse a C file, and prints out
 * the results.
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
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "parse.h"
#include "symbol.h"
#include "expression.h"
#include "linearize.h"
#include "flow.h"
#include "ptrmap.h"
#include "utils.h"

static int context_increase(struct basic_block *bb, int entry)
{
	int sum = 0;
	struct instruction *insn;

	FOR_EACH_PTR(bb->insns, insn) {
		int val;
		if (!insn->bb)
			continue;
		if (insn->opcode != OP_CONTEXT)
			continue;
		val = insn->increment;
		if (insn->check) {
			int current = sum + entry;
			if (!val) {
				if (!current)
					continue;
			} else if (current >= val)
				continue;
			if (Wcontext)
				warning(insn->pos, "context check failure");
			continue;
		}
		sum += val;
		if (entry + sum < 0)
			return sum;
	} END_FOR_EACH_PTR(insn);
	return sum;
}

static int imbalance(struct entrypoint *ep, struct basic_block *bb, int entry, int exit, const char *why)
{
	if (Wcontext) {
		struct symbol *sym = ep->name;
		warning(bb->pos, "context imbalance in '%s' - %s", show_ident(sym->ident), why);
	}
	return -1;
}

struct cond_context_state {
	int cond_out;
	bool saw_base_out;
	bool saw_cond_out;
	bool all_zero;
	bool all_nonzero;
	struct basic_block *any_exit_bb;
};

static bool is_cleanup_return_tail(struct basic_block *bb)
{
	unsigned long visiting_gen = ++bb_generation;
	unsigned long verified_gen = ++bb_generation;
	struct basic_block *stack_buf[64];
	struct basic_block **stack = stack_buf;
	size_t cap = ARRAY_SIZE(stack_buf);
	size_t sp = 0;
	bool ok = true;

	if (!bb)
		return false;
	stack[sp++] = bb;
	while (sp) {
		struct basic_block *cur = stack[sp - 1];
		struct instruction *insn, *last = NULL;
		struct basic_block *child;

		if (cur->generation == verified_gen) {
			sp--;
			continue;
		}
		if (cur->generation == visiting_gen) {
			cur->generation = verified_gen;
			sp--;
			continue;
		}
		FOR_EACH_PTR(cur->insns, insn) {
			if (!insn->bb)
				continue;
			if (!insn->cleanup &&
			    (insn->opcode == OP_CONTEXT ||
			     insn->opcode == OP_CALL ||
			     insn->opcode == OP_INLINED_CALL ||
			     insn->opcode == OP_ASM)) {
				ok = false;
				goto out;
			}
			last = insn;
		} END_FOR_EACH_PTR(insn);
		if (!last) {
			ok = false;
			goto out;
		}
		if (last->opcode == OP_RET) {
			cur->generation = verified_gen;
			sp--;
			continue;
		}
		if ((last->opcode != OP_BR && last->opcode != OP_CBR) ||
		    !cur->children) {
			ok = false;
			goto out;
		}
		cur->generation = visiting_gen;
		FOR_EACH_PTR(cur->children, child) {
			if (!child || child->generation == visiting_gen) {
				ok = false;
				goto out;
			}
			if (child->generation == verified_gen)
				continue;
			if (sp == cap) {
				size_t new_cap = cap * 2;
				struct basic_block **nb =
					xcalloc(new_cap, sizeof(*nb));

				memcpy(nb, stack, sp * sizeof(*nb));
				if (stack != stack_buf)
					free(stack);
				stack = nb;
				cap = new_cap;
			}
			stack[sp++] = child;
		} END_FOR_EACH_PTR(child);
	}
out:
	if (stack != stack_buf)
		free(stack);
	return ok;
}

struct context_path {
	struct basic_block *bb;
	const struct context_path *prev;
};

struct tail_dep {
	bool is_phi;
	union {
		struct instruction *phi;
		pseudo_t cond;
	};
};

struct tail_state {
	uint64_t hash;
	int entry;
	unsigned int vals_off;
};

struct tail_state_list {
	struct tail_state *items;
	unsigned int nr;
	unsigned int cap;
	struct tail_state_list *next;
};

struct tail_memo {
	struct ptrmap *visited;
	struct ptrmap *overflow_visited;
	struct basic_block *tail_head;
	unsigned long tail_gen;
	struct tail_dep *deps;
	unsigned int nr_deps;
	unsigned int cap_deps;
	unsigned int *scratch;
	unsigned int *vals;
	unsigned int nr_vals;
	unsigned int cap_vals;
	struct tail_state_list *allocs;
};

static int check_exit_edge(struct entrypoint *ep, struct basic_block *tail_from,
			   const struct context_path *path,
			   int entry, int exit, struct cond_context_state *cs);
static int return_truth_on_edge(pseudo_t val, const struct context_path *path,
				int depth);
static int known_cond_on_edge(pseudo_t cond, const struct context_path *path);
static int resolve_phi_truth_on_edge(struct instruction *def,
				     const struct context_path *path,
				     int depth);

static void add_tail_dep(struct tail_memo *memo, bool is_phi, void *ptr)
{
	unsigned int i;

	for (i = 0; i < memo->nr_deps; i++) {
		if (memo->deps[i].is_phi == is_phi &&
		    (is_phi ? (void *)memo->deps[i].phi :
			      (void *)memo->deps[i].cond) == ptr)
			return;
	}
	if (memo->nr_deps == memo->cap_deps) {
		unsigned int ncap = memo->cap_deps ? memo->cap_deps * 2 : 16;
		struct tail_dep *nd = xcalloc(ncap, sizeof(*nd));

		if (memo->nr_deps)
			memcpy(nd, memo->deps, memo->nr_deps * sizeof(*nd));
		free(memo->deps);
		memo->deps = nd;
		memo->cap_deps = ncap;
	}
	memo->deps[memo->nr_deps].is_phi = is_phi;
	if (is_phi)
		memo->deps[memo->nr_deps].phi = ptr;
	else
		memo->deps[memo->nr_deps].cond = ptr;
	memo->nr_deps++;
}

static void collect_tail_deps_val(struct tail_memo *memo,
				  struct ptrmap *cbr_conds,
				  struct basic_block *q_bb,
				  pseudo_t val, int depth)
{
	struct basic_block *cbr_bb;
	struct instruction *def;

	if (!val || val == VOID || depth > 8 || val->type == PSEUDO_VAL)
		return;

	cbr_bb = __ptrmap_lookup(cbr_conds, val);
	if (cbr_bb && (cbr_bb == (void *)1 || cbr_bb != q_bb))
		add_tail_dep(memo, false, val);

	if (val->type != PSEUDO_REG && val->type != PSEUDO_PHI)
		return;
	def = val->def;
	if (!def)
		return;

	switch (def->opcode) {
	case OP_PHI: {
		pseudo_t phi;

		if (def->bb && def->bb->generation == memo->tail_gen)
			add_tail_dep(memo, true, def);
		FOR_EACH_PTR(def->phi_list, phi) {
			if (phi && phi != VOID && phi->def)
				collect_tail_deps_val(memo, cbr_conds, q_bb,
						      phi->def->phi_src,
						      depth + 1);
		} END_FOR_EACH_PTR(phi);
		break;
	}
	case OP_PHISOURCE:
		collect_tail_deps_val(memo, cbr_conds, q_bb, def->phi_src,
				      depth + 1);
		break;
	case OP_ZEXT:
	case OP_SEXT:
		if (def->orig_type && def->size >= def->orig_type->bit_size)
			collect_tail_deps_val(memo, cbr_conds, q_bb, def->src,
					      depth + 1);
		break;
	case OP_SET_EQ:
	case OP_SET_NE:
		if (def->src2 && def->src2->type == PSEUDO_VAL &&
		    def->src2->value == 0)
			collect_tail_deps_val(memo, cbr_conds, q_bb, def->src1,
					      depth + 1);
		break;
	case OP_SEL:
		collect_tail_deps_val(memo, cbr_conds, q_bb, def->cond,
				      depth + 1);
		collect_tail_deps_val(memo, cbr_conds, q_bb, def->src2,
				      depth + 1);
		collect_tail_deps_val(memo, cbr_conds, q_bb, def->src3,
				      depth + 1);
		break;
	default:
		break;
	}
}

static void init_tail_memo(struct tail_memo *memo, struct basic_block *tail_head)
{
	struct basic_block *stack_buf[64], *blocks_buf[64];
	struct basic_block **stack = stack_buf, **blocks = blocks_buf;
	size_t scap = ARRAY_SIZE(stack_buf), bcap = ARRAY_SIZE(blocks_buf);
	size_t sp = 0, bnr = 0, i;
	struct ptrmap *cbr_conds = NULL;

	memset(memo, 0, sizeof(*memo));
	memo->tail_head = tail_head;
	memo->tail_gen = ++bb_generation;

	tail_head->generation = memo->tail_gen;
	stack[sp++] = tail_head;
	while (sp) {
		struct basic_block *cur = stack[--sp];
		struct instruction *last = last_instruction(cur->insns);
		struct basic_block *child;

		if (bnr == bcap) {
			size_t ncap = bcap * 2;
			struct basic_block **nb = xcalloc(ncap, sizeof(*nb));

			memcpy(nb, blocks, bnr * sizeof(*nb));
			if (blocks != blocks_buf)
				free(blocks);
			blocks = nb;
			bcap = ncap;
		}
		blocks[bnr++] = cur;

		if (last && last->opcode == OP_CBR &&
		    last->bb_true != last->bb_false && last->cond) {
			void *prev = __ptrmap_lookup(cbr_conds, last->cond);

			if (!prev)
				__ptrmap_update(&cbr_conds, last->cond, cur);
			else if (prev != cur)
				__ptrmap_update(&cbr_conds, last->cond,
						(void *)1);
		}
		FOR_EACH_PTR(cur->children, child) {
			if (!child || child->generation == memo->tail_gen)
				continue;
			child->generation = memo->tail_gen;
			if (sp == scap) {
				size_t ncap = scap * 2;
				struct basic_block **ns =
					xcalloc(ncap, sizeof(*ns));

				memcpy(ns, stack, sp * sizeof(*ns));
				if (stack != stack_buf)
					free(stack);
				stack = ns;
				scap = ncap;
			}
			stack[sp++] = child;
		} END_FOR_EACH_PTR(child);
	}

	for (i = 0; i < bnr; i++) {
		struct basic_block *u = blocks[i];
		struct instruction *last = last_instruction(u->insns);

		if (!last)
			continue;
		if (last->opcode == OP_CBR && last->bb_true != last->bb_false)
			collect_tail_deps_val(memo, cbr_conds, u, last->cond, 0);
		else if (last->opcode == OP_RET && last->src &&
			 last->src != VOID)
			collect_tail_deps_val(memo, cbr_conds, u, last->src, 0);
	}
	if (memo->nr_deps)
		memo->scratch = xcalloc(memo->nr_deps, sizeof(*memo->scratch));

	if (stack != stack_buf)
		free(stack);
	if (blocks != blocks_buf)
		free(blocks);
}

static void free_tail_memo(struct tail_memo *memo)
{
	struct tail_state_list *sl = memo->allocs;

	while (sl) {
		struct tail_state_list *next = sl->next;

		free(sl->items);
		free(sl);
		sl = next;
	}
	free(memo->deps);
	free(memo->scratch);
	free(memo->vals);
}

static uint64_t compute_tail_state(const struct tail_memo *memo,
				   const struct context_path *step,
				   int entry, unsigned int *codes)
{
	uint64_t h = 14695981039346656037ULL;
	unsigned int i;

	h ^= (uint64_t)(unsigned int)entry;
	h *= 1099511628211ULL;
	for (i = 0; i < memo->nr_deps; i++) {
		unsigned int code = 0;

		if (!memo->deps[i].is_phi) {
			int t = known_cond_on_edge(memo->deps[i].cond, step);

			code = (unsigned int)(t + 1);
		} else {
			struct instruction *def = memo->deps[i].phi;
			const struct context_path *s;
			bool found_def = false;
			int t = -1;

			for (s = step; s; s = s->prev) {
				if (s->bb == def->bb) {
					found_def = true;
					break;
				}
				if (s->bb == memo->tail_head)
					break;
			}
			if (found_def)
				t = resolve_phi_truth_on_edge(def, step, 0);
			if (t >= 0) {
				code = (unsigned int)(t + 1);
			} else {
				const struct context_path *cur =
					found_def ? s->prev : step;

				for (; cur; cur = cur->prev) {
					pseudo_t phi;
					unsigned int arm = 0;
					bool matched = false;

					FOR_EACH_PTR(def->phi_list, phi) {
						if (phi && phi != VOID &&
						    phi->def &&
						    phi->def->bb == cur->bb) {
							code = 3 + arm;
							matched = true;
							break;
						}
						arm++;
					} END_FOR_EACH_PTR(phi);
					if (matched ||
					    cur->bb == memo->tail_head)
						break;
				}
			}
		}
		codes[i] = code;
		h ^= code;
		h *= 1099511628211ULL;
	}
	return h;
}

static bool tail_memo_check_or_add(struct tail_memo *memo,
				   struct basic_block *bb,
				   const struct context_path *step,
				   int entry)
{
	struct ptrmap **map;
	struct tail_state_list *sl;
	unsigned int i, vals_off = 0;
	uint64_t h;

	if (!memo->nr_deps && entry >= 0 &&
	    entry < (int)(sizeof(uintptr_t) * 8)) {
		uintptr_t mask = (uintptr_t)__ptrmap_lookup(memo->visited, bb);
		uintptr_t bit = (uintptr_t)1 << entry;

		if (mask & bit)
			return true;
		__ptrmap_update(&memo->visited, bb, (void *)(mask | bit));
		return false;
	}
	map = memo->nr_deps ? &memo->visited : &memo->overflow_visited;
	h = compute_tail_state(memo, step, entry, memo->scratch);
	sl = __ptrmap_lookup(*map, bb);
	if (sl) {
		for (i = 0; i < sl->nr; i++) {
			const struct tail_state *s = &sl->items[i];

			if (s->hash == h && s->entry == entry &&
			    (!memo->nr_deps ||
			     !memcmp(&memo->vals[s->vals_off], memo->scratch,
				     memo->nr_deps * sizeof(*memo->vals))))
				return true;
		}
	} else {
		sl = xcalloc(1, sizeof(*sl));
		sl->cap = 4;
		sl->items = xcalloc(sl->cap, sizeof(*sl->items));
		sl->next = memo->allocs;
		memo->allocs = sl;
		__ptrmap_update(map, bb, sl);
	}
	if (memo->nr_deps) {
		if (memo->nr_vals + memo->nr_deps > memo->cap_vals) {
			unsigned int ncap = memo->cap_vals ?
				memo->cap_vals * 2 : 64;
			unsigned int *nv;

			while (ncap < memo->nr_vals + memo->nr_deps)
				ncap *= 2;
			nv = xcalloc(ncap, sizeof(*nv));
			if (memo->nr_vals)
				memcpy(nv, memo->vals,
				       memo->nr_vals * sizeof(*nv));
			free(memo->vals);
			memo->vals = nv;
			memo->cap_vals = ncap;
		}
		vals_off = memo->nr_vals;
		memcpy(&memo->vals[vals_off], memo->scratch,
		       memo->nr_deps * sizeof(*memo->vals));
		memo->nr_vals += memo->nr_deps;
	}
	if (sl->nr == sl->cap) {
		unsigned int ncap = sl->cap * 2;
		struct tail_state *ni = xcalloc(ncap, sizeof(*ni));

		memcpy(ni, sl->items, sl->nr * sizeof(*ni));
		free(sl->items);
		sl->items = ni;
		sl->cap = ncap;
	}
	sl->items[sl->nr++] = (struct tail_state){
		.hash = h,
		.entry = entry,
		.vals_off = vals_off,
	};
	return false;
}

static int check_cleanup_return_tail(struct entrypoint *ep,
				     struct basic_block *tail_from,
				     struct basic_block *bb,
				     const struct context_path *parent,
				     int entry, int exit,
				     struct cond_context_state *cs,
				     struct tail_memo *memo)
{
	struct context_path step = {
		.bb = bb,
		.prev = parent,
	};
	struct instruction *last = last_instruction(bb->insns);
	struct basic_block *child;

	entry += context_increase(bb, entry);
	if (entry < 0)
		return imbalance(ep, bb, entry, exit, "unexpected unlock");
	if (last->opcode == OP_RET)
		return check_exit_edge(ep, tail_from, &step, entry, exit, cs);
	if (tail_memo_check_or_add(memo, bb, &step, entry))
		return 0;
	struct basic_block *only_child = NULL;

	if (last->opcode == OP_CBR && last->bb_true != last->bb_false) {
		int truth = return_truth_on_edge(last->cond, &step, 0);
		if (truth == 1)
			only_child = last->bb_true;
		else if (truth == 0)
			only_child = last->bb_false;
	}
	FOR_EACH_PTR(bb->children, child) {
		if (only_child && child != only_child)
			continue;
		if (check_cleanup_return_tail(ep, tail_from, child, &step,
					      entry, exit, cs, memo))
			return -1;
	} END_FOR_EACH_PTR(child);
	return 0;
}

static int known_cond_on_edge(pseudo_t cond, const struct context_path *path)
{
	struct instruction *def = NULL;
	const struct context_path *p;

	if (cond->type == PSEUDO_REG || cond->type == PSEUDO_PHI)
		def = cond->def;
	for (p = path; p && p->prev; p = p->prev) {
		struct basic_block *from = p->prev->bb;
		struct basic_block *to = p->bb;
		struct instruction *br = last_instruction(from->insns);

		if (br && br->opcode == OP_CBR && br->cond == cond &&
		    br->bb_true != br->bb_false) {
			if (to == br->bb_true)
				return 1;
			if (to == br->bb_false)
				return 0;
		}
		if (def && from == def->bb)
			break;
	}
	return -1;
}

static int return_truth_on_edge(pseudo_t val, const struct context_path *path,
				int depth);

static bool bb_in_path_after(const struct basic_block *bb,
			     const struct context_path *path,
			     const struct context_path *after)
{
	const struct context_path *p;

	for (p = path; p && p != after; p = p->prev) {
		if (p->bb == bb)
			return true;
	}
	return false;
}

static bool val_invariant_after(pseudo_t val, const struct context_path *path,
				const struct context_path *after, int depth)
{
	struct instruction *def;

	if (!val || val == VOID || depth > 8)
		return false;
	if (val->type == PSEUDO_VAL || val->type == PSEUDO_ARG ||
	    val->type == PSEUDO_SYM)
		return true;
	if (val->type != PSEUDO_REG && val->type != PSEUDO_PHI)
		return false;
	def = val->def;
	if (!def)
		return true;
	if (def->bb && bb_in_path_after(def->bb, path, after))
		return false;

	switch (def->opcode) {
	case OP_PHISOURCE:
		return val_invariant_after(def->phi_src, path, after,
					   depth + 1);
	case OP_ZEXT:
	case OP_SEXT:
		return val_invariant_after(def->src, path, after, depth + 1);
	case OP_SET_EQ:
	case OP_SET_NE:
		return val_invariant_after(def->src1, path, after, depth + 1);
	case OP_SEL:
		return val_invariant_after(def->cond, path, after, depth + 1) &&
		       val_invariant_after(def->src2, path, after, depth + 1) &&
		       val_invariant_after(def->src3, path, after, depth + 1);
	default:
		return true;
	}
}

static int resolve_phi_truth_on_edge(struct instruction *def,
				     const struct context_path *path,
				     int depth)
{
	const struct context_path *s;
	const struct context_path *cur;

	for (s = path; s; s = s->prev) {
		if (s->bb == def->bb)
			break;
	}
	if (!s)
		return -1;
	for (cur = s->prev; cur; cur = cur->prev) {
		pseudo_t phi;
		FOR_EACH_PTR(def->phi_list, phi) {
			pseudo_t src;

			if (!phi || phi == VOID || !phi->def)
				continue;
			if (phi->def->bb != cur->bb)
				continue;
			src = phi->def->phi_src;
			return return_truth_on_edge(src,
						    val_invariant_after(src, path, s, 0) ? path : s,
						    depth + 1);
		} END_FOR_EACH_PTR(phi);
		if (ptr_list_size((struct ptr_list *)cur->bb->parents) != 1)
			break;
	}
	return -1;
}

static int return_truth_on_edge(pseudo_t val, const struct context_path *path,
				int depth)
{
	struct instruction *def;
	int known;

	if (!val || val == VOID || depth > 8)
		return -1;
	if (val->type == PSEUDO_VAL)
		return val->value != 0 ? 1 : 0;

	known = known_cond_on_edge(val, path);
	if (known >= 0)
		return known;

	if (val->type != PSEUDO_REG && val->type != PSEUDO_PHI)
		return -1;
	def = val->def;
	if (!def)
		return -1;

	switch (def->opcode) {
	case OP_PHI:
		return resolve_phi_truth_on_edge(def, path, depth);
	case OP_PHISOURCE:
		return return_truth_on_edge(def->phi_src, path, depth + 1);
	case OP_ZEXT:
	case OP_SEXT:
		if (def->orig_type && def->size >= def->orig_type->bit_size)
			return return_truth_on_edge(def->src, path, depth + 1);
		return -1;
	case OP_SET_EQ:
		if (def->src2 && def->src2->type == PSEUDO_VAL && def->src2->value == 0) {
			int t = return_truth_on_edge(def->src1, path, depth + 1);
			return t >= 0 ? !t : -1;
		}
		return -1;
	case OP_SET_NE:
		if (def->src2 && def->src2->type == PSEUDO_VAL && def->src2->value == 0)
			return return_truth_on_edge(def->src1, path, depth + 1);
		return -1;
	case OP_SEL: {
		int ct = return_truth_on_edge(def->cond, path, depth + 1);
		int tt, ft;
		if (ct == 1)
			return return_truth_on_edge(def->src2, path, depth + 1);
		if (ct == 0)
			return return_truth_on_edge(def->src3, path, depth + 1);
		tt = return_truth_on_edge(def->src2, path, depth + 1);
		ft = return_truth_on_edge(def->src3, path, depth + 1);
		return (tt >= 0 && tt == ft) ? tt : -1;
	}
	default:
		return -1;
	}
}

static int check_exit_edge(struct entrypoint *ep, struct basic_block *tail_from,
			   const struct context_path *path,
			   int entry, int exit, struct cond_context_state *cs)
{
	struct basic_block *ret_bb = path->bb;
	struct instruction *ret_insn = last_instruction(ret_bb->insns);
	struct basic_block *diag_bb = tail_from ? tail_from : ret_bb;
	int truth;

	if (!cs || !cs->cond_out)
		return entry != exit ? imbalance(ep, ret_bb, entry, exit, "wrong count at exit") : 0;

	if (!ret_insn->src || ret_insn->src == VOID)
		return imbalance(ep, diag_bb, entry, exit + cs->cond_out, "wrong count at exit");

	truth = return_truth_on_edge(ret_insn->src, path, 0);
	if (!cs->any_exit_bb)
		cs->any_exit_bb = diag_bb;
	if (entry == exit)
		cs->saw_base_out = true;
	if (entry == exit + cs->cond_out)
		cs->saw_cond_out = true;
	if (truth != 0)
		cs->all_zero = false;
	if (truth != 1)
		cs->all_nonzero = false;

	if (truth == 0)
		return entry != exit ? imbalance(ep, diag_bb, entry, exit, "wrong count at exit") : 0;
	if (truth == 1)
		return entry != exit + cs->cond_out ?
			imbalance(ep, diag_bb, entry, exit + cs->cond_out, "wrong count at exit") : 0;
	if (entry != exit && entry != exit + cs->cond_out)
		return imbalance(ep, diag_bb, entry, exit, "wrong count at exit");
	return 0;
}

static int check_bb_context(struct entrypoint *ep, struct basic_block *bb,
			    const struct context_path *parent,
			    int entry, int exit, struct cond_context_state *cs);

static int check_children(struct entrypoint *ep, struct basic_block *bb,
			  const struct context_path *path,
			  int entry, int exit, struct cond_context_state *cs)
{
	struct instruction *insn;
	struct basic_block *child;

	insn = last_instruction(bb->insns);
	if (!insn)
		return 0;
	if (insn->opcode == OP_RET)
		return check_exit_edge(ep, NULL, path, entry, exit, cs);

	FOR_EACH_PTR(bb->children, child) {
		if (cs && cs->cond_out && is_cleanup_return_tail(child)) {
			struct tail_memo memo;
			int ret;

			init_tail_memo(&memo, child);
			ret = check_cleanup_return_tail(ep, bb, child, path,
							entry, exit, cs, &memo);
			free_tail_memo(&memo);
			if (ret)
				return -1;
			continue;
		}
		if (check_bb_context(ep, child, path, entry, exit, cs))
			return -1;
	} END_FOR_EACH_PTR(child);
	return 0;
}

static int check_bb_context(struct entrypoint *ep, struct basic_block *bb,
			    const struct context_path *parent,
			    int entry, int exit, struct cond_context_state *cs)
{
	struct context_path step = {
		.bb = bb,
		.prev = parent,
	};

	if (!bb)
		return 0;
	if (bb->context == entry)
		return 0;

	/* Now that's not good.. */
	if (bb->context >= 0)
		return imbalance(ep, bb, entry, bb->context, "different lock contexts for basic block");

	bb->context = entry;
	entry += context_increase(bb, entry);
	if (entry < 0)
		return imbalance(ep, bb, entry, exit, "unexpected unlock");

	return check_children(ep, bb, &step, entry, exit, cs);
}

static void check_cast_instruction(struct instruction *insn)
{
	struct symbol *orig_type = insn->orig_type;
	if (orig_type && orig_type->bit_size >= 0) {
		int old = is_bitint_type(orig_type) ?
			  effective_int_width(orig_type) : orig_type->bit_size;
		int new = (insn->type && is_bitint_type(insn->type)) ?
			  effective_int_width(insn->type) : insn->size;
		int oldsigned = is_bitint_type(orig_type) ?
				is_signed_type(orig_type) :
				(orig_type->ctype.modifiers & MOD_SIGNED) != 0;
		int newsigned = insn->opcode == OP_SEXT;

		if (new > old) {
			if (oldsigned == newsigned)
				return;
			if (newsigned)
				return;
			warning(insn->pos, "cast loses sign");
			return;
		}
		if (new < old) {
			warning(insn->pos, "cast drops bits");
			return;
		}
		if (oldsigned == newsigned) {
			warning(insn->pos, "cast wasn't removed");
			return;
		}
		warning(insn->pos, "cast changes sign");
	}
}

static void check_range_instruction(struct instruction *insn)
{
	warning(insn->pos, "value out of range");
}

static void check_byte_count(struct instruction *insn, pseudo_t count)
{
	if (!count)
		return;
	if (count->type == PSEUDO_VAL) {
		unsigned long long val = count->value;
		if (Wmemcpy_max_count && val > fmemcpy_max_count)
			warning(insn->pos, "%s with byte count of %llu",
				show_ident(insn->func->sym->ident), val);
		return;
	}
	/* OK, we could try to do the range analysis here */
}

static void check_memset(struct instruction *insn)
{
	check_byte_count(insn, ptr_list_nth(insn->arguments, 2));
}

#define check_memcpy check_memset
#define check_ctu check_memset
#define check_cfu check_memset

struct checkfn {
	struct ident *id;
	void (*check)(struct instruction *insn);
};

static void check_call_instruction(struct instruction *insn)
{
	pseudo_t fn = insn->func;
	struct ident *ident;
	static const struct checkfn check_fn[] = {
		{ &memset_ident, check_memset },
		{ &memcpy_ident, check_memcpy },
		{ &copy_to_user_ident, check_ctu },
		{ &copy_from_user_ident, check_cfu },
	};
	int i;

	if (fn->type != PSEUDO_SYM)
		return;
	ident = fn->sym->ident;
	if (!ident)
		return;
	for (i = 0; i < ARRAY_SIZE(check_fn); i++) {
		if (check_fn[i].id != ident)
			continue;
		check_fn[i].check(insn);
		break;
	}
}

static void check_one_instruction(struct instruction *insn)
{
	switch (insn->opcode) {
	case OP_SEXT: case OP_ZEXT:
	case OP_TRUNC:
		if (verbose)
			check_cast_instruction(insn);
		break;
	case OP_RANGE:
		check_range_instruction(insn);
		break;
	case OP_CALL:
		check_call_instruction(insn);
		break;
	default:
		break;
	}
}

static void check_bb_instructions(struct basic_block *bb)
{
	struct instruction *insn;
	FOR_EACH_PTR(bb->insns, insn) {
		if (!insn->bb)
			continue;
		check_one_instruction(insn);
	} END_FOR_EACH_PTR(insn);
}

static void check_instructions(struct entrypoint *ep)
{
	struct basic_block *bb;
	FOR_EACH_PTR(ep->bbs, bb) {
		bb->context = -1;
		check_bb_instructions(bb);
	} END_FOR_EACH_PTR(bb);
}

static void check_context(struct entrypoint *ep)
{
	struct symbol *sym = ep->name;
	struct context *context;
	unsigned int in_context = 0, out_context = 0;

	if (Wuninitialized && verbose && ep->entry->bb->needs) {
		pseudo_t pseudo;
		FOR_EACH_PTR(ep->entry->bb->needs, pseudo) {
			if (pseudo->type != PSEUDO_ARG)
				warning(sym->pos, "%s: possible uninitialized variable (%s)",
					show_ident(sym->ident), show_pseudo(pseudo));
		} END_FOR_EACH_PTR(pseudo);
	}

	check_instructions(ep);

	struct cond_context_state cs = {
		.all_zero = true,
		.all_nonzero = true,
	};

	FOR_EACH_PTR(sym->ctype.contexts, context) {
		int in = context->in;
		int out = context->out;

		if (in > 0)
			in_context += in;
		if (out > 0)
			out_context += out;
		else if (out < 0)
			cs.cond_out += -out;
	} END_FOR_EACH_PTR(context);
	if (!check_bb_context(ep, ep->entry->bb, NULL, in_context, out_context, &cs) &&
	    cs.cond_out > 0 && cs.any_exit_bb) {
		if ((!cs.all_zero && !cs.saw_cond_out) ||
		    (!cs.all_nonzero && !cs.saw_base_out))
			imbalance(ep, cs.any_exit_bb, in_context,
				  out_context + cs.cond_out, "wrong count at exit");
	}
}

/* list_compound_symbol - symbol info for arrays, structures, unions */
static void list_compound_symbol(struct symbol *sym)
{
	struct symbol *base;

	/* Only show symbols that have a positive size */
	if (sym->bit_size <= 0)
		return;
	if (!sym->ctype.base_type)
		return;
	/* Don't show unnamed types */
	if (!sym->ident)
		return;

	if (sym->type == SYM_NODE)
		base = sym->ctype.base_type;
	else
		base = sym;
	switch (base->type) {
	case SYM_STRUCT: case SYM_UNION: case SYM_ARRAY:
		break;
	default:
		return;
	}

	info(sym->pos, "%s: compound size %u, alignment %lu",
		show_typename(sym),
		bits_to_bytes(sym->bit_size),
		sym->ctype.alignment);
}

static void check_symbols(struct symbol_list *list)
{
	struct symbol *sym;

	FOR_EACH_PTR(list, sym) {
		struct entrypoint *ep;

		start_symbol_expansion();
		expand_symbol(sym);
		ep = linearize_symbol(sym);
		if (ep && ep->entry) {
			if (dbg_entry)
				show_entry(ep);

			check_context(ep);
		}
		if (dbg_compound)
			list_compound_symbol(sym);
	} END_FOR_EACH_PTR(sym);

	if (Wsparse_error && die_if_error)
		exit(1);
}

int main(int argc, char **argv)
{
	struct string_list *filelist = NULL;
	char *file;

	// by default ignore -o <file>
	do_output = 0;

	// Expand, linearize and show it.
	check_symbols(sparse_initialize(argc, argv, &filelist));
	FOR_EACH_PTR(filelist, file) {
		check_symbols(sparse(file));
	} END_FOR_EACH_PTR(file);

	report_stats();
	return 0;
}
