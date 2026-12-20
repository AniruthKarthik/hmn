# Terminal picker state machine source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| main | Main menu — Send, receive or exit | [src/qrtunnel/tui.py:375–395](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L375-L395) |
| files | File picker — Send-only selection | [src/qrtunnel/tui.py:397–471](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L397-L471) |
| mode | Connection mode — LAN or public backend | [src/qrtunnel/tui.py:473–486](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L473-L486) |
| port | Port selection — Random or validated input | [src/qrtunnel/tui.py:488–523](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L488-L523) |
| confirm | Confirmation — Review transfer settings | [src/qrtunnel/tui.py:525–539](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L525-L539) |
| launch | Return launch inputs — CLI launches transfer | [src/qrtunnel/tui.py:545–553](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L545-L553), [src/qrtunnel/app.py:506–529](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/app.py#L506-L529) |
| quit | Quit picker — Return no selection | [src/qrtunnel/tui.py:364–395](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L364-L395), [src/qrtunnel/app.py:510–513](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/app.py#L510-L513) |
| main-files | Choose send | [src/qrtunnel/tui.py:381–388](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L381-L388) |
| main-mode | Choose receive | [src/qrtunnel/tui.py:389–393](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L389-L393) |
| files-mode | Selected files | [src/qrtunnel/tui.py:467–471](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L467-L471) |
| mode-port | Confirm mode | [src/qrtunnel/tui.py:482–486](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L482-L486) |
| port-confirm | Accept port | [src/qrtunnel/tui.py:488–523](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L488-L523) |
| confirm-launch | Press Enter | [src/qrtunnel/tui.py:525–553](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L525-L553) |
| main-quit | Exit or quit key | [src/qrtunnel/tui.py:364–395](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/tui.py#L364-L395) |
