/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#ifndef SAMPLE_H
#define SAMPLE_H

/** Module: Sample library
    A tiny library used to test **nanodoc**.

    - first
    - second

    ```c
    int x = 1;
    ```
*/

/** Group: Basics */

/** Adds two numbers.

    Longer description with `code`.
    Parameter: a first operand
    Parameter: b - second operand
    Returns: the sum
    Errors: none
*/
SAMPLE_API int sample_add(int a, int b);

/** Prints a message.
    Enable-declaration-variants: true
    Name: sample_print
*/
int sample_print(const char *msg);
int sample_fprint(void *stream, const char *msg, ...);

/** Group: Types */

/** A point.
    Returns: "multi
    line"
*/
typedef struct sample_point {
    int x; /* the x */
    int y;
    char name[16], *alias;
} sample_point;

/** Callback type. */
typedef int (*sample_cb)(void *user, const char *argv[]);

/** Color enum */
enum sample_color {
    SAMPLE_RED,
    SAMPLE_GREEN = 5,
    SAMPLE_BLUE,
};

/** Max value. */
#define SAMPLE_MAX 100

/** Square macro. */
#define SAMPLE_SQUARE(x) ((x) * (x))

/** Inline helper. */
static inline int sample_twice(int v) {
    int r = v * 2;

    return r;
}

/** Group: Generics
    Enable-macro-generics: true
    Custom-prototype: true
*/

/** vec(T) vecnew(type T, allocator_t *allocator);

    Creates a vector.
    Parameter: T item type
*/
#define vecnew(T, allocator) ((vec(T))vec_new((allocator)))

/** Custom-prototype: false */

/** Counter. */
extern int sample_counter;

#endif
