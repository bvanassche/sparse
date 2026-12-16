extern int g;

typedef void lock_fn_t(typeof((void)g, 0)) __attribute__((context(lock, 0, 1)));
typedef void lock_fn_t() __attribute__((context(lock, 0, 1)));

typedef void plain_fn_t(typeof((void)g, 0));
typedef void plain_fn_t();
