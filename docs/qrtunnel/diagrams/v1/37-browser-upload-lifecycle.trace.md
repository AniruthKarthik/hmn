# Recipient upload UI lifecycle source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| selected | Files selected — Button enabled | [src/qrtunnel/ui/upload.py:325–355](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/upload.py#L325-L355) |
| sending | Uploading — Progress and submit disabled | [src/qrtunnel/ui/upload.py:376–409](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/upload.py#L376-L409) |
| receipt | Receipt rendered — HTTP 200 replaces the page | [src/qrtunnel/ui/upload.py:420–425](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/upload.py#L420-L425) |
| retry | Retry available — Request failed or aborted | [src/qrtunnel/ui/upload.py:411–432](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/upload.py#L411-L432) |
| selected-sending | Submit files | [src/qrtunnel/ui/upload.py:376–392](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/upload.py#L376-L392) |
| sending-receipt | HTTP 200 | [src/qrtunnel/ui/upload.py:420–425](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/upload.py#L420-L425) |
| sending-retry | Failure or abort | [src/qrtunnel/ui/upload.py:411–432](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/upload.py#L411-L432) |
| retry-sending | User resubmits | [src/qrtunnel/ui/upload.py:376–392](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/upload.py#L376-L392), [src/qrtunnel/ui/upload.py:411–417](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/upload.py#L411-L417) |
