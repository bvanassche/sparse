struct dissect_pre_fwd { int z; };
int dissect_tu2_fn(struct dissect_pre_fwd *p) { return p->z; }

/*
 * check-name: dissect-show-all-multi-tu
 * check-command: test-dissect --param=dissect-show-all-symbols -include ./dissect-show-all-multi-tu.inc ./dissect-show-all-multi-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): def   d DISSECT_PRE_MAC
 * check-output-pattern(1): def   t dissect_pre_t
 * check-output-pattern(1): def   s dissect_pre_s
 * check-output-pattern(1): def   f dissect_pre_fn
 * check-output-pattern(1): def   f dissect_tu1_fn
 * check-output-pattern(1): def   s dissect_pre_fwd
 * check-output-pattern(1): def   m dissect_pre_fwd\\.z
 * check-output-pattern(1): def   f dissect_tu2_fn
 */
