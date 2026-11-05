# `main`

*Built in.*

## Synopsis

```
i64 main() { }
```

## Description

Where a program starts, after the [global](global.md) block. It takes nothing and returns `i64`, which becomes the exit code, and a program without it is a compile error.

## Example

```fahr
i64 main() {
    return 0;
}
```
