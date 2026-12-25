# Phase M — Multimodal, voice and platform verification

> **Enterprise Platform** (7/7) · [Home](../README.md) · ← [Phase U: Operator & Apps](06-operator-apps-phase-u.md) · Back to [Core Architecture](../01-core-architecture/01-repository-overview.md)

This document tracks Phase M implementation built on top of Phase F (`F01`–`F09`), Phase O (`O01`–`O06`), Phase G (`G01`–`G10`), Phase K (`K01`–`K05`), Phase B (`B01`–`B04`), and Phase U (`U01`–`U03`).

## Image inputs, outputs and file preview at the model boundary (M01)

M01 extends the existing inline-image support (without breaking inline fixtures) so workflows can accept F05 image file handles, generate real raster images via an enabled provider, chain generated images into downstream vision analysis, and preview them safely in the UI:

- **Provider & policy contracts (`internal/providers/types.go`, `internal/core/execution_options.go`, `internal/store/model_connections.go`, `internal/executor/model_policy.go`)**:
  - Added optional `SupportsImageGeneration` capability flag and `ImageGenerator` interface (`ImageGenerateRequest` / `ImageGenerateResponse`).
  - Added `image_generation` to `ModelRoutingPolicy.RequiredCapabilities` and `ModelCapabilities.ImageGeneration`.
  - Extended `core.ImageInput` with an optional `File *core.FileHandle` (deep-cloned in `ExecutionOptions.Clone()`). Validation enforces mutual exclusivity (`base64` XOR `file`), restricts formats to `image/png` and `image/jpeg`, and keeps all inline-image validation untouched.

- **Runtime handle hydration & `image.generate` worker (`internal/executor/media.go`, `executor.go`, `actions.go`)**:
  - `hydrateTaskImageHandles` resolves `options.images[].file` and `input.imageFromTask` (`dep_outputs[fromTask]["file"]`) into model image payloads on a task-local copy. It checks the workspace, the exact file revision, raster metadata, dimensions and file image byte limit.
  - `image.generate` adds `image_generation` to the routing policy, checks requested dimensions and the optional generator interface, validates the whole raster, then stores the image with `store.PutFile`. The result includes `file`, `name`, `mediaType`, `width`, `height`, `size`, `provider` and `model`.
  - Governed in `internal/executor/actions.go` (`Category: "file"`, `Operation: "image.generate"`, `Scope: "workspace:<ws>:media:generate"`, redacting `prompt` in preview). LLM `ParamDigest` now hashes `file:<ws>:<id>@<ver>:<mime>` when image handles are attached.

- **Safe image preview API & UI (`internal/api/files.go`, `ui/src/pages/ArtifactsPage.tsx`, `ui/src/components/WorkspaceFiles.tsx`)**:
  - `GET /api/v1/files/{id}/versions/{version}?preview=1` serves `Content-Disposition: inline` **only** for `image/png`, `image/jpeg`, and `image/webp` while keeping `X-Content-Type-Options: nosniff` and `Content-Security-Policy: sandbox`. HTML, SVG, and non-raster types remain `attachment`.
  - `ArtifactsPage` renders an inline `<img>` preview (with dimensions and binary download link) for image artifacts; `WorkspaceFiles` renders thumbnails for raster image files.

**Verification**:
- `internal/executor/media_test.go` verifies inline compatibility, handle-vs-inline validation, `image.generate` -> `imageFromTask` vision chaining with real PNG bytes, direct `options.images[].file` attachment, `ParamDigest` sensitivity to file version, prompt redaction, non-image/cross-workspace/non-generator/non-vision failures, and `local_only` model policy denial.
- `internal/api/media_test.go` verifies `?preview=1` inline sandboxed PNG preview vs default `attachment` vs HTML forced `attachment`.
- `go test -race -count=1 ./internal/providers ./internal/core ./internal/store ./internal/agents ./internal/executor ./internal/api`, `go build ./cmd/server && go build ./cmd/orch`, and `npm --prefix ui run lint && npm --prefix ui run build && node --test ui/tests/*.mjs` all passed.

Limits: live image generation and vision calls require operator-supplied provider credentials supporting `ImageGenerator`/vision. PostgreSQL 17 integration tests exercised migrations through version `36` (`000036_voice_sessions`) along with custom-format `pg_dump`/`pg_restore` verification (`36:clean`). Live vendor accounts and billing reconciliation remain release checks (`R19`).

### Resumed audit checkpoint

The OpenAI adapter now supports image generation through the images endpoint. It requests a single raster image and decodes bounded embedded base64, without fetching remote response URLs. The vault keeps the image-generation interface (`scopedMediaProvider`) when wrapping a provider and strips everything except `Usage` on errors while redacting secret-bearing errors. A model-policy step resolves a connection with `image_generation` capability, uses the assigned agent ID or task ID for its scoped credential, and checks an explicitly selected model against the connection model list. The file records the generating run and task.

The generated file's workspace, ID and revision are returned in the task output. A downstream `imageFromTask` dependency resolves it through the same workspace store and attaches its bytes at request time. Routing adds vision as a required capability before selecting a connection. The local HTTP regression verifies generation, authenticated model connection resolution, stored bytes and provenance, and the downstream vision request through production adapter code. [OpenAI Images API](https://developers.openai.com/api/reference/resources/images)

Generated and file-backed PNG and JPEG images have a 5 MiB limit per image. Inline requests have a 256 KiB limit per image. Both paths limit images to 1,024 pixels per dimension and two images per request. OpenAI image requests allow up to two minutes and honor shorter task deadlines. An explicit rejection such as HTTP 400 records a failed effect. A malformed result or lost response requires effect reconciliation. Fixture coverage includes a PNG above 256 KiB, incompatible vision model lists, distinct scoped credentials, a provider rejection and a truncated PNG. [Audit details](../../progress.md) · [OpenAI image generation guide](https://developers.openai.com/api/docs/guides/image-generation)

Before calling an image provider, the worker reserves spend and estimated tokens using the image-specific configuration for the selected provider/model. An active cap for a measure requires its image estimate. An uncapped workspace may run an unpriced request and see it in the budget summary. Image billing uses `image.usdMicrosPerRequest`. Reported tokens settle against the `image.maxTokens` reservation, with the reserved estimate used when no usage is available (and `FailureResponse` preserves reported `Usage` after valid JSON unmarshal; `RetainOnFailure: true` in migration `000035` preserves unsettled reservations on crash/failure). A known provider rejection releases the reservation. The worker accounts for the request before validating the raster or publishing the file, so a malformed response can consume budget and require effect reconciliation. The usage event retains the historical image estimate for the run trace. [Configuration](../../docs/configuration.md)

## Speech transcription and synthesis (M02a)

Commit `d670e6f` adds STT and TTS through the existing provider, vault, budget, and F05 file contracts:

- **Provider & vault contracts (`internal/providers/types.go`, `internal/httpclient/client.go`, `internal/providers/openai/audio.go`, `internal/secrets/vault.go`)**:
  - Added `MaxAudioBytes` (`8 MiB`), `TranscriptSegment`, `AudioTranscriber`, `SpeechSynthesizer`, `SupportsAudioTranscription`, and `SupportsSpeechSynthesis`, plus `Client.PostRaw`.
  - OpenAI adapter supports `/audio/transcriptions` (multipart `verbose_json` with timestamps/speaker metadata) and `/audio/speech` (`mp3`/`wav`/`opus`/`flac`, speed bounds, magic-byte validation), preserving `Usage` on `FailureResponse`.
  - Generalized `scopedMediaProvider` wraps image, STT, and TTS interfaces, returns usage-only structs on errors, and rejects secret echoes.
- **Capabilities, pricing & workers (`internal/core/execution_options.go`, `internal/store/model_connections.go`, `internal/executor/model_policy.go`, `internal/observer/analytics.go`, `internal/executor/audio.go`, `actions.go`)**:
  - Added `audio_transcription` and `speech_synthesis` capabilities and `MODEL_PRICING_JSON` `audio.{usdMicrosPerRequest,maxTokens}` pricing (supporting audio-only models).
  - Compiled `audio.transcribe` and `audio.synthesize` workers consume/emit F05 file handles with transcript provenance, SHA-256 digests, consent metadata, 1–366 day retention, secret redaction, `RetainOnFailure: true` budget reservations, and F06 governance.
- **Safe playback (`internal/api/files.go`, `ui/src/components/WorkspaceFiles.tsx`, `ui/src/pages/ArtifactsPage.tsx`)**:
  - `?preview=1` serves `audio/{mpeg,wav,ogg,flac,mp4,webm}` inline with `X-Content-Type-Options: nosniff` and `Content-Security-Policy: sandbox`; UI renders `<audio controls preload="none">`.

Limits: live OpenAI STT/TTS vendor calls and invoice comparison remain release checks (`R19`).

## Consent-gated interactive voice sessions and handoff (M02b)

Commit `cf63db5` and migration `000036_voice_sessions.{up,down}.sql` add authorized interactive voice sessions:

- **Storage & lifecycle (`internal/store/voice.go`, `channels.go`, `internal/events/types.go`, `cmd/server/runtime.go`, `internal/executor/recover.go`)**:
  - `voice_sessions` tracks call state, consent grant/timestamp, retention expiry, optional `goal_run_id`, transcript/response, handoff target/reason, and optional audio file handle; reads/lists enforce retention, and startup + periodic supervisor runs execute `PruneVoiceSessions`.
  - `channel_identities` now accepts channel `"voice"`. Live state updates emit `events.VoiceSessionUpdated` over WebSockets.
- **Signed webhook & operator controls (`internal/api/voice.go`, `server.go`, `session.go`, `members.go`, `ui/src/components/VoiceSessionsPanel.tsx`, `ConfigPage.tsx`)**:
  - `POST /api/v1/channels/voice/webhook` verifies HMAC-SHA256 `X-Voice-Signature` + 5-minute replay window `X-Voice-Timestamp` using vault `voice-webhook-secret`, enforces pre-claim `channel_identities`, room allowlists, live member revocation and `operator`/`owner` RBAC, cross-caller `403`, and atomic `ClaimChannelDelivery` deduplication.
  - Mandatory consent gate drops transcripts and returns `CONSENT_REQUIRED` before consent is granted. Authorized utterances run bounded `StartGoal` (`maxDepth: 1`, `maxTasks <= 4`, `timeoutMs <= 30000`), escalating or falling back cleanly to `HANDOFF_REQUESTED` on escalation phrases, missing capabilities, or budget exhaustion.
  - Operator endpoints under `/api/v1/voice/sessions` support listing, inspection, cancellation, manual handoff, and pruning; rendered via `VoiceSessionsPanel` on `ConfigPage`.

Limits: live telephony/voice provider integration and retention policy validation remain release checks (`R20`).

## Document, spreadsheet, OCR, and video processors (M03)

Commit `fdc3683` adds local/isolated media processors with zero new Go dependencies or migrations:

- **Documents, spreadsheets & OCR (`internal/executor/documents.go`)**:
  - `document.extract`, `document.convert`, and `document.ocr` handle CSV, pure-Go OOXML `.xlsx` (zip-bomb guards + formula-safe `inlineStr` writes), Markdown (sections + GFM tables), Google Docs JSON, valid `%PDF-1.4` generation, isolated `pdftotext` extraction, and isolated `pdftoppm`/`tesseract` OCR (strict language regex, clean env, `Setpgid` kill, output caps).
- **Video processing (`internal/executor/video.go`)**:
  - `video.process` validates MP4/WebM/MOV container headers, probes with isolated `ffprobe`, extracts bounded JPEG keyframes (`<= 1024px`, `frame:N@t=...` locations) and mono 16kHz WAV audio via isolated `ffmpeg`, optionally transcribes via M02 `AudioTranscriber` (`video:t=...` locations, metered), and preserves original files untouched.
- **Knowledge ACL narrowing & preview (`internal/executor/knowledge.go`, `actions.go`, `internal/api/files.go`, `ui/src/components/WorkspaceFiles.tsx`)**:
  - `knowledge.index` preserves explicit chunk `location` metadata and enforces `narrowKnowledgePolicy` so derived items cannot widen `allowedMembers`/`allowedRoles` or drop inherited `connectorId`.
  - `?preview=1` serves `video/mp4` and `video/webm` inline with `nosniff` + `CSP: sandbox`, rendered with `<video controls preload="none">`.

## Benchmark workflows and enterprise failure matrix (M04)

Commit `c491aae` adds [benchmark_m04_test.go](../../internal/api/benchmark_m04_test.go) (`TestM04BenchmarkWorkflowsAndEnterpriseFailureMatrix`) and records results in [m04-benchmark-evidence.md](../../docs/m04-benchmark-evidence.md):

- Exercises two isolated tenants (`alpha`, `beta`) across operator goal delegation, A2A `0.2.0` invocation, scoped K04 corpus ACLs, scheduled Sheets → Markdown → `%PDF-1.4` reports, reviewed Slack delivery (`rejected = 0`, `approved = 1`), O06 decision classification behind a pinned U02 template & U03 app (`403` on operator routes), consent-gated voice handoff & replay dedup, duplicate K03 trigger, credential revocation, offline `local_only` outage (`0` cloud fallback), pre-call budget denial, and `InterruptRuns` recovery (`flows=4`, `p50=16.95ms`, `p95=18.21ms` on memory + loopback fixtures).
- On 2026-12-21, disposable PostgreSQL 17 (`postgres:17-alpine`) passed `go vet`, the full `-race` suite across all 17 packages (migrations `000001`–`000036`), and custom-format `pg_dump`/`pg_restore` (`36:clean`, all 34 checked tables matched row counts). Remaining production release items live in [todo.md](../../todo.md) (`R01`–`R25`).
