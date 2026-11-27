# 03 — Sandbox Security

## Model kepercayaan

`mochiyuva` memuat pustaka native dari path yang diberikan aplikasi. Ini bukan sandbox crypto boundary; ini adalah adapter runtime. Pastikan path berasal dari source yang dipercaya.

## Aturan

- Jangan menerima path libuv dari input pengguna yang tidak tervalidasi.
- `ota/manifest.json` harus berisi `sha256` sebelum dipakai produksi.
- Verification dilakukan sebelum atomic rename ke path aktif.
- Jangan menimpa `uv.dll` yang sedang dipakai proses tanpa restart/atomic swap.
- `MOCHIYUVA_LIBUV` hanya boleh di-set oleh launcher yang dipercaya.

## Isolasi

- Adaptor tidak menulis file.
- Adaptor tidak membuka network.
- Adaptor tidak memanggil `system()` atau exec.
- Adaptor hanya memanggil simbol libuv yang ada di function-table.

## Failure mode

Jika libuv tidak ditemukan atau simbol wajib hilang, `load()` mengembalikan status `{loaded:false, error:"..."}`. Fungsi `uv_*` yang dipanggil sebelum load sukses mengembalikan `NULL`, `0`, atau string kosong tergantung tipe return.
