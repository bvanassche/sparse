struct __attribute__((capability("mutex"))) NrMutex { int x; };
extern struct NrMutex nr_mu;
extern int nr_data __attribute__((guarded_by(nr_mu)));
extern void inc_bar(void);
extern void inc_nr(void) __attribute__((noreturn));
