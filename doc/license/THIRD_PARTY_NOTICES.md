# THIRD-PARTY SOFTWARE NOTICES AND LICENSES

`w2rLogDecoder Gen2` (`logdecoder2`, Version 2.0.0) incorporates or distributes the following third-party software components. Each component is subject to its own copyright and license terms. Full license texts are included in the `licenses/` directory of this installation.

---

## 1. Corresponding Source Code (LGPL / GPL Runtime / MPL-2.0)

**Windows Edition**: This product dynamically links LGPL-licensed libraries (`GNU libiconv`, `GNU gettext / libintl`, `libidn2`, `libunistring`) and distributes GCC runtime libraries (`libstdc++-6.dll`, `libgcc_s_seh-1.dll`) under GPL-3.0-or-later with GCC Runtime Library Exception (v3.1), as well as MPL-2.0 components (`Eigen`, Public Suffix List data embedded in `libpsl`) and `wxWidgets` (wxWindows Library Licence v3.1).

- **Upstream / MSYS2 Source Repositories**:
  - Eigen 3.4.0: https://gitlab.com/libeigen/eigen
  - Public Suffix List (embedded in `libpsl`): https://publicsuffix.org/ / https://github.com/publicsuffix/list
  - wxWidgets 3.2.10: https://github.com/wxWidgets/wxWidgets
  - GNU libiconv / GNU gettext / libidn2 / libunistring / GCC Runtime (MSYS2 packages): https://packages.msys2.org/ and https://github.com/msys2/MINGW-packages
- Upon written request within three (3) years from the date of distribution, Wagon Wheel Robotics will provide the corresponding source code for the LGPL / GPL-runtime libraries distributed with this product.

---

## 2. Header-Only C++ Libraries

### Eigen (3.4.0)
- **License**: Mozilla Public License, Version 2.0 (MPL-2.0) (compiled with `-DEIGEN_MPL2_ONLY`)
- **Source**: https://gitlab.com/libeigen/eigen
- **License text**: `licenses/MPL-2.0.txt`

### nlohmann/json (v3.11.3)
- **License**: MIT
- **Copyright**: Copyright (c) 2013-2022 Niels Lohmann
- **License text**: `licenses/nlohmann_json_LICENSE.MIT`

---

## 3. Dynamically Linked Libraries (Windows Edition — Bundled DLLs)

### wxWidgets (v3.2.10)
- **Files**: `wxbase32u_gcc_custom.dll`, `wxbase32u_net_gcc_custom.dll`, `wxmsw32u_core_gcc_custom.dll`, `wxmsw32u_aui_gcc_custom.dll`
- **License**: wxWindows Library Licence, Version 3.1 (GNU LGPL-2.0+ with wxWindows Library Licence Exception)
- **Copyright**: Copyright (c) 1998-2005 Julian Smart, Robert Roebling et al
- **License text**: `licenses/wxWidgets_licence.txt`, `licenses/LGPL-2.0.txt`
- **Built-in third-party libraries compiled into wxWidgets**:
  - **libpng** (1.6.37) — libpng License (`licenses/wx_builtin_libpng_LICENSE.txt`)
  - **zlib** (1.2.13.1-motley) — zlib License (`licenses/wx_builtin_zlib_LICENSE.txt`)
  - **PCRE2** (10.37) — BSD-3-Clause (`licenses/wx_builtin_pcre2_LICENCE.txt`)

### libcurl
- **Files**: `libcurl-4.dll`
- **License**: curl License (MIT-like)
- **Copyright**: Copyright (c) 1996 - 2026, Daniel Stenberg, <daniel@haxx.se>, and many contributors
- **License text**: `licenses/curl_COPYING.txt`, `licenses/msys2/curl/COPYING`

### OpenSSL
- **Files**: `libcrypto-3-x64.dll`, `libssl-3-x64.dll`
- **License**: Apache License, Version 2.0 (Apache-2.0)
- **License text**: `licenses/msys2/openssl/LICENSE.txt` (or `LICENSE`)

### libssh2
- **Files**: `libssh2-1.dll`
- **License**: BSD-3-Clause
- **License text**: `licenses/msys2/libssh2/COPYING`

### nghttp2 / nghttp3 / ngtcp2
- **Files**: `libnghttp2-14.dll`, `libnghttp3-9.dll`, `libngtcp2-16.dll`, `libngtcp2_crypto_ossl-0.dll`
- **License**: MIT
- **License text**: `licenses/msys2/nghttp2/COPYING`, `licenses/msys2/nghttp3/COPYING`, `licenses/msys2/ngtcp2/COPYING`

### libpsl
- **Files**: `libpsl-5.dll`
- **License**: MIT (library) and MPL-2.0 (embedded Public Suffix List data `public_suffix_list.dat`)
- **License text**: `licenses/msys2/libpsl/COPYING`, `licenses/MPL-2.0.txt`

### libidn2
- **Files**: `libidn2-0.dll`
- **License**: GNU LGPL-3.0-or-later (elected under dual license LGPL-3.0-or-later / GPL-2.0-or-later)
- **License text**: `licenses/msys2/libidn2/COPYING.LESSERv3`, `licenses/msys2/libidn2/COPYING`

### libunistring
- **Files**: `libunistring-5.dll`
- **License**: GNU LGPL-3.0-or-later (elected under dual license LGPL-3.0-or-later / GPL-2.0-or-later)
- **License text**: `licenses/msys2/libunistring/LICENSE.LIB`, `licenses/msys2/libunistring/LICENSE`

### GNU libiconv
- **Files**: `libiconv-2.dll`
- **License**: GNU LGPL-2.1-or-later
- **License text**: `licenses/msys2/libiconv/COPYING.LIB`

### GNU gettext / libintl
- **Files**: `libintl-8.dll`
- **License**: GNU LGPL-2.1-or-later
- **License text**: `licenses/msys2/gettext-runtime/COPYING.LIB`

### zlib
- **Files**: `libz-1.dll`
- **License**: zlib License
- **License text**: `licenses/msys2/zlib/LICENSE`

### zstd
- **Files**: `libzstd.dll`
- **License**: BSD-3-Clause (elected under dual license BSD-3-Clause / GPL-2.0-only)
- **License text**: `licenses/msys2/zstd/LICENSE`

### Brotli
- **Files**: `libbrotlicommon.dll`, `libbrotlidec.dll`
- **License**: MIT
- **License text**: `licenses/msys2/brotli/LICENSE`

### GCC Runtime Libraries
- **Files**: `libstdc++-6.dll`, `libgcc_s_seh-1.dll`
- **License**: GNU GPL-3.0-or-later with GCC Runtime Library Exception, Version 3.1
- **License text**: `licenses/msys2/libstdc++/COPYING3`, `licenses/msys2/libstdc++/COPYING.RUNTIME`, `licenses/msys2/libgcc/COPYING3`, `licenses/msys2/libgcc/COPYING.RUNTIME`

### MinGW-w64 winpthreads
- **Files**: `libwinpthread-1.dll`
- **License**: MIT (with portions under BSD-3-Clause)
- **License text**: `licenses/msys2/libwinpthread/COPYING`

### MinGW-w64 Runtime (CRT / Headers)
- **License**: Zope Public License (ZPL) 2.1 (with portions in the Public Domain)
- **License text**: `licenses/msys2/crt/COPYING.MinGW-w64-runtime.txt`, `licenses/msys2/crt/COPYING.MinGW-w64.txt`

---

## 4. Online Map Tile Services (Fetched at Runtime, Not Bundled)

The Map View feature optionally retrieves map tiles over the network from external providers (such as OpenStreetMap, Geospatial Information Authority of Japan [GSI], Google Maps, ESRI World Imagery, and Bing Maps). No map tile data is bundled in this installer. Users are responsible for complying with the respective terms of use and attribution requirements of each tile provider.
