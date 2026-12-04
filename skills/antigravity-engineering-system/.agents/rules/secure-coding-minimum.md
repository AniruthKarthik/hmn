---
trigger: model_decision
description: "Apply when handling credentials, tokens, keys, user input, authentication, authorization, file paths, shell commands, SQL, deserialization, or network calls."
---
# Secure coding minimum

- Treat every external input as hostile: HTTP, gRPC, CLI args, env, files, queues, database content.
- Validate at the boundary: type, length, range, format. Use allow-lists.
- SQL: parameterized queries only. Shell: pass argument arrays, never concatenate strings into a shell.
- Paths: resolve and confirm the result stays inside the intended root.
- Authorization is checked on the server for every object access, not only authentication.
- Secrets come from environment or a secret store. Never hardcode, log or echo them. Do not add them to examples or tests.
- Use the platform's vetted crypto and random sources. Do not invent crypto. Never disable TLS verification.
- Errors returned to clients must not leak internals, stack traces or secrets.
- Bound all resource use: request size, recursion, pagination, timeouts, concurrency.
- Deserialize only trusted or schema-validated data.
- For a full review use skill `security-auditing` through agent `security-auditor`.
