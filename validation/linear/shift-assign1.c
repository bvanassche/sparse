typedef  __INT16_TYPE__ s16;
typedef  __INT32_TYPE__ s32;
typedef  __INT64_TYPE__ s64;
typedef __UINT16_TYPE__ u16;
typedef __UINT32_TYPE__ u32;
typedef __UINT64_TYPE__ u64;

s16 s16s16(s16 a, s16 b) { a >>= b; return a; }
s16 s16s32(s16 a, s32 b) { a >>= b; return a; }
s16 s16s64(s16 a, s64 b) { a >>= b; return a; }
s16 s16u16(s16 a, u16 b) { a >>= b; return a; }
s16 s16u32(s16 a, u32 b) { a >>= b; return a; }
s16 s16u64(s16 a, u64 b) { a >>= b; return a; }
s32 s32s16(s32 a, s16 b) { a >>= b; return a; }
s32 s32s32(s32 a, s32 b) { a >>= b; return a; }
s32 s32s64(s32 a, s64 b) { a >>= b; return a; }
s32 s32u16(s32 a, u16 b) { a >>= b; return a; }
s32 s32u32(s32 a, u32 b) { a >>= b; return a; }
s32 s32u64(s32 a, u64 b) { a >>= b; return a; }
s64 s64s16(s64 a, s16 b);
s64 s64s32(s64 a, s32 b);
s64 s64s64(s64 a, s64 b) { a >>= b; return a; }
s64 s64u16(s64 a, u16 b) { a >>= b; return a; }
s64 s64u32(s64 a, u32 b) { a >>= b; return a; }
s64 s64u64(s64 a, u64 b) { a >>= b; return a; }
u16 u16s16(u16 a, s16 b) { a >>= b; return a; }
u16 u16s32(u16 a, s32 b) { a >>= b; return a; }
u16 u16s64(u16 a, s64 b) { a >>= b; return a; }
u16 u16u16(u16 a, u16 b) { a >>= b; return a; }
u16 u16u32(u16 a, u32 b) { a >>= b; return a; }
u16 u16u64(u16 a, u64 b) { a >>= b; return a; }
u32 u32s16(u32 a, s16 b) { a >>= b; return a; }
u32 u32s32(u32 a, s32 b) { a >>= b; return a; }
u32 u32s64(u32 a, s64 b) { a >>= b; return a; }
u32 u32u16(u32 a, u16 b) { a >>= b; return a; }
u32 u32u32(u32 a, u32 b) { a >>= b; return a; }
u32 u32u64(u32 a, u64 b) { a >>= b; return a; }
u64 u64s16(u64 a, s16 b);
u64 u64s32(u64 a, s32 b);
u64 u64s64(u64 a, s64 b) { a >>= b; return a; }
u64 u64u16(u64 a, u16 b) { a >>= b; return a; }
u64 u64u32(u64 a, u32 b) { a >>= b; return a; }
u64 u64u64(u64 a, u64 b) { a >>= b; return a; }

/*
 * check-name: shift-assign1
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-start
s16s16:
.L0:
	<entry-point>
	sext.32     %r2 <- (16) %arg2
	sext.32     %r4 <- (16) %arg1
	asr.32      %r5 <- %r4, %r2
	trunc.16    %r6 <- (32) %r5
	ret.16      %r6


s16s32:
.L2:
	<entry-point>
	sext.32     %r11 <- (16) %arg1
	asr.32      %r12 <- %r11, %arg2
	trunc.16    %r13 <- (32) %r12
	ret.16      %r13


s16s64:
.L4:
	<entry-point>
	sext.32     %r18 <- (16) %arg1
	asr.32      %r19 <- %r18, %arg2
	trunc.16    %r20 <- (32) %r19
	ret.16      %r20


s16u16:
.L6:
	<entry-point>
	zext.32     %r24 <- (16) %arg2
	sext.32     %r26 <- (16) %arg1
	asr.32      %r27 <- %r26, %r24
	trunc.16    %r28 <- (32) %r27
	ret.16      %r28


s16u32:
.L8:
	<entry-point>
	sext.32     %r33 <- (16) %arg1
	asr.32      %r34 <- %r33, %arg2
	trunc.16    %r35 <- (32) %r34
	ret.16      %r35


s16u64:
.L10:
	<entry-point>
	sext.32     %r40 <- (16) %arg1
	asr.32      %r41 <- %r40, %arg2
	trunc.16    %r42 <- (32) %r41
	ret.16      %r42


s32s16:
.L12:
	<entry-point>
	sext.32     %r46 <- (16) %arg2
	asr.32      %r48 <- %arg1, %r46
	ret.32      %r48


s32s32:
.L14:
	<entry-point>
	asr.32      %r53 <- %arg1, %arg2
	ret.32      %r53


s32s64:
.L16:
	<entry-point>
	asr.32      %r58 <- %arg1, %arg2
	ret.32      %r58


s32u16:
.L18:
	<entry-point>
	zext.32     %r62 <- (16) %arg2
	asr.32      %r64 <- %arg1, %r62
	ret.32      %r64


s32u32:
.L20:
	<entry-point>
	asr.32      %r69 <- %arg1, %arg2
	ret.32      %r69


s32u64:
.L22:
	<entry-point>
	asr.32      %r74 <- %arg1, %arg2
	ret.32      %r74


s64s64:
.L24:
	<entry-point>
	asr.64      %r79 <- %arg1, %arg2
	ret.64      %r79


s64u16:
.L26:
	<entry-point>
	zext.64     %r84 <- (16) %arg2
	asr.64      %r86 <- %arg1, %r84
	ret.64      %r86


s64u32:
.L28:
	<entry-point>
	zext.64     %r90 <- (32) %arg2
	asr.64      %r92 <- %arg1, %r90
	ret.64      %r92


s64u64:
.L30:
	<entry-point>
	asr.64      %r97 <- %arg1, %arg2
	ret.64      %r97


u16s16:
.L32:
	<entry-point>
	sext.32     %r101 <- (16) %arg2
	zext.32     %r103 <- (16) %arg1
	asr.32      %r104 <- %r103, %r101
	trunc.16    %r105 <- (32) %r104
	ret.16      %r105


u16s32:
.L34:
	<entry-point>
	zext.32     %r110 <- (16) %arg1
	asr.32      %r111 <- %r110, %arg2
	trunc.16    %r112 <- (32) %r111
	ret.16      %r112


u16s64:
.L36:
	<entry-point>
	zext.32     %r117 <- (16) %arg1
	asr.32      %r118 <- %r117, %arg2
	trunc.16    %r119 <- (32) %r118
	ret.16      %r119


u16u16:
.L38:
	<entry-point>
	zext.32     %r123 <- (16) %arg2
	zext.32     %r125 <- (16) %arg1
	asr.32      %r126 <- %r125, %r123
	trunc.16    %r127 <- (32) %r126
	ret.16      %r127


u16u32:
.L40:
	<entry-point>
	zext.32     %r132 <- (16) %arg1
	asr.32      %r133 <- %r132, %arg2
	trunc.16    %r134 <- (32) %r133
	ret.16      %r134


u16u64:
.L42:
	<entry-point>
	zext.32     %r139 <- (16) %arg1
	asr.32      %r140 <- %r139, %arg2
	trunc.16    %r141 <- (32) %r140
	ret.16      %r141


u32s16:
.L44:
	<entry-point>
	sext.32     %r145 <- (16) %arg2
	lsr.32      %r147 <- %arg1, %r145
	ret.32      %r147


u32s32:
.L46:
	<entry-point>
	lsr.32      %r152 <- %arg1, %arg2
	ret.32      %r152


u32s64:
.L48:
	<entry-point>
	lsr.32      %r157 <- %arg1, %arg2
	ret.32      %r157


u32u16:
.L50:
	<entry-point>
	zext.32     %r161 <- (16) %arg2
	lsr.32      %r163 <- %arg1, %r161
	ret.32      %r163


u32u32:
.L52:
	<entry-point>
	lsr.32      %r168 <- %arg1, %arg2
	ret.32      %r168


u32u64:
.L54:
	<entry-point>
	lsr.32      %r173 <- %arg1, %arg2
	ret.32      %r173


u64s64:
.L56:
	<entry-point>
	lsr.64      %r178 <- %arg1, %arg2
	ret.64      %r178


u64u16:
.L58:
	<entry-point>
	zext.64     %r183 <- (16) %arg2
	lsr.64      %r185 <- %arg1, %r183
	ret.64      %r185


u64u32:
.L60:
	<entry-point>
	zext.64     %r189 <- (32) %arg2
	lsr.64      %r191 <- %arg1, %r189
	ret.64      %r191


u64u64:
.L62:
	<entry-point>
	lsr.64      %r196 <- %arg1, %arg2
	ret.64      %r196


 * check-output-end
 */
