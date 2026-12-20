# Staging maintenance and history migration source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| startup | Startup / clean — Run staging sweep | [src/qrtunnel/app.py:450–467](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/app.py#L450-L467) |
| inspect | Check stage ownership — Skip live owners and symlinks | [src/qrtunnel/sync.py:90–109](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L90-L109) |
| clean | Reclaim or skip — Count confirmed deletion | [src/qrtunnel/sync.py:110–126](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L110-L126) |
| open | History access — Read or write store | [src/qrtunnel/history.py:77–102](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L77-L102) |
| version | Read version — SQLite PRAGMA user_version | [src/qrtunnel/history.py:24–42](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L24-L42) |
| migrate | Migrate version 0 — Create table and import JSON | [src/qrtunnel/history.py:38–75](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L38-L75) |
| query | Execute operation — Page, clear or record | [src/qrtunnel/history.py:77–102](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L77-L102) |
| startup-inspect | Inspect stages | [src/qrtunnel/app.py:450–467](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/app.py#L450-L467), [src/qrtunnel/sync.py:90–109](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L90-L109) |
| inspect-clean | Safe to remove | [src/qrtunnel/sync.py:98–126](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L98-L126) |
| open-version | Open SQLite | [src/qrtunnel/history.py:24–36](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L24-L36) |
| version-migrate | Version missing | [src/qrtunnel/history.py:30–59](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L30-L59) |
| version-query | Already initialized | [src/qrtunnel/history.py:30–42](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L30-L42), [src/qrtunnel/history.py:77–102](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L77-L102) |
| migrate-query | Commit schema v1 | [src/qrtunnel/history.py:38–59](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L38-L59), [src/qrtunnel/history.py:77–102](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L77-L102) |
