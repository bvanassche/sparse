#include "c23-has-include-outside-unclosed-a.inc"
int after_a = 1;
#include "c23-has-include-outside-unclosed-b.inc"
int after_b = 2;

/*
 * check-name: c23-has-include-outside-unclosed
 * check-command: sparse -std=c23 -E -Ipreprocessor $file
 *
 * check-output-start

int bad1 = 0
int after_a = 1;
int bad2 = 0
int after_b = 2;
 * check-output-end
 *
 * check-error-start
preprocessor/c23-has-include-outside-unclosed.c: note: in included file:
preprocessor/c23-has-include-outside-unclosed-a.inc:3:12: error: '__has_include' used outside of preprocessing directive
preprocessor/c23-has-include-outside-unclosed.c: note: in included file:
preprocessor/c23-has-include-outside-unclosed-b.inc:3:12: error: '__has_embed' used outside of preprocessing directive
preprocessor/c23-has-include-outside-unclosed-b.inc:1:2: error: unterminated preprocessor conditional
 * check-error-end
 */
