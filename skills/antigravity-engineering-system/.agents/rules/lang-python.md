---
trigger: glob
globs: "*.py, pyproject.toml, requirements*.txt"
description: "Python idioms. Project conventions win over this list."
---
# Python
- Match the Python version declared by the project. Use its formatter and linter (ruff, black, flake8) and type checker (mypy, pyright) only if configured.
- Follow the project's typing level. No bare except. Catch specific exceptions.
- Use context managers for files, locks, connections and temporary resources.
- No mutable default arguments. No import-time side effects.
- Tests follow the existing runner (pytest or unittest) and its layout.
- Use the project's environment manager (poetry, uv, pip, conda). Do not install packages without asking (S2).
