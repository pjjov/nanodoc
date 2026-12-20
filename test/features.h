/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Features
    See `foo()` and `bar`, [`foo`](http://x), ``foo``, `nope`.

    | Name | N |
    |:-----|--:|
    | `foo` | 1 |
    | b *c* | 2 |

    ````
    `foo`
    ```
    Returns: in code
    ```
    ````
*/

/** A foo like `foo`.

    - one

      more
      - nested

        ```c
        code
        ```
      - other
    - two

    0. zero
    1. one

    ![a **b** `c`](x.png)

    > quoted

    Deprecated:
    Since: 1.2
    See-also: bar, [web](http://w), color()
*/
void foo(void);

/** Pair.
    Deprecated: use `foo`
*/
struct bar {
    /** Before. */
    int a;
    int x, y[4]; /**< Both,
                      two lines */
    // plain
    struct { int z; /**< inner */ } in;
    char c : 3; /**< bits */
};

/** Colors. */
enum color {
    A, /**< first */
    /** second */
    B = 2,
    C /**< last */
};

/** Attributes are shown, but are not the name. */
int attributed(int a) __attribute__((nonnull(1)));
