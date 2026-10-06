# GLYPH pe MakerWorld: tot ce trebuie pentru campanie

| Fișier | Ce e |
|---|---|
| `REAPLICARE.md` | **Începi aici:** de ce au spus „nu” în aprilie și ce faci înainte să aplici din nou |
| `model-page.md` | Titlul, textul de pe copertă și descrierea nouă pentru modelul GLYPH gratuit |
| `application-email.md` | Emailul pentru a doua aplicare la MakerWorld (îl trimiți tu) |
| `campaign.md` | Textul paginii: titlu, poveste, funcții, piese, print, specificații, tiers, obiectiv, calendar, riscuri, FAQ (în engleză) |
| `images/` | 6 imagini 1600 × 1200 pentru copertă și galerie |
| `cards/` | Sursa imaginilor (`cards.html`, `shoot.mjs`): editezi textul și le refaci |
| Ghidul de asamblare | Public, în repo-ul GLYPH: `docs/GLYPH-build-guide.pdf` (sursa: `hardware/build-guide/`) |
| Videoclipul | `GLYPH_video/renders/GLYPH-promo-web.mp4` (60 s) |

## Regulile MakerWorld (verificate pe 5 oct 2026)

- Campaniile se fac **doar cu invitație**. Pentru proiecte deosebite: email la
  models@makerworld.com, cu „[Crowdfunding project application]” în subiect,
  o prezentare scurtă, linkul contului tău MakerWorld și imagini.
- Obiectiv între **500 și 50.000 USD**, durată între **7 și 60 de zile** (30 merge cel mai bine).
- **Totul sau nimic:** dacă nu atingi obiectivul, nimeni nu plătește.
- Taxe: **10%** MakerWorld + procesarea plăților (cam **3–8%**, Stripe).
- Recompensele sunt **doar digitale** (fișiere 3D, text și imagini legate de ele).
  **Fără produse fizice și fără logistică.** De aceea nu ai kit, și e bine așa.
- Livrarea: maximum **1 an** de la lansare. Susținătorii iau fișierele din
  Account › Crowdfunding.
- Trebuie să ai peste 18 ani, nicio campanie nelivrată și nicio abatere de la
  regulile MakerWorld în ultimele 90 de zile.
- Late pledge: poți primi susținători și după campanie, de obicei la preț mai mare.

## Problema codurilor de activare

MakerWorld dă **aceleași fișiere** tuturor susținătorilor unui tier, dar fiecare
GLYPH are nevoie de **cod propriu** (`tools/LICENSES.md`). Deci codurile nu pot
sta în fișiere. Emailul de aplicare întreabă direct cum vor să le trimiți
(de exemplu prin mesaj pe MakerWorld). Până răspund, nu promite altă metodă.

După campanie:

```bash
node tools/make-codes.js <număr de coduri> backers-1
```

Încarci `.sql`-ul în D1, iar din `.csv` trimiți fiecăruia codurile lui. CSV-ul
rămâne privat, în `../licenses/`.

## Pașii

1. **Contul MakerWorld:** poză, descriere, eventual primul GLYPH publicat, ca să
   arate că ești activ.
2. **Videoclipul:** urcă-l unlisted pe YouTube sau pe Google Drive. E prea mare
   pentru atașament.
3. **Emailul de aplicare:** completează ce e între [paranteze] și trimite-l de pe
   adresa ta. Atașează `01-cover.jpg` și `02-features.jpg`.
4. **Cât aștepți răspunsul:**
   - verifică prețurile pieselor din `campaign.md` (s-au schimbat?);
   - scrie povestea cu cuvintele tale;
   - alege obiectivul și prețurile tierurilor (cele din text sunt propuneri);
   - pregătește fișierele: .3mf-ul cu cele 3 mărimi, testerul și capacul TPU,
     plus PDF-ul ghidului.
5. **Google Play în paralel:** contul personal cere un test închis cu 12 testeri
   timp de 14 zile. Cere-le urmăritorilor din campanie să intre în test. Așa
   aplicația e pe Play până livrezi (`mobile/store/play-console.md`).
6. **După aprobare:** creezi campania: copertă `01`, galerie `02–06` și
   videoclipul, textul din `campaign.md`, tierurile, obiectivul, 30 de zile și
   data de livrare.
7. **Promovare:** postare în comunitatea MakerWorld, Reddit (r/BambuLab,
   r/3Dprinting, r/LoRa, r/hiking), un rezumat trimis pe tips@hackaday.com.
   Scurt și fără spam.
8. **În timpul campaniei:** un update pe săptămână, cu poze de pe teren cu
   unitățile de test.

## De verificat înainte să postezi

- **Bateria:** videoclipul arată estimări (32 h, 40 h, 6 zile, 70 de zile).
  Pune-le în text doar dacă le-ai măsurat.
- **Raza:** videoclipul spune „10 km+ line of sight”. Textul spune doar
  „kilometri, mai mult de pe înălțimi”. Dacă ai un test real, adaugă distanța.
- **Timpul de asamblare:** videoclipul spune „Built in 30 minutes”. Măsoară
  la următorul GLYPH construit.
- **Licența fișierelor:** standard pentru toți; comercială doar în tierul Maker.
