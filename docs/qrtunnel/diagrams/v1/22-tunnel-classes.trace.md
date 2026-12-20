# Provider and subprocess types source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| manager | TunnelManager — Selects a backend | [src/qrtunnel/tunnels.py:503–596](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L503-L596) |
| result | TunnelResult — Effective provider outcome | [src/qrtunnel/tunnels.py:486–491](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L486-L491) |
| ngrok | NgrokTunnel — API-backed provider | [src/qrtunnel/tunnels.py:146–226](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L146-L226) |
| sub | SubprocessTunnel — Child-attempt ownership | [src/qrtunnel/tunnels.py:331–368](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L331-L368) |
| ssh | SSHTunnel — OpenSSH adapter | [src/qrtunnel/tunnels.py:371–431](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L371-L431) |
| cloud | CloudflareTunnel — cloudflared adapter | [src/qrtunnel/tunnels.py:434–483](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L434-L483) |
| attempt | ProcessAttempt — Child output and shutdown | [src/qrtunnel/tunnels.py:236–328](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L236-L328) |
| manager-result | Publishes result | [src/qrtunnel/tunnels.py:526–537](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L526-L537), [src/qrtunnel/tunnels.py:569–589](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L569-L589) |
| manager-ngrok | Constructs adapter | [src/qrtunnel/tunnels.py:539–557](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L539-L557) |
| manager-sub | Starts SSH / Cloudflare | [src/qrtunnel/tunnels.py:539–560](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L539-L560) |
| ssh-sub | Extends subprocess base | [src/qrtunnel/tunnels.py:371–377](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L371-L377) |
| cloud-sub | Extends subprocess base | [src/qrtunnel/tunnels.py:434–442](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L434-L442) |
| sub-attempt | Owns child attempt | [src/qrtunnel/tunnels.py:341–368](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L341-L368) |
