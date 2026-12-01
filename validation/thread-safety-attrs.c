#if !__has_attribute(capability) || !__has_attribute(shared_capability) || \
    !__has_attribute(lockable) || !__has_attribute(scoped_lockable) || \
    !__has_attribute(reentrant_capability) || !__has_attribute(guarded_by) || \
    !__has_attribute(pt_guarded_by) || !__has_attribute(guarded_var) || \
    !__has_attribute(pt_guarded_var) || !__has_attribute(acquired_before) || \
    !__has_attribute(acquired_after) || !__has_attribute(requires_capability) || \
    !__has_attribute(requires_shared_capability) || !__has_attribute(acquire_capability) || \
    !__has_attribute(acquire_shared_capability) || !__has_attribute(release_capability) || \
    !__has_attribute(release_shared_capability) || !__has_attribute(release_generic_capability) || \
    !__has_attribute(try_acquire_capability) || !__has_attribute(try_acquire_shared_capability) || \
    !__has_attribute(try_acquire_capability_range) || !__has_attribute(try_acquire_shared_capability_range) || \
    !__has_attribute(assert_capability) || !__has_attribute(assert_shared_capability) || \
    !__has_attribute(locks_excluded) || !__has_attribute(lock_returned) || \
    !__has_attribute(no_thread_safety_analysis)
#error "missing __has_attribute support for thread-safety attributes"
#endif

#if !__has_c_attribute(clang::capability) || !__has_c_attribute(clang::guarded_by) || \
    !__has_c_attribute(clang::try_acquire_capability_range)
#error "missing __has_c_attribute(clang::...) support for thread-safety attributes"
#endif

typedef int __attribute__((capability("role"))) ThreadRole;
struct __attribute__((shared_capability("mutex"))) Mutex { int x; };
struct NotACapability { int x; };

union __attribute__((capability("mutex"))) MutexUnion { int a; char *b; };
struct [[clang::capability("mutex")]] C23Mutex { int x; };

int Test1 __attribute__((capability("test1")));
int Test2 __attribute__((shared_capability("test2")));
int Test3 __attribute__((acquire_capability("test3")));
int Test4 __attribute__((try_acquire_capability("test4")));
int Test5 __attribute__((release_capability("test5")));

struct __attribute__((capability(12))) BadCap1 { int x; };
struct __attribute__((capability)) BadCap2 { int x; };

struct NotACapability BadCapability;
ThreadRole GUI, Worker;

void Func1(void) __attribute__((requires_capability(GUI))) {}
void Func2(void) __attribute__((requires_shared_capability(Worker))) {}
void Func3(void) __attribute__((requires_capability)) {}
void Func4(void) __attribute__((requires_capability(1))) {}
void Func5(void) __attribute__((requires_shared_capability(BadCapability))) {}
void Func6(void) __attribute__((acquire_capability())) {}
void Func7(void) __attribute__((release_capability())) {}
void Func8(void) __attribute__((try_acquire_capability(1))) {}

int FuncRange1(void) __attribute__((try_acquire_capability_range()));
int FuncRange2(void) __attribute__((try_acquire_capability_range(0)));
int FuncRange3(void) __attribute__((try_acquire_capability_range("bad", 1, GUI)));
int FuncRange4(void) __attribute__((try_acquire_capability_range(2, 1, GUI)));
int FuncRange5(void) __attribute__((try_acquire_capability_range(0, 1, BadCapability)));
void FuncRange6(void) __attribute__((try_acquire_capability_range(0, 0, GUI)));
_Bool FuncRange7(void) __attribute__((try_acquire_capability_range(0, 1, GUI)));
float FuncRange8(void) __attribute__((try_acquire_capability_range(0, 1, GUI)));
unsigned char FuncRange9(void) __attribute__((try_acquire_capability_range(256, 512, GUI)));
void *FuncRange10(void) __attribute__((try_acquire_capability_range(1, (__UINTPTR_TYPE__)-4096, GUI)));
void *FuncRange11(void) __attribute__((try_acquire_capability_range(-2, -1, GUI)));

int NonConstGlobal = 1;
const int ConstVarInC = 1;
int FuncNonConst1(void) __attribute__((try_acquire_capability(NonConstGlobal, GUI)));
int FuncNonConst2(void) __attribute__((try_acquire_capability(ConstVarInC, GUI)));
int FuncNonConst3(void) __attribute__((try_acquire_capability_range(ConstVarInC, ConstVarInC, GUI)));
int FuncNonConst4(void) __attribute__((try_acquire_capability(2147483647 + 1, GUI)));
int FuncNonBinary(void) __attribute__((try_acquire_capability(2, GUI)));

int FuncRedeclConflict(void) __attribute__((try_acquire_capability(0, GUI)));
int FuncRedeclConflict(void) __attribute__((try_acquire_capability(1, GUI)));

int FuncRedeclMatch(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int FuncRedeclMatch(struct Mutex *p) __attribute__((try_acquire_capability(1, p)));

int FuncSameDeclDualRange(void)
    __attribute__((try_acquire_capability_range(-10, -1, GUI)))
    __attribute__((try_acquire_capability_range(1, 10, GUI)));

/* Self-referential anonymous struct & re-entrant attribute parsing */
struct SelfAnon {
	struct SelfAnon;
	struct Mutex mu;
	int x __attribute__((guarded_by(mu)));
};

struct ReentOuter {
	struct Mutex mu;
	int x __attribute__((guarded_by((sizeof(struct ReentInner { int b __attribute__((guarded_by(mu))); }), mu))));
};

/* Typedef capability: valid direct/ptr/1D-array/call vs invalid derived types */
ThreadRole *RolePtr;
ThreadRole **RolePtrPtr;
ThreadRole RoleArr[4];
ThreadRole RoleArr2[2][2];
ThreadRole GetRole(void);
ThreadRole (*RoleFnPtr)(void);
void RoleOk1(void) __attribute__((requires_capability(RolePtr)));
void RoleOk2(void) __attribute__((requires_capability(RoleArr)));
void RoleOk3(void) __attribute__((requires_capability(GetRole())));
void RoleBad1(void) __attribute__((requires_capability(RolePtrPtr)));
void RoleBad2(void) __attribute__((requires_capability(RoleArr2)));
void RoleBad3(void) __attribute__((requires_capability(&RoleArr)));
void RoleBad4(void) __attribute__((requires_capability(GetRole)));
void RoleBad5(void) __attribute__((requires_capability(RoleFnPtr)));

/* C23 bare [[...]] and [[gnu::...]] must not accept Clang thread-safety attrs */
struct [[capability("mutex")]] C23BareCap { int x; };
struct [[gnu::capability("mutex")]] C23GnuCap { int x; };
struct C23BareCap BareCapVar;
struct C23GnuCap GnuCapVar;
void C23NamespaceBad(void) __attribute__((requires_capability(BareCapVar, GnuCapVar)));

/* Typedef name in reentrant_capability diagnostic */
typedef int __attribute__((reentrant_capability)) BadReentTd;

/* Param-index, invalid string arg, and tightened subject checks */
void BoolParamIdx(struct Mutex *m) __attribute__((acquire_capability(true)));
int TrylockParamIdx1(struct Mutex *m) __attribute__((try_acquire_capability(1, 1)));
int TrylockParamIdx2(struct Mutex *m) __attribute__((try_acquire_capability_range(0, 1, 1)));
int BadStrArg __attribute__((guarded_by("not_star")));
int ArrPtGuarded[4] __attribute__((pt_guarded_by(GUI)));
typedef struct Mutex __attribute__((scoped_lockable)) BadScopedTd;
typedef void BadNoTsaTd(void) __attribute__((no_thread_safety_analysis));
void (*BadNoTsaFp)(void) __attribute__((no_thread_safety_analysis));

/* C23 enum : _Bool in try_acquire_capability_range */
enum BoolEnum : _Bool { BE_FALSE = 0, BE_TRUE = 1 };
enum BoolEnum TryBoolEnumOk(void) __attribute__((try_acquire_capability_range(1, 1, GUI)));
enum BoolEnum TryBoolEnumOob(void) __attribute__((try_acquire_capability_range(2, 3, GUI)));

/* ICE parity, 128-bit overflow, and __builtin_constant_p */
int SideEffect(void);
int IceAndBad(void) __attribute__((try_acquire_capability(0 && NonConstGlobal, GUI)));
int IceOrBad(void) __attribute__((try_acquire_capability(1 || NonConstGlobal, GUI)));
int IceTernBad(void) __attribute__((try_acquire_capability(1 ? 1 : NonConstGlobal, GUI)));
int IceDiv0UnevalOk(void) __attribute__((try_acquire_capability(0 && (1 / 0), GUI)));
int IceFloatCastOk(void) __attribute__((try_acquire_capability((int)1.0, GUI)));
int IceBcpIntOk(void) __attribute__((try_acquire_capability(__builtin_constant_p(42), GUI)));
int IceBcpStrOk(void) __attribute__((try_acquire_capability(__builtin_constant_p("hello"), GUI)));
int IceBcpCommaOk(void) __attribute__((try_acquire_capability(__builtin_constant_p((SideEffect(), 1)), GUI)));
int OvfMul128(void) __attribute__((try_acquire_capability(((__int128)1 << 96) * ((__int128)1 << 96), GUI)));
int OvfShl128(void) __attribute__((try_acquire_capability(((__int128)1 << 100) << 92, GUI)));
int OkShl128(void) __attribute__((try_acquire_capability_range(0, ((__int128)1 << 125) << 1, GUI)));

/* Malformed attribute argument lists & enum/non-record empty declarations */
int MalArg1 __attribute__((guarded_by(GUI Worker)));
int MalArg2 __attribute__((guarded_by(GUI,)));
struct __attribute__((capability("mutex" 123))) MalCap { int x; };
struct __attribute__((lockable(;))) MalLock { int x; };
void MalNoTsa(void) __attribute__((no_thread_safety_analysis(;)));
enum __attribute__((capability("mutex"))) BadEnumCap { BEC_A };
int __attribute__((capability("mutex")));

/* Array subscript capability comparison (same_cap_arg) */
struct Mutex MuArrA[4], MuArrB[4];
struct SubHost {
	struct Mutex arr[4];
};
int SubRedeclConflict(void) __attribute__((try_acquire_capability(1, MuArrA[0])));
int SubRedeclConflict(void) __attribute__((try_acquire_capability(1, MuArrB[3])));
int SubSameDeclDisjointOk(void)
	__attribute__((try_acquire_capability(1, MuArrA[0])))
	__attribute__((try_acquire_shared_capability(1, MuArrB[1])));
int SubSameDeclSameConflict(void)
	__attribute__((try_acquire_capability(1, MuArrA[0])))
	__attribute__((try_acquire_shared_capability(1, MuArrA[0])));
int SubMemberMatch(struct SubHost *h) __attribute__((try_acquire_capability(1, h->arr[0])));
int SubMemberMatch(struct SubHost *p) __attribute__((try_acquire_capability(1, p->arr[0])));
int SubMemberMismatch(struct SubHost *h) __attribute__((try_acquire_capability(1, h->arr[0])));
int SubMemberMismatch(struct SubHost *p) __attribute__((try_acquire_capability(1, p->arr[1])));

/* typeof / typeof_unqual with capabilities, pointers, and function pointers */
void PlainFnForTypeof(void);
typeof(GUI) TypeofRole __attribute__((acquired_after(GUI)));
typeof_unqual(GUI) TypeofUnqualRole __attribute__((acquired_after(GUI)));
typeof(&NonConstGlobal) TypeofPtr __attribute__((pt_guarded_by(GUI)));
typeof(NonConstGlobal) TypeofNonPtr __attribute__((pt_guarded_by(GUI)));
typeof(PlainFnForTypeof) *TypeofFnPtr __attribute__((requires_capability(GUI)));
void TypeofUse(void) __attribute__((requires_capability(TypeofRole, TypeofUnqualRole)));

/* __builtin_constant_p folding (non-const -> 0, casted string / const float -> 1) */
int BcpNonConstOk(void) __attribute__((try_acquire_capability(__builtin_constant_p(NonConstGlobal), GUI)));
int BcpNonConstRangeOk(void) __attribute__((try_acquire_capability_range(__builtin_constant_p(NonConstGlobal), 0, GUI)));
int BcpNonConstRangeEmpty(void) __attribute__((try_acquire_capability_range(1, __builtin_constant_p(NonConstGlobal), GUI)));
int BcpShortCircuitOk(void) __attribute__((try_acquire_capability(0 && __builtin_constant_p(NonConstGlobal), GUI)));
int BcpCastStrOk(void) __attribute__((try_acquire_capability_range(1, __builtin_constant_p((const char *)"hi"), GUI)));
int BcpConstFloatOk(void) __attribute__((try_acquire_capability_range(1, __builtin_constant_p(1.5 + 2.5), GUI)));

/* scoped_lockable-only struct is not a capability */
struct __attribute__((scoped_lockable)) ScopedOnly { int x; };
struct __attribute__((scoped_lockable, reentrant_capability)) ScopedOnlyReent { int x; };
struct ScopedOnly ScopedOnlyVar;
void ScopedOnlyBad(void) __attribute__((requires_capability(ScopedOnlyVar)));

/* typeof(nullptr), (_Bool)1.5, and pointer-equality non-ICE */
typeof(nullptr) TryNullptrRangeBad(void) __attribute__((try_acquire_capability_range(0, 0, GUI)));
int IceBoolFloatOk(void) __attribute__((try_acquire_capability((_Bool)1.5, GUI)));
int IceBoolFloatRangeOk(void) __attribute__((try_acquire_capability_range((int)(_Bool)0.0, (int)(_Bool)1.5, GUI)));
int IcePtrEqBad(void) __attribute__((try_acquire_capability((void *)0 == (void *)0, GUI)));
int IceNullptrEqBad(void) __attribute__((try_acquire_capability(nullptr == nullptr, GUI)));
int IceShortCircuitPtrEqBad(void) __attribute__((try_acquire_capability(0 && ((void *)0 == (void *)0), GUI)));

/* Wide and parenthesized string literals must not act as universal wildcard */
void WideStarBad(void) __attribute__((requires_capability(L"*")));
void ParenStarBad(void) __attribute__((requires_capability(("*"))));

/* Post-definition struct capability attribute must warn and not mutate record */
struct PlainPostDef { int x; };
struct __attribute__((capability("mutex"))) PlainPostDef PostDefVar;
void PostDefUse(void) __attribute__((requires_capability(PostDefVar)));

/* assert_capability(1) parity, plus params/locals guarded_by & param no_thread_safety_analysis */
void AssertIdxOk(struct Mutex *m) __attribute__((assert_capability(1)));
void AssertShIdxOk(struct Mutex *m) __attribute__((assert_shared_capability(1)));
void AssertIdxOob(struct Mutex *m) __attribute__((assert_capability(2)));
void SubjectChecks(int p_gb __attribute__((guarded_by(GUI))),
		   int *p_pt __attribute__((pt_guarded_by(GUI))),
		   void p_notsa(void) __attribute__((no_thread_safety_analysis)))
{
	int loc_gb __attribute__((guarded_by(GUI))) = 0;
	static int sloc_gb __attribute__((guarded_by(GUI)));
	extern int eloc_gb __attribute__((guarded_by(GUI)));
	(void)p_gb;
	(void)p_pt;
	(void)p_notsa;
	(void)loc_gb;
	(void)&sloc_gb;
	(void)&eloc_gb;
}

/* Trailing capability attribute on empty record declaration must warn and be ignored */
struct EmptyRecAttr { int x; };
struct EmptyRecAttr __attribute__((capability("mutex")));
struct EmptyRecAttr EmptyRecVar;
void EmptyRecUse(void) __attribute__((requires_capability(EmptyRecVar)));

/* Non-ICE *&cx must be rejected in try_acquire_capability */
constexpr int TsIceCx = 1;
int IceDerefAddrBad(void) __attribute__((try_acquire_capability(*&TsIceCx, GUI)));

/* Non-negative signed shift into sign bit and __builtin_bswap* allowed as ICE */
int IceShiftSignOk(void) __attribute__((try_acquire_capability_range(1 << 31, 0, GUI)));
int IceBswapOk(void) __attribute__((try_acquire_capability_range(0, __builtin_bswap32(0x01000000), GUI)));

/* Clang attribute parity: u8"*", non-literal param idx, typedef reentrant, array acquired_before, bad try arg1 */
typedef struct __attribute__((capability("role"))) { int x; } ParityRole;
typedef ParityRole __attribute__((reentrant_capability)) ParityReentRole;
enum { PARITY_IDX_ONE = 1 };
void ParityUtf8StarBad(void) __attribute__((requires_capability(u8"*")));
void ParityEnumIdxBad(struct Mutex *m) __attribute__((acquire_capability(PARITY_IDX_ONE)));
void ParitySizeofIdxBad(struct Mutex *m) __attribute__((acquire_capability(sizeof(char))));
struct Mutex ParityArr[4] __attribute__((acquired_before(GUI)));
int ParityTryStrBad(void) __attribute__((try_acquire_capability("str", GUI)));

/*
 * check-name: thread-safety attribute validation
 * check-command: sparse -std=c23 -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-attrs.c:30:26: error: 'capability' attribute only applies to structs, unions, classes, and typedefs
thread-safety-attrs.c:31:26: error: 'shared_capability' attribute only applies to structs, unions, classes, and typedefs
thread-safety-attrs.c:32:26: warning: 'acquire_capability' attribute on a variable requires the variable to be of function pointer type
thread-safety-attrs.c:33:26: warning: 'try_acquire_capability' attribute on a variable requires the variable to be of function pointer type
thread-safety-attrs.c:34:26: warning: 'release_capability' attribute on a variable requires the variable to be of function pointer type
thread-safety-attrs.c:36:23: error: expected string literal as argument of 'capability' attribute
thread-safety-attrs.c:37:23: error: 'capability' attribute takes one argument
thread-safety-attrs.c:44:33: error: 'requires_capability' attribute takes at least 1 argument
thread-safety-attrs.c:45:33: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attrs.c:46:33: warning: 'requires_shared_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct NotACapability'
thread-safety-attrs.c:47:33: warning: 'acquire_capability' attribute without capability arguments can only be applied to non-static methods of a class
thread-safety-attrs.c:48:33: warning: 'release_capability' attribute without capability arguments can only be applied to non-static methods of a class
thread-safety-attrs.c:49:33: warning: 'try_acquire_capability' attribute without capability arguments can only be applied to non-static methods of a class
thread-safety-attrs.c:51:37: error: 'try_acquire_capability_range' attribute takes at least 2 arguments
thread-safety-attrs.c:52:37: error: 'try_acquire_capability_range' attribute takes at least 2 arguments
thread-safety-attrs.c:53:37: error: 'try_acquire_capability_range' attribute requires parameter 1 to be an integer constant
thread-safety-attrs.c:54:37: error: 'try_acquire_capability_range' attribute range [2, 1] is empty
thread-safety-attrs.c:55:37: warning: 'try_acquire_capability_range' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct NotACapability'
thread-safety-attrs.c:56:38: warning: 'try_acquire_capability_range' attribute only applies to functions and function pointers or references that return a non-boolean integer, unscoped enumeration, or pointer type; type here is 'void'; ignoring the attribute
thread-safety-attrs.c:57:39: warning: 'try_acquire_capability_range' attribute only applies to functions and function pointers or references that return a non-boolean integer, unscoped enumeration, or pointer type; type here is '_Bool'; ignoring the attribute
thread-safety-attrs.c:58:39: warning: 'try_acquire_capability_range' attribute only applies to functions and function pointers or references that return a non-boolean integer, unscoped enumeration, or pointer type; type here is 'float'; ignoring the attribute
thread-safety-attrs.c:59:47: warning: 'try_acquire_capability_range' attribute range [256, 512] does not contain any value of return type 'unsigned char'; ignoring the attribute
thread-safety-attrs.c:61:40: warning: 'try_acquire_capability_range' attribute range [-2, -1] does not contain any value of return type 'void *'; ignoring the attribute
thread-safety-attrs.c:65:40: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:66:40: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:67:40: error: 'try_acquire_capability_range' attribute requires parameter 1 to be an integer constant
thread-safety-attrs.c:68:40: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:69:40: warning: 'try_acquire_capability' attribute success value 2 is treated as 'true'
thread-safety-attrs.c:72:45: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-attrs.c:71:45: note: previous attribute is here
thread-safety-attrs.c:103:36: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int [usertype] **'
thread-safety-attrs.c:104:36: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int [usertype] [2][2]'
thread-safety-attrs.c:105:36: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int [usertype] ( * )[4]'
thread-safety-attrs.c:106:36: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int ( ... )'
thread-safety-attrs.c:107:36: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int ( * )( ... )'
thread-safety-attrs.c:114:43: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct C23BareCap'
thread-safety-attrs.c:114:43: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct C23GnuCap'
thread-safety-attrs.c:117:28: warning: 'reentrant_capability' attribute on 'BadReentTd' must be preceded by 'capability' attribute
thread-safety-attrs.c:120:51: warning: 'acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'bool'
thread-safety-attrs.c:121:54: warning: 'try_acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attrs.c:122:54: warning: 'try_acquire_capability_range' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attrs.c:123:30: warning: ignoring 'guarded_by' attribute because its argument is invalid
thread-safety-attrs.c:124:36: warning: 'pt_guarded_by' attribute only applies to pointer types; type here is 'int ArrPtGuarded[4]'
thread-safety-attrs.c:125:37: warning: 'scoped_lockable' attribute only applies to structs and unions
thread-safety-attrs.c:126:46: warning: 'no_thread_safety_analysis' attribute only applies to functions
thread-safety-attrs.c:127:41: warning: 'no_thread_safety_analysis' attribute only applies to functions
thread-safety-attrs.c:132:51: warning: 'try_acquire_capability_range' attribute range [2, 3] does not contain any value of return type 'bool enum BoolEnum'; ignoring the attribute
thread-safety-attrs.c:136:36: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:137:35: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:138:37: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:144:36: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:145:36: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:149:43: error: expected ')' or ',' in 'guarded_by' attribute argument list, got 'Worker'
thread-safety-attrs.c:150:28: error: expected expression in 'guarded_by' attribute argument list
thread-safety-attrs.c:151:42: error: expected ')' or ',' in 'capability' attribute argument list, got '123'
thread-safety-attrs.c:152:32: error: expected expression in 'lockable' attribute argument list
thread-safety-attrs.c:153:62: error: expected expression in 'no_thread_safety_analysis' attribute argument list
thread-safety-attrs.c:154:21: error: 'capability' attribute only applies to structs, unions, classes, and typedefs
thread-safety-attrs.c:155:20: error: 'capability' attribute only applies to structs, unions, classes, and typedefs
thread-safety-attrs.c:163:44: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-attrs.c:162:44: note: previous attribute is here
thread-safety-attrs.c:169:24: warning: 'try_acquire_shared_capability' attribute conflicts with previous attribute; ignoring the attribute
thread-safety-attrs.c:168:24: note: previous attribute is here
thread-safety-attrs.c:173:57: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-attrs.c:172:57: note: previous attribute is here
thread-safety-attrs.c:180:52: warning: 'pt_guarded_by' attribute only applies to pointer types; type here is 'int TypeofNonPtr'
thread-safety-attrs.c:187:48: error: 'try_acquire_capability_range' attribute range [1, 0] is empty
thread-safety-attrs.c:194:40: warning: 'reentrant_capability' attribute on 'ScopedOnlyReent' must be preceded by 'capability' attribute
thread-safety-attrs.c:196:41: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct ScopedOnly'
thread-safety-attrs.c:199:57: warning: 'try_acquire_capability_range' attribute only applies to functions and function pointers or references that return a non-boolean integer, unscoped enumeration, or pointer type; type here is 'nullptr_t'; ignoring the attribute
thread-safety-attrs.c:202:38: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:203:42: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:204:50: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:207:39: warning: ignoring 'requires_capability' attribute because its argument is invalid
thread-safety-attrs.c:208:40: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'char static [2]'
thread-safety-attrs.c:212:23: warning: attribute declaration must precede definition
thread-safety-attrs.c:213:38: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct PlainPostDef'
thread-safety-attrs.c:218:51: error: 'assert_capability' attribute parameter 1 is out of bounds
thread-safety-attrs.c:219:44: warning: 'guarded_by' attribute only applies to non-static data members and global variables
thread-safety-attrs.c:220:45: warning: 'pt_guarded_by' attribute only applies to non-static data members and global variables
thread-safety-attrs.c:221:54: warning: 'no_thread_safety_analysis' attribute only applies to functions
thread-safety-attrs.c:223:35: warning: 'guarded_by' attribute only applies to non-static data members and global variables
thread-safety-attrs.c:236:36: warning: attribute 'capability' is ignored, place it after "struct" to apply attribute to type declaration
thread-safety-attrs.c:238:39: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct EmptyRecAttr'
thread-safety-attrs.c:242:42: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-attrs.c:250:35: warning: 'reentrant_capability' attribute on 'ParityReentRole' must be preceded by 'capability' attribute
thread-safety-attrs.c:252:45: warning: ignoring 'requires_capability' attribute because its argument is invalid
thread-safety-attrs.c:253:55: warning: 'acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attrs.c:254:57: warning: 'acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'unsigned long'
thread-safety-attrs.c:255:42: warning: 'acquired_before' attribute can only be applied in a context annotated with 'capability' attribute
thread-safety-attrs.c:256:42: error: 'try_acquire_capability' attribute requires parameter 1 to be int or bool
 * check-error-end
 */
