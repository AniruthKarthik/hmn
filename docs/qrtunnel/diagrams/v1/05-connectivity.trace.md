# LAN and optional public connectivity source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| app | App / dashboard — Launch selected mode | [src/qrtunnel/app.py:181–243](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/app.py#L181-L243), [src/qrtunnel/server.py:825–877](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L825-L877) |
| manager | TunnelManager — Provider order and fallback | [src/qrtunnel/tunnels.py:503–596](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L503-L596) |
| lan | LAN discovery — Interfaces, UDP, hostname | [src/qrtunnel/utils.py:181–273](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/utils.py#L181-L273) |
| cloud | Cloudflare — cloudflared quick tunnel | [src/qrtunnel/tunnels.py:434–483](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L434-L483) |
| ssh | SSH providers — localhost.run then Pinggy | [src/qrtunnel/tunnels.py:371–431](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L371-L431) |
| ngrok | Ngrok — HTTPS agent connection | [src/qrtunnel/tunnels.py:146–226](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L146-L226) |
| settings | Ngrok settings — Environment or private JSON | [src/qrtunnel/tunnels.py:96–116](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L96-L116), [src/qrtunnel/settings.py:78–80](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L78-L80) |
| app-manager | Select backend | [src/qrtunnel/app.py:181–211](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/app.py#L181-L211), [src/qrtunnel/server.py:825–877](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L825-L877) |
| manager-lan | Find local address | [src/qrtunnel/tunnels.py:529–537](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L529-L537) |
| manager-cloud | Try cloudflared | [src/qrtunnel/tunnels.py:539–579](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L539-L579) |
| manager-ssh | Try SSH fallback | [src/qrtunnel/tunnels.py:539–579](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L539-L579) |
| manager-ngrok | Try ngrok | [src/qrtunnel/tunnels.py:539–579](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L539-L579) |
| ngrok-settings | Load authtoken | [src/qrtunnel/tunnels.py:112–116](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L112-L116), [src/qrtunnel/tunnels.py:157–180](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tunnels.py#L157-L180) |
