# Dashboard staging and file leases source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| candidate | Private candidate — PID owner and payload directory | [src/qrtunnel/server.py:1130–1150](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1130-L1150) |
| shared | Registered share — Recipient requests lease staged files | [src/qrtunnel/server.py:929–948](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L929-L948), [src/qrtunnel/sync.py:277–302](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L277-L302) |
| retired | Retired stage — Keep while readers hold leases | [src/qrtunnel/sync.py:304–338](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L304-L338) |
| reaped | Removed — Cleanup checks staging containment | [src/qrtunnel/sync.py:304–315](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L304-L315) |
| rejected | Unpublished stage — Removed on handler failure | [src/qrtunnel/server.py:1166–1181](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1166-L1181) |
| candidate-shared | Publish | [src/qrtunnel/server.py:879–887](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L879-L887), [src/qrtunnel/server.py:932–948](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L932-L948), [src/qrtunnel/server.py:1155–1165](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1155-L1165) |
| shared-retired | Replace / close | [src/qrtunnel/sync.py:317–338](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L317-L338), [src/qrtunnel/sync.py:510–521](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L510-L521) |
| retired-reaped | No leases | [src/qrtunnel/sync.py:284–315](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L284-L315) |
| candidate-rejected | Preparation fails | [src/qrtunnel/server.py:1166–1181](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1166-L1181) |
