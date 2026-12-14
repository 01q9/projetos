# RickRoot prank (DFRoot icon/name, different bundle)

Harmless prank APK requested by Lizi: looks like a root app on the launcher
(label `DFRoot`, `#` icon) but the package is `com.lizi.rickroot` and opening
it only shows a silent, looping, self-drawn rickroll animation.

- **No exploit, no root code, no native code, no network.**
- **Zero permissions** in the manifest.
- The animation is drawn in code (`MainActivity.RickView`) — no copyrighted
  video/gif is bundled.
- Uninstall like any app; nothing persists.

Build: `./build-manual.sh` (uses the Android SDK/JDK already in
`~/workspace/dfroot-a06/toolchain`, generates a local keystore if missing —
keystore is gitignored and never published).

Release asset: `rickroot-prank-v1.0.apk` (see GitHub release
`rickroot-prank-v1.0` in 01q9/projetos). Not device-tested.
