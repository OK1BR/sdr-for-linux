# SDR for Linux — project context

Instructions and context for Claude Code working in this repo. (Richard's global
`~/.claude/CLAUDE.md` rules also apply — consent before major/irreversible changes, etc.)

## What this is

A modern **GTK4 SDR application** for HPSDR / ANAN radios — a GPLv3 fork-in-spirit
of **piHPSDR**. Reuse piHPSDR's *engine* (HPSDR Protocol 1/2 radio link, **WDSP**
DSP, audio, CAT/rigctl, TCI, TX/PureSignal) and put a **new GTK4 UI** on it.
**Do NOT reimplement DSP — link WDSP.** Grew out of
[`pihpsdr-client`](https://github.com/OK1BR/pihpsdr-client) (a GTK4 *remote head*
for piHPSDR); its pure-Cairo `panadapter`/`waterfall` renderer seeds this UI.

## Work queue — GitHub Issues (since 2026-09-18)

Bugs, ideas, debt and anything still waiting for a live check are **GitHub
Issues** (`gh issue list -R OK1BR/sdr-for-linux`), not a file in `docs/`.
`docs/BACKLOG.md` (SDR-1…SDR-21: 18 done, the rest became #4–#6) left the
tree on 2026-09-18 — every "BACKLOG SDR-N" below and in `docs/` refers to its
last version, commit 80c9441. Richard's reason: finished and long-verified
items kept sitting there as "open", and nobody could see what was really left.

- Labels: type `bug` / `enhancement` / `debt`; `severity: high` = wrong data
  or something that leaves the machine wrong, `medium` = gets in the
  operator's way, `low` = cosmetic or log noise; `needs-live-check` = done in
  code, gates green, but the issue **stays open until the behaviour was seen
  live**; `at-the-radio` = the check needs the rig; `deferred` = parked on
  purpose.
- A commit closes its issue with `Fixes #N` only when nothing is left to
  verify live — otherwise `Refs #N`, and the issue is closed by hand once the
  check passed. Before filing a "needs live check", look for evidence that
  real operation already proved it (logs, contest data) — do not park things
  the radio has long since verified.
- Issue text is public and goes out under Richard's name: English, never
  hard-wrapped, shown to him (with a Czech translation) before it is posted.
- Notes from live operation still start in `docs/CONTEST-NOTES-<date>.md`
  (no code touched while operating), are triaged into issues afterwards —
  and then the notes file leaves the tree.
- `docs/` keeps only what can have value in the future (Richard, 2026-09-18):
  binding rules, decisions with their rationale, hard-won wire/hardware
  facts, reference data, plans for work still ahead. Build diaries, finished
  checklists and old contest notes go; git keeps them. Removed that day
  (last versions at commit 2aebbfd): AUDIO-SCOPE.md, ENGINE-IMPORT.md,
  CONTEST-NOTES-2026-07-11.md, CONTEST-NOTES-2026-08-22.md. The remaining
  scope docs still carry build-diary parts — trimming them is pending, one
  file at a time, because ~40 source comments cite them by section number.

## Status (2026-07-06)

**v0**: seeded from pihpsdr-client. Builds, and renders the panadapter + waterfall
over the piHPSDR **client/server network path** (`src/client.c`).

**Milestones 1 & 2 done** — you can **see and hear** the radio, direct from
the G2E, in the GTK4 window. The headless GLib-only engine under `src/engine/`:
builds WDSP (vendored `vendor/wdsp` + libspecbleach; rnnoise until the 2.11
re-sync of 2026-10-26), discovers the
radio (`discovery_p2.c`), runs one RX DDC over Protocol 2 and streams IQ
(`protocol2.c` → `on_rx_iq`), feeds the WDSP analyzer for the float panadapter
(`analyzer.c`), **and** a WDSP demod channel (`demod.c`) whose audio goes to a
native PipeWire sink (`audio_pw.c`) at ~15 ms latency. The app (`sdr-for-linux`)
defaults to direct radio; `--server` is the v0 network remote head. Gates:
`sdrfl-wdsp-smoke`, `sdrfl-discover`, `sdrfl-rxprobe`, `sdrfl-panprobe`,
`sdrfl-audioprobe` (all verified live on the ANAN G2E at 192.168.1.247). Scope
docs: `docs/P2-RX-SCOPE.md`, `docs/WDSP-ANALYZER-SCOPE.md`.

**Why the engine is headless (the founding boundary decision, 2026-07-06):**
piHPSDR's engine and its GTK3 GUI are intertwined — the engine pushes redraws
via `g_idle_add()` onto GTK widgets, reads GUI state (`rx->width`,
`rx->pixels`) and stores results (`rx->pixel_samples`) for the GUI to draw. To
reuse the engine under a GTK4 UI that boundary was cut: the engine stays
headless (GLib only — no GTK) and fills its buffers, the GTK4 side reads them
on a tick. GLib (`g_idle_add`, `g_timeout_add`, `GThread`) works under both.

**Milestone 3 mostly done (2026-07-07)** — the window is a live **libadwaita**
control surface: scroll/drag tuning, mode toggles + keys, piHPSDR filter presets
with the passband drawn on the spectrum, band buttons, AF volume, a footer zoom
(+/- ×2), a settings dialog (`AdwPreferencesDialog`; live FPS/gain, restart IP/
rate incl. **1536 kHz** P2 max), and config persistence (`~/.config/sdr-for-linux/
config.ini`). Framework decision + throwaway design mockups in `docs/mockups/`.

**Deep-zoom stutter fixed (2026-07-07)** — profiled: it was **not** the FFT
compute (one 262144 transform = 0.5 % of a core) and **not** multithread-able
(a single 1D FFT threads to only ~1.9×, erratically). The stutter was WDSP
re-planning FFTW with `FFTW_PATIENT` whenever a zoom step crossed an FFT-size
band — **26 s** to plan 262144 cold. Fix = FFTW **wisdom**, exactly like
piHPSDR/Thetis: `src/wisdom_gate.c` `wisdom_ensure()` builds the plan cache once
on first run (`~/.config/sdr-for-linux/wdspWisdom00`, ~6 min, progress window)
and imports it instantly ever after (verified: 2nd run 0.0 s). Gate:
`sdrfl-wisdom-test` (offline, no radio). No `vendor/wdsp` edits.

**★ RELEASED 2026-07-11: v0.1.0-alpha** — GitHub pre-release with AppImage
(CI builds it on every v* tag), README + screenshot, PKGBUILD ready (AUR
was blocked by the June 2026 registration freeze — **now published, see
below**). Same day: **first contest deployment (~130 CW QSOs)**
→ 10 findings, 9 closed + live-verified
the same day (right-click threshold, spot/HUD collisions, per-mode AGC,
**latency batch: CW TCI→RF 320→32-42 ms, turnaround 445→201 ms**, picker
multi-radio dedup, start-by-picked-IP, SWR stale-reading filter, guards).
Contest-earned tripwires now in **TX-DESIGN §8** — read them before ANY
TX-path edit. Latency instrumentation stays: `SDRFL_LAT_DEBUG=1`.

**Contest note #7 — DONE + CW part LIVE-VERIFIED 2026-07-11 (0f492f0 +
c4930d4):** mode-aware TX HUD, design settled with Richard (layout A).
Live fix from the test: the strip shows only the CURRENT over (a send
from idle clears the previous record). Digi meter not yet live-tested.
CW: full-width sent-text strip (sent dim / sounding char inverted / queue
bright, via `cw_gen_progress` + `tx_run_cw_progress`) + WPM + KEY/HANG +
hang-drain bar; digi: TCI TX-audio level + 1 s CLIP latch (`ext_pk`/
`ext_clip`); voice unchanged; footer Mic/PROC hidden outside voice modes.
Display-only (no click target — Esc aborts); keying path untouched.

**G1 → ANAN G2E rename — DONE 2026-07-11.** Official name everywhere in
our strings/docs/comments. The C identifier `NEW_DEVICE_G1` (device id 20)
stays: it lives in vendored piHPSDR `discovered.h` (unmodified per policy)
and keeps the upstream audit mapping — piHPSDR sources call the G2E "G1";
grep for G1 there. Do NOT confuse with the Saturn/G2.

**★ ANAN 10E COMPLETE (RX+TX live-verified 2026-07-12, ada5662..aab8d2d):**
RX 2026-07-11; TX the next day through the full dummy-load checklist (dry
key → 1 W → PA cal → SWR → CW). Everything device-specific lives in
`radio_tx_profile()` (radio_support.h): PA rating 10 W, Hermes wattmeter
constants (live-confirmed against the external meter), per-radio
`pa_calibration` clamp floor (G2E 38.8 dB; Hermes 25 — the 10E makes
rated power only near DAC full scale, live per-band cal ≈ 33 dB), and a
⛔ **per-radio TX-cal config group** (`[tx-hermes2]` vs legacy `[tx]` =
G2E) so calibrations never leak between models. TCI runs on the 10E
normally (no RX-only exception). Details: TX-DESIGN §9. AppImage CI now
builds only on v* tags (d1fb028).

**10E addendum (same day):** voice MOX + SDC skimming live-verified; the
full checklist is done. **PureSignal on the 10E wedges the radio → locked
out** (`radio_ps_supported()`, G2E only). Root cause audited (piHPSDR +
Thetis): a *sequencing* difference, not a fw limit — Thetis supports P2 PS
on the 10E (fw ≥ 10.3) by reconfiguring the feedback DDCs BEFORE raising
PTT and restoring them BEFORE dropping it; our/piHPSDR loose ordering makes
fw 10.3 switch sync mode mid-TX and hang (power-cycle recovery). Lifting it
= Thetis ordering in tx_run/protocol2, or P1 PS after the HL2 milestone.
Details: TX-DESIGN §9.

**★ HL2 / Protocol 1 milestone — COMPLETE (R1-R4), ALL LIVE (2026-07-12):**
Hermes Lite 2 (192.168.1.21, gw 73.2) is a supported RX-only radio in the
GUI. `discovery_p1.c` (MAC dedup, HL1/HL2 split), `protocol1.[ch]` (EP2
sender = keepalive + C&C round-robin, EP6 parser, p2-identical IQ callback
contract, ⛔ no-TX: MOX never / drive 0 / T/R relay locked RX), gates
`sdrfl-p1probe` + protocol-agnostic `sdrfl-panprobe`/`audioprobe` (select
radio BY IP, branch on `dev->protocol`, cap P1 rates at 384k). **R3 GUI**:
whitelist += HL2 (RX-only; TX/PS excluded structurally), one
`engine_set_frequency()` dispatch for all tuning paths, footer LNA slider
(−12..+48 dB, persisted) replacing Att on P1, prefs rates 48-384k, 6 m
button greyed. ⛔ **Two R3 wire lessons (P1-SCOPE §4)**: (1) piHPSDR C0
constants are FINAL bytes — R1 double-shifted them and RX worked only by
luck (TX NCO/LNA/T-R lock never landed); (2) the **N2ADR filter board is
host-driven** via OC bits in the C0=0x00 frame (per-band table from
piHPSDR radio.c:2443), no gateware automatism — relays confirmed clicking
live. Scope + wire ref: `docs/P1-SCOPE.md`.

**R4 (same day):** ADC-overload badge + die temperature (footer "Temp"
slot, green <45 / red >55 °C) from `p1_get_telemetry` in the GUI tick;
**TCI decoupled from the TX runtime** — starts for RX-only radios too
(TX ops already refuse on `!tx_ready`), so the HL2 can feed SDC/skimmer.
README hardware table updated.

**★ HL2 TX milestone — COMPLETE, LIVE (2026-07-12 evening, same day as
RX!):** T1 byte audit + offline gate `sdrfl-p1txprobe`; T2 live TX
plumbing (EP2 TX-IQ ring, production-paced keyed sender, 48 k WDSP chain
with ⛔ CFIR OFF — proven by the 0.896 magnitude ratio in the txdsp gate
— drive = piHPSDR's 16-step HW-attenuator + IQ-scale split, CW amp 1.0);
T3 protections (fwd/rev EMA + PEP, thermal trip 60 °C, TX FIFO health,
5 W profile c2=1.5 `[tx-hl2]`); T4 live dummy-load checklist with
Richard: 20 m pa_cal **28.4 dB**, SWR 1.2, CW via SDC/TCI (clean
envelope), voice ~4 W peaks. Reference: `docs/P1-TX-SCOPE.md` (§5 = open
items: FIFO-bit semantics on gw 73.2, other bands' pa_cal, digi live
check, P1 PureSignal as its own milestone → also the alternative PS
route for the 10E). ⛔ Release condition (full HL2 TX) is now MET.

**★ RELEASED 2026-07-13: v0.2.0** — first REGULAR release (Richard's
call: plain semver from now on, 0.x while maturing, no more alpha/beta
suffixes — the CI marks pre-release only for tags containing
alpha/beta). Three artifact formats, all from one tag build:
**AppImage + .deb (Ubuntu 24.04+/Debian 13+) + .rpm (Fedora 40+)** via
`packaging/nfpm.yaml`; the CI `artifacts` job install-tests both
packages in fresh ubuntu:24.04/fedora:40 containers BEFORE attaching
anything (dep names are hand-verified against noble/trixie/Fedora —
t64 names!), tag must match the meson version, `workflow_dispatch` =
dry run without attach. Release body = curated notes via `gh release
create` (CI has `generate_release_notes: false` so it can't clobber
them). Night-forensics leftover cleaned: the per-over "ALC min" print
is now SDRFL_TX_DUMP-only.

**⛔ The app-icon saga behind that release (same day, condensed):** the
first cut of v0.2.0 (+ a v0.2.1 hotfix) shipped with a generic-gear app
icon; Richard ordered both deleted and ONE clean v0.2.0 re-cut with the
icon actually fixed. THREE stacked root causes, all fixed in main:
(1) windows created before the AdwApplication (radio picker, wisdom
progress) carried no identity — fixed by `g_set_prgname(app-id)` +
`gtk_window_set_default_icon_name()` in main() (8e1c524) and
`StartupWMClass` in the .desktop; (2) **GTK 4.14's Wayland backend (the
version bundled in the AppImage; Ubuntu 24.04) ignores prgname** and
falls back to app id "GTK Application" — fixed by stamping the Wayland
app id explicitly via `gdk_wayland_toplevel_set_application_id()` after
realize (`src/app_identity.h`, 1f3372b); (3) the linuxdeploy GTK hook
forced `GDK_BACKEND=x11` (GTK3-era workaround) — CI now seds it out
like GTK_THEME (44ad479), the AppImage runs Wayland-native. Verified
user-visibly in a **headless GNOME Shell lab** (`gnome-shell --headless
--unsafe-mode` under `dbus-run-session`, then `org.gnome.Shell.Eval` +
window-tracker introspection — the technique of choice for any future
desktop-integration verification; scriptable, no VM, no operator): the
exact AppImage composition (new binary against bundled GTK 4.14)
resolves to app "SDR for Linux", icon `cz.ok1br.sdr_for_linux`,
`is_window_backed=false`. Note: Richard's own long-running gnome-shell
50.3 session additionally failed to match even windows whose WM_CLASS
was verifiably correct (xprop), while a fresh shell instance on the
same machine + files matched instantly — poisoned tracker/app-cache
state in that one process; a re-login fixes his local desktop and is
unrelated to what new users get.

**★ AUR PUBLISHED 2026-07-14 — `sdr-for-linux`** is live on the AUR
(https://aur.archlinux.org/packages/sdr-for-linux, maintainer **ok1br**,
0.2.0-1). AUR reopened new-account registrations after the June 2026
malware freeze; **Richard registered the account himself** (creating
accounts for the user is off-limits), the push was ours with his consent.
Security done right: the SSH host key was verified against the official
"AUR Migration: New SSH HostKeys" Arch news (ed25519
`SHA256:RFzBCUItH9LZS0cKB5UE6ceAYhBD5C8GeOBip8Z11+4`, + ECDSA + RSA — all
matched) and pinned into `known_hosts`; auth confirmed via `list-repos`.
The AUR package repo (`ssh://aur@aur.archlinux.org/sdr-for-linux.git`,
key `~/.ssh/aur_ed25519`) carries just `PKGBUILD` + `.SRCINFO`
(`makepkg --printsrcinfo`). ⛔ **Release checklist now has a 4th artifact:
every new version tag MUST also bump the AUR package** — clone/pull the
AUR repo, edit `pkgver`/`pkgrel`/`sha256sums` in `PKGBUILD`, regenerate
`.SRCINFO`, commit + push (push needs Richard's explicit OK). Gotcha:
`aur.archlinux.org` and `gitlab.archlinux.org` sit behind Anubis
proof-of-work — only a real browser reads them; WebFetch/curl get
"Access Denied". The register captcha's `sed` salt is per-page-render,
so recompute the `pacman -V` answer against the *current* form.

**★ RENDER MILESTONE 2026-08-01 (90cd88e + fec8131, docs/RENDERING.md):**
the 60 FPS stutter ("game lag") was the CPU cairo renderer's 10–13 ms
frame cost missing the 16.7 ms budget — NOT the data path (engine/audio
unaffected; GUI always pulls the latest analyzer frame). Fixes, both
live-verified on the G2E: (1) renderer default is now **GL on GTK ≥ 4.22**
(cairo on older/AppImage; explicit GSK_RENDERER wins; startup log prints
the choice) — collapses frame jitter, >40 ms hitches 100–566/min → ~2/min;
(2) **SdrflDisplay** snapshot widget — waterfall = GPU-scaled texture
(re-upload only on `waterfall_serial()` change), cairo shrunk to the
spectrum strip, our snapshot now ~1.1 ms/frame (`SDRFL_DRAW_PROF=1`).
⛔ Vulkan renderer measured and REJECTED (30–36 f/s on NVIDIA 610.43).
OPEN: ~12 ms/frame of main-thread CPU inside GSK GL (NVIDIA
upload/swap) — next: perf profile, `__GL_YIELD=USLEEP`. Frame-clock
diagnosis technique (GDK_DEBUG=frames + timestamper) in RENDERING.md.

**★ RELEASED 2026-08-09: v0.3.0** — the GL-renderer release (render
milestone above + About debug_info + TCI spot-click relay + desktop-entry
fixes; GTK ≥ 4.10 required). Pre-release pass: 6 offline gates, headless
lab About check in BOTH modes (server + live G2E radio), CI dry-run.
Dry-run caught a regression: `gnome.post_install(update_desktop_database)`
hard-required desktop-file-utils at meson setup (1744b68 makes it
optional). **AUR bump 0.3.0-1 DONE 2026-08-12** (`0fb1f4e`) — the AUR
maintenance ended, the pinned SSH host key still matched (ed25519
`SHA256:RFzBCUItH9LZS0cKB5UE6ceAYhBD5C8GeOBip8Z11+4`, no rotation), the
tarball re-downloaded from GitHub still hashed to `a04e7ab…bbc83`, and
the package was re-built from scratch that day (makepkg exit 0, namcap
clean bar the usual implicit gtk4-transitive deps, `.SRCINFO` regenerated
identical, binary reports 0.3.0). Push verified by a fresh clone. ⛔ If a
future bump finds the host key CHANGED, STOP and verify against official
Arch news first — the 2026-06 maintenance was a migration with new host
keys and another one may rotate them again.

**★ NEXT MILESTONE (Richard's pick, 2026-08-01): RX + TX equalizer —
parametric, with a graphical display.** Prerequisite issue #22 (WDSP
1.29 → 2.11; 2.00 ships a free-curve EQ with graphical response data) is done in code since 2026-10-26, awaiting the live check. Both directions (RX audio chain +
TX mic chain), parametric control (per-band freq/gain/Q, not just fixed
graphic-EQ sliders), and a graphical curve view in the UI. Step 1 is the
WDSP capability audit: what the vendored RXA/TXA EQ stages actually offer
(graphic vs parametric, band count/edges) vs piHPSDR + Thetis usage, and
whether parametric needs our own biquad stage in front of/instead of the
WDSP EQ. The loved EQ mockup template in `docs/mockups/` is the UI seed;
fits the mic-chain tuning thread (Neumann TLM 103 + SPL Channel One).

**★ RX S-meter ballistics — zadání 2026-08-16 (Richard, contest-observed:
"kmitá to moc rychle", unreadable).** Design the averaging; high priority,
above the follow-ups below. Recon already done, do not re-derive: the meter
has **no ballistics at all**. `demod_s_meter()` returns `GetRXAMeter(RXA_S_PK)`
— the **peak** detector, raw (demod.c:393); piHPSDR's needle reads
`RXA_S_AV` instead, as our own `SDRFL_DEBUG_LEVELS` dump already notes
(demod.c:366). `gui.c:1645` samples it once per draw frame and
`draw_s_meter()` paints both the bar and the `S9+20 -53 dBm` text straight
from that sample — nothing between the detector and the pixel. The pattern
to reuse is the TX side's, already written and measured: instant attack,
~0.5 s decay half-life for PEP power, EMA + hold-last-valid for SWR
(gui.c:1156-1174). Open design questions: S_AV vs S_PK as the source,
attack/decay constants, and whether the numeric readout should be slower
than the bar (a number that changes 60×/s is unreadable even when the bar
is fine). **Smooth on the display side, not in `demod`** — the network head
gets `s_dbm` from the server (`client.c:251`, `rxlvl`) and must smooth the
same way, and nothing on a protection path may ever read a smoothed value
(cf. the TX rule: SWR protection keeps acting on the raw fast numbers).
Fold in the "TX display averaging design" follow-up below — one ballistics
design for the whole family, not two.
**✅ DONE + LIVE-VERIFIED 2026-08-16 (same day; Richard's direction:
"average it like the spectrum"; his live verdict on the G2E: moves slower
and smoothly now).** Display-side only, in `draw_s_meter()`:
a wall-clock dt EMA (the family idiom = `ema_factor_ms`-style, but on
monotonic time since the draw cadence varies), source stays `RXA_S_PK`
(calibration unchanged vs today; the network head's `rxlvl` is smoothed
identically at the same spot), a >1 s gap (TX over) snaps instead of
animating stale decay, and the numeric readout is latched at 4×/s while
the bar runs full rate. New Averaging pref "S-meter" (ms, live, persisted
as `avg_smeter`), default 330 ms. TCI keeps reading the raw
`demod_s_meter()`. The TX-trace per-mode averaging TODO stays open — same
idiom when it's designed.

**★ Noise-gate saga — SOLVED + LIVE-VERIFIED 2026-08-16 (same day as the
S-meter work; Richard: "ted je to ciste").** Two layers, both landed:
(1) redesign 4dc9553 — one dBFS scale (threshold = Mic-METER dBFS;
`tx.c gate_apply()` rescales the DEXP trigger by mic gain, restoring the
AMSQ-era semantics), threshold marker on the HUD Mic bar (white=open,
red=biting), "Gate depth" knob (default 10 dB, was hardwired 20);
(2) ⛔ **the actual deformation bug f510fb5 — DEXP setters are NOT no-ops
on unchanged values**: they decalc+calc (detector→0, state→LOW), and the
~20 Hz gate slot re-pushed them → the gate reset 20×/s and chopped 35 %
of ALL speech ~9 dB ever since the AMSQ→DEXP move (this was also the
whole of issue #1's "monitor noisy/distorted when gate on"). Fix =
apply-on-change cache; regression tripwire in `sdrfl-txdsp-test` (24/24).
Proof technique worth reusing: record the real mic via `SDRFL_TX_DUMP`,
replay it offline through the real chain (scratch `gate_replay.c`), diff
gate-on/off envelopes per 10 ms window. Details: TX-DESIGN §8. Same day:
TX Mic/Lev/ALC meter got the S-meter ballistics idiom (eadab5f).
Rejected on measurement: 1-2 kHz side-chain detector filter — Richard's
quiet speech loses more there (~20 dB) than his fan noise (14.7 dB).

**★ SPECTRUM-CENTRED CONTROL SURFACE — 2026-09-06 (BACKLOG SDR-14, Richard's
direction instead of re-flowing the top bar):** a **VFO card** next to the VFO
line replaces the old top-left readout + top-right S-meter (frequency, band ·
mode, `MODE · lo–hi Hz (width) · AGC X`, NR/NB/ANF/BIN indicators, the
S-meter with the same ballistics; 400×186, 20 px off the line, on the side
AWAY from the passband — LSB family → right; mirrors at the screen edge; not
tunable area, clicks/drags inside are swallowed). **Filter** and **AGC** are
libadwaita **dialogs** (own compiled-in symbolic icons in the header bar left
of the menu, GResource under `data/`, ⛔ `<file alias=…>` or the resource path
grows an extra component; also the card's filter/AGC texts and the `app.filter`
/ `app.agc` actions — the headless lab opens them via `gdbus … Activate`).
Filter dialog = passband graph (drag edges / shift), preset toggles, Low/High
spin rows; **any filter's edges drag on the spectrum, a dragged preset becomes
Var1**; one state path for every editor. AGC dialog = character toggles +
hang/decay caption + LIVE gain bar (`demod_agc_meters`) + AGC-T row mirroring
the footer slider. Top strip: Filter/AGC dropdowns REMOVED, GtkCenterBox
(modes | NR…MON centred | bands), min width now footer-driven (~1540 px). VFO
line + select-mode aim line are **red** hairlines (0.75 px, 55 %, pixel-
snapped, carried down the waterfall); the amber ghost stays for the filter
footprint. Same day earlier: SDR-13 closed (operator state), SDR-4
live-verified, SDR-9 (mic drops after TUNE) and SDR-7 (60 m USB + one-time
`band_levels_v` migration) fixed. All live-tested by Richard on the G2E
through ~12 restarts; ⛔ always ≥ 5 s between stop and relaunch. README
screenshot is stale. **2026-09-11 (bugs first, Richard's call):** SDR-15
DONE — `discovery_dedup()` post-pass (one `discovered[]` entry per radio,
in-subnet > routed > off-subnet > link-local; gate `sdrfl-discovery-test`
in CI; picker start now logs `bound to 192.168.1.18`); SDR-9 live-verified
(no `tx: over stats` after TUNE 0 W / 72 W / MOX ×2); SDR-16 NOT reproduced
under a gdb warning harness (`/var/tmp/sdr16`, recipe in the ticket).
**SDR-20 DONE + LIVE the same evening:** `draw_tx_filter()` in `draw_tx()`
— TX filter footprint in RED over the TX spectrum and (same "Filter on
waterfall" switch as RX) the TX waterfall; edges from the new pure export
`tx_run_passband()` (= the TXA chain's own `tx_passband`, so LSB/DIGL/AM
mirroring cannot drift), CW + TUNE = carrier line only, RTTY = the FSK pair
(`RTTY_SHIFT_HZ` now public), display-only; the panadapter's green VFO line
is suppressed on the TX display (`vfo_frac = −1`) and the red carrier
hairline replaces it. Richard: USB body right of the carrier, LSB left, TUNE
carrier only — "vypadá to dobře". ⛔ **SDR-21 the same night (high, DONE):
the P2 listener died on EINTR** — a socket with `SO_RCVTIMEO` returns EINTR
for ANY signal/ptrace stop instead of restarting, the listener treated it as
a dead socket → `p2running=0` → keepalives stopped → the radio's watchdog
stopped streaming → RX dead + display frozen, process alive. Trigger was the
SDR-16 gdb harness pausing the process 192× on SDR-3's baseline flood.
Proven by `kill -STOP; sleep 3; kill -CONT` before (dead) and after the fix
(the radio re-arms itself on the next run=1 keepalive; sequence resets,
cosmetic `+4294967295` DUC line). Lessons in BACKLOG SDR-21: the harness is
never for operating; copy a log aside before relaunching over it.
**SDR-14 CLOSED 2026-09-12** — its step-2 leftovers (mode editor, footer
width) were dropped as immaterial on Richard's call after a mockup + public
screen-resolution data (BACKLOG SDR-14 closing note): the 1534 px minimum
fits every normal monitor; ⛔ don't re-open window-min-width without a
concrete user on a concrete screen. Next: release 0.5.1 (README screenshot
refresh), then the EQ milestone.

**SDR-17 — draggable spectrum/waterfall divider, DONE + LIVE 2026-09-06
(same evening):** the split was `PANADAPTER_FRACTION 0.5` computed in four
places; now ONE helper `split_ph()` from the persisted `[display] pan_frac`
(a fraction, so resizes keep the proportion). Grab zone ±5 px on the
separator, cursor `ns-resize` + blue highlight (Richard: the arrow IS the
affordance), left-drag relative to the split at press, clamps 230 px top
(`CARD_TOP + CARD_H + 16` — the upper cairo node is exactly `ph + 1` tall,
a lower split would cut the VFO card) / 48 px bottom, double-click on the
line resets to 0.5 (⛔ the same press also begins a drag — the reset
re-bases `drag_split_ph` or jitter drags it back). The divider wins over
the gutter rows and passband edges it overlaps. Headless persistence
round-trip proven under `dbus-run-session` + isolated XDG. BACKLOG SDR-17.

**SPLIT / VFO B — implemented + LIVE 2026-09-06, then ⛔ REMOVED the same
night on Richard's call ("zruš tu funkci split … necháme jen VFO A/B") —
see the STANDARD VFO A/B block below; the record stays as history (BACKLOG
SDR-12; Richard's verdict "dobrý"):** TX on VFO B while RX stays on A. ⛔ Design decision
with Richard: **no active-VFO switching** — everything acts on A as before;
B moves only by grabbing the yellow TX filter drawn at B (drag / wheel,
`grab` cursor) or with Ctrl (Ctrl+wheel, Ctrl+click = "TX here",
Ctrl+drag). Lightweight TX card at the foot of the spectrum (A=B / OFF),
`s` toggles, VFO card shows `SPLIT`. ⛔ TX path: `tx_vfo_freq()` feeds
`tx_run_set_freq()` → gate in-band + P2 `state.tx_freq` (DUC + TX-LPF from
B, BPF from A) and the new `p1_set_tx_frequency()` (0x02 NCO + PS feedback
DDCs), audited vs piHPSDR (np.c:668/743, o_p.c:1015-1040) and pinned in
`sdrfl-p2dev-test` / `sdrfl-p1txprobe`; split is in-band by construction
(`split_set_b()` clamps B into A's band so the per-band pa_cal stays right,
`band_apply()` drops it on a band change, startup refuses an off-band B).
TCI: `vfo:0,1,f` / `vfo:1,0,f` = B, `split_enable:0,x` real backend (JTDX +
tciadapter pair), `tx_frequency:` = TX VFO; `sdrfl-tci-test` +6. Reference
research (Thetis draws the TX filter yellow and tunes B via a right-click
ClickTuneMode; SmartSDR = TX button on the flag + active slice; TCI spec
never says "split ⇒ channel 1", the ExpertSDR manual + ftl/tci do) is in
BACKLOG SDR-12. **Colour language (same evening, Richard: "RX do zelena, TX
do červena"):** RX state is GREEN — passband fill/edges, the VFO line
(`PANADAPTER_VFO_RGB`, no longer red), VFO card border/accents, filter +
AGC dialog graphs; TX is RED — TX filter, TX card, SPLIT indicator; the
select-mode cursor is ALL amber incl. its aim line (Richard: no green in
it), the divider highlight is neutral grey
(`COL_RX_*` / `COL_TX_*` / `COL_NEUTRAL` in gui.c — use them, no ad-hoc
RGB for path elements). SPLIT strip button sits between 2T and MON.

**CTUN — implemented + LIVE 2026-09-06 (late evening, BACKLOG SDR-18; the
shifter-sign discriminator passed: "dobrý, to funguje"):** the spectrum (DDC centre, `app->centre`) pans under the mouse
while the RX dial (`app->freq`, unchanged meaning everywhere) stays put;
the RX passband body is the dial's handle (grab/drag, wheel as before,
double-click = recentre), exactly the split TX-filter idiom. Offset lives
in the WDSP RXA shifter like piHPSDR `rx_set_offset` (receiver.c:1101,
sign verified: `ctun − frequency`, added to the CW pitch term) →
`demod_set_ctun_offset()`; the TCI IQ stream stays the raw DDC. ⛔ One
dispatch: `engine_set_frequency()` decides centre vs offset (push the
centre by the overshoot at the span edge, recentre on a jump beyond the
span; room = DDC span, never the zoomed window); `engine_set_centre()` for
the pan; `centre_hz()` for the three ruler/band/spot sites. TCI: `dds` =
centre, `if:0,0` = dial − centre, `vfo:0,0` = dial, IQ stamps = centre
(skimmer reads `dds`, log reads `vfo` — both checked in their tests).
CTUN button after BIN, `[rx] ctun` persisted. ⛔ Live discriminator for
the shifter sign: CTUN on, drag the spectrum → the audio must not change.

**★ STANDARD VFO A/B — implemented + LIVE 2026-09-06 (late evening, BACKLOG
SDR-19; every round below was looked at live by Richard on the G2E, closing
with "to je prozatím vše, díky"):** Richard reversed
the SDR-12 "no active-VFO switching" call after an afternoon of split use
("asi bych ji spíš předělal na standardní funkci VFOA/VFOB … to VFO B tam
potřeba bude"). Model = the classic rig: A/B swaps what you hear/tune/TX
on, A=B copies, SPLIT = TX on the OTHER VFO; SDR-12's split survived as the
special case "A active + split". ⛔ Swap model: `app->freq/mode` ARE the
active VFO (every tuning path untouched), the other one lives in
`ofreq/omode`, `vfo_b` is just the letter; `vfo_swap()` must call
`band_apply()` BEFORE toggling the VFO's mode (band-stack ordering trap),
refuses while keyed. `tx_vfo_freq()` unchanged (`split ? other : active`),
wire gates untouched. The other VFO is FREE across bands; **split requires
same band** (`vfo_other_set` clamps only under split, `split_set` re-seeds
an off-band other VFO + toast, `band_apply` drops split without clobbering
it). TCI channel 0 = active, 1 = other. Persisted `[rx] vfo`,
`vfo_other_freq`, `vfo_other_mode` (legacy `freq_b` migrates). Same
evening, two more turns on the display: the card first went back to a
FIXED top-left position ("překáží při provozu"), then Richard **dropped
the card altogether** ("kartu zruš … řádek NR/NB atd. pryč, redundantní …
S-metr zpět do pravého rohu … všechno bílou") → the readout is plain
WHITE text where it always was (`RO_X` 44 under the ruler): frequency ·
`Hz · VFO A · band · mode` · `MODE · lo–hi Hz · AGC` · **other-VFO row**
`VFO B 7.025.000 · CW` (`TX B` under split) with the **A/B** and **A=B**
buttons inline after it (my placement proposal, pending his verdict); the
area tunes like before the card, only those texts/buttons are click
targets (`readout_target`); S-meter top-right (`draw_s_meter`, both
paths); key `b` = A/B; the passband/AGC line carries no mode label
(redundant with the strip). **Round 4 the same night: SPLIT REMOVED
ENTIRELY** ("zruš tu funkci split … necháme jen VFO A/B") — no `app->split`,
no SPLIT button / key `s` / TX filter / TX card / Ctrl+click, no TCI split
ops (server echoes `split_enable` false), `tx_run_set_freq()` always gets
the active VFO, the other VFO is a free memory. Engine wire path + gates
untouched. ⚠ This drops the radio side of LB0EI's pileup click (SKM-4).
Rounds 5-11 the same night, every one looked at live by Richard on the
G2E: readout fonts `RO_S` 1.20 / line pitch `RO_L` 1.26, mono only on the
big number, Adwaita Sans elsewhere; LSB/CWL/DIGL filters shown as audio Hz
low→high in the readout AND the Filter dialog (mirrored display space,
`filt_disp`); S-meter `METER_S` 1.06 (sized by proportion — 1.15 was too
much), white + Sans (its reading had been greenish); spaced passband dash;
Filter + AGC dialog graphics white + Sans. He closed with "to je prozatím
vše, díky", then "zapiš změny na github" → committed + pushed as
**61ecd7f** (origin/main no longer carries SDR-12's split). TX meters
(Mic/Lev/ALC) still Adwaita Mono (asked, unanswered). Scratch
`/var/tmp/vfoab` (launch logs, config round-trip) is in the trash.

**★ ISSUE #15 — wide windows, DONE IN CODE 2026-09-26 (27d4539, 7a7ca7c,
0625210 + RENDERING.md aa4b1d7), `needs-live-check` + `at-the-radio`:**
above ~2100 px the frame clock fell to 30 f/s and the waterfall had only
2048 columns. ⛔ Root cause corrected the earlier RENDERING.md reading: the
spectrum strip was ONE cairo node that GTK rasterizes on the CPU at render
time (7–13 ms at 2048–5120 px) — `SDRFL_DRAW_PROF` times only the
recording (0.9 ms), so "12 ms inside GSK GL" was our own raster. Fix, three
commits: (1) analyzer columns follow the widget width in device pixels
(`analyzer_set_pixels` / `tx_run_set_pixels`, debounce 300 ms, drop one
frame after the change, `ANALYZER_MAX_PIXELS` 8192 replaces the vendored
4096 on the radio path, the waterfall RESAMPLES its history on a width
change, EMAs on wall-clock dt); (2) the fill + trace as GPU mask nodes
(A8 coverage masks from panadapter.c, `gtk_snapshot_push_mask` — mask
first pop, source second — × gradient / per-column colour strip; masks
limited to the rows the polyline spans); (3) no strip-wide cairo node left:
lines/rects as colour nodes, text in a 230-px top band + the 46-px gutter,
spots laid out per frame on a scratch context; TX keeps a strip-only cairo
node. Offline GL benchmark (scratch `gsk_renderer_render_texture`, matches
live frame_end within ~1 ms): 10.1 / 16.5 / 23.9 ms → 4.1 / 7.7 / 9.3 ms
incl. the waterfall at 2048 / 3606 / 5120 px. GTK floor now 4.12. ⛔ Two
lessons: the headless broadway smoke MUST run under `dbus-run-session` —
without it GApplication activated Richard's running instance, which opened
a second main window inside itself (shared App state; the only fix is to
quit the whole app and relaunch); and an EMPTY strip-wide cairo node alone
costs 2–5 ms — size cairo nodes by their text, never by the strip.
**LIVE-VERIFIED the same day** (Richard's runs, release build,
`GDK_DEBUG=frames`): 60 f/s held at 3350 and 5120 px, frame_end median
6–7 ms (was 19–22), 1 % of frames over 20 ms; "ostrost waterfallu je
mnohem lepší". His one objection — the per-pixel trace was hairy even at
300 ms averaging — was the resolution, not the averaging or the stroke
(offline three-way render): the calm line he knew was 2048 columns
interpolated up. Fix b94907d + 2edeb0d: the trace (and fill) are drawn
from the columns MAX-decimated to **Trace columns** (Preferences →
Spectrum → Trace, `[display] trace_cols`, default 2048, live, persisted);
the waterfall always uses every pixel — "mnohem lepší". ⛔ Restart
discipline for these live rounds: SIGTERM his instance (clean save), wait
≥ 5 s, relaunch via a script (nested shell quoting of the perl
timestamper broke once), keep each run's log aside.

**★ TX DISPLAY PARITY — 2026-09-26 (Richard's question: does the TX view
follow the Spectrum/Overlays settings like RX?):** audit in memory
`tx-display-parity-audit`. Fixed the same day: **Frame rate** now reaches the
TX analyzer live (`tx_analyzer_set_fps` → `tx_run_set_fps` from `on_pref_fps`;
it used to keep its start-up fps until a restart — offline check 30.0 / 60.0 /
15.0 f/s exact on a real-time-paced feed), and the **TX waterfall has its own
EMA on the "Waterfall" constant** (`tx_wf_ema`; it was fed from the trace EMA,
i.e. 300 ms on SSB against the RX waterfall's 20 ms — THAT was the "slow TX",
not the frame rate: his config has fps=60, so the TX analyzer ran at 60 from
start-up). Trace columns already applied to both views. Kept by Richard's
call ("zkusíme nechat, uvidíme"): the CW TX-trace exception, 12 ms fixed.
Knowingly different and left so: colour map pinned to the manual TX dB window,
Auto level RX-only, Scale top/bottom rows = RX window, the TX ruler ignoring
"Frequency scale". ⛔ The TX waterfall change still wants a live look (RTTY or
SSB: as crisp as RX now).

**★ RELEASED 2026-09-28: v0.5.2 — the wide-window release, and the first
tag on the current-distribution CI.** Issue #15 (columns follow the width,
GPU mask nodes, Trace columns), the TX view following Frame rate + the
Waterfall constant, and the package floors glibc 2.43 / Ubuntu 26.04+ /
Fedora 44+ (the .rpm compiled inside fedora:44), GTK ≥ 4.12 from source.
Checklist walked in one session: 12 offline gates (the CI's 11 +
`sdrfl-wisdom-test`), headless About = 0.5.2, CI dry-run green (run
36482488278 — the first `main` run on ubuntu-26.04), the PKGBUILD
test-built from a `git archive` of the tree BEFORE the tag, notes EN + CZ
approved, then a second explicit "ano" for `gh release create` itself
(notes approval and publishing are two consents), tag CI (36484617977)
attached AppImage/.deb/.rpm, the public AppImage reports 0.5.2, `~/.local`
refreshed. ⛔ **The AppImage bundles GTK 4.22.4 now, not 4.14** — so it
takes the GL branch of the renderer default for the first time. Verified in
the headless GNOME Shell lab on the dry-run AND the public artifact:
`renderer: GSK_RENDERER=gl (GTK 4.22)`, `Using renderer 'GskGLRenderer' for
surface 'GdkWaylandToplevel'`, tracker match (app "SDR for Linux",
`is_window_backed=false`, icon in the dash), no theme-parser warnings with a
copy of Richard's gtk.css. README, the gui.c comment, build.yml and
nfpm.yaml said "bundled 4.14" / "Ubuntu 24.04" until this release — all
corrected in 0ac6e01. ⛔ **Shipped unverified, and said so in the notes:**
the TX waterfall averaging (81ed291) was never looked at live — the contest
of 2026-09-26 ran a binary older than that commit — and the AppImage was
never run with live radio data on the GL path (the lab window has no
radio). Lab lessons: take the headless shell's Wayland socket from its log
(it got `wayland-0`, Richard's live session is `wayland-1`); run the app
under `stdbuf -oL` or the `renderer:` line is lost when the compositor goes
away; an AppImage started with `--appimage-extract-and-run` has to be ended
by process group (`setsid` + `kill -TERM -- -$pid`), TERM on the wrapper
leaves `AppRun.wrapped` alive; on broadway do NOT force
`GSK_RENDERER=cairo` (gtk4-broadwayd aborts in `append_node_ops`), and a
dialog shows up only on the third screenshot or so. **AUR 0.5.2-1 DONE
the same day** (AUR commit `11cd076`, pushed with Richard's consent — a
third "ano", which also covered the SSH connection to
`aur@aur.archlinux.org`): built from the tag tarball with `makepkg -C -f`
(sha256 `7903a5bc…a149`, packaged binary 0.5.2, namcap clean bar the
implicit deps), the pinned ed25519 host key still matched
(`StrictHostKeyChecking=yes` on both `list-repos` and the push), verified
by `git ls-remote`, a fresh clone and the AUR page. The SSH-log hook
matches the word `ssh` followed by a space: a bare `git push ssh://…` is
NOT logged, the same push with `GIT_SSH_COMMAND="ssh -o …"` is.

**★ FOOTSWITCH STUCK-TX ×2 — 2026-10-24 (13:00:59 and 13:29:38); the cause
was in the SYSTEM journal, an app log did not exist:** both "TRX stuck,
keeps transmitting" events happened during SSB overs (85 W drive, 10/15 m)
and coincide to the second with a 5 s `ixgbe enp134s0f1: NIC Link is
Down/Up` on the 10GBASE-T link to the radio (Intel X540-AT2; the only link
events in four boots) and with Richard's auto-tuner re-tuning — one
physical event, most likely RF on the SSB peaks (TUNE runs 19 W and shows
SWR 1.1; a hypothesis, not yet discriminated by a full-power TUNE).
Software side (code read, not logged): the footswitch is a LEVEL re-read
from every HP-status packet (`tlm_ptt`, protocol2.c) with no staleness
guard — with the link gone the gate keeps `want_ptt=1` on the last state,
the timer keeps sending MOX=1 and re-keys the radio the moment the link
returns; only a status packet showing the pedal released unkeys. The MOX
button cannot help (ORed in); the Footswitch PTT pref off clears it at
once (`cfg.ptt_enabled` is pushed live). What the radio itself did during
the 5 s is unverified for the G2E on gateware 11.1.0 (the TX-SAFETY
watchdog audit is Saturn p2app). Landed the same day: **persistent run
log** `src/logfile.c` — ⛔ OPT-IN (Richard, same day: nobody who
installs it gets a log file): Preferences → TCI → Diagnostics → "Run log"
(`[debug] log=1`, restart to apply) or `SDRFL_LOG=1`; stdout/stderr then
go to `~/.local/state/sdr-for-linux/sdr-for-linux.log` (.1 … .4 kept),
every line stamped HH:MM:SS.mmm so it lines up with `journalctl`;
`SDRFL_LOG=0` wins; path in About → Debug Info. Trace lines: `p2: PTT input pressed/released` (edge),
`tx: KEY PTT` (pedal-sourced over), `tx: request mox=… tune=…`
(button/TCI), `tx: keyed, no radio status for N s` + `tx: radio status
back` (`p2_status_age_us`). Verified headless (broadway, isolated
XDG_STATE_HOME): log + rotation + an operator `2>file` left alone; 11 gates
green. **Guard landed the same afternoon** (Richard: "zatím se nic
nevyřešilo" — done without a further ask, it only ever REMOVES keying):
`tx_gate_ptt_usable()` + `TX_PTT_STALE_US` 0.5 s — the pedal acts only while
HP-status packets are live, so a pedal-keyed over drops ≤ 0.5 s into a link
loss and the first real status packet after the link returns decides; log
lines `tx: footswitch ignored — no radio status for N s` / `footswitch live
again`; P1 unguarded; 5 checks in `sdrfl-txgate-test`; **needs a live
look** (his running instance predates both commits — a restart activates
the log and the guard). Physical side (his call): ferrite/choke on the
10GBASE-T cable or a 1 Gbps link.

**★ THE SWR/TUNER PROBLEM — same afternoon, root cause MEASURED, fix in
code (`needs-live-check`):** Richard's auto-tuner re-tuned between words on
10/15 m SSB. Run log + offline replay of the real chain: in every pause the
radio put out a steady 1.3-1.7 W (0.00 W with the mic muted at the PipeWire
source), the chain itself is linear (-60 dBFS in → -60 dBFS out, scratch
replay against the engine objects), and the decisive over had our IQ at
**-57 dBFS rms (peak -33) while the radio emitted 1.2-1.5 W** — the G2E on
gateware 11.1.0 adds ~1.3 W at drive 41/255 for ANY non-zero DUC data,
exact zeros give 0 W. 11.0.5 unverified. Both bridges then read garbage SWR
at that level (ours 1.7 = the 0.1 W reverse floor at 1.5 W; 1.15 at 19 W
TUNE — the operator's "1.1"), the tuner's 5-12. Fixes: gate hold 0.8 s
(piHPSDR 1:1) → 0.3 s (`TX_GATE_HOLD_S`, a2a5b50 — it never closed inside a
sentence, but alone it changed nothing: the floor is the radio's) and the
**RF mute** (`s_rf_mute`, tx_run.c): live-mic voice overs hand the radio
exact zeros once the mic has been below the gate threshold for hold +
release (0.4 s); opens before the first above-threshold block is fed. Not
for TCI audio / two-tone / TUNE / CW / RTTY. The UNKEY over line carries fwd
min/max, mic range, leveler max, sent-IQ level and `rf-muted n/m slots`.
The three NIC link drops stopped once the tuner was switched off — the
tuner's relay bank, not RF, is now the prime suspect for those. Follow-up the
same hour (Richard: the SWR jumps to max at every RX→TX transition): **SWR
floor** — indicator, 2-consecutive trip and the display act only at ≥ 5 % of
the PA rating (`swr_valid`; 2 checks in `sdrfl-txgate-test`); below that the
number is held.

**★ RESOLVED THE SAME AFTERNOON — IT IS THE GATEWARE (A/B flash, 15:30; Richard:
"zkus otestovat starší gateware"):** the G2E was flashed back to **11.0.5**
(p2flash, checksum 0x8387 OK, 12 s) and the identical silent-SSB condition
re-run over TCI (`sdrfl-tci-send -w 6 'trx:0,true;'`, mic -62..-43 dBFS, sent
IQ -57 dBFS rms): **0.00 W for 10 s** (fwd_raw 9-16, rev_raw 2) where 11.1.0
gave 1.4-1.7 W all day. TUNE at the same drive byte 22: 13.3 W, rev 0.00,
SWR 1.02 on 11.0.5 vs 10.8 W, rev 0.03, SWR 1.10 on 11.1.0. Prime suspect:
the 11.0.10 "3 stage CDC multi-clock transfer per AI recommendations"
rewrite of the FPGA data transfer (TAPR Release_notes_11.0.10.txt). **The
radio stays on 11.0.5**; 11.1.0 is `Hermes_Protocol_2_C10_v11.1.0_Mk2PA.rbf`
in the TAPR repo (git sha ea27523c…), procedure in the work memory
`g2e-firmware-update-postup`. The one stream restart 1 min after the flash (15:31:37) was a PC NIC link
drop too (journal 15:31:34), not the gateware. All day: not one lost packet
from the radio outside the PC link drops; every radio outage starts 3 s after
one — the radio↔switch segment is clean, the PC↔switch one is the problem.
Side lesson: `sdrfl-tci-send -w` counted loop iterations, not time (fixed:
wall clock) — a one-shot `trx:0,true` unkeys the instant the client
disconnects (the server's keying-client safety), so hold with `-w N`. Next:
GitHub issue to TAPR/OpenHPSDR-Firmware — **FILED with Richard's "ano":
https://github.com/TAPR/OpenHPSDR-Firmware/issues/4** (OK1BR account,
2026-10-24 15:4x; offers to test intermediate builds). Watch it for N1GP's
reply; answers go out only after Richard approves the text.
**Work queue for all of the above (filed 2026-10-24 with Richard's "ano"):**
#16 footswitch guard live check (high), #17 SWR 5 % floor live check, #18 gate
hold 0.3 s by ear, #19 remove the blind diagnostics (rxtx probe, ex_raw, RF
mute decision), #20 README: run log + G2E gateware note, #21 track TAPR#4 and
re-test a fixed gateware; calibration numbers appended to #8. **#22 (same
evening): re-sync vendored WDSP 1.29 → 2.11** — upstream (TAPR/OpenHPSDR-wdsp,
NR0V) is at 2.11 since 2026-10-15, piHPSDR carries it since 2026-10-16
(5d46aff); 2.00 brings PureSignal 3.0 and the free-curve EQ with graphical
response data, which is the natural base for the EQ milestone — do #22 first.
Component audit the same evening (memory `komponenty-audit-2026-10-24`):
piHPSDR 3.1 DROPPED its vendored rnnoise (WDSP 2.10+ replaces it with its
own neural NNR) — the NR3 decision is noted on #22; the `vendor/pihpsdr` wire
contract is still 3.0 (`CLIENT_SERVER_VERSION 0x01300005`) while piHPSDR 3.1
(tag 2026-10-02) speaks 0x01310001 and `client.c` refuses a mismatch, so the
`--server` remote head cannot join a 3.1 server — ticket after #22. Verified
NOT stale: the G2E wattmeter `c1 = 5.0` (ours since July, piHPSDR followed on
2026-08-05), TX filter linear phase (we never call `TXASetMP`), the TCI queue
(all 16 send sites under `s_lock`), CI actions/runners, distro floors.
**#23 (same evening, Richard: "musíme implementovat"): TX phase rotator** — WDSP
PHROT (all-pass cascade after the mic gain, makes speech symmetric → lower
peak-to-average, more average power; WDSP Guide 2.1.1 §6.3.10/§12.2). We never
call `SetTXAPHROT*`. Scope: Preferences → TX switch + corner (default 338 Hz),
voice modes only, bypassed for digi/CW/TUNE/TCI; auto-optimizer + asymmetry
display need WDSP 2.00+ (after #22). Verify offline via SDRFL_TX_DUMP replay
before keying. Mic chain is Neumann TLM 103 + SPL Channel One.
**#24–#32 (same evening, Richard: "využít WDSP co nejvíce"):** the WDSP
feature audit (67 of the 305 public 2.11 setters called; guide 2.1.1 read) filed
as tickets: #24 CW APF (four shapes), #25 RTTY Dolly twin-peak on our
mark/space, #26 voice/AM squelch, #27 TX CFC + post-EQ (after #22), #28 expose
NR2/NR4/NB2/ANR/ANF parameters (Noise page, NNR rows from #22 join it), #29 NOB
interpolating blanker as NB mode 3, #30 SAM with sideband select + fade, #31
click-to-peak via the analyzer max-bin detector, #32 siphon TX tap. Second batch
FILED the same evening: #33 VOX in the DEXP, #34 manual notch filters (RXANBP),
#35 real filter curve in the Filter dialog (getFilterCurve), #36 RX/TX test
generators (noise/sweep/pulsed), #37 up-slew for TUNE/two-tone/AM, #38 varsamp
drift resampler (mic ring, TCI audio), #39 FM mode (`deferred` — descoped
post-alpha, Richard decides), #40 AM carrier level + DSB. The WDSP inventory is
complete: nothing the library offers is left unfiled except what the G2E cannot
use (diversity needs two ADCs — the G2E has one, both receivers share one
antenna; EER; FM broadcast stereo). Late additions: #41 live RX audio in the
Filter dialog + XY/phase scope (RX audio siphon), #42 spectrum detector /
averaging mode selection.
**TCI 2.1 audit the same evening (spec of September 2026, ExpertSDR3/TCI repo
pushed 2026-10-22; we built against 2.0):** 44 commands accepted, 34 emitted;
format rules already met (case-insensitive names, `true`/`1`, unknown commands
ignored, rate lists match). ⛔ Finding: 2.1 defines stream header word 8 as
`count` (per-stream packet counter) — our `iq_stamp` extension writes the DDC
centre into words 8–10 and skimmer-for-linux reads them there → **#43** (sdr:
counter in word 8, stamps to 9–11, handshake `iq_stamp:2`, `iq_stamp:1` kept
one release) + **skimmer-for-linux#38**, both in one release. **#44**: 2.1
notifications/controls served from existing state (TX_FOOTSWITCH, HW_SENSORS,
CW_MON, CW_MACROS_EMPTY, MON, AGC, RX_*_ENABLE, RX_MUTE/VOLUME/BALANCE set,
TX_STREAM_AUDIO_BUFFERING; KEYER / CW_TERMINAL / RX_CHANNEL_ENABLE named as
gaps). **#45**: RIT/XIT + VFO lock with their TCI commands. Notes on #24 (APF),
#26 (SQL), #28 (RX_NB_PARAM), #34 (RX_NF_ENABLE). ExpertSDR3-specific (ECODER,
APP_FOCUS, LINE_OUT) and reserved commands stay unimplemented on purpose.
**#46 (Richard, same evening): TCI transport** — the server listens on
`0.0.0.0`/`[::]:40001` only; add a Unix-socket listener (default on,
`$XDG_RUNTIME_DIR/sdr-for-linux/tci.sock`, 0600) and make TCP optional with an
all-interfaces / localhost-only scope (libwebsockets 4.5: server
`LWS_SERVER_OPTION_UNIX_SOCK` + `iface` path, client `path` with the `+`
prefix). Richard: the network must stay possible (skimmer on another machine),
but a local setup should not occupy a port. Mirrors: skimmer-for-linux#39,
log-for-linux#32; one release for all three. Not for the G2E: diversity (one
ADC), EER, FM broadcast stereo.
**16:31 the same day — TUNE / Ethernet-drop LOOP, fixed in code:** TUNE at ~74 W on
15 m (gateware 11.0.5 makes ~1 dB more per drive byte) knocked the PC's
10GBASE-T link down within a second, every time (13 link drops that day, no CRC
errors — the PHY loses sync: RF in the cable); the radio's watchdog stopped
TX and restarted its streams from sequence 0, the link came back after 5 s and
the still-pressed TUNE re-keyed it — a 5 s loop. Fix: > 1 s without HP-status
while keyed releases MOX/TUNE/two-tone + flushes the CW/RTTY queues
(`link_release_seq` → GUI pops the buttons, "radio link lost — TX released,
key again"; TX-SAFETY bullet). Only ever removes keying. The physical side (RF
into the Ethernet: ferrite/choke, 1 Gbps link) is Richard's call — the 1 Gbps
NetworkManager test was proposed, not done.
**RESOLVED 16:43-16:55 the same day:** the X540 profile pinned to 1 Gbps
(`nmcli con modify "Drátové připojení 4" 802-3-ethernet.auto-negotiate yes
802-3-ethernet.speed 1000 802-3-ethernet.duplex full`) survived four TUNEs at
60-64 W; then Richard moved the cable to the onboard Realtek RTL8125 (2.5 GbE,
`enp132s0`, new DHCP address 192.168.1.12), which survived three TUNEs at
74-81 W incl. an 11 s one — no link drop, no radio outage. Verdict: the
10GBASE-T link's RF susceptibility, not the switch, radio or app. Side
catch: NM re-activation = ~3 s without an address → sendto ENETUNREACH killed
the P2 link (piHPSDR parity) → acfa3aa keeps sending and recovers (verified
live twice: the re-activation test and the cable move, 421 failed sends then
"send ok again").
**★ WDSP 2.11 RE-SYNC — issue #22 DONE IN CODE 2026-10-26 (`needs-live-check`
+ `at-the-radio`):** `vendor/wdsp` is piHPSDR's `wdsp/` at **3b63530**
(2026-10-19; WDSP 2.11, TAPR release 2026-10-15), replacing 1.29 from 974acba.
Of the 113 WDSP functions the engine calls, 2.11 removed five —
`SetPSMapMode/PinMode/Ptol/Stabilize` (+ `SetPSIntsAndSpi`) and
`SetRXARNNRRun` — and changed no signature (audit = function names extracted
from both `wdsp.h`, intersected with the identifiers `src/` calls, prototypes
compared). PureSignal 3.0: `ps.c` now sets exactly what piHPSDR 3.1 sets
(HWPeak/MoxDelay/TXDelay/LoopDelay, same values as before), the STBL
preference is gone (row, `ps_set_stbl`, `[tx] ps_stbl`), the `GetPSInfo`
layout we read (info[4]/[5]/[6]/[14]/[15], LRESET = 0) is unchanged, so the
Thetis auto-att is untouched. **NR slot 3 is NNR** (Richard, 2026-10-24):
WDSP's neural NR with the four built-in models (`nnr_model_0..3.c`, ~57 MB of
generated C — each compiles in < 1 s, 72 MB RSS, measured locally; CI runs
only at release time, so the next dry run is the first CI build of them); the button
reads "NNR", Preferences → Audio → Receive got "NNR model" (Standard /
Premium, default **Premium**) and "NNR floor" (dB, −50..−10, default −25),
persisted `[rx] nnr_model` / `nnr_floor`, live via `demod_set_nnr()`; CW
modes switch to the CW-trained models automatically (piHPSDR 3.1
`rx_set_mode` parity, set before `SetRXAMode`). `vendor/rnnoise` removed
(75 MB; About / README / nfpm updated). 2.11 rules followed:
`SetChannelState(ch,0,1)` before `CloseChannel` in `demod_destroy` /
`tx_dsp_destroy` (times out after 100 ms once the feed is gone — no
deadlock); wisdom cache renamed **`wdspWisdom01`** with one more plan per
size (progress parser updated, a −1 from `WDSPwisdom` is logged) — **every
install rebuilds its wisdom once on the first start after the update: 8 min
on the dev machine** (`sdrfl-wisdom-test` 483.6 s, second run 0.0 s). New
gate `sdrfl-nnr-test` (in CI): every model slot loads at 48/96/192 kHz AF;
CPU per RX channel, release build, AF-rate independent: Standard ≈ 10 %,
Premium ≈ 20 % of one core. ⛔ Two things to know: (1) without an imported
wisdom the first RXA `OpenChannel` at 48 kHz takes **49 s** (FFTW_PATIENT
filter planning, not the models — the app is covered by `wisdom_ensure`,
a gate that opens a channel is not); (2) every RXA `OpenChannel` parses the
four models and prints ~28 `nnio:`/`nnet:` lines (WDSP's dprintf = printf)
— expect them in the run log at start and at every AF-rate change. 12
offline gates green, headless broadway smoke OK. **Live status
2026-10-27 evening:** ✅ TX into the dummy load (2T + voice overs 7–65 W),
✅ PureSignal 3.0 recalibration (with the calcc.c pre-filter patch below —
without it nothing calibrates), ✅ the CW model switch + NNR on CW by ear
(Richard: "na CW to funguje krásně, už se těším na závod"). ✅ RX NNR on SSB by ear
on weak signals (Richard, same evening: works there too; a loud, clean
station for a proper A/B had not come by yet — by opportunity, not a task).
✅ AM broadcast on 40 m (SAM
is not in the app — #30). ✅ CW TX through TCI (20:44,
Richard's idea: `sdrfl-tci-send -w 10 'cw_macros:0,VVV TEST;'` — KEY CW 11 ms
after the client connected, drive 22 → 17.5 W, SWR 1.1, clean UNKEY after
2.9 s, PS idle as it must be in CW; Richard: "jo funguje"). Richard's call
on issue hygiene the same evening: do NOT hold an issue open for a check that
only happens by opportunity (a contest) — "takhle budeme mít otevřené
všechno"; close when the deliverable is verified, a contest finding becomes a
new bug — **#22 CLOSED 2026-10-27 20:47** (closing comment lists the live
checks and the calcc.c patch → TAPR#10). Left to normal operation: NR2/NB/ANF/AGC by ear, FT8 via TCI, AF
rate switching at run time, the HL2 and the 10E, the first-start wisdom
rebuild on a foreign desktop. Next WDSP work is in tickets
(#23 PHROT, #27 CFC, the EQ milestone on the 2.x free-curve EQ, #28 NNR
tuning setters). The `vendor/pihpsdr` wire contract is still 3.0 — the
piHPSDR 3.1 remote-head mismatch is a separate ticket.
**First live look the same night (Richard, 2T on 20 m, 23:53-23:55; Richard:
"PS se při 2T nějak nechce zafixovat"), diagnosed from the run log + the WDSP
Guide 2.1.1 (Appendix D, GetPSInfo) and fixed 2026-10-27 00:xx:** (1) at
clipping feedback (fdbk 355-358) the PS 3.0 NURBS fitter rejects EVERY fit
(`***** PS: sin²+cos² deviates`), so info[5] (accepted calibrations) never
advanced and the Thetis auto-att — which stepped only on a completed
calibration — sat at 0 dB for a whole over; the trigger is now a new
calibration ATTEMPT, **info[7]** (2.x counts attempts; info[4] is refreshed on
every attempt, accepted or rejected; the first tick of an over only latches the
counter; no attempt in a voice pause = no step). (2) The 1.29-era two-tone
"stall detector" (4 s without a completed calibration → hunt from 0 dB) zeroed
a correct 17 dB (23:54:23) because PS 3.0 legitimately pauses the accepted
count (three rejected fits → internal LRESET) — REMOVED; PS 3.0 has its own
deadlock detector, `info[6] = 2` = "probable severe over-drive" (Guide), now a
once-per-over log line. (3) In the (128, 181] window 35 of 59 fits were still
rejected as `Solution Deviation` (successive solutions differ > 0.10 at 40
points) and every three in a row drop the correction → `CORRECTING` flapping;
Guide Appendix D: a two-tone spacing that divides the sample rate makes the
digitised envelope repeat a few sample values instead of sweeping and "can make
it difficult for the calibration to find all the data it needs" — ours was
700+1900 (1200 Hz divides 96 k and 192 k) → now **700+1937 Hz** (1237 divides
none of 48/96/192 k). The log line reads `cals=accepted/attempts` now. piHPSDR
3.1 additionally calibrates PS with a TX NOISE test signal (PreGen noise, the
Guide's recommended stimulus) — that is the proper follow-up (issue #36).
⛔ Still unverified live after these three changes: the next 2T session decides.
**RESULT THE SAME NIGHT (00:12-02:00) — PS 3.0 CANNOT CALIBRATE THIS G2E, in
our app AND in piHPSDR 3.1; the cause is inside WDSP:** with the fixes, 2T
rejections dropped (Solution Deviation 35 → 3 per over) and auto-att behaved,
but accepted calibrations still stalled and on VOICE 0 of 36 attempts were
accepted (all `mag=0x2`, logged by the new per-attempt diagnostics line
`ps: attempt N rejected — builder status rx_scale/mag/cos/sin/checks`). Proof
chain: (1) `SDRFL_PS_DUMP` captured 42 s of raw feedback = FIVE voice overs concatenated (258 MB; three at drive 31 / att 17 dB, two at drive 36 / att 20 dB — the first over alone is the 20 s canonical case);
(2) a scratch harness (`#include "calcc.c"` → the private struct is visible;
links the release objects minus calcc.c.o; the TXA channel MUST run —
`SetChannelState(ch,1,0)` + `fexchange0` with silent mic — or
`SetTXAiqcStart` blocks the calc thread forever; import wisdom first or
`OpenChannel` plans FFTs for ~45 s) replays the dump through the identical
WDSP and reproduces 12/12 rejections: magnitude NURBS fit `BAD_CONDNUM`,
condition number 1.0-1.16e8 against the 1e8 limit; (3) the data: feedback is
sane (ratio flat down to 33 dB below the TX peak, DC ≈ −50 dB rel. the feedback peak, peaks = SetPk, over-range only the ~16-sample key-on transients) but the coupler/DAC ratio
RISES with level — normalised 0.48 at −30 dB → 1.00 at the peak, i.e. **6.4 dB
of gain expansion** at drive 31 (~25 W voice peaks), so the correction needed
at low level is ~2.1×; (4) WDSP's `PS_NF_MAG_PREFILT_YMAX 1.8` (calcc.c)
pre-filters every point needing > 1.8× before the fit, which empties the low
quarter of the x range and ill-conditions the 20-point uniform NURBS; (5) the
same dump through a SCRATCH copy of calcc.c with the limit at 4.0: cond 14-340,
6 of 11 accepted, correction applied (the rest move to the phase builder);
(6) a synthetic PA (12 % compression, 8° AM-PM, −70 dB noise, built from the same TX stream at the REAL feedback level with ZERO delay)
is accepted 88/88 — ⛔ scaled to the over-range spike or offset by 37 samples it fails too (calcc has no delay search, only host-set delay lines), so the control must be built that way. piHPSDR 3.1 was
built in `/var/tmp/pihpsdr-31` (git archive 3b63530, `make GPIO=OFF`, isolated
`HOME` with a copy of his props + our `wdspWisdom01`, cwd = that config dir or
it ignores it) and run on the G2E by Richard: "chová se to stejně"; its
`calcc.c` is byte-identical to ours and its feed is the same raw 192 kHz pair.
PS 2.0 (1.29) had no such pre-filter — that is why PS worked until the
re-sync. **FILED 2026-10-27 18:5x with Richard's "ano" (two consents: text, then the
upload after the classifier block): https://github.com/TAPR/OpenHPSDR-wdsp/issues/10**
+ public gist https://gist.github.com/OK1BR/febdc1277f59c028cdf034bd63730f04
(Warren's own `print_FitResult_and_Data` / `DataPoints` output of attempt 5,
the same attempt with YMAX 4.0, the gain-vs-level CSV — produced by
`/var/tmp/ps-replay/ps_replay_diag_{211,ymax4} <raw> 1.0 <attempt>`, which
calls the printers calcc.c ships but never calls). Re-measured that afternoon
before filing: first over 12/12 rejected (= live), whole file 1/91 vs 82/87
with YMAX 4.0 (cond 0.95–1.16e8 vs 13–341; the issue text says 1.3e8, an
upper bound taken from a mis-scaled synthetic run — correct it with the next
edit); WDSP's own attempt-5 data: 99.9 % of
the points at x 0–0.1 and 76 % at 0.1–0.2 need > 1.8× → the lowest fifth of
the range is left without data; TAPR's `wdsp 2.11/Source/calcc.c` = ours
modulo trailing whitespace; Warren answers issues himself but in batches (the
September issues got replies on 2026-10-15 with the release) — and in #1 he
refused a setter for a PS #define and pointed source builders at changing it
themselves, which is the precedent for our interim patch. ⛔ The raw recording
offered "on request" is SSB IQ of Richard's own speech — sharing it is his
separate decision. **Open:** (a) Warren's reply; (b) whether the ~6 dB
expansion changes with power — an over at drive 60-70 is still owed; (c) the
interim YMAX 4.0 patch in `vendor/wdsp/calcc.c` (VENDOR.md note + a gate that
fails when a re-sync loses it) — Richard's consent NOT yet given; (d) until
then, PS on the G2E means WDSP 1.29 = release 0.5.2. Evidence kept:
`/var/tmp/ok1br-run-2026-10-26/ps-voice.raw`, `/var/tmp/ps-replay/` (harness,
`scripts/`, `gist/`, `diag-*/`, `issue-draft-*.md`), `/var/tmp/wdsp-guide/`.
**★ INTERIM PATCH LANDED the same evening (Richard's "ano" for step 2; the
ONE sanctioned exception to "vendor/wdsp is not modified"):** `calcc.c:245`
`PS_NF_MAG_PREFILT_YMAX 1.8 → 4.0` with a marker comment, documented in
VENDOR.md "Local patches" (what / why / report / risk / how to drop), pinned by
the new gate `sdrfl-wdsp-patch-test` (reads calcc.c from the source tree,
fails when the value is not 4.0 or the marker is gone; in the CI gate list;
negative check done against a 1.8 copy). Offline: all 13 gates green; the
five-over recording replayed through the patched tree objects calibrates
**86/91** (first over 6/11, cond 13.6–341 — identical to the scratch variant).
`~/.local` refreshed (binary still reports 0.5.2 — no version bump).
**LIVE-VERIFIED the same evening (19:24-19:30, Richard: "kalibrace se chová
mnohem lépe"):** nine **two-tone (2T)** overs into the dummy load on 20 m at
drive 18 / 29 / 36 / 38 (5.5–7 W, 25–31 W, 44–58 W, 48–65 W) — **90
calibrations, 90 accepted, 0 rejected** (the night before 2T stalled and
voice was 0 of 36), CORRECTING within ~1 s of keying and held through every
over, auto-att followed the level changes both ways (19→21→19, 19→12,
12→31→21 dB) with the calibration re-locking within 1-2 s after each step;
TUNE overs sit at state 0 as always (no calibration on a carrier). ⛔ I first
read those overs as SSB voice — the run log did not distinguish: 2T keys
through the same `tx: KEY MOX` line and the over line reports the mic level
regardless (the mic stays open). Fixed the same evening: the two-tone intent
logs `tx: request two-tone=…` and the KEY line says `KEY 2T`. **VOICE
live 19:47-19:49 the same evening ("otestována i řeč"):** five SSB overs at
drive 23 / 26 / 30 / 36 / 38 (voice peaks 11 / 19 / 31 / 48 / 62 W) — **52 of
64 calibrations accepted** (the night before: 0 of 36), CORRECTING reached in
every over and held (never three rejections in a row, so no LRESET); all 12
rejections are `cos=0x2` = the PHASE builder's fit-quality gate, the magnitude
builder (`mag`) passes every time — the same residual the offline replay
showed (82/87, rest in the phase builders). Auto-att followed the level both
ways (21→16→18, 18→15, 15→31→20 dB). ⛔ The drive ~60 recording for the
gain-vs-power question is NOT planned (Richard, same evening: "dej mi s tím
pokoj, pokud o to bude stát, tak si to vyžádá sám") — do it only if Warren asks
in TAPR#10, then: restart with `SDRFL_PS_DUMP=<raw> SDRFL_PS_DUMP_SECS=15`
(captures the FIRST keyed feedback — no TUNE/2T before the over), voice over
at drive ~60, `scripts/amam3.py` + the clean-2.11 replay, and fix the 1.3e8
figure in the issue in the same edit. TX-SAFETY note: the
correction is bounded to the low-level part of the curve, peak pinned at 1.0,
all upstream fit-quality gates unchanged. Step 4: drop the patch + gate +
VENDOR.md section in one commit once TAPR#10 is resolved.


**★ ISSUE #47 — per-band Drive / TUNE memory, DONE + LIVE-VERIFIED + CLOSED
2026-10-27 (eff2f92; Richard on the G2E the same evening: "vypadá to, že to
funguje" — 16 band changes 30/20/17 m restored 49 vs 19 W on both sliders,
TUNE on 20 m keyed at the band's 28 W request = drive byte 27/255, 33–35 W
fwd; closing comment on the issue):** `tx_drive_w` / `tx_tune_w` stay the
LIVE values = the current band's (every reader untouched: tx_push_cfg, HUD,
TCI, digi cap); `band_drive_w[]` / `band_tune_w[]` in the App are the memory,
`tx_drive_store_band()` (the `pan_store_band` idiom) in every writer — footer
sliders, TCI `drive` / `tune_drive`, the digi clamp — and `band_apply()` swaps
the band's values in BEFORE the band-stack mode toggle (so the digi clamp acts
under the new band's mode) and syncs both footer sliders AFTER it (a slider set
re-fires its handler; `app->tune_scale` is new), logging `tx: band 40m → drive
30 W, tune 10 W` when they change. Persisted as `drive_w_band` / `tune_w_band`
("key=W;…", the `pa_cal` idiom) in the radio's TX-cal group; the scalar
`drive_w` / `tune_w` keep being written with the current band's values = the
seed for every band on the first start after the update (absent table = the
marker, no `_v`) and the fallback for a band missing from the table. ⛔ The
non-G2E branch in `start_radio` clears both tables with `pa_cal` — the G2E's
100 W table must never seed a 10 W radio. Digi cap `drive_digi_max` stays ONE
per radio (PA-protection ceiling; per-band digi power = the band's Drive).
Pure helpers `settings_band_table_parse/format` in settings.c; new gate
`sdrfl-settings-test` (81 checks: helpers, migration seed, no leak between
bands, missing band → scalar, ⛔ `[tx]` vs `[tx-hermes2]` isolation; scratch
config under a temp XDG_CONFIG_HOME; in CI). Verified offline: 14 gates, and
the real app on a pre-#47 config in the broadway lab wrote both tables seeded
40/15 W with `[tx-hermes2]` untouched; his own config seeded 19/28 W on the
first start. Safety chain unchanged: same `[0, pa_watts]` clamp, same
`tx_calc_drive_byte(drive_w, pa_cal[band])`.

**★ ISSUE #46 — TCI transport: Unix socket + optional TCP, DONE IN CODE
2026-10-27, LIVE-VERIFIED + CLOSED 2026-10-28 (see the end of this entry):**
one lws context with two explicit vhosts
sharing the protocol table, the service thread and the 500 ms state tick —
a **Unix socket** for local clients (default on,
`$XDG_RUNTIME_DIR/sdr-for-linux/tci.sock`, directory 0700 + file 0600,
removed on stop; a path another LIVE server answers on is refused instead of
unlinked — lws unlinks before bind, a second instance must not steal the
first one's clients) and **TCP** (default on; all interfaces = the old
dual-stack bind, or 127.0.0.1 only = `iface "127.0.0.1"` + DISABLE_IPV6 on
that vhost). Preferences → TCI: Server (switch + a live "Listening on" row),
Unix socket (switch + path entry with apply button, empty = default), TCP
(switch + Scope + Port); every listener change restarts the server like the
port always did. Persisted `[tx] tci_unix/tci_sock/tci_tcp/tci_tcp_local`;
absent keys = socket on + TCP on all interfaces, so nobody loses the port.
About → Debug Info prints what is actually bound. API:
`tci_server_start(const TciListen *, ops)`, `tci_server_listeners()`; socket
peers listed as `unix <comm>[pid]` (SO_PEERCRED). `sdrfl-tci-send -u <path>`.
⛔ Two lws facts (details: TCI-SCOPE "Transports"): (1) the CLIENT dials a
socket via `address = "+/path"`, NOT the URL path — the mirror tickets
skimmer-for-linux#39 / log-for-linux#32 say "path with the + prefix", which
is wrong (correct them before the sibling sessions start; public text needs
Richard's OK); (2) `lws_service()` ignores its timeout argument since 3.2 —
the send tool's `-w` window was a wall clock checked between calls and HUNG
against a quiet server (the gate's stub; a live radio's chatter had hidden
it since July): now an `lws_sul` timer whose callback also calls
`lws_cancel_service()` (a sul fires BEFORE the poll, the flag alone does not
return). Gate `sdrfl-tci-test` (149 checks): the whole suite over TCP and
again over the socket, TCP off → nothing accepts, socket 0600 in a 0700 dir
and gone after stop, scope by raw connects to the LAN address, both
listeners with a client on each and one broadcast, a foreign live socket
left alone, `sdrfl-tci-send -u` against the live socket;
`SDRFL_TCI_TEST_HOLD=<s>` keeps that stub server up for poking a client
under development (socket + 127.0.0.1:40123). Offline: 14 gates green;
broadway lab: the TCI page renders, no GTK criticals (⛔ the lab must
isolate `XDG_STATE_HOME` too — the first run rotated Richard's real run
logs); the server itself never starts in the lab (discovery fails before
`tci_apply`). TX path untouched. **Live 2026-10-28, server side, on
Richard's running instance (build-release of 5a9a31e):** log-for-linux#32
landed (23cf6c3, closed the same day) and its session did TCP off → the
server rebound the socket alone (run log 15:33:25), the log reconnected over
it, `ss -ltn` without 40001; 15:34:44 both listeners back, the log stayed on
the socket. Then a scratch lws IQ client (`iq_start:0;` only — ⛔ never send
`iq_samplerate` to a live server, it is sticky + persisted) 10 s per
transport: unix 192 012 Hz measured vs TCP 191 992 Hz, both 937 blocks /
15 411 776 B / max inter-block gap ~12 ms, Send-Q 0 on the socket; handshake
+ `start;` round-trip over the socket, 127.0.0.1 and the LAN address
192.168.1.12 (the run log names each peer); gate 149/0. Not covered: a
skimmer over the socket — the client does not exist yet (skimmer-for-linux#39
is untouched; its ticket text still says "path with +", which is wrong — the
`+` goes in the lws ADDRESS; correcting it needs Richard's separate OK) and
no second machine for a truly remote TCP client (the all-interfaces bind is
unchanged behaviour, gate-checked by raw connects to the LAN address).
Richard's call: closed, the skimmer check is #39's deliverable. ⚠ Tooling
trap: `sdrfl-tci-send -h` with no host argument falls through — "-h" becomes
a TCI command and the tool dials the live instance on 127.0.0.1 for 2 s.

**★ ISSUE #43 — TCI 2.1 Stream header `count`, DONE 2026-10-31 (gate-verified,
closed with the commit; the live "skimmer decodes with the new pair" check is
skimmer-for-linux#38's deliverable — the #46/#39 precedent, accepted by
Richard):** word 8 of every Stream header is the TCI 2.1 packet counter (spec
2.1 p. 10, read first-hand: "incremented for each packet within a stream …
kept separately for the RX audio stream and the TX_CHRONO stream and is reset
when switching between TX and RX"). IQ counts from 0 at `iq_start` and runs
straight through our own TX and through `iq_samplerate` changes; RX audio
counts from 0 at a fresh `audio_start` and restarts with every `trx:`
notification (the server sees a GUI/pedal key only through the reporter's
poll, so the restart is tied to the notification a client can see —
`stream_counters_trx()`, idempotent, at all three `trx:` broadcast sites);
TX_CHRONO counts from 0 when a client takes TX (`trx:0,true,tci`), per over.
`iq_stamp:N` is a LAYOUT version now, echoed as served: 0 = count only, 1 =
the legacy image (stamps at 8–10, NO counter — byte-identical to what the
live skimmer reads; ⛔ drop it one release after the one that ships #43), 2 =
count at 8 + stamps at 9–11, N > 2 served as 2. piHPSDR 3.1 leaves word 8
zero. `sdrfl-tci-test` 149 → 191 checks (both transports; strict: the first
block after an `iq_stamp` echo already carries the new layout — flag under
s_lock before the echo, FIFO order), stable over four runs, negative-checked
against the pre-#43 server (28 new checks fail, the layout-1 checks pass);
all 14 CI gates green. TCI-SCOPE "Streams" + "Family extension" rewritten.
**Live look the same evening (22:03–22:05, Richard: "spusť upravenou binárku
a ověřit co server posílá"):** the new build started against the G2E
(14.333 MHz, 1536 k), a scratch lws client (`iq_stamp:2;iq_start:0;`, never
`iq_samplerate`) over the unix socket AND over 127.0.0.1:40001, 12 s IQ at
192 k + audio each: 1125 IQ blocks counted 0..1124 with no gap on both
transports, words 12–15 zero, word 9 = `dds:` at every settled block, two
TCI retunes (±5 kHz via `vfo`) each produced exactly ONE boundary block
(offsets 596 and 1232 frames, new centre right) — the retune reached the
stamps 10 ms after the `dds:` text; RX audio 281 / 188 blocks counted from 0
with no gap, 9–15 zero. The installed skimmer-for-linux (layout 1, TCP)
connected and logged `IQ stream up … centre stamps on`. **22:12–22:17, the
RX-audio restart on a REAL TX/RX switch:** the same client on `audio_start`
for 5 min while Richard keyed TUNE twice at drive 0 — all four `trx:`
notifications (true/false/true/false) were followed by an RX-audio block
with count 0 (2280→0, 93→0, 46→0, 69→0), 14 063 blocks otherwise gapless,
9–15 zero; the skimmer froze its decoder (`TX hold`) 283 ms after KEY, i.e.
the `trx:` broadcast arrives with the reporter tick. ⛔ Still NOT exercised
live: the TX_CHRONO count (needs a TCI-audio TX client keying — gate-covered
only); the skimmer's waterfall was not looked at (Richard's eyes).

**★ ISSUE #30 — SAM mode (WDSP synchronous AM), DONE + LIVE-VERIFIED +
CLOSED 2026-10-31 (same evening, Richard on the G2E, 49/41 m broadcast:
SAM beats beyond ±2 kHz where AM does not and relocks inside; Both / LSB
only / USB only audibly differ on the 5 kHz raster and with a 6.6k/5.2k
filter the side away from the louder neighbour leaves only the station's
own noise; restart came back in SAM + USB only + 10k + 7.265 MHz; carrier
levelling not A/B'd by ear — inaudible on strong Europeans, by
opportunity on a fading DX signal, not held open. Lesson from the same
evening: "no radio found" was the PC sitting behind a SECOND router on
10.0.0.x — the G2E answers ping through it but no UDP discovery, directed
or broadcast, and the P2 stream needs fixed UDP ports anyway: the PC must
be on the radio's L2 segment, 192.168.1.x; the picker's "IP address (other
subnet)" field is the directed probe for routed radios and `SDRFL_RADIO_IP`
skips the picker):** `DEMOD_SAM = 10` (= WDSP RXA_SAM /
TXA_SAM) is back in the mode strip after AM (the strip grew 390 → 437 px in
the 1900-px lab; the window minimum is not a topic, the number is just on
record). SAM shares the AM filter table (piHPSDR filterSAM = filterAM, default
6.6k) and the AM AGC group; key `a` cycles AM → SAM → AM. **Sideband select**
(WDSP `SetRXAAMDSBMode`, Guide §5.3.8: both / LSB only / USB only — a phasing
selector inside the detector, NOT a filter, the station need not be centred)
is a linked toggle row in the **Filter dialog**, visible in SAM only, persisted
`[rx] sam_sb`; the readout passband line carries a "· LSB only / · USB only"
tag; no sideband geometry on the spectrum (flo/fhi untouched). **Carrier
levelling** (`SetRXAAMDFadeLevel`, the WDSP "fade leveler") is a switch in
Preferences → Audio → Receive, applies to AM AND SAM, default ON = WDSP's own
default = what AM did before the switch existed; `[rx] am_fade` (absent → on).
Engine: `apply_amd()` re-applies both after every `SetRXAMode` (plain field
writes in amd.c, no reset) — `demod_set_sam_sideband()` / `demod_set_am_fade()`,
cached before the channel exists. ⛔ PLL capture is ±2 kHz about the dial
(create_amd fmin/fmax, no setter): tune within 2 kHz of the carrier or SAM
beats; CTUN is fine (the shifter brings the dial to 0 first). **TX in SAM =
AM TX** by parity (TXA.c `SetTXAMode`: TXA_SAM runs the AM modulator; piHPSDR
transmitter.c:2222 groups modeSAM with modeAM) → `tx_passband` (−high, +high);
`mode_is_voice()` includes SAM — ⛔ it must agree with tx_run's exclusion-based
`is_voice`, else MOX keys with no mic capture (a carrier-only over). TCI: `sam`
is a standard ExpertSDR3 name (piHPSDR advertises SAM) → `modulations_list:
am,sam,lsb,…,rtty` (rtty stays LAST), `modulation:0,sam` round-trips;
log-for-linux maps unknown names to NULL, so a SAM QSO does not auto-set AM in
the log (one-line sibling ticket, not filed). Gates: `sdrfl-tci-test` (+2 per
transport), `sdrfl-settings-test` (+2: absent keys keep the caller's defaults,
sam_sb/am_fade round-trip); 14 offline gates green. Broadway lab (persistent
headless Chrome over CDP connected BEFORE the app starts — the one-shot recipe
gave a 1024-px broadway screen; `[debug] log=0` in the scratch config or the
output vanishes into the isolated run log): SAM restored from `mode=10`, the
sideband row shows in SAM only, "USB only" persisted as `sam_sb=2`, the `a`
key cycled the modes, the Audio page shows the switch ON, no GTK criticals.
**Live protocol (closes the issue):** an AM broadcast carrier — SAM lock vs
AM (no beat inside ±2 kHz, no hum on fades), LSB only / USB only audibly
drop one side, levelling on/off on a fading signal.

**★ ISSUE #23 — TX phase rotator (WDSP PHROT), DONE IN CODE 2026-10-31,
`needs-live-check` + `at-the-radio` (Richard's "dobre" on the design and the
row placement):** the WDSP TXA phase rotator — four first-order all-pass
stages right after the mic gain, flat amplitude, differential phase →
symmetric speech waveform → lower peak-to-average, so the ALC runs a higher
average level at the same peak (Guide 2.1.1 §6.3.10 / §12.2). Engine:
`tx_dsp_set_phrot()` / `tx_dsp_phrot_reset()` / `tx_dsp_get_phrot()` in
tx.c with an apply-on-change cache; applied from both tx_run knob sites via
the pure `tx_phrot_active()` (tx_run.h: voice mode + live mic + MOX, never
TUNE / two-tone — the PostGen replaces the output there, but the rotator
would optimize on room noise); `tx_mode_is_voice()` is now the one voice
table (is_voice in tx_run uses it). Preferences → Audio → Transmit, after
Gate depth: "Phase rotator" (default off), "Rotator corner" 50–2000 Hz
(default 338; read-only and following the optimizer while Auto is on),
"Auto corner" (WDSP A/B optimizer, locks → the corner is written back and
persisted; the search restarts at each start), "Reset optimizer".
Persisted `[tx] phrot / phrot_hz / phrot_auto`. TX HUD line `Asym in N %
out M %  fc F Hz · auto/locked` (teal when out < in − 2 pts), UNKEY over
line with asymmetry in/out + corner. Stage count 4 set explicitly (the
Guide's documented default; TXA.c creates 8, piHPSDR runs 2 at 600 Hz and
never uses the optimizer). ⛔ **Three things learned:** (1) the PHROT
setters are NOT no-ops on unchanged values (Corner / Nstages free +
re-allocate the all-pass history, Run(1) zeroes the asymmetry envelopes) —
the DEXP bug class; tx.c pushes on change only and under Auto never pushes
the cfg corner (it would restart the search at every A/B step); the gate's
re-apply tripwire catches a missing cache (negative-tested: Run or Corner
per block → different waveform, WDSP metrics collapse); (2) the WDSP TXA
output puts USB on the −f side of the complex baseband (section 1 of the
gate knew; the DUC flips it) — measure components at −f; (3) WDSP runs the
TXA chain in its own thread (fexchange0 only queues), so a metric read right
after the last block may miss it → 5 % slack on the WDSP readout in the gate,
the output IQ itself is bit-exact. Upstream behaviour worth knowing: every
unkey flushes the TXA chain → the optimizer's 15 s counter restarts, it
steps only inside overs longer than 15 s (contest overs never move it; a
3–5 min calibration over into the dummy load does). **Offline:** 14 gates
green; `sdrfl-txdsp-test` 48 checks: a 4-harmonic cosine-phase test wave
goes from asymmetry 0.446 to 0.065 (WDSP's own in/out readout agrees),
amplitude flat to 0.000 dB, RMS unchanged, re-apply transparent, optimizer
armed under Auto, the mode/keying policy table. Broadway lab (seeded
config): the four rows render in order, 1/300/1 round-trips, Auto switch +
Reset work (Reset also moved the slider → the weak `phrot_scale` pointer is
valid); slider dimming under Auto and the live-follow were NOT seen (trough
clicks do not register in the lab). `~/.local` refreshed (19:41). **Not
verified at all: the effect on speech** — no mic recording exists on the
machine (`mic48k.f32` nowhere), so the ticket's replay step waits for one.
**Live protocol (Guide §6.3.10):** SSB into the dummy load with the rotator
on → the HUD `Asym in/out` must show out < in; then Auto corner with 3–5 min
of speech in ONE over → "locked", the slider adopts the corner; off-air
listening check that the audio stays clean. Peak-to-average numbers would
need 1–2 min of speech recorded with `SDRFL_TX_DUMP` while keyed into the
load, then a replay harness (gate_replay.c from issue #1 is gone;
`/var/tmp/ps-replay` is the pattern).
**LIVE + OFFLINE RESULT THE SAME EVENING — #23 CLOSED 2026-10-31 (Richard's
"ano"):** his instance restarted onto the new build (20:22), four PTT overs
at drive 0 with the rotator on: HUD/log asymmetry out 2.5–3.4× IN (in 2–6 %,
out 5–16 % raw; the 30 s EMA understates short overs, fixed the same evening
by the fill correction `TX_PHROT_ASYM_EMA_S` — −1/"--" in the first second).
Then a 38.7 s mic recording (`SDRFL_TX_DUMP`, four overs, kept in
`/var/tmp/ok1br-run-2026-10-31/txdump`, his voice, stays local) replayed
offline through the real chain at 15 corners (scratch
`/var/tmp/phrot-sweep/sweep.c`, trashed): **no benefit at any corner** for
his Neumann + SPL chain — on-air pos/neg asymmetry 5.7 % without the rotator
vs 29 % at 338 Hz, average power at the same 99.99-percentile envelope peak
−0.24…+0.15 dB on the clean chain and −0.55…−0.01 dB with his PROC 5.9 dB
(COMP already turns peaks into average; a lower crest ahead of it clips less).
WDSP's in/out metric, the live log and the offline replay agree, so the
feature works as designed and its readout tells the truth; the Guide's
premise (asymmetric speech, 10–25 %) simply does not hold for this chain.
Richard's call: rotator OFF for him, the feature stays default-off. Auto
corner was never exercised live (nothing to find). Lesson for the family:
the SSB quantity that matters is the analytic ENVELOPE peak, not the real
waveform's pos/neg — a single-sample envelope max suggested +1 dB at 1 kHz,
the 99.99-percentile peak said ±0.1 dB. The dump stays active in his running
instance until its next restart.

**★ ISSUE #48 — RX + TX PARAMETRIC EQUALIZER (the 2026-08-01 milestone), DONE
IN CODE 2026-10-31/11-01, LIVE-VERIFIED + CLOSED 2026-11-01 (see the end of
this entry):** the band model
(frequency / gain / Q; peak, low shelf, high shelf = the RBJ Audio-EQ-Cookbook
analog prototypes) lives in `src/engine/eq.[ch]`, NOT in WDSP — the TAPR 2.11
equalizer is a continuous-gain FIR fed by a ≤ 256-point frequency/gain profile
and has no Q anywhere (Thetis got one only by forking its `eq.c`; piHPSDR 3.1
drives ten points linearly from spin buttons). The app evaluates the analytic
curve on an ADAPTIVE grid (log seed + each band's centre/half-bandwidth points,
then the interval with the largest linear-interpolation error is split until
all are within 0.01 dB or the cap; 0 Hz first, Nyquist last so WDSP's 4th-power
cutoff never engages — `ctfmode 1` is documented but not coded) and pushes it
as a plain `SetRXAEQProfile` / `SetTXAEQProfile`; `vendor/wdsp` untouched. ⛔
Pushed on change only (every push rebuilds a 16384-tap impulse — the DEXP/PHROT
class); re-pushed when the channel is re-created. The grid is built OUTSIDE
`d_lock` / `t_lock` (target vs pushed arrays; the refinement caches interval
errors and re-probes only the two intervals a split creates — the first cut
rescanned everything and cost 7.5 ms per 8-band grid under the chain lock, now
0.23 ms; the gate reports the number). RX: ahead of the AGC,
bypassed by us in DIGU/DIGL/RTTY (TCI RX-audio decoders get raw audio), not
computed by WDSP while NNR runs a CW model (Guide §5.3.20) — `demod_eq_state()`
0/1/2/3 drives the dialog's state line and the readout's `· EQ` tag. TX: the
pre-EQ between the gate and the leveler under the shared predicate
`tx_voice_proc_active()` (= the rotator's rule; `tx_phrot_active` is its
alias), `EQ` tag on the TX HUD line while it acts. **Equalizer dialog**
(header-bar icon `sdrfl-eq-symbolic`, `app.eq`, key `e`): RX | TX pages,
on/off switch row, the curve on a log axis 20 Hz–10 kHz / ±18 dB with the
chain's passband shaded, faint per-band bells + the summed response (RX green,
TX red), draggable nodes (drag = f + gain, wheel = Q, double-click = add,
right-click = remove), one row per band (type / Hz / dB / Q / remove), Add
band + Reset, a 4 Hz state line. Persisted `[rx] eq` + `eq_bands`, `[tx]` the
same ("type:f:g:q;…", locale-safe); one profile per side, per-mode profiles out
of scope. Gate `sdrfl-eq-test` (87 checks, in CI; `SDRFL_WISDOM_DIR=
~/.config/sdr-for-linux/wisdom/` = a 2 s run): shapes, grid, persistence, the
predicate table, and the REALIZED response of the real RX path (demod.c at
48/96/192 kHz AF, within 0.1 dB of the curve at every tone) and TX path (tx.c,
within 0.04 dB), apply-on-change tripwires, bypass states. ⛔ Two gate
lessons: (1) the RX tones must go in as (cos, −sin) — the HPSDR wire IQ is
spectrally inverted; with (cos, +sin) only −100 dBFS of stopband leakage
reached the tap and it STILL tracked the EQ curve to 0.2 dB, so a ratio check
alone proves nothing without an absolute level check; (2) `SDRFL_WISDOM_DIR`
without the `wisdom/` subdir rebuilt a stray 8-min `wdspWisdom01` in
`~/.config/sdr-for-linux/` (trashed). Broadway lab (5 rounds, CDP driver
extended with dbl/rclick/drag/wheelat + `LAB_SEED_SED`): every gesture and
both persistence paths proven; an AdwDialog keeps its grown height when rows
go away (coordinates stay valid after removals, shift after additions); the
rebuilt rows showed −/+ and chevron icons only on the LAST row — most likely a
broadway icon-texture artifact, ⛔ look at the rows live. 15 offline gates
green. **Live 2026-10-31 23:52–2026-11-01 00:05 (Richard on the G2E, his
instance restarted onto the installed build by script — SIGTERM, 6 s, setsid
launch with `SDRFL_RADIO_IP`):** the dialog opens by icon and `e`, bands
add/drag/remove on the curve, RX EQ audibly shapes the audio ("vypadá to, že
EQ funguje"; a deep low cut: "hloubky to usekne skoro jistě… pěkný"), TX pre-EQ
acted in two MOX overs at drive 0 with three bands ("jo asi to i funguje"),
both profiles persisted in his config. **CLOSED** with his "ano" (closing
comment on the issue; the 2026-10-27 hygiene rule: not held open for
by-opportunity checks). Left to opportunity: a careful by-ear A/B on a strong
clean station (none was on the band at midnight) and the TX spectra EQ off vs
on from a dummy-load over — a finding becomes a new issue. Deviation from the
issue text: no Delete key, removal is right-click or the row button. The
broadway row-icon artifact was not reported live.

**★ ISSUES #16 + #17 LIVE-VERIFIED + CLOSED 2026-11-01 (01:16–01:53, Richard
on the G2E; #18 stays open — "by ear, another time"):** the link loss was
SIMULATED from the PC, nothing physical: a scratch script waits for the `KEY`
line in the run log, then an nftables table (`inet sdrfl_linkloss`, input
chain, `ip saddr 192.168.1.247 drop`) drops every inbound packet from the
radio for 10 s and is deleted (trap on every exit; `sudo -n` works without a
password here, no other firewall) — HP-status + IQ stop while our sender keeps
running = exactly the guard's stimulus; the radio keeps streaming, so the
stream resumes with one DDC sequence jump, and the listener logs `no packets
from the radio for 3 s` and survives. Richard just sits with the pedal.
Results (the #16 closing comment has the log excerpts): a pedal-keyed over
dropped 0.64 s into the outage (`footswitch ignored — no radio status for
0,5 s`), the pedal release during the outage was invisible to the host and the
first real status packet decided (`footswitch live again (pedal released)`,
no re-key); TUNE released at 1.0 s (`radio link lost while keyed`), the
button popped, no re-key, three identical runs. ⛔ The `radio link lost` line
does NOT appear in the pedal case — the 0.5 s guard unkeys before the 1 s
release can fire. **Finding → fixed the same hour (6331c4f):** the reason text
flashed in a GtkLabel in the top strip behind MON and Richard did not see it; a
red badge drawn over the spectrum was "pěst na oko", a libadwaita toast
(mockup) "still not it" — what he approved, from a mockup, is a FIFTH LINE of
the readout block in the block's own typography (FONT_UI 15·RO_S), TX red, no
icon, the same 4–6 s. ⛔ Two lessons: (1) during a link loss NO analyzer frame
arrives and the frames drive the redraws — anything drawn in the display for
that window needs the tick to `queue_draw` while armed (+ once more to clear);
(2) for anything visual show Richard a MOCKUP first (grim screenshot of his
window + a PIL composite → `~/Downloads`, opened with `xdg-open` under the
app's own environ) and touch the source only after his "ano". #17: six TUNE
overs on 20 m at 17–38 W on the real antenna, SWR 1.02–1.07 / 1.00, "chová se
to normálně"; the high-SWR trip half not tried (no mismatched load here,
never an open antenna on purpose; gate-covered). #4: a third no-reproduce
(three dry-key TUNEs on 10-31, zero GTK warnings in the run log). TAPR
firmware#4 and wdsp#10 still without a reply. Side facts: Hyprland tiles the
window at 1257 px, below GTK's 1534 minimum, so the strip and footer are
clipped (not a topic, on record); a restart that works from a Bash tool =
`mapfile -d '' ENVS < /proc/$PID/environ; env -i "${ENVS[@]}" setsid -f
~/.local/bin/sdr-for-linux` after SIGTERM + 6 s — the auto-mode classifier
blocked it once when chained after a build, so run it alone, after his "ano".

**★ RELEASED 2026-11-01: v0.6.0 — the equalizer release on WDSP 2.11**
(tag on `daebd96`, 67 commits after 0.5.2; Richard's "ano, vydej to" at
02:54 covered the notes AND the publication in one go). Content: #22 WDSP
2.11 + NNR, #48 parametric EQ, #30 SAM, #46 TCI Unix socket, #43 TCI 2.1
counter, #47 per-band drive, #23 phase rotator (default off), #16/#17
footswitch guard + SWR floor, #18 gate hold, run log (#20 closed by the
README commit), the calcc.c PS patch, `sendto` recovery. Checklist walked
in one session (scratch `/var/tmp/rel060`): 14 CI gates from
`build-release` all PASS; **first-start lab without a wisdom cache** on
the 0.6.0 binary (broadway, isolated XDG config + state, no radio): the
progress window came up, `wdspWisdom01` was built in ~7.5 min, the main
window followed and About read 0.6.0, a second `sdrfl-wisdom-test` against
that cache imported in 0.0 s; `makepkg -C -f` from a `git archive` of the
bump commit = a real 303-step build, packaged binary 0.6.0, namcap clean;
CI dry-run 41260901736 green — the FIRST CI compile of the NNR models and
the first CI run of `sdrfl-wdsp-patch-test` (gates 6.5 min, artifacts
5 min); its AppImage reported 0.6.0; notes EN + CZ shown before `gh
release create`; tag CI 41262987243 attached AppImage/.deb/
.rpm; the public AppImage reports 0.6.0; `~/.local` refreshed. ⛔ I had
also uploaded the EQ demo video as a release asset and written "attached"
into the notes — WRONG: Richard's 00:48 instruction meant the X post only
("to video bylo na X"); asset deleted and the two sentences removed from
the notes at 03:2x, the same hour. The video stays in `~/Downloads` for
the X post. ⛔ **Packages are SMALLER than 0.5.2** (AppImage 40.6 vs
48.9 MB, .deb/.rpm 10 vs 18 MB): rnnoise's weight headers (~15 MB each)
left with #22 and the four NNR model objects total ~11 MB — the local
release binary is the same size as the CI one (13.5 MB), so this is
expected, not a missing component. README: issue #20 text (run log
paragraph, G2E gateware row, 10E/HL2 "last live run on 0.5.x"), the
wisdom rebuild after the update, the PS patch + piHPSDR 3.1 mismatch under
Known limitations. **Not done this time:** the headless GNOME Shell lab on
the artifact (GTK 4.22 → GL unchanged since 0.5.2, judged not worth it),
the AppImage with live radio data, and the README screenshot (still the
0.5.1 one — two candidates cut from the EQ demo recording wait in
`~/Downloads/sdr-0.6.0-readme-*.png`, Richard did not answer; a docs
commit on main any time). #19 stays open (not a release-session change).
AUR 0.6.0-1: built from the tag tarball (sha256 `bed4fb32…6501`, downloaded
twice), packaged binary 0.6.0, namcap clean, `.SRCINFO` regenerated, local
commit `b752d31` — **pushed 03:1x with Richard's separate "ano"** (the
consent named the SSH to `aur@aur.archlinux.org`; pinned ed25519 host key
matched under `StrictHostKeyChecking=yes`), verified by `git ls-remote`, a
fresh clone and the AUR page ("Package Details: sdr-for-linux 0.6.0-1"
via webget right after the push). The SSH-log hook caught both commands.
Lesson from the video: a step that comes from an EARLIER session's
memory and goes out publicly must be named as its own line before it is
done, never buried inside a text he approves for something else. ⛔
**`gh release create --target main`, never a commit SHA:** I created
v0.6.0 with `--target <sha>` and the release page lost its "N commits to
main since this release" line (GitHub takes the branch from
`target_commitish`; a SHA names no branch) — Richard noticed at 03:2x,
`gh release edit v0.6.0 --target main` brought it back ("5 commits to
main since this release" within two minutes; the tag stays on daebd96).
Every earlier release was created with `--target main`.

**★ ISSUE #51 — TCI IQ stamps of a stream started under CTUN carried the
DIAL, FIXED + LIVE-VERIFIED 2026-11-29 (d19e7ef; closed with the commit,
the live check on the G2E followed the same evening — end of this entry):**
`iq_start` seeded the client's stamp from `s_ops.get_freq()` while every
other stamp site and the `dds:` label use `centre()`; under CTUN a stream
started with the dial off-centre stayed stamped dial − centre off until the
centre next moved (found in a skimmer-iq-record recording of 2026-11-21:
26 min, 18 kHz). Fix = `centre()` in the `iq_start` branch of
`tci_server.c`. ⛔ Why the gate never saw it: the `tci_test` stub was
Model A only (centre == dial), so NO stamp site could fail on reading the
dial — the stub now has `S.ctun` (`vfo` moves the dial alone, `dds` moves
the centre and the dial rides along, like gui.c `tci_set_centre`) and a
section 8 runs the stamps with the dial 18 kHz off: start under layout 1
and 2, first stamp == `dds:`, a dial move leaves the stamps alone, a centre
move lands as the new centre. **Second bug the new section caught, fixed in
the same commit:** `tci_server_iq_push` drops every frame while no client
is subscribed, so the frame count stands still while wall time runs on —
and the capture clock (offset = time − frames/rate, min over two 1-s
buckets) kept its old minimum across an `iq_stop` + `iq_start` shorter
than the pusher's 200 ms stall test, so the next centre change was stamped
late (observed: the test's centre move did not show in four blocks, 6 of 6
runs; "late by the pause, for up to 2 s" is the arithmetic, not a
measurement). The first subscriber's `iq_start` now invalidates the clock
(`stamp_note_freq` falls back on the frames ringed so far until the next
push re-seeds it). By reading only, not reproduced: the same stale clock
after a LONG pause gave an event noted between `iq_start` and the first
push an index far in the future, which would block that client's stamp
queue head-of-line — the restart closes that window too. `sdrfl-tci-test` 191 → 207
checks, three clean runs; negative checks: the HEAD server fails 12 (first
stamp 7027000 = the dial vs centre 7045000), without the clock restart 4;
15 CI gates green in `build`, the gate also in `build-release`.
TCI-SCOPE "Family extension" updated. The released 0.6.0 carries the bug
(only under CTUN, only for clients that read the stamps = skimmer-for-linux);
a 0.6.1 is Richard's call. Not looked at: whether the live skimmer's RBN
spots were off on 2026-11-21 (the issue says so too). **Deployed the same
evening (Richard's "můžeš", 21:25):** `meson install -C build-release`,
his instance restarted onto it by script; the radio came up on 80 m, the
skimmer and the log reconnected over the Unix socket within 4 s. A scratch
lws client (`iq_stamp:N;iq_start:0;` only) read the first blocks under
both layouts: count from 0, stamp 3524329 = `dds:` = `vfo:` — a sanity
look, NOT a check of the fix, because with CTUN off the dial IS the centre.
**The check that counts, 21:48 (Richard switched CTUN on and dragged the
spectrum):** `dds:0,3521329`, `if:0,0,15215`, `vfo:0,0,3536544` — a fresh
`iq_start` under layout 2 and again under layout 1 gave first stamp
3521329 = the centre in every block (the old binary would have said
3536544), count from 0. The clock restart was not exercised live (the
skimmer stayed subscribed, so there was never a first subscriber). ⛔ Restart
recipe correction: his instance is normally started from the launcher, so
its environ carries NO `SDRFL_RADIO_IP` — a relaunch with the copied
environ alone stops in the radio picker; add `SDRFL_RADIO_IP=<the radio
from the run log>` and drop the stale `XDG_ACTIVATION_TOKEN` /
`DESKTOP_STARTUP_ID` / `GIO_LAUNCHED_DESKTOP_FILE_PID`.

**★ RELEASED 2026-09-12: v0.5.1 — the control-surface release.** Two
VFOs (A/B, A=B), CTUN, the Filter/AGC dialogs, the draggable divider, the
red TX filter footprint, AF true mute, 60 m USB, SDR-15 discovery dedup,
SDR-21 EINTR listener fix, SDR-9, TCI dds/vfo-on-tune + IQ centre stamps.
Checklist walked in one session: 11 offline gates, headless About = 0.5.1
(`dbus-run-session` + isolated XDG + broadway, no radio), CI dry-run green
(run 34703819744), notes EN + CZ approved by Richard BEFORE `gh release
create` (title plain "SDR for Linux 0.5.1"), tag CI (34704571844) attached
AppImage/.deb/.rpm, public AppImage reports 0.5.1, AUR 0.5.1-1 built with
`makepkg -C` (packaged binary 0.5.1, namcap clean, pinned host key
unchanged). README refreshed: screenshot cut from Richard's own screen
recording (`ffmpeg -vf fps=1/2.5` frames → pick → crop to the window's
2 px border; the recording's background is pure black on his rice, so
crop by the border line, not by darkness), SAM dropped (never selectable),
a Mouse & keys paragraph, companion apps (skimmer-for-linux,
log-for-linux). SDR-14 closed the same day (step 2 immaterial — see the
BACKLOG closing note; window-min-width is not a topic). ⛔ `gh` needs
`-R OK1BR/sdr-for-linux` when run outside the tree. Next: the EQ milestone.

**★ RELEASED 2026-08-25: v0.5.0 — the G2-tested release.** Same-day
turnaround on W1IZZ's round 2 (gh#3, evaluated in RADIOS-SCOPE §7.2): his
run confirmed SDR-1 (raw 544 → 13.9 V; no PSU reference reading), SDR-8
gone, **PureSignal with numbers** (feedback 151 in the 129–181 window,
auto-att 14 dB, correcting → S5 🟢) and 30 m 50.4 / 60 m 50.0 dB on the
new buttons; his two display notes became **SDR-11** (supply readout:
wall-clock EMA 1500 ms + 0.1 V resolution + theme-foreground instead of
the fixed green + 8 px edge margin — live-verified on the G2E the same
day incl. the light theme, forced per-instance via
`ADW_DEBUG_COLOR_SCHEME=prefer-light` in the broadway lab; the G2E's
13.45 V sits exactly on the 0.1 V rounding boundary and holds).
G2 status → **"live-tested by an external operator"** (README hardware
row + a Credits entry for Dr. Lawrence W. Gray, W1IZZ). Checklist walked:
11 offline gates, CI dry-run first, headless About = 0.5.0 (⛔ run under
`dbus-run-session` — Richard's desktop instance owned the D-Bus name),
notes EN+CZ approved before `gh release create`, tag CI attached all
three artifacts, public AppImage reports 0.5.0, AUR 0.5.0-1 pushed with
consent (398805c, fresh clone + webget verified), reply to Larry posted
with consent (issuecomment-5414226078; round 3 = optional §7 leftovers:
dry-key, SWR-trip, CW), `~/.local` refreshed. ⛔ Lessons: (1) **release
titles are plain "SDR for Linux X.Y.Z"** — no dash subtitles (Richard's
explicit call; every older title normalized the same day, incl. skimmer
v0.3.0; AUR commit = `upgpkg: sdr-for-linux X.Y.Z`, no `-1`); (2) in the
AUR clone always **`makepkg -C`** — a stale `src/build` from 0.4.1 put a
0.4.1 binary into the first local 0.5.0-1 test build (caught by running
`--version` on the packaged binary, which is now a checklist step);
(3) **GitHub-bound text is never hard-wrapped** (GFM renders every
newline as a break — Richard's call, same day): the 0.5.0 notes + reply
were re-flowed in place and every older release body swept retroactively
(paragraph = one line; older issue comments and the sibling repos were
already clean).

**★ RELEASED 2026-08-23: v0.4.2 — the ANAN G2 first-test maintenance
release.** Same-day turnaround on W1IZZ's gh#3 run: SDR-1 (per-model supply
voltage; Saturn = HP-status bytes 57-58 × 0.02553 per piHPSDR + Thetis, still
unconfirmed on a G2), SDR-2 (60/30 m buttons), SDR-4 (TX-IQ ring gated on the
live link + baseline line; ⛔ the live-healthy signature is now *at most one*
`DUC sequence errors: N (+1)` right after `p2: started` — the radio itself
counts 1 at run=1 before our first packet — and NEVER a line later;
**live-confirmed on the G2E 2026-09-06**, BACKLOG SDR-4 closed), SDR-8
(the seq-error parser is G2E-only: Saturn bytes 30-42 are p2app "V4.3" FIFO
telemetry), SDR-3 (GtkImage INT_MIN warnings = GTK/Pango NaN baseline,
docs only), SDR-6 (his results evaluated → RADIOS-SCOPE §7.1; G2 status
"first live pass by an external tester, not calibrated by us"). Checklist
walked: 11 offline gates, CI dry-run, headless About = 0.4.2, Richard's live
pass on the G2E with the release tree (2.8 h, 85 FT8/FT4 overs, SWR 1.0–1.2,
one lost RX UDP packet in ~50 M), notes EN+CZ approved, tag CI attached all
three artifacts, public AppImage reports 0.4.2, PKGBUILD 0.4.2-1 makepkg-
built + namcap clean (AUR host key unchanged). ⛔ Lessons: (1) **never ask an
outside tester to try anything before Richard has tried it himself and a
release carries it** — a `main` tip is not a build to hand out; (2) the
headless broadway + headless-Chrome recipe (memory
`headless-gui-broadway-smoke`) is the cheap GUI smoke — isolate
XDG_CONFIG_HOME or the app rewrites the real config.ini at exit. New low
items from the pass: SDR-7 (60 m defaults to LSB), SDR-9 (over-stats "mic
drops" after TUNE).

**★ RELEASED 2026-08-21: v0.4.1 — the ANAN G2 (Saturn) release.** Cut for
W1IZZ to test (issue #1) but published as a normal release, Richard's call —
which also settles the question the plan left open: a plain version tag means
the **AUR bump applies**, no pre-release suffix dodge. Checklist walked:
version bumped in meson.build + the AppStream `<releases>` block (appstreamcli
validates), 10 offline gates, CI **dry-run first** (green: deb install-tested
in ubuntu:24.04, rpm in fedora:40), curated notes EN + CZ approved by Richard
BEFORE `gh release create`, tag build attached all three artifacts, and the
public AppImage was downloaded and reports 0.4.1. ⛔ The notes lead with
"unlocked, unproven — first transmission into a dummy load" per the
RADIOS-SCOPE rule; the same text is in the metainfo, which is what a software
centre shows. Live regression evidence for the release: Richard keyed the G2E
through TUNE dry-key → TUNE 58 W → MOX → PS (auto-att 18→21 dB, state 4
CORRECTING, fdbk 156, getpk 0.292), SWR 1.10-1.12, clean unkey. About takes
its version from the same SDRFL_VERSION macro as `--version` (gui.c:4399/4432
vs 5091) — not re-clicked this pass, the dialog itself was walked at 0.4.0.

**★ RELEASED 2026-08-17: v0.4.0 + AUR 0.4.0-1 the same day** (RTTY mode,
the noise-gate fix for issue #1, S-meter/TX-meter ballistics, redesigned
icon). Full checklist in one session: 8 offline gates, **radio-mode About
walked LIVE by real clicks** in the headless lab against the G2E
(menu → About → Troubleshooting → Debugging Information → Copy Text;
clipboard verified; README path corrected — the "Debugging Information"
step was missing), CI dry-run → curated notes (EN approved + CZ
translation) → tag CI attached AppImage/.deb/.rpm → public download
`--version` verified; AUR host key still matches the pinned one, makepkg
+ namcap clean, push 3c1917c verified by fresh clone + web. ⛔ The
dry-run earned its keep again: **opus is NOT a dead dependency** — the
vendored piHPSDR `client_server.h` includes `opus/opus.h`, so it is a
build-time (header-only) dep: keep `dependency('opus')` in meson +
makedepends in PKGBUILD, never in depends (binary doesn't link it).
An attempted removal broke the Ubuntu container build and was reverted
(5ed300e); the 0.2.0-2 AUR QA follow-up claiming it removable was wrong.
Next per the agreed plan: **the EQ milestone, step 1 — WDSP EQ audit.** P1 PureSignal
milestone (multi-RX P1 link, RX3/RX4 feedback); 10E leftovers (pa_cal
remaining bands ~32-34, digi TX meter live check); Square SDR bring-up;
**★ ANAN G2 / Saturn — S1-S5 DONE 2026-08-21, RX + TX + PureSignal**
(branch `g2-rx-bringup`, merged through a **PR**, not a direct push —
deliberate, see below). Richard's call, same day, after the RX-only batch:
*"odemkni správně i TX, přesně podle piHPSDR… ať nám může otestovat celou
cestu"*. ⛔ **Unlocked ≠ verified**: not one byte of this has touched a real
G2, so the wattmeter/PA/PS numbers are piHPSDR starting values and every
announcement must say so. What makes it defensible: the TX audit found
nothing left to get wrong from here — `p2_build_transmit_specific()` has no
device branch and neither does upstream's, the keyed HP bytes are the G2E's,
upstream puts SATURN in the same class in every TX branch (incl. `rxant +=
100` for the PS feedback path), and the per-model numbers all come from
piHPSDR. Plus the radio starts SAFE: `[tx-saturn]` holds no calibration →
PA off, ANT1, 1 W, pa_cal 53 dB (under-drives), so the first keying IS the
dry-key step; out-of-band gate, SWR alarm and forced 31 dB attenuators are
model-independent and stay armed. The live half of TX-SAFETY is **delegated,
not waived** — the dummy-load walk-in is written out step by step in
RADIOS-SCOPE §7 for the operator with the radio. PS is on
(`ps_setpk` **0.6121**, not 0.2899 — the 10E lockout is an OLD-firmware
sequencing bug, while piHPSDR/Thetis both run PS on this class; piHPSDR's
8.5 dB offset has no counterpart here, we auto-attenuate Thetis-style) and
defaults to OFF. On the RX side:
`radio_supported()` accepts `NEW_DEVICE_SATURN`, the
two wire gaps are implemented (general `[59]=0x03` = Alex 0+1, `n_adc=2`
→ also the PS pseudo-ADC index; DDC2 + the band-pass knees already
branched on SATURN), and everything is pinned by a new offline gate
`sdrfl-p2dev-test` (**174 checks**, in CI) that also covers the keyed
Saturn packets, the whitelists themselves and the per-model TX profile,
and asserts the G2E/10E RX packets are byte-identical (by enumerating
every non-zero byte, not by sampling). `[tx-saturn]` is its own config
group so a Saturn session can never overwrite the G2E's `[tx]`
(`settings_save` writes TX-cal keys into the connected radio's group).
⛔ **This is the ONE sanctioned exception to "live test before
whitelist"** (Richard 2026-08-21, RADIOS-SCOPE §PRIORITY) — we own no G2;
it is written down in the `radio_support.h` header with the conditions
that must stay true. ⛔ **G4 from the scope was WRONG and is withdrawn**: our footer
"Att" is the ADC step attenuator (HP byte 1443), which the Saturn HAS
(`have_rx_att = 1`, radio.c:1359-1366); only the ALEX 0/10/20/30 dB bank
is missing and we never had that control. ~~Still owed: the first live pass
on a real G2~~ — **CAME BACK 2026-08-22 (W1IZZ, gh#3) and was evaluated
2026-08-23 (BACKLOG SDR-6, RADIOS-SCOPE §7.1)**: all three RX probes clean
(dummy load + antenna; the antenna lifts the panprobe floor 6 dB above the
ADC floor = RX path through), per-band PA cal vs an LP-100A (43–53 dB), our
wattmeter ±1–2 W, SWR tracks, voice QSO, PS "appears to work" (no numbers).
His run surfaced SDR-1 (supply = Saturn bytes 57-58 × 0.02553, fixed,
awaiting his read-back), SDR-2 (60/30 m buttons, fixed) and SDR-8 (our
G2E-only seq-error parser spammed his log with p2app FIFO telemetry, fixed).
Wording from now on: "tested by one external operator, not calibrated by
us". ⚠️ the probes are `install : false`, so a release artifact carries only
the GUI — he built from source. Behind it: ORION2 (7000/8000/DLE 7000) is now a whitelist + live
test away (its wire bytes ride along, gated in the same test).
⛔ Standing rule from that doc, unchanged: no volunteer is contacted before
there is something concrete to test (a request with nothing to test has no
value);
10E PS via Thetis sequencing (TX-DESIGN §9, risky). (TX EQ folded into
the equalizer milestone above. RTTY leftovers: closed 2026-09-28, see
the status entry below.)
Tonight (2026-07-13): audio-chain tuning with the Neumann TLM 103 + SPL
Channel One mk3 (baseline: tube/EQ/de-esser out, gain ~55-60 dB,
judged via SDRFL_TX_DUMP, NOT the 705 bench), plus the TX config
leftovers from the night smoke test (drive/tune 43, filt 40/4000,
gate −30, PROC on — Richard wants to re-set these himself).

**Older follow-ups:** off-centre pan, AGC-target vs `SDRFL_GAIN`, audio
clock-drift smoothing, absolute dBm cal, nonlinear wattmeter cal
(guided workflow), mic-ring drift, PS-4 nice-to-haves (pre-xiqc TX pan
tap, SaveCorr per band, per-band ps_att), TX display averaging design
(→ promoted, folded into the RX S-meter ballistics zadání above).

**★ RTTY mode — IMPLEMENTED + live-proven 2026-08-15 (same day as the
zadání; §7 A-E confirmed by Richard; scope §8 steps 1-4 done). The
remainder, parked on 2026-08-16, was settled by two contests and CLOSED
2026-09-28 (issue #10) — nothing RTTY is parked any more.**
`docs/RTTY-SCOPE.md`: a real new mode (`DEMOD_RTTY = 12`, mapped to DIGL
at every WDSP boundary — SetRXAMode in demod.c, tx_passband/tx_dsp in
tx_run) with its own `FILT_RTTY` set (default 500), and the direct-FSK
modulator `src/engine/rtty_gen.{c,h}` in the `cw_gen` contract:
ITA2 LSB-first (table identical to skimmer-for-linux, US-TTY figs,
unshift-on-space, leading LTRS parks the shift), 45.45 Bd / ±85 Hz
phase-continuous NCO, constant envelope, mark preamble 100 ms + ~1-bit
mark tail, no hang. Text arrives over the TCI family extension
`rtty_macros:`/`rtty_macros_stop;` (advertised LAST in
`modulations_list`), keyed through the same tx_gate, WDSP bypassed like
CW, 100 % duty joins the digi drive clamp; monitor = FSK mixed to the
RTTY pitch (pref, default 800 → mark 715 / space 885; 2210 = the classic
2125/2295), HUD reuses the CW
sent-text strip ("45 Bd"), hotkey `r`. Dial = FSK pair CENTRE (spot
click stays Hz-exact). Gates: `sdrfl-rtty-test` (ITA2 truth vectors +
independent in-test slicer round-trip @48k/192k + envelope/phase
hygiene) PASS; `sdrfl-tci-test` grew rtty_macros coverage (43 PASS);
both + the previously-missing `sdrfl-cw-test` now in the CI gate list.
⛔ Review corrections applied: tx_run `is_voice` had to exclude
DEMOD_RTTY explicitly (else mode 12 = mic open!), and the parity sweep
is `grep -ni digu` (case-insensitive — else the DEMOD_* test sites are
missed). ⛔⛔ LIVE-CAUGHT (first QSOs, same day): **the HPSDR wire IQ is
spectrally INVERTED in BOTH directions** — DDC known (tci_server
conjugates the RX stream), DUC masked (WDSP voice bakes it in, CW Q=0
immune); our direct FSK went out mark-LOW = reversed = unreadable
(proven off-air via a KiwiSDR recording + dual-polarity slicer). Fix
5e7bbcb: tx_run conjugates at the wire boundary; ANY future direct-IQ
synthesis (PSK…) must conjugate there too. IC-705 decodes us since.
**Leftovers closed 2026-09-28 (issue #10), on evidence from CQ WW RTTY
2026-09-26/27 (81 QSOs; run logs of the 26th):** every one of 169 overs
has its skimmer TX hold, at ~80 W; 74 of the 90 replies carrying our call
decoded with the call complete (the rest = skimmer-for-linux #6); the
RTTY level matches CW at the same drive byte (internal wattmeter, no
external meter); SDC was never checked and is not in the RTTY chain.
⛔ **The dial stays on the FSK pair CENTRE (Richard, 2026-09-28)** — do
not re-open dial = MARK; the 85 Hz is converted at the boundary to the
outside (today only the skimmer's local telnet feed, which carries the
centre), never by moving the dial (RTTY-SCOPE §7). RX decoding stays in
skimmer-for-linux by design.

## Approach (decided with Richard)

**Full GTK4.** Build a new GTK4 app (this repo) and **import the piHPSDR engine
incrementally, milestone by milestone** — do NOT mechanically port piHPSDR's GTK3
widgets (that path is months of non-compiling limbo). The engine is GLib-based,
and **GLib is shared across GTK3/GTK4**, so engine files compile under GTK4. The
core real work is disentangling the **engine ↔ GUI boundary**.

## Vendoring policy (decided with Richard)

Third-party code we depend on comes in one of two ways, and the line is
deliberate:

- **Domain / niche libraries** (things that could vanish from GitHub or that we
  need a *specific* version of): WDSP, libspecbleach (rnnoise until 2026-10-26),
  and — as they are
  imported — piHPSDR engine files. These are **vendored in-tree as source** under
  `vendor/`, **built from that source** (never linked from an external checkout
  or a prebuilt `.a`), and **not modified**. Each `vendor/<lib>/` carries a
  `VENDOR.md` recording upstream origin, the pinned commit, the date vendored,
  what we build vs skip, and **how to check upstream for updates**. Periodically
  re-check upstream and re-sync. The repo must `git clone && meson compile` with
  no external source.
- **Ubiquitous platform libraries** (gtk4, fftw3, opus, openssl, zlib, the
  toolchain/libc): taken from the distribution — they will not disappear, and we
  *want* the distro's security-patched versions. Not vendored; listed as build
  requirements in the README and enforced by meson.

New radios / features: prefer taking proven open source from outside (vendored
per the above) over reimplementing.

## Key technical facts (verified against piHPSDR src @ 974acba)

- The panadapter data is `rx->pixel_samples` — a **`float` array** (`rx->pixels`
  long), filled by the WDSP analyzer. In-process this gives **full float
  resolution, no 1 dB quantisation and no 4096-column cap** (set `rx->pixels`
  freely). This is what our panadapter will render. (v0 currently renders network
  bytes where `dBm = byte − 200`.)
- piHPSDR draws with **Cairo**; our `panadapter.c` / `waterfall.c` are pure Cairo
  → already GTK-version-agnostic.
- **GTK3 and GTK4 cannot coexist in one process.** piHPSDR is GTK3.
- **WDSP** is a separate GPL library (piHPSDR builds it from its `wdsp/` subdir).

## ⛔ TX safety — protect the transceiver. NON-NEGOTIABLE.

A wrong relay/filter state on RX costs sensitivity (see the −45 dB ANT-relay
bug, c4b9243); **on TX it can physically destroy the PA or feed transmit RF
back into the RX input**. Every current and future agent MUST treat the TX
path as hazardous and observe, without exception:

- **Any change touching the TX path** — MOX, PA-enable (general[58]), drive,
  TX-specific packet, or the Alex words (ANT relays, LPF/BPF selection, T/R
  relay, step attenuators) — must be **re-verified against piHPSDR
  (`~/.local/opt/pihpsdr`, @974acba) and [`docs/TX-SAFETY.md`](docs/TX-SAFETY.md)
  every time**, not assumed correct from an earlier session. Repeat the check
  whenever these bytes are edited, moved, or re-ordered.
- **Consistency is atomic**: one high-priority packet always carries a mutually
  consistent {MOX, ANT, LPF, BPF, attenuator} set. Never key with a stale LPF
  or an open antenna relay; never split that state across packets.
- **SWR must be evaluated during TX** (ALEX fwd/rev sensors), and on high SWR
  the software must **automatically reduce drive to zero and/or refuse TX**
  (piHPSDR: alarm ≥ 3.0 in two consecutive readings → drive 0). TX must also
  be refused out-of-band and with PA disabled.
- **Protect the RX input during TX**: both step attenuators to 31 dB while
  transmitting + correct T/R relay state, so transmitted RF can never return
  to the ADC/RX input path.
- TX-capable code lands **only with Richard's explicit consent** and only with
  the full `docs/TX-SAFETY.md` checklist satisfied — it is the acceptance
  criteria list, not a suggestion. TX has landed (G2E 2026-07-08..10, then
  the 10E, the HL2 and the G2), so the three no-TX guarantees (no MOX bit,
  PA-enable 0, drive 0) are now the **idle state** — whenever nothing is
  keyed, and always on a radio outside the TX whitelist — and there they
  must never be weakened.

## Roadmap (RX first)

1. GTK4 app → HPSDR discovery → **RX IQ → WDSP analyzer → our panadapter** on the
   real radio (float, full resolution).
2. Demodulation + audio out (WDSP).
3. Control surface in GTK4: VFO, mode, filter, AGC, NR/NB/ANF, zoom/pan, band.
4. RX2; S-meter / TX meters.
5. **TX + PureSignal**, TCI (done 2026-07-10: control+CW+audio+IQ+spots, all
   live-verified). ~~CAT/rigctl~~ — dropped by decision 2026-07-10: Richard's
   stack is TCI-native (SDC, Decodium, BRlog is ours), and hamlib-only apps
   are covered by the third-party [tciadapter](https://github.com/ftl/tciadapter)
   bridge (verified with WSJT-X/fldigi/CQRLOG) — zero work on our side.
   Reopen only with a concrete app that neither speaks TCI nor works through
   tciadapter.
6. **A GNOME-correct About dialog — DONE 2026-08-09 (family rule written
   down 2026-08-04 at Richard's request, across every app of the family.)**
   Every app must open the same kind of About from its primary menu, and its
   strings must agree with what the `.desktop` entry and the AppStream
   metainfo say — one truth about the app, not three. **This app's About
   (`act_about` in `src/gui.c`) is the family REFERENCE**: application
   icon (= the GApplication id, which is also the installed icon's file
   name), name, version, developer, comments, website, issue URL,
   copyright, `GTK_LICENSE_GPL_3_0`, two acknowledgement sections for
   the vendored code, **and `debug_info`** — everything a bug report needs,
   pasteable from the Troubleshooting page's Copy button: app version,
   runtime GTK/libadwaita versions, effective `GSK_RENDERER`, WDSP + FFTW
   build string + PipeWire version, connected radio (name/IP/protocol),
   TCI state+port (radio mode only), config.ini and wisdom-cache paths
   (accessors: `wisdom_cache_dir()`/`wisdom_fftw_version()` in
   wisdom_gate.h, `audio_backend_version()` in engine/audio.h).
   Verified user-visibly in the headless GNOME Shell lab (server mode;
   radio-mode line composition identical but not live-checked — Richard,
   2026-08-09: check the radio-mode About as part of the pre-release
   test pass of the next version). Add to that same pass (2026-08-12):
   walk the *menu → About → Troubleshooting → Copy* path by hand, because
   README now sends bug reporters down it — the wording was written from
   the `gui.c` format string, not from clicking it. The other
   apps are being brought up to this dialog's level; each does it in its
   own development. **The version must be findable FROM THE UI** (Richard,
   2026-08-04): a `--version` flag on the command line does NOT satisfy
   this — someone who launched the app from the app grid must see which
   version he runs without leaving it. This About already shows it; the
   rule is written down so nobody "solves" it with a CLI flag elsewhere.
7. **The Website field in the repo header — DONE 2026-08-09** (`gh repo
   edit OK1BR/sdr-for-linux --homepage https://rifak.cz`, verified via
   `gh repo view`). The same note stays in the scope of every sibling
   OK1BR repo — set it there too when next working those projects.

## Hardware & dev/test

- **Radio:** Apache Labs **ANAN G2E** (piHPSDR device "G1", id 20 — not the
  Saturn/G2), HPSDR **Protocol 2**, at **192.168.1.247**
  on the LAN. Richard's dev machine: **192.168.1.12** since 2026-10-24 (onboard
  Realtek RTL8125, 2.5 GbE, `enp132s0`; the Intel X540 10GBASE-T link
  `enp134s0f1` = 192.168.1.18 dropped under TX on 15 m — see the 2026-10-24
  record; its NM profile is pinned to 1 Gbps, cable unplugged).
- **piHPSDR source** (the engine reference to import from):
  `/home/rfa/.local/opt/pihpsdr`, git **974acba** (github.com/dl1ycf/pihpsdr),
  `CLIENT_SERVER_VERSION 0x01300005`. A prebuilt `pihpsdr` binary runs there, so
  the build (incl. WDSP) already works on this Arch machine.
- **One owner of the HPSDR hardware at a time.** To develop direct-radio mode,
  piHPSDR must be **disconnected from the radio / closed** first.
- **v0 network test server:** Richard runs piHPSDR in *server mode* on
  `127.0.0.1:50000` (PCM). Password is set in its Server menu; piHPSDR **rejects
  any password shorter than 5 chars** (`server_thread.c:1107`) — current test
  password is **`Test5`**. The app reads it from `$PIHPSDR_PWD`.

## Build & run

```sh
meson setup build && meson compile -C build
# GUI, DIRECT RADIO (default): radio-picker dialog (broadcast discovery, pick
# one — the picker NEVER auto-starts, the saved IP is only preselected) → P2 RX
# → WDSP analyzer → panadapter. TAKES THE RADIO once started (piHPSDR must be
# closed). Renderer is auto: GL (GPU) on GTK >= 4.22, cairo on older — the
# startup log prints the choice; explicit GSK_RENDERER always wins (see
# docs/RENDERING.md). Env: SDRFL_RADIO_IP (skips the picker) / SDRFL_FREQ /
# SDRFL_RATE; SDRFL_DRAW_PROF=1 = per-section draw cost 1×/s.
./build/sdr-for-linux
# GUI, network remote head onto a running piHPSDR server (v0 path):
PIHPSDR_PWD='Test5' ./build/sdr-for-linux --server 127.0.0.1 50000
# headless engine gates (need the radio free): IQ probe / analyzer→panadapter PNG
./build/sdrfl-rxprobe
RENDER_OUT=/tmp/pan.png ./build/sdrfl-panprobe    # SDRFL_SELFTEST=1 = no radio
# headless network render check (writes a PNG, no window):
PIHPSDR_PWD='Test5' RENDER_OUT=/tmp/pan.png ./build/sdrfl-render-test
```

## Gotchas (learned the hard way in pihpsdr-client)

- **Do NOT send `CMD_SCREEN` / `CMD_RX_FPS`** to the piHPSDR *server*: they
  reconfigure the operator's **shared live display**, and `CMD_SCREEN` physically
  **resizes his piHPSDR window**. Consume the server's native width/fps. (Moot
  once the engine is in-process — you own `rx->pixels` then.)
- **Keepalive:** the server drops a client silent on TCP for 30 s → send
  `CMD_PING` ~1×/s and continuously drain the TCP stream. `client.c` already does.
- The network server serves **one client at a time** — stop the GUI before
  running the render-test.
- After a client disconnects the server needs a moment before it `accept()`s
  again → a transient **"Connection refused"** on immediate reconnect; just retry.
- Never `pkill -f sdr-for-linux` (matches your own shell's command line) and never
  `pkill pihpsdr` (would kill the *radio server*). Kill by exact `comm` or PID.

## Working with Richard

- **Communicate in Czech.** He is **OK1BR**, an experienced radio amateur and
  developer; knows ham terminology. Wants **argumentation and comparison of
  variants**, technical detail. Get consent before major/irreversible steps.
- **Push to GitHub regularly** (`git push origin main`). Repo:
  **OK1BR/sdr-for-linux** (public).
- Sibling repo **OK1BR/pihpsdr-client** — the remote-head client; its code seeded
  this project and it stays as a bonus "remote head".
