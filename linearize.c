/*
 * Linearize - walk the statement tree (but _not_ the expressions)
 * to generate a linear version of it and the basic blocks. 
 *
 * NOTE! We're not interested in the actual sub-expressions yet,
 * even though they can generate conditional branches and
 * subroutine calls. That's all "local" behaviour.
 *
 * Copyright (C) 2004 Linus Torvalds
 * Copyright (C) 2004 Christopher Li
 */

#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <limits.h>
#include <assert.h>

#include "parse.h"
#include "expression.h"
#include "linearize.h"
#include "optimize.h"
#include "flow.h"
#include "ieee754.h"
#include "target.h"
#include "utils.h"

static pseudo_t linearize_statement(struct entrypoint *ep, struct statement *stmt);
static pseudo_t linearize_expression(struct entrypoint *ep, struct expression *expr);

static pseudo_t add_unop(struct entrypoint *ep, struct symbol *ctype, int op, pseudo_t src);
static pseudo_t add_cast(struct entrypoint *ep, struct symbol *to, struct symbol *from, int op, pseudo_t src);
static pseudo_t add_binary_op(struct entrypoint *ep, struct symbol *ctype, int op, pseudo_t left, pseudo_t right);
static pseudo_t linearize_one_symbol(struct entrypoint *ep, struct symbol *sym);

static int get_cast_opcode(struct symbol *dst, struct symbol *src);
static pseudo_t cast_pseudo(struct entrypoint *ep, pseudo_t src, struct symbol *from, struct symbol *to);
static inline pseudo_t add_convert_to_bool(struct entrypoint *ep, pseudo_t src, struct symbol *type);

struct pseudo void_pseudo = {};

static struct position current_pos;

ALLOCATOR(pseudo_user, "pseudo_user");
ALLOCATOR(deferred_warning, "deferred_warning");

void defer_warning(struct basic_block *bb, struct position pos, const char *msg,
		   struct position info_pos, const char *info_msg)
{
	struct deferred_warning *w = __alloc_deferred_warning(0);

	w->pos = pos;
	w->info_pos = info_pos;
	w->msg = msg;
	w->info_msg = info_msg;
	add_ptr_list(&bb->deferred_warnings, w);
}

void move_deferred_warnings(struct basic_block *dst, struct basic_block *src)
{
	if (!src->deferred_warnings)
		return;
	concat_ptr_list((struct ptr_list *)src->deferred_warnings,
			(struct ptr_list **)&dst->deferred_warnings);
	free_ptr_list(&src->deferred_warnings);
}

void free_deferred_warnings(struct basic_block *bb)
{
	free_ptr_list(&bb->deferred_warnings);
}

static struct instruction *alloc_instruction(int opcode, int size)
{
	struct instruction * insn = __alloc_instruction(0);
	insn->opcode = opcode;
	insn->size = size;
	insn->pos = current_pos;
	return insn;
}

static inline int type_size(struct symbol *type)
{
	return type ? type->bit_size > 0 ? type->bit_size : 0 : 0;
}

static struct instruction *alloc_typed_instruction(int opcode, struct symbol *type)
{
	struct instruction *insn = alloc_instruction(opcode, type_size(type));
	insn->type = type;
	return insn;
}

static struct entrypoint *alloc_entrypoint(void)
{
	return __alloc_entrypoint(0);
}

static struct basic_block *alloc_basic_block(struct entrypoint *ep, struct position pos)
{
	static int nr;
	struct basic_block *bb = __alloc_basic_block(0);
	bb->pos = pos;
	bb->ep = ep;
	bb->nr = nr++;
	return bb;
}

static struct multijmp *alloc_multijmp(struct basic_block *target,
				       long long begin, long long end,
				       unsigned long long begin_hi,
				       unsigned long long end_hi,
				       bool is_default, bool is_signed)
{
	struct multijmp *multijmp = __alloc_multijmp(0);
	multijmp->target = target;
	multijmp->begin = begin;
	multijmp->end = end;
	multijmp->begin_hi = begin_hi;
	multijmp->end_hi = end_hi;
	multijmp->is_default = is_default;
	multijmp->is_signed = is_signed;
	return multijmp;
}

const char *show_label(struct basic_block *bb)
{
	static int n;
	static char buffer[4][16];
	char *buf = buffer[3 & ++n];

	if (!bb)
		return ".L???";
	snprintf(buf, 16, ".L%u", bb->nr);
	return buf;
}

const char *show_pseudo(pseudo_t pseudo)
{
	static int n;
	static char buffer[4][256];
	char *buf;
	int i;

	if (!pseudo)
		return "no pseudo";
	if (pseudo == VOID)
		return "VOID";
	buf = buffer[3 & ++n];
	switch(pseudo->type) {
	case PSEUDO_SYM: {
		struct symbol *sym = pseudo->sym;
		struct expression *expr;

		if (!sym) {
			snprintf(buf, sizeof(buffer[0]), "<bad symbol>");
			break;
		}
		if (sym->bb_target) {
			snprintf(buf, sizeof(buffer[0]), "%s", show_label(sym->bb_target));
			break;
		}
		if (sym->ident) {
			snprintf(buf, sizeof(buffer[0]), "%s", show_ident(sym->ident));
			break;
		}
		expr = sym->initializer;
		snprintf(buf, sizeof(buffer[0]), "<anon symbol:%p>", verbose ? sym : NULL);
		if (expr) {
			switch (expr->type) {
			case EXPR_VALUE:
				snprintf(buf, sizeof(buffer[0]), "<symbol value: %lld>", expr->value);
				break;
			case EXPR_STRING:
				return show_string(expr->string);
			default:
				break;
			}
		}
		break;
	}
	case PSEUDO_REG:
		i = snprintf(buf, sizeof(buffer[0]), "%%r%d", pseudo->nr);
		if (pseudo->ident && i < (int)sizeof(buffer[0]))
			snprintf(buf+i, sizeof(buffer[0]) - i, "(%s)", show_ident(pseudo->ident));
		break;
	case PSEUDO_VAL: {
		long long value = pseudo->value;
		if (value > 1000 || value < -1000)
			snprintf(buf, sizeof(buffer[0]), "$%#llx", value);
		else
			snprintf(buf, sizeof(buffer[0]), "$%lld", value);
		break;
	}
	case PSEUDO_ARG:
		snprintf(buf, sizeof(buffer[0]), "%%arg%d", pseudo->nr);
		break;
	case PSEUDO_PHI:
		i = snprintf(buf, sizeof(buffer[0]), "%%phi%d", pseudo->nr);
		if (pseudo->ident && i < (int)sizeof(buffer[0]))
			snprintf(buf+i, sizeof(buffer[0]) - i, "(%s)", show_ident(pseudo->ident));
		break;
	case PSEUDO_UNDEF:
		return "UNDEF";
	default:
		snprintf(buf, sizeof(buffer[0]), "<bad pseudo type %d>", pseudo->type);
	}
	return buf;
}

static const char *opcodes[] = {
	[OP_BADOP] = "bad_op",

	/* Fn entrypoint */
	[OP_ENTRY] = "<entry-point>",

	/* Terminator */
	[OP_RET] = "ret",
	[OP_BR] = "br",
	[OP_CBR] = "cbr",
	[OP_SWITCH] = "switch",
	[OP_UNREACH] = "unreachable",
	[OP_COMPUTEDGOTO] = "jmp *",
	
	/* Binary */
	[OP_ADD] = "add",
	[OP_SUB] = "sub",
	[OP_MUL] = "mul",
	[OP_DIVU] = "divu",
	[OP_DIVS] = "divs",
	[OP_MODU] = "modu",
	[OP_MODS] = "mods",
	[OP_SHL] = "shl",
	[OP_LSR] = "lsr",
	[OP_ASR] = "asr",
	
	/* Floating-point Binary */
	[OP_FADD] = "fadd",
	[OP_FSUB] = "fsub",
	[OP_FMUL] = "fmul",
	[OP_FDIV] = "fdiv",

	/* Logical */
	[OP_AND] = "and",
	[OP_OR] = "or",
	[OP_XOR] = "xor",

	/* Binary comparison */
	[OP_SET_EQ] = "seteq",
	[OP_SET_NE] = "setne",
	[OP_SET_LE] = "setle",
	[OP_SET_GE] = "setge",
	[OP_SET_LT] = "setlt",
	[OP_SET_GT] = "setgt",
	[OP_SET_B] = "setb",
	[OP_SET_A] = "seta",
	[OP_SET_BE] = "setbe",
	[OP_SET_AE] = "setae",

	/* floating-point comparison */
	[OP_FCMP_ORD] = "fcmpord",
	[OP_FCMP_OEQ] = "fcmpoeq",
	[OP_FCMP_ONE] = "fcmpone",
	[OP_FCMP_OLE] = "fcmpole",
	[OP_FCMP_OGE] = "fcmpoge",
	[OP_FCMP_OLT] = "fcmpolt",
	[OP_FCMP_OGT] = "fcmpogt",
	[OP_FCMP_UEQ] = "fcmpueq",
	[OP_FCMP_UNE] = "fcmpune",
	[OP_FCMP_ULE] = "fcmpule",
	[OP_FCMP_UGE] = "fcmpuge",
	[OP_FCMP_ULT] = "fcmpult",
	[OP_FCMP_UGT] = "fcmpugt",
	[OP_FCMP_UNO] = "fcmpuno",

	/* Uni */
	[OP_NOT] = "not",
	[OP_NEG] = "neg",
	[OP_FNEG] = "fneg",

	/* Special three-input */
	[OP_SEL] = "select",
	[OP_FMADD] = "fmadd",
	
	/* Memory */
	[OP_LOAD] = "load",
	[OP_STORE] = "store",
	[OP_LABEL] = "label",
	[OP_SETVAL] = "set",
	[OP_SETFVAL] = "setfval",
	[OP_SYMADDR] = "symaddr",

	/* Other */
	[OP_PHI] = "phi",
	[OP_PHISOURCE] = "phisrc",
	[OP_SEXT] = "sext",
	[OP_ZEXT] = "zext",
	[OP_TRUNC] = "trunc",
	[OP_FCVTU] = "fcvtu",
	[OP_FCVTS] = "fcvts",
	[OP_UCVTF] = "ucvtf",
	[OP_SCVTF] = "scvtf",
	[OP_FCVTF] = "fcvtf",
	[OP_UTPTR] = "utptr",
	[OP_PTRTU] = "ptrtu",
	[OP_PTRCAST] = "ptrcast",
	[OP_INLINED_CALL] = "# call",
	[OP_CALL] = "call",
	[OP_SLICE] = "slice",
	[OP_NOP] = "nop",
	[OP_DEATHNOTE] = "dead",
	[OP_ASM] = "asm",

	/* Sparse tagging (line numbers, context, whatever) */
	[OP_CONTEXT] = "context",
	[OP_RANGE] = "range-check",

	[OP_COPY] = "copy",
};

static char *show_asm_constraints(char *buf, const char *sep, struct asm_constraint_list *list)
{
	struct asm_constraint *entry;

	FOR_EACH_PTR(list, entry) {
		buf += sprintf(buf, "%s\"%s\"", sep, entry->constraint);
		if (entry->pseudo)
			buf += sprintf(buf, " (%s)", show_pseudo(entry->pseudo));
		if (entry->ident)
			buf += sprintf(buf, " [%s]", show_ident(entry->ident));
		sep = ", ";		
	} END_FOR_EACH_PTR(entry);
	return buf;
}

static char *show_asm(char *buf, struct instruction *insn)
{
	struct asm_rules *rules = insn->asm_rules;

	buf += sprintf(buf, "\"%s\"", insn->string);
	buf = show_asm_constraints(buf, "\n\t\tout: ", rules->outputs);
	buf = show_asm_constraints(buf, "\n\t\tin: ", rules->inputs);
	buf = show_asm_constraints(buf, "\n\t\tclobber: ", rules->clobbers);
	return buf;
}

static int show_multijmp_val(char *buf, unsigned long long hi, long long lo)
{
	unsigned long long sxt = lo < 0 ? ~0ULL : 0ULL;

	if (hi == sxt)
		return sprintf(buf, "%lld", lo);
	if (!hi)
		return sprintf(buf, "0x%llx", (unsigned long long)lo);
	return sprintf(buf, "0x%llx%016llx", hi, (unsigned long long)lo);
}

const char *show_instruction(struct instruction *insn)
{
	int opcode = insn->opcode;
	static char buffer[4096];
	char *buf;

	buf = buffer;
	if (!insn->bb)
		buf += sprintf(buf, "# ");

	if (opcode < ARRAY_SIZE(opcodes)) {
		const char *op = opcodes[opcode];
		if (!op)
			buf += sprintf(buf, "opcode:%d", opcode);
		else
			buf += sprintf(buf, "%s", op);
		if (insn->size)
			buf += sprintf(buf, ".%d", insn->size);
		memset(buf, ' ', 20);
		buf++;
	}

	if (buf < buffer + 12)
		buf = buffer + 12;
	switch (opcode) {
	case OP_RET:
		if (insn->src && insn->src != VOID)
			buf += sprintf(buf, "%s", show_pseudo(insn->src));
		break;

	case OP_CBR:
		buf += sprintf(buf, "%s, %s, %s", show_pseudo(insn->cond), show_label(insn->bb_true), show_label(insn->bb_false));
		break;

	case OP_BR:
		buf += sprintf(buf, "%s", show_label(insn->bb_true));
		break;

	case OP_LABEL:
		buf += sprintf(buf, "%s <- ", show_pseudo(insn->target));
		buf += sprintf(buf, "%s", show_label(insn->bb_true));
		break;

	case OP_SETVAL: {
		struct expression *expr = insn->val;
		buf += sprintf(buf, "%s <- ", show_pseudo(insn->target));

		if (!expr) {
			buf += sprintf(buf, "%s", "<none>");
			break;
		}
			
		switch (expr->type) {
		case EXPR_VALUE:
			buf += sprintf(buf, "%lld", expr->value);
			break;
		case EXPR_FVALUE:
			buf += sprintf(buf, "%Le", expr->fvalue);
			break;
		case EXPR_STRING:
			buf += sprintf(buf, "%.40s", show_string(expr->string));
			break;
		case EXPR_SYMBOL:
			buf += sprintf(buf, "%s", show_ident(expr->symbol->ident));
			break;
		case EXPR_LABEL:
			buf += sprintf(buf, "%s", show_label(expr->symbol->bb_target));
			break;
		default:
			buf += sprintf(buf, "SETVAL EXPR TYPE %d", expr->type);
		}
		break;
	}
	case OP_SETFVAL:
		buf += sprintf(buf, "%s <- ", show_pseudo(insn->target));
		buf += sprintf(buf, "%Le", insn->fvalue);
		break;

	case OP_SWITCH: {
		struct multijmp *jmp;
		buf += sprintf(buf, "%s", show_pseudo(insn->cond));
		FOR_EACH_PTR(insn->multijmp_list, jmp) {
			if (jmp->is_default) {
				buf += sprintf(buf, ", default -> %s",
					       show_label(jmp->target));
			} else if (jmp->begin == jmp->end &&
				   jmp->begin_hi == jmp->end_hi) {
				buf += sprintf(buf, ", ");
				buf += show_multijmp_val(buf, jmp->begin_hi,
							 jmp->begin);
				buf += sprintf(buf, " -> %s",
					       show_label(jmp->target));
			} else {
				buf += sprintf(buf, ", ");
				buf += show_multijmp_val(buf, jmp->begin_hi,
							 jmp->begin);
				buf += sprintf(buf, " ... ");
				buf += show_multijmp_val(buf, jmp->end_hi,
							 jmp->end);
				buf += sprintf(buf, " -> %s",
					       show_label(jmp->target));
			}
		} END_FOR_EACH_PTR(jmp);
		break;
	}
	case OP_COMPUTEDGOTO: {
		struct multijmp *jmp;
		buf += sprintf(buf, "%s", show_pseudo(insn->src));
		FOR_EACH_PTR(insn->multijmp_list, jmp) {
			buf += sprintf(buf, ", %s", show_label(jmp->target));
		} END_FOR_EACH_PTR(jmp);
		break;
	}
	case OP_UNREACH:
		break;

	case OP_PHISOURCE: {
		buf += sprintf(buf, "%s <- %s    ", show_pseudo(insn->target), show_pseudo(insn->phi_src));
		break;
	}

	case OP_PHI: {
		pseudo_t phi;
		const char *s = " <-";
		buf += sprintf(buf, "%s", show_pseudo(insn->target));
		FOR_EACH_PTR(insn->phi_list, phi) {
			if (phi == VOID && !verbose)
				continue;
			buf += sprintf(buf, "%s %s", s, show_pseudo(phi));
			s = ",";
		} END_FOR_EACH_PTR(phi);
		break;
	}	
	case OP_LOAD:
		buf += sprintf(buf, "%s <- %lld[%s]", show_pseudo(insn->target), insn->offset, show_pseudo(insn->src));
		break;
	case OP_STORE:
		buf += sprintf(buf, "%s -> %lld[%s]", show_pseudo(insn->target), insn->offset, show_pseudo(insn->src));
		break;
	case OP_INLINED_CALL:
	case OP_CALL: {
		struct pseudo *arg;
		if (insn->target && insn->target != VOID)
			buf += sprintf(buf, "%s <- ", show_pseudo(insn->target));
		buf += sprintf(buf, "%s", show_pseudo(insn->func));
		FOR_EACH_PTR(insn->arguments, arg) {
			buf += sprintf(buf, ", %s", show_pseudo(arg));
		} END_FOR_EACH_PTR(arg);
		break;
	}
	case OP_SEXT: case OP_ZEXT:
	case OP_TRUNC:
	case OP_FCVTU: case OP_FCVTS:
	case OP_UCVTF: case OP_SCVTF:
	case OP_FCVTF:
	case OP_UTPTR:
	case OP_PTRTU:
	case OP_PTRCAST:
		buf += sprintf(buf, "%s <- (%d) %s",
			show_pseudo(insn->target),
			type_size(insn->orig_type),
			show_pseudo(insn->src));
		break;
	case OP_BINARY ... OP_BINARY_END:
	case OP_FPCMP ... OP_FPCMP_END:
	case OP_BINCMP ... OP_BINCMP_END:
		buf += sprintf(buf, "%s <- %s, %s", show_pseudo(insn->target), show_pseudo(insn->src1), show_pseudo(insn->src2));
		break;

	case OP_SEL:
	case OP_FMADD:
		buf += sprintf(buf, "%s <- %s, %s, %s", show_pseudo(insn->target),
			show_pseudo(insn->src1), show_pseudo(insn->src2), show_pseudo(insn->src3));
		break;

	case OP_SLICE:
		buf += sprintf(buf, "%s <- (%d) %s, %d", show_pseudo(insn->target), type_size(insn->orig_type), show_pseudo(insn->src), insn->from);
		break;

	case OP_NOT: case OP_NEG:
	case OP_FNEG:
	case OP_SYMADDR:
		buf += sprintf(buf, "%s <- %s", show_pseudo(insn->target), show_pseudo(insn->src1));
		break;

	case OP_CONTEXT:
		buf += sprintf(buf, "%s%d", insn->check ? "check: " : "", insn->increment);
		break;
	case OP_RANGE:
		buf += sprintf(buf, "%s between %s..%s", show_pseudo(insn->src1), show_pseudo(insn->src2), show_pseudo(insn->src3));
		break;
	case OP_NOP:
		buf += sprintf(buf, "%s <- %s", show_pseudo(insn->target), show_pseudo(insn->src1));
		break;
	case OP_DEATHNOTE:
		buf += sprintf(buf, "%s", show_pseudo(insn->target));
		break;
	case OP_ASM:
		buf = show_asm(buf, insn);
		break;
	case OP_COPY:
		buf += sprintf(buf, "%s <- %s", show_pseudo(insn->target), show_pseudo(insn->src));
		break;
	default:
		break;
	}

	if (buf >= buffer + sizeof(buffer))
		die("instruction buffer overflowed %td\n", buf - buffer);
	do { --buf; } while (*buf == ' ');
	*++buf = 0;
	return buffer;
}

void show_bb(struct basic_block *bb)
{
	struct instruction *insn;

	printf("%s:\n", show_label(bb));
	if (verbose) {
		pseudo_t needs, defines;
		printf("%s:%d\n", stream_name(bb->pos.stream), bb->pos.line);

		FOR_EACH_PTR(bb->needs, needs) {
			struct instruction *def = needs->def;
			if (def->opcode != OP_PHI) {
				printf("  **uses %s (from %s)**\n", show_pseudo(needs), show_label(def->bb));
			} else {
				pseudo_t phi;
				const char *sep = " ";
				printf("  **uses %s (from", show_pseudo(needs));
				FOR_EACH_PTR(def->phi_list, phi) {
					if (phi == VOID)
						continue;
					printf("%s(%s:%s)", sep, show_pseudo(phi), show_label(phi->def->bb));
					sep = ", ";
				} END_FOR_EACH_PTR(phi);		
				printf(")**\n");
			}
		} END_FOR_EACH_PTR(needs);

		FOR_EACH_PTR(bb->defines, defines) {
			printf("  **defines %s **\n", show_pseudo(defines));
		} END_FOR_EACH_PTR(defines);

		if (bb->parents) {
			struct basic_block *from;
			FOR_EACH_PTR(bb->parents, from) {
				printf("  **from %s (%s:%d:%d)**\n", show_label(from),
					stream_name(from->pos.stream), from->pos.line, from->pos.pos);
			} END_FOR_EACH_PTR(from);
		}

		if (bb->children) {
			struct basic_block *to;
			FOR_EACH_PTR(bb->children, to) {
				printf("  **to %s (%s:%d:%d)**\n", show_label(to),
					stream_name(to->pos.stream), to->pos.line, to->pos.pos);
			} END_FOR_EACH_PTR(to);
		}
	}

	FOR_EACH_PTR(bb->insns, insn) {
		if (!insn->bb && verbose < 2)
			continue;
		printf("\t%s\n", show_instruction(insn));
	} END_FOR_EACH_PTR(insn);
	if (!bb_terminated(bb))
		printf("\tEND\n");
}

///
// show BB of non-removed instruction
void show_insn_bb(struct instruction *insn)
{
	if (!insn || !insn->bb)
		return;
	show_bb(insn->bb);
}

static void show_symbol_usage(pseudo_t pseudo)
{
	struct pseudo_user *pu;

	if (pseudo) {
		FOR_EACH_PTR(pseudo->users, pu) {
			printf("\t%s\n", show_instruction(pu->insn));
		} END_FOR_EACH_PTR(pu);
	}
}

void show_entry(struct entrypoint *ep)
{
	struct symbol *sym;
	struct basic_block *bb;

	printf("%s:\n", show_ident(ep->name->ident));

	if (verbose) {
		printf("ep %p: %s\n", ep, show_ident(ep->name->ident));

		FOR_EACH_PTR(ep->syms, sym) {
			if (!sym->pseudo)
				continue;
			if (!sym->pseudo->users)
				continue;
			printf("   sym: %p %s\n", sym, show_ident(sym->ident));
			if (sym->ctype.modifiers & (MOD_EXTERN | MOD_STATIC | MOD_ADDRESSABLE))
				printf("\texternal visibility\n");
			show_symbol_usage(sym->pseudo);
		} END_FOR_EACH_PTR(sym);

		printf("\n");
	}

	FOR_EACH_PTR(ep->bbs, bb) {
		if (!bb)
			continue;
		if (!bb->parents && !bb->children && !bb->insns && verbose < 2)
			continue;
		show_bb(bb);
		printf("\n");
	} END_FOR_EACH_PTR(bb);

	printf("\n");
}

///
// show the function containing the instruction but only if not already removed.
void show_insn_entry(struct instruction *insn)
{
	if (!insn || !insn->bb || !insn->bb->ep)
		return;
	show_entry(insn->bb->ep);
}

static void bind_label(struct symbol *label, struct basic_block *bb, struct position pos)
{
	if (label->bb_target)
		warning(pos, "label '%s' already bound", show_ident(label->ident));
	label->bb_target = bb;
}

static struct basic_block * get_bound_block(struct entrypoint *ep, struct symbol *label)
{
	struct basic_block *bb = label->bb_target;

	if (!bb) {
		bb = alloc_basic_block(ep, label->pos);
		label->bb_target = bb;
	}
	return bb;
}

static void finish_block(struct entrypoint *ep)
{
	struct basic_block *src = ep->active;
	if (bb_reachable(src))
		ep->active = NULL;
}

static void add_goto(struct entrypoint *ep, struct basic_block *dst)
{
	struct basic_block *src = ep->active;
	if (bb_reachable(src)) {
		struct instruction *br = alloc_instruction(OP_BR, 0);
		br->bb_true = dst;
		add_bb(&dst->parents, src);
		add_bb(&src->children, dst);
		br->bb = src;
		add_instruction(&src->insns, br);
		ep->active = NULL;
	}
}

static void add_one_insn(struct entrypoint *ep, struct instruction *insn)
{
	struct basic_block *bb = ep->active;    

	if (bb_reachable(bb)) {
		insn->bb = bb;
		if (ep->in_return_cleanup)
			insn->cleanup = 1;
		add_instruction(&bb->insns, insn);
	}
}

static void add_unreachable(struct entrypoint *ep)
{
	struct instruction *insn = alloc_instruction(OP_UNREACH, 0);
	add_one_insn(ep, insn);
	ep->active = NULL;
}

static void set_activeblock(struct entrypoint *ep, struct basic_block *bb)
{
	if (!bb_terminated(ep->active))
		add_goto(ep, bb);

	ep->active = bb;
	if (bb_reachable(bb))
		add_bb(&ep->bbs, bb);
}

void insert_select(struct basic_block *bb, struct instruction *br, struct instruction *phi_node, pseudo_t if_true, pseudo_t if_false)
{
	pseudo_t target;
	struct instruction *select;

	select = alloc_typed_instruction(OP_SEL, phi_node->type);

	assert(br->cond);
	use_pseudo(select, br->cond, &select->src1);

	target = phi_node->target;
	assert(target->def == phi_node);
	select->target = target;
	target->def = select;

	use_pseudo(select, if_true, &select->src2);
	use_pseudo(select, if_false, &select->src3);

	insert_last_instruction(bb, select);
}

static inline int bb_empty(struct basic_block *bb)
{
	return !bb->insns;
}

/* Add a label to the currently active block, return new active block */
static struct basic_block * add_label(struct entrypoint *ep, struct symbol *label)
{
	struct basic_block *bb = label->bb_target;

	if (bb) {
		set_activeblock(ep, bb);
		return bb;
	}
	bb = ep->active;
	if (!bb_reachable(bb) || !bb_empty(bb)) {
		bb = alloc_basic_block(ep, label->pos);
		set_activeblock(ep, bb);
	}
	label->bb_target = bb;
	return bb;
}

static void add_branch(struct entrypoint *ep, pseudo_t cond, struct basic_block *bb_true, struct basic_block *bb_false)
{
	struct basic_block *bb = ep->active;
	struct instruction *br;

	if (bb_reachable(bb)) {
		br = alloc_instruction(OP_CBR, 0);
		use_pseudo(br, cond, &br->cond);
		br->bb_true = bb_true;
		br->bb_false = bb_false;
		add_bb(&bb_true->parents, bb);
		add_bb(&bb_false->parents, bb);
		add_bb(&bb->children, bb_true);
		add_bb(&bb->children, bb_false);
		add_one_insn(ep, br);
	}
}

pseudo_t alloc_pseudo(struct instruction *def)
{
	static int nr = 0;
	struct pseudo * pseudo = __alloc_pseudo(0);
	pseudo->type = PSEUDO_REG;
	pseudo->nr = ++nr;
	pseudo->def = def;
	return pseudo;
}

static pseudo_t symbol_pseudo(struct entrypoint *ep, struct symbol *sym)
{
	pseudo_t pseudo;

	if (!sym)
		return VOID;

	pseudo = sym->pseudo;
	if (!pseudo) {
		pseudo = __alloc_pseudo(0);
		pseudo->nr = -1;
		pseudo->type = PSEUDO_SYM;
		pseudo->sym = sym;
		pseudo->ident = sym->ident;
		sym->pseudo = pseudo;
		add_pseudo(&ep->accesses, pseudo);
	}
	/* Symbol pseudos have neither nr nor def */
	return pseudo;
}

pseudo_t value_pseudo(long long val)
{
#define MAX_VAL_HASH 64
	static struct pseudo_list *prev[MAX_VAL_HASH];
	int hash = val & (MAX_VAL_HASH-1);
	struct pseudo_list **list = prev + hash;
	pseudo_t pseudo;

	FOR_EACH_PTR(*list, pseudo) {
		if (pseudo->value == val)
			return pseudo;
	} END_FOR_EACH_PTR(pseudo);

	pseudo = __alloc_pseudo(0);
	pseudo->type = PSEUDO_VAL;
	pseudo->value = val;
	add_pseudo(list, pseudo);

	/* Value pseudos have neither nr, usage nor def */
	return pseudo;
}

pseudo_t undef_pseudo(void)
{
	pseudo_t pseudo = __alloc_pseudo(0);
	pseudo->type = PSEUDO_UNDEF;
	return pseudo;
}

static pseudo_t argument_pseudo(struct entrypoint *ep, int nr)
{
	pseudo_t pseudo = __alloc_pseudo(0);
	struct instruction *entry = ep->entry;

	pseudo->type = PSEUDO_ARG;
	pseudo->nr = nr;
	pseudo->def = entry;
	add_pseudo(&entry->arg_list, pseudo);

	/* Argument pseudos have neither usage nor def */
	return pseudo;
}

struct instruction *alloc_phisrc(pseudo_t pseudo, struct symbol *type)
{
	struct instruction *insn = alloc_typed_instruction(OP_PHISOURCE, type);
	pseudo_t phi = __alloc_pseudo(0);
	static int nr = 0;

	phi->type = PSEUDO_PHI;
	phi->nr = ++nr;
	phi->def = insn;

	use_pseudo(insn, pseudo, &insn->phi_src);
	insn->target = phi;
	return insn;
}

pseudo_t alloc_phi(struct basic_block *source, pseudo_t pseudo, struct symbol *type)
{
	struct instruction *insn;

	if (!source)
		return VOID;

	insn = alloc_phisrc(pseudo, type);
	insn->bb = source;
	add_instruction(&source->insns, insn);
	return insn->target;
}

struct instruction *alloc_phi_node(struct basic_block *bb, struct symbol *type, struct ident *ident)
{
	struct instruction *phi_node = alloc_typed_instruction(OP_PHI, type);
	pseudo_t phi;

	phi = alloc_pseudo(phi_node);
	phi->ident = ident;
	phi->def = phi_node;
	phi_node->target = phi;
	phi_node->bb = bb;
	return phi_node;
}

void add_phi_node(struct basic_block *bb, struct instruction *phi_node)
{
	struct instruction *insn;

	FOR_EACH_PTR(bb->insns, insn) {
		enum opcode op = insn->opcode;
		if (op == OP_PHI)
			continue;
		INSERT_CURRENT(phi_node, insn);
		return;
	} END_FOR_EACH_PTR(insn);

	// FIXME
	add_instruction(&bb->insns, phi_node);
}

struct instruction *insert_phi_node(struct basic_block *bb, struct symbol *var)
{
	struct instruction *phi_node = alloc_phi_node(bb, var, var->ident);
	add_phi_node(bb, phi_node);
	return phi_node;
}

/*
 * We carry the "access_data" structure around for any accesses,
 * which simplifies things a lot. It contains all the access
 * information in one place.
 */
struct access_data {
	struct symbol *type;		// ctype
	struct symbol *btype;		// base type of bitfields
	pseudo_t address;		// pseudo containing address ..
	long long offset;		// byte offset
	unsigned int align;		// effective container alignment
};

static bool is_ptr_symbol(const struct symbol *sym)
{
	while (sym && sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	return sym && sym->type == SYM_PTR;
}

static bool is_ptr_or_array_type(const struct symbol *sym)
{
	while (sym && sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	return sym && (sym->type == SYM_PTR || sym->type == SYM_ARRAY);
}

static unsigned int ptr_container_align(const struct symbol *ptr)
{
	const struct symbol *target, *base;
	unsigned long align;

	while (ptr && ptr->type == SYM_NODE)
		ptr = ptr->ctype.base_type;
	if (!ptr || ptr->type != SYM_PTR)
		return 0;
	target = ptr->ctype.base_type;
	base = target;
	while (base && base->type == SYM_NODE)
		base = base->ctype.base_type;
	if (!base || (!ptr->container_align && !ptr->typedef_alignment &&
		      !target->container_align &&
		      !node_resolved_typedef_alignment(target) &&
		      base->type != SYM_STRUCT &&
		      base->type != SYM_UNION &&
		      base->type != SYM_ARRAY))
		return 0;
	align = sym_access_align(target);
	if (target->container_align &&
	    (!align || target->container_align < align))
		align = target->container_align;
	if (ptr->typedef_alignment &&
	    (!align || ptr->typedef_alignment < align))
		align = ptr->typedef_alignment;
	if (ptr->container_align &&
	    (!align || ptr->container_align < align))
		align = ptr->container_align;
	return (unsigned int)align;
}

static void note_access_align(struct access_data *ad, unsigned long align)
{
	if (align && (!ad->align || align < ad->align))
		ad->align = (unsigned int)align;
}

static void note_expr_align_rec(const struct expression *addr,
				unsigned long long inner_off,
				struct access_data *ad, int depth)
{
	while (addr && depth++ < 64) {
		switch (addr->type) {
		case EXPR_SYMBOL: {
			unsigned long align = is_ptr_symbol(addr->symbol) ?
				ptr_container_align(addr->symbol) :
				sym_access_align(addr->symbol);

			if (addr->symbol->container_align &&
			    (!align || addr->symbol->container_align < align))
				align = addr->symbol->container_align;
			if (!align && inner_off && ad->type)
				align = sym_access_align(ad->type);
			note_access_align(ad, clamp_align_by_offset(align, inner_off));
			return;
		}
		case EXPR_BINOP:
			if (addr->op == '+' || addr->op == '-') {
				unsigned long align = ptr_container_align(addr->left->ctype);

				note_access_align(ad, clamp_align_by_offset(align, inner_off));
				if (addr->right->type == EXPR_VALUE) {
					unsigned long long val = get_expression_value(addr->right);

					if (addr->op == '+')
						inner_off += val;
					else
						inner_off -= val;
				} else if (addr->right->type == EXPR_BINOP &&
					   addr->right->op == '*' &&
					   addr->right->right->type == EXPR_VALUE) {
					unsigned long long stride =
						get_expression_value(addr->right->right);

					if (stride)
						note_access_align(ad,
							clamp_align_by_offset(stride & -stride,
									      inner_off));
				} else {
					const struct symbol *ptr = addr->left->ctype;

					while (ptr && ptr->type == SYM_NODE)
						ptr = ptr->ctype.base_type;
					if (ptr && ptr->type == SYM_PTR &&
					    ptr->ctype.base_type) {
						unsigned long long stride;

						if (is_void_type(ptr->ctype.base_type))
							stride = 1;
						else if (ptr->ctype.base_type->bit_size > 0)
							stride = bits_to_bytes(ptr->ctype.base_type->bit_size);
						else
							stride = 0;

						if (stride)
							note_access_align(ad,
								clamp_align_by_offset(stride & -stride,
										      inner_off));
					}
				}
				addr = addr->left;
				continue;
			}
			break;
		case EXPR_PREOP:
			if (addr->op == '*') {
				unsigned long align = ptr_container_align(addr->ctype);

				if (!align && inner_off && ad->type)
					align = sym_access_align(ad->type);
				note_access_align(ad,
					clamp_align_by_offset(align, inner_off));
				return;
			}
			break;
		case EXPR_IMPLIED_CAST:
		case EXPR_CAST:
		case EXPR_FORCE_CAST:
			note_access_align(ad,
				clamp_align_by_offset(ptr_container_align(addr->ctype),
						      inner_off));
			if (addr->cast_expression &&
			    is_ptr_or_array_type(addr->cast_expression->ctype)) {
				addr = addr->cast_expression;
				continue;
			}
			break;
		case EXPR_COMMA:
			note_access_align(ad,
				clamp_align_by_offset(ptr_container_align(addr->ctype),
						      inner_off));
			addr = addr->right;
			continue;
		case EXPR_CONDITIONAL:
		case EXPR_SELECT:
			note_access_align(ad,
				clamp_align_by_offset(ptr_container_align(addr->ctype),
						      inner_off));
			note_expr_align_rec(addr->cond_true ? addr->cond_true :
							      addr->conditional,
					    inner_off, ad, depth);
			addr = addr->cond_false;
			continue;
		case EXPR_STATEMENT: {
			struct statement *stmt = addr->statement;
			struct statement *last = stmt;
			struct statement *s;
			int sdepth = 0;

			note_access_align(ad,
				clamp_align_by_offset(ptr_container_align(addr->ctype),
						      inner_off));
			while (last && sdepth++ < 64) {
				if (last->type == STMT_COMPOUND) {
					struct statement *end = NULL;

					FOR_EACH_PTR(last->stmts, s) {
						end = s;
					} END_FOR_EACH_PTR(s);
					last = end;
					continue;
				}
				if (last->type == STMT_LABEL) {
					last = last->label_statement;
					continue;
				}
				break;
			}
			if (last && last->type == STMT_EXPRESSION &&
			    last->expression) {
				addr = last->expression;
				continue;
			}
			break;
		}
		default:
			break;
		}
		break;
	}
	if (addr && addr->ctype) {
		unsigned long align = ptr_container_align(addr->ctype);

		if (align)
			note_access_align(ad,
				clamp_align_by_offset(align, inner_off));
	}
	if (inner_off && ad->type) {
		unsigned long align = sym_access_align(ad->type);

		if (align)
			note_access_align(ad,
				clamp_align_by_offset(align, inner_off));
	}
}

static void note_expr_align(const struct expression *addr,
			    unsigned long long inner_off,
			    struct access_data *ad)
{
	note_expr_align_rec(addr, inner_off, ad, 0);
}

static int linearize_simple_address(struct entrypoint *ep,
	struct expression *addr,
	struct access_data *ad)
{
	if (addr->type == EXPR_SYMBOL) {
		if (is_ptr_symbol(addr->symbol) && !is_ptr_symbol(ad->type))
			note_access_align(ad, ptr_container_align(addr->symbol));
		else
			note_access_align(ad, sym_access_align(addr->symbol));
		if (addr->symbol->container_align)
			note_access_align(ad, addr->symbol->container_align);
		linearize_one_symbol(ep, addr->symbol);
		ad->address = symbol_pseudo(ep, addr->symbol);
		return 1;
	}
	if (addr->type == EXPR_BINOP) {
		if (addr->right->type == EXPR_VALUE) {
			if (addr->op == '+') {
				note_access_align(ad, ptr_container_align(addr->left->ctype));
				ad->offset += get_expression_value(addr->right);
				return linearize_simple_address(ep, addr->left, ad);
			}
		}
	}
	note_expr_align(addr, 0, ad);
	ad->address = linearize_expression(ep, addr);
	return 1;
}

static struct symbol *bitfield_base_type(struct symbol *sym)
{
	struct symbol *base = sym;

	if (sym) {
		if (sym->type == SYM_NODE)
			base = base->ctype.base_type;
		if (base->type == SYM_BITFIELD) {
			unsigned int size;
			bool is_signed;
			int is_packed = sym->packed;
			int exp_align = sym->explicit_alignment;
			unsigned int align = sym->ctype.alignment;

			base = base->ctype.base_type;
			while (base && (base->type == SYM_NODE ||
					base->type == SYM_RESTRICT ||
					base->type == SYM_FOULED ||
					base->type == SYM_ENUM)) {
				if (base->type == SYM_ENUM &&
				    (!base->ctype.base_type ||
				     base->ctype.base_type == &incomplete_ctype)) {
					base = &int_ctype;
					break;
				}
				base = base->ctype.base_type;
			}
			if (!base || base->bit_size < bits_in_char)
				base = &uchar_ctype;
			size = base->bit_size;
			if (is_packed) {
				size = bytes_to_bits(bits_to_bytes(sym->bit_offset + sym->bit_size));
			} else {
				unsigned int eff_align = base->ctype.alignment;
				if (align && (!eff_align || align < eff_align))
					eff_align = align;
				if (eff_align > 0) {
					unsigned int align_bits = bytes_to_bits(eff_align);
					unsigned int need = sym->bit_offset + sym->bit_size;
					if (size > align_bits && need < size)
						size = ((need + align_bits - 1) / align_bits) * align_bits;
				}
			}
			if (!is_bitint_type(base) && !is_packed &&
			    size == base->bit_size)
				return base;
			is_signed = (is_bitint_type(base) ||
				     base->type == SYM_BASETYPE) ?
				    is_signed_type(base) : false;
			if (!is_packed) {
				if (size == bits_in_char)
					return is_signed ? &schar_ctype : &uchar_ctype;
				if (size == bits_in_short)
					return is_signed ? &short_ctype : &ushort_ctype;
				if (size == bits_in_int)
					return is_signed ? &int_ctype : &uint_ctype;
				if (size == bits_in_longlong)
					return is_signed ? &llong_ctype : &ullong_ctype;
				if (size == 128)
					return is_signed ? &int128_ctype : &uint128_ctype;
			}
			sym = __alloc_symbol(0);
			*sym = *base;
			sym->aux = NULL;
			sym->ctype.modifiers &= ~MOD_BITINT;
			sym->bitint_width = 0;
			sym->bit_size = size;
			if (is_packed) {
				sym->packed = 1;
				sym->explicit_alignment = exp_align;
				sym->ctype.alignment = exp_align ? align : 1;
			}
			return sym;
		}
	}
	return sym;
}

static int linearize_address_gen(struct entrypoint *ep,
	struct expression *expr,
	struct access_data *ad)
{
	struct symbol *ctype = expr->ctype;

	if (!ctype)
		return 0;
	ad->type = ctype;
	if (expr->type == EXPR_PREOP && expr->op == '*')
		return linearize_simple_address(ep, expr->unop, ad);

	warning(expr->pos, "generating address of non-lvalue (%d)", expr->type);
	return 0;
}

static pseudo_t add_load(struct entrypoint *ep, struct access_data *ad)
{
	struct instruction *insn;
	pseudo_t new;

	if (!ep->active)
		return VOID;

	insn = alloc_typed_instruction(OP_LOAD, ad->btype);
	new = alloc_pseudo(insn);

	insn->target = new;
	insn->offset = ad->offset;
	insn->is_volatile = ad->type && (ad->type->ctype.modifiers & MOD_VOLATILE);
	insn->align = ad->align;
	use_pseudo(insn, ad->address, &insn->src);
	add_one_insn(ep, insn);
	return new;
}

static void add_store(struct entrypoint *ep, struct access_data *ad, pseudo_t value)
{
	struct basic_block *bb = ep->active;
	struct instruction *store;

	if (!bb)
		return;

	store = alloc_typed_instruction(OP_STORE, ad->btype);
	store->offset = ad->offset;
	store->is_volatile = ad->type && (ad->type->ctype.modifiers & MOD_VOLATILE);
	store->align = ad->align;
	use_pseudo(store, value, &store->target);
	use_pseudo(store, ad->address, &store->src);
	add_one_insn(ep, store);
}

static pseudo_t const_128_pseudo(struct entrypoint *ep, struct symbol *type,
				 unsigned long long lo, unsigned long long hi,
				 bool is_neg)
{
	if (hi != (is_neg ? ~0ULL : 0ULL) ||
	    (is_neg && !(lo & (1ULL << 63)))) {
		pseudo_t p = cast_pseudo(ep, value_pseudo(hi),
					 &ullong_ctype, type);
		p = add_binary_op(ep, type, OP_SHL, p, value_pseudo(64));
		if (lo) {
			pseudo_t p_lo = cast_pseudo(ep, value_pseudo(lo),
						    &ullong_ctype, type);
			p = add_binary_op(ep, type, OP_OR, p, p_lo);
		}
		return p;
	}
	if (!is_neg && (lo & (1ULL << 63)))
		return cast_pseudo(ep, value_pseudo(lo), &ullong_ctype, type);
	return value_pseudo(lo);
}

static pseudo_t linearize_bitfield_insert(struct entrypoint *ep,
	pseudo_t ori, pseudo_t val, struct symbol *ctype, struct symbol *btype)
{
	unsigned int shift;
	unsigned int size;
	pseudo_t keep_mask;

	if (ctype->bit_size <= 0 || !btype || btype->bit_size <= 0)
		return VOID;
	shift = ctype->bit_offset;
	size = ctype->bit_size;

	val = add_cast(ep, btype, ctype, OP_ZEXT, val);
	if (shift)
		val = add_binary_op(ep, btype, OP_SHL, val, value_pseudo(shift));
	if (btype->bit_size > 128) {
		pseudo_t one = cast_pseudo(ep, value_pseudo(1),
					   &ullong_ctype, btype);
		pseudo_t mask = add_binary_op(ep, btype, OP_SHL, one,
					      value_pseudo(size));

		mask = add_binary_op(ep, btype, OP_SUB, mask, one);
		if (shift)
			mask = add_binary_op(ep, btype, OP_SHL, mask,
					     value_pseudo(shift));
		keep_mask = add_unop(ep, btype, OP_NOT, mask);
	} else if (btype->bit_size > 64) {
		unsigned long long m_lo, m_hi, s_lo, s_hi;

		m_lo = bits_mask_lo(size);
		m_hi = bits_mask_hi(size);
		if (shift >= 64) {
			m_hi = shift < 128 ? (m_lo << (shift - 64)) : 0ULL;
			m_lo = 0;
		} else if (shift) {
			m_hi = (m_hi << shift) | (m_lo >> (64 - shift));
			m_lo <<= shift;
		}
		s_lo = ~0ULL;
		s_hi = bits_mask_hi(btype->bit_size);
		keep_mask = const_128_pseudo(ep, btype,
					     ~m_lo & s_lo, ~m_hi & s_hi, false);
	} else {
		unsigned long long mask = bits_mask(size) << shift;
		unsigned long long smask = bits_mask(btype->bit_size);

		keep_mask = value_pseudo(~mask & smask);
	}
	ori = add_binary_op(ep, btype, OP_AND, ori, keep_mask);
	val = add_binary_op(ep, btype, OP_OR, ori, val);

	return val;
}

static pseudo_t linearize_store_gen(struct entrypoint *ep,
		pseudo_t value,
		struct access_data *ad)
{
	struct symbol *ctype = ad->type;
	struct symbol *btype;
	pseudo_t store = value;

	if (!ep->active)
		return VOID;

	btype = ad->btype = bitfield_base_type(ctype);
	if (type_size(btype) != type_size(ctype)) {
		pseudo_t orig;

		if (ctype->bit_size <= 0 || btype->bit_size <= 0)
			return VOID;
		orig = add_load(ep, ad);
		store = linearize_bitfield_insert(ep, orig, value, ctype, btype);
	}
	add_store(ep, ad, store);
	return value;
}

static void taint_undefined_behaviour(struct instruction *insn)
{
	pseudo_t src2;

	switch (insn->opcode) {
	case OP_LSR:
	case OP_ASR:
	case OP_SHL:
		src2 = insn->src2;
		if (src2->type != PSEUDO_VAL)
			break;
		if (shift_count_is_negative(insn, src2->value, NULL) ||
		    (unsigned long long)src2->value >= insn_effective_width(insn))
			insn->tainted = 1;
		break;
	}
}

static void record_shift_count_type(struct instruction *insn,
				    struct symbol *rtype)
{
	int rw;

	if (!insn || !rtype || !is_shift_opcode(insn->opcode))
		return;
	rw = effective_int_width(rtype);
	if (rw > 0 && rw <= 128) {
		insn->shift_count_width = (unsigned int)rw;
		insn->shift_count_signed = is_signed_type(rtype) ? 1 : 0;
		insn->shift_count_bitint = is_bitint_type(rtype) ? 1 : 0;
	}
}

static pseudo_t shift_count_pseudo(pseudo_t src2, int op, struct symbol *rtype,
				   struct symbol *ltype)
{
	int rw, lw;

	if (!is_shift_opcode(op) ||
	    !src2 || src2->type != PSEUDO_VAL || !rtype)
		return src2;
	rw = effective_int_width(rtype);
	if (rw <= 0 || rw >= 64 || !is_signed_type(rtype))
		return src2;
	if (!is_bitint_type(rtype)) {
		lw = ltype ? effective_int_width(ltype) : 0;
		if (lw <= bits_in_int)
			return src2;
	}
	return value_pseudo(bits_extend(src2->value, rw, 1));
}

static pseudo_t add_binary_op(struct entrypoint *ep, struct symbol *ctype, int op, pseudo_t left, pseudo_t right)
{
	struct instruction *insn = alloc_typed_instruction(op, ctype);
	pseudo_t target = alloc_pseudo(insn);
	insn->target = target;
	use_pseudo(insn, left, &insn->src1);
	use_pseudo(insn, right, &insn->src2);
	add_one_insn(ep, insn);
	return target;
}

static pseudo_t add_cmp_op(struct entrypoint *ep, struct symbol *ctype, int op, struct symbol *itype, pseudo_t left, pseudo_t right)
{
	pseudo_t target = add_binary_op(ep, ctype, op, left, right);
	target->def->itype = itype;
	return target;
}

static pseudo_t add_setval(struct entrypoint *ep, struct symbol *ctype, struct expression *val)
{
	struct instruction *insn = alloc_typed_instruction(OP_SETVAL, ctype);
	pseudo_t target = alloc_pseudo(insn);
	insn->target = target;
	insn->val = val;
	add_one_insn(ep, insn);
	return target;
}

static pseudo_t add_setfval(struct entrypoint *ep, struct symbol *ctype, long double fval)
{
	struct instruction *insn = alloc_typed_instruction(OP_SETFVAL, ctype);
	pseudo_t target = alloc_pseudo(insn);
	insn->target = target;
	insn->fvalue = fval;
	add_one_insn(ep, insn);
	return target;
}

static pseudo_t add_setfval_128(struct entrypoint *ep, struct symbol *ctype,
				long double fval, unsigned long long hi,
				unsigned long long lo, bool is_dd)
{
	struct instruction *insn = alloc_typed_instruction(OP_SETFVAL, ctype);
	pseudo_t target = alloc_pseudo(insn);

	insn->target = target;
	insn->fvalue = fval;
	insn->fvalue_b128_hi = hi;
	insn->fvalue_b128_lo = lo;
	insn->fvalue_b128 = !is_dd;
	insn->fvalue_dd = is_dd;
	add_one_insn(ep, insn);
	return target;
}

static pseudo_t add_setfval_b128(struct entrypoint *ep, struct symbol *ctype,
				 long double fval, unsigned long long hi,
				 unsigned long long lo)
{
	return add_setfval_128(ep, ctype, fval, hi, lo, false);
}

static pseudo_t add_setfval_dd(struct entrypoint *ep, struct symbol *ctype,
			       long double fval, unsigned long long hi,
			       unsigned long long lo)
{
	return add_setfval_128(ep, ctype, fval, hi, lo, true);
}

static pseudo_t add_symbol_address(struct entrypoint *ep, struct expression *expr)
{
	struct instruction *insn = alloc_typed_instruction(OP_SYMADDR, expr->ctype);
	pseudo_t target = alloc_pseudo(insn);

	insn->target = target;
	use_pseudo(insn, symbol_pseudo(ep, expr->symbol), &insn->src);
	add_one_insn(ep, insn);
	return target;
}

static pseudo_t linearize_bitfield_extract(struct entrypoint *ep,
		pseudo_t val, struct symbol *ctype, struct symbol *btype)
{
	unsigned int off;
	int opcode;

	if (ctype->bit_size <= 0 || !btype || btype->bit_size <= 0)
		return VOID;
	off = ctype->bit_offset;

	if (off) {
		pseudo_t shift = value_pseudo(off);
		val = add_binary_op(ep, btype, OP_LSR, val, shift);
	}
	opcode = get_cast_opcode(ctype, btype);
	if (opcode == OP_NOP)
		return val;
	if (opcode == OP_BADOP)
		return VOID;
	return add_cast(ep, ctype, btype, opcode, val);
}

static pseudo_t linearize_load_gen(struct entrypoint *ep, struct access_data *ad)
{
	struct symbol *ctype = ad->type;
	struct symbol *btype;
	pseudo_t new;

	if (!ep->active)
		return VOID;

	btype = ad->btype = bitfield_base_type(ctype);
	new = add_load(ep, ad);
	if (ctype->bit_size != type_size(btype))
		new = linearize_bitfield_extract(ep, new, ctype, btype);
	return new;
}

static pseudo_t linearize_access(struct entrypoint *ep, struct expression *expr)
{
	struct access_data ad = { NULL, };
	pseudo_t value;

	if (!linearize_address_gen(ep, expr, &ad))
		return VOID;
	value = linearize_load_gen(ep, &ad);
	return value;
}

static pseudo_t linearize_inc_dec(struct entrypoint *ep, struct expression *expr, int postop)
{
	struct access_data ad = { NULL, };
	pseudo_t old, new, one;
	int op = expr->op == SPECIAL_INCREMENT ? OP_ADD : OP_SUB;

	if (!linearize_address_gen(ep, expr->unop, &ad))
		return VOID;

	old = linearize_load_gen(ep, &ad);
	op = opcode_float(op, expr->ctype);
	if (is_float_type(expr->ctype)) {
		unsigned long long hi, lo;

		if (is_binary128_float_type(expr->ctype)) {
			encode_binary128((long double)expr->op_value, &hi, &lo);
			one = add_setfval_b128(ep, expr->ctype,
					       (long double)expr->op_value,
					       hi, lo);
		} else if (is_ibm_double_double_type(expr->ctype)) {
			encode_binary128((long double)expr->op_value, &hi, &lo);
			binary128_to_ibm_dd(hi, lo, &hi, &lo);
			one = add_setfval_dd(ep, expr->ctype,
					     (long double)expr->op_value,
					     hi, lo);
		} else {
			one = add_setfval(ep, expr->ctype, expr->op_value);
		}
	} else {
		one = value_pseudo(expr->op_value);
	}
	if (is_bool_underlying_type(ad.type)) {
		pseudo_t val = cast_pseudo(ep, old, ad.type, &int_ctype);

		new = add_binary_op(ep, &int_ctype, op, val, one);
		new = cast_pseudo(ep, new, &int_ctype, ad.type);
	} else {
		if (ad.btype != ad.type)
			old = cast_pseudo(ep, old, ad.type, ad.btype);
		new = add_binary_op(ep, ad.btype, op, old, one);
		if (ad.btype != ad.type)
			new = cast_pseudo(ep, new, ad.btype, ad.type);
	}
	linearize_store_gen(ep, new, &ad);
	return postop ? old : new;
}

static pseudo_t add_unop(struct entrypoint *ep, struct symbol *ctype, int op, pseudo_t src)
{
	struct instruction *insn = alloc_typed_instruction(op, ctype);
	pseudo_t new = alloc_pseudo(insn);

	insn->target = new;
	use_pseudo(insn, src, &insn->src1);
	add_one_insn(ep, insn);
	return new;
}

static pseudo_t add_cast(struct entrypoint *ep, struct symbol *to,
			 struct symbol *from, int op, pseudo_t src)
{
	pseudo_t new = add_unop(ep, to, op, src);
	new->def->orig_type = from;
	return new;
}

static pseudo_t linearize_slice(struct entrypoint *ep, struct expression *expr)
{
	pseudo_t pre = linearize_expression(ep, expr->base);
	struct instruction *insn = alloc_typed_instruction(OP_SLICE, expr->ctype);
	pseudo_t new = alloc_pseudo(insn);

	insn->target = new;
	insn->from = expr->r_bitpos;
	insn->orig_type = expr->base->ctype;
	use_pseudo(insn, pre, &insn->src);
	add_one_insn(ep, insn);
	return new;
}

static pseudo_t linearize_regular_preop(struct entrypoint *ep, struct expression *expr)
{
	pseudo_t pre = linearize_expression(ep, expr->unop);
	struct symbol *ctype = expr->ctype;
	switch (expr->op) {
	case '+':
		return pre;
	case '!': {
		pseudo_t zero = value_pseudo(0);
		return add_cmp_op(ep, ctype, OP_SET_EQ, expr->unop->ctype, pre, zero);
	}
	case '~':
		return add_unop(ep, ctype, OP_NOT, pre);
	case '-':
		return add_unop(ep, ctype, opcode_float(OP_NEG, ctype), pre);
	}
	return VOID;
}

static pseudo_t linearize_preop(struct entrypoint *ep, struct expression *expr)
{
	/*
	 * '*' is an lvalue access, and is fundamentally different
	 * from an arithmetic operation. Maybe it should have an
	 * expression type of its own..
	 */
	if (expr->op == '*')
		return linearize_access(ep, expr);
	if (expr->op == SPECIAL_INCREMENT || expr->op == SPECIAL_DECREMENT)
		return linearize_inc_dec(ep, expr, 0);
	return linearize_regular_preop(ep, expr);
}

static pseudo_t linearize_postop(struct entrypoint *ep, struct expression *expr)
{
	return linearize_inc_dec(ep, expr, 1);
}	

/*
 * Casts to pointers are "less safe" than other casts, since
 * they imply type-unsafe accesses. "void *" is a special
 * case, since you can't access through it anyway without another
 * cast.
 */
enum mtype {
	MTYPE_UINT,
	MTYPE_SINT,
	MTYPE_PTR,
	MTYPE_VPTR,	// TODO: must be removed ?
	MTYPE_FLOAT,
	MTYPE_BAD,
};

static enum mtype get_mtype(struct symbol *s)
{
	int sign = (s->ctype.modifiers & MOD_SIGNED) ? 1 : 0;

retry:	switch (s->type) {
	case SYM_NODE:
		s = s->ctype.base_type;
		goto retry;
	case SYM_PTR:
		if (s->ctype.base_type == &void_ctype)
			return MTYPE_VPTR;
		return MTYPE_PTR;
	case SYM_BITFIELD:
	case SYM_RESTRICT:
	case SYM_FOULED:
	case SYM_ENUM:
		s = s->ctype.base_type;
		/* fall-through */
	case_int:
		return sign ? MTYPE_SINT : MTYPE_UINT;
	case SYM_BASETYPE:
		if (s == &nullptr_ctype)
			return MTYPE_VPTR;
		if (s->ctype.base_type == &fp_type)
			return MTYPE_FLOAT;
		if (s->ctype.base_type == &int_type)
			goto case_int;
		/* fall-through */
	default:
		return MTYPE_BAD;
	}
}

static int get_cast_opcode(struct symbol *dst, struct symbol *src)
{
	enum mtype stype = get_mtype(src);
	enum mtype dtype = get_mtype(dst);

	switch (dtype) {
	case MTYPE_FLOAT:
		switch (stype) {
		case MTYPE_FLOAT:
			if (same_float_format(dst, src))
				return OP_NOP;
			return OP_FCVTF;
		case MTYPE_UINT:
			return OP_UCVTF;
		case MTYPE_SINT:
			return OP_SCVTF;
		default:
			return OP_BADOP;
		}
	case MTYPE_PTR:
		switch (stype) {
		case MTYPE_UINT:
		case MTYPE_SINT:
			return OP_UTPTR;
		case MTYPE_PTR:
		case MTYPE_VPTR:
			return OP_PTRCAST;
		default:
			return OP_BADOP;
		}
	case MTYPE_VPTR:
		switch (stype) {
		case MTYPE_PTR:
		case MTYPE_VPTR:
		case MTYPE_UINT:
			stype = MTYPE_UINT;
			/* fall through */
		case MTYPE_SINT:
			break;
		default:
			return OP_BADOP;
		}
		/* fall through */
	case MTYPE_UINT:
	case MTYPE_SINT:
		switch (stype) {
		case MTYPE_FLOAT:
			return dtype == MTYPE_UINT ? OP_FCVTU : OP_FCVTS;
		case MTYPE_PTR:
			return OP_PTRTU;
		case MTYPE_VPTR:
		case MTYPE_UINT:
		case MTYPE_SINT:
			if (dst->bit_size == src->bit_size) {
				int dst_w = effective_int_width(dst);
				int src_w = effective_int_width(src);

				if ((is_bitint_type(dst) || is_bitint_type(src) ||
				     is_bool_underlying_type(src)) &&
				    dst_w > 0 && src_w > 0) {
					if (dst_w < src_w)
						return OP_TRUNC;
					if (dst_w > src_w)
						return stype == MTYPE_SINT ?
							OP_SEXT : OP_ZEXT;
					if (dtype != stype &&
					    is_bitint_type(dst) &&
					    dst_w < dst->bit_size)
						return dtype == MTYPE_SINT ?
							OP_SEXT : OP_ZEXT;
				}
				return OP_NOP;
			}
			if (dst->bit_size  < src->bit_size)
				return OP_TRUNC;
			return stype == MTYPE_SINT ? OP_SEXT : OP_ZEXT;
		default:
			return OP_BADOP;
		}
		/* fall through */
	default:
		if (src->type == SYM_NODE)
			src = src->ctype.base_type;
		if (dst->type == SYM_NODE)
			dst = dst->ctype.base_type;
		if (src == dst)
			return OP_NOP;
		return OP_BADOP;
	}
}

static pseudo_t cast_pseudo(struct entrypoint *ep, pseudo_t src, struct symbol *from, struct symbol *to)
{
	const struct position pos = current_pos;
	pseudo_t result;
	struct instruction *insn;
	int opcode;

	if (src == VOID)
		return VOID;
	if (!from || !to)
		return VOID;
	if (from->bit_size < 0 || to->bit_size < 0)
		return VOID;
	opcode = get_cast_opcode(to, from);
	if (opcode == OP_BADOP)
		return VOID;
	if (is_bool_underlying_type(to) && !is_bool_underlying_type(from)) {
		result = add_convert_to_bool(ep, src, from);
		if (to->bit_size == bool_ctype.bit_size)
			return result;
		return cast_pseudo(ep, result, &bool_ctype, to);
	}
	switch (opcode) {
	case OP_NOP:
		return src;
	case OP_UTPTR:
		if (effective_int_width(from) == to->bit_size)
			break;
		if (src == value_pseudo(0))
			break;
		if (Wint_to_pointer_cast)
			warning(pos, "non size-preserving integer to pointer cast");
		src = cast_pseudo(ep, src, from, size_t_ctype);
		from = size_t_ctype;
		break;
	case OP_PTRTU:
		if (from->bit_size == effective_int_width(to))
			break;
		if (Wpointer_to_int_cast)
			warning(pos, "non size-preserving pointer to integer cast");
		if (from->bit_size == to->bit_size)
			break;
		src = cast_pseudo(ep, src, from, size_t_ctype);
		return cast_pseudo(ep, src, size_t_ctype, to);
	default:
		break;
	}
	insn = alloc_typed_instruction(opcode, to);
	result = alloc_pseudo(insn);
	insn->target = result;
	insn->orig_type = from;
	use_pseudo(insn, src, &insn->src);
	add_one_insn(ep, insn);
	return result;
}

static int map_opcode(int opcode, struct symbol *ctype)
{
	if (ctype && is_float_type(ctype))
		return opcode_table[opcode].to_float;
	if (ctype && (ctype->ctype.modifiers & MOD_SIGNED)) {
		switch(opcode) {
		case OP_DIVU: case OP_MODU: case OP_LSR:
			opcode++;
		}
	}
	return opcode;
}

static inline pseudo_t add_convert_to_bool(struct entrypoint *ep, pseudo_t src, struct symbol *type)
{
	pseudo_t zero;
	int op;

	if (!type || src == VOID)
		return VOID;
	if (is_bool_underlying_type(type))
		return src;
	if (src->type == PSEUDO_VAL && (src->value == 0 || src->value == 1))
		return src;
	if (is_float_type(type)) {
		if (is_binary128_float_type(type))
			zero = add_setfval_b128(ep, type, 0.0L, 0, 0);
		else if (is_ibm_double_double_type(type))
			zero = add_setfval_dd(ep, type, 0.0L, 0, 0);
		else
			zero = add_setfval(ep, type, 0.0);
		op = map_opcode(OP_SET_NE, type);
	} else {
		zero = value_pseudo(0);
		op = OP_SET_NE;
	}
	return add_cmp_op(ep, &bool_ctype, op, type, src, zero);
}

static pseudo_t linearize_expression_to_bool(struct entrypoint *ep, struct expression *expr)
{
	pseudo_t dst;
	dst = linearize_expression(ep, expr);
	dst = add_convert_to_bool(ep, dst, expr->ctype);
	return dst;
}

static pseudo_t linearize_assignment(struct entrypoint *ep, struct expression *expr)
{
	struct access_data ad = { NULL, };
	struct expression *target = expr->left;
	struct expression *src = expr->right;
	struct symbol *ctype;
	pseudo_t value;

	value = linearize_expression(ep, src);
	if (!target || !linearize_address_gen(ep, target, &ad))
		return value;
	if (expr->op != '=') {
		pseudo_t oldvalue = linearize_load_gen(ep, &ad);
		pseudo_t dst;
		static const int op_trans[] = {
			[SPECIAL_ADD_ASSIGN - SPECIAL_BASE] = OP_ADD,
			[SPECIAL_SUB_ASSIGN - SPECIAL_BASE] = OP_SUB,
			[SPECIAL_MUL_ASSIGN - SPECIAL_BASE] = OP_MUL,
			[SPECIAL_DIV_ASSIGN - SPECIAL_BASE] = OP_DIVU,
			[SPECIAL_MOD_ASSIGN - SPECIAL_BASE] = OP_MODU,
			[SPECIAL_SHL_ASSIGN - SPECIAL_BASE] = OP_SHL,
			[SPECIAL_SHR_ASSIGN - SPECIAL_BASE] = OP_LSR,
			[SPECIAL_AND_ASSIGN - SPECIAL_BASE] = OP_AND,
			[SPECIAL_OR_ASSIGN  - SPECIAL_BASE] = OP_OR,
			[SPECIAL_XOR_ASSIGN - SPECIAL_BASE] = OP_XOR
		};
		int opcode;

		if (!src)
			return VOID;

		struct symbol *shift_ctype = expr->shift_count_type ?:
					     expr->right->ctype;

		ctype = expr->op_ctype ?: src->ctype;
		oldvalue = cast_pseudo(ep, oldvalue, target->ctype, ctype);
		opcode = map_opcode(op_trans[expr->op - SPECIAL_BASE], ctype);
		value = shift_count_pseudo(value, opcode, shift_ctype, ctype);
		dst = add_binary_op(ep, ctype, opcode, oldvalue, value);
		record_shift_count_type(dst->def, shift_ctype);
		taint_undefined_behaviour(dst->def);
		value = cast_pseudo(ep, dst, ctype, expr->ctype);
	}
	value = linearize_store_gen(ep, value, &ad);
	return value;
}

static pseudo_t linearize_call_expression(struct entrypoint *ep, struct expression *expr)
{
	struct expression *arg, *fn;
	struct instruction *insn;
	pseudo_t retval, call;
	struct ctype *ctype = NULL;
	struct symbol *fntype;
	struct context *context;

	if (!expr->ctype)
		return VOID;

	fn = expr->fn;
	fntype = fn->ctype;

	// handle builtins
	if (fntype->op && fntype->op->linearize) {
		retval = fntype->op->linearize(ep, expr);
		if (retval)
			return retval;
	}

	ctype = &fntype->ctype;

	insn = alloc_typed_instruction(OP_CALL, expr->ctype);
	add_symbol(&insn->fntypes, fntype);
	{
		struct symbol *kr_fn = cbase_type(fntype);

		if (kr_fn && kr_fn->type == SYM_PTR)
			kr_fn = cbase_type(kr_fn->ctype.base_type);
		if (!kr_fn || kr_fn->type != SYM_FN || !kr_fn->kr_args)
			kr_fn = NULL;
		FOR_EACH_PTR(expr->args, arg) {
			struct symbol *arg_ctype = arg->ctype;
			pseudo_t new = linearize_expression(ep, arg);

			if (kr_fn && arg_ctype) {
				struct symbol *promoted =
					kr_promoted_param_type_abi(arg_ctype);

				if (promoted) {
					new = cast_pseudo(ep, new, arg_ctype,
							  promoted);
					arg_ctype = promoted;
				}
			}
			use_pseudo(insn, new, add_pseudo(&insn->arguments, new));
			add_symbol(&insn->fntypes, arg_ctype);
		} END_FOR_EACH_PTR(arg);
	}

	if (fn->type == EXPR_PREOP && fn->op == '*' && is_func_type(fn->ctype))
		fn = fn->unop;

	if (fn->type == EXPR_SYMBOL) {
		call = symbol_pseudo(ep, fn->symbol);
	} else {
		call = linearize_expression(ep, fn);
	}
	use_pseudo(insn, call, &insn->func);
	retval = VOID;
	if (expr->ctype != &void_ctype)
		retval = alloc_pseudo(insn);
	insn->target = retval;
	add_one_insn(ep, insn);

	if (ctype) {
		struct basic_block *post_call = NULL;

		FOR_EACH_PTR(ctype->contexts, context) {
			int in = context->in;
			int out = context->out;
			int check = 0;
			int context_diff;

			if (out < 0)
				continue;
			if (in < 0) {
				check = 1;
				in = 0;
			}
			context_diff = out - in;
			if (check || context_diff) {
				insn = alloc_instruction(OP_CONTEXT, 0);
				insn->increment = context_diff;
				insn->check = check;
				insn->context_expr = context->context;
				add_one_insn(ep, insn);
			}
		} END_FOR_EACH_PTR(context);

		FOR_EACH_PTR(ctype->contexts, context) {
			int in = context->in;
			int out = context->out;

			if (out >= 0)
				continue;
			if (retval == VOID) {
				warning(expr->pos, "nonsensical conditional output context with no condition");
				continue;
			}
			if (in) {
				warning(expr->pos, "nonsensical conditional input context");
				continue;
			}
			if (!post_call) {
				struct basic_block *set_context;
				pseudo_t cond = retval;

				if (expr->ctype && is_float_type(expr->ctype))
					cond = add_convert_to_bool(ep, retval, expr->ctype);
				post_call = alloc_basic_block(ep, expr->pos);
				set_context = alloc_basic_block(ep, expr->pos);
				add_branch(ep, cond, set_context, post_call);
				set_activeblock(ep, set_context);
			}
			insn = alloc_instruction(OP_CONTEXT, 0);
			insn->increment = -out;
			insn->check = 0;
			insn->context_expr = context->context;
			add_one_insn(ep, insn);
		} END_FOR_EACH_PTR(context);

		if (post_call) {
			add_goto(ep, post_call);
			set_activeblock(ep, post_call);
		}

		if (ctype->modifiers & MOD_NORETURN)
			add_unreachable(ep);
	}

	return retval;
}

static pseudo_t linearize_binop_bool(struct entrypoint *ep, struct expression *expr)
{
	pseudo_t src1, src2, dst;
	int op = (expr->op == SPECIAL_LOGICAL_OR) ? OP_OR : OP_AND;

	src1 = linearize_expression_to_bool(ep, expr->left);
	src2 = linearize_expression_to_bool(ep, expr->right);
	dst = add_binary_op(ep, &bool_ctype, op, src1, src2);
	if (expr->ctype != &bool_ctype)
		dst = cast_pseudo(ep, dst, &bool_ctype, expr->ctype);
	return dst;
}

static pseudo_t linearize_binop(struct entrypoint *ep, struct expression *expr)
{
	pseudo_t src1, src2, dst;
	static const int opcode[] = {
		['+'] = OP_ADD, ['-'] = OP_SUB,
		['*'] = OP_MUL, ['/'] = OP_DIVU,
		['%'] = OP_MODU, ['&'] = OP_AND,
		['|'] = OP_OR,  ['^'] = OP_XOR,
		[SPECIAL_LEFTSHIFT] = OP_SHL,
		[SPECIAL_RIGHTSHIFT] = OP_LSR,
	};
	int op;

	src1 = linearize_expression(ep, expr->left);
	src2 = linearize_expression(ep, expr->right);
	op = map_opcode(opcode[expr->op], expr->ctype);
	src2 = shift_count_pseudo(src2, op, expr->right->ctype, expr->ctype);
	dst = add_binary_op(ep, expr->ctype, op, src1, src2);
	record_shift_count_type(dst->def, expr->right->ctype);
	taint_undefined_behaviour(dst->def);
	return dst;
}

static pseudo_t linearize_logical_branch(struct entrypoint *ep, struct expression *expr, struct basic_block *bb_true, struct basic_block *bb_false);

static pseudo_t linearize_cond_branch(struct entrypoint *ep, struct expression *expr, struct basic_block *bb_true, struct basic_block *bb_false);

static pseudo_t linearize_select(struct entrypoint *ep, struct expression *expr)
{
	pseudo_t cond, valt, valf, res;
	struct instruction *insn;

	valt = linearize_expression(ep, expr->cond_true);
	valf = linearize_expression(ep, expr->cond_false);
	cond = linearize_expression(ep, expr->conditional);
	if (!expr->cond_true)
		valt = cond;
	if (expr->conditional && is_float_type(expr->conditional->ctype))
		cond = add_convert_to_bool(ep, cond, expr->conditional->ctype);

	insn = alloc_typed_instruction(OP_SEL, expr->ctype);
	use_pseudo(insn, cond, &insn->src1);
	use_pseudo(insn, valt, &insn->src2);
	use_pseudo(insn, valf, &insn->src3);

	res = alloc_pseudo(insn);
	insn->target = res;
	add_one_insn(ep, insn);
	return res;
}

static pseudo_t add_join_conditional(struct entrypoint *ep, struct expression *expr,
				     pseudo_t phi1, pseudo_t phi2)
{
	pseudo_t target;
	struct instruction *phi_node;

	if (phi1 == VOID)
		return (phi2 == VOID) ? phi2 : phi2->def->src;
	if (phi2 == VOID)
		return (phi1 == VOID) ? phi1 : phi1->def->src;

	phi_node = alloc_typed_instruction(OP_PHI, expr->ctype);
	link_phi(phi_node, phi1);
	link_phi(phi_node, phi2);
	phi_node->target = target = alloc_pseudo(phi_node);
	add_one_insn(ep, phi_node);
	return target;
}	

static pseudo_t linearize_short_conditional(struct entrypoint *ep, struct expression *expr,
					    struct expression *cond,
					    struct expression *expr_false)
{
	pseudo_t src1, src2;
	struct basic_block *bb_false;
	struct basic_block *merge;
	pseudo_t phi1, phi2;

	if (!expr_false || !ep->active)
		return VOID;

	bb_false = alloc_basic_block(ep, expr_false->pos);
	merge = alloc_basic_block(ep, expr->pos);

	if (expr->ctype == &void_ctype || type_size(expr->ctype) <= 0) {
		linearize_cond_branch(ep, cond, merge, bb_false);
		set_activeblock(ep, bb_false);
		linearize_expression(ep, expr_false);
		set_activeblock(ep, merge);
		return VOID;
	}

	src1 = linearize_expression(ep, cond);
	phi1 = alloc_phi(ep->active, src1, expr->ctype);
	{
		pseudo_t bcond = src1;

		if (cond->ctype && is_float_type(cond->ctype))
			bcond = add_convert_to_bool(ep, src1, cond->ctype);
		add_branch(ep, bcond, merge, bb_false);
	}

	set_activeblock(ep, bb_false);
	src2 = linearize_expression(ep, expr_false);
	phi2 = alloc_phi(ep->active, src2, expr->ctype);
	set_activeblock(ep, merge);

	return add_join_conditional(ep, expr, phi1, phi2);
}

static pseudo_t linearize_conditional(struct entrypoint *ep, struct expression *expr,
				      struct expression *cond,
				      struct expression *expr_true,
				      struct expression *expr_false)
{
	pseudo_t src1, src2;
	pseudo_t phi1, phi2;
	struct basic_block *bb_true, *bb_false, *merge;

	if (!cond || !expr_true || !expr_false || !ep->active)
		return VOID;
	bb_true = alloc_basic_block(ep, expr_true->pos);
	bb_false = alloc_basic_block(ep, expr_false->pos);
	merge = alloc_basic_block(ep, expr->pos);

	linearize_cond_branch(ep, cond, bb_true, bb_false);

	if (expr->ctype == &void_ctype || type_size(expr->ctype) <= 0) {
		set_activeblock(ep, bb_true);
		linearize_expression(ep, expr_true);
		add_goto(ep, merge);

		set_activeblock(ep, bb_false);
		linearize_expression(ep, expr_false);
		set_activeblock(ep, merge);
		return VOID;
	}

	set_activeblock(ep, bb_true);
	src1 = linearize_expression(ep, expr_true);
	phi1 = alloc_phi(ep->active, src1, expr->ctype);
	add_goto(ep, merge); 

	set_activeblock(ep, bb_false);
	src2 = linearize_expression(ep, expr_false);
	phi2 = alloc_phi(ep->active, src2, expr->ctype);
	set_activeblock(ep, merge);

	return add_join_conditional(ep, expr, phi1, phi2);
}

static void insert_phis(struct basic_block *bb, pseudo_t src, struct symbol *ctype,
	struct instruction *node)
{
	struct basic_block *parent;

	FOR_EACH_PTR(bb->parents, parent) {
		struct instruction *phisrc = alloc_phisrc(src, ctype);
		insert_last_instruction(parent, phisrc);
		link_phi(node, phisrc->target);
	} END_FOR_EACH_PTR(parent);
}

static pseudo_t linearize_logical(struct entrypoint *ep, struct expression *expr)
{
	struct symbol *ctype = expr->ctype;
	struct basic_block *other, *merge;
	struct instruction *node;
	pseudo_t src1, src2, phi2;

	if (!ep->active || !expr->left || !expr->right)
		return VOID;

	other = alloc_basic_block(ep, expr->right->pos);
	merge = alloc_basic_block(ep, expr->pos);
	node = alloc_phi_node(merge, ctype, NULL);

	// LHS and its shortcut
	if (expr->op == SPECIAL_LOGICAL_OR) {
		linearize_cond_branch(ep, expr->left, merge, other);
		src1 = value_pseudo(1);
	} else {
		linearize_cond_branch(ep, expr->left, other, merge);
		src1 = value_pseudo(0);
	}
	insert_phis(merge, src1, ctype, node);

	// RHS
	set_activeblock(ep, other);
	src2 = linearize_expression_to_bool(ep, expr->right);
	src2 = cast_pseudo(ep, src2, &bool_ctype, ctype);
	phi2 = alloc_phi(ep->active, src2, ctype);
	if (phi2 != VOID)
		link_phi(node, phi2);

	// join
	set_activeblock(ep, merge);
	add_instruction(&merge->insns, node);
	return node->target;
}

static pseudo_t linearize_compare(struct entrypoint *ep, struct expression *expr)
{
	static const int cmpop[] = {
		['>'] = OP_SET_GT, ['<'] = OP_SET_LT,
		[SPECIAL_EQUAL] = OP_SET_EQ,
		[SPECIAL_NOTEQUAL] = OP_SET_NE,
		[SPECIAL_GTE] = OP_SET_GE,
		[SPECIAL_LTE] = OP_SET_LE,
		[SPECIAL_UNSIGNED_LT] = OP_SET_B,
		[SPECIAL_UNSIGNED_GT] = OP_SET_A,
		[SPECIAL_UNSIGNED_LTE] = OP_SET_BE,
		[SPECIAL_UNSIGNED_GTE] = OP_SET_AE,
	};
	struct symbol *itype = expr->right->ctype;
	int op = opcode_float(cmpop[expr->op], itype);
	pseudo_t src1 = linearize_expression(ep, expr->left);
	pseudo_t src2 = linearize_expression(ep, expr->right);
	pseudo_t dst = add_cmp_op(ep, expr->ctype, op, itype, src1, src2);
	return dst;
}


static pseudo_t linearize_cond_branch(struct entrypoint *ep, struct expression *expr, struct basic_block *bb_true, struct basic_block *bb_false)
{
	pseudo_t cond;

	if (!expr || !valid_type(expr->ctype) || !bb_reachable(ep->active))
		return VOID;

	switch (expr->type) {

	case EXPR_STRING:
	case EXPR_VALUE:
		add_goto(ep, (expr->value || expr->value_hi) ? bb_true : bb_false);
		break;
	case EXPR_FVALUE:
		add_goto(ep, !fvalue_is_zero(expr) ? bb_true : bb_false);
		break;
	case EXPR_LOGICAL:
		linearize_logical_branch(ep, expr, bb_true, bb_false);
		break;
	case EXPR_COMPARE:
		cond = linearize_compare(ep, expr);
		add_branch(ep, cond, bb_true, bb_false);
		break;
	case EXPR_PREOP:
		if (expr->op == '!')
			return linearize_cond_branch(ep, expr->unop, bb_false, bb_true);
		/* fall through */
	default:
		cond = linearize_expression_to_bool(ep, expr);
		add_branch(ep, cond, bb_true, bb_false);
		break;
	}
	return VOID;
}


static pseudo_t linearize_logical_branch(struct entrypoint *ep, struct expression *expr, struct basic_block *bb_true, struct basic_block *bb_false)
{
	struct basic_block *next = alloc_basic_block(ep, expr->pos);

	if (expr->op == SPECIAL_LOGICAL_OR)
		linearize_cond_branch(ep, expr->left, bb_true, next);
	else
		linearize_cond_branch(ep, expr->left, next, bb_false);
	set_activeblock(ep, next);
	linearize_cond_branch(ep, expr->right, bb_true, bb_false);
	return VOID;
}

static pseudo_t linearize_cast(struct entrypoint *ep, struct expression *expr)
{
	pseudo_t src;
	struct expression *orig = expr->cast_expression;

	if (!orig)
		return VOID;

	src = linearize_expression(ep, orig);
	return cast_pseudo(ep, src, orig->ctype, expr->ctype);
}

struct init_repeat {
	unsigned int nr;
	unsigned int stride;
	const struct init_repeat *parent;
};

#define INIT_UNROLL_LIMIT 64

static void emit_init_stores_unrolled(struct entrypoint *ep, pseudo_t value,
				      struct access_data *ad,
				      const struct init_repeat *rep)
{
	unsigned int saved_offset, i;

	if (!rep) {
		linearize_store_gen(ep, value, ad);
		return;
	}
	saved_offset = ad->offset;
	for (i = 0; i < rep->nr; i++) {
		ad->offset = saved_offset + i * rep->stride;
		emit_init_stores_unrolled(ep, value, ad, rep->parent);
	}
	ad->offset = saved_offset;
}

static unsigned long pow2_align(unsigned long long v)
{
	unsigned long long low;

	if (!v)
		return 0;
	low = v & -v;
	return low > (1ULL << 30) ? (1UL << 30) : (unsigned long)low;
}

static void emit_init_stores_loop(struct entrypoint *ep, pseudo_t value,
				  pseudo_t base_ptr, struct symbol *type,
				  unsigned int align,
				  const struct init_repeat *rep)
{
	struct basic_block *pre_bb, *loop_bb, *exit_bb;
	struct instruction *phi_node;
	pseudo_t end_ptr, phi_entry, loop_ptr, next_ptr, cond, phi_back;
	unsigned long long span;

	if (!ep->active)
		return;
	if (!rep) {
		struct access_data store_ad = { NULL, };
		store_ad.address = base_ptr;
		store_ad.type = type;
		store_ad.align = align;
		linearize_store_gen(ep, value, &store_ad);
		return;
	}

	pre_bb = ep->active;
	span = (unsigned long long)rep->nr * rep->stride;
	end_ptr = add_binary_op(ep, &ptr_ctype, OP_ADD, base_ptr,
				value_pseudo(span));
	loop_bb = alloc_basic_block(ep, current_pos);
	exit_bb = alloc_basic_block(ep, current_pos);

	phi_node = alloc_phi_node(loop_bb, &ptr_ctype, NULL);
	add_phi_node(loop_bb, phi_node);
	phi_entry = alloc_phi(pre_bb, base_ptr, &ptr_ctype);
	link_phi(phi_node, phi_entry);
	add_goto(ep, loop_bb);

	set_activeblock(ep, loop_bb);
	loop_ptr = phi_node->target;
	emit_init_stores_loop(ep, value, loop_ptr, type, align, rep->parent);

	next_ptr = add_binary_op(ep, &ptr_ctype, OP_ADD, loop_ptr,
				 value_pseudo(rep->stride));
	cond = add_cmp_op(ep, &bool_ctype, OP_SET_NE, &ptr_ctype,
			  next_ptr, end_ptr);
	phi_back = alloc_phi(ep->active, next_ptr, &ptr_ctype);
	link_phi(phi_node, phi_back);
	add_branch(ep, cond, loop_bb, exit_bb);

	set_activeblock(ep, exit_bb);
}

static void emit_init_stores(struct entrypoint *ep, pseudo_t value,
			     struct access_data *ad,
			     const struct init_repeat *rep,
			     unsigned int total_stores)
{
	struct access_data loop_ad = { NULL, };
	const struct init_repeat *r;
	pseudo_t base_ptr;

	if (!ep->active)
		return;
	if (!rep) {
		linearize_store_gen(ep, value, ad);
		return;
	}
	if (total_stores <= INIT_UNROLL_LIMIT) {
		emit_init_stores_unrolled(ep, value, ad, rep);
		return;
	}

	loop_ad.align = ad->align;
	note_access_align(&loop_ad, sym_access_align(ad->type));
	if (ad->offset)
		note_access_align(&loop_ad,
				  pow2_align((unsigned long long)ad->offset));
	for (r = rep; r; r = r->parent) {
		if (r->nr > 1 && r->stride)
			note_access_align(&loop_ad, pow2_align(r->stride));
	}

	base_ptr = ad->address;
	if (base_ptr->type == PSEUDO_SYM) {
		struct instruction *symaddr;

		symaddr = alloc_typed_instruction(OP_SYMADDR, &ptr_ctype);
		base_ptr = alloc_pseudo(symaddr);
		symaddr->target = base_ptr;
		use_pseudo(symaddr, ad->address, &symaddr->src);
		add_one_insn(ep, symaddr);
	}
	if (ad->offset)
		base_ptr = add_binary_op(ep, &ptr_ctype, OP_ADD, base_ptr,
					 value_pseudo(ad->offset));
	emit_init_stores_loop(ep, value, base_ptr, ad->type,
			      loop_ad.align, rep);
}

#define LIN_UNION_INLINE_DIMS 8

struct lin_union_dim {
	unsigned int nr;
	unsigned int stride;
};

struct lin_union_box {
	unsigned long long base;
	unsigned int ndims;
	unsigned int cap;
	struct lin_union_dim inline_dims[LIN_UNION_INLINE_DIMS];
	struct lin_union_dim *heap_dims;
};

static inline struct lin_union_dim *lin_box_dims(struct lin_union_box *b)
{
	return b->heap_dims ? b->heap_dims : b->inline_dims;
}

static inline const struct lin_union_dim *
lin_box_dims_const(const struct lin_union_box *b)
{
	return b->heap_dims ? b->heap_dims : b->inline_dims;
}

static void lin_box_free(struct lin_union_box *b)
{
	free(b->heap_dims);
	b->heap_dims = NULL;
	b->ndims = 0;
	b->cap = 0;
}

static bool lin_box_ensure_cap(struct lin_union_box *b, unsigned int need)
{
	unsigned int new_cap;
	struct lin_union_dim *buf;

	if (need <= LIN_UNION_INLINE_DIMS)
		return true;
	if (b->heap_dims && need <= b->cap)
		return true;
	new_cap = b->cap ? b->cap * 2 : LIN_UNION_INLINE_DIMS * 2;
	while (new_cap < need)
		new_cap *= 2;
	buf = xcalloc(new_cap, sizeof(*buf));
	if (b->ndims)
		memcpy(buf, lin_box_dims_const(b), b->ndims * sizeof(*buf));
	free(b->heap_dims);
	b->heap_dims = buf;
	b->cap = new_cap;
	return true;
}

static bool lin_box_copy(struct lin_union_box *dst,
			 const struct lin_union_box *src)
{
	dst->base = src->base;
	dst->ndims = 0;
	dst->cap = 0;
	dst->heap_dims = NULL;
	if (!lin_box_ensure_cap(dst, src->ndims))
		return false;
	if (src->ndims)
		memcpy(lin_box_dims(dst), lin_box_dims_const(src),
		       src->ndims * sizeof(struct lin_union_dim));
	dst->ndims = src->ndims;
	return true;
}

static bool lin_box_slice_tail(struct lin_union_box *dst,
			       const struct lin_union_box *src)
{
	unsigned int n = src->ndims > 0 ? src->ndims - 1 : 0;

	dst->base = 0;
	dst->ndims = 0;
	dst->cap = 0;
	dst->heap_dims = NULL;
	if (!lin_box_ensure_cap(dst, n))
		return false;
	if (n)
		memcpy(lin_box_dims(dst), lin_box_dims_const(src) + 1,
		       n * sizeof(struct lin_union_dim));
	dst->ndims = n;
	return true;
}

static bool lin_box_append_dim(struct lin_union_box *b,
			       unsigned int nr, unsigned int stride)
{
	struct lin_union_dim *dims;

	if (nr <= 1)
		return true;
	if (!lin_box_ensure_cap(b, b->ndims + 1))
		return false;
	dims = lin_box_dims(b);
	dims[b->ndims].nr = nr;
	dims[b->ndims].stride = stride;
	b->ndims++;
	return true;
}

struct lin_box_list {
	struct lin_union_box *items;
	unsigned int nr;
	unsigned int cap;
	struct lin_union_box inline_buf[8];
};

struct lin_active_union {
	struct lin_union_box box;
	struct symbol *union_type;
	struct symbol *member;
	unsigned int depth;
};

struct lin_union_set {
	struct lin_active_union *items;
	unsigned int nr;
	unsigned int cap;
	struct lin_active_union inline_buf[8];
};

static void lin_box_list_init(struct lin_box_list *list)
{
	list->items = list->inline_buf;
	list->nr = 0;
	list->cap = ARRAY_SIZE(list->inline_buf);
}

static void lin_box_list_free(struct lin_box_list *list)
{
	unsigned int i;

	for (i = 0; i < list->nr; i++)
		lin_box_free(&list->items[i]);
	if (list->items != list->inline_buf)
		free(list->items);
}

static void lin_box_list_push(struct lin_box_list *list,
			      const struct lin_union_box *box)
{
	if (list->nr == list->cap) {
		unsigned int new_cap = list->cap * 2;
		struct lin_union_box *buf = xcalloc(new_cap, sizeof(*buf));

		memcpy(buf, list->items, list->nr * sizeof(*buf));
		if (list->items != list->inline_buf)
			free(list->items);
		list->items = buf;
		list->cap = new_cap;
	}
	if (!lin_box_copy(&list->items[list->nr], box))
		return;
	list->nr++;
}

static void lin_union_set_init(struct lin_union_set *set)
{
	set->items = set->inline_buf;
	set->nr = 0;
	set->cap = ARRAY_SIZE(set->inline_buf);
}

static void lin_union_set_free(struct lin_union_set *set)
{
	unsigned int i;

	for (i = 0; i < set->nr; i++)
		lin_box_free(&set->items[i].box);
	if (set->items != set->inline_buf)
		free(set->items);
}

static void lin_union_set_move(struct lin_union_set *dst,
			       struct lin_union_set *src)
{
	lin_union_set_free(dst);
	if (src->items == src->inline_buf) {
		dst->items = dst->inline_buf;
		dst->nr = src->nr;
		dst->cap = ARRAY_SIZE(dst->inline_buf);
		memcpy(dst->inline_buf, src->inline_buf,
		       src->nr * sizeof(src->inline_buf[0]));
	} else {
		dst->items = src->items;
		dst->nr = src->nr;
		dst->cap = src->cap;
	}
	src->items = src->inline_buf;
	src->nr = 0;
	src->cap = ARRAY_SIZE(src->inline_buf);
}

static void lin_union_set_push(struct lin_union_set *set,
			       const struct lin_union_box *box,
			       struct symbol *union_type,
			       struct symbol *member,
			       unsigned int depth)
{
	if (set->nr == set->cap) {
		unsigned int new_cap = set->cap * 2;
		struct lin_active_union *buf = xcalloc(new_cap, sizeof(*buf));

		memcpy(buf, set->items, set->nr * sizeof(*buf));
		if (set->items != set->inline_buf)
			free(set->items);
		set->items = buf;
		set->cap = new_cap;
	}
	if (!lin_box_copy(&set->items[set->nr].box, box))
		return;
	set->items[set->nr].union_type = union_type;
	set->items[set->nr].member = member;
	set->items[set->nr].depth = depth;
	set->nr++;
}

static bool lin_box_span(const struct lin_union_box *b,
			 unsigned long long *span_out,
			 bool *hierarchical)
{
	const struct lin_union_dim *dims = lin_box_dims_const(b);
	unsigned long long span = 0;
	int i;

	*hierarchical = true;
	for (i = (int)b->ndims - 1; i >= 0; i--) {
		unsigned int nr = dims[i].nr;
		unsigned int stride = dims[i].stride;
		unsigned long long step;

		if (nr < 2 || stride == 0) {
			*hierarchical = false;
			return false;
		}
		if (i + 1 < (int)b->ndims && stride <= dims[i + 1].stride)
			*hierarchical = false;
		if (span >= stride)
			*hierarchical = false;
		step = (unsigned long long)(nr - 1) * stride;
		if (step / stride != nr - 1 || step > ~0ULL - span) {
			*hierarchical = false;
			return false;
		}
		span += step;
	}
	if (b->base > ~0ULL - span) {
		*hierarchical = false;
		return false;
	}
	*span_out = span;
	return true;
}

static bool lin_box_prepend_dim(struct lin_union_box *b,
				unsigned int nr, unsigned int stride)
{
	struct lin_union_dim *dims;

	if (nr <= 1)
		return true;
	if (!lin_box_ensure_cap(b, b->ndims + 1))
		return false;
	dims = lin_box_dims(b);
	if (b->ndims)
		memmove(dims + 1, dims, b->ndims * sizeof(*dims));
	dims[0].nr = nr;
	dims[0].stride = stride;
	b->ndims++;
	return true;
}

static bool lin_box_intersect_span(const struct lin_union_box *e,
				   const struct lin_union_box *b,
				   unsigned long long w,
				   struct lin_box_list *out)
{
	const struct lin_union_dim *e_dims = lin_box_dims_const(e);
	const struct lin_union_dim *b_dims = lin_box_dims_const(b);
	unsigned long long e_span, b_span, b_hi;
	bool e_hier, b_hier;

	if (!lin_box_span(e, &e_span, &e_hier) ||
	    !lin_box_span(b, &b_span, &b_hier))
		return false;
	if (w > ~0ULL - (b->base + b_span))
		return false;
	b_hi = b->base + b_span + w;
	if (e->base + e_span < b->base || b_hi < e->base)
		return true;
	if (e->ndims == 0 && b->ndims == 0) {
		lin_box_list_push(out, e);
		return true;
	}
	if (!e_hier || !b_hier)
		return false;

	if (b->ndims == 0) {
		unsigned int S = e_dims[0].stride;
		unsigned int nE = e_dims[0].nr;
		struct lin_union_box e_sub;
		unsigned long long sub_span;
		bool sub_hier, ok = false;
		unsigned long long i_ov_lo, i_ov_hi, i_full_lo, i_full_hi, i;

		if (!lin_box_slice_tail(&e_sub, e))
			return false;
		if (!lin_box_span(&e_sub, &sub_span, &sub_hier) || sub_span >= S)
			goto out_b0;

		if (b->base <= e->base + sub_span) {
			i_ov_lo = 0;
		} else {
			unsigned long long d = b->base - (e->base + sub_span);
			i_ov_lo = (d - 1) / S + 1;
			if (i_ov_lo > nE)
				i_ov_lo = nE;
		}
		if (b_hi < e->base) {
			i_ov_hi = 0;
		} else {
			unsigned long long q = (b_hi - e->base) / S;
			i_ov_hi = q >= nE ? nE : q + 1;
		}

		if (b->base <= e->base) {
			i_full_lo = 0;
		} else {
			unsigned long long d = b->base - e->base;
			i_full_lo = (d - 1) / S + 1;
			if (i_full_lo > nE)
				i_full_lo = nE;
		}
		if (b_hi < e->base + sub_span) {
			i_full_hi = 0;
		} else {
			unsigned long long q = (b_hi - (e->base + sub_span)) / S;
			i_full_hi = q >= nE ? nE : q + 1;
		}

		if (i_full_lo >= i_full_hi) {
			for (i = i_ov_lo; i < i_ov_hi; i++) {
				e_sub.base = e->base + i * S;
				if (!lin_box_intersect_span(&e_sub, b, w, out))
					goto out_b0;
			}
			ok = true;
			goto out_b0;
		}

		for (i = i_ov_lo; i < i_full_lo; i++) {
			e_sub.base = e->base + i * S;
			if (!lin_box_intersect_span(&e_sub, b, w, out))
				goto out_b0;
		}
		{
			struct lin_union_box full;

			if (!lin_box_copy(&full, &e_sub))
				goto out_b0;
			full.base = e->base + i_full_lo * S;
			if (!lin_box_prepend_dim(&full,
						 (unsigned int)(i_full_hi - i_full_lo), S)) {
				lin_box_free(&full);
				goto out_b0;
			}
			lin_box_list_push(out, &full);
			lin_box_free(&full);
		}
		for (i = i_full_hi; i < i_ov_hi; i++) {
			e_sub.base = e->base + i * S;
			if (!lin_box_intersect_span(&e_sub, b, w, out))
				goto out_b0;
		}
		ok = true;
out_b0:
		lin_box_free(&e_sub);
		return ok;
	}

	{
		unsigned int sE = e->ndims > 0 ? e_dims[0].stride : 0;
		unsigned int sB = b_dims[0].stride;
		unsigned int S = sE >= sB ? sE : sB;
		unsigned int nE, nB;
		struct lin_union_box e_sub = { 0 }, b_sub = { 0 };
		unsigned long long e_sub_span, b_sub_span, r;
		bool e_sub_hier, b_sub_hier, ok = false;
		long long q;

		if (sE == S) {
			nE = e_dims[0].nr;
			if (!lin_box_slice_tail(&e_sub, e))
				goto out_eb;
		} else {
			nE = 1;
			if (!lin_box_copy(&e_sub, e))
				goto out_eb;
		}
		e_sub.base = 0;

		if (sB == S) {
			nB = b_dims[0].nr;
			if (!lin_box_slice_tail(&b_sub, b))
				goto out_eb;
		} else {
			nB = 1;
			if (!lin_box_copy(&b_sub, b))
				goto out_eb;
		}
		b_sub.base = 0;

		if (!lin_box_span(&e_sub, &e_sub_span, &e_sub_hier) ||
		    !lin_box_span(&b_sub, &b_sub_span, &b_sub_hier) ||
		    e_sub_span >= S || w > ~0ULL - b_sub_span ||
		    b_sub_span + w >= S)
			goto out_eb;

		if (b->base >= e->base) {
			unsigned long long diff = b->base - e->base;
			q = (long long)(diff / S);
			r = diff % S;
		} else {
			unsigned long long diff = e->base - b->base;
			unsigned long long q_abs = (diff - 1) / S + 1;
			q = -(long long)q_abs;
			r = q_abs * S - diff;
		}

		{
			unsigned long long i_lo = q > 0 ? (unsigned long long)q : 0;
			long long i_hi_b = (long long)nB + q;
			unsigned long long i_hi = i_hi_b <= 0 ? 0 :
				((unsigned long long)i_hi_b < nE ?
				 (unsigned long long)i_hi_b : nE);

			if (i_lo < i_hi) {
				struct lin_box_list sub_out;
				unsigned int k;

				lin_box_list_init(&sub_out);
				e_sub.base = 0;
				b_sub.base = r;
				if (!lin_box_intersect_span(&e_sub, &b_sub, w, &sub_out)) {
					lin_box_list_free(&sub_out);
					goto out_eb;
				}
				for (k = 0; k < sub_out.nr; k++) {
					struct lin_union_box *res = &sub_out.items[k];
					res->base = e->base + i_lo * S + res->base;
					if (!lin_box_prepend_dim(res,
								 (unsigned int)(i_hi - i_lo), S)) {
						lin_box_list_free(&sub_out);
						goto out_eb;
					}
					lin_box_list_push(out, res);
				}
				lin_box_list_free(&sub_out);
			}
		}

		if (r > 0) {
			long long q1 = q + 1;
			unsigned long long i_lo = q1 > 0 ? (unsigned long long)q1 : 0;
			long long i_hi_b = (long long)nB + q1;
			unsigned long long i_hi = i_hi_b <= 0 ? 0 :
				((unsigned long long)i_hi_b < nE ?
				 (unsigned long long)i_hi_b : nE);

			if (i_lo < i_hi) {
				struct lin_box_list sub_out;
				unsigned int k;

				lin_box_list_init(&sub_out);
				e_sub.base = S - r;
				b_sub.base = 0;
				if (!lin_box_intersect_span(&e_sub, &b_sub, w, &sub_out)) {
					lin_box_list_free(&sub_out);
					goto out_eb;
				}
				for (k = 0; k < sub_out.nr; k++) {
					struct lin_union_box *res = &sub_out.items[k];
					res->base = e->base + i_lo * S +
						    (res->base - (S - r));
					if (!lin_box_prepend_dim(res,
								 (unsigned int)(i_hi - i_lo), S)) {
						lin_box_list_free(&sub_out);
						goto out_eb;
					}
					lin_box_list_push(out, res);
				}
				lin_box_list_free(&sub_out);
			}
		}
		ok = true;
out_eb:
		lin_box_free(&e_sub);
		lin_box_free(&b_sub);
		return ok;
	}
}

static bool lin_box_to_coords(const struct lin_union_box *root,
			      const struct lin_union_box *sub,
			      unsigned int *lo, unsigned int *hi)
{
	const struct lin_union_dim *r_dims = lin_box_dims_const(root);
	const struct lin_union_dim *s_dims = lin_box_dims_const(sub);
	unsigned long long rem;
	unsigned int k, m = 0;

	if (sub->base < root->base)
		return false;
	rem = sub->base - root->base;
	for (k = 0; k < root->ndims; k++) {
		unsigned int S = r_dims[k].stride;
		unsigned int nR = r_dims[k].nr;
		unsigned long long q = rem / S;
		unsigned int cnt;

		rem %= S;
		if (m < sub->ndims && s_dims[m].stride == S)
			cnt = s_dims[m++].nr;
		else
			cnt = 1;
		if (q >= nR || cnt == 0 || q + cnt > nR)
			return false;
		lo[k] = (unsigned int)q;
		hi[k] = (unsigned int)(q + cnt);
	}
	return rem == 0 && m == sub->ndims;
}

static bool lin_box_from_coords(const struct lin_union_box *root,
				const unsigned int *lo, const unsigned int *hi,
				struct lin_union_box *out)
{
	const struct lin_union_dim *r_dims = lin_box_dims_const(root);
	unsigned int k;

	out->base = root->base;
	out->ndims = 0;
	out->cap = 0;
	out->heap_dims = NULL;
	for (k = 0; k < root->ndims; k++) {
		unsigned int cnt = hi[k] - lo[k];
		out->base += (unsigned long long)lo[k] * r_dims[k].stride;
		if (cnt > 1 && !lin_box_append_dim(out, cnt, r_dims[k].stride)) {
			lin_box_free(out);
			return false;
		}
	}
	return true;
}

static void lin_box_subtract_list(const struct lin_union_box *root,
				  const struct lin_box_list *subs,
				  struct lin_box_list *out)
{
	unsigned int inline_coords[8 * LIN_UNION_INLINE_DIMS];
	unsigned int *coords = inline_coords;
	unsigned int *slo, *shi, *clo, *chi, *ilo, *ihi, *plo, *phi;
	unsigned int ndims = root->ndims;
	struct lin_box_list cur, next;
	unsigned int s, c;

	if (ndims > LIN_UNION_INLINE_DIMS)
		coords = xcalloc(8 * (size_t)ndims, sizeof(*coords));
	slo = coords;
	shi = slo + ndims;
	clo = shi + ndims;
	chi = clo + ndims;
	ilo = chi + ndims;
	ihi = ilo + ndims;
	plo = ihi + ndims;
	phi = plo + ndims;

	lin_box_list_init(&cur);
	lin_box_list_push(&cur, root);

	for (s = 0; s < subs->nr && cur.nr > 0; s++) {
		if (!lin_box_to_coords(root, &subs->items[s], slo, shi))
			continue;
		lin_box_list_init(&next);
		for (c = 0; c < cur.nr; c++) {
			unsigned int k;
			bool overlap = true;

			if (!lin_box_to_coords(root, &cur.items[c], clo, chi)) {
				lin_box_list_push(&next, &cur.items[c]);
				continue;
			}
			for (k = 0; k < ndims; k++) {
				ilo[k] = clo[k] > slo[k] ? clo[k] : slo[k];
				ihi[k] = chi[k] < shi[k] ? chi[k] : shi[k];
				if (ilo[k] >= ihi[k]) {
					overlap = false;
					break;
				}
			}
			if (!overlap) {
				lin_box_list_push(&next, &cur.items[c]);
				continue;
			}
			for (k = 0; k < ndims; k++) {
				if (clo[k] < ilo[k]) {
					struct lin_union_box piece;

					memcpy(plo, clo, ndims * sizeof(*plo));
					memcpy(phi, chi, ndims * sizeof(*phi));
					phi[k] = ilo[k];
					if (lin_box_from_coords(root, plo, phi, &piece)) {
						lin_box_list_push(&next, &piece);
						lin_box_free(&piece);
					}
				}
				if (ihi[k] < chi[k]) {
					struct lin_union_box piece;

					memcpy(plo, clo, ndims * sizeof(*plo));
					memcpy(phi, chi, ndims * sizeof(*phi));
					plo[k] = ihi[k];
					if (lin_box_from_coords(root, plo, phi, &piece)) {
						lin_box_list_push(&next, &piece);
						lin_box_free(&piece);
					}
				}
				clo[k] = ilo[k];
				chi[k] = ihi[k];
			}
		}
		lin_box_list_free(&cur);
		cur = next;
		if (next.items == next.inline_buf)
			cur.items = cur.inline_buf;
	}

	for (c = 0; c < cur.nr; c++)
		lin_box_list_push(out, &cur.items[c]);
	lin_box_list_free(&cur);
	if (coords != inline_coords)
		free(coords);
}

static void lin_union_set_drop_span(struct lin_union_set *set,
				    const struct lin_union_box *box,
				    unsigned int span,
				    unsigned int min_depth)
{
	struct lin_union_set next;
	unsigned int i;

	if (!span || !set->nr)
		return;
	lin_union_set_init(&next);
	for (i = 0; i < set->nr; i++) {
		struct lin_active_union *e = &set->items[i];
		unsigned int e_size;
		struct lin_box_list inter, rem;
		unsigned int k;

		if (e->depth < min_depth || !e->union_type ||
		    e->union_type->bit_size <= 0) {
			lin_union_set_push(&next, &e->box, e->union_type,
					   e->member, e->depth);
			continue;
		}
		e_size = bits_to_bytes(e->union_type->bit_size);
		if (e_size > span) {
			lin_union_set_push(&next, &e->box, e->union_type,
					   e->member, e->depth);
			continue;
		}
		lin_box_list_init(&inter);
		if (!lin_box_intersect_span(&e->box, box, span - e_size, &inter)) {
			lin_box_list_free(&inter);
			continue;
		}
		if (inter.nr == 0) {
			lin_box_list_free(&inter);
			lin_union_set_push(&next, &e->box, e->union_type,
					   e->member, e->depth);
			continue;
		}
		lin_box_list_init(&rem);
		lin_box_subtract_list(&e->box, &inter, &rem);
		for (k = 0; k < rem.nr; k++)
			lin_union_set_push(&next, &rem.items[k], e->union_type,
					   e->member, e->depth);
		lin_box_list_free(&rem);
		lin_box_list_free(&inter);
	}
	lin_union_set_move(set, &next);
	lin_union_set_free(&next);
}

static void emit_union_zero_box(struct entrypoint *ep,
				struct access_data *ad,
				struct symbol *member,
				const struct lin_union_box *box,
				const struct init_repeat *rep,
				unsigned int total_stores)
{
	const struct lin_union_dim *dims = lin_box_dims_const(box);
	struct init_repeat inline_reps[LIN_UNION_INLINE_DIMS];
	struct init_repeat *reps = inline_reps;
	const struct init_repeat *cur_rep = rep;
	unsigned int cur_total = total_stores;
	struct access_data zad = *ad;
	unsigned int d;

	if (box->ndims > LIN_UNION_INLINE_DIMS)
		reps = xcalloc(box->ndims, sizeof(*reps));
	for (d = 0; d < box->ndims; d++) {
		reps[d].nr = dims[d].nr;
		reps[d].stride = dims[d].stride;
		reps[d].parent = cur_rep;
		cur_rep = &reps[d];
		cur_total = cur_total > INIT_UNROLL_LIMIT / reps[d].nr ?
			    INIT_UNROLL_LIMIT + 1 : cur_total * reps[d].nr;
	}
	zad.offset = ad->offset + (unsigned int)box->base;
	zad.type = member;
	emit_init_stores(ep, value_pseudo(0), &zad, cur_rep, cur_total);
	if (reps != inline_reps)
		free(reps);
}

static bool init_entry_covers_member(const struct expression *expr,
				     unsigned int u_off,
				     const struct symbol *member,
				     bool zero_nested)
{
	if (!expr || !member || member->bit_size <= 0)
		return true;
	if (expr->type == EXPR_INITIALIZER) {
		unsigned long long end;

		if (!zero_nested || !expr->ctype || expr->ctype->bit_size <= 0)
			return false;
		end = (unsigned long long)expr->init_base_offset +
		      bits_to_bytes(expr->ctype->bit_size);
		return expr->init_base_offset <= u_off &&
		       end >= (unsigned long long)u_off +
			      bits_to_bytes(member->bit_size);
	}
	if (expr->type == EXPR_POS && (expr->init_nr == 1 || expr->init_nr == 0)) {
		const struct expression *sub = expr->init_expr;

		if (sub && (sub->type == EXPR_POS || sub->type == EXPR_INITIALIZER))
			return false;
		return expr->init_offset == u_off &&
		       expr->ctype && expr->ctype->bit_offset == 0 &&
		       expr->ctype->bit_size >= member->bit_size;
	}
	return false;
}

static void lin_union_set_apply_step(struct entrypoint *ep,
				     struct lin_union_set *set,
				     const struct init_union_step *step,
				     const struct lin_union_box *box,
				     unsigned int depth,
				     struct access_data *ad, bool covers,
				     const struct init_repeat *rep,
				     unsigned int total_stores)
{
	struct lin_union_set next;
	struct lin_box_list switched;
	unsigned int i, k;

	if (!step->union_type || step->union_type->bit_size <= 0)
		return;

	lin_union_set_init(&next);
	lin_box_list_init(&switched);

	for (i = 0; i < set->nr; i++) {
		struct lin_active_union *e = &set->items[i];
		struct lin_box_list inter, rem;

		if (e->union_type != step->union_type) {
			lin_union_set_push(&next, &e->box, e->union_type,
					   e->member, e->depth);
			continue;
		}
		lin_box_list_init(&inter);
		if (!lin_box_intersect_span(&e->box, box, 0, &inter)) {
			if (e->member != step->member)
				lin_box_list_push(&switched, box);
			lin_box_list_free(&inter);
			continue;
		}
		if (inter.nr == 0) {
			lin_box_list_free(&inter);
			lin_union_set_push(&next, &e->box, e->union_type,
					   e->member, e->depth);
			continue;
		}
		if (e->member != step->member) {
			for (k = 0; k < inter.nr; k++)
				lin_box_list_push(&switched, &inter.items[k]);
		}
		lin_box_list_init(&rem);
		lin_box_subtract_list(&e->box, &inter, &rem);
		for (k = 0; k < rem.nr; k++)
			lin_union_set_push(&next, &rem.items[k], e->union_type,
					   e->member, e->depth);
		lin_box_list_free(&rem);
		lin_box_list_free(&inter);
	}

	lin_union_set_move(set, &next);
	lin_union_set_free(&next);

	for (k = 0; k < switched.nr; k++) {
		lin_union_set_drop_span(set, &switched.items[k],
					bits_to_bytes(step->union_type->bit_size),
					depth + 1);
		if (ep && !covers && step->member && step->member->bit_size > 0)
			emit_union_zero_box(ep, ad, step->member,
					    &switched.items[k],
					    rep, total_stores);
	}

	lin_union_set_push(set, box, step->union_type, step->member, depth);
	lin_box_list_free(&switched);
}

static unsigned int apply_union_steps_lin(struct entrypoint *ep,
					  struct lin_union_set *set,
					  const struct expression *expr,
					  const struct init_union_step *steps,
					  const struct lin_union_box *cur_box,
					  unsigned int base_depth,
					  struct access_data *ad,
					  bool zero_nested,
					  const struct init_repeat *rep,
					  unsigned int total_stores)
{
	unsigned int depth = base_depth;

	for (; steps; steps = steps->next) {
		struct lin_union_box b;
		bool covers;

		if (!steps->union_type || steps->union_type->bit_size <= 0)
			continue;
		if (!lin_box_copy(&b, cur_box))
			continue;
		b.base += steps->offset;
		covers = !ep || init_entry_covers_member(expr, steps->offset,
							 steps->member,
							 zero_nested);
		lin_union_set_apply_step(ep, set, steps, &b, depth, ad, covers,
					 rep, total_stores);
		lin_box_free(&b);
		depth++;
	}
	return depth;
}

static void handle_union_switch_zero_rec(struct entrypoint *ep,
					 struct lin_union_set *set,
					 struct expression *expr,
					 const struct lin_union_box *cur_box,
					 unsigned int base_depth,
					 struct access_data *ad,
					 bool zero_nested,
					 const struct init_repeat *rep,
					 unsigned int total_stores)
{
	if (!expr)
		return;
	if (expr->type == EXPR_INITIALIZER) {
		if (expr->init_union_steps)
			apply_union_steps_lin(ep, set, expr,
					      expr->init_union_steps,
					      cur_box, base_depth, ad,
					      zero_nested, rep, total_stores);
		return;
	}
	if (expr->type == EXPR_POS) {
		struct lin_union_box next_box;
		unsigned int next_depth = base_depth;

		if (expr->pos_union_steps)
			next_depth = apply_union_steps_lin(ep, set, expr,
							   expr->pos_union_steps,
							   cur_box, base_depth,
							   ad, zero_nested,
							   rep, total_stores);
		if (!lin_box_copy(&next_box, cur_box))
			return;
		next_box.base += expr->init_offset;
		if (expr->init_nr > 1 && expr->ctype &&
		    expr->ctype->bit_size > 0) {
			unsigned int stride = bits_to_bytes(expr->ctype->bit_size);

			if (stride > 0 &&
			    !lin_box_append_dim(&next_box, expr->init_nr, stride)) {
				lin_box_free(&next_box);
				return;
			}
		}
		if (expr->init_expr &&
		    (expr->init_expr->type == EXPR_POS ||
		     expr->init_expr->type == EXPR_INITIALIZER))
			handle_union_switch_zero_rec(ep, set, expr->init_expr,
						     &next_box, next_depth, ad,
						     zero_nested, rep,
						     total_stores);
		lin_box_free(&next_box);
	}
}

static void handle_union_switch_zero(struct entrypoint *ep,
				     struct lin_union_set *set,
				     struct expression *expr,
				     struct access_data *ad, bool zero_nested,
				     const struct init_repeat *rep,
				     unsigned int total_stores)
{
	struct lin_union_box root_box = { 0 };

	handle_union_switch_zero_rec(ep, set, expr, &root_box, 0, ad,
				     zero_nested, rep, total_stores);
}

static bool expr_needs_post_union_record(const struct expression *expr,
					 bool zero_nested)
{
	while (expr) {
		if (expr->type == EXPR_INITIALIZER)
			return true;
		if (expr->type != EXPR_POS)
			return false;
		if (zero_nested && expr->init_expr &&
		    expr->init_expr->type != EXPR_INITIALIZER &&
		    expr->init_expr->type != EXPR_POS &&
		    expr->ctype && expr->ctype->bit_size > 0 &&
		    is_aggregate_type(expr->ctype))
			return true;
		expr = expr->init_expr;
	}
	return false;
}

static void record_init_final_unions_rec(struct lin_union_set *set,
					 struct expression *expr,
					 const struct lin_union_box *cur_box,
					 unsigned int base_depth,
					 bool zero_nested)
{
	if (!expr)
		return;
	if (expr->type == EXPR_INITIALIZER) {
		unsigned int inner_depth = base_depth;
		struct expression *sub;
		bool sub_seen = false;

		if (expr->init_union_steps)
			inner_depth = apply_union_steps_lin(NULL, set, expr,
							    expr->init_union_steps,
							    cur_box, base_depth,
							    NULL, zero_nested,
							    NULL, 0);
		if (zero_nested && expr->ctype && expr->ctype->bit_size > 0) {
			struct lin_union_box zbox;
			if (lin_box_copy(&zbox, cur_box)) {
				zbox.base += expr->init_base_offset;
				lin_union_set_drop_span(set, &zbox,
							bits_to_bytes(expr->ctype->bit_size),
							inner_depth);
				lin_box_free(&zbox);
			}
		}
		FOR_EACH_PTR(expr->expr_list, sub) {
			bool sub_zn = expr->init_unsorted && sub_seen;
			record_init_final_unions_rec(set, sub, cur_box,
						     inner_depth, sub_zn);
			sub_seen = true;
		} END_FOR_EACH_PTR(sub);
		return;
	}
	if (expr->type == EXPR_POS) {
		struct lin_union_box next_box;
		unsigned int next_depth = base_depth;
		struct expression *init_expr = expr->init_expr;

		if (expr->pos_union_steps)
			next_depth = apply_union_steps_lin(NULL, set, expr,
							   expr->pos_union_steps,
							   cur_box, base_depth,
							   NULL, zero_nested,
							   NULL, 0);
		if (!lin_box_copy(&next_box, cur_box))
			return;
		next_box.base += expr->init_offset;
		if (expr->init_nr > 1 && expr->ctype &&
		    expr->ctype->bit_size > 0) {
			unsigned int stride = bits_to_bytes(expr->ctype->bit_size);

			if (stride > 0 &&
			    !lin_box_append_dim(&next_box, expr->init_nr, stride)) {
				lin_box_free(&next_box);
				return;
			}
		}
		if (zero_nested && init_expr &&
		    init_expr->type != EXPR_INITIALIZER &&
		    init_expr->type != EXPR_POS &&
		    expr->ctype && expr->ctype->bit_size > 0 &&
		    is_aggregate_type(expr->ctype)) {
			lin_union_set_drop_span(set, &next_box,
						bits_to_bytes(expr->ctype->bit_size),
						next_depth);
		}
		if (init_expr &&
		    (init_expr->type == EXPR_POS ||
		     init_expr->type == EXPR_INITIALIZER))
			record_init_final_unions_rec(set, init_expr, &next_box,
						     next_depth, zero_nested);
		lin_box_free(&next_box);
	}
}

static void record_init_final_unions(struct lin_union_set *set,
				     struct expression *expr,
				     bool zero_nested)
{
	struct lin_union_box root_box = { 0 };

	record_init_final_unions_rec(set, expr, &root_box, 0, zero_nested);
}

static pseudo_t linearize_initializer(struct entrypoint *ep,
				      struct expression *initializer,
				      struct access_data *ad, bool zero_nested,
				      const struct init_repeat *rep,
				      unsigned int total_stores)
{
	if (!initializer)
		return VOID;
	switch (initializer->type) {
	case EXPR_INITIALIZER: {
		struct expression *expr;
		struct lin_union_set unions;
		bool seen = false;

		if (zero_nested && initializer->ctype &&
		    initializer->ctype->bit_size > 0) {
			struct access_data zad = *ad;
			zad.offset = ad->offset + initializer->init_base_offset;
			zad.type = initializer->ctype;
			emit_init_stores(ep, value_pseudo(0), &zad, rep,
					 total_stores);
		}
		lin_union_set_init(&unions);
		FOR_EACH_PTR(initializer->expr_list, expr) {
			bool zn = initializer->init_unsorted && seen;

			if (initializer->init_unsorted)
				handle_union_switch_zero(ep, &unions, expr, ad,
							 zn, rep, total_stores);
			linearize_initializer(ep, expr, ad, zn, rep,
					      total_stores);
			if (initializer->init_unsorted &&
			    expr_needs_post_union_record(expr, zn))
				record_init_final_unions(&unions, expr, zn);
			seen = true;
		} END_FOR_EACH_PTR(expr);
		lin_union_set_free(&unions);
		break;
	}
	case EXPR_POS: {
		unsigned int saved_offset = ad->offset;
		unsigned int nr = initializer->init_nr ? initializer->init_nr : 1;
		unsigned int stride = (initializer->ctype &&
				       initializer->ctype->bit_size > 0) ?
				      bits_to_bytes(initializer->ctype->bit_size) : 0;
		struct expression *init_expr = initializer->init_expr;
		struct init_repeat cur_rep;
		const struct init_repeat *next_rep = rep;
		unsigned int next_total = total_stores;

		if (nr > 1 && stride > 0) {
			cur_rep.nr = nr;
			cur_rep.stride = stride;
			cur_rep.parent = rep;
			next_rep = &cur_rep;
			next_total = total_stores > INIT_UNROLL_LIMIT / nr ?
				     INIT_UNROLL_LIMIT + 1 : total_stores * nr;
		}
		ad->offset = saved_offset + initializer->init_offset;
		if (zero_nested && init_expr &&
		    init_expr->type != EXPR_INITIALIZER &&
		    init_expr->type != EXPR_POS &&
		    initializer->ctype && initializer->ctype->bit_size > 0 &&
		    is_array_type(initializer->ctype) &&
		    (!init_expr->ctype ||
		     initializer->ctype->bit_size > init_expr->ctype->bit_size)) {
			struct access_data zad = *ad;
			zad.type = initializer->ctype;
			emit_init_stores(ep, value_pseudo(0), &zad, next_rep,
					 next_total);
		}
		linearize_initializer(ep, init_expr, ad, zero_nested,
				      next_rep, next_total);
		ad->offset = saved_offset;
		break;
	}
	default: {
		pseudo_t value = linearize_expression(ep, initializer);
		ad->type = initializer->ctype;
		emit_init_stores(ep, value, ad, rep, total_stores);
		return value;
	}
	}

	return VOID;
}

static void linearize_argument(struct entrypoint *ep, struct symbol *arg, int nr)
{
	struct access_data ad = { NULL, };
	struct symbol *fntype = ep->name ? ep->name->ctype.base_type : NULL;
	pseudo_t val = argument_pseudo(ep, nr);

	if (fntype && fntype->kr_args) {
		struct symbol *promoted = kr_promoted_param_type_abi(arg);
		if (promoted) {
			if (is_bool_underlying_type(arg))
				val = add_cmp_op(ep, arg, OP_SET_NE, promoted,
						 val, value_pseudo(0));
			else
				val = cast_pseudo(ep, val, promoted, arg);
		}
	}
	ad.type = arg;
	ad.address = symbol_pseudo(ep, arg);
	linearize_store_gen(ep, val, &ad);
}

static pseudo_t linearize_expression(struct entrypoint *ep, struct expression *expr)
{
	if (!expr || !valid_type(expr->ctype))
		return VOID;

	current_pos = expr->pos;
	switch (expr->type) {
	case EXPR_SYMBOL:
		linearize_one_symbol(ep, expr->symbol);
		return add_symbol_address(ep, expr);

	case EXPR_VALUE:
		if (effective_int_width(expr->ctype) > 64)
			return const_128_pseudo(ep, expr->ctype, expr->value,
						expr->value_hi, expr->value_neg);
		return value_pseudo(expr->value);

	case EXPR_STRING:
	case EXPR_LABEL:
		return add_setval(ep, expr->ctype, expr);

	case EXPR_FVALUE:
		if (expr->fvalue_b128)
			return add_setfval_b128(ep, expr->ctype, expr->fvalue,
						expr->fvalue_b128_hi,
						expr->fvalue_b128_lo);
		if (expr->fvalue_dd)
			return add_setfval_dd(ep, expr->ctype, expr->fvalue,
					      expr->fvalue_b128_hi,
					      expr->fvalue_b128_lo);
		return add_setfval(ep, expr->ctype, expr->fvalue);

	case EXPR_STATEMENT:
		return linearize_statement(ep, expr->statement);

	case EXPR_CALL:
		return linearize_call_expression(ep, expr);

	case EXPR_BINOP:
		if (expr->op == SPECIAL_LOGICAL_AND || expr->op == SPECIAL_LOGICAL_OR)
			return linearize_binop_bool(ep, expr);
		return linearize_binop(ep, expr);

	case EXPR_LOGICAL:
		return linearize_logical(ep, expr);

	case EXPR_COMPARE:
		return  linearize_compare(ep, expr);

	case EXPR_SELECT:
		return	linearize_select(ep, expr);

	case EXPR_CONDITIONAL:
		if (!expr->cond_true)
			return linearize_short_conditional(ep, expr, expr->conditional, expr->cond_false);

		return  linearize_conditional(ep, expr, expr->conditional,
					      expr->cond_true, expr->cond_false);

	case EXPR_COMMA:
		linearize_expression(ep, expr->left);
		return linearize_expression(ep, expr->right);

	case EXPR_ASSIGNMENT:
		return linearize_assignment(ep, expr);

	case EXPR_PREOP:
		return linearize_preop(ep, expr);

	case EXPR_POSTOP:
		return linearize_postop(ep, expr);

	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return linearize_cast(ep, expr);
	
	case EXPR_SLICE:
		return linearize_slice(ep, expr);

	case EXPR_INITIALIZER:
	case EXPR_POS:
		warning(expr->pos, "unexpected initializer expression (%d %d)", expr->type, expr->op);
		return VOID;
	default: 
		warning(expr->pos, "unknown expression (%d %d)", expr->type, expr->op);
		return VOID;
	}
	return VOID;
}

static pseudo_t linearize_one_symbol(struct entrypoint *ep, struct symbol *sym)
{
	struct access_data ad = { NULL, };
	pseudo_t value;

	if (!sym || !sym->initializer || sym->initialized)
		return VOID;

	/* We need to output these puppies some day too.. */
	if (sym->ctype.modifiers & (MOD_STATIC | MOD_TOPLEVEL | MOD_TLS))
		return VOID;

	sym->initialized = 1;
	note_access_align(&ad, sym_access_align(sym));
	ad.address = symbol_pseudo(ep, sym);

	if (sym->initializer && !is_scalar_type(sym) && sym->bit_size > 0) {
		// default zero initialization [6.7.9.21]
		// FIXME: this init the whole aggregate while
		// only the existing fields need to be initialized.
		// FIXME: this init the whole aggregate even if
		// all fields arelater  explicitely initialized.
		ad.type = sym;
		ad.address = symbol_pseudo(ep, sym);
		linearize_store_gen(ep, value_pseudo(0), &ad);
	}

	value = linearize_initializer(ep, sym->initializer, &ad, false, NULL, 1);
	return value;
}

struct cleanup_scope {
	struct cleanup_scope *parent;
	struct statement *stmt;
	struct symbol_list *cleanups;
	int depth;
};

ALLOCATOR(cleanup_scope, "cleanup scope");

static inline struct cleanup_scope *alloc_cleanup_scope(struct cleanup_scope *parent, struct statement *stmt)
{
	struct cleanup_scope *scope = __alloc_cleanup_scope(0);
	scope->parent = parent;
	scope->stmt = stmt;
	scope->cleanups = NULL;
	scope->depth = parent ? parent->depth + 1 : 0;
	return scope;
}

static struct cleanup_scope *cleanup_scope_lca(struct cleanup_scope *s1, struct cleanup_scope *s2)
{
	if (!s1 || !s2)
		return NULL;
	while (s1->depth > s2->depth)
		s1 = s1->parent;
	while (s2->depth > s1->depth)
		s2 = s2->parent;
	while (s1 && s2 && s1 != s2) {
		s1 = s1->parent;
		s2 = s2->parent;
	}
	return s1;
}

static struct symbol *first_cleanup_decl(struct symbol_list *list)
{
	struct symbol *sym;

	FOR_EACH_PTR(list, sym) {
		if (sym->cleanup)
			return sym;
	} END_FOR_EACH_PTR(sym);
	return NULL;
}

static bool has_cleanup_decl(struct symbol_list *list)
{
	return first_cleanup_decl(list) != NULL;
}

static struct symbol *bypasses_cleanup_decl(struct cleanup_scope *from, struct cleanup_scope *to)
{
	struct cleanup_scope *lca = cleanup_scope_lca(from, to);
	struct cleanup_scope *s;

	for (s = to; s && s != lca; s = s->parent) {
		if (!s->stmt)
			continue;
		if (s->stmt->type == STMT_DECLARATION) {
			struct symbol *sym = first_cleanup_decl(s->stmt->declaration);
			if (sym)
				return sym;
		} else if (s->stmt->type == STMT_ITERATOR) {
			struct symbol *sym = first_cleanup_decl(s->stmt->iterator_syms);
			if (sym)
				return sym;
		}
	}
	return NULL;
}

static int count_cleanups_to(struct cleanup_scope *from, struct cleanup_scope *to)
{
	struct cleanup_scope *s;
	int count = 0;

	for (s = from; s && s != to; s = s->parent)
		count += symbol_list_size(s->cleanups);
	return count;
}

static void prepare_expr_cleanup_scopes(struct expression *expr, struct cleanup_scope *parent);

static void prepare_cleanup_scopes(struct statement *stmt, struct cleanup_scope *parent)
{
	if (!stmt)
		return;

	switch (stmt->type) {
	case STMT_COMPOUND: {
		struct cleanup_scope *scope = stmt->cleanup_scope;
		struct cleanup_scope *cur;
		struct statement *s;
		if (!scope) {
			scope = alloc_cleanup_scope(parent, stmt);
			stmt->cleanup_scope = scope;
		} else {
			scope->parent = parent;
			scope->depth = parent ? parent->depth + 1 : 0;
			scope->cleanups = NULL;
		}
		if (stmt->ret) {
			stmt->ret->cleanup_scope = parent;
			stmt->ret->bb_target = NULL;
		}
		if (stmt->args)
			prepare_cleanup_scopes(stmt->args, scope);
		cur = scope;
		FOR_EACH_PTR(stmt->stmts, s) {
			struct statement *inner = s;
			prepare_cleanup_scopes(s, cur);
			while (inner && (inner->type == STMT_LABEL || inner->type == STMT_CASE))
				inner = (inner->type == STMT_LABEL) ? inner->label_statement : inner->case_statement;
			if (inner && inner->type == STMT_DECLARATION && inner->cleanup_scope)
				cur = inner->cleanup_scope;
		} END_FOR_EACH_PTR(s);
		break;
	}
	case STMT_DECLARATION: {
		struct cleanup_scope *scope = NULL;
		struct symbol *sym;

		if (has_cleanup_decl(stmt->declaration)) {
			scope = stmt->cleanup_scope;
			if (!scope) {
				scope = alloc_cleanup_scope(parent, stmt);
				stmt->cleanup_scope = scope;
			} else {
				scope->parent = parent;
				scope->depth = parent ? parent->depth + 1 : 0;
				scope->cleanups = NULL;
			}
		}
		FOR_EACH_PTR(stmt->declaration, sym) {
			sym->initialized = 0;
			prepare_expr_cleanup_scopes(sym->initializer,
						    scope ? scope : parent);
		} END_FOR_EACH_PTR(sym);
		break;
	}
	case STMT_SWITCH: {
		struct cleanup_scope *scope = stmt->cleanup_scope;
		if (!scope) {
			scope = alloc_cleanup_scope(parent, stmt);
			stmt->cleanup_scope = scope;
		} else {
			scope->parent = parent;
			scope->depth = parent ? parent->depth + 1 : 0;
			scope->cleanups = NULL;
		}
		if (stmt->switch_break) {
			stmt->switch_break->cleanup_scope = parent;
			stmt->switch_break->bb_target = NULL;
		}
		if (stmt->switch_case) {
			struct symbol *sym;
			FOR_EACH_PTR(stmt->switch_case->symbol_list, sym) {
				sym->bb_target = NULL;
			} END_FOR_EACH_PTR(sym);
		}
		prepare_expr_cleanup_scopes(stmt->switch_expression, parent);
		prepare_cleanup_scopes(stmt->switch_statement, scope);
		break;
	}
	case STMT_ITERATOR: {
		struct cleanup_scope *scope = stmt->cleanup_scope;
		struct symbol *sym;
		if (!scope) {
			scope = alloc_cleanup_scope(parent, stmt);
			stmt->cleanup_scope = scope;
		} else {
			scope->parent = parent;
			scope->depth = parent ? parent->depth + 1 : 0;
			scope->cleanups = NULL;
		}
		if (stmt->iterator_break) {
			stmt->iterator_break->cleanup_scope = scope;
			stmt->iterator_break->bb_target = NULL;
		}
		if (stmt->iterator_continue) {
			stmt->iterator_continue->cleanup_scope = scope;
			stmt->iterator_continue->bb_target = NULL;
		}
		FOR_EACH_PTR(stmt->iterator_syms, sym) {
			sym->initialized = 0;
			prepare_expr_cleanup_scopes(sym->initializer, scope);
		} END_FOR_EACH_PTR(sym);
		prepare_cleanup_scopes(stmt->iterator_pre_statement, scope);
		prepare_expr_cleanup_scopes(stmt->iterator_pre_condition, scope);
		prepare_cleanup_scopes(stmt->iterator_statement, scope);
		prepare_cleanup_scopes(stmt->iterator_post_statement, scope);
		prepare_expr_cleanup_scopes(stmt->iterator_post_condition, scope);
		break;
	}
	case STMT_LABEL: {
		struct symbol *label = stmt->label_identifier;
		if (label) {
			label->cleanup_scope = parent;
			label->bb_target = NULL;
		}
		prepare_cleanup_scopes(stmt->label_statement, parent);
		break;
	}
	case STMT_CASE:
		if (stmt->case_label) {
			stmt->case_label->cleanup_scope = parent;
			stmt->case_label->bb_target = NULL;
		}
		prepare_expr_cleanup_scopes(stmt->case_expression, parent);
		prepare_expr_cleanup_scopes(stmt->case_to, parent);
		prepare_cleanup_scopes(stmt->case_statement, parent);
		break;
	case STMT_IF:
		prepare_expr_cleanup_scopes(stmt->if_conditional, parent);
		prepare_cleanup_scopes(stmt->if_true, parent);
		prepare_cleanup_scopes(stmt->if_false, parent);
		break;
	case STMT_EXPRESSION:
		prepare_expr_cleanup_scopes(stmt->expression, parent);
		break;
	case STMT_RETURN:
		prepare_expr_cleanup_scopes(stmt->ret_value, parent);
		break;
	case STMT_CONTEXT:
		prepare_expr_cleanup_scopes(stmt->expression, parent);
		prepare_expr_cleanup_scopes(stmt->context, parent);
		break;
	case STMT_RANGE:
		prepare_expr_cleanup_scopes(stmt->range_expression, parent);
		prepare_expr_cleanup_scopes(stmt->range_low, parent);
		prepare_expr_cleanup_scopes(stmt->range_high, parent);
		break;
	case STMT_GOTO:
		prepare_expr_cleanup_scopes(stmt->goto_expression, parent);
		break;
	case STMT_ASM: {
		struct asm_operand *op;
		FOR_EACH_PTR(stmt->asm_inputs, op) {
			prepare_expr_cleanup_scopes(op->expr, parent);
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(stmt->asm_outputs, op) {
			prepare_expr_cleanup_scopes(op->expr, parent);
		} END_FOR_EACH_PTR(op);
		break;
	}
	default:
		break;
	}
}

static void prepare_expr_cleanup_scopes(struct expression *expr, struct cleanup_scope *parent)
{
	if (!expr)
		return;
	switch (expr->type) {
	case EXPR_STATEMENT:
		prepare_cleanup_scopes(expr->statement, parent);
		break;
	case EXPR_BINOP:
	case EXPR_COMMA:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_ASSIGNMENT:
		prepare_expr_cleanup_scopes(expr->left, parent);
		prepare_expr_cleanup_scopes(expr->right, parent);
		break;
	case EXPR_PREOP:
	case EXPR_POSTOP:
		prepare_expr_cleanup_scopes(expr->unop, parent);
		break;
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		prepare_expr_cleanup_scopes(expr->conditional, parent);
		prepare_expr_cleanup_scopes(expr->cond_true, parent);
		prepare_expr_cleanup_scopes(expr->cond_false, parent);
		break;
	case EXPR_CALL: {
		struct expression *arg;
		prepare_expr_cleanup_scopes(expr->fn, parent);
		FOR_EACH_PTR(expr->args, arg) {
			prepare_expr_cleanup_scopes(arg, parent);
		} END_FOR_EACH_PTR(arg);
		break;
	}
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
	case EXPR_SIZEOF:
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF:
		prepare_expr_cleanup_scopes(expr->cast_expression, parent);
		break;
	case EXPR_SLICE:
		prepare_expr_cleanup_scopes(expr->base, parent);
		break;
	case EXPR_DEREF:
		prepare_expr_cleanup_scopes(expr->deref, parent);
		break;
	case EXPR_INITIALIZER: {
		struct expression *entry;
		FOR_EACH_PTR(expr->expr_list, entry) {
			prepare_expr_cleanup_scopes(entry, parent);
		} END_FOR_EACH_PTR(entry);
		break;
	}
	case EXPR_POS:
		prepare_expr_cleanup_scopes(expr->init_expr, parent);
		break;
	case EXPR_INDEX:
		prepare_expr_cleanup_scopes(expr->idx_expression, parent);
		break;
	case EXPR_IDENTIFIER:
		prepare_expr_cleanup_scopes(expr->ident_expression, parent);
		break;
	case EXPR_GENERIC: {
		struct type_expression *map;
		prepare_expr_cleanup_scopes(expr->control, parent);
		prepare_expr_cleanup_scopes(expr->def, parent);
		for (map = expr->map; map; map = map->next)
			prepare_expr_cleanup_scopes(map->expr, parent);
		break;
	}
	case EXPR_OFFSETOF:
		prepare_expr_cleanup_scopes(expr->down, parent);
		if (expr->op != '.')
			prepare_expr_cleanup_scopes(expr->index, parent);
		break;
	case EXPR_HAS_ATTRIBUTE:
		prepare_expr_cleanup_scopes(expr->has_attr_expr, parent);
		break;
	default:
		break;
	}
}

static void emit_cleanups_to(struct entrypoint *ep, struct cleanup_scope *target_scope)
{
	struct cleanup_scope *saved_scope = ep->cleanup_scope;
	struct cleanup_scope *scope;
	unsigned int saved_cleanup;

	if (!ep->active || !bb_reachable(ep->active))
		return;

	saved_cleanup = ep->in_return_cleanup;
	ep->in_return_cleanup = 1;
	for (scope = saved_scope; scope && scope != target_scope; scope = scope->parent) {
		struct symbol *sym;
		ep->cleanup_scope = scope;
		FOR_EACH_PTR_REVERSE(scope->cleanups, sym) {
			if (sym->cleanup && sym->cleanup->ctype) {
				struct expression *cleanup = copy_cleanup_expression(sym->cleanup);
				prepare_expr_cleanup_scopes(cleanup, scope);
				linearize_expression(ep, cleanup);
			}
		} END_FOR_EACH_PTR_REVERSE(sym);
	}
	ep->in_return_cleanup = saved_cleanup;
	ep->cleanup_scope = saved_scope;
}

static pseudo_t linearize_compound_statement(struct entrypoint *ep, struct statement *stmt)
{
	struct cleanup_scope *scope = stmt->cleanup_scope;
	pseudo_t pseudo;
	struct statement *s;

	if (!scope) {
		prepare_cleanup_scopes(stmt, ep->cleanup_scope);
		scope = stmt->cleanup_scope;
	}

	ep->cleanup_scope = scope;
	pseudo = VOID;
	FOR_EACH_PTR(stmt->stmts, s) {
		pseudo = linearize_statement(ep, s);
	} END_FOR_EACH_PTR(s);

	emit_cleanups_to(ep, scope->parent);
	ep->cleanup_scope = scope->parent;

	return pseudo;
}

static void add_return(struct entrypoint *ep, struct basic_block *bb, struct symbol *ctype, pseudo_t src)
{
	struct instruction *phi_node = first_instruction(bb->insns);
	pseudo_t phi;
	if (!phi_node) {
		phi_node = alloc_typed_instruction(OP_PHI, ctype);
		phi_node->target = alloc_pseudo(phi_node);
		phi_node->bb = bb;
		add_instruction(&bb->insns, phi_node);
	}
	phi = alloc_phi(ep->active, src, ctype);
	phi->ident = &return_ident;
	link_phi(phi_node, phi);
}

static pseudo_t linearize_fn_statement(struct entrypoint *ep, struct statement *stmt)
{
	struct instruction *phi_node;
	struct basic_block *bb;
	pseudo_t pseudo;

	pseudo = linearize_compound_statement(ep, stmt);
	if (!is_void_type(stmt->ret)) {			// non-void function
		struct basic_block *active = ep->active;
		if (active && !bb_terminated(active)) {	// missing return
			struct basic_block *bb_ret;
			bb_ret = get_bound_block(ep, stmt->ret);
			add_return(ep, bb_ret, stmt->ret, undef_pseudo());
		}
	}
	bb = add_label(ep, stmt->ret);
	phi_node = first_instruction(bb->insns);
	if (phi_node)
		pseudo = phi_node->target;
	return pseudo;
}

static pseudo_t linearize_inlined_call(struct entrypoint *ep, struct statement *stmt)
{
	struct instruction *insn = alloc_instruction(OP_INLINED_CALL, 0);
	struct statement *args = stmt->args;
	struct basic_block *bb;
	pseudo_t pseudo;

	if (args) {
		struct symbol *sym;

		concat_symbol_list(args->declaration, &ep->syms);
		FOR_EACH_PTR(args->declaration, sym) {
			pseudo_t value = linearize_one_symbol(ep, sym);
			add_pseudo(&insn->arguments, value);
		} END_FOR_EACH_PTR(sym);
	}

	pseudo = linearize_fn_statement(ep, stmt);
	insn->target = pseudo;

	insn->func = symbol_pseudo(ep, stmt->inline_fn);
	bb = ep->active;
	if (!bb->insns)
		bb->pos = stmt->pos;
	add_one_insn(ep, insn);
	return pseudo;
}

static pseudo_t linearize_context(struct entrypoint *ep, struct statement *stmt)
{
	struct instruction *insn = alloc_instruction(OP_CONTEXT, 0);
	struct expression *expr = stmt->expression;

	insn->increment = get_expression_value(expr);
	insn->context_expr = stmt->context;
	add_one_insn(ep, insn);
	return VOID;
}

static pseudo_t linearize_range(struct entrypoint *ep, struct statement *stmt)
{
	struct instruction *insn = alloc_instruction(OP_RANGE, 0);

	use_pseudo(insn, linearize_expression(ep, stmt->range_expression), &insn->src1);
	use_pseudo(insn, linearize_expression(ep, stmt->range_low), &insn->src2);
	use_pseudo(insn, linearize_expression(ep, stmt->range_high), &insn->src3);
	add_one_insn(ep, insn);
	return VOID;
}

ALLOCATOR(asm_rules, "asm rules");
ALLOCATOR(asm_constraint, "asm constraints");

static void add_asm_rule(struct instruction *insn, struct asm_constraint_list **list, struct asm_operand *op, pseudo_t pseudo)
{
	struct asm_constraint *rule = __alloc_asm_constraint(0);
	rule->is_memory = op->is_memory;
	rule->ident = op->name;
	rule->constraint = op->constraint ? op->constraint->string->data : "";
	use_pseudo(insn, pseudo, &rule->pseudo);
	add_ptr_list(list, rule);
}

static void add_asm_input(struct entrypoint *ep, struct instruction *insn, struct asm_operand *op)
{
	pseudo_t pseudo = linearize_expression(ep, op->expr);

	add_asm_rule(insn, &insn->asm_rules->inputs, op, pseudo);
}

static void add_asm_output_address(struct entrypoint *ep, struct instruction *insn, struct asm_operand *op)
{
	pseudo_t pseudo;

	if (!op->is_memory)
		return;

	pseudo = linearize_expression(ep, op->expr);
	add_asm_rule(insn, &insn->asm_rules->outputs, op, pseudo);
	insn->output_memory = 1;
}

static void add_asm_output(struct entrypoint *ep, struct instruction *insn, struct asm_operand *op)
{
	struct access_data ad = { NULL, };
	pseudo_t pseudo;

	if (op->is_memory)
		return;

	if (!linearize_address_gen(ep, op->expr, &ad))
		return;
	pseudo = alloc_pseudo(insn);
	linearize_store_gen(ep, pseudo, &ad);

	add_asm_rule(insn, &insn->asm_rules->outputs, op, pseudo);
}

static pseudo_t linearize_asm_statement(struct entrypoint *ep, struct statement *stmt)
{
	struct instruction *insn;
	struct expression *expr, *clob;
	struct asm_rules *rules;
	struct asm_operand *op;

	insn = alloc_instruction(OP_ASM, 0);
	expr = stmt->asm_string;
	if (!expr || expr->type != EXPR_STRING) {
		warning(stmt->pos, "expected string in inline asm");
		return VOID;
	}
	insn->string = expr->string->data;

	rules = __alloc_asm_rules(0);
	insn->asm_rules = rules;

	/* Gather the inputs.. */
	FOR_EACH_PTR(stmt->asm_inputs, op) {
		add_asm_input(ep, insn, op);
	} END_FOR_EACH_PTR(op);

	/* ... and the addresses for memory outputs */
	FOR_EACH_PTR(stmt->asm_outputs, op) {
		if (op->is_modify && !op->is_memory)
			add_asm_input(ep, insn, op);
		add_asm_output_address(ep, insn, op);
	} END_FOR_EACH_PTR(op);

	add_one_insn(ep, insn);

	/* Assign the outputs */
	FOR_EACH_PTR(stmt->asm_outputs, op) {
		add_asm_output(ep, insn, op);
	} END_FOR_EACH_PTR(op);

	/* and finally, look if it clobbers memory */
	FOR_EACH_PTR(stmt->asm_clobbers, clob) {
		if (clob->type == EXPR_STRING && clob->string &&
		    !strcmp(clob->string->data, "memory"))
			insn->clobber_memory = 1;
	} END_FOR_EACH_PTR(clob);

	return VOID;
}

static int multijmp_cmp(const void *_a, const void *_b)
{
	const struct multijmp *a = _a;
	const struct multijmp *b = _b;
	int cmp;

	if (a->is_default)
		return b->is_default ? 0 : 1;
	if (b->is_default)
		return -1;
	cmp = multijmp_cmp_128(a->begin_hi, a->begin, b->begin_hi, b->begin,
			       a->is_signed);
	if (cmp)
		return cmp;
	return multijmp_cmp_128(a->end_hi, a->end, b->end_hi, b->end,
				a->is_signed);
}

static void sort_switch_cases(struct instruction *insn)
{
	sort_list((struct ptr_list **)&insn->multijmp_list, multijmp_cmp);
}

static pseudo_t linearize_declaration(struct entrypoint *ep, struct statement *stmt)
{
	struct symbol *sym;

	concat_symbol_list(stmt->declaration, &ep->syms);

	if (stmt->cleanup_scope) {
		stmt->cleanup_scope->cleanups = NULL;
		ep->cleanup_scope = stmt->cleanup_scope;
	}
	FOR_EACH_PTR(stmt->declaration, sym) {
		linearize_one_symbol(ep, sym);
		if (sym->cleanup && ep->cleanup_scope)
			add_symbol(&ep->cleanup_scope->cleanups, sym);
	} END_FOR_EACH_PTR(sym);
	return VOID;
}

static pseudo_t linearize_return(struct entrypoint *ep, struct statement *stmt)
{
	struct expression *expr = stmt->expression;
	struct symbol *ret = stmt->ret_target;
	struct basic_block *bb_return = get_bound_block(ep, ret);
	pseudo_t src = linearize_expression(ep, expr);

	emit_cleanups_to(ep, ret ? ret->cleanup_scope : NULL);
	if (ep->active && !is_void_type(ret)) {
		add_return(ep, bb_return, ret, src);
	}
	add_goto(ep, bb_return);
	return VOID;
}

static bool clip_switch_range_to_src(struct symbol *src, struct symbol *promo,
				       long long *begin, unsigned long long *begin_hi,
				       long long *end, unsigned long long *end_hi,
				       bool *out_signed)
{
	int sw = effective_int_width(src);
	bool src_signed = is_signed_type(src);
	bool promo_signed = is_signed_type(promo);
	long long smin, smax;
	unsigned long long smin_hi, smax_hi;

	if (sw <= 0 && src->bit_size > 0)
		sw = src->bit_size;
	if (sw <= 0 || sw >= 128) {
		*out_signed = promo_signed;
		return true;
	}
	if (sw < 64) {
		if (src_signed) {
			smin = -(1LL << (sw - 1));
			smin_hi = ~0ULL;
			smax = (long long)((1ULL << (sw - 1)) - 1);
			smax_hi = 0ULL;
		} else {
			smin = 0;
			smin_hi = 0ULL;
			smax = (long long)((1ULL << sw) - 1);
			smax_hi = 0ULL;
		}
	} else if (sw == 64) {
		if (src_signed) {
			smin = LLONG_MIN;
			smin_hi = ~0ULL;
			smax = LLONG_MAX;
			smax_hi = 0ULL;
		} else {
			smin = 0;
			smin_hi = 0ULL;
			smax = -1LL;
			smax_hi = 0ULL;
		}
	} else {
		unsigned int hi_bits = sw - 64;

		if (src_signed) {
			smin = 0;
			smin_hi = -(1ULL << (hi_bits - 1));
			smax = -1LL;
			smax_hi = (1ULL << (hi_bits - 1)) - 1;
		} else {
			smin = 0;
			smin_hi = 0ULL;
			smax = -1LL;
			smax_hi = (1ULL << hi_bits) - 1;
		}
	}
	if (multijmp_cmp_128(*end_hi, *end, smin_hi, smin, promo_signed) < 0 ||
	    multijmp_cmp_128(*begin_hi, *begin, smax_hi, smax, promo_signed) > 0)
		return false;
	if (multijmp_cmp_128(*begin_hi, *begin, smin_hi, smin, promo_signed) < 0) {
		*begin = smin;
		*begin_hi = smin_hi;
	}
	if (multijmp_cmp_128(*end_hi, *end, smax_hi, smax, promo_signed) > 0) {
		*end = smax;
		*end_hi = smax_hi;
	}
	if (sw <= 64) {
		if (!src_signed) {
			*begin_hi = 0ULL;
			*end_hi = 0ULL;
		} else {
			*begin_hi = (*begin < 0) ? ~0ULL : 0ULL;
			*end_hi = (*end < 0) ? ~0ULL : 0ULL;
		}
	}
	*out_signed = src_signed;
	return true;
}

static pseudo_t linearize_switch(struct entrypoint *ep, struct statement *stmt)
{
	struct symbol *sym;
	struct instruction *switch_ins;
	struct basic_block *switch_end = alloc_basic_block(ep, stmt->pos);
	struct basic_block *active, *default_case;
	struct symbol *ctype;
	struct expression *expr = stmt->switch_expression;
	struct multijmp *jmp;
	pseudo_t pseudo;

	if (!expr || !expr->ctype)
		return VOID;
	ctype = integer_promotion(expr->ctype);
	pseudo = linearize_expression(ep, expr);
	active = ep->active;
	if (!active) {
		active = alloc_basic_block(ep, stmt->pos);
		set_activeblock(ep, active);
	}

	switch_ins = alloc_typed_instruction(OP_SWITCH, expr->ctype);
	use_pseudo(switch_ins, pseudo, &switch_ins->cond);
	add_one_insn(ep, switch_ins);
	finish_block(ep);

	struct cleanup_scope *switch_scope = stmt->cleanup_scope;
	if (!switch_scope) {
		prepare_cleanup_scopes(stmt, ep->cleanup_scope);
		switch_scope = stmt->cleanup_scope;
	}
	ep->cleanup_scope = switch_scope;
	stmt->switch_break->cleanup_scope = switch_scope->parent;

	default_case = NULL;
	FOR_EACH_PTR(stmt->switch_case->symbol_list, sym) {
		struct statement *case_stmt = sym->stmt;
		struct symbol *bypass = bypasses_cleanup_decl(switch_scope, sym->cleanup_scope);
		struct basic_block *bb_case;

		if (bypass) {
			sparse_error(case_stmt->pos,
				     "jump bypasses initialization of variable '%s' with cleanup attribute",
				     show_ident(bypass->ident));
			continue;
		}
		bb_case = get_bound_block(ep, sym);

		if (!case_stmt->case_expression) {
			default_case = bb_case;
			continue;
		} else if (case_stmt->case_expression->type != EXPR_VALUE) {
			continue;
		} else {
			struct expression *case_to = case_stmt->case_to;
			bool is_signed = is_signed_type(ctype);
			long long begin, end;
			unsigned long long begin_hi, end_hi;

			case_expr_to_128(case_stmt->case_expression, ctype,
					 &begin, &begin_hi);
			if (case_to && case_to->type == EXPR_VALUE) {
				case_expr_to_128(case_to, ctype,
						 &end, &end_hi);
			} else {
				end = begin;
				end_hi = begin_hi;
			}
			if (multijmp_cmp_128(begin_hi, begin, end_hi, end,
					     is_signed) > 0)
				continue;
			if (ctype != expr->ctype &&
			    !clip_switch_range_to_src(expr->ctype, ctype,
						      &begin, &begin_hi,
						      &end, &end_hi,
						      &is_signed))
				continue;
			jmp = alloc_multijmp(bb_case, begin, end,
					     begin_hi, end_hi,
					     false, is_signed);
		}
		add_multijmp(&switch_ins->multijmp_list, jmp);
		add_bb(&bb_case->parents, active);
		add_bb(&active->children, bb_case);
	} END_FOR_EACH_PTR(sym);

	bind_label(stmt->switch_break, switch_end, stmt->pos);

	/* And linearize the actual statement */
	linearize_statement(ep, stmt->switch_statement);
	emit_cleanups_to(ep, switch_scope->parent);
	set_activeblock(ep, switch_end);

	if (!default_case)
		default_case = switch_end;

	jmp = alloc_multijmp(default_case, 1, 0, 0, 0, true, false);
	add_multijmp(&switch_ins->multijmp_list, jmp);
	add_bb(&default_case->parents, active);
	add_bb(&active->children, default_case);
	sort_switch_cases(switch_ins);

	ep->cleanup_scope = switch_scope->parent;
	return VOID;
}

static pseudo_t linearize_iterator(struct entrypoint *ep, struct statement *stmt)
{
	struct statement  *pre_statement = stmt->iterator_pre_statement;
	struct expression *pre_condition = stmt->iterator_pre_condition;
	struct statement  *statement = stmt->iterator_statement;
	struct statement  *post_statement = stmt->iterator_post_statement;
	struct expression *post_condition = stmt->iterator_post_condition;
	struct basic_block *loop_top, *loop_body, *loop_continue, *loop_end;
	struct symbol *sym;
	struct cleanup_scope *iter_scope = stmt->cleanup_scope;
	if (!iter_scope) {
		prepare_cleanup_scopes(stmt, ep->cleanup_scope);
		iter_scope = stmt->cleanup_scope;
	}

	ep->cleanup_scope = iter_scope;

	FOR_EACH_PTR(stmt->iterator_syms, sym) {
		linearize_one_symbol(ep, sym);
		if (sym->cleanup)
			add_symbol(&iter_scope->cleanups, sym);
	} END_FOR_EACH_PTR(sym);
	concat_symbol_list(stmt->iterator_syms, &ep->syms);
	linearize_statement(ep, pre_statement);

	loop_body = loop_top = alloc_basic_block(ep, stmt->pos);
	loop_continue = alloc_basic_block(ep, stmt->pos);
	loop_end = alloc_basic_block(ep, stmt->pos);

	stmt->iterator_continue->cleanup_scope = iter_scope;
	stmt->iterator_break->cleanup_scope = iter_scope;

	/* An empty post-condition means that it's the same as the pre-condition */
	if (!post_condition) {
		loop_top = alloc_basic_block(ep, stmt->pos);
		set_activeblock(ep, loop_top);
	}

	if (pre_condition)
			linearize_cond_branch(ep, pre_condition, loop_body, loop_end);

	bind_label(stmt->iterator_continue, loop_continue, stmt->pos);
	bind_label(stmt->iterator_break, loop_end, stmt->pos);

	set_activeblock(ep, loop_body);
	linearize_statement(ep, statement);
	add_goto(ep, loop_continue);

	set_activeblock(ep, loop_continue);
	linearize_statement(ep, post_statement);
	if (!post_condition)
		add_goto(ep, loop_top);
	else
		linearize_cond_branch(ep, post_condition, loop_top, loop_end);
	set_activeblock(ep, loop_end);

	emit_cleanups_to(ep, iter_scope->parent);
	ep->cleanup_scope = iter_scope->parent;

	return VOID;
}

static pseudo_t linearize_statement(struct entrypoint *ep, struct statement *stmt)
{
	struct basic_block *bb;

	if (!stmt)
		return VOID;

	bb = ep->active;
	if (bb && !bb->insns)
		bb->pos = stmt->pos;
	current_pos = stmt->pos;

	switch (stmt->type) {
	case STMT_NONE:
		break;

	case STMT_DECLARATION:
		return linearize_declaration(ep, stmt);

	case STMT_CONTEXT:
		return linearize_context(ep, stmt);

	case STMT_RANGE:
		return linearize_range(ep, stmt);

	case STMT_EXPRESSION:
		return linearize_expression(ep, stmt->expression);

	case STMT_ASM:
		return linearize_asm_statement(ep, stmt);

	case STMT_RETURN:
		return linearize_return(ep, stmt);

	case STMT_CASE: {
		add_label(ep, stmt->case_label);
		linearize_statement(ep, stmt->case_statement);
		break;
	}

	case STMT_LABEL: {
		struct symbol *label = stmt->label_identifier;

		if (label->used) {
			add_label(ep, label);
		}
		return linearize_statement(ep, stmt->label_statement);
	}

	case STMT_GOTO: {
		struct symbol *sym;
		struct expression *expr;
		struct instruction *goto_ins;
		struct basic_block *active;
		struct cleanup_scope *common_lca = NULL;
		int expected_cleanups = -1;
		pseudo_t pseudo;

		active = ep->active;
		if (!bb_reachable(active))
			break;

		sym = stmt->goto_label;
		expr = stmt->goto_expression;
		if (!sym && expr && expr->type == EXPR_LABEL)
			sym = expr->label_symbol;

		if (sym) {
			struct symbol *bypass = bypasses_cleanup_decl(ep->cleanup_scope, sym->cleanup_scope);
			if (bypass) {
				sparse_error(stmt->pos,
					     "jump bypasses initialization of variable '%s' with cleanup attribute",
					     show_ident(bypass->ident));
				add_unreachable(ep);
				break;
			}
			emit_cleanups_to(ep, cleanup_scope_lca(ep->cleanup_scope, sym->cleanup_scope));
			add_goto(ep, get_bound_block(ep, sym));
			break;
		}

		if (!expr)
			break;

		pseudo = linearize_expression(ep, expr);
		active = ep->active;
		if (!bb_reachable(active))
			break;

		FOR_EACH_PTR(stmt->target_list, sym) {
			struct symbol *bypass = bypasses_cleanup_decl(ep->cleanup_scope, sym->cleanup_scope);
			struct cleanup_scope *lca;
			int n;

			if (bypass) {
				sparse_error(stmt->pos,
					     "jump bypasses initialization of variable '%s' with cleanup attribute",
					     show_ident(bypass->ident));
				add_unreachable(ep);
				goto out_goto;
			}
			lca = cleanup_scope_lca(ep->cleanup_scope, sym->cleanup_scope);
			n = count_cleanups_to(ep->cleanup_scope, lca);
			if (expected_cleanups < 0) {
				expected_cleanups = n;
				common_lca = lca;
			} else if (n != expected_cleanups) {
				sparse_error(stmt->pos, "computed goto crosses cleanup scope");
				add_unreachable(ep);
				goto out_goto;
			}
		} END_FOR_EACH_PTR(sym);

		if (expected_cleanups > 0) {
			emit_cleanups_to(ep, common_lca);
			active = ep->active;
			if (!bb_reachable(active))
				break;
		}

		goto_ins = alloc_instruction(OP_COMPUTEDGOTO, 0);
		use_pseudo(goto_ins, pseudo, &goto_ins->src);
		add_one_insn(ep, goto_ins);

		FOR_EACH_PTR(stmt->target_list, sym) {
			struct basic_block *bb_computed = get_bound_block(ep, sym);
			struct multijmp *jmp = alloc_multijmp(bb_computed, 1,
							      0, 0, 0, true,
							      false);
			add_multijmp(&goto_ins->multijmp_list, jmp);
			add_bb(&bb_computed->parents, active);
			add_bb(&active->children, bb_computed);
		} END_FOR_EACH_PTR(sym);

		finish_block(ep);
	out_goto:
		break;
	}

	case STMT_COMPOUND:
		if (stmt->inline_fn)
			return linearize_inlined_call(ep, stmt);
		return linearize_compound_statement(ep, stmt);

	/*
	 * This could take 'likely/unlikely' into account, and
	 * switch the arms around appropriately..
	 */
	case STMT_IF: {
		struct basic_block *bb_true, *bb_false, *endif;
 		struct expression *cond = stmt->if_conditional;

		bb_true = alloc_basic_block(ep, stmt->pos);
		bb_false = endif = alloc_basic_block(ep, stmt->pos);

		// If the condition is invalid, the following
		// statement(s) are not evaluated.
		if (!cond || !valid_type(cond->ctype))
			return VOID;
 		linearize_cond_branch(ep, cond, bb_true, bb_false);

		set_activeblock(ep, bb_true);
 		linearize_statement(ep, stmt->if_true);
 
 		if (stmt->if_false) {
			endif = alloc_basic_block(ep, stmt->pos);
			add_goto(ep, endif);
			set_activeblock(ep, bb_false);
 			linearize_statement(ep, stmt->if_false);
		}
		set_activeblock(ep, endif);
		break;
	}

	case STMT_SWITCH:
		return linearize_switch(ep, stmt);

	case STMT_ITERATOR:
		return linearize_iterator(ep, stmt);

	default:
		break;
	}
	return VOID;
}

static void check_tainted_insn(struct instruction *insn)
{
	unsigned long long uval;
	long long sval;
	pseudo_t src2;

	switch (insn->opcode) {
	case OP_DIVU: case OP_DIVS:
	case OP_MODU: case OP_MODS:
		if (insn->src2 == value_pseudo(0))
			warning(insn->pos, "divide by zero");
		break;
	case OP_SHL: case OP_LSR: case OP_ASR: {
		unsigned int width = insn_effective_width(insn);
		unsigned int sign_w = width >= bits_in_int ? width : bits_in_int;

		src2 = insn->src2;
		if (src2->type != PSEUDO_VAL)
			break;
		uval = src2->value;
		if (shift_count_is_negative(insn, uval, &sval)) {
			if (Wshift_count_negative)
				warning(insn->pos, "shift count is negative (%lld)", sval);
			break;
		}
		if (uval < width)
			break;
		if (shift_count_is_positive_overflow(insn, uval)) {
			if (Wshift_count_overflow)
				warning(insn->pos, "shift too big (%llu) for type %s", uval, show_typename(insn->type));
			break;
		}
		if (uval > 0xffffffffULL || sign_w > 64)
			sign_w = 64;
		sval = sign_extend(uval, sign_w);
		if (Wshift_count_negative && sval < 0)
			warning(insn->pos, "shift count is negative (%lld)", sval);
		else if (Wshift_count_overflow)
			warning(insn->pos, "shift too big (%llu) for type %s", uval, show_typename(insn->type));
		break;
	}
	}
}

static void emit_deferred_warnings(struct basic_block *bb)
{
	struct deferred_warning *w;

	FOR_EACH_PTR(bb->deferred_warnings, w) {
		warning(w->pos, "%s", w->msg);
		if (w->info_msg)
			info(w->info_pos, "%s", w->info_msg);
	} END_FOR_EACH_PTR(w);
	free_deferred_warnings(bb);
}

///
// issue warnings after all possible DCE
static void late_warnings(struct entrypoint *ep)
{
	struct basic_block *bb;
	FOR_EACH_PTR(ep->bbs, bb) {
		struct instruction *insn;
		emit_deferred_warnings(bb);
		FOR_EACH_PTR(bb->insns, insn) {
			if (!insn->bb)
				continue;
			if (insn->tainted)
				check_tainted_insn(insn);
			switch (insn->opcode) {
			case OP_LOAD:
				// Check for illegal offsets.
				check_access(insn);
				break;
			}
		} END_FOR_EACH_PTR(insn);
	} END_FOR_EACH_PTR(bb);
}

static struct entrypoint *linearize_fn(struct symbol *sym, struct symbol *base_type)
{
	struct statement *stmt = base_type->stmt;
	struct entrypoint *ep;
	struct basic_block *bb;
	struct symbol *ret_type;
	struct symbol *arg;
	struct instruction *entry;
	struct instruction *ret;
	pseudo_t result;
	int i;

	if (!stmt || sym->bogus_linear)
		return NULL;

	prepare_cleanup_scopes(stmt, NULL);

	ep = alloc_entrypoint();
	ep->name = sym;
	sym->ep = ep;
	bb = alloc_basic_block(ep, sym->pos);
	set_activeblock(ep, bb);

	if (stmt->type == STMT_ASM) {	// top-level asm
		linearize_asm_statement(ep, stmt);
		return ep;
	}

	entry = alloc_instruction(OP_ENTRY, 0);
	add_one_insn(ep, entry);
	ep->entry = entry;

	/* FIXME!! We should do something else about varargs.. */
	i = 0;
	FOR_EACH_PTR(base_type->arguments, arg) {
		++i;
		if (!arg->ident)
			continue;
		add_symbol(&ep->syms, arg);
		linearize_argument(ep, arg, i);
	} END_FOR_EACH_PTR(arg);

	result = linearize_fn_statement(ep, stmt);
	ret_type = base_type->ctype.base_type;
	ret = alloc_typed_instruction(OP_RET, ret_type);
	if (type_size(ret_type) > 0)
		use_pseudo(ret, result, &ret->src);
	add_one_insn(ep, ret);

	optimize(ep);
	late_warnings(ep);
	return ep;
}

/*
 * Whether the body @ep uses a static function that has been declared but
 * that has not been defined.
 */
static bool uses_undefined_static_fn(struct entrypoint *ep)
{
	pseudo_t pseudo;

	FOR_EACH_PTR(ep->accesses, pseudo) {
		struct symbol *sym = pseudo->sym;
		struct symbol *def, *base;
		struct pseudo_user *pu;

		if (!sym || !(sym->ctype.modifiers & MOD_STATIC))
			continue;
		def = sym->definition ? sym->definition : sym;
		base = def->ctype.base_type;
		if (!base || base->type != SYM_FN || base->stmt ||
		    base->inline_stmt)
			continue;
		FOR_EACH_PTR(pseudo->users, pu) {
			if (pu->insn->bb)
				return true;
		} END_FOR_EACH_PTR(pu);
	} END_FOR_EACH_PTR(pseudo);
	return false;
}

/*
 * Whether to postpone emitting the body @ep of a preamble static inline
 * function until the first translation unit is compiled. If such a function
 * uses a static function that is declared but not defined in the preamble,
 * the definition of that function in the first translation unit (e.g. a
 * static inline function that must be inlined) is not yet known while
 * compiling the preamble. Emitting the body while compiling the preamble
 * would result in a reference to an undefined function. Instead, have the
 * caller instantiate the function body again for the first translation
 * unit, unless the first translation unit itself instantiates it again.
 */
bool defer_preamble_static_fn(struct entrypoint *ep)
{
	struct symbol *sym = ep->name;
	struct symbol *base = sym->ctype.base_type;

	if (input_stream_tu_gen || !in_preamble(sym) ||
	    !(sym->ctype.modifiers & MOD_STATIC) || !base ||
	    !base->inline_stmt)
		return false;
	return uses_undefined_static_fn(ep);
}

struct entrypoint *linearize_symbol(struct symbol *sym)
{
	struct symbol *base_type;

	if (!sym)
		return NULL;
	current_pos = sym->pos;
	base_type = sym->ctype.base_type;
	if (!base_type)
		return NULL;
	if (base_type->type == SYM_FN)
		return linearize_fn(sym, base_type);
	return NULL;
}

/*
 * Builtin functions
 */

static pseudo_t linearize_fma(struct entrypoint *ep, struct expression *expr)
{
	struct instruction *insn = alloc_typed_instruction(OP_FMADD, expr->ctype);
	struct expression *arg;

	PREPARE_PTR_LIST(expr->args, arg);
		use_pseudo(insn, linearize_expression(ep, arg), &insn->src1);
		NEXT_PTR_LIST(arg)
		use_pseudo(insn, linearize_expression(ep, arg), &insn->src2);
		NEXT_PTR_LIST(arg)
		use_pseudo(insn, linearize_expression(ep, arg), &insn->src3);
	FINISH_PTR_LIST(arg);

	add_one_insn(ep, insn);
	return insn->target = alloc_pseudo(insn);
}

static pseudo_t linearize_isdigit(struct entrypoint *ep, struct expression *expr)
{
	struct instruction *insn;
	pseudo_t src;

	insn = alloc_typed_instruction(OP_SUB, &int_ctype);
	src = linearize_expression(ep, first_expression(expr->args));
	use_pseudo(insn, src, &insn->src1);
	insn->src2 = value_pseudo('0');
	src = insn->target = alloc_pseudo(insn);
	add_one_insn(ep, insn);

	insn = alloc_typed_instruction(OP_SET_BE, &int_ctype);
	use_pseudo(insn, src, &insn->src1);
	insn->src2 = value_pseudo(9);
	insn->target = alloc_pseudo(insn);
	insn->itype = &int_ctype;
	add_one_insn(ep, insn);

	return insn->target;
}

static pseudo_t linearize_unreachable(struct entrypoint *ep, struct expression *exp)
{
	add_unreachable(ep);
	return VOID;
}

static struct sym_init {
	const char *name;
	pseudo_t (*linearize)(struct entrypoint *, struct expression*);
	struct symbol_op op;
} builtins_table[] = {
	// must be declared in builtin.c:declare_builtins[]
	{ "__builtin_fma", linearize_fma },
	{ "__builtin_fmaf", linearize_fma },
	{ "__builtin_fmal", linearize_fma },
	{ "__builtin_isdigit", linearize_isdigit },
	{ "__builtin_unreachable", linearize_unreachable },
	{ }
};

void init_linearized_builtins(int stream)
{
	struct sym_init *ptr;

	for (ptr = builtins_table; ptr->name; ptr++) {
		struct symbol *sym;
		sym = create_symbol(stream, ptr->name, SYM_NODE, NS_SYMBOL);
		if (!sym->op)
			sym->op = &ptr->op;
		sym->op->type |= KW_BUILTIN;
		sym->op->linearize = ptr->linearize;
	}
}
