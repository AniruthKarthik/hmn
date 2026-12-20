# GitHub Actions verification workflow source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| trigger | Master push or PR — GitHub Actions event | [.github/workflows/ci.yml:1–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L1-L7) |
| lint | Ruff lint and format — Python 3.11 | [.github/workflows/ci.yml:13–23](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L13-L23) |
| test | Run pytest — OS and Python matrix | [.github/workflows/ci.yml:25–45](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L25-L45) |
| build | Build distributions — uv build + Twine | [.github/workflows/ci.yml:47–60](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L47-L60) |
| smoke | Install and smoke — Wheel and sdist separately | [.github/workflows/ci.yml:61–78](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L61-L78) |
| browser | Chromium smoke — Installed Python 3.14 build | [.github/workflows/ci.yml:80–94](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L80-L94) |
| trigger-lint | Lint job | [.github/workflows/ci.yml:3–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L3-L7), [.github/workflows/ci.yml:13–23](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L13-L23) |
| trigger-test | Test job | [.github/workflows/ci.yml:3–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L3-L7), [.github/workflows/ci.yml:25–45](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L25-L45) |
| trigger-build | Distribution job | [.github/workflows/ci.yml:3–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L3-L7), [.github/workflows/ci.yml:47–60](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L47-L60) |
| build-smoke | Verify packages | [.github/workflows/ci.yml:59–78](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L59-L78) |
| trigger-browser | Browser job | [.github/workflows/ci.yml:3–7](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L3-L7), [.github/workflows/ci.yml:80–94](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L80-L94) |
