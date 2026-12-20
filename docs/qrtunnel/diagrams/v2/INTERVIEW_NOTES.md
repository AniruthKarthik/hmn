# QRTunnel interview notes

The arrow legends use the same order as the typed source. A sequence is read top to bottom. In state diagrams, labels describe logical phases unless an actual code status is named.

## QRTunnel architecture

**What it answers.** Where do host control, transfer traffic and storage belong?

[Diagram](architecture.html) · [Whiteboard version](block-simple.html)

**Arrow legend**

- **CLI / TUI → Session context** — starts session.
- **Host dashboard → Admin listener** — HTTP + cookie.
- **Admin listener → Session context** — configure share.
- **Session context → Recipient listener** — share state.
- **Recipient browser → Recipient listener** — direct LAN HTTP.
- **Recipient browser → Optional public relay** — HTTPS if public.
- **Optional public relay → Recipient listener** — via host client.
- **Recipient listener → Recipient PIN gate** — check cookie.
- **Recipient listener → Transfer engine** — admit I/O.
- **Transfer engine → Host files** — read or write.
- **Transfer engine → SQLite history** — completion row.

**Node evidence**

- **CLI / TUI** — Chooses command, port, paths and connectivity. [`pyproject.toml:42–46`](../../pyproject.toml#L42), [`src/qrtunnel/app.py:469–512`](../../src/qrtunnel/app.py#L469).
- **Host dashboard** — Send, Receive, History and Stop on the host. [`src/qrtunnel/ui/assets/dashboard.js:252–278`](../../src/qrtunnel/ui/assets/dashboard.js#L252), [`src/qrtunnel/ui/assets/dashboard.js:534–558`](../../src/qrtunnel/ui/assets/dashboard.js#L534), [`src/qrtunnel/ui/assets/dashboard.js:651–683`](../../src/qrtunnel/ui/assets/dashboard.js#L651).
- **Admin listener** — Serves the dashboard and enforces the host boundary. [`src/qrtunnel/app.py:83–95`](../../src/qrtunnel/app.py#L83), [`src/qrtunnel/server.py:517–541`](../../src/qrtunnel/server.py#L517), [`src/qrtunnel/server.py:575–602`](../../src/qrtunnel/server.py#L575).
- **Session context** — Owns share configuration, credentials and lifecycle. [`src/qrtunnel/sync.py:156–195`](../../src/qrtunnel/sync.py#L156), [`src/qrtunnel/sync.py:406–437`](../../src/qrtunnel/sync.py#L406), [`src/qrtunnel/server.py:879–920`](../../src/qrtunnel/server.py#L879).
- **Recipient browser** — Uses a share URL and PIN to download or upload. [`src/qrtunnel/ui/download.py:13–35`](../../src/qrtunnel/ui/download.py#L13), [`src/qrtunnel/ui/upload.py:386–408`](../../src/qrtunnel/ui/upload.py#L386), [`src/qrtunnel/server.py:331–368`](../../src/qrtunnel/server.py#L331).
- **Optional public relay** — Publishes an HTTPS URL when public mode succeeds. [`src/qrtunnel/tunnels.py:408–431`](../../src/qrtunnel/tunnels.py#L408), [`src/qrtunnel/tunnels.py:451–472`](../../src/qrtunnel/tunnels.py#L451), [`src/qrtunnel/tunnels.py:174–205`](../../src/qrtunnel/tunnels.py#L174).
- **Recipient listener** — Routes login and mode-specific transfers. [`src/qrtunnel/app.py:473–486`](../../src/qrtunnel/app.py#L473), [`src/qrtunnel/server.py:544–568`](../../src/qrtunnel/server.py#L544), [`src/qrtunnel/server.py:604–613`](../../src/qrtunnel/server.py#L604).
- **Recipient PIN gate** — Checks PIN, limits attempts, issues and validates tokens. [`src/qrtunnel/auth.py:11–72`](../../src/qrtunnel/auth.py#L11), [`src/qrtunnel/server.py:319–368`](../../src/qrtunnel/server.py#L319), [`src/qrtunnel/server.py:481–509`](../../src/qrtunnel/server.py#L481).
- **Transfer engine** — Streams attachments or parses and publishes uploads. [`src/qrtunnel/server.py:647–681`](../../src/qrtunnel/server.py#L647), [`src/qrtunnel/server.py:1233–1258`](../../src/qrtunnel/server.py#L1233), [`src/qrtunnel/server.py:1338–1392`](../../src/qrtunnel/server.py#L1338).
- **Host files** — Holds selected, staged and received files. [`src/qrtunnel/server.py:1142–1154`](../../src/qrtunnel/server.py#L1142), [`src/qrtunnel/server.py:1316–1339`](../../src/qrtunnel/server.py#L1316), [`src/qrtunnel/uploads.py:114–147`](../../src/qrtunnel/uploads.py#L114).
- **SQLite history** — Stores recent completed-transfer metadata. [`src/qrtunnel/history.py:13–48`](../../src/qrtunnel/history.py#L13), [`src/qrtunnel/history.py:77–102`](../../src/qrtunnel/history.py#L77), [`src/qrtunnel/server.py:756–781`](../../src/qrtunnel/server.py#L756).

**Likely follow-up questions**

- **Why two ports?** Only the host listener is bound to loopback and handles admin operations.
- **Where does the PIN token live?** RecipientAuth in the running SenderSync.
- **What is persistent?** Host files, bounded SQLite history and separate JSON settings.

**Hand-draw checklist.** Draw Host dashboard, then Admin listener, then Session context, then Recipient browser, then Recipient listener, then Transfer engine, then Host files. Add these labelled arrows in order: Host dashboard → Admin listener (loopback), Admin listener → Session context (control), Recipient browser → Recipient listener (share HTTP), Recipient listener → Session context (PIN + mode), Recipient listener → Transfer engine (admit I/O), Transfer engine → Host files (read or write).

## QRTunnel on a whiteboard

**What it answers.** What are the minimum boxes from host choice to transfer?

[Diagram](block-simple.html) · [Whiteboard version](block-simple.html)

**Arrow legend**

- **Host dashboard → Admin listener** — loopback.
- **Admin listener → Session context** — control.
- **Recipient browser → Recipient listener** — share HTTP.
- **Recipient listener → Session context** — PIN + mode.
- **Recipient listener → Transfer engine** — admit I/O.
- **Transfer engine → Host files** — read or write.

**Node evidence**

- **Host dashboard** — Send, Receive, History and Stop on the host. [`src/qrtunnel/ui/assets/dashboard.js:252–278`](../../src/qrtunnel/ui/assets/dashboard.js#L252), [`src/qrtunnel/ui/assets/dashboard.js:534–558`](../../src/qrtunnel/ui/assets/dashboard.js#L534), [`src/qrtunnel/ui/assets/dashboard.js:651–683`](../../src/qrtunnel/ui/assets/dashboard.js#L651).
- **Admin listener** — Serves the dashboard and enforces the host boundary. [`src/qrtunnel/app.py:83–95`](../../src/qrtunnel/app.py#L83), [`src/qrtunnel/server.py:517–541`](../../src/qrtunnel/server.py#L517), [`src/qrtunnel/server.py:575–602`](../../src/qrtunnel/server.py#L575).
- **Session context** — Owns share configuration, credentials and lifecycle. [`src/qrtunnel/sync.py:156–195`](../../src/qrtunnel/sync.py#L156), [`src/qrtunnel/sync.py:406–437`](../../src/qrtunnel/sync.py#L406), [`src/qrtunnel/server.py:879–920`](../../src/qrtunnel/server.py#L879).
- **Recipient browser** — Uses a share URL and PIN to download or upload. [`src/qrtunnel/ui/download.py:13–35`](../../src/qrtunnel/ui/download.py#L13), [`src/qrtunnel/ui/upload.py:386–408`](../../src/qrtunnel/ui/upload.py#L386), [`src/qrtunnel/server.py:331–368`](../../src/qrtunnel/server.py#L331).
- **Recipient listener** — Routes login and mode-specific transfers. [`src/qrtunnel/app.py:473–486`](../../src/qrtunnel/app.py#L473), [`src/qrtunnel/server.py:544–568`](../../src/qrtunnel/server.py#L544), [`src/qrtunnel/server.py:604–613`](../../src/qrtunnel/server.py#L604).
- **Transfer engine** — Streams attachments or parses and publishes uploads. [`src/qrtunnel/server.py:647–681`](../../src/qrtunnel/server.py#L647), [`src/qrtunnel/server.py:1233–1258`](../../src/qrtunnel/server.py#L1233), [`src/qrtunnel/server.py:1338–1392`](../../src/qrtunnel/server.py#L1338).
- **Host files** — Holds selected, staged and received files. [`src/qrtunnel/server.py:1142–1154`](../../src/qrtunnel/server.py#L1142), [`src/qrtunnel/server.py:1316–1339`](../../src/qrtunnel/server.py#L1316), [`src/qrtunnel/uploads.py:114–147`](../../src/qrtunnel/uploads.py#L114).

**Likely follow-up questions**

- **Which arrow crosses machines?** Recipient to recipient listener over LAN or the optional relay shown in the routing view.
- **Where is the download selected?** The recipient link indexes paths in the immutable share snapshot.
- **Can the phone reach the admin API?** The LAN path goes to a dedicated recipient listener, and the admin listener is loopback.

**Hand-draw checklist.** Draw Host dashboard, then Admin listener, then Session context, then Recipient browser, then Recipient listener, then Transfer engine, then Host files. Add these labelled arrows in order: Host dashboard → Admin listener (loopback), Admin listener → Session context (control), Recipient browser → Recipient listener (share HTTP), Recipient listener → Session context (PIN + mode), Recipient listener → Transfer engine (admit I/O), Transfer engine → Host files (read or write).

## Incoming file data flow

**What it answers.** What happens to an uploaded file from input to persistence and receipt?

[Diagram](dataflow.html) · [Whiteboard version](simple/dataflow.html)

**Arrow legend**

- **Multipart body → Upload parser** — gated multipart.
- **Upload parser → Temporary spool** — each file part.
- **Temporary spool → Publish files** — file + SHA-256.
- **Publish files → Receive directory** — file bytes.
- **Publish files → Upload receipt** — names + sizes.

**Node evidence**

- **Multipart body** — Recipient submits selected files in a multipart body. [`src/qrtunnel/ui/upload.py:386–408`](../../src/qrtunnel/ui/upload.py#L386).
- **Upload parser** — Reads bounded chunks and validates complete form. [`src/qrtunnel/server.py:604–613`](../../src/qrtunnel/server.py#L604), [`src/qrtunnel/uploads.py:150–177`](../../src/qrtunnel/uploads.py#L150).
- **Temporary spool** — Writes and hashes each part in a temporary directory. [`src/qrtunnel/uploads.py:18–79`](../../src/qrtunnel/uploads.py#L18).
- **Publish files** — Normalizes names and publishes with collision handling. [`src/qrtunnel/uploads.py:99–148`](../../src/qrtunnel/uploads.py#L99), [`src/qrtunnel/uploads.py:169–177`](../../src/qrtunnel/uploads.py#L169).
- **Receive directory** — Stores received files on the host. [`src/qrtunnel/app.py:404–419`](../../src/qrtunnel/app.py#L404), [`src/qrtunnel/server.py:659–681`](../../src/qrtunnel/server.py#L659).
- **Upload receipt** — Returns the committed file list to the recipient. [`src/qrtunnel/server.py:672–696`](../../src/qrtunnel/server.py#L672).

**Likely follow-up questions**

- **What crosses the trust boundary?** Multipart bytes and a recipient cookie on the recipient listener.
- **When do files become visible?** After the parser validates final boundary, length and closed part, then publish_files runs.
- **What if a name already exists?** It retries with a numbered suffix, preserving the existing name.

**Hand-draw checklist.** Draw Multipart body, then Upload parser, then Temporary spool, then Publish files, then Receive directory. Add these labelled arrows in order: Multipart body → Upload parser (multipart), Upload parser → Temporary spool (file parts), Temporary spool → Publish files (validated spool), Publish files → Receive directory (file bytes).

## One authenticated download

**What it answers.** What happens between scanning the shared address and getting a single file?

[Diagram](sequence-main.html) · [Whiteboard version](simple/sequence-main.html)

**Arrow legend**

- **Recipient browser → Recipient listener** — GET /.
- **Recipient listener → Recipient browser** — PIN form.
- **Recipient browser → Recipient listener** — POST /login.
- **Recipient listener → Recipient PIN gate** — login(peer, PIN).
- **Recipient PIN gate → Recipient listener** — token result.
- **Recipient listener → Recipient browser** — 303 + Set-Cookie.
- **Recipient browser → Recipient listener** — GET / with cookie.
- **Recipient listener → Recipient browser** — Download page.
- **Recipient browser → Recipient listener** — GET /download/{id}/{name}.
- **Recipient listener → Recipient PIN gate** — authorizes(cookie).
- **Recipient listener → Selected file** — Open file descriptor.
- **Selected file → Recipient listener** — Version + bytes.
- **Recipient listener → Recipient browser** — HTTP 200 + file.
- **Recipient listener → SQLite history** — Record after verified write.

**Node evidence**

- **Recipient browser** — Uses a share URL and PIN to download or upload. [`src/qrtunnel/ui/download.py:13–35`](../../src/qrtunnel/ui/download.py#L13), [`src/qrtunnel/ui/upload.py:386–408`](../../src/qrtunnel/ui/upload.py#L386), [`src/qrtunnel/server.py:331–368`](../../src/qrtunnel/server.py#L331).
- **Recipient listener** — Routes login and mode-specific transfers. [`src/qrtunnel/app.py:473–486`](../../src/qrtunnel/app.py#L473), [`src/qrtunnel/server.py:544–568`](../../src/qrtunnel/server.py#L544), [`src/qrtunnel/server.py:604–613`](../../src/qrtunnel/server.py#L604).
- **Recipient PIN gate** — Checks PIN, limits attempts, issues and validates tokens. [`src/qrtunnel/auth.py:11–72`](../../src/qrtunnel/auth.py#L11), [`src/qrtunnel/server.py:319–368`](../../src/qrtunnel/server.py#L319), [`src/qrtunnel/server.py:481–509`](../../src/qrtunnel/server.py#L481).
- **Selected file** — Resolves a selected path and opens a regular descriptor. [`src/qrtunnel/server.py:1316–1345`](../../src/qrtunnel/server.py#L1316), [`src/qrtunnel/downloads.py:20–34`](../../src/qrtunnel/downloads.py#L20).
- **SQLite history** — Stores recent completed-transfer metadata. [`src/qrtunnel/history.py:13–48`](../../src/qrtunnel/history.py#L13), [`src/qrtunnel/history.py:77–102`](../../src/qrtunnel/history.py#L77), [`src/qrtunnel/server.py:756–781`](../../src/qrtunnel/server.py#L756).

**Likely follow-up questions**

- **Why is there a second GET /?** Successful login sends 303 Location / and the browser follows it with the cookie.
- **When is history written?** After the response bytes flush and the descriptor version is checked. Partial ranges must first cover the full file.
- **What counts as completion?** Server-side successful write and verification, with no recipient disk acknowledgement.

**Hand-draw checklist.** Draw Recipient browser, then Recipient listener, then Recipient PIN gate, then Selected file, then SQLite history. Add these labelled arrows in order: Recipient browser → Recipient listener (PIN and request), Recipient listener → Recipient PIN gate (validate token), Recipient listener → Selected file (read bytes), Recipient listener → SQLite history (write completion).

## Share session lifecycle

**What it answers.** How does a host session move from idle to shutdown?

[Diagram](lifecycle.html) · [Whiteboard version](simple/lifecycle.html)

**Arrow legend**

- **Idle dashboard → Share waiting** — publish share.
- **Share waiting → Active request** — admit request.
- **Active request → Share waiting** — request ends.
- **Active request → Closing** — stop or expiry.
- **Share waiting → Closing** — stop or expiry.
- **Idle dashboard → Closing** — quit or expiry.
- **Closing → Resources closed** — release resources.

**Node evidence**

- **Idle dashboard** — Initializes session state and opens host UI. [`src/qrtunnel/app.py:473–495`](../../src/qrtunnel/app.py#L473), [`src/qrtunnel/sync.py:370–404`](../../src/qrtunnel/sync.py#L370).
- **Share waiting** — Publishes mode, URL and new recipient credential scope. [`src/qrtunnel/sync.py:406–437`](../../src/qrtunnel/sync.py#L406).
- **Active request** — Admits an authenticated request and tracks in-flight work. [`src/qrtunnel/server.py:481–510`](../../src/qrtunnel/server.py#L481), [`src/qrtunnel/sync.py:440–457`](../../src/qrtunnel/sync.py#L440).
- **Closing** — Stops the session and invalidates credentials. [`src/qrtunnel/sync.py:499–524`](../../src/qrtunnel/sync.py#L499), [`src/qrtunnel/sync.py:584–603`](../../src/qrtunnel/sync.py#L584), [`src/qrtunnel/app.py:47–80`](../../src/qrtunnel/app.py#L47).
- **Resources closed** — Stops listeners and tunnel and cleans owned staging. [`src/qrtunnel/sync.py:340–361`](../../src/qrtunnel/sync.py#L340).

**Likely follow-up questions**

- **Does one completed request stop the share?** No. Its activity ends and the share remains available. Waiting in this diagram describes availability, not a status assignment.
- **Can inactivity close an active copy?** The watchdog checks that there is no active work before applying expiry.
- **What revokes recipient credentials?** Changing the share resets the PIN scope and close resets it to None.

**Hand-draw checklist.** Draw Idle dashboard, then Share waiting, then Active request, then Closing, then Resources closed. Add these labelled arrows in order: Idle dashboard → Share waiting (publish), Share waiting → Active request (accept I/O), Active request → Closing (stop), Closing → Resources closed (cleanup).

## Streaming ZIP workflow

**What it answers.** How can the server send an exact-length archive without buffering it?

[Diagram](workflow-main.html) · [Whiteboard version](simple/workflow-main.html)

**Arrow legend**

- **Enumerate files → Size ZIP manifest** — entries.
- **Size ZIP manifest → Stream ZIP** — layout + length.
- **Stream ZIP → Report completion** — verified bytes.

**Node evidence**

- **Enumerate files** — Collects selected entries, empty folders and safe names. [`src/qrtunnel/zip_stream.py:57–128`](../../src/qrtunnel/zip_stream.py#L57).
- **Size ZIP manifest** — Calculates archive length and chooses ZIP64 when needed. [`src/qrtunnel/zip_stream.py:132–154`](../../src/qrtunnel/zip_stream.py#L132), [`src/qrtunnel/server.py:1233–1247`](../../src/qrtunnel/server.py#L1233).
- **Stream ZIP** — Writes stored entries, CRC descriptors and central directory. [`src/qrtunnel/zip_stream.py:211–265`](../../src/qrtunnel/zip_stream.py#L211), [`src/qrtunnel/server.py:1248–1258`](../../src/qrtunnel/server.py#L1248).
- **Report completion** — Records successful ZIP after byte-count check and flush. [`src/qrtunnel/server.py:1255–1278`](../../src/qrtunnel/server.py#L1255).

**Likely follow-up questions**

- **When does the server know Content-Length?** prepare_zip_manifest runs before response headers and any file body reads.
- **Does it compress?** No. Local and central headers use method 0, and file bytes are copied as stored entries.
- **What happens if the source changes?** The engine raises before successful completion. If headers were sent, the handlers close the connection without recording completion.

**Hand-draw checklist.** Draw Enumerate files, then Size ZIP manifest, then Stream ZIP, then Report completion. Add these labelled arrows in order: Enumerate files → Size ZIP manifest (entries), Size ZIP manifest → Stream ZIP (length), Stream ZIP → Report completion (flush).

## Host deployment and boundaries

**What it answers.** Which parts run on the host, the other device and the optional network relay?

[Diagram](deployment.html) · [Whiteboard version](simple/deployment.html)

**Arrow legend**

- **Host Python process → Admin listener** — starts listener.
- **Host Python process → Recipient listener** — starts listener.
- **Host dashboard → Admin listener** — loopback HTTP.
- **Recipient browser → Recipient listener** — LAN HTTP.
- **Recipient browser → Optional public relay** — HTTPS if public.
- **Optional public relay → Host tunnel client** — relay traffic.
- **Host tunnel client → Recipient listener** — local forward.
- **Recipient listener → Host files** — read / write.
- **Host tunnel client → Host settings** — read Ngrok token.

**Node evidence**

- **Host Python process** — Provides a Python console script and bundled UI assets. [`pyproject.toml:42–46`](../../pyproject.toml#L42), [`src/qrtunnel/app.py:473–486`](../../src/qrtunnel/app.py#L473).
- **Host dashboard** — Send, Receive, History and Stop on the host. [`src/qrtunnel/ui/assets/dashboard.js:252–278`](../../src/qrtunnel/ui/assets/dashboard.js#L252), [`src/qrtunnel/ui/assets/dashboard.js:534–558`](../../src/qrtunnel/ui/assets/dashboard.js#L534), [`src/qrtunnel/ui/assets/dashboard.js:651–683`](../../src/qrtunnel/ui/assets/dashboard.js#L651).
- **Admin listener** — Serves the dashboard and enforces the host boundary. [`src/qrtunnel/app.py:83–95`](../../src/qrtunnel/app.py#L83), [`src/qrtunnel/server.py:517–541`](../../src/qrtunnel/server.py#L517), [`src/qrtunnel/server.py:575–602`](../../src/qrtunnel/server.py#L575).
- **Recipient listener** — Routes login and mode-specific transfers. [`src/qrtunnel/app.py:473–486`](../../src/qrtunnel/app.py#L473), [`src/qrtunnel/server.py:544–568`](../../src/qrtunnel/server.py#L544), [`src/qrtunnel/server.py:604–613`](../../src/qrtunnel/server.py#L604).
- **Recipient browser** — Uses a share URL and PIN to download or upload. [`src/qrtunnel/ui/download.py:13–35`](../../src/qrtunnel/ui/download.py#L13), [`src/qrtunnel/ui/upload.py:386–408`](../../src/qrtunnel/ui/upload.py#L386), [`src/qrtunnel/server.py:331–368`](../../src/qrtunnel/server.py#L331).
- **Optional public relay** — Publishes an HTTPS URL when public mode succeeds. [`src/qrtunnel/tunnels.py:408–431`](../../src/qrtunnel/tunnels.py#L408), [`src/qrtunnel/tunnels.py:451–472`](../../src/qrtunnel/tunnels.py#L451), [`src/qrtunnel/tunnels.py:174–205`](../../src/qrtunnel/tunnels.py#L174).
- **Host tunnel client** — Connects a chosen adapter to the recipient port. [`src/qrtunnel/tunnels.py:408–431`](../../src/qrtunnel/tunnels.py#L408), [`src/qrtunnel/tunnels.py:451–472`](../../src/qrtunnel/tunnels.py#L451), [`src/qrtunnel/tunnels.py:174–205`](../../src/qrtunnel/tunnels.py#L174).
- **Host files** — Holds selected, staged and received files. [`src/qrtunnel/server.py:1142–1154`](../../src/qrtunnel/server.py#L1142), [`src/qrtunnel/server.py:1316–1339`](../../src/qrtunnel/server.py#L1316), [`src/qrtunnel/uploads.py:114–147`](../../src/qrtunnel/uploads.py#L114).
- **Host settings** — Stores local hotspot and Ngrok preferences. [`src/qrtunnel/config.py:5–14`](../../src/qrtunnel/config.py#L5), [`src/qrtunnel/settings.py:50–93`](../../src/qrtunnel/settings.py#L50), [`src/qrtunnel/tunnels.py:96–117`](../../src/qrtunnel/tunnels.py#L96).

**Likely follow-up questions**

- **What runs in a container?** The repo documents and packages a host Python CLI and includes no container deployment manifest.
- **Does the public relay reach admin?** No. Connector startup uses the recipient port. Admin has its own loopback port.
- **Which side stores files?** The host process uses local selected, staged and received files.

**Hand-draw checklist.** Draw Host dashboard, then Admin listener, then Recipient browser, then Recipient listener, then Optional public relay, then Host files. Add these labelled arrows in order: Host dashboard → Admin listener (loopback), Recipient browser → Recipient listener (LAN HTTP), Recipient browser → Optional public relay (HTTPS if public), Optional public relay → Recipient listener (via host client), Recipient listener → Host files (host files).

## Test coverage map

**What it answers.** Which tests cover file logic, sessions, tunnels, packaging and real browsers?

[Diagram](test-map.html) · [Whiteboard version](simple/test-map.html)

**Arrow legend**

- **Change to master → Python OS matrix** — test job.
- **Change to master → Build distributions** — package job.
- **Change to master → Chromium smoke** — browser job.
- **Python OS matrix → File and protocol tests** — pytest tests/.
- **Python OS matrix → Session integration** — pytest tests/.
- **Python OS matrix → Provider tests** — pytest tests/.
- **Build distributions → Validate and install** — wheel + sdist.

**Node evidence**

- **Change to master** — GitHub starts CI for pushes and pull requests targeting master. [`.github/workflows/ci.yml:1–12`](../../.github/workflows/ci.yml#L1).
- **Python OS matrix** — Runs pytest against an editable package on configured platforms. [`.github/workflows/ci.yml:25–45`](../../.github/workflows/ci.yml#L25).
- **File and protocol tests** — Check ZIP, checksums and ranges with fixtures. [`tests/test_performance_features.py:66–155`](../../tests/test_performance_features.py#L66), [`tests/test_performance_features.py:311–390`](../../tests/test_performance_features.py#L311), [`tests/test_zip_archive.py:34–79`](../../tests/test_zip_archive.py#L34).
- **Session integration** — Exercises independent listeners and bounded shared state. [`tests/test_session_context.py:7–37`](../../tests/test_session_context.py#L7), [`tests/test_session_context.py:42–93`](../../tests/test_session_context.py#L42).
- **Provider tests** — Tests route fallback, readiness and cancellation with controlled providers. [`tests/test_tunnel_manager.py:18–80`](../../tests/test_tunnel_manager.py#L18), [`tests/test_tunnel_manager.py:126–177`](../../tests/test_tunnel_manager.py#L126).
- **Validate and install** — Checks metadata and tests clean wheel and sdist installations. [`.github/workflows/ci.yml:59–78`](../../.github/workflows/ci.yml#L59).
- **Build distributions** — Builds wheel and source archive with Hatchling via uv. [`.github/workflows/ci.yml:47–60`](../../.github/workflows/ci.yml#L47), [`pyproject.toml:1–3`](../../pyproject.toml#L1), [`pyproject.toml:42–49`](../../pyproject.toml#L42).
- **Chromium smoke** — Exercises an installed build through a real browser. [`.github/workflows/ci.yml:80–94`](../../.github/workflows/ci.yml#L80), [`tests/test_browser_smoke.py:18–85`](../../tests/test_browser_smoke.py#L18).

**Likely follow-up questions**

- **How is Windows behavior checked?** The matrix runs pytest on Windows and the focused descriptor tests simulate divergent path metadata.
- **Is Chromium using editable source?** No. The CI job installs the package and invokes tests from a temporary directory with pytest pythonpath disabled.
- **Do benchmarks run in CI?** The workflow does not call them. They are local measurement tools.

**Hand-draw checklist.** Draw Python OS matrix, then File and protocol tests, then Session integration, then Provider tests, then Build distributions, then Validate and install. Add these labelled arrows in order: Python OS matrix → File and protocol tests (file contracts), Python OS matrix → Session integration (loopback), Python OS matrix → Provider tests (provider fakes), Build distributions → Validate and install (clean install).

## LAN and public routing

**What it answers.** Where does recipient traffic travel in LAN and public modes?

[Diagram](extras/routing.html) · [Whiteboard version](simple/routing.html)

**Arrow legend**

- **Recipient browser → Recipient listener** — direct LAN HTTP.
- **Recipient browser → Optional public relay** — HTTPS if public.
- **Optional public relay → Host tunnel client** — provider relay.
- **Host tunnel client → Recipient listener** — local port.
- **Connection selection → Host tunnel client** — start if public.
- **Connection selection → Share URL and QR** — publish URL.

**Node evidence**

- **Recipient browser** — Uses a share URL and PIN to download or upload. [`src/qrtunnel/ui/download.py:13–35`](../../src/qrtunnel/ui/download.py#L13), [`src/qrtunnel/ui/upload.py:386–408`](../../src/qrtunnel/ui/upload.py#L386), [`src/qrtunnel/server.py:331–368`](../../src/qrtunnel/server.py#L331).
- **Optional public relay** — Publishes an HTTPS URL when public mode succeeds. [`src/qrtunnel/tunnels.py:408–431`](../../src/qrtunnel/tunnels.py#L408), [`src/qrtunnel/tunnels.py:451–472`](../../src/qrtunnel/tunnels.py#L451), [`src/qrtunnel/tunnels.py:174–205`](../../src/qrtunnel/tunnels.py#L174).
- **Host tunnel client** — Connects a chosen adapter to the recipient port. [`src/qrtunnel/tunnels.py:408–431`](../../src/qrtunnel/tunnels.py#L408), [`src/qrtunnel/tunnels.py:451–472`](../../src/qrtunnel/tunnels.py#L451), [`src/qrtunnel/tunnels.py:174–205`](../../src/qrtunnel/tunnels.py#L174).
- **Recipient listener** — Routes login and mode-specific transfers. [`src/qrtunnel/app.py:473–486`](../../src/qrtunnel/app.py#L473), [`src/qrtunnel/server.py:544–568`](../../src/qrtunnel/server.py#L544), [`src/qrtunnel/server.py:604–613`](../../src/qrtunnel/server.py#L604).
- **Connection selection** — Chooses direct LAN or requests a public connection. [`src/qrtunnel/app.py:498–505`](../../src/qrtunnel/app.py#L498), [`src/qrtunnel/server.py:825–875`](../../src/qrtunnel/server.py#L825), [`src/qrtunnel/tunnels.py:529–551`](../../src/qrtunnel/tunnels.py#L529).
- **Share URL and QR** — Renders the chosen URL as a QR code and text. [`src/qrtunnel/app.py:220–242`](../../src/qrtunnel/app.py#L220), [`src/qrtunnel/qr.py:52–66`](../../src/qrtunnel/qr.py#L52), [`src/qrtunnel/server.py:927–949`](../../src/qrtunnel/server.py#L927).

**Likely follow-up questions**

- **Does LAN mode start a tunnel?** No. The LAN branch returns a LAN URL without creating a public provider.
- **Where does SSH forward?** OpenSSH arguments map the provider endpoint back to the host recipient port.
- **Can the diagram show NAT internals?** No. Provider internals and the recipient network were not observed.

**Hand-draw checklist.** Draw Recipient browser, then Recipient listener, then Optional public relay, then Host tunnel client. Add these labelled arrows in order: Recipient browser → Recipient listener (LAN HTTP), Recipient browser → Optional public relay (HTTPS if public), Optional public relay → Host tunnel client (relay), Host tunnel client → Recipient listener (local port).

## PIN decisions and rate limits

**What it answers.** What does the recipient login return and when does it return it?

[Diagram](extras/auth.html) · [Whiteboard version](simple/auth.html)

**Arrow legend**

- **Submit login → Check PIN** — submit PIN.
- **Check PIN → Issue cookie** — valid and allowed.
- **Check PIN → PIN rejected** — invalid below limit.
- **Check PIN → Rate limited** — limit reached.
- **Check PIN → Share unavailable** — PIN inactive.

**Node evidence**

- **Submit login** — Recipient submits selected files in a multipart body. [`src/qrtunnel/server.py:331–343`](../../src/qrtunnel/server.py#L331).
- **Check PIN** — Validates share availability, attempt limits and PIN. [`src/qrtunnel/auth.py:35–66`](../../src/qrtunnel/auth.py#L35).
- **Issue cookie** — Replies with 303, Location and recipient credential. [`src/qrtunnel/server.py:353–368`](../../src/qrtunnel/server.py#L353), [`src/qrtunnel/auth.py:61–72`](../../src/qrtunnel/auth.py#L61).
- **PIN rejected** — Accounts for failure below lockout threshold. [`src/qrtunnel/auth.py:51–59`](../../src/qrtunnel/auth.py#L51), [`src/qrtunnel/server.py:343–351`](../../src/qrtunnel/server.py#L343).
- **Rate limited** — Rejects attempts at a peer, share or token limit. [`src/qrtunnel/auth.py:40–63`](../../src/qrtunnel/auth.py#L40), [`src/qrtunnel/server.py:343–351`](../../src/qrtunnel/server.py#L343).
- **Share unavailable** — Rejects login if no PIN is active. [`src/qrtunnel/auth.py:22–38`](../../src/qrtunnel/auth.py#L22), [`src/qrtunnel/server.py:343–351`](../../src/qrtunnel/server.py#L343).

**Likely follow-up questions**

- **Where does the attempt budget live?** RecipientAuth holds a deque of timestamped failures under a lock.
- **Does a good PIN override the lockout?** No. Peer and share limits are checked before the comparison.
- **When is Secure appended?** The configured public URL uses HTTPS and the request arrived on loopback with that public Host.

**Hand-draw checklist.** Draw Submit login, then Check PIN, then Issue cookie, then Rate limited, then PIN rejected, then Share unavailable. Add these labelled arrows in order: Submit login → Check PIN (POST PIN), Check PIN → Issue cookie (303 + token), Check PIN → Rate limited (429), Check PIN → PIN rejected (403), Check PIN → Share unavailable (503).

## Public provider fallback

**What it answers.** What happens if an explicitly selected public tunnel fails to start?

[Diagram](extras/provider-retry.html) · [Whiteboard version](simple/provider-retry.html)

**Arrow legend**

- **Public mode → Try selected provider** — public selected.
- **Try selected provider → Public URL ready** — started.
- **Try selected provider → Try alternate provider** — alternate configured.
- **Try alternate provider → Public URL ready** — alternate starts.
- **Try selected provider → LAN fallback** — no alternate + LAN.
- **Try alternate provider → LAN fallback** — exhausted + LAN.
- **Try selected provider → Connection failed** — no route or cancelled.
- **Try alternate provider → Connection failed** — no route or cancelled.

**Node evidence**

- **Public mode** — Chooses direct LAN or requests a public connection. [`src/qrtunnel/tunnels.py:539–551`](../../src/qrtunnel/tunnels.py#L539).
- **Try selected provider** — Starts the current provider and cleans unsuccessful attempts. [`src/qrtunnel/tunnels.py:539–568`](../../src/qrtunnel/tunnels.py#L539).
- **Public URL ready** — Keeps the successful provider if not cancelled. [`src/qrtunnel/tunnels.py:569–579`](../../src/qrtunnel/tunnels.py#L569).
- **Try alternate provider** — Tries the next configured adapter after a failed attempt. [`src/qrtunnel/tunnels.py:539–568`](../../src/qrtunnel/tunnels.py#L539).
- **LAN fallback** — Uses LAN when available and setup has not been cancelled. [`src/qrtunnel/tunnels.py:584–589`](../../src/qrtunnel/tunnels.py#L584).
- **Connection failed** — Returns failure when no viable connection remains. [`src/qrtunnel/tunnels.py:584–589`](../../src/qrtunnel/tunnels.py#L584), [`src/qrtunnel/server.py:842–861`](../../src/qrtunnel/server.py#L842), [`src/qrtunnel/app.py:205–211`](../../src/qrtunnel/app.py#L205).

**Likely follow-up questions**

- **What is the SSH fallback order?** An explicit SSH selection tries the SSH adapter, then Cloudflare. Inside SSH, localhost.run precedes Pinggy.
- **What does explicit Ngrok try?** Only Ngrok before considering a LAN fallback.
- **What does cancellation do?** It prevents LAN fallback, stops a provider that started during cancellation, and exposes a cancellation reason.

**Hand-draw checklist.** Draw Public mode, then Try selected provider, then Public URL ready, then Try alternate provider, then LAN fallback, then Connection failed. Add these labelled arrows in order: Public mode → Try selected provider (try public), Try selected provider → Public URL ready (URL ready), Try selected provider → Try alternate provider (alternate available), Try alternate provider → LAN fallback (exhausted + LAN), Try alternate provider → Connection failed (no route).

## Live transfer events

**What it answers.** How does progress reach the browser and what happens on reconnect?

[Diagram](extras/sse.html) · [Whiteboard version](simple/sse.html)

**Arrow legend**

- **Browser event consumers → Event endpoint** — Open EventSource.
- **Event endpoint → Subscriber queues** — subscribe_snapshot().
- **Subscriber queues → Event endpoint** — Queue + state version.
- **Event endpoint → Browser event consumers** — Initial state or status.
- **Transfer callback → Subscriber queues** — Update transferred bytes.
- **Subscriber queues → Event endpoint** — Versioned progress event.
- **Event endpoint → Browser event consumers** — SSE progress.
- **Subscriber queues → Event endpoint** — Close signal.
- **Event endpoint → Browser event consumers** — SSE close.

**Node evidence**

- **Browser event consumers** — Listens for events and handles close or status checks. [`src/qrtunnel/ui/assets/dashboard.js:651–716`](../../src/qrtunnel/ui/assets/dashboard.js#L651), [`src/qrtunnel/ui/session.py:40–83`](../../src/qrtunnel/ui/session.py#L40).
- **Event endpoint** — Takes a snapshot, streams SSE, and unsubscribes on exit. [`src/qrtunnel/server.py:1033–1074`](../../src/qrtunnel/server.py#L1033).
- **Subscriber queues** — Publishes versioned events and coalesces expendable progress. [`src/qrtunnel/sync.py:129–152`](../../src/qrtunnel/sync.py#L129), [`src/qrtunnel/sync.py:557–582`](../../src/qrtunnel/sync.py#L557).
- **Transfer callback** — Reports streamed upload and download progress. [`src/qrtunnel/server.py:295–310`](../../src/qrtunnel/server.py#L295), [`src/qrtunnel/server.py:647–667`](../../src/qrtunnel/server.py#L647), [`src/qrtunnel/server.py:1370–1390`](../../src/qrtunnel/server.py#L1370).

**Likely follow-up questions**

- **Can subscription miss the first state update?** The queue and snapshot are created under the same session lock.
- **Is this WebSocket traffic?** No. The server writes text/event-stream and browsers use EventSource.
- **Do recipients get the full admin snapshot?** No. Recipient initial status contains closure and event version. The gated stream forwards progress and close.

**Hand-draw checklist.** Draw Transfer callback, then Subscriber queues, then Event endpoint, then Browser event consumers. Add these labelled arrows in order: Transfer callback → Subscriber queues (byte counts), Subscriber queues → Event endpoint (versioned event), Event endpoint → Browser event consumers (SSE).

## History schema and import

**What it answers.** What is physically stored in history.sqlite3 and what migrates from older installs?

[Diagram](extras/history-schema.html) · [Whiteboard version](simple/history-schema.html)

**Arrow legend**

- **Legacy history.json → History migration** — legacy rows.
- **History migration → transfers** — transactional insert.

**Node evidence**

- **Legacy history.json** — Supplies old transfer rows on initial migration. [`src/qrtunnel/history.py:18–22`](../../src/qrtunnel/history.py#L18), [`src/qrtunnel/history.py:38–75`](../../src/qrtunnel/history.py#L38).
- **History migration** — Creates the table and imports validated rows transactionally. [`src/qrtunnel/history.py:25–75`](../../src/qrtunnel/history.py#L25).
- **transfers** — Defines the single persisted history table. [`src/qrtunnel/history.py:44–49`](../../src/qrtunnel/history.py#L44).

**Likely follow-up questions**

- **Is this a multi-table schema?** No. Application DDL defines a single transfers table with no foreign keys.
- **Which field can be NULL?** sha256 is optional. The other metadata columns are declared NOT NULL, and id is the primary key.
- **How is migration made repeatable?** An IMMEDIATE transaction checks and sets PRAGMA user_version; a failed transaction can be retried.

**Hand-draw checklist.** Draw Legacy history.json, then History migration, then transfers. Add these labelled arrows in order: Legacy history.json → History migration (import once), History migration → transfers (SQLite rows).

## History write and read paths

**What it answers.** How does a completed transfer become a row in the host dashboard?

[Diagram](extras/history-io.html) · [Whiteboard version](simple/history-io.html)

**Arrow legend**

- **Transfer engine → SQLite history** — completion row.
- **SQLite history → History API** — paged rows.
- **History API → Host dashboard** — JSON and cursor.

**Node evidence**

- **Transfer engine** — Streams attachments or parses and publishes uploads. [`src/qrtunnel/server.py:647–681`](../../src/qrtunnel/server.py#L647), [`src/qrtunnel/server.py:1233–1258`](../../src/qrtunnel/server.py#L1233), [`src/qrtunnel/server.py:1338–1392`](../../src/qrtunnel/server.py#L1338).
- **SQLite history** — Stores recent completed-transfer metadata. [`src/qrtunnel/history.py:13–48`](../../src/qrtunnel/history.py#L13), [`src/qrtunnel/history.py:77–102`](../../src/qrtunnel/history.py#L77), [`src/qrtunnel/server.py:756–781`](../../src/qrtunnel/server.py#L756).
- **History API** — Pages by id cursor and returns JSON. [`src/qrtunnel/server.py:756–768`](../../src/qrtunnel/server.py#L756), [`src/qrtunnel/history.py:77–89`](../../src/qrtunnel/history.py#L77).
- **Host dashboard** — Send, Receive, History and Stop on the host. [`src/qrtunnel/ui/assets/dashboard.js:252–278`](../../src/qrtunnel/ui/assets/dashboard.js#L252), [`src/qrtunnel/ui/assets/dashboard.js:534–558`](../../src/qrtunnel/ui/assets/dashboard.js#L534), [`src/qrtunnel/ui/assets/dashboard.js:651–683`](../../src/qrtunnel/ui/assets/dashboard.js#L651).

**Likely follow-up questions**

- **Who writes history?** The handler records send or receive outcomes after the selected completion checks.
- **How do older rows load?** The dashboard sends the next_before cursor; SQLite reads lower ids with a bounded limit.
- **What is the default retention?** HistoryStore defaults to 1,000 rows and trims older ids after each insert.

**Hand-draw checklist.** Draw Transfer engine, then SQLite history, then History API, then Host dashboard. Add these labelled arrows in order: Transfer engine → SQLite history (record result), SQLite history → History API (paged read), History API → Host dashboard (JSON).

## GitHub workflow triggers and gates

**What it answers.** What triggers checks and which checks run independently?

[Diagram](extras/ci-gates.html) · [Whiteboard version](simple/ci-gates.html)

**Arrow legend**

- **Change to master → Lint and format** — push or PR.
- **Change to master → Python OS matrix** — push or PR.
- **Change to master → Build distributions** — push or PR.
- **Change to master → Chromium smoke** — push or PR.
- **Build distributions → Validate and install** — build then verify.

**Node evidence**

- **Change to master** — GitHub starts CI for pushes and pull requests targeting master. [`.github/workflows/ci.yml:1–12`](../../.github/workflows/ci.yml#L1).
- **Lint and format** — Runs Ruff checks in CI. [`.github/workflows/ci.yml:13–23`](../../.github/workflows/ci.yml#L13).
- **Python OS matrix** — Runs pytest against an editable package on configured platforms. [`.github/workflows/ci.yml:25–45`](../../.github/workflows/ci.yml#L25).
- **Build distributions** — Builds wheel and source archive with Hatchling via uv. [`.github/workflows/ci.yml:47–60`](../../.github/workflows/ci.yml#L47), [`pyproject.toml:1–3`](../../pyproject.toml#L1), [`pyproject.toml:42–49`](../../pyproject.toml#L42).
- **Validate and install** — Checks metadata and tests clean wheel and sdist installations. [`.github/workflows/ci.yml:59–78`](../../.github/workflows/ci.yml#L59).
- **Chromium smoke** — Exercises an installed build through a real browser. [`.github/workflows/ci.yml:80–94`](../../.github/workflows/ci.yml#L80), [`tests/test_browser_smoke.py:18–85`](../../tests/test_browser_smoke.py#L18).

**Likely follow-up questions**

- **Does a pull request targeting master run CI?** Yes, along with a push to master.
- **Do tests depend on lint finishing?** No needs dependency is declared for these jobs.
- **Does CI publish a package?** No. It produces distributions for smoke checks and has no publish step.

**Hand-draw checklist.** Draw Change to master, then Lint and format, then Python OS matrix, then Validate and install, then Chromium smoke. Add these labelled arrows in order: Change to master → Lint and format (Ruff), Change to master → Python OS matrix (pytest), Change to master → Validate and install (wheel + sdist), Change to master → Chromium smoke (browser).

## Build, verify and publish

**What it answers.** What is automated in packaging and what is a human release action?

[Diagram](extras/build-release.html) · [Whiteboard version](simple/build-release.html)

**Arrow legend**

- **Package inputs → Build distributions** — version + sources.
- **Build distributions → Validate and install** — wheel + sdist.
- **Validate and install → Manual publish** — manual handoff.

**Node evidence**

- **Package inputs** — Provides a Python console script and bundled UI assets. [`pyproject.toml:1–12`](../../pyproject.toml#L1), [`pyproject.toml:42–49`](../../pyproject.toml#L42).
- **Build distributions** — Builds wheel and source archive with Hatchling via uv. [`.github/workflows/ci.yml:47–60`](../../.github/workflows/ci.yml#L47), [`pyproject.toml:1–3`](../../pyproject.toml#L1), [`pyproject.toml:42–49`](../../pyproject.toml#L42).
- **Validate and install** — Checks metadata and tests clean wheel and sdist installations. [`.github/workflows/ci.yml:59–78`](../../.github/workflows/ci.yml#L59).
- **Manual publish** — Documents running uv publish manually from a release checkout. [`README.md:307–316`](../../README.md#L307), [`.github/workflows/ci.yml:47–94`](../../.github/workflows/ci.yml#L47).

**Likely follow-up questions**

- **Where is version set?** In pyproject.toml project.version.
- **What checks both outputs?** Twine strict metadata check, then independent test installations for wheel and source distribution.
- **How does publishing happen?** The README documents uv publish from a release checkout. The workflow does not call the command.

**Hand-draw checklist.** Draw Package inputs, then Build distributions, then Validate and install, then Manual publish. Add these labelled arrows in order: Package inputs → Build distributions (build inputs), Build distributions → Validate and install (distributions), Validate and install → Manual publish (operator decision).

## Exact history schema to draw

Draw one box labelled `transfers`. Add `id INTEGER PRIMARY KEY AUTOINCREMENT`, `timestamp TEXT NOT NULL`, `direction TEXT NOT NULL`, `filename TEXT NOT NULL`, `size INTEGER NOT NULL`, `client_ip TEXT NOT NULL`, and `sha256 TEXT` (nullable). There are no foreign keys. Draw a dashed import arrow from a separate `history.json` file into the table through `HistoryStore.migrate`. Keep the JSON file outside the schema box. [`src/qrtunnel/history.py:38–59`](../../src/qrtunnel/history.py#L38).

