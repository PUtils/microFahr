<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> Initial values</h1>

*Concepts.*

## Description

**Reading a variable with no value is a compile error.** A variable has a value once something has written it on every path to where it is read, so one branch of an `if` is not enough, and neither is a loop's body, as it may not run.

A local array or struct has to be given its value whole, because tracking which elements were written is not possible in general. `= 0` clears all of it. So does assigning another of the same type. Parameters and globals always have a value, and globals start cleared. A cleared pointer is `Undefined`.

## Example

```fahr-refused
void f(bool b) {
    i64 x;
    if (b) {
        x = 1;
    }
    i64 y = x;
}
i64 main() {
    ret 0;
}
```

This example is refused by the compiler, on purpose.

## See also

[arrays](arrays.md), [struct](struct.md), [if](if.md)
