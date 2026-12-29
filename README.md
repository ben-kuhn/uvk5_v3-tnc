# UV-K5 V3 / UV-K1 KISS TNC

A TNC-only firmware for the **Quansheng UV-K5 V3** and **UV-K1** (PY32F071).
It turns the radio into a 1200 baud Bell 202 packet modem on the tuned VFO and
speaks **KISS over the radio's USB-C port**, so any KISS host can use it. 
The AX.25 link layer stays in the host; the radio is the modem.

Flashing custom firmware is at your own risk.

## What makes this port different

- **The TNC is built into the firmware** (`F+7`), not a 4 KiB overlay app, so
  it can hold complete AX.25 frames and a whole window without fighting the
  firmware for RAM.
- **Any window works.** A 2-slot, 1,124-byte frame pool is shared by RX and TX.
  A mod-8 window and larger AX.25 v2.2 windows stream through the slots as
  they free, up to a 63-frame `EMAXFRAME`. You are not limited to the local
  BBS.
- **1 KiB AX.25 frames.** The 4 KiB external-flash sector cache is borrowed as
  the three slicer frame buffers while the TNC runs; on exit it is returned
  and invalidated, so settings and channel writes re-read their sector instead
  of trusting packet bytes. The USB ring stays at 1 KiB.
- **USB CDC backpressure.** The 1 KiB USB receive ring stops re-arming the CDC
  OUT endpoint when it lacks room for another USB packet and resumes as the
  TNC drains, so a host streaming frames waits on the USB link instead of
  overwriting unread bytes.
- **IL2P up to its protocol limit.** Type 1 frames carry up to 1,023 bytes of
  information (two addresses, modulo-8); type 0 carries a whole AX.25 frame up
  to 1,023 bytes. A 1,024-byte information field is one byte beyond IL2P's
  10-bit payload length and is not representable.
- **FX.25 FEC.** All eleven standard correlation tags and 16/32/64-byte
  Reed-Solomon check blocks are decoded; transmitting uses Dire Wolf's
  automatic tag preference and falls back to plain AX.25 when a frame is too
  large for one FX.25 block. Plain AX.25 frames are still received in FX.25
  mode.
- **10 KB file transfers verified both ways** over RF against a BPQ BBS running
  Direwolf (`MAXFRAME=3`, PACLEN 128), byte-for-byte. The host test suite also
  covers 63-frame gapped bursts, a continuous keyed 7-frame window burst,
  SABME/XID/SREJ/modulo-128 pass-through, IL2P type-0 fallback and mid-burst
  encode-failure recovery, and a 1 KiB AX.25 frame with ten addresses.
- One keyup carries the queued frames; TXDELAY, p-persistence, slottime and
  TXTAIL are honoured, and the TX level is locked to the calibrated deviation.
- The radio still works as a radio: FM voice, VFO and memories, band presets,
  menu and UI, audio settings and channel scan remain.

## What is in this image

Included: the KISS TNC, FM voice, VFO and memories, band presets, the menu and
UI, boot logo, audio settings, the base channel scan, and a CHIRP driver for
programming the radio (`chirp/`, attached to newly tagged releases).

Not included: the upstream editions and their presets, overlay apps,
Multiboot/Multiconfig, broadcast FM, the spectrum analyzer, VOX, Full Watch,
K5Viewer, the RF Log, QR codes, the Audio Scope, and the scan extras. They were
removed to pay for the modem's RAM and because they do not serve a packet
station. The image is about 81 KiB; RAM use is about 11.9 KiB of the 16 KiB,
leaving roughly 4.2 KiB free.

## Hardware

This firmware is for the **V3** (`PY32F071`) and the UV-K1. It does **not** run
on the V1/V2 UV-K5 (`DP32G030` / `PY32F030`). Check the marking inside the
battery compartment if you are unsure.

## HTs, Rubber Duck Antennas, and Ground Planes
A rubber duck antenna is only half of an antenna system.  The other half is the handheld transceiver, the operator touching it, and anything plugged into it—including the USB cable. When running packet at high transmit power or if the USB cable close to the antenna, RF currents easily couple onto the shield and pull the computer into that ground plane, which often triggers USB disconnects and drops your packet session. To keep links stable, the following options can help:
- Use an external antenna
- Route the USB cable away from the antenna or feedline
- If possible, use low power
- Keep the USB cable short
- Use a well-shielded cable
- Add a common-mode choke by winding the cable through toroids
- Use a USB isolator

## Install

### 1. Download

Go to [Releases](https://github.com/ben-kuhn/uvk5_v3-tnc/releases/latest) and
download `f4hwn.tnc.bin`. `SHA256SUMS.txt` is there if you want to verify it.
(The `.hex` is for other flashers; UV Studio and the serial tool use the `.bin`.)

### 2. Flash from the browser

Use [UV Studio](https://armel.github.io/uvstudio/#flash) in Chrome, Edge or
Firefox 151+ (Web Serial, nothing to install).

1. Power the radio off. Hold **PTT**, switch the radio on while holding it, and
   keep holding until the display stays dark (DFU mode). Release PTT.
   If it boots normally instead, retry holding **PTT + Side Key 2**.
2. Connect the USB-C cable.
3. In UV Studio's **Flash Firmware** view, choose the `f4hwn.tnc.bin` file.
4. Click **Flash firmware**, select the radio's serial port, and wait for the
   progress to finish. The radio restarts by itself.

Afterwards, dump the radio's calibration data from UV Studio and keep the file:
restore it before installing another firmware.

### Without a browser

The bundled flasher needs Python 3 and `pyserial`, with the radio in DFU mode:

```bash
python3 tools/serialtool/cli.py flash --port /dev/ttyACM0 f4hwn.tnc.bin
```

## Using the TNC

Start it with **F+7**. The screen shows the TX / RX-only / USB state, RX and TX
frame counters, the connected (or last worked) station with RSSI, the drop
counter, the VFO frequency, and USB events. Keys: `1` speaker, `2` send a test
frame over USB (no RF), `3` RX-only, `4` framing mode (AX.25 → FX.25 → IL2P),
`EXIT` quits.

Point your KISS host at the radio's USB serial port (for example
`/dev/ttyACM0`). The port is a USB CDC link; the modem runs 1200 baud on the
air. AX.25 v2.2 connected-mode signaling (SABME, XID, SREJ, modulo 128) is
handled by the host and passes through unchanged. Windows up to 63 frames are
supported. PACLEN up to 1024 bytes with the full ten-address path is supported;
a larger negotiated PACLEN is dropped because the frame buffer is 1,124 bytes.

## Programming with CHIRP

The driver is in [chirp/](chirp/f4hwn.tnc.chirp.py) and is attached to newly
tagged releases. Quit the TNC with `EXIT` first: the app owns the USB port while
it runs.

1. In CHIRP, enable `Help` → `Developer Mode` and restart CHIRP.
2. Use `File` → `Load Module...` and select the driver.
3. Choose `Quansheng` → `UV-K1 & UV-K5 V3 KISS TNC (F4HWN)` to read or write the
   radio.

CHIRP does not keep custom modules installed, so load it again after each
restart. Back up the radio's configuration before writing.

## Build from source

Requirements: Docker, Bash and Python 3.

```bash
./compile-firmware.sh          # TNC is the default preset
```

Outputs land in `build/TNC/`: `f4hwn.tnc.bin`, `.hex`, `.elf` and `.map`.

GitHub Actions builds the same preset on every push and uploads the firmware as
a workflow artifact; `v*` tags publish a release with the `.bin`, `.hex`,
`.elf`, CHIRP driver and checksums.

## License and credits

The firmware is Apache-2.0; see [LICENSE](LICENSE) and [NOTICE](NOTICE). The
CHIRP driver is GPL-2.0-or-later; see [chirp/README.md](chirp/README.md).

This fork is based on the
[F4HWN UV-K1 / UV-K5 V3 firmware](https://github.com/armel/uv-k1-k5v3-firmware-custom)
by [Armel F4HWN](https://github.com/armel) and [muzkr](https://github.com/muzkr),
which builds on [Egzumer's UV-K5 firmware](https://github.com/egzumer/uv-k5-firmware-custom)
and the original [DualTachyon firmware](https://github.com/DualTachyon/uv-k5-firmware).
The APRS demodulator and modulator are by
[Johan Denoyer F4WAT](https://github.com/jdenoy) and Armel F4HWN. The CHIRP
driver derives from the F4HWN driver, based on Jacek Lipkowski SQ5BPF's UV-K5
driver. Upstream remains the reference for every feature this fork does not
build.
