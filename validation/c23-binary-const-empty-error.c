static int bad1 = 0b;
static int bad2 = 0B;
static unsigned int bad3 = 0bu;
static _BitInt(4) bad4 = 0bwb;
static unsigned _BitInt(4) bad5 = 0buwb;
static _BitInt(4) bad6 = 0BWB;
static unsigned _BitInt(4) bad7 = 0bUWB;
static int bad8 = 0b2;

#if 0b
int bad_if1;
#endif
#if 0bwb
int bad_if2;
#endif

static _BitInt(2) ok1 = 0b0wb;
static unsigned _BitInt(1) ok2 = 0B1uwb;

/*
 * check-name: c23-binary-const-empty-error
 * check-command: sparse -std=c23 -Wsparse-error -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
c23-binary-const-empty-error.c:10:5: error: constant 0b is not a valid number
c23-binary-const-empty-error.c:13:5: error: constant 0bwb is not a valid number
c23-binary-const-empty-error.c:1:19: error: constant 0b is not a valid number
c23-binary-const-empty-error.c:2:19: error: constant 0B is not a valid number
c23-binary-const-empty-error.c:3:28: error: constant 0bu is not a valid number
c23-binary-const-empty-error.c:4:26: error: constant 0bwb is not a valid number
c23-binary-const-empty-error.c:5:35: error: constant 0buwb is not a valid number
c23-binary-const-empty-error.c:6:26: error: constant 0BWB is not a valid number
c23-binary-const-empty-error.c:7:35: error: constant 0bUWB is not a valid number
c23-binary-const-empty-error.c:8:19: error: constant 0b2 is not a valid number
 * check-error-end
 */
