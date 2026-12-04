---
name: security-auditing
description: "Audits code and configuration for vulnerabilities: maps attack surfaces and trust boundaries, inspects authentication, authorization, injection, secrets, crypto, memory safety, concurrency, dependencies and configuration, validates findings with source-to-sink evidence, and assigns severity. Use for security reviews and for changes crossing trust boundaries."
---
# Security auditing

Read-only. Evidence-based. Defensive.

## Procedure
1. Scope and surface map. List entry points: HTTP routes, gRPC methods, CLI args, environment variables, config files, message consumers, file and socket inputs, plugin or IPC interfaces, scheduled jobs. Use grep_search on router registrations, handlers, main functions.
2. Trust boundaries. For each entry point write: who calls it, what they control, what the code trusts. Draw one text line per boundary: `[untrusted caller] -> [handler] -> [service] -> [database or shell or filesystem]`.
3. Per-boundary checklist (inspect, do not assume):
   - Authentication: every route requires it unless documented public. Token validation checks signature, expiry, audience. No default or hardcoded credentials.
   - Authorization: server-side check on every object access (IDOR), role checks on privileged actions, no client-trusted flags, tenant isolation.
   - Injection: SQL built from strings, shell or exec with concatenated input, template injection, LDAP or NoSQL operators, log injection, header injection.
   - Path and file: traversal (`..`, absolute paths, symlinks), unsafe temp files, upload type and size limits.
   - SSRF and network: user-controlled URLs, redirects, internal addresses, disabled TLS verification.
   - Web: XSS output encoding, CSRF protection for cookie auth, CORS allow-list, cookie flags, security headers.
   - Deserialization and parsing: untrusted pickle, yaml.load, Java serialization, XML external entities, unbounded JSON depth.
   - Secrets and crypto: hardcoded keys or tokens, secrets in logs or error messages, weak hash for passwords, custom crypto, predictable randomness for tokens, ECB or static IV, JWT `none` or algorithm confusion.
   - Memory safety (C, C++, Rust unsafe): buffer bounds, integer overflow in size math, use after free, double free, format strings, uninitialized reads, signedness bugs.
   - Concurrency: TOCTOU on files and permissions, races on authorization state, unsynchronized shared data.
   - Resource exhaustion: unbounded request size, recursion, regex backtracking, pagination limits, missing timeouts, connection pool exhaustion.
   - Dependencies: run only installed audit tools (npm audit, pip-audit, cargo audit, govulncheck, mvn dependency-check). If one needs network and the sandbox blocks it, record NOT RUN. Never install (S2).
   - Configuration and infrastructure: debug mode in production config, permissive CORS, open ports, containers running as root, extra capabilities, secrets in images or compose files, world-writable files.
   - Logging: no passwords, tokens, personal data or full request bodies.
4. Secret scan: grep for private key headers, `AKIA`, `password=`, `secret`, `token`, `api_key` patterns. Report file and line with the value masked.
5. Validate every candidate. Trace source to sink through the actual code. Write preconditions and the attacker-controlled input. A local minimal proof-of-concept test is allowed against local code only. Label: CONFIRMED (traced and reproduced), LIKELY (traced, not reproduced), THEORETICAL (no complete path).
6. Severity rubric:
   - CRITICAL: remote, unauthenticated, full compromise or mass data exposure.
   - HIGH: authenticated or limited-precondition compromise, privilege escalation, sensitive data exposure.
   - MEDIUM: needs unusual conditions, limited impact, or defense in depth missing on a real path.
   - LOW: hardening, minor information leak.
   - INFO: observation without a path.
   THEORETICAL findings cannot exceed LOW.
7. Recommend a specific fix per finding (what to change, in which function, which safe API to use).
8. Re-audit after fixes: re-trace each finding's path, confirm it is closed, and check that the fix did not open a new one.
9. Report with the SECURITY REPORT format from agent `security-auditor`. Include `not_checked`.

## Never
No scanning of external hosts. No exploit code beyond a minimal local test. No printing of secret values.
