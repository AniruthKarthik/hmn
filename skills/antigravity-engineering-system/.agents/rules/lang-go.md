---
trigger: glob
globs: "*.go, go.mod"
description: "Go idioms. Project conventions win over this list."
---
# Go
- Match the Go version in go.mod. Format with gofmt (or goimports if the repo uses it).
- Never ignore an error. Wrap with %w. Return early.
- context.Context is the first parameter and is propagated. Respect cancellation and deadlines.
- Every goroutine needs a termination path. Close channels from the sender only.
- Release resources with defer immediately after acquiring them.
- Run `go vet`. If tests exist, run them with `-race` when the toolchain supports it.
- Prefer table-driven tests. Avoid package-level mutable state.
