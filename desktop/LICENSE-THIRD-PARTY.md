# Third-party notices – SKRATCHA Desktop

SKRATCHA's own code (plugin/, feed/, tools/, desktop/Source, desktop/engine/skr_*, desktop/test) is MIT licensed,
© JJ DA PLUG.

| Part | Licence | How it is used |
|---|---|---|
| JUCE 8.0.10 | AGPLv3 or JUCE licence (Starter is free up to USD 20,000 revenue per year) | Plug-in framework, compiled in. Selling a closed-source build needs a JUCE licence. |
| VST3 SDK (inside JUCE) | MIT (since VST 3.8) or Steinberg licence, as shipped with JUCE | VST3 wrapper. "VST" is a trademark of Steinberg Media Technologies GmbH. |
| desktop/vst2abi/ | MIT, written for these plug-ins | A plain description of the VST 2.4 binary interface (no Steinberg SDK). For personal use only; Steinberg no longer licenses VST2. |
| desktop/engine/mpc_plugin.h, mpc_resources.h, dsp/ | MIT, © 2026 inMusic Brands, Inc. (MPC Plugin SDK, see LICENSE-MPC-SDK.txt) | The framework the MPC engine is written against; on the desktop with a bridge to JUCE instead of the VST2 dispatcher. |
| dr_wav, dr_mp3, dr_flac (plugin/src/third_party) | Public domain / MIT-0 | Audio decoding. |
| Titillium Web | SIL Open Font License 1.1 | Lettering, embedded. |
| QR Code generator (desktop/third_party/qrcodegen) | MIT, © Project Nayuki | The QR code of the HANDY / PHONE panel. |
| JF logo | © its owner (JJ DA PLUG / Jayson Faya) | Artwork, embedded. |
| Built-in records | public domain (FDR 1941, Armstrong 1969, Wikimedia Commons) or own work, see plugin/Content/CREDITS.txt | Embedded. |
