---
trigger: glob
globs: "Dockerfile*, *.dockerfile, docker-compose*.yml, docker-compose*.yaml, .github/workflows/*.yml, .github/workflows/*.yaml, .gitlab-ci.yml"
description: "Container and CI configuration rules."
---
# Docker and CI
- Pin base images and CI actions the way the project already does. Prefer multi-stage builds. Run as a non-root USER.
- Keep a .dockerignore. Never copy secrets into an image layer or a CI log.
- Do not remove, skip or weaken CI checks. Do not widen workflow permissions.
- CI is the source of truth for how checks run. Local verification mirrors it.
- Changes to CI or Docker files are owned by agent `devops-engineer`.
