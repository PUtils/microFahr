<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> Operator precedence</h1>

*Concepts.*

## Description

From tightest to loosest:

| Level | Operators |
|---|---|
| 1 | `f()`, `a[i]`, `a.b` |
| 2 | Unary `-`, `(T)x` |
| 3 | `as` |
| 4 | `*`, `/`, `%` |
| 5 | `+`, `-` |
| 6 | `==`, `!=`, `<`, `<=`, `>`, `>=`, `is`, `in`, which do not chain |
| 7 | `not`, `!` |
| 8 | `and`, `&` |
| 9 | `or`, `\|` |

`not` and `!` sit below comparison, unlike C. See [not](not.md). Fahr adds implication and equivalence, `=>` and `<=>`.

## Example

```fahr
bool f(modulo u8 a) {
    ret not a + 1 * 2 == 3 and a < 9;
}
i64 main() {
    ret 0;
}
```
