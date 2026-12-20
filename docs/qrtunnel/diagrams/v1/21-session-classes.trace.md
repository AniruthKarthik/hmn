# Session types and owned state source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| session | SenderSync — Session owner | [src/qrtunnel/sync.py:164–236](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L164-L236), [src/qrtunnel/sync.py:370–437](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L370-L437), [src/qrtunnel/sync.py:554–582](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L554-L582) |
| config | TransferConfig — Immutable share snapshot | [src/qrtunnel/sync.py:155–161](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L155-L161) |
| auth | RecipientAuth — Recipient credentials | [src/qrtunnel/auth.py:11–72](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/auth.py#L11-L72) |
| ranges | ActiveTransferTracker — Successful byte coverage | [src/qrtunnel/downloads.py:93–126](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L93-L126) |
| events | EventQueue — Coalescing SSE queue | [src/qrtunnel/sync.py:129–152](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L129-L152), [src/qrtunnel/sync.py:554–561](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L554-L561) |
| history | HistoryStore — Local SQLite access | [src/qrtunnel/history.py:17–59](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L17-L59), [src/qrtunnel/history.py:77–102](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L77-L102) |
| session-config | Owns snapshot | [src/qrtunnel/sync.py:169–175](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L169-L175), [src/qrtunnel/sync.py:421–426](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L421-L426) |
| session-auth | Owns credentials | [src/qrtunnel/sync.py:181–184](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L181-L184) |
| session-ranges | Owns tracker | [src/qrtunnel/sync.py:183–184](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L183-L184), [src/qrtunnel/sync.py:370–375](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L370-L375) |
| session-events | Creates subscriptions | [src/qrtunnel/sync.py:554–565](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L554-L565) |
| session-history | Constructs store | [src/qrtunnel/sync.py:230–236](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L230-L236) |
