/* C22: Unmatched pop resets to baseline state 0, not -include state */
void pop_a_suppressed(void) {}
#pragma GCC diagnostic pop
void pop_b_warned(void) {}
#pragma GCC diagnostic pop
void pop_c_warned(void) {}

/*
 * check-name: pragma-diagnostic-pop-reset
 * check-command: sparse -Wdecl -include ./pragma-diagnostic-pop-reset.h $file
 *
 * check-error-start
pragma-diagnostic-pop-reset.c:4:6: warning: symbol 'pop_b_warned' was not declared. Should it be static?
pragma-diagnostic-pop-reset.c:6:6: warning: symbol 'pop_c_warned' was not declared. Should it be static?
 * check-error-end
 */
