---
trigger: glob
globs: "*.proto, **/openapi*.yaml, **/openapi*.yml, **/openapi*.json, **/swagger*.yaml, **/swagger*.json"
description: "Backward compatibility rules for protobuf, gRPC and OpenAPI contracts."
---
# API contracts
- Protobuf: never reuse or renumber a field number. Reserve removed numbers and names. Add fields, do not change types.
- Treat a rename, type change, removed field or tightened validation as a breaking change. Flag it in the report.
- Run the contract tools the repository already uses (buf, spectral, openapi diff) if installed.
- Regenerate generated code only with the project's own generator command. Never hand-edit generated files.
- Follow skill `api-design` for new endpoints or methods.
