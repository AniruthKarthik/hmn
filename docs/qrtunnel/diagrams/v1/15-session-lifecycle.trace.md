# Session and share lifecycle source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| idle | Idle — Listeners may already be bound | [src/qrtunnel/sync.py:370–404](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L370-L404), [src/qrtunnel/app.py:473–496](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/app.py#L473-L496) |
| active | Active share — Waiting for recipient work | [src/qrtunnel/sync.py:406–437](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L406-L437) |
| closed | Stopped — Auth revoked and close broadcast | [src/qrtunnel/sync.py:504–524](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L504-L524) |
| disposed | Resources released — Managed session cleanup | [src/qrtunnel/app.py:46–59](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/app.py#L46-L59), [src/qrtunnel/sync.py:340–368](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L340-L368) |
| idle-active | Publish share | [src/qrtunnel/sync.py:406–437](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L406-L437) |
| active-closed | Stop or watchdog expiry | [src/qrtunnel/sync.py:504–521](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L504-L521), [src/qrtunnel/sync.py:584–603](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L584-L603) |
| idle-closed | Terminal stop / expiry | [src/qrtunnel/app.py:62–80](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/app.py#L62-L80), [src/qrtunnel/sync.py:504–521](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L504-L521) |
| closed-disposed | Stop listeners and tunnel | [src/qrtunnel/sync.py:340–368](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L340-L368) |
