# Desain: plugin VST3 "Hadroh Hidup"

**Tujuan:** rekaman band/hadroh dari USB mixer terdengar lebih hidup di OBS, dengan sekali putar, gratis.

## Yang terlihat (satu jendela)
    [        IMPACT  0-100%        ]   knob besar: kilau treble + kejelasan + kompresi ringan
    [ MID AIR ]  [ HIGH AIR ]         efek ala Fresh Air
    [ KENDANG/KICK ]  [ LEBAR ]        boost pukulan; lebar stereo
    EQ: Bass | Mendem | Vokal | Treble
    [ Input ]  [ BYPASS ]

- Saat dibuka, Impact 50% langsung terdengar bedanya.
- MID AIR: menambah kejelasan vokal dan tepukan. HIGH AIR: menambah kilau paling atas. Impact menggerakkan keduanya; knob ini untuk menambah atau mengurangi.
- Limiter selalu aktif di -1 dB.
- Setelan tersimpan bersama OBS.

## Bukan tujuan
- Reverb (diatur di mixer, hanya channel vokal).
- Memisahkan alat musik dari campuran.
- Memperbaiki rekaman yang sudah pecah.
- Meniru persis Fresh Air. Hanya efek sejenis, rumus sendiri.

## Batasan
- Windows 64-bit, OBS 33.1 atau lebih baru, stereo.
- Boost Kendang/Kick ikut mengangkat suara lain di frekuensi rendah yang sama.

## Cara yang dipertimbangkan
1. Fresh Air + Hadroh Enhancer: tercepat, tetapi dua plugin dan bukan satu jendela.
2. **VST3 sendiri (dipilih Anda):** satu jendela, satu knob utama; perlu akun GitHub untuk compile.

## Cara membuat
- JUCE (kerangka plugin audio), di-compile untuk Windows oleh GitHub Actions di repo Anda.
- EQ dan limiter memakai rumus Hadroh Enhancer; ditambah exciter treble dan penguat pukulan (transient).
- Tes otomatis: keluaran tidak melewati -1 dB, tidak ada nilai rusak, Impact 0% tidak menambah efek.

## Diserahkan ke pembuat
Angka rumus dan tampilan warna; disetel setelah Anda mendengar hasilnya.
