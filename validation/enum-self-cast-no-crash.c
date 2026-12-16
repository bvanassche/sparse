/*
 * Casting an enumerator initializer to its own incomplete enum type must
 * diagnose an incomplete type conversion without crashing.
 */
enum E {
	A = (enum E)0,
};

/*
 * check-name: enum-self-cast-no-crash
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
enum-self-cast-no-crash.c:6:14: error: conversion to incomplete type
 * check-error-end
 */
