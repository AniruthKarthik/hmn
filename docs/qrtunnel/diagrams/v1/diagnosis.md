# Architecture diagnosis

Python analysis found **25 findings** at the pinned source baseline, including **12 warnings**, **13 informational findings** and **zero errors**. The grouped Atlas includes 12 modules, 24 inter-module edges and 33 analyzed Python source files. Archify classified 25 files as tests and excluded them from graph and rule evaluation. Both supported language adapters completed without parse errors. The JavaScript adapter found one informational complexity signal in the two standalone scripts. Python strings containing inline JavaScript and the dashboard template's runtime script composition do not become module edges in that adapter.

- [Issue overlay, star map and Atlas 3D](analysis-overlay/analysis/repo.analysis.html). Select **Diagram** for the issue counts over the system diagram, **Atlas** for the star map, or **Atlas 3D** for the WebGL model.
- [Grouped Python module graph](analysis-overlay/analysis/module-graph.json) and [machine findings](analysis-overlay/analysis/findings.json).
- [JavaScript Atlas](analysis-javascript/analysis/repo.analysis.html) and [machine findings](analysis-javascript/analysis/findings.json).
- [Analysis config](analysis-config.json) and [diagram mapping](analysis-map.json). The grouping and layer rules are review assumptions created for this analysis. The repository declares no layer policy.

## Priority findings and fix tasks

| Priority | Evidence | Concrete fix task |
| --- | --- | --- |
| Session-to-HTTP cycle and layer violation | The HTTP handler imports session state. Two deferred imports in `SenderSync` write legacy handler class attributes. Grouping also creates an entry/HTTP dependency cycle through provider launch and QR helpers. The file-level cycle contains deferred imports. | Move legacy class-attribute synchronization to the HTTP compatibility path or inject a callback when the default session is wired. Preserve the shim and library exports. Rerun session isolation, staging cleanup and share transitions. [HTTP imports](../../src/qrtunnel/server.py#L26-L60) · [Cleanup compatibility](../../src/qrtunnel/sync.py#L317-L338) · [Initialize compatibility](../../src/qrtunnel/sync.py#L370-L404) |
| Listener reconfiguration combines multiple resource lifecycles | `configure_connection` has cyclomatic complexity 41. It prepares a socket and optional provider under the transition lock, commits session state, and shuts down superseded resources. | Separate candidate creation and disposal from the commit step. Keep revision validation and the swap under the same lock. Verify bind failure, cancelled provider start and recipient requests admitted across a port change. [Connection change](../../src/qrtunnel/server.py#L879-L996) |
| Single-file download combines routing, streaming and accounting | `serve_single_file` has complexity 37. The request path determines the file and range, writes headers, streams bytes, rechecks identity, and may log completion. | Isolate path and range planning from response streaming and post-write accounting. Preserve 416 handling, sendfile fallback, and history only after valid coverage. [Download handler](../../src/qrtunnel/server.py#L1309-L1431) |
| Terminal picker is concentrated in one event loop | `run_tui` has complexity 88 and nesting depth 8. Navigation, search, filename selection and port entry share local state and one control loop. | Extract screen-level handlers that return the next screen and cursor changes. Preserve search cancellation and the back stack. Add targeted assertions for send, receive, cancel and back paths. [Picker loop](../../src/qrtunnel/tui.py#L309-L553) |
| Shared helper module concentrates dependencies | The support group has seven direct incoming module edges. Common formatting, platform network discovery and checksum synchronization share `utils.py`. | Separate checksum coordination and network selection into focused modules while preserving public imports. Track whether the grouping's incoming edges and unresolved calls decrease. [Checksum code](../../src/qrtunnel/utils.py#L53-L119) · [LAN discovery](../../src/qrtunnel/utils.py#L151-L301) |
| Public login may share a peer budget | The limiter uses the TCP peer. If a relay presents one shared TCP peer, several recipients can exhaust the same budget. This is a source-derived deployment risk. | Exercise concurrent recipients against each supported relay. Revisit the limit design if peers collapse. Only use alternate identity metadata when the provider channel can authenticate it. [Peer attribution](../../src/qrtunnel/server.py#L331-L350) · [Limits](../../src/qrtunnel/auth.py#L35-L66) |
| Multi-file upload rollback is best effort | POSIX publication uses hard links. An I/O error during a batch rolls back previously linked paths by identity, and rollback errors are logged. | Add a result path that records and exposes any files left after rollback. Exercise hard-link failures and partial cleanup on supported filesystem types. [Publication and rollback](../../src/qrtunnel/uploads.py#L114-L147) |

The analyzer reports three off-diagram findings. The Atlas retains the benchmark and support groups outside the runtime overview. Its static import resolver also reports unresolved or external imports. The benchmark entry points modify `sys.path` before importing the application, and the manual [call graph](call-graph.md) records those calls. The analysis does not infer provider internals, dynamic browser/server calls, or runtime timing.

## Imports absent as directed edges from the system overview

A module-import arrow can name a type reference, a deferred compatibility branch or a runtime call. The system diagram shows the primary runtime direction. The table below compares only uniquely mapped cross-component imports against the exact directed edges, covering alternate and lower-level relationships as well.

| From group | Imported group | Source sites |
| --- | --- | --- |
| entry | connectivity | [__init__.py:5](../../src/qrtunnel/__init__.py#L5), [__init__.py:49](../../src/qrtunnel/__init__.py#L49), [__init__.py:53](../../src/qrtunnel/__init__.py#L53), [app.py:33](../../src/qrtunnel/app.py#L33), [app.py:39](../../src/qrtunnel/app.py#L39) |
| entry | history | [__init__.py:57](../../src/qrtunnel/__init__.py#L57), [app.py:32](../../src/qrtunnel/app.py#L32), [app.py:452](../../src/qrtunnel/app.py#L452) |
| entry | http | [__init__.py:41](../../src/qrtunnel/__init__.py#L41), [app.py:36](../../src/qrtunnel/app.py#L36) |
| http | connectivity | [server.py:826](../../src/qrtunnel/server.py#L826) |
| http | entry | [server.py:36](../../src/qrtunnel/server.py#L36) |
| http | history | [server.py:35](../../src/qrtunnel/server.py#L35) |
| http | recipient-pages | [server.py:39](../../src/qrtunnel/server.py#L39) |
| recipient-pages | dashboard | [ui/__init__.py:3](../../src/qrtunnel/ui/__init__.py#L3), [ui/download.py:10](../../src/qrtunnel/ui/download.py#L10), [ui/login.py:6](../../src/qrtunnel/ui/login.py#L6), [ui/success.py:8](../../src/qrtunnel/ui/success.py#L8), [ui/upload.py:3](../../src/qrtunnel/ui/upload.py#L3) |
| session | auth | [sync.py:17](../../src/qrtunnel/sync.py#L17) |
| session | file-engine | [sync.py:19](../../src/qrtunnel/sync.py#L19) |
| session | history | [sync.py:20](../../src/qrtunnel/sync.py#L20) |
| session | http | [sync.py:333](../../src/qrtunnel/sync.py#L333), [sync.py:384](../../src/qrtunnel/sync.py#L384) |
