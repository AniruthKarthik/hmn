# Recipient download and resume source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| browser | Recipient browser — Indexed link or Range | [src/qrtunnel/ui/download.py:13–39](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/download.py#L13-L39), [src/qrtunnel/server.py:1342–1365](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1342-L1365) |
| http | Recipient handler — Auth, snapshot and file lookup | [src/qrtunnel/server.py:481–510](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L481-L510), [src/qrtunnel/server.py:1309–1368](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1309-L1368) |
| io | Download I/O — Descriptor and byte coverage | [src/qrtunnel/downloads.py:20–126](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L20-L126) |
| history | History store — Completed send record | [src/qrtunnel/history.py:95–102](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/history.py#L95-L102) |
| message-1 | browser → http. GET /download/... with cookie | [src/qrtunnel/server.py:553–566](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L553-L566) |
| message-2 | http → io. After auth and lease: open and parse range | [src/qrtunnel/server.py:481–510](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L481-L510), [src/qrtunnel/server.py:1337–1345](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1337-L1345) |
| message-3 | http → browser. 200 or 206, or 416 for bad span | [src/qrtunnel/server.py:1346–1368](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1346-L1368) |
| message-4 | http → io. Write exact span, then recheck | [src/qrtunnel/server.py:1370–1392](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1370-L1392), [src/qrtunnel/downloads.py:58–90](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L58-L90) |
| message-5 | io → browser. Response bytes | [src/qrtunnel/downloads.py:58–90](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L58-L90) |
| message-6 | http → io. Merge successful range coverage | [src/qrtunnel/server.py:1394–1403](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1394-L1403), [src/qrtunnel/downloads.py:102–126](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/downloads.py#L102-L126) |
| message-7 | http → history. On completion: record send | [src/qrtunnel/server.py:1405–1419](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1405-L1419) |
