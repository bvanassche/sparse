int x __attribute__((guarded_by((1 2))) ;
int y = undeclared_after;

/*
 * check-name: thread-safety: a syntax error in attribute arguments keeps the rest of the file
 *
 * check-error-start
thread-safety-attr-bad-token.c:1:41: error: Expected ) after attribute
thread-safety-attr-bad-token.c:1:41: error: got ;
thread-safety-attr-bad-token.c:1:36: error: Expected ) in expression
thread-safety-attr-bad-token.c:1:36: error: got 2
thread-safety-attr-bad-token.c:2:9: error: undefined identifier 'undeclared_after'
 * check-error-end
 */
