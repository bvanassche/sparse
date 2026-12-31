#ifndef EVALUATE_H
#define EVALUATE_H

#include <stdbool.h>
#include "symbol.h"

struct expression;
struct expression_list;
struct statement;
struct symbol;
struct symbol_list;

///
// evaluate the type of an expression
// @expr: the expression to be evaluated
// @return: the type of the expression or ``NULL``
//	if the expression can't be evaluated
struct symbol *evaluate_expression(struct expression *expr);
struct symbol *evaluate_symbol(struct symbol *sym);

///
// evaluate the type of a statement
// @stmt: the statement to be evaluated
// @return: the type of the statement or ``NULL``
//	if it can't be evaluated
struct symbol *evaluate_statement(struct statement *stmt);

///
// evaluate the type of a set of symbols
// @list: the list of the symbol to be evaluated
void evaluate_symbol_list(struct symbol_list *list);
void evaluate_replayed_symbols(void);
void evaluate_promoted_inline_defs(void);
void evaluate_late_inline_symbol(struct symbol *sym);
void reuninline_preamble_symbol(struct symbol *sym);
bool fn_inline_uses_tu_types(struct symbol *sym, unsigned int since_tag_gen);

extern unsigned int parse_uneval_depth;
extern unsigned int unevaluated_expr_depth;
extern unsigned int vla_freeze_capture_depth;
extern struct symbol_list **vla_freeze_capture_list;
void freeze_symbol_list(struct symbol_list **list);
void freeze_symbol_list_keep(struct symbol_list *list);
struct probe_sym_map;
struct expression *clone_probe_expr(struct expression *expr);
struct expression *clone_probe_expr_replay(struct expression *expr);
struct expression *clone_probe_expr_map(struct expression *expr,
					struct probe_sym_map **out_map);
struct expression *clone_probe_expr_readonly(struct expression *expr);
struct expression *clone_probe_expr_readonly_map(struct expression *expr,
						 struct probe_sym_map **out_map);
struct readonly_probe_state {
	int saved_has_error;
	int saved_show_info;
	unsigned int saved_suppressed_errors;
	struct access_frame_state saved_access;
};
void begin_readonly_probe(struct readonly_probe_state *state);
bool end_readonly_probe(const struct readonly_probe_state *state);
int probe_const_truth(struct expression *expr);
bool is_unreachable_branch_arm(struct statement *arm);
struct symbol *unprobe_type(struct probe_sym_map *map, struct symbol *type);
void free_probe_map(struct probe_sym_map *map);
struct symbol *clone_probe_symbol(struct symbol *sym);
struct symbol *clone_probe_symbol_readonly(struct symbol *sym);
bool expr_has_call_or_stmt(struct expression *expr, int depth);
bool bos_arg1_is_uneval(struct expression *arg1);
bool is_uneval_builtin_name(const char *name);
bool is_object_size_builtin_name(const char *name);
bool is_uneval_builtin_call(struct expression *expr);
bool is_constant_p_call(struct expression *expr);
int builtin_no_mode2_collapse(struct expression *expr);
void reexamine_uneval_builtin_args(struct expression *expr);
struct symbol *degenerate(struct expression *expr);

///
// evaluate the arguments of a function
// @argtypes: the list of the types in the prototype
// @args: the list of the effective arguments
int evaluate_arguments(struct symbol_list *argtypes, struct expression_list *args);
struct symbol *inherit_composite_prototype(struct symbol *sym,
					   struct symbol *base_type);
void clone_tu0_preamble_symbol_type(struct symbol *sym);
bool has_unprototyped_fn(struct symbol *sym, int depth);

extern unsigned int expand_uneval_depth;
extern bool late_replay_active;
void evaluate_late_replayed_symbols(void);

#endif
