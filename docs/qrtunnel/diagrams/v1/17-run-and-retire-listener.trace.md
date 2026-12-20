# Recipient listener replacement source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| candidate | Candidate bound — Starts rejecting transfers | [src/qrtunnel/server.py:904–915](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L904-L915) |
| serving | Serving — Published under transition lock | [src/qrtunnel/server.py:936–969](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L936-L969) |
| draining | Draining — Idle clients aborted | [src/qrtunnel/sync.py:253–275](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L253-L275) |
| released | Retired — Removed after final transfer | [src/qrtunnel/sync.py:269–275](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L269-L275), [src/qrtunnel/server.py:128–153](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L128-L153) |
| aborted | Discarded candidate — Preparation failed | [src/qrtunnel/server.py:970–978](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L970-L978) |
| candidate-serving | Commit listener | [src/qrtunnel/server.py:936–969](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L936-L969) |
| serving-draining | Switch port | [src/qrtunnel/server.py:963–994](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L963-L994), [src/qrtunnel/sync.py:253–275](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L253-L275) |
| draining-released | Last request exits | [src/qrtunnel/server.py:128–153](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L128-L153), [src/qrtunnel/sync.py:269–275](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L269-L275) |
| candidate-aborted | Abort setup | [src/qrtunnel/server.py:970–978](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L970-L978) |
