/*
 * inline.c:copy_type() must copy non-definition SYM_FN types and
 * inline-body-local SYM_STRUCT/SYM_UNION types so TU1 evaluation cannot mutate
 * preamble inline templates read by TU2, while keeping unreplaced static-local
 * and file-scope anonymous tags pinned.
 */
struct sf {
	int x;
} __as1;

int tu2(int c)
{
	file_anon_t a = check_file_anon_struct();
	return check_fn_hasattr(1) + check_fn_param_choose(c) +
	       check_struct_hasattr(1) + check_union_hasattr(1) +
	       check_named_local_struct(1, c) + check_static_local_struct() +
	       (int)sizeof(a);
}

/*
 * check-name: inline-copy-type-fn-struct
 * check-command: sparse -Wno-decl -include ./inline-copy-type-fn-struct.inc ./inline-copy-type-fn-struct-tu1.inc $file
 *
 * check-error-start
./inline-copy-type-fn-struct-tu1.inc: note: in included file (through builtin):
./inline-copy-type-fn-struct.inc:15:21: warning: incorrect type in argument 1 (different type sizes)
./inline-copy-type-fn-struct.inc:15:21:    expected short *p
./inline-copy-type-fn-struct.inc:15:21:    got int *
 * check-error-end
 */
