# F6d-2 — TCI server: scope & plan

Goal: an ExpertSDR-compatible **TCI server** inside sdr-for-linux, so third-party
software keys CW, decodes digital modes and runs skimmers against our radio —
Richard's concrete clients: **Decodium** (digital modes, needs RX+TX audio over
TCI), **SDC connectors** (UT4LW; CW keyer, skimmer, spots), contest loggers.
All phases (2a–2e) are implemented; the per-phase live-verification narration
was removed (last full version: commit d889fde). Not implemented and not
planned (issue #11, closed 2026-09-28 — no client of ours uses them): the
LINE_OUT stream and live callsign correction in `cw_msg`.

## The protocol (official spec, read first-hand)

Source of truth: **"TCI Protocol.pdf" ver. 2.0, 12 Jan 2024**, Expert
Electronics, github.com/ExpertSDR3/TCI (MIT). Read in full 2026-07-10; the
local copy lives outside the repo (452 kB, 41 pp) — re-download from upstream
if needed. **"TCI Protocol 2.1.pdf" (September 2026, 50 pp; repo commit
6cbccdd7 of 2026-10-22)** supersedes it: `CHANNEL_COUNT` → `CHANNELS_COUNT`
(the old name is still accepted), a `count` word in the Stream header (done,
issue #43 — "Streams" below and the "Family extension" paragraph), new
notifications and controls (issues #44, #45). Audited 2026-10-24; the Stream
chapter re-read first-hand 2026-10-31.

- **Transport:** WebSocket server (full duplex over TCP). *Text frames* carry
  ASCII commands `name:arg1,arg2;` (case-insensitive, reserved chars `:,;`);
  *binary frames* carry audio/IQ blocks. The server pushes every state change
  to all clients (no polling); clients are synchronized by the server.
- **Command classes:** initialization (sent on connect: `VFO_LIMITS`,
  `IF_LIMITS`, `TRX_COUNT`, `CHANNEL_COUNT`, `DEVICE`, `RECEIVE_ONLY`,
  `MODULATIONS_LIST`, `PROTOCOL:<name>,<ver>`, `READY;`), bidirectional
  (`DDS` center freq, `IF` offset-in-panorama, `VFO`, `MODULATION`, `TRX`
  (arg3 `tci` = TX audio source!), `TUNE`, `DRIVE`, `TUNE_DRIVE`, `RIT/XIT`,
  `SPLIT_ENABLE`, `RX_FILTER_BAND`, `CW_MACROS_SPEED/_DELAY`,
  `CW_KEYER_SPEED`, `VOLUME`, `MUTE`, `RX_MUTE`, `AGC_MODE/GAIN`,
  `RX_NB/BIN/NR/ANC/ANF/APF/DSE/NF_ENABLE`, `SQL_ENABLE/LEVEL`, `LOCK`,
  `DIGL_OFFSET`, `DIGU_OFFSET`, `MON_VOLUME`, `MON_ENABLE`…), unidirectional
  (`TX_ENABLE`, `SPOT`/`SPOT_DELETE`/`SPOT_CLEAR`, `IQ_SAMPLERATE`
  48/96/192/384k, `AUDIO_SAMPLERATE` 8/12/24/48k, `IQ_START/STOP`,
  `AUDIO_START/STOP`, `LINE_OUT_*` incl. recorder,
  `AUDIO_STREAM_SAMPLE_TYPE` (int16/24/32/float32, default float32),
  `AUDIO_STREAM_CHANNELS` (1/2), `AUDIO_STREAM_SAMPLES` (100–2048),
  `TX_STREAM_AUDIO_BUFFERING` (50–500 ms, default 50)), notifications
  (`TX_FREQUENCY`, `TX_FOOTSWITCH`, `RX_CLICKED_ON_SPOT`, `KEYER` (straight
  key with per-character ms timing), `RX_SENSORS_ENABLE`/`RX_CHANNEL_SENSORS`
  (S-meter dBm), `TX_SENSORS_ENABLE`/`TX_SENSORS` (mic dBm, RMS W, **peak W**,
  SWR), `VFO_LOCK`, `APP_FOCUS`/`SET_IN_FOCUS`).
- **CW:** `cw_macros:<trx>,<text>;` queues text on air (`|SK|` = merged abbrev,
  `>`/`<` = ±5 WPM inline, `^~*` escape `:,;`); `cw_terminal:true;` holds TX
  after the queue drains (`cw_macros_empty;` notifies); `cw_macros_stop;`
  aborts. `cw_msg:<trx>,<prefix>,<callsign>,<suffix>;` additionally allows
  **live callsign correction** while sending (`cw_msg:<newcall>;` until the
  callsign is on air, then `callsign_send:<final>;`), `$2` = repeat callsign.
  CW_MSG preempts CW_MACROS; the CW queue and speed belong to the server.
- **Streams (binary):** fixed header `{u32 receiver, sample_rate, format,
  codec=0, crc=0, length /*samples*/, type, channels, count, reserv[7]}` +
  payload (2.1: `count` is "a packet counter incremented for each packet
  within a stream … kept separately for the RX audio stream and the TX_CHRONO
  stream and is reset when switching between TX and RX. The header is still
  64 bytes"; before 2.1 the word was the first of `reserv[8]`).
  `type`: IQ=0, RX_AUDIO=1, TX_AUDIO=2, **TX_CHRONO=3**, LINEOUT=4.
  RX audio duplicates IQ flow but with client-set rate/format/blocksize; in
  DIGL/DIGU 2 ch = complex, 1 ch = real. **TX audio is server-paced:** the
  server emits TX_CHRONO with `length` samples requested; the client answers
  with a TX_AUDIO_STREAM block (silence/no answer allowed). Per-rate default
  block sizes 48k→2048 … 8k→256; client may lower (≥10 ms recommended).
- **Server etiquette:** parameter changed by server or a client is
  monopolized for 200 ms; ExpertSDR3 always outranks clients. Announce via
  `PROTOCOL:ExpertSDR3,1.9;` — clients key on that name, keep it verbatim
  (piHPSDR does the same).

## Implementation

`src/tci_server.[ch]` is own code on the piHPSDR libwebsockets pattern —
piHPSDR's `src/tci.c` @974acba was the reference, not an import (it is welded
to piHPSDR globals). Distro dependency: **libwebsockets** (packaged on
Arch/Debian/Fedora; platform-library category — do not vendor). Default port
40001.

### Transports (issue #46, 2026-10-27)

TCI is WebSocket, and WebSocket is framing over any reliable byte stream, so
the server has **two listeners in one lws context** (`LWS_SERVER_OPTION_
EXPLICIT_VHOSTS`, one `lws_create_vhost()` each, the same protocol table and
idle policy on both — those `lws_context_creation_info` members are
VHOST-scoped, the context itself only carries uid/gid). Clients on either
transport are served by the same service thread and the same 500 ms state
tick (gate: a `vfo` set from a TCP client is broadcast to a socket client).

- **Unix socket** (`TciListen.unix_on`, default on): `LWS_SERVER_OPTION_
  UNIX_SOCK`, `iface` = the path, `port` 0. Default path
  `$XDG_RUNTIME_DIR/sdr-for-linux/tci.sock` (GLib `g_get_user_runtime_dir()`;
  expanded at start, the pref stores only an override — `/run/user/<uid>`
  differs per machine). The app creates the directory 0700; lws creates the
  file 0660 (its `unix_socket_perms` feature treats uid/gid −1 as set) and
  the server chmods it to **0600** right after bind; lws unlinks it on
  `lws_context_destroy`. ⛔ lws does NOT copy `info->iface` — the vhost keeps
  the pointer (`vhost.c: vh->iface = info->iface`) and `unlink()`s it at
  destroy, so the server passes its OWN static copy of the path, never the
  caller's string (the GUI frees its expanded path right after
  `tci_server_start`; the gate hands the server a transient copy for the
  same reason and fails "removed on stop" when the pointer is kept — proven
  by re-introducing the bug). ⛔ lws also unlinks whatever sits at the path
  BEFORE it binds, so a path that another live server answers on (a plain
  `connect()` succeeds) is refused with a log line — a second instance must
  never silently steal the first one's clients; a stale file from a crash is
  replaced. Peer naming: `lws_get_peer_simple()` says "(unix skt)", so the
  client list shows `unix <comm>[pid]` from `SO_PEERCRED` + `/proc/<pid>/comm`.
- **TCP** (`tcp_on`, default on): `iface` NULL = the pre-#46 bind (dual-stack
  `[::]` + `0.0.0.0`); **localhost only** = `iface "127.0.0.1"` +
  `LWS_SERVER_OPTION_DISABLE_IPV6` on that vhost (lws tries the string as an
  interface name first, then parses it as a numeric address) — 127.0.0.1,
  not ::1; every client of ours dials 127.0.0.1. The build has
  `LWS_WITH_BINDTODEVICE`, so lws also tries `SO_BINDTODEVICE("127.0.0.1")`,
  fails without root and continues (a warn below our LLL_ERR level).
- `tci_server_start()` returns 0 when at least one listener bound; what is
  actually bound is readable via `tci_server_listeners()` (prefs "Listening
  on" row, About → Debug Info). Every listener pref applies by restarting the
  server (clients reconnect), like the port always did.
- **Client side** (sdrfl-tci-send `-u`, the test harness, and the mirror
  tickets skimmer-for-linux#39 / log-for-linux#32): lws dials a Unix socket
  when `lws_client_connect_info.address` starts with `+` —
  `address = "+/run/user/1000/sdr-for-linux/tci.sock"`, `path = "/"`, port
  ignored, `host` still needs a name for the `Host:` header
  (`lib/core-net/client/connect2.c:279`). ⛔ The mirror tickets say "`path`
  with the `+` prefix" — that is wrong, it is the **address**.
- ⛔ lws client loops: `lws_service()` ignores its timeout argument since
  v3.2 and blocks until the next scheduled event or traffic. A wait is an
  `lws_sul` timer, and because a sul fires at the top of `lws_service()`
  before its `poll()`, the sul callback must also call `lws_cancel_service()`
  or the loop sleeps until the server happens to send something
  (sdrfl-tci-send hung against the quiet stub server; a live radio's chatter
  had hidden it).
- Gate `sdrfl-tci-test` runs the whole suite over TCP and again over the
  socket, then: TCP off → nothing accepts on the port, socket file 0600 in a
  0700 directory and gone after stop, scope (all interfaces vs localhost by
  raw connects to the LAN address), both listeners at once with one client
  on each, a foreign live socket left alone, and `sdrfl-tci-send -u` against
  the live socket. `SDRFL_TCI_TEST_HOLD=<s>` keeps that stub server up (socket
  + TCP 127.0.0.1:40123) for poking a client under development.

## Phases (each independently testable; RX-side needs no keying)

- **F6d-2a — server + control + CW** (live-verified 2026-07-10 with
  Decodium and SDC; the CW keying audited off-air on an IC-705: clean tone,
  zero backwave, first dit intact). SDC's keyer terminal keys via cw_macros —
  repeated macros queue and send in order (contest style: SDC sends each word
  as its own cw_macros), cw_macros_stop aborts with an immediate unkey; SDC
  also pushes its skimmer spots unprompted. `src/tci_server.[ch]` — own code on
  the piHPSDR LWS pattern (chat/superchat/tci subprotocols, 1 ms service loop,
  per-client queues, commands g_idle_add-dispatched to the GTK main loop, a
  500 ms reporter broadcasts state diffs so GUI-side changes reach clients
  without instrumenting the GUI — with ONE instrumented exception since
  2026-09-05: `engine_set_frequency` calls `tci_server_freq_changed()`, which
  runs the reporter at once, so dds/vfo/tx_frequency go out on every tuning
  step instead of up to 500 ms later. The skimmer's waterfall labels each IQ
  block with the centre it knows; the stale half-second tore its picture
  while the knob turned). Ops table in gui.c reuses the on-screen
  control paths — TRX/TUNE toggle the real MOX/TUNE buttons (→ tx_gate),
  cw_macros → tx_run_cw_send **only in a CW mode** (queued text must never
  key later as a surprise), `trx:0,true,tci` (TCI audio source) is refused
  until F6d-2c. Covered: handshake (protocol:ExpertSDR3,1.9 … ready;),
  dds/if/vfo, modulation (ExpertSDR "cw" ↔ our CWU; cwl kept), rx_filter_band,
  drive/tune_drive, volume/mute, cw_macros(+escapes)/_stop/_speed(_up/_down)/
  _delay, basic cw_msg ($N repeats; no live callsign correction),
  tx_enable/tx_frequency. Prefs: Radio → TCI (switch live, port 40001,
  persisted `[tx] tci/tci_port`, off by default; since #46 also
  `tci_unix/tci_sock/tci_tcp/tci_tcp_local`, see Transports). Gate: `sdrfl-tci-test` —
  a real WebSocket client against the server with stub ops.
- **F6d-2b — RX audio** (live with Decodium 2026-07-10).
  Demod tap: volume-compensated mono (pre-mute/pre-monitor — decode must not
  depend on the volume knob), fixed 48 kHz, → SPSC ring → LWS thread fans out
  per client (boxcar to 8/12/24/48 k, float32/int16, 1/2 ch, block size per
  spec defaults or AUDIO_STREAM_SAMPLES), official Stream header (type=1).
  `tci_server_audio_push` also kicks lws_cancel_service — lws_service blocks
  otherwise and audio never pumps (the piHPSDR tci_audio_wakeup trick).
  Commands: audio_samplerate/_start/_stop/_stream_sample_type/_channels/
  _samples; SDRFL_TCI_DEBUG=1 logs every received command.
  **Sensors:** RX_CHANNEL_SENSORS
  (WDSP S-meter dBm) + TX_SENSORS (mic dBFS, RMS W, PEP W, SWR from
  tx_run_status) on a 100 ms timer honouring each client's
  RX/TX_SENSORS_ENABLE cadence (100–1000 ms). Compat lessons that unblocked
  Decodium (each one stalled the client silently): `channels_count:2` (piHPSDR
  spelling + A/B count, not the spec's CHANNEL_COUNT), `rx_enable:0,true;`,
  per-channel if/vfo state, the full piHPSDR-style init block, `start;`
  after `ready;`, and an **echo layer** — every bidirectional set MUST come
  back as a broadcast, so backend-less commands (split/RIT/XIT/squelch/
  noise/agc/rx_mute…) are accepted, stored and echoed. **Not implemented,
  not planned:** LINE_OUT stream. ⚠ Locale rule: protocol floats are formatted with
  g_ascii_formatd — the GTK app runs in the user's locale (cs_CZ = decimal
  COMMA) and ',' is a reserved TCI separator.
- **F6d-2c — TX audio (digital TX)** (live on air 2026-07-10: the first FT8
  QSOs through Decodium → TCI → DIGU). Watch-items: exact system clock (FT8
  periods) and key-to-audio latency (~42 ms prime). `trx:0,true,tci` switches the exciter input from
  the mic to a TCI SPSC ring (tx_run_set_ext_source/ext_push) **before** the
  key goes down, keys through the same tx_gate as the GUI MOX (SWR trip,
  in-band, PA, power caps — nothing bypassed), and the TX feed loop's block
  cadence drives TX_CHRONO frames to the owning client (48 k float32 mono,
  512/block, 4-block prime on key-on). Binary TX_AUDIO_STREAM blocks are
  reassembled from WS fragments, int16/float32 + 1-2 ch + 8-48 k accepted
  (left channel, naive upsample). Safety: single TX owner; owner disconnect,
  server stop or gate refusal ⇒ immediate unkey + revert to mic. ⛔ Richard's
  clean-chain rule enforced in the GUI: in DIGU/DIGL, PROC/leveler + DEXP
  gate are forced OFF regardless of the stored voice settings (tx_apply_proc)
  and the mic stays closed (mode_is_voice). The gate covers the full
  key→chrono→audio→unkey round-trip. The 100 %-duty power cap exists:
  `drive_digi_max` (`tx_digi_max`, W; 100 = uncapped).
- **F6d-2d — IQ stream (skimmer)** (live with SDC + CW Skimmer 2026-07-10).
  Note: piHPSDR's tci.c has iq_start/iq_stop as
  EMPTY STUBS — the working reference here is **deskHPSDR**
  (github.com/dl1bz/deskhpsdr, tci.c), which however streams at the
  receiver's native rate and *retunes the whole radio* to the client's rate.
  We keep the DDC at the operator's rate (1536k panadapter untouched) and
  **decimate per client with the WDSP resampler** (vendored; create_resample
  fc/ncoef auto → anti-alias FIR at 0.45×min-rate, same call piHPSDR's soapy
  path uses; measured live ~12 % of one core for 1536k→48k or →384k). Flow:
  gui.c feed_cb (raw P2 IQ, real signal even in the post-TX silence window)
  → tci_server_iq_push (SPSC ring, 2^17 pairs = 85 ms @ 1536k, no-op while
  nobody subscribed) → LWS-thread pump drains 1024-pair chunks → per-client
  xresample (bypass when rates match, re-planned on any rate change) →
  float32 blocks of 2048 frames, Stream header type=0, 2 ch, length =
  frames×2 (the convention Decodium already accepted for audio). Commands:
  iq_samplerate {48,96,192,384}k validated + echoed, iq_start:0 / iq_stop:0
  echoed (deskHPSDR semantics; non-zero receiver ids ignored).
  **Three findings the live SDC test forced, all missed by the first gate:**
  1. **lws_service wakeup**: the service loop BLOCKS on socket events —
     tci_server_iq_push must lws_cancel_service like the audio path, else IQ
     only flushes when unrelated traffic (a dds broadcast on retune) wakes
     the loop ("spectrum jumps only when I retune"). The gate had masked it
     via the sensors test's 100 ms notifications — sensors now switch off
     before the IQ checks.
  2. **iq_samplerate is RADIO state, not connection state**: SDC sends it
     only at its own startup; after an app restart it reconnects with just
     iq_start and would get the 48k default while its skimmer expects 384k
     (stream 8× slow + spectrally wrong = "empty"). Accepted rates now stick
     as the device-global default, the init block announces the current rate
     (SDC sees a mismatch and re-sends its rate — verified live), and it
     persists in config.ini ([tx] tci_iq_rate).
  3. **ExpertSDR IQ orientation = complex CONJUGATE of the HPSDR DDC feed**
     (mirrored skimmer spectrum until fixed; deskHPSDR ships the same as an
     option). Conjugation is the default now; SDRFL_TCI_IQ_RAW=1 exports the
     raw DDC orientation. The gate codifies the wire convention: +12 kHz DDC
     tone must appear at −12 kHz in the stream (amp ~0.5, image < −40 dB).
  No CW ±sidetone IQ phase rotation needed even with the CW BFO offset in
  place: the BFO lives in the WDSP RXA shifter (demod), not in the DDC —
  our DDC centre == reported dds in every mode (deskHPSDR must rotate
  because piHPSDR shifts the DDC itself). Prefs TCI page tags streaming
  clients "· iq".
  **Spin-off — CW BFO offset (was deferred "after TCI"):** the skimmer flow
  made it acute — spots are carrier frequencies, and clicking one tuned into
  zero-beat silence. Done piHPSDR-style (rx_set_offset + receiver.c:1481) but
  in the RXA shifter: in CWU/CWL the dial reads the carrier, the demod
  shifts spectrum + passband by the sidetone pitch (Prefs → CW, live), GUI
  passbands stay symmetric around the dial. Zero-beat TX now lands on the
  station's frequency.
- **F6d-2e — spots** (live with SDC since the 2026-07-11 contest).
  SPOT:call,mode,freq,ARGB,text / SPOT_DELETE:call / SPOT_CLEAR
  → TciOps (spot_add/spot_delete/spot_clear) → a 192-entry main-thread store
  in the GUI (dedup by callsign, re-announce refreshes, 10 min TTL — SDC
  re-announces live spots — oldest evicted when full). draw_spots: callsign
  labels in ≤3 stacked rows under the frequency ruler (greedy left→right
  packing on hz-sorted spots; tick toward the signal even when the label
  didn't fit), client ARGB colour (near-black → amber fallback), RX spectrum
  only. Click on a label = exact-Hz tune + rx_clicked_on_spot:0,0,call,hz
  (+ legacy clicked_on_spot) broadcast back to clients. Prefs → Display →
  "DX spots (TCI)" switch, persisted ([display] spots, default on). The gate
  covers the spot ops round-trip, the click broadcast and the client-click
  relay.
  **Client-originated clicks relay (2026-08-01):** a client may SEND
  `clicked_on_spot:call,hz;` (or the rx_ form) — skimmer-for-linux does on a
  decoded-callsign click in its pane — and the server rebroadcasts both
  forms to every client, exactly like a local panadapter click, so
  log-for-linux prefills its Call entry from any client's click. The sender
  tunes itself via `vfo`; the relay never touches radio state.
  **RTTY macros extension (implemented 2026-08-15, gated by
  `sdrfl-tci-test`; in live contest use since SARTG WW RTTY 2026-08-15/16 —
  docs/RTTY-SCOPE.md):** the RTTY
  twin of the CW text family, a family
  extension (ExpertSDR3 has no RTTY text command or modulation name):
  `rtty_macros:<trx>,<text>;` (same escaping + leading-space word-gap
  semantics as `cw_macros`) and `rtty_macros_stop;`; `modulations_list`
  gains `rtty` appended LAST (unknown-name risk for third-party clients —
  the existing get_mode echo keeps them consistent). `sam` (issue #30,
  2026-10-31) is a standard ExpertSDR3 modulation name (piHPSDR advertises
  SAM too) and sits right after `am`; the SAM sideband choice and the AM/SAM
  carrier levelling have no TCI command (none exists in the spec). Sent by log-for-linux
  when its TCI mode is RTTY; keys the direct-FSK generator through the
  same tx_gate as everything else.

  **Stream header word 8 = TCI 2.1 `count` (issue #43, 2026-10-31).** Every
  stream the server emits carries the packet counter the 2.1 spec defines
  (p. 10): **IQ** counts from 0 at `iq_start`, +1 per block, and runs
  straight through our own TX (the DDC stream keeps flowing — a loss
  detector wants no artificial restart) and through an `iq_samplerate`
  change; **RX audio** counts from 0 at a fresh `audio_start` (a Decodium
  retry does not reset it, exactly like the accumulator) and restarts with
  every `trx:` notification — the spec resets it "when switching between TX
  and RX", and the server sees a GUI/pedal key only through the reporter's
  poll, so the restart is tied to the notification a client can see
  (`stream_counters_trx()`, idempotent, at all three `trx:` broadcast
  sites); **TX_CHRONO** counts from 0 when a client takes TX
  (`trx:0,true,tci`), i.e. per over. Words 9–15 stay zero unless the client
  asked for stamps. piHPSDR 3.1 (tci_audio.c) and every sdr-for-linux
  before #43 leave word 8 zero; ExpertSDR3's own start value is unknown
  (closed source) — a client should check consecutiveness, not the value.

  **Family extension — IQ centre stamps (2026-09-05, for skimmer-for-linux
  M8; layouts since #43):** `iq_stamp:N;` picks the layout of words 8–11 of
  every IQ block and the server echoes the layout it **serves**, so a client
  reads the words the echo promises:
  - `0` (default) — `h[8]` = count, 9–15 zero: a stock 2.1 wire image;
  - `1` (legacy) — `h[8]` = centre, `h[9]` = offset, `h[10]` = new centre,
    **no counter**: byte-identical to the pre-2.1 stamps, so a
    skimmer-for-linux built before its #38 keeps reading them. ⛔ Kept for
    ONE release after the one that ships #43, then dropped (the echo will
    then say `2`);
  - `2` (TCI 2.1) — `h[8]` = count, `h[9]` = centre, `h[10]` = offset,
    `h[11]` = new centre. `N > 2` is served and echoed as `2`.
  The stamps: the DDC centre (Hz) of the block's first frame, the frame
  offset at which the centre changed inside the block (0 = it did not), and
  the centre from that frame on. The boundary is the DDC-ring sample index at
  the moment of the change (the P2 High-Priority kick has just left) plus
  the radio's own DDC→wire latency (`SDRFL_DDC_LAT_MS`, default 1.0 ms) — placed by the server's capture clock (least-delayed push of the last two seconds), not by the frames ringed so far, so the listener's socket backlog cannot shift it — mapped
  through the client's resampler ratio; two changes in one block report the
  first offset with the final centre. A stream's first stamp is the centre
  at `iq_start` — the number the `dds:` label carries, never the dial
  (issue #51: it was seeded from the dial, so a stream started under CTUN
  stayed stamped dial − centre off until the centre next moved). The first
  subscriber's `iq_start` also restarts the capture clock: the pusher drops
  every frame while nobody listens, so the frame count stands still while
  wall time runs on, and a clock kept across an `iq_stop` + `iq_start`
  shorter than the pusher's 200 ms stall test put the next boundary late by
  the pause. The layout flag flips under `s_lock`
  BEFORE the echo is queued and the per-client FIFO carries text and binary
  in order, so the first block after the echo already has the new layout
  (the gate asserts exactly that). Stamps are off for every client that
  never asks — SDC / CW Skimmer see a stock image (whether they tolerate
  non-zero stamp words is unverified, hence opt-in). Reason: the `dds:`
  label rides the control channel and lands ±1 IQ block away from the
  samples it describes; a waterfall drawn in absolute frequency placed whole
  rows one tuning step off (live, spikes on every wheel notch). Gate:
  sdrfl-tci-test "count" + "stamps" checks (191 checks since #43, both
  transports; the pre-#43 server fails 28 of them and passes the layout-1
  ones). Since #51 the gate also runs the stamps with the dial OFF the
  centre ("ctun" checks; the stub's `S.ctun`: `vfo` moves the dial alone,
  `dds` the centre) — on the Model-A stub the two were one number, so a
  stamp site reading the dial could not fail. 207 checks; the pre-#51
  server fails 12 of them. Sibling: skimmer-for-linux#38 (ask for `2`, read `1` or `2` as
  echoed, use the count for loss detection) — both land in one release.

## Safety (unchanged, non-negotiable)

TCI is **just another keying requester**: every TRX/TUNE/CW path lands in the
same tx_gate (in-band, PA, SWR trip, atten-31, atomic HP state) — no TCI
command may bypass it. The GUI stays the master: a local unkey/Esc always
wins; `TX_ENABLE:0,false;` is reported when the gate refuses. The TCI server
is off by default (Prefs → Radio → TCI).
