# Repository and package hierarchy source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| repo | qrtunnel — Python file transfer project | [pyproject.toml:1–35](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/pyproject.toml#L1-L35) |
| repo-ci | Contains .github/workflows | [.github/workflows/ci.yml:11–94](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L11-L94) |
| ci | .github/workflows — Lint, tests and package smoke | [.github/workflows/ci.yml:11–94](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L11-L94) |
| repo-bench | Contains benchmarks | [benchmarks/run_benchmarks.py:219–329](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/benchmarks/run_benchmarks.py#L219-L329), [benchmarks/zip_benchmark.py:42–105](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/benchmarks/zip_benchmark.py#L42-L105) |
| bench | benchmarks — HTTP and ZIP benchmarks | [benchmarks/run_benchmarks.py:219–329](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/benchmarks/run_benchmarks.py#L219-L329), [benchmarks/zip_benchmark.py:42–105](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/benchmarks/zip_benchmark.py#L42-L105) |
| repo-tests | Contains tests | [pyproject.toml:64–68](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/pyproject.toml#L64-L68), [tests/test_session_context.py:7–42](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/tests/test_session_context.py#L7-L42) |
| tests | tests — Behavior confirmation | [pyproject.toml:64–68](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/pyproject.toml#L64-L68), [tests/test_session_context.py:7–42](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/tests/test_session_context.py#L7-L42) |
| repo-docs | Contains docs | [docs](https://github.com/AniruthKarthik/qrtunnel/tree/072420c4c399c3ad0e26188a3e33d72baf30e349/docs) |
| docs | docs — Setup guidance and UI asset | [docs](https://github.com/AniruthKarthik/qrtunnel/tree/072420c4c399c3ad0e26188a3e33d72baf30e349/docs) |
| repo-src | Contains src/qrtunnel | [src/qrtunnel](https://github.com/AniruthKarthik/qrtunnel/tree/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel) |
| src | src/qrtunnel — Application Python package | [src/qrtunnel](https://github.com/AniruthKarthik/qrtunnel/tree/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel) |
| repo-shim | Contains qrtunnel.py | [qrtunnel.py:3–20](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/qrtunnel.py#L3-L20) |
| shim | qrtunnel.py — Compatibility launcher | [qrtunnel.py:3–20](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/qrtunnel.py#L3-L20) |
| src-ui | Contains ui | [src/qrtunnel/ui/__init__.py:3–17](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/__init__.py#L3-L17) |
| ui | ui — Browser page assembly | [src/qrtunnel/ui/__init__.py:3–17](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/__init__.py#L3-L17) |
| ui-assets | Contains ui/assets | [src/qrtunnel/ui/dashboard.py:28–33](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/dashboard.py#L28-L33) |
| assets | ui/assets — Packaged dashboard assets | [src/qrtunnel/ui/dashboard.py:28–33](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/dashboard.py#L28-L33) |
