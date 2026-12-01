static const char c[0x0fffffff] = "a";
static const unsigned short u16[0x07ffffff] = u"a";
static const unsigned int u32[0x03ffffff] = U"a";

/*
 * check-name: string initializer for an array close to INT_MAX bits
 * check-command: sparse -std=c11 $file
 */
