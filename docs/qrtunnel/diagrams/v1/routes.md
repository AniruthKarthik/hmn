# HTTP dispatch at the pinned revision

The dashboard and recipient listeners share the same handler class. Presence of an admin origin selects the host router. Retiring listeners reject new requests with 503. The host router verifies the loopback TCP peer and exact Host. Its API GETs require the admin cookie, and every admin POST also requires the exact Origin. [Host checks](../../src/qrtunnel/server.py#L445-L464) · [GET dispatch](../../src/qrtunnel/server.py#L512-L570) · [POST dispatch](../../src/qrtunnel/server.py#L572-L613)

| Listener | Method and path | Behavior |
| --- | --- | --- |
| Host | GET `/`, `/index.html`, `/sender`, `/sender/`, `/sender.html` | Render host dashboard. Root aliases choose Receive in upload mode. The response seeds the admin cookie. [Dispatch](../../src/qrtunnel/server.py#L517-L526) · [Cookie](../../src/qrtunnel/server.py#L742-L754) |
| Host | GET `/receive`, `/receive/`, `/receive.html` | Render dashboard with Receive selected. [Dispatch](../../src/qrtunnel/server.py#L527-L529) |
| Host | GET `/api/sender/state` | Read session state. [Handler](../../src/qrtunnel/server.py#L1023-L1031) |
| Host | GET `/api/sender/events` | Stream SSE with full initial state and host events. [Handler](../../src/qrtunnel/server.py#L1033-L1074) |
| Host | GET `/api/history` | Page SQLite records with optional `before` and `limit`. [Handler](../../src/qrtunnel/server.py#L756-L768) |
| Host | POST `/api/sender/share` | Stage multipart files, validate the captured revision, and publish the share. [Handler](../../src/qrtunnel/server.py#L1130-L1181) |
| Host | POST `/api/sender/port` | Parse settings and rebind the recipient port. [Handler](../../src/qrtunnel/server.py#L1105-L1128) |
| Host | POST `/api/receiver/mode` | Select receive mode and port. [Handler](../../src/qrtunnel/server.py#L998-L1021) |
| Host | POST `/api/sender/heartbeat` | Record dashboard activity and return 204. [Handler](../../src/qrtunnel/server.py#L1076-L1079) |
| Host | POST `/api/sender/close`, `/api/sender/stop` | Return 204 then request session shutdown. [Handler](../../src/qrtunnel/server.py#L1081-L1090) |
| Host | POST `/api/history/clear` | Delete SQLite transfer rows. [Handler](../../src/qrtunnel/server.py#L770-L775) |
| Recipient | GET `/`, `/index.html` | Render login without a cookie, or render the selected upload/download portal with authorization. [Dispatch](../../src/qrtunnel/server.py#L553-L568) |
| Recipient | GET `/download/…` | Send-mode branch. Identify an authorized selected path, directory ZIP, `all.zip` or `selected.zip`. [Dispatch](../../src/qrtunnel/server.py#L553-L568) · [Path resolution](../../src/qrtunnel/server.py#L1280-L1334) |
| Recipient | GET `/ping` | Return a small GIF with wildcard origin header. [Handler](../../src/qrtunnel/server.py#L615-L624) |
| Recipient | GET `/api/session/status` | Return public closed status. [Handler](../../src/qrtunnel/server.py#L1092-L1100) |
| Recipient | GET `/api/receiver/events` | Require cookie, then stream limited status/progress SSE. [Dispatch](../../src/qrtunnel/server.py#L548-L552) · [Stream filter](../../src/qrtunnel/server.py#L1036-L1069) |
| Recipient | POST `/login` | Accept URL-encoded PIN and return cookie on 303. [Handler](../../src/qrtunnel/server.py#L331-L369) |
| Recipient | POST `/upload` | Require cookie and receive mode. Stream multipart, publish and return receipt. [Dispatch](../../src/qrtunnel/server.py#L604-L613) · [Handler](../../src/qrtunnel/server.py#L647-L694) |
| Both | OPTIONS | Return 405. [Handler](../../src/qrtunnel/server.py#L572-L573) |

The receiver browser uses 3-second status polling, skips polling while uploading, and shows its closed overlay after receiving close status or ten consecutive failures. The host sends heartbeat requests every 1.5 seconds. The watchdog tests for timeout every 0.5 seconds and closes after more than 60 seconds of inactivity once a browser has connected and no active work remains. [Recipient script](../../src/qrtunnel/ui/session.py#L42-L80) · [Dashboard heartbeat](../../src/qrtunnel/ui/assets/dashboard.js#L535-L537) · [Watchdog](../../src/qrtunnel/sync.py#L164-L165) · [Watchdog code](../../src/qrtunnel/sync.py#L584-L603)
