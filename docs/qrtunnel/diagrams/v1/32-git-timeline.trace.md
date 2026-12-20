# Transfer and packaging changes source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| change-1 | Validate multipart. Git commit c3e254b4092a6c873956fa5ba844d7cb6e01a7cb on 2026-12-14T17:57:39+05:30 | [src/qrtunnel/uploads.py:150–177](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/uploads.py#L150-L177) |
| change-2 | Verify download ranges. Git commit 38d43ab3f477d7124480b2e1e86141f6c944c2e1 on 2026-12-14T18:01:00+05:30 | [src/qrtunnel/downloads.py:93–126](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L93-L126) |
| change-3 | Stream ZIP manifest. Git commit bf01e5e56a3a8c25530ac8914643a744b4191004 on 2026-12-14T18:04:28+05:30 | [src/qrtunnel/zip_stream.py:128–146](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/zip_stream.py#L128-L146) |
| change-4 | Commit listener rebind. Git commit d24c866a2670dc6a5837775b5ef1557580799e2d on 2026-12-14T18:10:44+05:30 | [src/qrtunnel/server.py:879–996](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L879-L996) |
| change-5 | Isolate session state. Git commit 94468a6584c089b2becace1ea593098351977210 on 2026-12-14T22:18:23+05:30 | [src/qrtunnel/sync.py:164–229](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L164-L229) |
| change-6 | Store bounded history. Git commit 1e8694f5b83dca8b803751ff5c4d6b177d5d2f22 on 2026-12-14T22:25:28+05:30 | [src/qrtunnel/history.py:38–59](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L38-L59), [src/qrtunnel/history.py:95–102](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L95-L102) |
| change-7 | Package version 3.9.0. Git commit 3d11ffa2b0a8d087087018b2951765a57d8a92bc on 2026-12-14T22:43:44+05:30 | [pyproject.toml:5–10](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/pyproject.toml#L5-L10), [.github/workflows/ci.yml:47–94](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/.github/workflows/ci.yml#L47-L94) |
| change-8 | Fix ZIP benchmark reporting. Git commit 43be2dde9b4f437bbfd013e5434135265105333e on 2026-12-16T12:13:26+05:30 | [benchmarks/zip_benchmark.py:91–107](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/benchmarks/zip_benchmark.py#L91-L107) |
