<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> Labels, <code>@</code></h1>

*Keywords and statements.*

## Synopsis

```
@NAME (value)
```

## Description

The analog of C's `#define`. Every later `NAME` is replaced by the value as soon as the compiler sees it. The value goes in parentheses and can be a number, an expression or any code, across lines. A label takes no arguments, and replaces tokens rather than text.

## Example

```fahr
@WIDTH (320)
@AREA (WIDTH * 200)
@FOUR_TIMES (for (i64 i = 0; i < 4; i++))

void f() {
    FOUR_TIMES {
    }
}
i64 main() {
    ret 0;
}
```

## Notes

A value that is an expression stays grouped, so after `@SUM (1 + 2)`, `SUM * 3` is 9, avoiding C's trap. Code is used as written, and code means it starts with a keyword, a type or a brace, or holds `=` or `;` at its top level.

A label cannot take the name of a keyword, a type, or `free`. It cannot be redefined, and a name already used above it is refused. Declaring anything with a label's name is a compile error. A label definition starts its own line.

## See also

[const](const.md)
