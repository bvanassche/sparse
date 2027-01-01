/*
 * Register - track pseudo usage, maybe eventually try to do register
 * allocation.
 *
 * Copyright (C) 2004 Linus Torvalds
 */

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "bitmap.h"
#include "liveness.h"
#include "parse.h"
#include "expression.h"
#include "linearize.h"
#include "flow.h"
#include "utils.h"

static void phi_defines(struct instruction * phi_node, pseudo_t target,
	void (*defines)(struct basic_block *, pseudo_t))
{
	pseudo_t phi;
	FOR_EACH_PTR(phi_node->phi_list, phi) {
		struct instruction *def;
		if (phi == VOID)
			continue;
		def = phi->def;
		if (!def || !def->bb)
			continue;
		defines(def->bb, target);
	} END_FOR_EACH_PTR(phi);
}

static void asm_liveness(struct basic_block *bb, struct instruction *insn,
	void (*def)(struct basic_block *, pseudo_t),
	void (*use)(struct basic_block *, pseudo_t))
{
	struct asm_constraint *entry;

	FOR_EACH_PTR(insn->asm_rules->inputs, entry) {
		use(bb, entry->pseudo);
	} END_FOR_EACH_PTR(entry);
		
	FOR_EACH_PTR(insn->asm_rules->outputs, entry) {
		if (entry->is_memory)
			use(bb, entry->pseudo);
		else
			def(bb, entry->pseudo);
	} END_FOR_EACH_PTR(entry);
}

static void track_instruction_usage(struct basic_block *bb, struct instruction *insn,
	void (*def)(struct basic_block *, pseudo_t),
	void (*use)(struct basic_block *, pseudo_t))
{
	pseudo_t pseudo;

	#define USES(x)		use(bb, insn->x)
	#define DEFINES(x)	def(bb, insn->x)

	switch (insn->opcode) {
	case OP_RET:
	case OP_COMPUTEDGOTO:
		USES(src);
		break;

	case OP_CBR:
	case OP_SWITCH:
		USES(cond);
		break;

	/* Binary */
	case OP_BINARY ... OP_BINARY_END:
	case OP_FPCMP ... OP_FPCMP_END:
	case OP_BINCMP ... OP_BINCMP_END:
		USES(src1); USES(src2); DEFINES(target);
		break;

	/* Uni */
	case OP_UNOP ... OP_UNOP_END:
	case OP_SYMADDR:
	case OP_SLICE:
		USES(src); DEFINES(target);
		break;

	case OP_SEL:
		USES(src1); USES(src2); USES(src3); DEFINES(target);
		break;
	
	/* Memory */
	case OP_LOAD:
		USES(src); DEFINES(target);
		break;

	case OP_STORE:
		USES(src); USES(target);
		break;

	case OP_LABEL:
	case OP_SETVAL:
	case OP_SETFVAL:
		DEFINES(target);
		break;

	/* Other */
	case OP_PHI:
		/* Phi-nodes are "backwards" nodes. Their def doesn't matter */
		phi_defines(insn, insn->target, def);
		break;

	case OP_PHISOURCE:
		/*
		 * We don't care about the phi-source define, they get set
		 * up and expanded by the OP_PHI
		 */
		USES(phi_src);
		break;

	case OP_CALL:
		USES(func);
		if (insn->target != VOID)
			DEFINES(target);
		FOR_EACH_PTR(insn->arguments, pseudo) {
			use(bb, pseudo);
		} END_FOR_EACH_PTR(pseudo);
		break;

	case OP_ASM:
		asm_liveness(bb, insn, def, use);
		break;

	case OP_RANGE:
		USES(src1); USES(src2); USES(src3);
		break;

	case OP_BADOP:
	case OP_NOP:
	case OP_CONTEXT:
		break;
	}
}


static int liveness_changed;

static void add_pseudo_exclusive(struct pseudo_list **list, pseudo_t pseudo)
{
	if (!pseudo_in_list(*list, pseudo)) {
		liveness_changed = 1;
		add_pseudo(list, pseudo);
	}
}

static inline int trackable_pseudo(pseudo_t pseudo)
{
	return pseudo && (pseudo->type == PSEUDO_REG || pseudo->type == PSEUDO_ARG);
}

/*
 * We need to clear the liveness information if we 
 * are going to re-run it.
 */
void clear_liveness(struct entrypoint *ep)
{
	struct basic_block *bb;

	FOR_EACH_PTR(ep->bbs, bb) {
		free_ptr_list(&bb->needs);
		free_ptr_list(&bb->defines);
	} END_FOR_EACH_PTR(bb);
}

struct liveness_bb {
	struct basic_block *bb;
	void *saved_priv;
	unsigned int parent_off;
	unsigned int parent_nr;
	unsigned int child_off;
	unsigned int child_nr;
};

struct liveness_ctx {
	pseudo_t *pseudos;
	void **saved_priv;
	unsigned int pseudo_nr;
	unsigned int pseudo_cap;
	struct liveness_bb *bbs;
	unsigned int bb_nr;
	unsigned int *parents;
	unsigned int *children;
	unsigned long *needs;
	unsigned long *defines;
	unsigned int words;
};

static struct liveness_ctx *cur_liveness;

static unsigned int liveness_pseudo_id(struct liveness_ctx *ctx, pseudo_t p)
{
	uintptr_t raw = (uintptr_t)p->priv;

	if (raw && raw <= ctx->pseudo_nr && ctx->pseudos[raw - 1] == p)
		return (unsigned int)(raw - 1);
	if (ctx->pseudo_nr == ctx->pseudo_cap) {
		unsigned int ncap = ctx->pseudo_cap ? ctx->pseudo_cap * 2 : 64;

		if (ncap <= ctx->pseudo_cap ||
		    ncap > SIZE_MAX / sizeof(*ctx->pseudos) ||
		    ncap > SIZE_MAX / sizeof(*ctx->saved_priv))
			die("out of memory");
		ctx->pseudos = realloc(ctx->pseudos, ncap * sizeof(*ctx->pseudos));
		ctx->saved_priv = realloc(ctx->saved_priv,
					  ncap * sizeof(*ctx->saved_priv));
		if (!ctx->pseudos || !ctx->saved_priv)
			die("out of memory");
		ctx->pseudo_cap = ncap;
	}
	ctx->pseudos[ctx->pseudo_nr] = p;
	ctx->saved_priv[ctx->pseudo_nr] = p->priv;
	p->priv = (void *)(uintptr_t)(ctx->pseudo_nr + 1);
	return ctx->pseudo_nr++;
}

static void collect_def(struct basic_block *bb, pseudo_t pseudo)
{
	assert(trackable_pseudo(pseudo));
	liveness_pseudo_id(cur_liveness, pseudo);
	add_pseudo(&bb->defines, pseudo);
}

static void collect_use(struct basic_block *bb, pseudo_t pseudo)
{
	if (trackable_pseudo(pseudo)) {
		struct instruction *def = pseudo->def;

		if (pseudo->type != PSEUDO_REG || def->bb != bb || def->opcode == OP_PHI)
			liveness_pseudo_id(cur_liveness, pseudo);
	}
}

static void mark_def(struct basic_block *bb, pseudo_t pseudo)
{
	struct liveness_ctx *ctx = cur_liveness;
	struct liveness_bb *lbb = bb->priv;
	unsigned int bidx = (unsigned int)(lbb - ctx->bbs);
	unsigned int id = (unsigned int)((uintptr_t)pseudo->priv - 1);

	set_bit(id, ctx->defines + (size_t)bidx * ctx->words);
}

static void mark_use(struct basic_block *bb, pseudo_t pseudo)
{
	if (trackable_pseudo(pseudo)) {
		struct instruction *def = pseudo->def;

		if (pseudo->type != PSEUDO_REG || def->bb != bb || def->opcode == OP_PHI) {
			struct liveness_ctx *ctx = cur_liveness;
			struct liveness_bb *lbb = bb->priv;
			unsigned int bidx = (unsigned int)(lbb - ctx->bbs);
			unsigned int id = (unsigned int)((uintptr_t)pseudo->priv - 1);
			unsigned long *bneeds = ctx->needs + (size_t)bidx * ctx->words;

			if (!test_and_set_bit(id, bneeds))
				add_pseudo(&bb->needs, pseudo);
		}
	}
}

/*
 * Track inter-bb pseudo liveness. The intra-bb case
 * is purely local information.
 */
void track_pseudo_liveness(struct entrypoint *ep)
{
	struct liveness_ctx ctx = { 0 };
	struct basic_block *bb;
	unsigned int i, words, total_edges = 0;
	unsigned int parent_nr = 0, child_nr = 0;
	unsigned long *bits_buf = NULL;
	unsigned int *edge_buf = NULL;
	unsigned long inline_bits[128];

	cur_liveness = &ctx;

	/* Pass 1: collect trackable pseudos, populate bb->defines, count BBs/edges */
	FOR_EACH_PTR(ep->bbs, bb) {
		struct instruction *insn;

		ctx.bb_nr++;
		FOR_EACH_PTR(bb->insns, insn) {
			if (!insn->bb)
				continue;
			assert(insn->bb == bb);
			track_instruction_usage(bb, insn, collect_def, collect_use);
		} END_FOR_EACH_PTR(insn);
	} END_FOR_EACH_PTR(bb);

	if (!ctx.pseudo_nr || !ctx.bb_nr)
		goto out;

	words = LONGS(ctx.pseudo_nr);
	ctx.words = words;
	ctx.bbs = xcalloc(ctx.bb_nr, sizeof(*ctx.bbs));

	i = 0;
	FOR_EACH_PTR(ep->bbs, bb) {
		struct liveness_bb *lbb = &ctx.bbs[i++];

		lbb->bb = bb;
		lbb->saved_priv = bb->priv;
		bb->priv = lbb;
		total_edges += bb_list_size(bb->parents) + bb_list_size(bb->children);
	} END_FOR_EACH_PTR(bb);

	if (total_edges) {
		edge_buf = malloc(total_edges * sizeof(*edge_buf));
		if (!edge_buf)
			die("out of memory");
	}
	ctx.parents = edge_buf;
	ctx.children = edge_buf;
	for (i = 0; i < ctx.bb_nr; i++) {
		struct liveness_bb *lbb = &ctx.bbs[i];
		struct basic_block *rel;

		lbb->parent_off = parent_nr;
		FOR_EACH_PTR(lbb->bb->parents, rel) {
			struct liveness_bb *pbb = rel->priv;

			edge_buf[parent_nr++] = (unsigned int)(pbb - ctx.bbs);
		} END_FOR_EACH_PTR(rel);
		lbb->parent_nr = parent_nr - lbb->parent_off;
	}
	child_nr = parent_nr;
	for (i = 0; i < ctx.bb_nr; i++) {
		struct liveness_bb *lbb = &ctx.bbs[i];
		struct basic_block *rel;

		lbb->child_off = child_nr;
		FOR_EACH_PTR(lbb->bb->children, rel) {
			struct liveness_bb *cbb = rel->priv;

			edge_buf[child_nr++] = (unsigned int)(cbb - ctx.bbs);
		} END_FOR_EACH_PTR(rel);
		lbb->child_nr = child_nr - lbb->child_off;
	}

	{
		size_t total_words = (size_t)2 * ctx.bb_nr * words;

		if (total_words <= ARRAY_SIZE(inline_bits)) {
			memset(inline_bits, 0, total_words * sizeof(*inline_bits));
			ctx.needs = inline_bits;
		} else {
			bits_buf = xcalloc(total_words, sizeof(*bits_buf));
			ctx.needs = bits_buf;
		}
		ctx.defines = ctx.needs + (size_t)ctx.bb_nr * words;
	}

	/* Pass 2: populate per-BB needs/defines bitmaps and initial bb->needs */
	FOR_EACH_PTR(ep->bbs, bb) {
		struct instruction *insn;

		FOR_EACH_PTR(bb->insns, insn) {
			if (!insn->bb)
				continue;
			track_instruction_usage(bb, insn, mark_def, mark_use);
		} END_FOR_EACH_PTR(insn);
	} END_FOR_EACH_PTR(bb);

	/* Fixed-point propagation using word-at-a-time bit operations */
	do {
		liveness_changed = 0;
		for (i = ctx.bb_nr; i-- > 0; ) {
			struct liveness_bb *lbb = &ctx.bbs[i];
			unsigned long *bneeds = ctx.needs + (size_t)i * words;
			unsigned int p, pend = lbb->parent_off + lbb->parent_nr;

			for (p = lbb->parent_off; p < pend; p++) {
				unsigned int pid = ctx.parents[p];
				struct basic_block *pbb = ctx.bbs[pid].bb;
				unsigned long *pdef = ctx.defines + (size_t)pid * words;
				unsigned long *pneed = ctx.needs + (size_t)pid * words;
				unsigned int w;

				for (w = 0; w < words; w++) {
					unsigned long add = bneeds[w] & ~pdef[w] & ~pneed[w];

					if (!add)
						continue;
					pneed[w] |= add;
					liveness_changed = 1;
					do {
						unsigned int bit = __builtin_ctzl(add);
						unsigned int id = w * BITS_IN_LONG + bit;

						add_pseudo(&pbb->needs, ctx.pseudos[id]);
						add &= add - 1;
					} while (add);
				}
			}
		}
	} while (liveness_changed);

	/* Remove the pseudos from the "defines" list that are not live out */
	for (i = 0; i < ctx.bb_nr; i++) {
		struct liveness_bb *lbb = &ctx.bbs[i];
		pseudo_t def;

		if (!lbb->bb->defines)
			continue;
		FOR_EACH_PTR(lbb->bb->defines, def) {
			unsigned int id = (unsigned int)((uintptr_t)def->priv - 1);
			unsigned int c, cend = lbb->child_off + lbb->child_nr;

			for (c = lbb->child_off; c < cend; c++) {
				unsigned int cid = ctx.children[c];

				if (test_bit(id, ctx.needs + (size_t)cid * words))
					goto is_used;
			}
			DELETE_CURRENT_PTR(def);
is_used:
			;
		} END_FOR_EACH_PTR(def);
		PACK_PTR_LIST(&lbb->bb->defines);
	}

out:
	if (ctx.bbs) {
		for (i = 0; i < ctx.bb_nr; i++)
			ctx.bbs[i].bb->priv = ctx.bbs[i].saved_priv;
	}
	for (i = 0; i < ctx.pseudo_nr; i++)
		ctx.pseudos[i]->priv = ctx.saved_priv[i];
	free(bits_buf);
	free(edge_buf);
	free(ctx.bbs);
	free(ctx.saved_priv);
	free(ctx.pseudos);
	cur_liveness = NULL;
}

static void merge_pseudo_list(struct pseudo_list *src, struct pseudo_list **dest)
{
	pseudo_t pseudo;
	FOR_EACH_PTR(src, pseudo) {
		add_pseudo_exclusive(dest, pseudo);
	} END_FOR_EACH_PTR(pseudo);
}

static void track_phi_uses(struct instruction *insn)
{
	pseudo_t phi;
	FOR_EACH_PTR(insn->phi_list, phi) {
		struct instruction *def;
		if (phi == VOID || !phi->def)
			continue;
		def = phi->def;
		assert(def->opcode == OP_PHISOURCE);
	} END_FOR_EACH_PTR(phi);
}

static void track_bb_phi_uses(struct basic_block *bb)
{
	struct instruction *insn;
	FOR_EACH_PTR(bb->insns, insn) {
		if (insn->bb && insn->opcode == OP_PHI)
			track_phi_uses(insn);
	} END_FOR_EACH_PTR(insn);
}

static struct pseudo_list **live_list;
static struct pseudo_list *dead_list;

static void death_def(struct basic_block *bb, pseudo_t pseudo)
{
}

static void death_use(struct basic_block *bb, pseudo_t pseudo)
{
	if (trackable_pseudo(pseudo) && !pseudo_in_list(*live_list, pseudo)) {
		add_pseudo(&dead_list, pseudo);
		add_pseudo(live_list, pseudo);
	}
}

static void track_pseudo_death_bb(struct basic_block *bb)
{
	struct pseudo_list *live = NULL;
	struct basic_block *child;
	struct instruction *insn;

	FOR_EACH_PTR(bb->children, child) {
		merge_pseudo_list(child->needs, &live);
	} END_FOR_EACH_PTR(child);

	live_list = &live;
	FOR_EACH_PTR_REVERSE(bb->insns, insn) {
		if (!insn->bb)
			continue;

		dead_list = NULL;
		track_instruction_usage(bb, insn, death_def, death_use);
		if (dead_list) {
			pseudo_t dead;
			FOR_EACH_PTR(dead_list, dead) {
				struct instruction *deathnote = __alloc_instruction(0);
				deathnote->bb = bb;
				deathnote->opcode = OP_DEATHNOTE;
				deathnote->target = dead;
				INSERT_CURRENT(deathnote, insn);
			} END_FOR_EACH_PTR(dead);
			free_ptr_list(&dead_list);
		}
	} END_FOR_EACH_PTR_REVERSE(insn);
	free_ptr_list(&live);
}

void track_pseudo_death(struct entrypoint *ep)
{
	struct basic_block *bb;

	FOR_EACH_PTR(ep->bbs, bb) {
		track_bb_phi_uses(bb);
	} END_FOR_EACH_PTR(bb);

	FOR_EACH_PTR(ep->bbs, bb) {
		track_pseudo_death_bb(bb);
	} END_FOR_EACH_PTR(bb);
}
