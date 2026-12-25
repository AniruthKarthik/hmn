# QRTunnel — Phase 2: Conceptual Understanding & Foundational Knowledge

> **About This Guide**
> This document introduces **QRTunnel** from first principles to a reader who knows basic programming (variables, loops, functions, and files) but has no prior background in networking, web protocols, operating systems, security, or this project's architecture. Every idea is introduced in prerequisite order so that later concepts build directly on earlier ones. No source code or repository inspection is required to read this guide.

---

# SECTION A — UNDERSTANDING THE PROJECT

## What the Project Is

**QRTunnel** is a lightweight, cross-platform utility for moving files directly between a computer and another device—most commonly a smartphone—without first uploading those files to a cloud storage service or messaging platform. It runs on Linux, macOS, and Windows and offers three ways to drive the same underlying transfer engine: a browser-based desktop dashboard (the default), a keyboard-driven terminal file picker, and a direct command-line interface suited for scripts or remote terminals.

When you share files, QRTunnel temporarily turns your computer into a small, self-contained file server, displays a scannable square barcode (a Quick Response, or QR, code) alongside a short four-digit access code, and waits for the receiving device to connect with a standard web browser. When you receive files, it reverses the flow: the other device opens a browser-based upload page and pushes files straight into a chosen folder on your computer. Once you stop the session—or an optional timer expires—the server shuts down and cleans up its temporary working files.

## The Real-World Problem It Solves

Consider an everyday task: you have a 400-megabyte folder of photos or a PDF presentation on your laptop and need it on your phone right now, or you just recorded a video on your phone and want it on your desktop. People usually reach for whatever happens to be at hand—emailing the file to themselves, sending it through a chat app, uploading it to a cloud drive, hunting for a USB cable, or using a brand-locked feature such as Apple AirDrop.

Each workaround carries real friction. Email rejects attachments above a few dozen megabytes. Chat apps silently recompress images and videos, destroying original quality. Cloud drives require accounts, consume storage quotas, take twice as long (upload to a remote data center, then download again), and leave copies sitting on third-party servers long after a one-minute handoff. Cables require physical adapters and platform-specific drivers. Ecosystem tools fail the moment you mix operating systems—for instance, an Android phone with a MacBook, or an iPhone with a Linux workstation.

## Who Its Intended Users Are

QRTunnel targets anyone who regularly moves files across devices of different operating systems and wants speed, privacy, and zero setup on the receiving side:

- **Developers and system administrators** pulling logs, builds, or datasets off laptops or headless servers onto another machine without configuring file-sharing daemons.
- **Everyday cross-platform users** moving photos, documents, and archives between phones and computers regardless of whether they use Linux, macOS, Windows, iOS, or Android.
- **Teams sharing in ad-hoc settings** (a meeting room, classroom, or workshop) where participants only need a camera and a web browser—no app installation and no account creation.

## Why the Problem Exists

Two realities make direct device-to-device transfer harder than it sounds.

First, **devices do not share a universal, frictionless file protocol**. Modern smartphones sandbox applications and do not expose their file systems over the network by default, yet every smartphone ships with two universal capabilities: a camera that reads QR codes and a web browser that speaks standard web protocols.

Second, **networks are built to protect devices, not expose them**. On a home or office Local Area Network (LAN)—the private Wi-Fi or Ethernet network inside a building—devices can usually reach each other directly, provided you know the right numeric address and port. Across the wider internet, however, routers hide private devices behind shared public addresses and block unsolicited incoming connections. So a file-sharing tool must solve two distinct connectivity problems: fast local discovery when both devices share the same network, and safe temporary reachability when they do not.

## How the Project Addresses the Problem Conceptually

QRTunnel combines four straightforward ideas into one cohesive tool:

1. **The Web Browser as a Universal Client:** Instead of forcing the second device to install a dedicated app, QRTunnel serves small, mobile-friendly web pages directly from the host computer. Any device with a browser can download files, bundle multiple files into a single archive, or upload files back.
2. **QR Codes and Short PINs for Effortless Pairing:** Typing a long numeric network address or random web link on a phone keyboard is error-prone. Encoding that link in a QR code turns connection into a single camera scan. A fresh four-digit Personal Identification Number (PIN), displayed only on the host screen, prevents passers-by or anyone guessing the link from accessing the transfer.
3. **Flexible Connectivity with Safe Fallbacks:** Local transfers stay strictly on your private Wi-Fi or Ethernet network for maximum speed and zero external exposure. When you explicitly choose a public mode—for transferring across cellular networks or separate cities—QRTunnel opens a temporary outbound tunnel through a supported relay service (Cloudflare Quick Tunnels, Secure Shell relays such as `localhost.run` and `pinggy.io`, or ngrok). If a chosen public provider cannot connect, it falls back down a defined chain toward another provider or the local network.
4. **Two Separated Control Surfaces:** The computer's owner manages the transfer—selecting files, switching modes, changing ports, viewing history, or stopping the session—through a private control listener reachable only from that same computer. Recipients connect to a completely separate listener that can only log in, view the shared files, download, or upload. Even if a public tunnel exposes the transfer listener to the entire internet, the host's administrative controls remain unreachable from outside.

```mermaid
flowchart LR
    HostUser["Host Owner (Same Computer)"] -->|"Private local control channel"| Admin["Host Dashboard Listener (Loopback Only)"]
    Admin --> Core["Session Coordinator & Transfer Engine"]
    Phone["Recipient Device (Phone / Remote Browser)"] -->|"Scan QR + enter 4-digit PIN"| Recip["Recipient Listener (LAN or Public Tunnel)"]
    Recip --> Core
    Core --> Disk["Local Filesystem & Transfer History"]
```

## Major Features, Capabilities, and System Boundaries

Based on the current v3.9.0 implementation, QRTunnel provides:

- **Three Interfaces:** A unified three-tab desktop web dashboard (**Send**, **Receive**, **History**), an interactive arrow-key terminal file picker with live name filtering, and direct command-line subcommands for sending, receiving, inspecting history, cleaning temporary data, and configuring credentials or hotspot details.
- **Two-Way Transfers:** Send individual files, multiple files, or entire directories; or receive one or many uploaded files directly into a chosen destination directory.
- **On-the-Fly Archive Streaming:** Folders and multi-file selections are packaged into a standard ZIP archive as the download streams over the network, keeping payload memory usage roughly flat regardless of folder size while still telling the browser the exact final byte count up front.
- **Resumable and High-Throughput Downloads:** Single-file downloads support byte-range requests (allowing download managers to resume or fetch chunks in parallel) and use operating-system zero-copy transfer on Linux when available, falling back smoothly to standard buffered reads elsewhere.
- **Integrity Checking and Local Audit History:** Cryptographic checksums are computed as uploaded bytes arrive or cached when downloaded files are read, then stored alongside timestamps, directions, filenames, sizes, and peer addresses in a bounded local database (up to 1,000 recent entries).
- **Automated Temporary Storage Cleanup:** Files selected through the web dashboard are staged in a private temporary folder, kept alive while any active download is still reading them, and purged when the session stops, the process exits, or a later run detects leftover folders from a crashed instance. A dedicated cleanup command is also available.
- **Hotspot Helper:** When starting a public transfer without an active local network connection, QRTunnel can display a saved Wi-Fi QR code so a phone can share its hotspot directly.

Equally important are its **system boundaries**—what QRTunnel intentionally does *not* do:

- It is designed for **short-lived, interactive transfers**, not permanent file hosting or regulated sensitive data storage.
- Direct local-network transfers use **unencrypted HTTP**, and public tunnels **terminate encryption at the third-party relay provider** rather than offering end-to-end encryption between devices.
- Its four-digit PIN **remains valid for the entire share session** until you stop the session or change the share; it is not invalidated after a single use.
- Its packaged ZIP archives are **uncompressed** (stored format) so the exact wire length can be known before reading file contents.
- While older documentation describes a "Smart Mode" that simultaneously exposes both local and public addresses and auto-selects the fastest path, **that automatic routing is not active in v3.9.0**—a user chooses either local-only mode or a public tunnel mode explicitly. Similarly, while the server transmits progress events to authenticated recipient browsers, the current download web page relies on the browser's native download indicator rather than rendering an in-page progress bar.

## What a Typical User Interaction Looks Like

Imagine sending a presentation and a folder of images from a laptop to a phone in the same room:

1. You launch QRTunnel from a terminal. It starts the private dashboard listener and the recipient transfer listener, generates a fresh four-digit PIN, and opens the dashboard in a new browser window.
2. On the **Send Files** tab, you drag the files in, keep the default **LAN** mode (same Wi-Fi network), confirm the port, and click **Share Files**. Behind the scenes, the dashboard uploads your chosen files into a private temporary staging area on your laptop, prepares the QR code, and displays both the QR code and the four-digit code.
3. On your phone, you point the camera at the QR code and tap the link. Your phone's browser opens a simple **Security Check** screen.
4. You type the four-digit PIN shown on your laptop. Once verified, your phone receives a temporary session cookie and loads the **Download Files** page listing each file with its size, a single-file download button, and checkboxes for downloading a selected subset as a ZIP archive.
5. As the download runs, your laptop's dashboard displays live progress, transfer speed, and estimated remaining time. When the transfer finishes, it records an entry in the **History** tab.
6. You click **Stop Transfer & Close** (or press `q` / `Ctrl+C` in the terminal). The server shuts down, revokes the recipient session, notifies the phone that the session has closed, and deletes the temporary staged copies—leaving your original files untouched.

Receiving files follows the mirror image: you switch to **Receive Files**, pick a connection mode, scan the QR code on the phone, enter the PIN, select photos or documents on the phone's **Send Files** page, watch the upload progress bar complete, and receive a confirmation receipt while the laptop saves the files into its receive folder without overwriting existing files of the same name.

## Why a Simpler or Conventional Approach May Be Insufficient

A beginner might reasonably ask: *why not just run a 10-line built-in file server and hand someone the URL?*

A naive server breaks down almost immediately in real-world use:

- **No Access Control:** Anyone on a shared office or café Wi-Fi network can browse and download your files, or—worse—discover administrative actions if they share the same port.
- **No Reachability Outside One Room:** The moment your phone is on cellular data instead of Wi-Fi, a local server address is completely unreachable.
- **Poor Handling of Large Files and Folders:** Building a ZIP archive in memory before sending it crashes the process when a folder exceeds available memory and leaves the user staring at a blank screen with no response. Loading an entire upload into memory before saving it fails the same way.
- **Fragile Uploads and Filename Hazards:** A dropped connection midway through a naive upload can leave half-written garbage files overwriting good data. Untrusted filenames containing path separators or reserved system names can escape the destination folder or break Windows systems.
- **Broken Concurrency and Resource Exhaustion:** Without connection limits, locks, timeouts, and cleanup tracking, two simultaneous users can corrupt shared history logs, delete files still being downloaded, or hang the server indefinitely.
- **No Operational Visibility or Clean Shutdown:** Without live telemetry, integrity checksums, and automatic temporary-file cleanup, users cannot tell whether a large transfer is progressing, whether the received file is intact, or why their disk slowly fills up with leftover copies.

QRTunnel's architecture exists specifically to handle all of these practical realities while remaining small, dependency-light, and easy to run on any desktop operating system.

---

# SECTION B — FOUNDATIONAL CONCEPTS

The concepts below are ordered so that each builds on the ones before it. Reading them in sequence gives you the full mental model behind QRTunnel's design.

```mermaid
flowchart TD
    C1["1. Networks, Addresses & Ports"] --> C2["2. Reliable Byte Streams (TCP)"]
    C2 --> C3["3. Client–Server & HTTP"]
    C3 --> C4["4. NAT & Reverse Tunnels"]
    C3 --> C5["5. QR Codes"]
    C3 --> C6["6. Streaming ZIP Archives"]
    C6 --> C7["7. Streaming, Zero-Copy & Byte Ranges"]
    C3 --> C8["8. Multipart Uploads & Atomic Publishing"]
    C3 --> C9["9. Integrity & Security Primitives"]
    C6 --> C9
    C7 --> C10["10. Concurrency, Locks & Backpressure"]
    C3 --> C11["11. Live Updates (SSE)"]
    C10 --> C11
    C8 --> C12["12. Durable Storage & Crash Recovery"]
    C10 --> C12
```

---

## 1. Computer Networks, Addresses, and Ports

### Problem That Led to Its Existence
When two computers are connected by wires or radio waves, they need a standardized way to identify *which* machine should receive a message and *which* program running on that machine should handle it. Without structured addressing, every program would see every packet meant for every other program on every machine.

### Simple Meaning
Every computer on a network gets a numeric mailing address called an **Internet Protocol (IP) address**. Because a single computer runs many networked programs simultaneously, each program also claims a numbered mailbox at that address called a **port**. The pair *(IP address, port)*—managed through an operating-system handle called a **socket**—uniquely identifies a communication endpoint.

### How It Works From First Principles
An IPv4 address consists of four numbers separated by dots (for example, `192.168.1.10`). Networks divide these addresses into two broad categories:

- **Private addresses** belong to a **Local Area Network (LAN)**—your home, office, or campus Wi-Fi/Ethernet. Ranges such as `192.168.x.x`, `10.x.x.x`, and `172.16.x.x–172.31.x.x` are reserved strictly for local use and cannot be routed across the public internet.
- **Public addresses** are globally unique across the **Wide Area Network (WAN)**—the public internet.

One special address, `127.0.0.1` (the **loopback address**, also named `localhost`), always points back to the very same computer sending the message. Network traffic sent to `127.0.0.1` never leaves the operating system's memory, so no external machine can reach a service listening exclusively there. By contrast, binding a server to `0.0.0.0` tells the operating system to accept incoming connections on *all* available network interfaces (local Wi-Fi, Ethernet, loopback, and virtual adapters).

To decide whether two private addresses live on the same local network, computers combine an IP address with a **subnet prefix** (such as `/24`, meaning the first 24 bits of the 32-bit address identify the shared network, and the remaining bits identify the individual device). Ports range from `1` to `65535`; choosing port `0` asks the operating system to automatically pick any unused ephemeral port.

### Independent Example
Imagine an apartment building at street address `192.168.1.10`. The street address locates the building on the neighborhood road (the LAN). Individual apartments—say `#80` for the web office, `#22` for maintenance—are ports. A resident writing to themselves via an internal building intercom uses `127.0.0.1`, which outsiders on the street can never dial.

### Why It Is Relevant to QRTunnel
QRTunnel relies on address boundaries both to let nearby phones find your laptop and to guarantee that sensitive host controls can never be reached from outside your machine.

### Where and How the Project Uses It
QRTunnel discovers your machine's real LAN IP address and subnet prefix by querying operating-system interface tools first (filtering out virtual container and VPN adapters), falling back to a brief non-sending routing probe and finally hostname resolution. It binds the **recipient listener** to `0.0.0.0` on the configured port (default `6969` via command line and web dashboard, or a random port between `20000` and `60000` when selected in the terminal picker) and binds the **host dashboard listener** exclusively to `127.0.0.1` on an OS-assigned port (`0`).

---

## 2. Reliable Byte Streams and Latency Tuning

### Problem That Led to Its Existence
Physical networks drop packets, reorder them, duplicate them, and deliver them across links of wildly different speeds. Sending a file directly over raw, unreliable packets would produce corrupted documents with missing or scrambled bytes.

### Simple Meaning
The **Transmission Control Protocol (TCP)** sits on top of IP and transforms an unreliable stream of packets into a reliable, ordered, error-checked two-way pipe of bytes. Whatever bytes enter one end emerge at the other end in the exact same order, or the connection reports an error.

### How It Works From First Principles
Before any file data moves, the two endpoints perform a three-step handshake (`SYN`, `SYN-ACK`, `ACK`) to agree on starting sequence numbers and confirm both sides are listening. As bytes flow, each chunk carries a sequence number; the receiver sends acknowledgments (`ACK`) for bytes it received safely, and missing segments are automatically retransmitted.

Two practical subtleties matter for file transfer performance:

- **Connection setup cost:** Creating a brand-new TCP connection for every tiny request forces repeated handshakes and causes TCP to start conservatively slow before ramping up speed. Reusing an open connection for multiple requests avoids that penalty.
- **Small-packet delay (Nagle's algorithm):** To avoid flooding networks with tiny one-byte packets, TCP normally waits briefly to bundle small consecutive writes together. When combined with a receiver's delayed acknowledgments, this bundling can introduce artificial pauses of 40–200 milliseconds on small messages like web headers. Disabling that delay (`TCP_NODELAY`) sends headers immediately while leaving bulk transfers unaffected.

### Independent Example
Sending a 500-page novel by mailing individual numbered postcards requires the recipient to sort the cards, notice missing numbers, and request replacements. TCP handles all of that invisible bookkeeping so your application simply hands over the book and reads it back intact.

### Why It Is Relevant to QRTunnel
Every file download, upload, login check, and live progress update must arrive intact and in order, while small interactive requests (like loading the dashboard or updating status) must feel instantaneous.

### Where and How the Project Uses It
QRTunnel builds its HTTP server on TCP sockets, enforces a 30-second socket timeout so stalled peers cannot tie up resources forever, enables `TCP_NODELAY` on accepted connections to eliminate small-packet lag, and uses a 64-kilobyte output buffer so response headers are flushed cleanly together rather than in fragmented writes.

---

## 3. The Client–Server Model and HTTP

### Problem That Led to Its Existence
Once two programs have a reliable TCP byte pipe, they still need a shared grammar—otherwise neither side knows where a command begins, what file is being requested, how long a message is, or whether an operation succeeded.

### Simple Meaning
The **Hypertext Transfer Protocol (HTTP)** is the universal request–response language spoken by web browsers and web servers. One side—the **client** (such as a phone browser)—sends a structured **request** asking for a resource or submitting data. The other side—the **server** (such as QRTunnel)—replies with a structured **response** containing a numeric outcome code, descriptive metadata, and an optional body.

### How It Works From First Principles
An HTTP request has three parts: a start line (a **method** like `GET` to retrieve or `POST` to submit, plus a path like `/download/report.pdf`), a block of key–value **headers** (metadata such as the host name, content type, or cookies), and an optional **body**.

The server replies with a three-digit **status code** grouped by meaning:
- `2xx` (e.g., `200 OK`, `204 No Content`, `206 Partial Content`): succeeded.
- `3xx` (e.g., `303 See Other`): redirect the browser to another path.
- `4xx` (e.g., `400 Bad Request`, `403 Forbidden`, `404 Not Found`, `409 Conflict`, `411 Length Required`, `413 Payload Too Large`, `416 Range Not Satisfiable`, `429 Too Many Requests`): the client's request was invalid, unauthorized, or rejected.
- `5xx` (e.g., `500 Internal Server Error`, `502 Bad Gateway`, `503 Service Unavailable`, `507 Insufficient Storage`): the server or an upstream tunnel failed or is busy.

A crucial HTTP detail is **body framing**—how the receiver knows where a body ends on a reused connection. The simplest strict mechanism is the `Content-Length` header, which states the exact byte count ahead of time. (An alternative, *chunked transfer encoding*, sends length-prefixed pieces on the fly, though it introduces extra parsing complexity and makes exact size limits harder to enforce.) In **HTTP/1.1**, connections remain open (**persistent connections**) by default so a browser can fetch a page, submit forms, and request assets over the same TCP pipe.

Response headers also tell the browser *how* to treat bytes safely: `Content-Type` identifies the media format (e.g., PDF, PNG, ZIP, HTML), `Content-Disposition: attachment` forces a file download rather than rendering untrusted files inline inside the browser, `X-Content-Type-Options: nosniff` prevents browsers from guessing a different type, and `Cache-Control: no-store` prevents sensitive pages or API responses from lingering in browser caches.

### Independent Example
Ordering at a counter works like HTTP: you state your action and item (`GET /coffee`), mention preferences as headers (`Size: large`), and receive a status (`200`), a label (`Content-Type: beverage`), and the cup (the body). Asking for something off-menu yields `404`; trying to enter a staff-only kitchen yields `403`.

### Why It Is Relevant to QRTunnel
Because every device already owns a web browser that speaks HTTP, QRTunnel needs zero custom client software. Using HTTP/1.1 strictly and correctly keeps downloads, uploads, authentication, and control requests predictable and secure.

### Where and How the Project Uses It
QRTunnel implements an HTTP/1.1 server with a 64-kilobyte write buffer. It strictly requires a single valid `Content-Length` header on bodies (explicitly rejecting chunked `Transfer-Encoding` and duplicate `Content-Length` headers to prevent smuggling or unbounded uploads). It exposes separate **Application Programming Interface (API)** endpoints returning **JavaScript Object Notation (JSON)** for host controls and history, alongside HTML pages, binary downloads, and file-attachment headers for recipients.

---

## 4. Crossing Network Boundaries: NAT and Reverse Tunnels

### Problem That Led to Its Existence
On a private home Wi-Fi network, dozens of devices share a single public IP address owned by the router. When an unsolicited stranger on the internet tries to open a connection to your laptop, the router has no idea which device behind it should receive the traffic—and deliberately blocks it for safety.

### Simple Meaning
**Network Address Translation (NAT)** lets a router rewrite outgoing addresses so multiple private devices can share one public IP address when *they* initiate connections outward. A **reverse tunnel** works around the inbound block: your laptop initiates an *outbound* connection to a publicly reachable relay server and holds it open. Public visitors connect to the relay server, which forwards their requests *backward* down that already-open connection to your laptop.

### How It Works From First Principles
Normal routers maintain a temporary translation table: when your laptop visits a website, the router records the mapping so the website's reply comes back to your laptop. Unsolicited inbound connections match no table entry and are dropped.

```mermaid
sequenceDiagram
    participant Laptop as Host Laptop (Behind NAT)
    participant Relay as Public Relay Server
    participant Phone as Remote Phone (Cellular Data)

    Note over Laptop,Relay: Step 1: Outbound connection succeeds through NAT
    Laptop->>Relay: Open persistent encrypted tunnel (outbound)
    Relay-->>Laptop: Assign temporary public HTTPS URL

    Note over Phone,Laptop: Step 2: Incoming requests travel back through tunnel
    Phone->>Relay: HTTPS request to temporary public URL
    Relay->>Laptop: Forward HTTP request over open tunnel
    Laptop-->>Relay: HTTP response (file bytes)
    Relay-->>Phone: HTTPS response to phone
```

Three properties of reverse tunnels are essential to understand:
- **Public address with Transport Layer Security (TLS):** The relay gives your laptop a temporary public `https://` address, encrypting traffic between the remote browser and the relay.
- **Trust boundary (TLS termination):** Because the relay unwraps the HTTPS connection before forwarding plain HTTP to your local port, **the relay provider can technically observe unencrypted traffic passing through it**—this is called *TLS termination at the provider*, distinct from end-to-end encryption.
- **Host identity verification:** When tunneling via **Secure Shell (SSH)**—a cryptographic protocol for secure remote connections—the client verifies the relay's server identity against a locally trusted host-key file (`known_hosts`). Accepting unknown keys blindly would allow an attacker to intercept the tunnel.

### Independent Example
Suppose you live inside a secured apartment complex where the front desk blocks random visitors from ringing your apartment directly. Instead, you call a trusted concierge desk down the street and keep the phone line open. Anyone with a temporary extension number calls the concierge, who relays messages over your open line.

### Why It Is Relevant to QRTunnel
Whenever the sender and receiver are not on the same Wi-Fi network—say, transferring from an office PC to a phone on cellular data—direct LAN addressing fails. Reverse tunnels make the transfer reachable anywhere with zero router configuration or port forwarding.

### Where and How the Project Uses It
QRTunnel supports three public tunnel backends managed as child processes or library agents, each with defined fallback sequences:
- **Cloudflare Quick Tunnels** (via the `cloudflared` binary): waits for both a `trycloudflare.com` URL and an edge-registration signal (20-second timeout); falls back to SSH, then LAN.
- **SSH Tunnels** (via OpenSSH): connects with strict host-key verification and non-interactive batch mode to `localhost.run`, then `pinggy.io` on port 443 (12 seconds each); falls back to Cloudflare, then LAN. If no default SSH key exists, it generates a local key pair.
- **ngrok** (via the `pyngrok` wrapper around the local `ngrok` binary): requires a user authtoken (never prompts during a web transfer), insists on an HTTPS URL, reference-counts shared background agents, and falls back directly to LAN if unavailable.

QRTunnel never silently downloads tunnel executables from the internet; if `cloudflared` or `ngrok` is missing, it reports installation instructions instead.

---

## 5. Visual Addressing: Quick Response Codes

### Problem That Led to Its Existence
Even once a computer has a reachable address—such as `http://192.168.1.10:6969` or `https://random-words.trycloudflare.com`—typing it accurately on a mobile keyboard is tedious and error-prone.

### Simple Meaning
A **Quick Response (QR) code** is a two-dimensional grid of dark and light squares that encodes short text—most commonly a **Uniform Resource Locator (URL)**, the address of a web page—so a smartphone camera can read it in a fraction of a second.

### How It Works From First Principles
Every QR code includes three large corner finder squares so a camera can determine orientation and perspective even when tilted. The remaining cells encode data bits alongside **error-correction bits** (mathematical redundancy) so the code remains scannable even if slightly blurred, glared, or partially obstructed. A lower error-correction level keeps the grid sparser and easier to scan from a laptop screen or terminal window.

A QR code can be rendered in two ways depending on the medium:
- **Text-grid rendering** prints Unicode block characters directly in a terminal window.
- **Scalable Vector Graphics (SVG)** emits crisp mathematical rectangles inside an HTML page so the code stays razor-sharp at any display size without needing image libraries or temporary picture files.

### Independent Example
Boarding passes encode a passenger reference in a QR code so a gate scanner reads it instantly without a clerk typing an alphanumeric string by hand.

### Why It Is Relevant to QRTunnel
Pairing a laptop and a phone with zero typing is the central usability promise of the project. QR codes also serve a second purpose here: encoding Wi-Fi hotspot credentials (`WIFI:...`) so a phone can join a network cleanly when local Wi-Fi is unavailable.

### Where and How the Project Uses It
The project generates both terminal text QR codes (with a `--no-qr` option to print only the link in automated or compact terminals) and inline SVG QR graphics displayed on the host dashboard. Separately, the interactive hotspot setup stores network details and renders a standard Wi-Fi QR code when starting a public CLI transfer without a LAN address.

---

## 6. File Packaging Without Waiting: Streaming Archives

### Problem That Led to Its Existence
HTTP transfers one response body per request. If a user selects ten files or an entire nested folder, the browser needs either ten separate downloads—losing folder structure—or one bundled archive file. Naively assembling that archive in memory before sending a single byte causes catastrophic delays and crashes with out-of-memory errors on large folders.

### Simple Meaning
The **ZIP archive format** packs multiple files and folders (along with their relative paths and integrity checks) into a single file. A **streaming ZIP writer** sends that archive piece by piece directly from disk to the network as it goes, never holding the whole archive in memory at once.

### How It Works From First Principles
A ZIP file has a remarkably stream-friendly layout consisting of three regions:

```mermaid
flowchart LR
    E1["File 1: Local Header + Raw Bytes + Data Descriptor"] --> E2["File 2: Local Header + Raw Bytes + Data Descriptor"]
    E2 --> CD["Central Directory (Index of all entries, offsets & CRCs)"]
    CD --> EOCD["End of Central Directory (Optional Zip64 records)"]
```

1. **Per-entry sequence:** Each file begins with a small **local header** (name, version, flags), followed by the file's bytes, followed by a tiny **data descriptor** containing its finalized checksum and size. Using a data descriptor allows writing the local header *before* reading the file.
2. **Compression vs. stored mode:** Most ZIP tools compress each file, which shrinks size—but makes it impossible to know the final archive byte count before compressing every file. Using **stored mode (compression method 0, no compression)** sacrifices compression so that every entry's output size equals its exact input file size on disk.
3. **Central directory and End of Central Directory:** After all files are streamed, the writer appends an index listing every file's name, byte offset, size, and **Cyclic Redundancy Check 32-bit (CRC-32)**—a fast checksum that detects accidental corruption during transit—followed by a footer summarizing the archive.
4. **Zip64 extensions:** Classic 32-bit ZIP fields overflow at roughly 4 gigabytes (or 65,535 entries). **Zip64** widens those numeric fields to 64 bits automatically whenever a file, archive offset, total size, or entry count exceeds the 32-bit ceiling.

### Independent Example
Shipping ten boxed books as one shipment with a packing list placed on top at the end lets packers tape and load Box 1 onto the truck immediately—without waiting to pack Box 10 in a giant warehouse first—while still knowing the exact total truck weight from the sum of the ten box weights.

### Why It Is Relevant to QRTunnel
Users routinely share multi-gigabyte folders. Pre-computing a **manifest** (the ordered list of entries and exact formula-derived byte total) lets QRTunnel send an exact HTTP `Content-Length` header immediately so browsers show an accurate progress bar, while keeping payload memory around a single small read buffer instead of gigabytes.

### Where and How the Project Uses It
QRTunnel builds one verified archive manifest per download request—preserving empty directories, skipping nested symbolic links (shortcuts that could escape the shared folder), disambiguating colliding or platform-unsafe names (such as Windows-restricted characters), and recording each file's identity metadata. It then streams stored-mode UTF-8 entries in 1-megabyte chunks, computing CRC-32 on the fly, verifying each file did not change during reading, and emitting Zip64 records automatically past 32-bit limits.

---

## 7. Moving Large Files Without Exhausting Memory: Streaming, Zero-Copy, and Byte Ranges

### Problem That Led to Its Existence
Even for a single large file, two bottlenecks appear quickly: copying gigabytes of data repeatedly through application memory wastes CPU and Random Access Memory (RAM), and any network hiccup forces a user to restart a download from byte zero.

### Simple Meaning
**Chunked streaming** reads and sends a file in fixed-size slices (say, 1 megabyte at a time) so the first byte leaves immediately (**low Time to First Byte, or TTFB**) and memory stays flat. **Zero-copy transfer** lets the operating system kernel move bytes straight from the file cache to the network card without bouncing them through the program's memory at all. **Byte-range requests** let a client ask for only a specific slice of a file (for resuming or parallel downloading).

### How It Works From First Principles
Normally, reading a file and writing it to a socket crosses the boundary between **kernel space** (the operating system) and **user space** (your program) twice per chunk: disk → kernel buffer → program buffer → kernel socket buffer → network. On Linux, the `sendfile` system call tells the kernel to transfer directly from the open file descriptor to the network socket descriptor, eliminating the trip into program memory and reducing processor overhead. Because some special filesystems or platforms do not support `sendfile`, well-engineered servers catch those specific errors and seamlessly fall back to standard chunked reading and writing from the exact byte already sent.

To support **partial downloads and resumption**, HTTP defines:
- **`Range: bytes=start-end`**: requests only that inclusive byte slice. The server replies `206 Partial Content` with `Content-Range`, or `416 Range Not Satisfiable` if the range falls outside the file.
- **`ETag` (Entity Tag) and `If-Range`**: an identifier tied to the exact file version. If the file changed on disk since the client started downloading, `If-Range` tells the server to send the entire fresh file (`200 OK`) instead of stitching together mismatched halves.

### Independent Example
Moving water with a bucket brigade (disk → you → pipe) works, but connecting a direct hose from the tank to the garden (zero-copy) wastes far less effort. Marking page numbers on a book fax lets you re-request only pages 41–60 if the phone line blips instead of resending pages 1–100.

### Why It Is Relevant to QRTunnel
Phones frequently drop connections mid-download, and desktop download accelerators open several parallel byte-range connections to saturate fast Wi-Fi links. Meanwhile, streaming starts moving data within milliseconds even for multi-gigabyte videos.

### Where and How the Project Uses It
Single-file downloads open only regular files, compute a version-based `ETag` from file metadata (device, inode, size, and timestamps), honor `Range` and `If-Range`, and transfer in 1-megabyte chunks using Linux `sendfile` with automatic buffered fallback. A bounded in-memory range tracker merges overlapping or adjacent completed byte ranges per recipient and file version so parallel download streams report unified progress and record a single completion entry in history only after every byte of the file has actually been written.

---

## 8. Receiving Multiple Files Safely: Multipart Encoding and Atomic Publication

### Problem That Led to Its Existence
When a web browser uploads several files at once in a single `POST` request, all those files share one continuous TCP stream. The server needs an unambiguous way to split the stream back into separate files *without* loading the entire upload into memory, and without leaving half-written or maliciously named files inside the user's real destination folder.

### Simple Meaning
**Multipart form data** is an HTTP body format that concatenates multiple fields and files separated by a unique marker string called a **boundary**. **Staging and atomic publication** means writing each incoming file to a hidden temporary folder first, validating the entire request succeeded, and only then linking or renaming the finished files into the destination folder.

### How It Works From First Principles
A request header declares `Content-Type: multipart/form-data; boundary=---abc`. Inside the body, each file part starts with `--` plus the boundary, its part headers (including the filename), a blank line, the raw file bytes, and finally a closing marker `--<boundary>--` at the very end. A **streaming parser** scans chunks as they arrive from the network and writes each part's bytes straight to a private temporary file on disk—never holding the whole upload in RAM.

Two safety mechanisms make publication reliable:
- **Filename normalization:** Uploaded filenames come from an untrusted remote client. A server must strip directory paths (so `../../important` cannot escape the folder), reject control characters or reserved device names (such as `CON`, `NUL`, or `COM1` on Windows), enforce safe byte lengths, and avoid silently overwriting existing files (for example, appending ` (1)`, ` (2)` on collision).
- **Same-filesystem atomic commit and rollback:** Creating the temporary folder *inside* the destination directory keeps temporary and final paths on the same disk partition. Moving or hard-linking the completed file into place becomes an instant metadata operation rather than a slow copy. If any file in a multi-file batch fails to publish, only the files created by *that* batch are removed, leaving pre-existing user files untouched.

### Independent Example
A mailroom puts incoming parcels into a locked receiving cage while inspecting labels and checking that the entire delivery crate arrived undamaged. Only after the manifest checks out are parcels wheeled onto the office shelves—and never stamped over an existing parcel with the same label.

### Why It Is Relevant to QRTunnel
In **Receive** mode, a phone uploads arbitrary batches of photos or documents over potentially flaky Wi-Fi. In **Send** mode via the web dashboard, the user's own browser uploads selected files into the server's private staging directory using the exact same multipart pipeline.

### Where and How the Project Uses It
QRTunnel enforces a strict `Content-Length` ceiling (64 gigabytes) and file-count limit (4,096 files), parses multipart data strictly in 256-kilobyte chunks into private temporary files (with a 1-megabyte write buffer), verifies the closing boundary actually arrived, normalizes filenames, and commits files using atomic hard-linking on Unix-like systems (or renaming on Windows) with automatic numbered deduplication and rollback on failure.

---

## 9. Cryptographic Integrity and Authentication

### Problem That Led to Its Existence
Even a well-behaved file server faces three distinct threats: corrupted bytes in transit or on disk, unauthorized strangers accessing files or host controls, and malicious text (such as crafted filenames) executing unintended actions inside a user's browser.

### Simple Meaning
This layer combines three families of protection:
1. **Integrity checking** verifies bytes were not altered using a digital fingerprint.
2. **Authentication and isolation** ensure only someone holding the secret code can transfer files, and only the host machine can control the server.
3. **Output sanitization** ensures untrusted text (like filenames) is displayed strictly as harmless text rather than executable web markup.

### How It Works From First Principles

- **Cryptographic Hashing (SHA-256):** Unlike CRC-32 (which catches accidental noise), a **Secure Hash Algorithm 256-bit (SHA-256)** digest produces a 64-character hexadecimal fingerprint where changing even a single bit completely scrambles the output, and forging a matching file is computationally infeasible. Computing it *as bytes stream in* avoids a second full pass over the disk.
- **Unpredictable Secrets (CSPRNG):** Ordinary random number generators are predictable if an attacker observes past output. A **Cryptographically Secure Pseudo-Random Number Generator (CSPRNG)** draws entropy from the operating system to pick unpredictable four-digit PINs and long random session tokens.
- **Constant-Time Comparison:** Comparing two strings character-by-character stops at the first mismatch, leaking timing hints about how many leading characters matched. A constant-time comparison (provided by **Hash-based Message Authentication Code (HMAC)** utilities) checks every byte regardless of where a mismatch occurs.
- **Rate Limiting:** A four-digit PIN has only 10,000 possibilities, so without throttling, an automated script could guess it in seconds. Tracking recent failed attempts in a sliding time window (and locking out further attempts temporarily) turns brute-force guessing impractical.
- **Session Cookies:** Asking users to re-type the PIN on every file download would be painful. After one successful login, the server issues a long random token inside an HTTP **cookie** marked:
  - `HttpOnly` (hidden from browser JavaScript, limiting token theft),
  - `SameSite` (restricts browsers from attaching the cookie to requests triggered from unrelated websites, defending against **Cross-Site Request Forgery, or CSRF**), and
  - `Secure` (sent only over encrypted HTTPS when behind a matching HTTPS tunnel).
- **Dual-Listener Isolation & Origin Checks:** Separating host controls onto a loopback-only port (`127.0.0.1`), checking the `Host` header, requiring a separate `SameSite=Strict` admin cookie, and requiring an exact `Origin` header match on state-changing `POST` requests prevents both external network access and hidden-form CSRF attacks from other browser tabs.
- **Escaping Against Cross-Site Scripting (XSS):** If a file is named `<script>...</script>.txt` and inserted raw into an HTML page, a browser could execute that text as JavaScript (**Cross-Site Scripting, or XSS**). Escaping special characters (`<`, `>`, `&`, quotes) turns markup into inert plain text.

### Independent Example
Checking a PIN with a locked keypad that pauses after five wrong tries illustrates rate limiting. Showing a stamped wristband after entering a venue illustrates session cookies. Keeping the building's master breaker box inside a keycard-only basement room instead of the public lobby illustrates dual-listener isolation.

### Why It Is Relevant to QRTunnel
Short four-digit PINs are easy for humans to type on phones, which means QRTunnel must compensate with CSPRNG generation, constant-time checks, strict rate limiting, short-lived revocable cookies, and complete separation between recipient traffic and host controls.

### Where and How the Project Uses It
- **Recipient login** uses a CSPRNG four-digit PIN, constant-time comparison, a 60-second sliding lockout after 5 failures per socket peer (or 50 across the entire share), a cap of 256 active tokens, and 24-hour cookies revoked instantly when the share changes or closes. Notably, QRTunnel identifies peers by their actual socket address rather than trusting spoofable forwarding headers—meaning remote clients arriving through the same public relay share a rate-limit bucket, a deliberate security trade-off.
- **Host dashboard** binds exclusively to `127.0.0.1`, verifies `Host`, checks `qrtunnel_admin` cookie on API reads, and checks both cookie and exact `Origin` on API mutations.
- **Integrity** computes SHA-256 on the fly during uploads and caches download checksums keyed by resolved path and file identity (invalidating automatically whenever size or timestamps change).
- **XSS defense** escapes filenames, errors, workspace names, and embedded state JSON on the server, and escapes dynamic values again inside dashboard JavaScript.

---

## 10. Serving Many Users Safely: Concurrency, Locks, and Backpressure

### Problem That Led to Its Existence
A single-threaded server that handles one request at a time freezes completely whenever a slow phone downloads a large movie: nobody else can log in, check status, or click **Stop**. Yet allowing unlimited parallel threads reading and writing shared variables causes corrupted state, race conditions, and exhausted memory or sockets.

### Simple Meaning
**Concurrency** lets multiple operations make progress overlapping in time using **threads** (independent execution paths sharing the same process memory). **Locks** ensure only one thread alters delicate shared data at a time. **Backpressure** sets strict upper limits on active work and queues so heavy load degrades gracefully instead of crashing the program.

### How It Works From First Principles
A **race condition** occurs when two threads read and modify shared state at overlapping moments—for example, Thread A clicks "Stop and delete staged files" while Thread B is halfway through sending one of those files. Four patterns prevent such bugs:

- **Mutual exclusion locks (and re-entrant locks):** A lock acts as a baton; only the thread holding it may enter a critical section (such as swapping active listeners or editing authentication records). Re-entrant locks allow the same thread to safely re-acquire a lock it already holds across nested helper steps.
- **Reader leases and deferred deletion:** Instead of deleting temporary staged files immediately when a share changes, each active download acquires a **lease** (increments a reference count). Switching shares marks the old folder *retired*; deletion occurs only when the last reader drops its lease (count reaches zero).
- **Bounded pools and coalescing queues:** A **semaphore** limits how many simultaneous operations may enter a lane (e.g., file transfers vs. live event streams). Keeping specialized lanes smaller than the total client limit ensures control requests (like clicking Stop) can still get through during heavy downloads. For progress updates, a bounded **coalescing queue** replaces stale intermediate updates (e.g., "12%", "13%") with the latest ("14%") while guaranteeing a critical `close` event is never dropped.
- **Single-flight deduplication:** If four clients request the checksum of the same large uncached file simultaneously, the first thread computes it and stores a placeholder promise; the other three wait for that single result rather than reading the disk four times in parallel.
- **Heartbeats and watchdogs:** To detect a host browser window that was killed or abandoned without pressing Stop, the page sends tiny periodic **heartbeat** pings. A background **watchdog** thread checks elapsed silence—waiting patiently if a transfer is still active—and shuts down cleanly once the timeout passes.

### Independent Example
A library desk lets patrons check out books (readers) while librarians retire old editions. Instead of ripping a book out of a reader's hands, the librarian stamps it *withdrawn* and recycles it only after the last checked-out copy returns (reader leases). A sign-in queue with separate fast lanes for urgent returns prevents big pickups from blocking the desk (bounded channels).

### Why It Is Relevant to QRTunnel
Real transfers overlap constantly: a download accelerator opens four parallel streams while the host clicks **History** or switches ports, or a slow phone stays connected while the owner closes the dashboard.

### Where and How the Project Uses It
QRTunnel limits total concurrent HTTP clients to `48`, reserving at most `16` slots for file transfers/staging and `8` slots for live event streams so control requests always retain headroom. State transitions serialize under a transition lock, staged directories use reader leases for safe retirement, checksum calculations use single-flight deduplication backed by a 2,048-entry cache, and per-subscriber event queues cap at `64` items with progress coalescing and guaranteed close delivery. The host dashboard sends heartbeats every `1.5` seconds; the watchdog closes idle sessions after `60` seconds of silence once no transfers are active.

---

## 11. Live Updates Over the Web: Server-Sent Events

### Problem That Led to Its Existence
The host dashboard wants to show live transfer speed, percentage, newly received files, and session closure the instant they happen. Repeatedly asking the server "anything new yet?" every 100 milliseconds (**polling**) wastes CPU, bandwidth, and connections—especially when nothing is changing.

### Simple Meaning
**Server-Sent Events (SSE)** is a standard HTTP feature where the client opens one long-lived `GET` request and the server keeps the response open, pushing small text messages downstream whenever new information is ready.

### How It Works From First Principles
Unlike two-way chat protocols (such as WebSockets), SSE is intentionally **one-way (server → browser)** and runs over plain HTTP using `Content-Type: text/event-stream`. Each pushed event is a short text block containing an optional sequence `id:`, an `event:` name (such as `progress` or `close`), and a JSON `data:` line terminated by a blank line.

When nothing happens for a second or two, the server sends a harmless comment line (`: keepalive`) so neither the browser nor intermediate proxies think the connection died silently. A clean startup pattern is **snapshot-then-stream**: upon subscribing, the server immediately sends the current state snapshot inside the same locked step that registers the client's queue, ensuring no update can slip through the crack between "initial load" and "subscribing to live events."

### Independent Example
Instead of calling a radio station every ten seconds to ask if the traffic report is out (polling), you leave your radio tuned to the station (SSE) and hear announcements the instant they air.

### Why It Is Relevant to QRTunnel
Host telemetry and shutdown notifications are strictly one-way from the server to the browser, making SSE dramatically simpler than adding a WebSocket protocol library.

### Where and How the Project Uses It
The host dashboard subscribes to a live SSE stream delivering initial state, state transitions, progress updates (throttled to at most four updates per second on the server's terminal/progress reporter), newly uploaded files, and shutdown signals, with 1-second keepalives. Authenticated recipient browsers also have a live SSE stream endpoint: the server pushes progress and close events, though the recipient web page currently watches only the `close` event—backed up by a 3-second polling check against a public status endpoint so the "Session Closed" overlay still appears even if the SSE stream drops.

---

## 12. Surviving Restarts and Crashes: Durable Local Storage and Lifecycle Cleanup

### Problem That Led to Its Existence
Variables in memory vanish the instant a program exits. Yet QRTunnel must remember a few things across runs—saved credentials, hotspot settings, and recent transfer history—and must reclaim leftover temporary files if the computer loses power or the process is killed abruptly.

### Simple Meaning
**Durable storage** writes data safely to disk so crashes or simultaneous runs cannot leave half-written, corrupted files. **Lifecycle cleanup** ties temporary folders to the life of the process that created them and sweeps away orphans on future startups.

### How It Works From First Principles
Four storage and reliability ideas work together:

- **Atomic file replacement and advisory file locks:** Editing a configuration file directly in place risks truncating it to zero bytes if the program crashes mid-write. Instead, the writer acquires an **advisory lock** (a cross-process mutex managed by the operating system), writes the complete new content into a temporary sibling file, flushes it to disk (`fsync`), and atomically swaps it over the old file. Other processes see either the complete old file or the complete new file—never half of each.
- **Embedded relational database (SQLite):** For growing append-heavy records like transfer logs, rewriting an entire JSON file on every transfer is slow and fragile under concurrency. **SQLite** stores tables inside a single local file with **Atomicity, Consistency, Isolation, Durability (ACID)** transactions—meaning multiple operations succeed together or leave the database unchanged—using **Structured Query Language (SQL)** without running a separate database server.
- **Schema versioning and cursor pagination:** Recording a version number inside the database (`user_version`) lets the program automatically initialize tables and run one-time migrations (such as importing an older JSON history file) safely even if two processes start at the same time. Fetching logs with a **cursor** (asking for rows whose sequence number is older than the last row seen) stays fast and consistent even as new transfers arrive, while **bounded retention** trims the oldest rows so the database never grows forever.
- **Process-aware garbage collection:** Operating systems assign each running program a numeric **Process Identifier (PID)**. By writing the owning PID inside each temporary staging directory, future startups can ask the operating system whether that owner is still alive—cleaning up dead owners' leftovers without accidentally deleting files belonging to a second QRTunnel session running in another terminal.

### Independent Example
Replacing a printed catalog safely means printing the whole new edition in the back room, verifying every page, and swapping the stack onto the front counter in one motion—while ignoring drafts still stamped with an active editor's desk number.

### Why It Is Relevant to QRTunnel
Users may run multiple QRTunnel sessions at once, kill a terminal abruptly, or expect their saved settings and transfer history to survive restarts safely across Windows, macOS, and Linux.

### Where and How the Project Uses It
- **Settings** (ngrok token and hotspot credentials) live in a private JSON file guarded by cross-process file locks and atomic temp-file replacement inside a user-only directory.
- **Transfer history** lives in a private SQLite database (`user_version = 1`), automatically migrating up to 1,000 recent entries from any legacy JSON history file on first access, enforcing a 1,000-row retention cap on every insert, and serving cursor-paginated views to the **History** tab.
- **Staging cleanup** stamps each Web UI staging directory with its owner PID. On normal exit or stop, QRTunnel deletes retired unleased directories immediately. On every startup (and via the manual cleanup command), it inspects the staging root, skips symbolic links and paths outside that root, leaves live owners (and recent unmarked directories under 15 minutes old) alone, and reclaims orphaned space.

---

# Conceptual Self-Assessment

Answer each question in your own words before checking the brief review notes below.

1. **Network Boundaries:** Why does QRTunnel bind its host dashboard to `127.0.0.1` instead of `0.0.0.0`, even though both listeners live inside the same running program?
2. **Reverse Tunnels & Trust:** How can a laptop behind a home router accept connections from a phone on cellular data, and why is a public tunnel *not* considered end-to-end encrypted?
3. **Streaming Archives:** What single design choice allows QRTunnel's ZIP generator to send an exact `Content-Length` header *before* reading file contents while keeping payload memory nearly flat? What trade-off does that choice impose?
4. **Upload Safety:** Why does QRTunnel write incoming uploaded files to a hidden temporary directory *inside* the destination folder before making them visible under their final names?
5. **Security Trade-Off:** Why does ignoring forwarded client-IP headers improve security when using a reverse tunnel, and what side effect does it have on rate limiting?
6. **Concurrency:** Suppose the host switches shared files while a phone is halfway through downloading an old staged file. How do reader leases prevent the download from failing abruptly?
7. **Live Updates & Resilience:** Why does the host dashboard combine an initial snapshot with a Server-Sent Events stream, and why does the stream send periodic keepalive comments?

---

### Brief Review Notes (Check Your Understanding)

1. `127.0.0.1` restricts the dashboard to traffic originating on the same machine, so neither LAN peers nor public tunnel traffic can reach administrative controls even if they discover the port.
2. The laptop opens an *outbound* connection through NAT to a relay server, which forwards inbound public requests back down that tunnel. Because the relay decrypts HTTPS before forwarding HTTP to the laptop, the relay can inspect the traffic.
3. Storing entries uncompressed (method `0`) means each entry's archive size equals its exact file size on disk, enabling deterministic upfront size calculation. The trade-off is larger transfers when sharing compressible files (like text or logs).
4. Keeping temporary files on the same filesystem lets the server validate the full multipart stream first and then publish each file atomically without copying, rolling back only that batch if publication fails and keeping incomplete data out of sight.
5. Untrusted clients can spoof forwarding headers to bypass per-client rate limits. Using the actual socket peer prevents spoofing, at the cost of making remote clients behind the same relay share one failed-attempt budget.
6. The active download holds a lease count on the old staging directory. Switching shares marks the old directory retired rather than deleting it immediately, so cleanup runs only after the last active reader finishes.
7. Taking the snapshot under the same lock that registers the subscriber queue guarantees no updates are missed between loading initial state and receiving live events. Keepalive comments reassure browsers and proxies that an idle connection is still healthy.

