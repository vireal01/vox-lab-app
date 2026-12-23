# VOX Lab for Android

Offline Android 11+ voice design with PicoTTS, Formant, PSOLA, Diphone and DaisySP. The app automatically renders after a brief pause in edits. Dry and Wet play the current dry and processed versions. The app reads and writes desktop VOX Lab version 1 JSON presets through the Android file picker.

## Build and install

Use JDK 17, Android SDK 36, NDK 28.2.13676358 and SDK CMake 3.22.1. Set `ANDROID_HOME` to the SDK path or set `sdk.dir` in your local Gradle configuration.

```sh
bash scripts/setup.sh
./gradlew :app:assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

Setup fetches pinned source revisions. It can reuse local clean Git clones by setting `VOX_NATIVE_CACHE` to the directory containing TinyTTSTools, esp-picotts, DaisySP and DaisySP-LGPL. Build and setup need network access for uncached dependencies. The installed app runs without it. The debug APK includes ARM64 and x86-64 native libraries.

Native speech and DSP adapters were ported from VOX-01 at commit `00e27cc`. The app uses the lab's controls, version 1 preset schema, and desktop DaisySP stage processing. ReverbSC is built as a separate DaisySP-LGPL shared library. Dependency revisions and source URLs are in `scripts/setup.sh`. Review the upstream source and license notices before distributing builds, including the Pico English resources and TinyTTSTools sample banks.

## Check on a phone

In airplane mode, render the same English phrase in each engine. Compare Dry/Wet with the effect chain bypassed, then add all eight effects, change their order and compare again. Save two presets, restart the app and reopen both. Import a supported version 1 desktop preset, edit and export it, then load it in the desktop Lab. Compare audio against the same settings on desktop.

The automated Android smoke check runs the four native voices, both Rhythm
paths, all eight DaisySP processors, effect order and preset round trips.

```sh
./gradlew :app:assembleDebugAndroidTest
adb install -r app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
adb shell am instrument -w com.voxlab.android.test/com.voxlab.android.LabSmoke
```

## Verification

- `./gradlew :app:assembleDebug :app:assembleDebugAndroidTest` built both APKs.
- On a Pixel 9, `adb shell am instrument -w -e exportFixtures true com.voxlab.android.test/com.voxlab.android.LabSmoke` passed. The Compose UI was also exercised through effect selection, render, Wet playback and opening the preset dialog.
- Pixel 9 fixtures rendered from the same JSON in desktop Voice Lab matched frame counts for all four engines. For “The moon is blue.” with Chorus, the maximum PCM difference across dry and wet outputs was four counts on the 16-bit scale.
- APK inspection confirmed minimum SDK 30, ARM64 and x86-64, and no Internet permission. Manual listening and an Android 11 device run remain open.
- In airplane mode on an Android 14 emulator, rapid engine changes followed by a Pitch edit produced the current preview automatically. Dry and Wet both started playback.
