---
name: documentation
description: "Writes and updates technical docs, API docs, README sections, ADRs, changelog entries and language-idiomatic doc comments, with every claim verified against code or command output. Use when behavior, interfaces, configuration or setup steps change, or when documentation is requested."
---
# Documentation

## Procedure
1. Identify audience and purpose: user of a library, API consumer, operator, new contributor. One purpose per document.
2. Collect facts from the final diff and the code: behavior, parameters, defaults, errors, limits, configuration keys, commands. Each fact gets a source (file and line or a command output).
3. Write in this order for reference docs: summary sentence, signature or endpoint, parameters with types and defaults, return value, errors and when they occur, example, notes on concurrency and limits.
4. README changes: keep existing structure. Update only sections affected: install, configuration, usage, commands, environment variables.
5. Doc comments follow the language idiom: godoc (starts with the symbol name), rustdoc (`///` with Examples and Errors sections), Python docstrings in the project's style, JSDoc or TSDoc, Javadoc, doxygen for C and C++. Comment the why and the contract, not the obvious.
6. ADR for a significant decision: context, decision, alternatives rejected, consequences. Use the repository's ADR folder and numbering if present.
7. Changelog: follow the existing format. One line per user-visible change, plus breaking-change notes.
8. Verify:
   - Run every command and code example. Record exit codes.
   - Check relative links point to existing files (grep and ls).
   - Re-read each claim against its source. Remove claims without a source or write "Unknown: <what is needed>".
9. Keep scope: do not rewrite unrelated documentation.

## Never
No invented behavior or flags. No copy of code into prose that will go stale; link to the file instead. No documentation toolchain dependency without asking.
