# AI pledge: honesty about how this is built

This document states how Fahr is built with AI, and what AI is and is not in
the software itself. It is written so that nobody has to guess. Anyone who
contributes to the project acknowledges the AI use described here, and agrees
to the same honesty about their own.

## Definitions

**LLM**: a large language model, a model that generates text. It can be given
tools that let it operate a computer, and it can write large parts of a
codebase.

**AI** is used here as a general term for an LLM or other machine-learning
tool used while building the project.

**Contributor**: anyone who sends a change to the project, whether code,
proofs, data or documentation.

## AI use in the code and the proofs

It is a fact that the project contains code written with the help of an LLM,
and it is not hidden. A large share of the code was produced with AI tools,
and so were many of the machine-checked proofs and tests.

AI-written material is held to exactly the same standard as anything else: it
is built, run, tested and reviewed in the same way, and the proofs are checked
by the same proof kernel. The Code of Conduct, the License and the CLA apply to
it exactly as they apply to work typed by hand. They apply to the **person** who
used the tool, because an AI tool is a tool and is not responsible for the
actions of the person using it (see Responsibility).

**The proofs are worth a special note.** A proof's soundness does not depend on
who or what wrote it: a machine-checked proof is re-checked by the proof kernel
every build, and a wrong proof is rejected whether a person or a model wrote it.
What AI cannot do is make an unsound thing sound — it can only propose a proof
that the checker then accepts or refuses. That is the discipline the whole
project rests on, and it applies to AI-assisted proofs without exception.

For the CLA this means: when you submit a change, you are its author for the
purposes of clause 7. You confirm that you hold the rights to it, and that the
terms of any AI tool you used do not conflict with the grants the CLA makes.

## Disclosure

Hiding AI use is the one thing this pledge rules out. If a substantial part of
a contribution was produced with AI, say so in the pull request. One line is
enough, for example "Proof drafted with an LLM, re-checked and reviewed by me."
Nobody is judged for using a tool. The point of saying so is that a reviewer
knows where to look harder.

## Responsibility

No harm is intended by using AI tools. That is what every contributor pledges
when they use one. If harm happens anyway, the person who used the tool is
responsible for it. You are responsible for what you submit, and for reviewing
the output before you submit it. "The model wrote it" is an explanation. It is
not an excuse.

## AI in the software itself

There is none. Fahr — the language, its compiler, the nanoFahr virtual machine
and the tools around them — contains no LLM and no neural network, and reaches
no AI service. What you compile and what you run are ordinary, deterministic,
proven software. AI is used to help *build* the project; it is not a component
*of* it, and nothing you compile or run phones a model.

## Changes to this pledge

This pledge will change as the tools change. Changes are made in the open,
through the same history as the code, so what it said at any point can always
be checked.

---

This document describes intent and responsibility. Where it and another
document address the same subject and conflict, the other document takes
precedence.
