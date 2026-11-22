<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> MicroFahr reference</h1>

Every keyword, type, operator and host call has a page here, in the style of cppreference. `tests/check_reference.py` fails the build if one is missing, or an example stops doing what it says.

The compiler's own functions are documented in [docs/internals](../internals/README.md), and the reasoning behind the language in [docs/design.md](../design.md).

## Types

- [`i8`](i8.md)
- [`i16`](i16.md)
- [`i32`](i32.md)
- [`i64`](i64.md)
- [`u8`](u8.md)
- [`u16`](u16.md)
- [`u32`](u32.md)
- [`u64`](u64.md)
- [`f64`](f64.md)
- [`bool`](bool.md)
- [`void`](void.md)
- [Arrays](arrays.md)
- [`struct`](struct.md)
- [Pointers: `*`, `&`, `ptr`, `adr`](ptr.md)
- [`modulo`](modulo.md)
- [Range types, `T in from..to`](range.md)

## Keywords and statements

- [`host`](host.md)
- [`global`](global.md)
- [Labels, `@`](labels.md)
- [`if`, `else`](if.md)
- [`while`](while.md)
- [`for`](for.md)
- [`ret`](ret.md)
- [`break`](break.md)
- [`continue`](continue.md)
- [`skip`](skip.md)
- [`read`](read.md)
- [`edit`](edit.md)
- [`in`, `..`](in.md)
- [`is Undefined`](is.md)
- [`Undefined`](undefined.md)
- [`true`, `false`](true-false.md)
- [`gc`, `ngc` (reserved)](gc-ngc.md)
- [`const` (reserved)](const.md)

## Operators

- [`as`, and casts](as.md)
- [`+` addition](add.md)
- [`-` subtraction](subtract.md)
- [`*` multiplication](multiply.md)
- [`/` division](divide.md)
- [`%` remainder](remainder.md)
- [`==` equal to](equal.md)
- [`!=` not equal to](not-equal.md)
- [`<` less than](less.md)
- [`<=` at most](less-equal.md)
- [`>` greater than](greater.md)
- [`>=` at least](greater-equal.md)
- [`=` assignment](assign.md)
- [`++`, `--`](increment.md)
- [`and`, `&`](and.md)
- [`or`, `|`](or.md)
- [`not`, `!`](not.md)
- [`.` field and `.len`](member.md)
- [`[]` index](index-operator.md)
- [`()` call and grouping](call.md)
- [`^`, `<<`, `>>` (not in MicroFahr)](bitwise.md)

## Built in

- [`alloc`](alloc.md)
- [`free`](free.md)
- [`main`](main.md)

## Concepts

- [Operator precedence](operators.md)
- [Proof](proof.md)
- [Initial values](initial-values.md)
- [Names](names.md)
- [Literals](literals.md)
- [Comments](comments.md)

## Host calls

- [`print`](host-print.md)
- [`scan`](host-scan.md)
- [`open`](host-open.md)
- [`read`](host-read.md)
- [`write`](host-write.md)
- [`close`](host-close.md)
- [`remove`](host-remove.md)
- [`nopen`](host-nopen.md)
- [`nread`](host-nread.md)
- [`nwrite`](host-nwrite.md)
- [`nclose`](host-nclose.md)
- [`os`](host-os.md)
- [`command`](host-command.md)
- [`arg`](host-arg.md)
- [`env`](host-env.md)
- [`time`](host-time.md)
- [`sleep`](host-sleep.md)
- [`entropy`](host-entropy.md)
- [`window_open`](host-window_open.md)
- [`window_show`](host-window_show.md)
- [`poll_event`](host-poll_event.md)
- [`audio_play`](host-audio_play.md)
