static int a[4];
static int b[4];
static int c[];
static int c[4];
static int d[4];
static int d[4] __attribute__((aligned(16)));
static const int k[4];
static int e[4];
