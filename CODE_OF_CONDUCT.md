# Code of Conduct

This document says what Fahr tries to be, what it does not try to be, and
where the maintainer's responsibility starts and stops. It is written to be
honest about limits rather than to make promises that cannot be kept.

## 1. Safety

There will be bugs. Some of them will be security bugs.

The project tries to be safe **by architecture** rather than by vigilance. A
Fahr program runs inside the nanoFahr sandbox, a bytecode machine whose
isolation is a theorem proved in HOL4, not a checklist someone has to
remember. A program reaches the outside world only through capabilities that
are denied by default and granted explicitly; anything it was not granted
does not exist inside it. That is a structural property.

It is still software, and the proofs rest on a trusted base that is written
down rather than hidden. [nanoFahr's TRUST.md](https://github.com/PUtils/nanoFahr/blob/main/TRUST.md) says exactly what is proved,
what is assumed, and where the real gaps are. When a bug is known, the aim is
to fix it to the best of the maintainer's ability — a commitment to effort,
not a guarantee of outcome, and the licence provides the software as is,
without warranty.

If you find a security issue, report it rather than publish it first.
[SECURITY.md](SECURITY.md) says where, what is in scope, and what the
architecture already assumes.

## 2. Openness and verifiability

The point of a proven system is that you do not have to take its word for
anything. The source is open and the proofs ship with it, so you can read,
rebuild, re-check and learn from the whole thing rather than trust a claim on
a page. Code and proofs you can read are code and proofs you can verify and
fix, and suggestions that come from reading them are welcome.

## 3. No harm intended

No harm is intended with this project. It is an engineering and research
effort — a language, a proven virtual machine, and the tools around them —
and nothing else. It is not a statement about anything beyond that.

## 4. Conduct between people

Keep it about the work. Be straight with people, assume they mean well, and
argue about the code and the proofs rather than about each other. Harassment
and bad faith are not welcome and are reason enough to be turned away. This is
a small project; there is no committee, and where there is a problem the
maintainer can actually influence, the maintainer will do what they believe is
reasonable. That is deliberately not a detailed policy: the situations it would
cover are not known in advance, and a policy written now would be wrong later.

---

*This document describes intent and responsibility. Legal terms are in
[LICENSE](LICENSE), which takes precedence where the two touch the same
subject.*
