# Security policy

## Reporting

**Use GitHub's private vulnerability reporting:**
<https://github.com/PUtils/microFahr/security/advisories/new>

That is the only private channel. No email address is published, because the
maintainer works under a pseudonym and an address would undo that — this is
not an oversight and there is no better address to ask for.

**Do not open a public issue for a vulnerability.** Report it rather than
publish it first; that sentence is also in
[CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md), and this is the mechanism behind it.

Useful in a report, roughly in order of how much it helps:

- what an attacker gets, stated as a capability — escapes the nanoFahr
  sandbox, reaches a capability that was not granted, gets the compiler to
  emit code that does not match the program's defined meaning, reads data a
  proof says is confidential
- the version or commit: a tag, or a commit hash, or the build you took from
  a release page
- steps, or a file, or a few lines of Fahr or input that reproduce it
- what you think the fix is, if you have a view

A proof of concept is welcome. A file that reproduces a crash or an escape is
worth more than a description of one.

### What to expect

One person maintains this, in their own time, so what is promised here is
effort rather than a schedule: an acknowledgement within a week, and an honest
answer about whether and when it will be fixed rather than silence. If a report
turns out to be something already known and written down — the gaps listed in
[nanoFahr's TRUST.md](https://github.com/PUtils/nanoFahr/blob/main/TRUST.md) are the usual case — you will be told that, with a pointer
to where it is recorded.

You will be credited in the advisory and the release notes unless you would
rather not be, and pseudonyms are fine here for the same reason they are fine
for the maintainer. Please hold off on publishing until a fix is out, or until
it is clear one is not coming.


## Supported versions

Fahr is pre-1.0 and under active development. There is no stable release yet;
fixes land on `main`, and nothing is backported. Treat "supported" as "will be
fixed if reported", not as a maintenance guarantee. [nanoFahr's TRUST.md](https://github.com/PUtils/nanoFahr/blob/main/TRUST.md)
records what is proved and what is still assumed at any given point.


## In scope

The security claim of this project is the proven sandbox and what rests on it.
Most valuable:

- **The nanoFahr sandbox.** Escaping the bytecode machine's isolation, reaching
  memory or control it should not, or getting a capability the program was
  never granted. This is the core theorem; anything that breaks it is the
  highest-value finding here.
- **The capability boundary.** Reaching the outside world — files, windows,
  entropy, clocks, arguments — without the capability for it, or past the
  confinement a granted capability is supposed to impose (for example escaping
  the directory a file capability was scoped to).
- **Miscompilation that breaks a guarantee.** The compiler emitting machine
  code or bytecode that does not do what the program's defined meaning says,
  in a way that could violate a property the proofs are supposed to give.
- **The proofs' trusted base.** A hole in what [nanoFahr's TRUST.md](https://github.com/PUtils/nanoFahr/blob/main/TRUST.md) claims is
  proved — a theorem that does not actually cover what it is cited for, or an
  assumption that is stated as proved.

Vendored third-party code counts if the project's use of it is what makes the
bug reachable. If the bug is upstream, report it upstream too.


## Out of scope

Not because these do not matter, but because they are decisions or known
limits rather than defects, and a report about one will be closed with a
pointer here.

- **Anything already written down in [nanoFahr's TRUST.md](https://github.com/PUtils/nanoFahr/blob/main/TRUST.md)** as an assumption,
  a gap, or a not-yet-proved part. The project is open about these; they are
  not findings until they are claimed closed.
- **Unfinished, work-in-progress features.** The README says the project is
  not finished; a feature that is incomplete or not yet proved is a roadmap
  item, not a vulnerability.
- **Performance, timing and non-determinism** with no demonstrated breach of a
  stated guarantee.
- **Missing compiler-hardening flags or best practices** with no demonstrated
  impact, and raw scanner output with no analysis behind it.
- **Social engineering, physical access, and compromise of the maintainer's
  own accounts.**


## What the architecture already assumes

Worth reading before hunting, because it says where the real boundaries are
and where there are none.

- **A Fahr program has no ambient authority.** It runs inside nanoFahr and can
  reach the outside world only through capabilities that are denied by default
  and granted explicitly. Everything else does not exist inside the sandbox.
- **The guarantees rest on a trusted base, and it is written down.** The proofs
  cover a defined machine and a defined trusted base; [nanoFahr's TRUST.md](https://github.com/PUtils/nanoFahr/blob/main/TRUST.md) is
  the authoritative statement of what that base is. Treat anything that holds
  only because of an *unstated* assumption as a finding.
- **A proof is re-checked every build.** A theorem is only as good as what it
  actually states; a mismatch between what a proof proves and what it is relied
  on for is in scope, as above.

---

*This policy is the same across the Fahr-family repositories; the reporting
link and the in-scope components are the ones for this repository.*
