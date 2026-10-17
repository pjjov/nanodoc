# Sample library

A tiny library used to test **nanodoc**.

- first
- second

```c
int x = 1;
```

- [`sample_add`](#sample_add) — Adds two numbers.
- [`sample_print`](#sample_print) — Prints a message.
- [`sample_point`](#sample_point) — A point.
- [`sample_cb`](#sample_cb) — Callback type.
- [`sample_color`](#sample_color) — Color enum
- [`SAMPLE_MAX`](#sample_max) — Max value.
- [`SAMPLE_SQUARE`](#sample_square) — Square macro.
- [`sample_twice`](#sample_twice) — Inline helper.
- [`vecnew`](#vecnew) — Creates a vector.
- [`sample_counter`](#sample_counter) — Counter.

## Basics

<a id="sample_add"></a>

### `sample_add`

```c
int sample_add(int a, int b);
```

Adds two numbers.

Longer description with `code`.

**Parameters**

- `a` — first operand
- `b` — second operand

**Returns**

the sum

**Errors**

none

<a id="sample_print"></a>

### `sample_print`

```c
int sample_print(const char *msg);
int sample_fprint(void *stream, const char *msg, ...);
```

Prints a message.

## Types

<a id="sample_point"></a>

### `sample_point`

```c
typedef struct sample_point {
    int x;
    int y;
    char name[16], *alias;
} sample_point;
```

A point.

**Returns**

multi
line

<a id="sample_cb"></a>

### `sample_cb`

```c
typedef int (*sample_cb)(void *user, const char *argv[]);
```

Callback type.

<a id="sample_color"></a>

### `sample_color`

```c
enum sample_color {
    SAMPLE_RED,
    SAMPLE_GREEN = 5,
    SAMPLE_BLUE,
};
```

Color enum

<a id="sample_max"></a>

### `SAMPLE_MAX`

```c
#define SAMPLE_MAX 100
```

Max value.

<a id="sample_square"></a>

### `SAMPLE_SQUARE`

```c
#define SAMPLE_SQUARE(x)
```

Square macro.

<a id="sample_twice"></a>

### `sample_twice`

```c
static inline int sample_twice(int v);
```

Inline helper.

## Generics

<a id="vecnew"></a>

### `vecnew`

```c
vec(T) vecnew(type T, allocator_t *allocator);
```

Creates a vector.

**Parameters**

- `T` — item type

<a id="sample_counter"></a>

### `sample_counter`

```c
extern int sample_counter;
```

Counter.
