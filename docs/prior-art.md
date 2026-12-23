# Prior art

Moved to [bl2-decomp `docs/prior-art.md`](../external/bl2-decomp/docs/prior-art.md). What the port itself links:

| Project | Kind | Licence | Build match | What we take |
|---|---|---|---|---|
| [doitsujin/dxvk](https://github.com/doitsujin/dxvk) v3.1.1 native | D3D8-11 on Vulkan, built as Linux libraries with SDL3 window system | Zlib | API, not the exe: it implements the D3D9 the exe imports | linked: `libdxvk_d3d9` behind win32-guest's `win32guest::d3d9`, built from pinned archives by `tools/bl2/dxvk_native.py` |
