/*
 * A bitwise typedef wrapping an incomplete forward-declared enum referenced
 * inside that enum's own enumerator initializer must diagnose an incomplete
 * type conversion instead of looping infinitely.
 */
enum E;
typedef enum E __attribute__((bitwise)) T;

enum E {
	A = (__attribute__((force)) T)1,
};

/*
 * check-name: bitwise-enum-self-cycle
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-enum-self-cycle.c:10:14: error: conversion to incomplete type
 * check-error-end
 */
