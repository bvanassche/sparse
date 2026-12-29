/*
 * check-name: eof-backslash-cr
 * check-command: sparse -Wno-decl preprocessor/eof-backslash-cr.inc
 *
 * check-error-start
preprocessor/eof-backslash-cr.inc:2:0: warning: backslash-newline at end of file
 * check-error-end
 */
