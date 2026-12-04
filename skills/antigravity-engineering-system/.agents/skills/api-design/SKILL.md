---
name: api-design
description: "Designs or changes REST, gRPC and library APIs with consistent naming, error models, pagination, idempotency, versioning and backward compatibility, expressed as a contract. Use when adding or modifying endpoints, RPC methods, protobuf messages, OpenAPI specs or public library interfaces."
---
# API design

## Procedure
1. Find existing conventions first: naming, URL style, error shape, pagination, auth, versioning. Follow them. Only deviate with a written reason.
2. Model the resource or operation: nouns for REST resources, verbs for RPC. One concept per endpoint.
3. Define the contract in the repository's format: OpenAPI, protobuf, or exported language signatures. Contract first, code second.
4. REST checklist: correct method semantics (GET safe, PUT and DELETE idempotent), status codes by outcome (400 validation, 401 unauthenticated, 403 forbidden, 404 missing, 409 conflict, 422 semantic, 429 rate limit), consistent error body with stable machine-readable code, pagination with cursor or limit, filtering and sorting parameters whitelisted, ISO 8601 timestamps in UTC.
5. gRPC and protobuf checklist: request and response messages per method, no reuse or renumbering of field numbers, removed fields reserved, enums with an UNSPECIFIED zero value, deadlines set by clients, status codes mapped by cause, streaming only with backpressure and cancellation handling.
6. Library API checklist: smallest exported surface, stable names, errors as typed values, no hidden global state, documented concurrency guarantees, zero values useful where the language allows.
7. Cross-cutting: authentication and authorization per operation, input limits (size, length, depth), idempotency key for non-idempotent writes that clients may retry, timeouts, rate limits, observability fields (request id).
8. Compatibility: classify the change as additive or breaking. Breaking changes need a new version or an explicit user decision. Plan deprecation: announce, support both, remove later.
9. Verification: run installed contract tools (buf lint and breaking, spectral, openapi diff). Write contract or integration tests for each success and each error code.
10. Document each operation: purpose, parameters, responses, errors, example request and response that you executed.

## Never
Never hand-edit generated code. Never change semantics of an existing field in place. Never ship an endpoint without its error cases specified.
