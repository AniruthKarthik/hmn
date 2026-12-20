# Transfer activity lifecycle source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| admitted | Work registered — Unique activity ID | [src/qrtunnel/sync.py:439–450](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L439-L450), [src/qrtunnel/server.py:481–489](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L481-L489) |
| streaming | Transferring — Published progress sample | [src/qrtunnel/sync.py:459–490](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L459-L490) |
| done | Completed — Final progress after verified I/O | [src/qrtunnel/server.py:1391–1419](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1391-L1419), [src/qrtunnel/server.py:1255–1278](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1255-L1278), [src/qrtunnel/server.py:672–687](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L672-L687) |
| ended | Ended — Request exits without completion | [src/qrtunnel/sync.py:446–457](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L446-L457) |
| admitted-streaming | First progress sample | [src/qrtunnel/sync.py:459–490](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L459-L490) |
| streaming-done | Final successful sample | [src/qrtunnel/sync.py:470–490](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L470-L490), [src/qrtunnel/server.py:1391–1419](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1391-L1419) |
| admitted-done | No intermediate sample | [src/qrtunnel/server.py:295–310](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L295-L310), [src/qrtunnel/server.py:1405–1417](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1405-L1417) |
| streaming-ended | Leave with active sample | [src/qrtunnel/sync.py:446–457](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/sync.py#L446-L457) |
