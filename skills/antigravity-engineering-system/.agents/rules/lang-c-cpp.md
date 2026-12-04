---
trigger: glob
globs: "*.c, *.h, *.cc, *.cpp, *.cxx, *.hpp, CMakeLists.txt, Makefile"
description: "C and C++ idioms for Linux systems code. Project conventions win over this list."
---
# C and C++
- Use the language standard set by the build files. Do not raise it.
- Make ownership explicit. Prefer RAII in C++. In C pair every allocation with one free path.
- Check every return value, including malloc, read, write, close. Handle EINTR and partial reads or writes.
- Check bounds and integer overflow before arithmetic on sizes and indexes. No undefined behavior.
- Do not introduce new compiler warnings. Keep the project's warning flags.
- If the toolchain supports it, build tests with AddressSanitizer and UndefinedBehaviorSanitizer for the verification run.
- Keep header hygiene: include guards, minimal includes, no definitions in headers unless inline.
