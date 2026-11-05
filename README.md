# MicroFahr

The first thin slice of Fahr: a small language that compiles to [nanoFahr](https://github.com/PUtils/nanoFahr).
Nothing is built yet. See [the design](docs/design.md).

## Building

```bash
make test
```

The compiler is C, built with CompCert. **Every function has a cppreference-style block** above it, with its
name, synopsis, description, parameters and return value, and errors and an example where they apply.
`tests/check_docs.py` fails the build if one is missing, or its synopsis has drifted from the code.
