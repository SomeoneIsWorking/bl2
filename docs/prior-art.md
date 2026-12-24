# Prior art

Moved to [bl2-decomp `docs/prior-art.md`](../external/bl2-decomp/docs/prior-art.md). What the port itself links:

| Project | Kind | Licence | Build match | What we take |
|---|---|---|---|---|
| [doitsujin/dxvk](https://github.com/doitsujin/dxvk) through our fork [SomeoneIsWorking/dxvk](https://github.com/SomeoneIsWorking/dxvk) (v3.2.1 and later commits, with fallbacks for what mobile drivers lack) | D3D8-11 on Vulkan, built as Linux libraries with SDL3 window system | Zlib | API, not the exe: it implements the D3D9 the exe imports | linked: `libdxvk_d3d9` behind win32-guest's `win32guest::d3d9`, built from pinned archives by `tools/bl2/dxvk_native.py` |
