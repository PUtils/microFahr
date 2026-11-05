# MicroFahr

The first thin slice of Fahr: a small language that compiles to [nanoFahr](https://github.com/PUtils/nanoFahr).
It compiles real programs, and it is tested, not yet proved. See [the design](docs/design.md).

```bash
mfc examples/life.fahr -o life
./life
```

`life` is an ordinary executable: your program, plus nanoFahr's machine to keep it in its sandbox. It needs nothing else to run. `examples/fire.fahr` builds the same way and opens a window.

## Building

It needs [nanoFahr](https://github.com/PUtils/nanoFahr) beside this repository, or `NANOFAHR=path`, CompCert, and a static raylib, in `RAYLIB=path`, by default `/opt/homebrew`. `build/mfc` is then one file you can put anywhere. `make install PREFIX=/opt/homebrew` puts it and its manual page on your path, so `mfc` and `man mfc` work.

```bash
make test
```

**Documentation:**
- [The language reference](docs/reference/README.md): a page for every keyword, type, operator and host call.
- [The compiler's functions](docs/internals/README.md), generated from the source.
- [The design](docs/design.md): why the language is the way it is.

`tests/check_reference.py` fails the build if a page is missing or an example stops doing what it says.

The compiler is C, built with CompCert. **Every function has a cppreference-style block** above it, with its
name, synopsis, description, parameters and return value, and errors and an example where they apply.
`tests/check_docs.py` fails the build if one is missing, or its synopsis has drifted from the code.
