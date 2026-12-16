/*
 * check-name: phase2-eof-backslash
 * check-command: sparse -E -Wnewline-eof $file
 *
 * check-output-start

\

 * check-output-end
 *
 * check-error-start
preprocessor/phase2-eof-backslash.c:15:1: warning: no newline at end of file
 * check-error-end
 */
\