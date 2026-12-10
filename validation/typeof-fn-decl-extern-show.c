int f(void);
static int (*fp)(void);
typeof(f) g1;
typeof(*fp) g2;
static typeof(f) g3;
static typeof(*fp) g4;
int data_var;

/*
 * check-name: typeof-fn-decl-extern-show
 * check-command: test-show-type $file
 *
 * check-output-start
int ( *static [toplevel] fp )( ... );
int static [signed] [toplevel] g3( ... );
int static [signed] [toplevel] g4( ... );
int [addressable] [toplevel] data_var;
 * check-output-end
 */
