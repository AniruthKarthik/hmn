---
trigger: glob
globs: "*.ts, *.tsx, *.js, *.jsx, *.mjs, *.cjs, package.json"
description: "JavaScript, TypeScript, React and Node idioms. Project conventions win over this list."
---
# JavaScript, TypeScript, React, Node
- Use the package manager implied by the lockfile only (npm, yarn, pnpm, bun). Never mix them.
- Respect strict TypeScript settings. Do not silence with any, @ts-ignore or eslint-disable.
- Handle every promise: await it or attach error handling. No floating promises.
- React: follow hooks rules, complete effect dependencies, stable keys, no state mutation, basic accessibility (labels, roles, keyboard).
- Node: validate input at the boundary, avoid synchronous fs in request paths, handle shutdown signals if the project does.
- Do not mix ESM and CommonJS in the same package without checking its module settings.
