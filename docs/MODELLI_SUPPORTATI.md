# Mixer e interfacce conosciuti

Il programma usa **qualsiasi interfaccia audio** vista dal computer. Per i mixer
Zoom LiveTrak conosce anche la disposizione dei canali USB; per gli altri i
canali si chiamano *In 1, In 2...* e si possono rinominare in STAGE.

Lo stesso elenco è in **SETTINGS > Modelli...** e in `zl8_diag --models`.
"Da verificare" = la scheda tecnica non è stata trovata: il dispositivo si usa
lo stesso, il numero di canali lo dice il driver.

## Mixer Zoom LiveTrak (supporto completo)

Nomi dei canali, MASTER in MUTE all'inizio, avviso di anello audio e pulsante
RITORNO.

| Modello | USB in / out | Frequenze via USB | MASTER sugli ingressi | USB 1-2 / 3-4 rientrano in | Stato |
|---|---|---|---|---|---|
| L-8 | 12 / 4 | 44,1 / 48 kHz | 1-2 | CH7 / CH8 | provato sul mixer reale |
| L6 | 12 / 4 | 48 kHz | 11-12 (**dedotto**) | CH5 / CH6 | non provato |
| L6max | 14 / 4 | 48 kHz | 13-14 | CH7 / CH8 | non provato |
| L-12 | 14 / 4 | 44,1 / 48 kHz | 13-14, oppure 1-2 | CH9/10 / CH11/12 | non provato |
| L12next | 14 / 4 | 44,1 / 48 / 96 kHz | 13-14 | CH9/10 / CH11/12 | non provato |
| L-20, L-20R | 22 / 4 | 44,1 / 48 kHz | 21-22, oppure 1-2 | CH17/18 / CH19/20 | non provato |

- **L-12, L-20 e L-20R**: il driver Zoom v2 permette di spostare il MASTER su
  USB 1/2 (scheda *Channel* del pannello). In quel caso scegli in SETTINGS la
  voce "MASTER su 1/2", altrimenti i nomi non corrispondono.
- **L6**: Zoom indica 12 ingressi ma non il loro ordine; il programma usa quello
  documentato per L6max. Al primo uso parla in un canale alla volta e
  controlla i meter.
- **L6, L6max e L12next** hanno un modo USB *Stereo Mix*: al PC arriva solo il
  MASTER. Per i canali separati serve *Multi Track*.
- Come per lo L-8, il programma **non muove i fader del mixer**: lavora
  sull'audio che passa via USB.
- Su Windows serve il driver Zoom del modello, con l'API **asio**.

## Interfacce audio Zoom (canali generici)

| Modello | USB in / out | Frequenze |
|---|---|---|
| UAC-8 | 18 / 20 (14 / 16 a 96 kHz, 8 / 10 class compliant) | 44,1 - 192 kHz |
| UAC-232 | 2 / 2 | da verificare |
| UAC-2 | 2 / 2 | fino a 192 kHz |
| AMS-44 | 4 / 4 | 44,1 - 96 kHz |
| AMS-24 | 2 / 4 | 44,1 - 96 kHz |
| AMS-22 | 2 / 2 | 44,1 - 96 kHz |
| U-44 | 4 / 4 | fino a 96 kHz |
| U-24, U-22 | da verificare | fino a 96 kHz |

Il programma lavora fino a 96 kHz.

## Registratori Zoom con funzione di interfaccia (canali generici)

| Modello | USB in / out (modo multitraccia) | Frequenze |
|---|---|---|
| R20 MultiTrak | 8 / 4 | 44,1 kHz |
| H8 | 12 / 2 | 44,1 / 48 / 96 kHz |
| H6studio, H6essential | 6 / 2 | 44,1 / 48 / 96 kHz |
| H6 | 6 / 2 | da verificare |
| F8n Pro | 8 / 4 (10 / 4 se registra anche su scheda) | 44,1 - 96 kHz |
| PodTrak P8 | 2 / 2 (solo mix stereo) | da verificare |
| R4, R12, R16, R24, H4essential, H5studio, F6, F8n, PodTrak P4, P4next | da verificare | da verificare |

## Mixer USB di altre marche (canali generici)

Elenco dei modelli più comuni, non completo. Un mixer assente funziona allo
stesso modo, con il nome dato dal driver.

| Modello | USB in / out | Note |
|---|---|---|
| Soundcraft Signature 12 MTK | 14 / 12 | MASTER sugli ingressi 13-14: tienili in MUTE |
| Soundcraft Signature 22 MTK | 24 / 22 | MASTER sugli ingressi 23-24: tienili in MUTE |
| Tascam Model 12 / 16 / 24 | 12 / 10, 16 / 14, 24 / 22 | |
| Behringer XR18 | 18 / 18 | |
| Behringer FLOW 8 | 10 / 2 | altre fonti indicano 4 uscite |
| Allen & Heath Qu-16 | 24 / 22 | |
| Allen & Heath Qu-5 / Qu-6 / Qu-7 | 32 / 32 | |
| PreSonus StudioLive AR16c | 22 / 4 | |

Con questi mixer la protezione dagli anelli **non è automatica**: se un
ingresso contiene il MASTER del mixer, tienilo in MUTE nel programma.

## Fonti

- L6: [manuale](https://zoomcorp.com/documents/3263/E_L6.pdf) · L6max:
  [manuale](https://zoomcorp.com/media/documents/E_L6max.pdf) · L12next:
  [manuale](https://zoomcorp.com/media/documents/E_L12next.pdf)
- L-12: [manuale](https://zoomcorp.com/documents/188/E_L-12_4.pdf) · L-20:
  [scheda tecnica](https://fullcompass.com/common/files/33254-ZoomLiveTrakL20SpecificationSheet.pdf) ·
  ordine dei canali: [driver v2](https://zoomcorp.com/documents/1813/L-12_L-20_L-20R_Driver_V2manual_jp.pdf),
  [DMXDesktop](https://www.dmxdesktop.com/knowledgebase/zoom-livetrak-audio)
- [Modelli Zoom con driver audio](https://zoomcorp.com/en/jp/support/drivers)
- [UAC-8](https://zoomcorp.com/en/us/audio-interface/audio-interfaces/uac-8/) ·
  [serie AMS](https://zoomcorp.com/en/ca/audio-interface/audio-interfaces/ams-series/) ·
  [UAC-2, U-22, U-24](https://www.zoom.co.jp/taxonomy/term/13/all/feed) ·
  [U-44](https://www.fullcompass.com/prod/513798-zoom-u-44-4-in-4-out-handy-audio-interface) ·
  [UAC-232](https://www.adorama.com/zozuac232.html)
- [R20](https://zoomcorp.com/documents/3192/E_R20_Specifications.pdf) ·
  [H8](https://www.soundonsound.com/reviews/zoom-h8) ·
  [H6](https://www.sweetwater.com/sweetcare/articles/using-the-zoom-h6-as-an-audio-interface/) ·
  [H6essential](https://zoomcorp.com/H6essential) ·
  [H6studio](https://www.canford.co.uk/ProductResources/resources/Z/ZOOM/Zoom%20H6studio_Specs_EN.pdf) ·
  [F8n Pro](https://www.manualslib.com/manual/2556839/Zoom-F8n-Pro.html?page=314) ·
  [PodTrak P8](https://www.soundonsound.com/reviews/zoom-podtrak-p8)
- [Soundcraft MTK](https://harman.helpjuice.com/en_US/soundcraft-signature-mtk-recording-guide) ·
  [Tascam Model](https://tascam.com/downloads/products/tascam/model_12/model_series_lineup_comparison_table.pdf) ·
  [XR18](https://www.behringer.com/en/products/0605-AAD) ·
  [FLOW 8](https://www.behringer.com/en/products/0603-aew) ·
  [Qu-16](https://forums.allen-heath.com/t/qu-16-usb-streaming-24-out-22-in-really-need-clarification/24323) ·
  [Qu-5/6/7](https://support.allen-heath.com/hc/en-gb/articles/48350897327889-Qu-5-6-7-Qu-Drive-and-USB-audio) ·
  [AR16c](https://www.zzounds.com/item--PRSSLMAR22)
