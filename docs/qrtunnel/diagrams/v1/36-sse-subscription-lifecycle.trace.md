# Server-sent event subscription lifecycle source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| request | Stream requested — Listener-specific authorization | [src/qrtunnel/server.py:530–552](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L530-L552) |
| active | Subscribed — Bounded queue and initial snapshot | [src/qrtunnel/server.py:1036–1051](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1036-L1051), [src/qrtunnel/sync.py:554–561](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L554-L561) |
| closed | Close sent — Session end signals the client | [src/qrtunnel/server.py:1052–1069](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1052-L1069), [src/qrtunnel/sync.py:510–521](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L510-L521) |
| unsub | Unsubscribed — Always remove queue on exit | [src/qrtunnel/server.py:1070–1074](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1070-L1074), [src/qrtunnel/sync.py:563–566](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L563-L566) |
| request-active | Authorize and admit | [src/qrtunnel/server.py:530–552](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L530-L552), [src/qrtunnel/server.py:466–479](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L466-L479) |
| active-closed | Session closes | [src/qrtunnel/server.py:1052–1069](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1052-L1069) |
| closed-unsub | Exit handler | [src/qrtunnel/server.py:1070–1074](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1070-L1074) |
| active-unsub | Disconnect or revoked cookie | [src/qrtunnel/server.py:1052–1074](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1052-L1074) |
