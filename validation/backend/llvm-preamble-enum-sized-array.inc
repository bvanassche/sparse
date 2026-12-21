enum E;
extern enum E ea[];
void *get_ea(void) { return ea; }
static enum E sea[];
void *get_sea(void) { return sea; }
