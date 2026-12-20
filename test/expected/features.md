# Features

See [`foo()`](#foo) and [`bar`](#bar), [`foo`](http://x), [``foo``](#foo), `nope`.

| Name | N |
|:-----|--:|
| [`foo`](#foo) | 1 |
| b *c* | 2 |

````
`foo`
```
Returns: in code
```
````

- [`foo`](#foo) — A foo like `foo`.
- [`bar`](#bar) — Pair.
- [`color`](#color) — Colors.
- [`attributed`](#attributed) — Attributes are shown, but are not the name.

<a id="foo"></a>

## `foo`

```c
void foo(void);
```

**Deprecated**

Avoid in new code.

A foo like `foo`.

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

**Since**

1.2

**See also**

[`bar`](#bar), [web](http://w), [`color()`](#color)

<a id="bar"></a>

## `bar`

```c
struct bar {
    int a;
    int x, y[4];
    struct { int z;  } in;
    char c : 3;
};
```

**Deprecated**

use [`foo`](#foo)

Pair.

**Members**

- `a` — Before.
- `x` — Both,
  two lines
- `y` — Both,
  two lines
- `c` — bits

<a id="color"></a>

## `color`

```c
enum color {
    A,
    B = 2,
    C
};
```

Colors.

**Values**

- `A` — first
- `B` — second
- `C` — last

<a id="attributed"></a>

## `attributed`

```c
int attributed(int a) __attribute__((nonnull(1)));
```

Attributes are shown, but are not the name.
