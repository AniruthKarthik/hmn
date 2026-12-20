# Verification

Source revision `072420c4c399c3ad0e26188a3e33d72baf30e349`. Archify 3.3.5 passed showcase validation, delivery, strict provenance, and Chromium browser checks on **37** standalone native diagrams. The browser receipts measure both themes at the supported desktop sizes. The separate explainer passed validation, delivery and provenance checks under its page-specific workflow. [Explainer receipt](evidence/explainer/33-engineer-explainer.finalize-summary.json).

Each diagram's source trace includes a file or directory present at the pinned commit for every node and edge. The package index verifies each cited line range, the source and output hashes against Archify's finalize receipt, and the presence of all eight full-diagram static exports. Native PNG and WebP use Archify's maximum safe raster scale. PDFs print the canonical SVG to a single fitted page per theme. The login, download and upload sequence diagrams also have dedicated 1200 × 630 PNG route cards. [Export receipts](export-receipts.json) · [Asset checks and hashes](asset-verification.json).

The guided walkthrough is available in the Viewer and as a silent 1920 × 1080, 30 fps VP9 WebM. [Attachment receipt](01-system-story.attach.json) · [Video receipt](01-system-story.video.json).

Automated browser gates are distinct from design review. The system overview, three route cards and Atlas views were spot-checked visually. The system overview retains two automated crossover advisories. [Atlas and explainer browser smoke](reader-smoke.json). The reported code analysis findings describe potential maintenance risks and record the analyzed adapter scope. [Python receipt](analysis-overlay/prepare.json) · [JavaScript receipt](analysis-javascript/prepare.json).

| Diagram | Verified primary source ranges | Receipts |
| --- | ---: | --- |
| [QRTunnel system architecture](01-system-architecture.html) | 27 | [Finalize](01-system-architecture.finalize-summary.json) · [Browser](01-system-architecture.browser-check.json) |
| [Host control and session coordination](02-host-control.html) | 17 | [Finalize](evidence/initial/02-host-control.finalize-summary.json) · [Browser](evidence/initial/02-host-control.browser-check.json) |
| [Recipient HTTP and credentials](03-recipient-http.html) | 14 | [Finalize](evidence/initial/03-recipient-http.finalize-summary.json) · [Browser](evidence/initial/03-recipient-http.browser-check.json) |
| [Transfer engine internals](04-file-engine.html) | 14 | [Finalize](evidence/initial/04-file-engine.finalize-summary.json) · [Browser](evidence/initial/04-file-engine.browser-check.json) |
| [LAN and optional public connectivity](05-connectivity.html) | 9 | [Finalize](evidence/initial/05-connectivity.finalize-summary.json) · [Browser](evidence/initial/05-connectivity.browser-check.json) |
| [Local persistence and settings](06-local-persistence.html) | 13 | [Finalize](evidence/initial/06-local-persistence.finalize-summary.json) · [Browser](evidence/initial/06-local-persistence.browser-check.json) |
| [CI runners and package verification](07-ci-infrastructure.html) | 6 | [Finalize](evidence/initial/07-ci-infrastructure.finalize-summary.json) · [Browser](evidence/initial/07-ci-infrastructure.browser-check.json) |
| [File and credential data flow](08-transfer-dataflow.html) | 20 | [Finalize](evidence/initial/08-transfer-dataflow.finalize-summary.json) · [Browser](evidence/initial/08-transfer-dataflow.browser-check.json) |
| [Recipient PIN authentication](09-recipient-login.html) | 3 | [Finalize](evidence/route-focused/09-recipient-login.finalize-summary.json) · [Browser](evidence/route-focused/09-recipient-login.browser-check.json) |
| [Recipient download and resume](10-recipient-download.html) | 6 | [Finalize](evidence/second/10-recipient-download.finalize-summary.json) · [Browser](evidence/second/10-recipient-download.browser-check.json) |
| [Recipient upload and publish](11-recipient-upload.html) | 9 | [Finalize](evidence/second/11-recipient-upload.finalize-summary.json) · [Browser](evidence/second/11-recipient-upload.browser-check.json) |
| [Checksum cache and concurrent reads](12-checksum-cache.html) | 4 | [Finalize](evidence/second/12-checksum-cache.finalize-summary.json) · [Browser](evidence/second/12-checksum-cache.browser-check.json) |
| [ZIP download and early termination](13-zip-download.html) | 8 | [Finalize](evidence/second/13-zip-download.finalize-summary.json) · [Browser](evidence/second/13-zip-download.browser-check.json) |
| [Public tunnel startup and fallback](14-provider-retry.html) | 7 | [Finalize](evidence/second/14-provider-retry.finalize-summary.json) · [Browser](evidence/second/14-provider-retry.browser-check.json) |
| [Session and share lifecycle](15-session-lifecycle.html) | 6 | [Finalize](evidence/second/15-session-lifecycle.finalize-summary.json) · [Browser](evidence/second/15-session-lifecycle.browser-check.json) |
| [Transfer activity lifecycle](16-transfer-progress.html) | 7 | [Finalize](evidence/second/16-transfer-progress.finalize-summary.json) · [Browser](evidence/second/16-transfer-progress.browser-check.json) |
| [Recipient listener replacement](17-run-and-retire-listener.html) | 6 | [Finalize](evidence/second/17-run-and-retire-listener.finalize-summary.json) · [Browser](evidence/second/17-run-and-retire-listener.browser-check.json) |
| [Dashboard staging and file leases](18-staged-file-lifecycle.html) | 6 | [Finalize](evidence/repaired/18-staged-file-lifecycle.finalize-summary.json) · [Browser](evidence/repaired/18-staged-file-lifecycle.browser-check.json) |
| [Recipient credential lifecycle](19-recipient-credential-lifecycle.html) | 7 | [Finalize](evidence/second/19-recipient-credential-lifecycle.finalize-summary.json) · [Browser](evidence/second/19-recipient-credential-lifecycle.browser-check.json) |
| [Transfer history schema](20-history-erd.html) | 3 | [Finalize](evidence/second/20-history-erd.finalize-summary.json) · [Browser](evidence/second/20-history-erd.browser-check.json) |
| [Session types and owned state](21-session-classes.html) | 10 | [Finalize](evidence/second/21-session-classes.finalize-summary.json) · [Browser](evidence/second/21-session-classes.browser-check.json) |
| [Provider and subprocess types](22-tunnel-classes.html) | 7 | [Finalize](evidence/repaired/22-tunnel-classes.finalize-summary.json) · [Browser](evidence/repaired/22-tunnel-classes.browser-check.json) |
| [HTTP, upload, ZIP and settings types](23-http-and-storage-classes.html) | 11 | [Finalize](evidence/repaired/23-http-and-storage-classes.finalize-summary.json) · [Browser](evidence/repaired/23-http-and-storage-classes.browser-check.json) |
| [GitHub Actions verification workflow](24-ci-workflow.html) | 6 | [Finalize](evidence/second/24-ci-workflow.finalize-summary.json) · [Browser](evidence/second/24-ci-workflow.browser-check.json) |
| [Multipart validation and publication](25-upload-workflow.html) | 10 | [Finalize](evidence/repaired/25-upload-workflow.finalize-summary.json) · [Browser](evidence/repaired/25-upload-workflow.browser-check.json) |
| [Staging maintenance and history migration](26-maintenance-workflow.html) | 7 | [Finalize](evidence/repaired/26-maintenance-workflow.finalize-summary.json) · [Browser](evidence/repaired/26-maintenance-workflow.browser-check.json) |
| [Provider attempt lifecycle](27-tunnel-lifecycle.html) | 12 | [Finalize](evidence/second/27-tunnel-lifecycle.finalize-summary.json) · [Browser](evidence/second/27-tunnel-lifecycle.browser-check.json) |
| [History schema lifecycle](28-history-lifecycle.html) | 5 | [Finalize](evidence/second/28-history-lifecycle.finalize-summary.json) · [Browser](evidence/second/28-history-lifecycle.browser-check.json) |
| [Terminal picker state machine](29-terminal-picker-lifecycle.html) | 9 | [Finalize](evidence/repaired/29-terminal-picker-lifecycle.finalize-summary.json) · [Browser](evidence/repaired/29-terminal-picker-lifecycle.browser-check.json) |
| [Repository and package hierarchy](30-repository-tree.html) | 11 | [Finalize](evidence/second/30-repository-tree.finalize-summary.json) · [Browser](evidence/second/30-repository-tree.browser-check.json) |
| [Runtime module responsibilities](31-python-module-tree.html) | 16 | [Finalize](evidence/second/31-python-module-tree.finalize-summary.json) · [Browser](evidence/second/31-python-module-tree.browser-check.json) |
| [Transfer and packaging changes](32-git-timeline.html) | 10 | [Finalize](evidence/second/32-git-timeline.finalize-summary.json) · [Browser](evidence/second/32-git-timeline.browser-check.json) |
| [Resumed download coverage](34-range-coverage-lifecycle.html) | 6 | [Finalize](evidence/repaired/34-range-coverage-lifecycle.finalize-summary.json) · [Browser](evidence/repaired/34-range-coverage-lifecycle.browser-check.json) |
| [Checksum cache lifecycle](35-checksum-lifecycle.html) | 7 | [Finalize](evidence/repaired/35-checksum-lifecycle.finalize-summary.json) · [Browser](evidence/repaired/35-checksum-lifecycle.browser-check.json) |
| [Server-sent event subscription lifecycle](36-sse-subscription-lifecycle.html) | 7 | [Finalize](evidence/repaired/36-sse-subscription-lifecycle.finalize-summary.json) · [Browser](evidence/repaired/36-sse-subscription-lifecycle.browser-check.json) |
| [Recipient upload UI lifecycle](37-browser-upload-lifecycle.html) | 4 | [Finalize](evidence/repaired/37-browser-upload-lifecycle.finalize-summary.json) · [Browser](evidence/repaired/37-browser-upload-lifecycle.browser-check.json) |
| [Local settings update lifecycle](38-settings-write-lifecycle.html) | 4 | [Finalize](evidence/repaired/38-settings-write-lifecycle.finalize-summary.json) · [Browser](evidence/repaired/38-settings-write-lifecycle.browser-check.json) |
