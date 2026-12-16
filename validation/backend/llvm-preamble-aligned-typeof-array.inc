typedef char __attribute__((aligned(4))) CharArr[];
extern CharArr ext_c;
CharArr *cp = &ext_c;
