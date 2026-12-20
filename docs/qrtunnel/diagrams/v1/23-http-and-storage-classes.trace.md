# HTTP, upload, ZIP and settings types source trace

Commit `072420c4c399c3ad0e26188a3e33d72baf30e349`

| Element | Claim | Evidence |
| --- | --- | --- |
| server | ThreadingHTTPServer — Listener and quotas | [src/qrtunnel/server.py:66–153](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L66-L153) |
| handler | FileTransferHandler — HTTP orchestration | [src/qrtunnel/server.py:220–294](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L220-L294), [src/qrtunnel/server.py:481–613](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L481-L613) |
| body | RequestBodyError — HTTP framing error | [src/qrtunnel/streams.py:6–28](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/streams.py#L6-L28) |
| upload | MultiFileTarget — Part writer and hasher | [src/qrtunnel/uploads.py:18–85](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/uploads.py#L18-L85) |
| manifest | ZipManifest — Archive wire layout | [src/qrtunnel/zip_stream.py:45–51](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/zip_stream.py#L45-L51), [src/qrtunnel/zip_stream.py:128–146](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/zip_stream.py#L128-L146) |
| entry | StreamingZipEntry — File descriptor identity | [src/qrtunnel/zip_stream.py:25–42](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/zip_stream.py#L25-L42) |
| settings | LocalSettings — Locked JSON updates | [src/qrtunnel/settings.py:18–93](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L18-L93) |
| hotspot | HotspotSettings — Hotspot settings | [src/qrtunnel/settings.py:11–15](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L11-L15), [src/qrtunnel/settings.py:82–93](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L82-L93) |
| handler-server | Uses listener state | [src/qrtunnel/server.py:263–291](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L263-L291), [src/qrtunnel/server.py:466–504](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L466-L504) |
| handler-body | Catches framing error | [src/qrtunnel/server.py:331–337](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L331-L337), [src/qrtunnel/server.py:630–645](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/server.py#L630-L645) |
| upload-body | Raises file limit error | [src/qrtunnel/uploads.py:32–39](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/uploads.py#L32-L39) |
| manifest-entry | Holds entries | [src/qrtunnel/zip_stream.py:45–51](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/zip_stream.py#L45-L51), [src/qrtunnel/zip_stream.py:128–146](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/zip_stream.py#L128-L146) |
| settings-hotspot | Builds typed settings | [src/qrtunnel/settings.py:82–93](https://github.com/AniruthKarthik/qrtunnel/blob/072420c4c399c3ad0e26188a3e33d72baf30e349/src/qrtunnel/settings.py#L82-L93) |
