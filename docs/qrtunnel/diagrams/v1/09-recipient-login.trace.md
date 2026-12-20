# Recipient PIN authentication source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| browser | Recipient browser — Login form | [src/qrtunnel/ui/login.py:149–164](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/login.py#L149-L164) |
| http | Recipient handler — Body framing and cookie | [src/qrtunnel/server.py:318–369](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L318-L369) |
| auth | RecipientAuth — Rate limits and token lifetime | [src/qrtunnel/auth.py:22–72](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/auth.py#L22-L72) |
| Context: initial request | browser → http. GET / without cookie | [src/qrtunnel/server.py:553–559](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L553-L559) |
| Context: rendered form | http → browser. 200 PIN form | [src/qrtunnel/server.py:375–390](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L375-L390) |
| message-3 | browser → http. POST /login with PIN | [src/qrtunnel/ui/login.py:157–161](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/ui/login.py#L157-L161) |
| message-4 | http → auth. Check PIN and socket peer | [src/qrtunnel/server.py:331–350](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L331-L350), [src/qrtunnel/server.py:393–395](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L393-L395) |
| message-5 | auth → http. 303 or 403 / 429 / 503 | [src/qrtunnel/auth.py:35–66](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/auth.py#L35-L66) |
| message-6 | http → browser. On success: cookie and redirect | [src/qrtunnel/server.py:353–369](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L353-L369) |
| message-7 | browser → http. GET / with cookie | [src/qrtunnel/server.py:318–329](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L318-L329), [src/qrtunnel/server.py:553–568](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L553-L568) |
| message-8 | http → auth. Check token expiry | [src/qrtunnel/server.py:327–329](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L327-L329), [src/qrtunnel/auth.py:68–72](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/auth.py#L68-L72) |
