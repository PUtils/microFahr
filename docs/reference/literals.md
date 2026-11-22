<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> Literals</h1>

*Concepts.*

## Synopsis

```
12  0xFF  1.5  'a'  '\n'  "text"
```

## Description

An integer in decimal or hexadecimal has no type until it takes one from where it is used, and it is a compile error if it does not fit. A float has digits on both sides of its point. A character is one byte. A string is bytes, and can be passed to `read u8[]`. Escapes are `\n \t \0 \\ \' \"`.

## Example

```fahr
void f() {
    u8 a = 'a';
    u64 b = 0xFF;
    f64 c = 1.5;
}
i64 main() {
    ret 0;
}
```

## Notes

Numbers cannot run into names, so `12ab` is an error, and `0..9` is two numbers and a range.

## See also

[as](as.md)
