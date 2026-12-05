# CRYPTEX

![CI](https://github.com/luthfihalimii/coinfimi/actions/workflows/ci.yml/badge.svg)

CRYPTEX adalah aplikasi konversi cryptocurrency berbasis terminal yang ditulis
dalam bahasa C. Aplikasi mengambil harga dari CoinPaprika API secara paralel,
menghitung konversi dengan fixed-point desimal, menyimpan riwayat ke CSV atau
SQLite, dan menyediakan antarmuka menu interaktif.

## Fitur

- Konversi crypto ke crypto, crypto ke fiat, dan fiat ke crypto.
- Mode interaktif dan CLI non-interaktif.
- Waktu pembaruan harga ditampilkan dalam WIB (UTC+7).
- Daftar cryptocurrency: BTC, ETH, USDT, BNB, SOL, XRP, DOGE, ADA, USDC, TRX,
  LINK, XLM, BCH, NEAR, UNI, LTC, SUI, AVAX, HBAR, dan ZEC.
- Mata uang fiat yang didukung: USD, IDR, dan EUR.
- Harga, perubahan 24 jam, market cap, dan waktu pembaruan dari CoinPaprika.
- Refresh data harga secara manual tanpa polling otomatis.
- Riwayat konversi lokal di `data/history.csv` atau `data/history.db` (SQLite).
- Penulisan riwayat dengan lock, file permission `0600`, dan penolakan baris korup.
- Perhitungan uang memakai fixed-point `int64` (8 desimal), bukan `double`.
- Fetch 20 harga secara paralel dengan libcurl multi.
- Cache harga dengan TTL dan stale-while-revalidate.
- Retry HTTP dengan exponential backoff.
- Logging berlevel DEBUG/INFO/WARN/ERROR dan konfigurasi lewat `.cryptexrc`.
- Fuzz test deterministik untuk parser JSON.
- Hapus riwayat dari menu, dengan konfirmasi.
- Validasi input, timeout HTTP, dan penanganan kegagalan koneksi.

## Kebutuhan

- GCC dan `make`.
- libcurl.
- cJSON.
- SQLite (runtime library; header opsional).
- `pkg-config` (opsional).

Contoh instalasi dependensi di Fedora:

```bash
sudo dnf install gcc make libcurl-devel cjson-devel sqlite-devel pkg-config
```

Jika cJSON dipasang secara lokal, Makefile akan memakai fallback berikut:

```text
Include: $HOME/.local/usr/include
Library: $HOME/.local/usr/lib64
```

Makefile mencoba `pkg-config` terlebih dahulu. Jika tidak tersedia, Makefile
memakai path lokal tersebut bila ada; jika tidak, memakai library cJSON sistem
(`-lcjson`).

## Build

```bash
make
```

Perintah lain:

```bash
make clean    # hapus build, binary, dan test runner
make debug    # build dengan simbol debug
make run      # build lalu jalankan aplikasi
```

## Menjalankan

```bash
./cryptex
```

Menu utama:

```text
1. Currency Converter
2. Cryptocurrency List
3. Market Price
4. Conversion History
5. Refresh Market Data
0. Exit
```

### Mode CLI

Konversi non-interaktif tanpa membuka menu:

```bash
./cryptex BTC 0.5 USD
```

Contoh output:

```text
0.5 BTC = $38,719.69
Rate: $77,439.39 / BTC
Updated: BTC 2026-11-04 12:36:14 WIB
```

Gunakan `./cryptex --help` untuk melihat format argumen. Tanpa argumen,
aplikasi masuk ke menu interaktif. Error argumen, simbol, atau koneksi
menghasilkan exit code non-zero.

### Converter

Masukkan simbol mata uang asal, jumlah, lalu simbol mata uang tujuan. Contoh:

```text
FROM currency: BTC
Amount: 0.5
TO currency: USD
```

Simbol yang diterima: `BTC`, `ETH`, `USDT`, `BNB`, `SOL`, `XRP`, `DOGE`,
`ADA`, `USDC`, `TRX`, `LINK`, `XLM`, `BCH`, `NEAR`, `UNI`, `LTC`, `SUI`,
`AVAX`, `HBAR`, `ZEC`, `USD`, `IDR`, dan `EUR`. Input tidak membedakan
huruf besar/kecil.

### History

Menu `4` menampilkan riwayat, lalu menyediakan opsi:

```text
1. Clear History
0. Back to Main Menu
```

Riwayat yang ditampilkan dibatasi 20 entri terakhir. Total konversi tetap
ditampilkan. Penghapusan riwayat meminta konfirmasi.

## Konfigurasi

Letakkan file `.cryptexrc` di direktori kerja saat menjalankan aplikasi.
File tidak wajib ada; tanpa file, aplikasi memakai nilai default.

```ini
# .cryptexrc
log_level=INFO              # DEBUG, INFO, WARN, ERROR
cache_ttl_seconds=300       # 0 menonaktifkan stale-while-revalidate
retry_attempts=2            # 0-5, backoff 200ms -> 400ms -> 800ms ...
history_backend=csv         # csv atau sqlite
```

Kunci yang tidak dikenal dan nilai yang salah diabaikan dengan peringatan
`WARN`. Jika `history_backend=sqlite`, baris CSV lama diimpor sekali saat
database dibuat pertama kali.

## Data dan API

Sumber data: CoinPaprika.

```http
GET https://api.coinpaprika.com/v1/tickers/{coin_id}?quotes=USD,IDR,EUR
```

Aplikasi tidak membutuhkan API key. Timeout HTTP: 10 detik untuk koneksi dan
15 detik total. Seluruh daftar diambil bersamaan dengan libcurl multi; endpoint
yang gagal diulang secara sequential dengan exponential backoff. Data harga
disimpan di memori dan dipakai ulang selama TTL; setelah TTL, data lama langsung
diberikan tanpa menunggu jaringan sementara satu thread melakukan revalidasi di
latar belakang (stale-while-revalidate). Network I/O tidak memegang lock cache,
dan endpoint yang gagal tidak menghapus harga lama yang masih valid. Refresh
manual mengambil ulang seluruh daftar. Waktu pembaruan harga ditampilkan dalam
zona WIB (UTC+7).

Jumlah, kurs, dan hasil konversi disimpan sebagai fixed-point `int64` dengan
8 desimal. Parsing input desimal ketat; harga JSON dibulatkan ke 8 desimal
sebelum dipakai. Market cap dan perubahan 24 jam tetap `double` karena hanya
ditampilkan, tidak dihitung sebagai uang.

Riwayat disimpan di:

```text
data/history.csv
```

Format CSV:

```csv
timestamp,from_symbol,to_symbol,amount,exchange_rate,result
2026-11-04 11:25:43,BTC,USD,0.50000000,76572.13804996,38286.06902498
```

File dibuat otomatis saat aplikasi pertama kali dijalankan dengan izin `0600`.
Penulisan dilindungi `flock` pada `data/history.lock`. Baris yang tidak
valid dilewati; file dengan header rusak dipindahkan ke
`data/history.csv.corrupt.<timestamp>` sebelum dibuat ulang. Jika
`history_backend=sqlite`, riwayat disimpan di `data/history.db` dan CSV lama
diimpor sekali saat database pertama dibuat. Direktori `data/` dipertahankan
di repository melalui `.gitkeep`; file runtime diabaikan oleh Git.

## Testing

```bash
make test       # unit test + fuzz test, tanpa jaringan
make test-api   # integrasi CoinPaprika, butuh internet
make test-ui    # smoke test antarmuka, tanpa jaringan
make test-fuzz  # fuzz test parser JSON saja
```

CI GitHub Actions menjalankan build, unit test, dan UI smoke test pada setiap
push dan pull request. `make test-api` tidak dijalankan di CI karena
membutuhkan jaringan dan bergantung pada CoinPaprika.

Cakupan pengujian:

- `test_converter`: akurasi konversi fixed-point, parser desimal, dan penolakan
  nilai tidak valid.
- `test_history`: CSV, baris korup, izin file, backend SQLite, inisialisasi,
  simpan, baca, tampilkan, dan hapus riwayat.
- `test_validator`: validasi jumlah dan simbol.
- `test_json_parser`: parsing JSON, quote USD/IDR/EUR, dan data opsional.
- `test_fuzz_json_parser`: 20.000 mutasi deterministik + 2.000 byte acak.
- `test_time_utils`: konversi timestamp UTC ke WIB, rollover hari, dan leap year.
- `test_api_client`: request live, HTTP 404, kegagalan koneksi, dan kurs fiat.
- `test_ui`: navigasi menu, format ribuan, batas tampilan riwayat, hapus
  riwayat, dan validasi argumen CLI.

## Struktur Proyek

```text
include/cryptex.h          tipe data dan konstanta bersama
include/fixed.h            tipe fixed-point dan konversi desimal
src/main.c                 entry point dan lifecycle aplikasi
src/api/api_client.c       HTTP client libcurl, retry, dan parallel multi
src/converter/converter.c  perhitungan konversi fixed-point
src/market/market.c        registry, cache TTL/SWR, harga, dan kurs fiat
src/history/history.c      penyimpanan CSV/SQLite dan validasi data
src/ui/menu.c              dashboard, navigasi terminal, dan mode CLI
src/utils/config.c         pembaca .cryptexrc
src/utils/fixed.c          implementasi fixed-point
src/utils/json_parser.c    parsing response CoinPaprika
src/utils/logger.c         logging DEBUG/INFO/WARN/ERROR
src/utils/time_utils.c     konversi timestamp UTC ke WIB
src/utils/validator.c      validasi input
tests/                     unit, integrasi, dan smoke test
data/                      penyimpanan riwayat runtime
.github/workflows/ci.yml   build dan test otomatis di GitHub Actions
```

## Penanganan Error

- Input tidak valid akan diminta ulang.
- HTTP 404, 429, 5xx, timeout, dan kegagalan koneksi ditampilkan sebagai pesan
  error.
- Response JSON yang tidak lengkap atau tidak valid ditolak.
- Harga nol, negatif, atau non-finite tidak dipakai untuk konversi.
- Jumlah dengan lebih dari 8 desimal atau karakter bukan angka ditolak.
- Riwayat dengan field tidak valid dilewati dan dicatat sebagai `WARN`.
- Jika sebagian data market gagal diambil, data yang berhasil tetap
  ditampilkan; entri tanpa data ditandai `N/A`.
- Kegagalan menulis riwayat ditampilkan sebagai peringatan tanpa menghentikan
  aplikasi.

## Batasan

- Hanya mendukung daftar cryptocurrency yang terdaftar di aplikasi.
- Fiat yang didukung hanya USD, IDR, dan EUR.
- Membutuhkan koneksi internet untuk mengambil harga terbaru.
- Harga yang ditampilkan bersifat informasi, bukan jaminan harga transaksi.
- Aplikasi tidak menyediakan jual beli, wallet, private key, atau transaksi
  blockchain.

## Atribusi

Powered by CoinPaprika.
