/*
 * Initializer designator advancement on an array with an incomplete element
 * type (bit_size == -1) must not convert bits_to_bytes(-1) to ULLONG_MAX
 * and emit spurious "index out of bounds in initializer" errors.
 */
struct fwd a[2] = { {}, {} };
int b[][] = { { 1 }, { 2 } };

/*
 * check-name: init-incomplete-elem-oob
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
