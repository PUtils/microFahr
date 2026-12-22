# Contributing

Thanks for wanting to help. This is a formally-proven project, so a change is
not done until it builds, its tests pass, and any proofs it touches re-check.

## Before you open a pull request

1. **Read the [CLA](CLA.md).** Submitting a pull request accepts it. On your
   first one, add yourself to [CLA-SIGNATURES.md](CLA-SIGNATURES.md) in the
   same pull request.

2. **Sign off every commit:**

   ```bash
   git commit -s -m "your message"
   ```

   That line means the [Developer Certificate of Origin](https://developercertificate.org/)
   and clause 7 of the CLA: you wrote it, or you hold the rights to it.

3. **Disclose AI use.** If a substantial part of the change was produced with
   an AI tool, say so in the pull request — one line is enough. See
   [AI-PLEDGE.md](AI-PLEDGE.md).

4. **Third-party material.** If a change includes anyone else's code, proofs
   or data, say so and point at the licence that permits it to be included —
   the specific sentence that grants redistribution, not just a project name.

## What a good change looks like

- It builds, and the relevant checks pass. If you changed something the proofs
  cover, the proofs re-check.
- It is scoped: one idea per pull request.
- It keeps the project honest. If something is not proved, the docs say so
  rather than implying it is.

## Reporting instead of contributing

- A bug: open an issue.
- A security issue: **do not** open a public issue — follow
  [SECURITY.md](SECURITY.md).
