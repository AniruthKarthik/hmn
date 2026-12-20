# Local settings update lifecycle source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| locked | Lock acquired — OS-specific file lock | [src/qrtunnel/settings.py:30–48](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L30-L48) |
| prepared | Temporary JSON ready — Write, flush and fsync | [src/qrtunnel/settings.py:50–62](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L50-L62) |
| published | Settings replaced — Atomic path replacement | [src/qrtunnel/settings.py:63–76](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L63-L76) |
| failed | Temporary file cleaned — Remove spare file on exit | [src/qrtunnel/settings.py:64–66](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L64-L66) |
| locked-prepared | Serialize new settings | [src/qrtunnel/settings.py:50–62](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L50-L62), [src/qrtunnel/settings.py:68–76](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L68-L76) |
| prepared-published | Replace config | [src/qrtunnel/settings.py:63–70](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L63-L70) |
| prepared-failed | Replace fails | [src/qrtunnel/settings.py:63–66](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L63-L66) |
