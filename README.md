# Cheet's Demise

A standalone Meta Quest 3 VR game. It's a native Android app (C++17, OpenXR, OpenGL ES 3.2), with no Unity, Godot, WebXR or PC streaming.
You start in a camera repair shop during a power outage. Your first job is to film whatever moves behind the shutter in Bay Three.

---

## 1. Get the APK onto your Quest (from a Chromebook)

**The APK:** `dist/Cheets-Demise.apk` (arm64-v8a, about 17.5 MB, signed for sideloading).
Package `com.cheetsdemise.game`, app label **Cheet's Demise**.

### One-time setup: developer mode on the headset
1. On your phone, open the **Meta Horizon** app: Menu → Devices → your Quest 3 → Headset settings → **Developer mode** → On.
   If it asks you to create a developer organization, do that at developers.meta.com. It's free and takes a minute.
2. Restart the headset.

### Option A: from Chrome, with no Linux needed (easiest)
1. Connect the Quest to the Chromebook with a USB-C cable that carries data.
2. In Chrome, open **https://app.tangoapp.dev**. Tango is an open-source ADB client that runs in the browser over WebUSB.
3. Click **Add device**, pick the Quest, then put on the headset and choose **Allow USB debugging** (tick "Always allow").
4. In Tango, open **Install APK** and choose `Cheets-Demise.apk`. Wait for "Success".

### Option B: ADB in the Chromebook's Linux terminal
1. Settings → Advanced → Developers → **Linux development environment** → Turn on.
2. In the Terminal app:
   ```bash
   sudo apt-get update && sudo apt-get install -y adb
   ```
3. Plug in the Quest. When ChromeOS asks, choose **Connect to Linux**. You can also do this later under Settings → Linux → Manage USB devices.
4. Install:
   ```bash
   adb install -r Cheets-Demise.apk
   ```

### Launch
In the headset, open **Library**, set the filter at the top right to **Unknown sources**, and open **Cheet's Demise**.

### Rebuilding the APK without a Windows PC
- **GitHub Actions (recommended):** put this folder in a GitHub repository. You can upload it on github.com or push from the Linux terminal.
  The workflow `.github/workflows/build-apk.yml` builds on every push. Open **Actions → Build Quest APK → the latest run → Artifacts → cheets-demise-apk**.
  - Pinned versions: Ubuntu 24.04 runner, JDK Temurin 17.0.15+6, Gradle 8.14.3 (wrapper), AGP 8.7.3, SDK 34, build-tools 34.0.0, NDK 27.2.12479018, CMake 3.22.1, OpenXR loader 1.1.65.
  - A second job runs the headless play-through test described in section 5 and uploads its screenshots, clips and report.
- **Locally in the Chromebook's Linux (optional, needs about 10 GB):** install JDK 17 and the Android command-line tools, then run `./gradlew :app:cheetsDemiseApk`. The APK lands in `dist/`.

#### Signing
`keystore/cheets-demise-sideload.jks` (password `cheetsdemise`) signs every build the same way, so updates install over the previous version.
This key is deliberately public. It's only for sideloading. If you want to be the only person who can produce updates, make your own key and add four repository secrets:
- `CD_KEYSTORE_B64`: the keystore file, base64-encoded
- `CD_KEYSTORE_PASSWORD`
- `CD_KEY_ALIAS`
- `CD_KEY_PASSWORD`

After switching keys, uninstall the old version once.

---

## 2. Controls (Quest Touch / Touch Plus)

| Action | Right-handed (default) | Left-handed mode |
|---|---|---|
| Move / strafe | Left stick | Right stick |
| Turn (snap 30° by default; smooth turn in Settings) | Right stick | Left stick |
| Grab / hold | Grip (hold). Let go to drop or throw | same |
| Use held item: record / photo / fire / flashlight | Trigger on the hand holding it | same |
| Camera lens: 45° → 70° → 95° (horizontal FOV, works while recording) | A or X on the camera hand | same |
| Camera photo / video mode | B or Y on the camera hand | same |
| Reload a weapon | A or X on the weapon hand | same |
| **Talk** (push-to-talk to the person you're facing) | Hold A or X on an **empty** hand. If both hands are full, hold the left stick click | same |
| Menu | Left menu button (≡) | same |
| Press menu buttons | Point and pull the trigger, or poke with your fingertip | same |

Buttons do whatever fits the item in that hand. The camera's trigger only ever records with the camera's own hand, and the other hand's trigger never stops a recording.

More things you can do with your hands:
- **Steady the camera:** grab it from underneath with your free hand. Let go with the support hand and the camera stays in your main hand.
- **Pass items between hands:** grab the item with the other hand.
- **Two-handed launcher:** hold the rear grip, then grab the fore grip with your other hand.
- **Lost the camera?** Menu → **Recover Camera** puts it back in front of you. Essential items also return by themselves if they fall out of the world.
- **Movement and comfort:** physical walking, leaning over the counter, crouching and reaching all work.
  - Settings → Movement has seated mode, standing-height calibration, head- or hand-relative movement, speed, dead zone, and the comfort vignette.
- **Docking the camera:** set it back on the rubber mat and it latches into the dock.

The menu sits in the world where it opened. Grab its top bar to move it. It contains:
- **Resume**
- **Restart Encounter** (asks first)
- **Recover Camera**
- **Recenter**
- **Settings**, grouped into Movement, Hands, Camera, Voice, Audio and Performance. Settings are saved.
- **Return to Title** (asks first)

---

## 3. Finding your photos and videos

The camera saves to the headset's **shared storage** through Android MediaStore, not into hidden app data:
- Videos: **Movies/Cheets Demise/** as `CheetsDemise_2026-12-05_21-14-03_70deg.mp4` (H.264 + AAC, 1280×720 at 30 fps by default)
- Photos: **Pictures/Cheets Demise/** as `CheetsDemise_..._70deg.jpg` (1920×1080)

The `_70deg` part of the name is the lens's **horizontal** field of view when the shot started. Two clips started in the same second get `_2`, `_3` and so on.

"Saved" only appears in the game once the file is fully written and published. If something fails, you get a plain message instead.

How to get at them:
- **In the headset:** the **Files** app → Internal storage → Movies (or Pictures) → Cheets Demise.
- **On the Chromebook:** plug in the Quest, allow file access in the headset, and open the Quest in the Files app.
  Or with ADB:
  ```bash
  adb pull "/sdcard/Movies/Cheets Demise" ./quest_clips
  ```

Recordings contain the game's sound. Your microphone is only mixed in if you turn on Settings → Camera → **Record my microphone**. That's separate from talking to the characters.

If storage gets low:
- The camera refuses to start a recording below 300 MB free, with a message telling you why.
- It stops and saves a running clip at 64 MB free, so the clip can still be finished properly.
- Clips you've already saved are never touched.

---

## 4. Talking to Mags and Dale

Hold **A or X on an empty hand** and speak. Whoever you're facing (within about 7 m) is the one who hears you. A red "Listening — talking to Mags" sign with a level meter shows that the mic is open. Let go to send.

All character voices are pre-recorded and play from the character's mouth, with subtitles. Starting to talk cuts off the character's current line, so their voice never feeds back into your mic.

Speech recognition uses whichever of these is available, in this order. The current one is shown on your wrist and in Settings → Voice.
1. **The headset's built-in Android speech recognizer**, if your Quest OS provides one. There's nothing to set up.
2. **Wit.ai** (Meta's free speech-to-text). Setup takes about 5 minutes:
   1. Sign in at **wit.ai**, create an app (English), then open **Management → Settings** and copy the **Client Access Token**.
   2. Save the token as a text file, for example `wit-token.txt`. Copy it to the headset, for example into Download, using the Chromebook's Files app or `adb push wit-token.txt /sdcard/Download/`.
   3. In the game: Menu → Settings → Voice → **Load Wit.ai key file**, and pick the file.

   The token is stored only in the app's private storage. It is **never inside the APK**, and uninstalling the app deletes it. Delete the text file afterwards if you like.

   **Cost:** Wit.ai is free to use. It has no paid tier, only rate limits, and those are far above the one short request per question this game sends. Check wit.ai's current terms if that matters to you.
   Audio is only sent while you hold the talk button.
3. **No microphone or no network:** you get a panel of lines to choose from (for example "Where do I go?" or "Look at this footage."). These lines play the same recorded replies, so the first mission always works offline.

If you deny microphone permission, the game falls back to the line panel and offers the permission again from Settings → Voice. If the network drops mid-question, the character says they lost you and the line panel opens.

---

## 5. What's built, what's been tested, what still needs a Quest test

"Tested" below means the **desktop test harness** (`desktop/`). It runs the real game code with scripted headset and controller input on Linux, using Mesa software rendering and ffmpeg in place of the Quest's hardware video encoder. It **does not** prove anything about the Quest's runtime, frame rate or MediaStore. **No headset test has been done.** Everything marked "Quest" below is still pending.

### Built and tested in the harness (42 automated checks, all passing, see `desktop_out/report.txt`)
- Boots to the title panel in the shop. Start works with ray and trigger.
- Mags greets you unprompted.
- Camera:
  - Grabbing the camera from the mat with the right hand, and with the left hand in left-handed mode (mirrored grip).
  - B switches to photo mode. Trigger takes a photo, which is written as a JPEG to `Pictures/Cheets Demise`.
  - Filming your shoes is judged from what was actually in frame, and Mags makes the shoes joke.
- Asking "where is it" gets the Bay Three line. Mags looks toward the courtyard and points.
- The menu opens with the menu button. Settings → Camera can be reached by pointer. Resume works.
- Walking with the stick out the door and across the courtyard. Leaving the shop arms the shutter.
- The shutter clip:
  - A cycles 45/70/95 while recording.
  - The shutter lifts after a clunk warning.
  - The clip is judged good from projected coverage plus line of sight.
  - It's saved as MP4, and Mags recognises it when you walk back in. The encounter then turns into the sandbox.
- Setting the camera down on the mat docks it.
- Storage:
  - Too little free space gives a plain-English refusal.
  - Storage filling mid-clip stops the recording and keeps the part already filmed.
  - Back-to-back clips both save, with unique names.
- Sandbox:
  - The sidearm fires and the ammo counter drops.
  - Shooting the robot's shoulder dents it and the arm droops. RESET UNIT restores it.
- Left-handed mode:
  - The right stick moves.
  - The left trigger records.
  - The other hand's trigger doesn't stop the recording.
- `tools/verify_clip.py` checks the saved clips outside the game. They open in ffprobe, contain H.264 video and AAC audio, have audible game sound, and carry a valid lens tag. A frame taken from the shutter clip shows the robot behind the lifted shutter.

### Built, compiles into the APK, needs a Quest test
- OpenXR session, single-pass multiview rendering, the 72 Hz request, interaction-profile detection (Touch, Touch Plus, generic) and haptics.
- Hardware H.264/AAC recording through the encoder's input surface into MediaStore. Photo saving through MediaStore.
- **Quest: open a clip in the headset's Files app and on the Chromebook.** Then run `tools/verify_clip.py` on the pulled folder to prove sound and the lens tag.
- The Android speech recognizer, Wit.ai upload, microphone permission flow, the "record my microphone" mix, and recovery from network drops.
- Comfort settings, seated mode and height calibration on a real body. The lean allowance at the counter.
- **Frame rate.** Not measured on a Quest. The design is budgeted for it:
  - Lighting is baked into vertices, and the scene renders once for both eyes.
  - The viewfinder and the recording share one 30 Hz render. The viewfinder runs at a cheaper 18 Hz when not recording, if you choose it in Settings → Performance.
  - Rain is a single draw call.

  The x86 harness measured the game logic at about 0.2–0.6 ms per frame, which says nothing about the Quest GPU.
  To measure on the headset, turn on Settings → Performance → FPS counter. The Performance page shows frame time and CPU time. For deeper numbers, use Meta's OVR Metrics Tool.
- Per-object grip tuning, finger contact, toss and catch, and wedged-item release all need checking by hand.
- Distinct weapon feel (silhouette, sound, haptics): plates, breakaway crates, launcher, flashlight, baton and the robot's bellows/pump damage. These are implemented but only the sidearm-vs-robot path is automated.

### Accounts, licences and secrets you might need
- **Meta developer mode** (free) to sideload.
- **Optional:** a free Wit.ai account for live voice.
- **Optional:** your own signing key, as described in section 1.

Nothing else is needed: no paid licences and no Windows PC.

### Meshy (3D models)
The Meshy account connected fine, but every generation request was refused with **402 "Task creation on the free plan is no longer supported"**. No credits were spent.
All models in the game are therefore built procedurally in code: camera, mechanic, guard, robot and props.
`MESHY_ASSETS.md` has the exact prompts, sizes, orientation and file names for when you upgrade. Note that a GLB importer is **not** wired into the engine yet.

See `ASSET_CREDITS.md` for every third-party piece.

---

## Project layout
- `app/src/main/cpp/`: the game.
  - `game.cpp`: loop, locomotion, mission
  - `world.cpp`: the map and baked lighting
  - `hands.cpp`: articulated hands
  - `items.cpp`: grabbing and throwing
  - `camcorder.cpp`
  - `npc.cpp`: characters, dialogue, push-to-talk
  - `sandbox.cpp`
  - `ui.cpp`
  - `gfx.cpp`, `audio.cpp`, `physics.cpp` (Jolt)
  - `android_main.cpp`: OpenXR and AAudio
  - `android_media.cpp`: encoder, MediaStore, speech, mic
- `app/src/main/java/com/cheetsdemise/game/`: MediaStore and speech bridges.
- `app/src/main/assets/`:
  - `data/dialogue.txt`: every line, with its conditions and actions
  - `voice/`: 53 voiced lines
  - `sfx/`: 49 procedural sounds
  - `font/`
- `desktop/`: the headless test harness.
- `tools/`:
  - `gen_voices.py`, `gen_sounds.py`, `bake_font.py`, `make_icon.py`: asset generators
  - `verify_clip.py`: the clip check
