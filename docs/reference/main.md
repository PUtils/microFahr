<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>main</code></h1>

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
    ret 0;
}
```
