/*
 * check-name: c23-crlf-digit-sep
 * check-command: sparse -std=c23 -E preprocessor/c11-crlf-digit-sep.inc
 *
 * check-output-start

int x = 1'
'
; int y = 42;
int ok = 1;
 * check-output-end
 *
 * check-error-start
preprocessor/c11-crlf-digit-sep.inc:2:0: warning: missing terminating ' character
preprocessor/c11-crlf-digit-sep.inc:6:0: warning: missing terminating ' character
 * check-error-end
 */
