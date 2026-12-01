/*
 * -Wsparse-error with #pragma GCC diagnostic warning must downgrade to a
 * warning without poisoning has_error or failing with non-zero exit status.
 */
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wdecl"
void downgraded_decl(void) {}
#pragma GCC diagnostic pop

/*
 * check-name: pragma-diagnostic-sparse-error
 * check-command: sparse -Wdecl -Wsparse-error $file
 * check-exit-value: 0
 *
 * check-error-start
pragma-diagnostic-sparse-error.c:7:6: warning: symbol 'downgraded_decl' was not declared. Should it be static?
 * check-error-end
 */
