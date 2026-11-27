# mochiyuva

`mochiyuva` adalah lapisan adaptor libuv untuk MochiBerry/MBJS. Ini **bukan** shim libuv penuh: libuv tetap netral, tidak dipatch, tidak diubah, dan tidak di-link statis ke engine.

Modul ini menjawab pertanyaan "apakah MochiBerry perlu bikin layer shim libuv?" dengan: **tidak perlu shim penuh**. Yang dibutuhkan hanyalah adaptor tipis yang memuat pustaka libuv resmi secara dinamis, meneruskan sekumpulan simbol `uv_*` yang benar-benar dipakai, dan memberi jalur OTA yang aman untuk mengganti biner libuv tanpa menyentuh engine.

## Prinsip

- libuv tetap 100% upstream; tidak ada patch, fork, atau modifikasi ABI.
- `mochiyuva.dll` hanya `LoadLibraryA` / `dlopen` dan binding simbol.
- libuv tersedia sebagai git submodule di `libuv/` — hanya link ke upstream, bukan source yang disalin/dipatch.
- Update OTA dilakukan dengan mengganti `uv.dll` / `libuv.so` sesuai manifest di path `libuv/`.
- `MOCHIYUVA_LIBUV` bisa dipakai untuk memilih path libuv saat runtime.
- Engine inti tetap kecil; tidak ada event loop kedua yang dipakskan ke MBJS.

## Layout

```text
mochiyuva/
├── libuv/                        # git submodule upstream, tanpa patch
├── mochi_modules/lib/            # adaptor native, build output
├── mochi_modules/include/        # header adapter + ABI
├── mochi_modules/src/            # implementasi C
├── mochi_modules/manifest.json   # manifest modul + ota
├── node_modules/src/index.js     # JS face
├── ota/manifest.json             # manifest OTA
└── docs/                         # arsitektur, ABI, sandbox
```

Clone dengan submodule:

```bash
git clone --recurse-submodules https://github.com/Mochi-Berry/mochiyuva.git
```

Jika sudah clone tanpa submodule:

```bash
git submodule update --init --recursive
```

## Build

```bash
make build
```

Atau dengan CMake:

```bash
cmake -S . -B build
cmake --build build
```

Setelah build, salin `mochi_modules/lib/mochiyuva_x86_64.dll` ke `mochi_modules/mochiyuva.dll` atau biarkan JS resolver menemukan nama bertanda arsitektur.

## Pakai dari MBJS

```js
import * as yuva from 'mochiyuva';

yuva.load();
const loop = yuva.uv.loop.default();
yuva.uv.loop.run(loop, yuva.constants.UV_RUN_ONCE);
yuva.uv.loop.close(loop);

// jalur generik untuk 296 simbol uv_* yang terdaftar
yuva.invoke('version');
yuva.invoke('uv_version_string');
yuva.uv.timer.start(timer, cbPtr, 1000, 0);
yuva.uv.fs.open(req, path, yuva.constants.UV_FS_O_RDONLY, 0o644, cbPtr);
```

`yuva.constants` berisi konstanta libuv, `yuva.uv` berisi namespace per grup (`loop`, `timer`, `fs`, `tcp`, `udp`, `dns`, `thread`, `os`, dll.), dan `yuva.flat` berisi semua simbol dengan nama pendek maupun lengkap. Callback tetap berupa pointer fungsi native; JS closure tidak dikonversi otomatis.

Jika libuv belum tersedia, `load()` mengembalikan `{loaded:false, error:"..."}` dan modul tidak melempar kecuali fungsi adaptor dipanggil langsung.

## Pakai dari native addon

External addon bisa link ke `mochiyuva.dll` dan memanggil exported C ABI `uv_default_loop`, `uv_run`, `uv_timer_init`, `uv_poll_init`, `uv_async_init`, dan lain-lain. Daftar lengkap ada di `docs/02_abi_reference.md`.

## OTA

Lihat `ota/manifest.json` dan `ota/README.md`. Ringkasnya: adapter ABI tidak berubah saat libuv di-upgrade; yang diganti hanya biner libuv externe.
