int f();
void *get_f(void) { return (void *)f; }
static int f(int x) { return x + 1; }
