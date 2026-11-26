# SKRATCHA Desktop – by JJ DA PLUG

SKRATCHA and SKRATCHA FEED for Windows, macOS and Linux (VST3, VST2 for MPC 2, AU, Standalone). Installation and use:
`desktop/LIESMICH.md`. Downloads: the release page `desktop-v<version>`.

- `desktop/` – the desktop build: JUCE shell (`Source/`), the bridge to the MPC framework (`engine/`), tests (`test/`),
  `vst2abi/`, workflow `.github/workflows/desktop.yml` (Windows, macOS, Linux, release)
- `plugin/`, `feed/`, `tools/` – the MPC sources of SKRATCHA 2.9.2 (jaysonfaya/skratcha @ 251b696). The engine is the
  same code; desktop parts sit behind `SKR_DESKTOP`. Built without it, the MPC version is byte-for-byte unchanged
  (`desktop/tools_check_mpc_same.sh`, run in CI). MPC releases keep coming from jaysonfaya/skratcha.

---

# SKRATCHA – by JJ DA PLUG

Two scratch turntables with a battle crossfader, drive browser and a scratch teacher, for MPC standalone (official MPC Plugin SDK). See `plugin/README.md` (German user guide).

- `plugin/` – the SDK project (source in `src/`, generated skin in `skins/`, built-in samples in `Content/`)
- `feed/` – SKRATCHA FEED, the insert effect that links a track / the master to SKRATCHA (REC, GRAB, LIVE scratch); `tools/live_test.cpp` tests both together
- `tools/ui25.py` – SKRATCHA 2.5 skin generator (adds the SC6000M tab); `tools/platter_test.cpp` emulates a motorised platter controller (uses `ui2.py`, `ui21.py`) (uses the renderers in `make_ui.py`, `pbr.py`, `ortho3d.py`, `real_draw.py`)
  `python3 tools/ui25.py <build/params.json> plugin/skins <preview dir> tools/assets/<jf logo> tools/fonts`
- `tools/fetch_speeches.py` – downloads the public-domain FDR 1941 and Armstrong 1969 recordings from Wikimedia Commons and cuts them into the default samples 01-08 (run in CI)
- `tools/make_samples.py` – synthesises the built-in samples; `tools/scratch_test.cpp` + `analyse.py` – scratch / teacher test harness
- Every push to `main` builds arm32 + arm64 in GitHub Actions and publishes a release with the plugin folder as a zip.
