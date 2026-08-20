# Third-party notices

## Microsoft Windows driver samples / SysVAD

- Upstream: `https://github.com/microsoft/Windows-driver-samples`
- Repository commit: `717778a20ba4dd2440fe609f69153a1f8a64f597`
- Last upstream commit touching `audio/sysvad`: `1fd430c78971c31b624b0773bbea825d8b480d55`
- `audio/sysvad` tree: `6fa502f5bfb3de1395a6c9ffe71e322fd9e28926`
- Upstream WIL pin: `3c00e7f1d8cf9930bbb8e5be3ef0df65c84e8928` (not imported; the no-APO kernel closure does not use WIL)
- License: Microsoft Public License (`MS-PL`)
- Upstream `LICENSE` SHA-256: `507cee67cffb838349ee0e6209debd40686f81d5d1073088ab80c5fd8a17c5eb`

The repository imports 27 exact, unmodified files from that snapshot under `third_party/sysvad`. The file allowlist and SHA-256 values are fixed in `third_party/sysvad-provenance.json`. APO, sideband, savedata, tone generator, sample endpoint tables, and package files are not imported. The intentionally modified derivative lives separately under `driver/sysvad`; its patch history is recorded by Git while the upstream raw hashes remain unchanged.

No Microsoft name, logo, or trademark is licensed for this product.
