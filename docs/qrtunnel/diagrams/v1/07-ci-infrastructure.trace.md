# CI runners and package verification source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| event | GitHub event — Push or PR to master | [.github/workflows/ci.yml:1–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L1-L7) |
| lint | Ubuntu lint — Ruff checks, Python 3.11 | [.github/workflows/ci.yml:13–23](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L13-L23) |
| test | OS / Python runners — Linux, Windows and macOS | [.github/workflows/ci.yml:25–45](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L25-L45) |
| dist | Distribution runner — Ubuntu 22.04, Python 3.8 / 3.14 | [.github/workflows/ci.yml:47–60](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L47-L60) |
| envs | Isolated installs — Wheel and sdist smoke | [.github/workflows/ci.yml:61–78](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L61-L78) |
| browser | Chromium runner — Installed package smoke | [.github/workflows/ci.yml:80–94](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L80-L94) |
| event-lint | Run lint job | [.github/workflows/ci.yml:3–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L3-L7), [.github/workflows/ci.yml:11–22](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L11-L22) |
| event-test | Run test matrix | [.github/workflows/ci.yml:3–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L3-L7), [.github/workflows/ci.yml:25–45](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L25-L45) |
| event-dist | Run package job | [.github/workflows/ci.yml:3–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L3-L7), [.github/workflows/ci.yml:47–60](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L47-L60) |
| dist-envs | Install packages | [.github/workflows/ci.yml:57–79](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L57-L79) |
| event-browser | Run browser job | [.github/workflows/ci.yml:3–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L3-L7), [.github/workflows/ci.yml:80–94](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L80-L94) |
