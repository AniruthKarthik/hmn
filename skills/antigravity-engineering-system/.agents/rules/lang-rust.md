---
trigger: glob
globs: "*.rs, Cargo.toml"
description: "Rust idioms. Project conventions win over this list."
---
# Rust
- Respect the edition and rust-version in Cargo.toml. Format with rustfmt.
- No unwrap or expect in library or production paths unless an invariant is documented in a comment.
- Every unsafe block needs a SAFETY comment that states the invariant.
- Reuse the project's error types. Propagate with `?`.
- Do not block inside async code. Do not hold locks across await.
- Run `cargo check` and `cargo test`. Run clippy with the flags the project already uses.
