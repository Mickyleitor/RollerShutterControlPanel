# Espalexa 2.7.0 — local copy with patches

Upstream: https://github.com/Aircoookie/Espalexa, tag `v2.7.0` (commit `2956f29`), MIT license
(see `LICENSE`). Only `src/`, `LICENSE` and the library manifests are copied; examples are not.

The library is kept here instead of in `lib_deps` because upstream 2.7.0 has a bug that breaks
this project, and no release includes the fix.

## Patches

1. **Unique light id per device** (`src/Espalexa.h`, `encodeLightId`).
   Upstream builds every light's `uniqueid` as `<MAC>:00:11-<idx>`, so all lights share the
   part before the dash. Newer Echo devices treat them as a single physical device: only one
   light shows up in the Alexa app, with one device's name and another device's callback.
   The patch puts the index first, `<idx>:<MAC>:AB-<idx>`, which is the fix WLED adopted
   (Espalexa issue #228, WLED PR #4214).

   After changing the id, delete the old devices in the Alexa app and run discovery again.

2. **Large buffers off the stack** (`src/Espalexa.h`: `serveDescription`, `respondToSearch`,
   `handleAlexaApiCall`). The 1024- and 512-byte `char buf[]` locals are now `static`. The
   ESP8266 loop stack is only 4 KB; with them on the stack the minimum free stack dropped to
   ~1 KB during Echo discovery. Safe because the library only runs from `loop()` (single thread,
   no re-entrancy). Costs ~3 KB of static RAM instead.

When updating Espalexa, check whether upstream fixed this; if so, go back to `lib_deps`.
