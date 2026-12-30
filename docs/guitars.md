# Guitars & Controls

GH: Infinity supports **real USB guitars** (with analog whammy bar and tilt), **DualSense controllers**, and **USB keyboard guitars (KEYJAM)**.

---

## Real USB Guitars

Because the PS5 does not expose USB guitars as standard system controllers to native titles, GH: Infinity includes a dedicated USB guitar driver (`hid.drivers = sdl3,guitar`) supporting **17 USB guitar IDs** across up to **4 simultaneous guitars**:

- **CRKD Gibson Les Paul**: Set the slider to **P3** and the mode dial to **1**. Works via **wired USB cable** and **2.4 GHz wireless receiver** (`12ba:0100`, read through USB FS). Hot-plugging and switching between cable and receiver while the game is running is supported.
  - *Note:* If the receiver reports `20bc:5500` ("CRKD, Gamepad" / Android mode), unplug the receiver, verify the slider is on **P3**, and power the guitar on via cable first.
- **PlayStation 4 / 5 guitars**: RIFFMASTER, CRKD Gibson SG, Kramer (start in PS5 mode).
- **PlayStation 3 guitars**: Les Paul / Guitar Hero P3 (`12ba:0100`) and compatible dongles.
- **Xbox 360 wired Xplorer**: Plug directly into the console.

> [!TIP]
> The first controller to press a button claims Player 1's profile—press your guitar first when launching if you want to play with it as Player 1.

---

## On-TV Guitar Check (Calibration)

Access via **Settings → System → Check the guitar** (outside of a song). When a newly connected USB guitar has no saved calibration, the main menu offers the check once.

1. Follow the on-screen prompts for the **five frets**, **strum up/down**, **whammy bar**, **tilt**, **Start**, and **Star Power**.
2. Review the measured rest and full-throw values (the driver trims 3% at rest and 5% at full throw for reliable activation).
3. Save the calibration per local PS5 user and guitar model (`userdata/guitars/guitar-<user>-<vid>-<pid>.txt`).

| Action | On Guitar | On DualSense |
|---|---|---|
| Skip step (whammy, tilt, Start, Star Power) | **Orange** fret | **Triangle** |
| Restart check | Hold **Star Power** (2 s) / **Orange** on result | **Square** |
| Close without saving | Hold **Start** (2 s) / **Red** on result | **Circle** |
| Save calibration | **Green** fret on result | **Cross** |

A hardware diagnostic report (without usernames or serial numbers) is written to `logs/guitar-check-<vid>-<pid>.txt`. You can also test every button, whammy, and tilt axis live on the **Phone Page → Timing** tab.

---

## CRKD Gibson Les Paul in KEYJAM (Keyboard) Mode

If you prefer using the CRKD Les Paul as a USB keyboard (`libSceKeyboard`), plug in the wireless adapter, set the guitar to **PC**, and set the dial to **9 (KEYJAM)**:

| Control | Key Sent | In-Game Action |
|---|---|---|
| Frets (G / R / Y / B / O) | `1` – `5` | Green, Red, Yellow, Blue, Orange |
| Strum bar | Up / Down Arrow *(configure in CRKD CTRL app)* | Strum, menu Up / Down |
| Whammy bar | `/` | Whammy |
| Tilt / CTRL / D-pad Up | `Page Down` | Star Power (in song) |
| D-pad Left / Right | `Space` | Star Power (in song), Back (in menus) |
| Knob press / D-pad Down / Escape | Left Click / `B` / `Esc` | Start |
| Knob Left / Right | Left / Right Arrow | Menu Left / Right |

---

## DualSense Controls

Choose **Guitar** or **Bass** in the lobby. DualSense uses the classic *Guitar Hero III* layout, where pressing a fret plays the note automatically:

| In-Song Action | DualSense Button |
|---|---|
| 🟢 Green | **L2** |
| 🔴 Red | **L1** |
| 🟡 Yellow | **R1** |
| 🔵 Blue | **R2** |
| 🟠 Orange | **Cross (×)** |
| Open bass note | **Circle (○)** |
| Star Power | **D-pad** (or Touch Pad) |

---

## Touchpad-Free Navigation

Some guitars and third-party controllers lack a Touch Pad / Back button. Every menu in GH: Infinity is reachable using **Triangle** (or the **Yellow** fret) and **Options**:

| Action | With Touch Pad / Back | Without Touch Pad / Back |
|---|---|---|
| Open **Settings** | Hold `OPTIONS + TOUCH PAD` | Main Menu → **Options → Settings** |
| Open **Sound** (in-song) | Hold `OPTIONS + TOUCH PAD` | Pause → **Options → Sound** |
| Open **Highway Menu** (in pause) | Press `TOUCH PAD` | Press **Triangle** / **Yellow** |
| Open **Player Panel** (main menu) | Hold `TOUCH PAD` (1 s) | Hold **Triangle** / **Yellow** (1 s) |
| Activate **Star Power** | Tilt / `TOUCH PAD` | **D-pad** (controller) or **Tilt** (guitar) |

*(A short tap of Triangle on the main menu still launches Party Play.)*
