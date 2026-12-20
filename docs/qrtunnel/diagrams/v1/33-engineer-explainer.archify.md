# QRTunnel for a new engineer {#engineer-explainer}

QRTunnel lets a host send or receive files in a browser. The host controls the session on a loopback listener. A separate recipient listener checks a PIN-derived credential and streams file bytes over LAN HTTP or an optional public relay.[](source:startup)[](source:routes)[](source:providers)

- The active session owns recipient credentials, selected paths, and progress.[](source:session)
- SQLite stores transfer records. The files themselves stay on the host filesystem until sent or received.[](source:history)[](source:multipart)

@answer scope="QRTunnel 3.9.0"
@meta locale=en repo_url=https://github.com/AniruthKarthik/qrtunnel repo_revision=072420c4c399c3ad0e26188a3e33d72baf30e349
@source startup title="Listener startup" path=src/qrtunnel/app.py lines=83:95
@source bootstrap title="Dashboard startup" path=src/qrtunnel/app.py lines=473:496
@source routes title="Route and listener dispatch" path=src/qrtunnel/server.py lines=512:613
@source providers title="Provider selection and fallback" path=src/qrtunnel/tunnels.py lines=529:589
@source session title="Session share and credentials" path=src/qrtunnel/sync.py lines=370:437
@source admission title="Credential recheck and share lease" path=src/qrtunnel/server.py lines=481:510
@source multipart title="Multipart validation and publication" path=src/qrtunnel/uploads.py lines=114:177
@source history title="SQLite schema and migration" path=src/qrtunnel/history.py lines=38:75
@source rebind title="Listener reconfiguration" path=src/qrtunnel/server.py lines=879:996
@source download title="Download completion" path=src/qrtunnel/server.py lines=1337:1431
@source zip title="ZIP response and history" path=src/qrtunnel/server.py lines=1233:1278
@source auth title="PIN and token limits" path=src/qrtunnel/auth.py lines=11:72
@source peer title="Socket peer attribution" path=src/qrtunnel/server.py lines=393:409

## How does a share reach a browser? {#walkthrough}

@sequence id=exchange title="Recipient login and transfer"
| actor browser | Recipient | frontend |
| actor handler | Recipient HTTP | backend |
| actor auth | PIN gate | security |
| browser | handler | POST /login | emphasis |
| handler | auth | Check PIN and peer | security |
| auth | handler | Status and token | return |
| handler | browser | 303 and cookie | return |
| browser | handler | Authenticated transfer | emphasis |
| handler | browser | Bytes or upload receipt | return |

The host starts the listener, chooses send or receive, and shares the URL or QR. A successful PIN submission returns a scoped cookie. The transfer handler checks again before taking a share snapshot.[](source:bootstrap)[](source:routes)[](source:auth)[](source:admission)

## Five things to know {#essentials}

1. The dashboard and recipient use different sockets and credentials. Dashboard writes also require the exact host Origin.[](source:startup)[](source:routes)
2. Public modes pick a provider and may fall back to LAN. Direct LAN requests use HTTP.[](source:providers)
3. The session owns the active configuration. Replacing or closing a share invalidates recipient tokens.[](source:session)[](source:auth)
4. Uploads publish after the complete multipart form validates. Downloads record completion after successful writes and file identity checks.[](source:multipart)[](source:download)
5. SQLite holds bounded local history. ZIP records have no SHA-256 digest.[](source:history)[](source:zip)

## Where can changes break behavior? {#risks}

| Area | Why it matters |
| --- | --- |
| Listener changes | Rebinding coordinates a candidate listener, optional tunnel, revision check and retirement.[](source:rebind) |
| Transfer completion | Bytes may already be on the wire when a file changes. Late errors close the response.[](source:download)[](source:zip) |
| Public login capacity | Login limits use the TCP peer. If a relay presents one shared peer, recipients can share its attempt budget.[](source:peer)[](source:auth) |
| Upload publication | POSIX publication requires hard links. Rollback is best effort when publication fails mid-batch.[](source:multipart) |

Source revision `072420c4c399c3ad0e26188a3e33d72baf30e349`.
