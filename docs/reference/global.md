<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>global</code></h1>

*Keywords and statements.*

## Synopsis

```
global {
    T name = constant;
}
```

## Description

The block of global variables. A project has one, written in any file, and readable from every file. It runs before anything else, from top to bottom, and an initial value has to be a constant. Having one block is what removes the order-between-files problem C++ has.

## Example

```fahr
global {
    u64 seed = 5;
    u8[16] buffer;
}
i64 main() {
    ret 0;
}
```

## Notes

Any call ends what is proved about a global, since the call could write it.

## See also

[labels](labels.md)
