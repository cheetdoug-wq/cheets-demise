# Asset and third-party credits

| What | Source | Licence | Shipped in APK? |
|---|---|---|---|
| All 3D models: shop, courtyard, Bay Three, booth, camera, hands, Mags, Dale, robot, weapons, props | Built procedurally in this project's C++ code | Project's own | Yes, as code |
| 49 sound effects in `assets/sfx/` (rain, neon hum, shutter motor, impacts, weapons, robot pump/bellows, UI) | Synthesised by `tools/gen_sounds.py` | Project's own | Yes |
| 53 character voice lines in `assets/voice/` | Generated offline with Piper TTS (`tools/gen_voices.py`) using the voices **en_US-kristin-medium** (Mags) and **en_US-norman-medium** (Dale) from `rhasspy/piper-voices` | Both voice datasets are public domain, as listed in their model cards. The Piper engine itself is not shipped. | Yes, the WAV files only |
| UI font atlas `assets/font/` | DejaVu Sans Bold, baked to an SDF by `tools/bake_font.py` | DejaVu font licence (free, Bitstream Vera derived) | Yes |
| Launcher icon | Drawn by `tools/make_icon.py` | Project's own | Yes |
| Jolt Physics v5.2.0 (`third_party/JoltPhysics`, library only) | github.com/jrouwe/JoltPhysics | MIT | Yes, compiled in |
| stb_image / stb_image_write (`third_party/stb`) | github.com/nothings/stb | Public domain / MIT | Yes, compiled in |
| Khronos OpenXR loader for Android 1.1.65 | Maven Central `org.khronos.openxr:openxr_loader_for_android` | Apache 2.0 | Yes |
| Android NDK native_app_glue | Android NDK | Apache 2.0 | Yes, compiled in |
| Meshy models | Not used: the free plan refused generation (see `MESHY_ASSETS.md`) | none | No |
