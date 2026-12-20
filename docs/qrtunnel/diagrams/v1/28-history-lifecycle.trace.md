# History schema lifecycle source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| empty | Version zero — Database opens on demand | [src/qrtunnel/history.py:24–36](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L24-L36) |
| migration | Migration transaction — Immediate lock and version recheck | [src/qrtunnel/history.py:38–42](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L38-L42) |
| ready | Version one — Table usable after commit | [src/qrtunnel/history.py:43–59](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L43-L59) |
| retry | Migration interrupted — Next open can retry | [src/qrtunnel/history.py:24–42](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L24-L42), [src/qrtunnel/history.py:50–59](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L50-L59) |
| empty-migration | No schema version | [src/qrtunnel/history.py:30–42](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L30-L42) |
| migration-ready | Create, import, set version | [src/qrtunnel/history.py:43–59](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L43-L59) |
| migration-retry | Error rolls back | [src/qrtunnel/history.py:35–59](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L35-L59) |
| retry-migration | Reopen version zero | [src/qrtunnel/history.py:24–42](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L24-L42) |
