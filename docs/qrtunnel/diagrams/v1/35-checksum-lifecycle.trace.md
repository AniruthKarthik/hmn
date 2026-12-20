# Checksum cache lifecycle source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| empty | No cache entry — Resolved path and identity key | [src/qrtunnel/utils.py:84–95](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L84-L95) |
| running | Digest in flight — One owner, other calls await Future | [src/qrtunnel/utils.py:92–105](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L92-L105) |
| ready | Cached digest — Shared result or ingest seed | [src/qrtunnel/utils.py:59–74](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L59-L74), [src/qrtunnel/utils.py:106–111](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L106-L111) |
| failed | Hash failed — Future gets error, then removed | [src/qrtunnel/utils.py:112–119](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L112-L119) |
| cleared | Evicted entry — Bounded least-recently-used map | [src/qrtunnel/utils.py:59–63](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L59-L63), [src/qrtunnel/utils.py:87–91](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L87-L91) |
| empty-running | Cache miss | [src/qrtunnel/utils.py:87–97](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L87-L97) |
| running-ready | Stable file hashed | [src/qrtunnel/utils.py:99–111](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L99-L111) |
| empty-ready | Seed upload digest | [src/qrtunnel/utils.py:66–74](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L66-L74), [src/qrtunnel/server.py:672–676](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L672-L676) |
| running-failed | Read or identity error | [src/qrtunnel/utils.py:99–119](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L99-L119) |
| failed-running | Next cache miss | [src/qrtunnel/utils.py:92–97](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L92-L97), [src/qrtunnel/utils.py:112–119](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L112-L119) |
| ready-cleared | Cache full | [src/qrtunnel/utils.py:59–63](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L59-L63) |
