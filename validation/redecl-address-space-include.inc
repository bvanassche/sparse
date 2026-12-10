#define __percpu __attribute__((noderef, address_space(__percpu)))
extern int __percpu shared_pcpu;
