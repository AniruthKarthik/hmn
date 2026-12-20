# Checksum cache and concurrent reads source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| handler | HTTP completion — Seeds or requests digest | [src/qrtunnel/server.py:672–680](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L672-L680), [src/qrtunnel/server.py:1405–1419](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1405-L1419) |
| cache | Checksum cache — Path and descriptor identity | [src/qrtunnel/utils.py:53–119](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L53-L119) |
| source | Open file descriptor — Read chunks, compare identity | [src/qrtunnel/utils.py:77–105](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L77-L105) |
| message-1 | handler → cache. Store digest from upload or staging | [src/qrtunnel/server.py:672–676](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L672-L676), [src/qrtunnel/server.py:1151–1154](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1151-L1154), [src/qrtunnel/utils.py:66–74](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L66-L74) |
| message-2 | handler → cache. Request digest after send completes | [src/qrtunnel/server.py:1405–1417](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L1405-L1417) |
| message-3 | cache → handler. Hit: return stored value | [src/qrtunnel/utils.py:84–91](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L84-L91) |
| message-4 | cache → source. Miss: one Future owner hashes file | [src/qrtunnel/utils.py:92–105](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L92-L105) |
| message-5 | source → cache. Descriptor stays unchanged | [src/qrtunnel/utils.py:103–110](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L103-L110) |
| message-6 | cache → handler. Return digest or shared failure | [src/qrtunnel/utils.py:106–119](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L106-L119) |
