enum __attribute__((capability(L"mutex"))) BadEnumWide { BEW1 };
enum __attribute__((capability(u8"mutex"))) BadEnumUtf8 { BEU1 };
enum __attribute__((capability(123))) BadEnumInt { BEI1 };

/*
 * check-name: thread-safety-attr-badstr-err
 * check-command: sparse -std=c11 -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-attr-badstr-err.c:1:21: warning: invalid string literal encoding in 'capability' attribute
thread-safety-attr-badstr-err.c:1:21: error: 'capability' attribute only applies to structs, unions, classes, and typedefs
thread-safety-attr-badstr-err.c:2:21: warning: invalid string literal encoding in 'capability' attribute
thread-safety-attr-badstr-err.c:2:21: error: 'capability' attribute only applies to structs, unions, classes, and typedefs
thread-safety-attr-badstr-err.c:3:21: error: expected string literal as argument of 'capability' attribute
 * check-error-end
 */
