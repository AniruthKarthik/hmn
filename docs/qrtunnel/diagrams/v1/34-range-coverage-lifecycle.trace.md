# Resumed download coverage source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| new | No tracked span — Identity includes cookie and ETag | [src/qrtunnel/server.py:1394–1399](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1394-L1399), [src/qrtunnel/downloads.py:96–110](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L96-L110) |
| partial | Partial coverage — Merge unique completed spans | [src/qrtunnel/downloads.py:102–117](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L102-L117) |
| complete | Full coverage — First complete coverage logged | [src/qrtunnel/downloads.py:118–126](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L118-L126), [src/qrtunnel/server.py:1397–1417](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1397-L1417) |
| evicted | Coverage evicted — Age and capacity limits | [src/qrtunnel/downloads.py:102–123](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L102-L123) |
| new-partial | Record written range | [src/qrtunnel/server.py:1382–1399](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1382-L1399), [src/qrtunnel/downloads.py:102–117](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L102-L117) |
| partial-complete | All bytes covered | [src/qrtunnel/downloads.py:118–126](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L118-L126), [src/qrtunnel/server.py:1397–1417](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1397-L1417) |
| new-complete | One span covers file | [src/qrtunnel/downloads.py:110–126](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L110-L126), [src/qrtunnel/server.py:1397–1417](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1397-L1417) |
| partial-evicted | Age or capacity | [src/qrtunnel/downloads.py:102–123](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L102-L123) |
| complete-evicted | Age or capacity | [src/qrtunnel/downloads.py:102–123](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L102-L123) |
