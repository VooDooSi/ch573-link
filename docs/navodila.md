# Navodila za uporabo

Angleško: [guide.md](guide.md)

Najprej opravi korake od 1 do 4 z enim modulom po USB. Potem izberi, kako želiš delati brezžično, če sploh:

| | [USB](#4-uporaba-po-usb) | [Vmesnik](#5-brezžično-z-vmesnikom) | [Brskalnik](#6-brezžično-iz-brskalnika) | [Bluetooth računalnika](#7-brezžično-z-bluetoothom-računalnika) |
|---|---|---|---|---|
| Potrebuješ | 1 modul | 2 modula | 1 modul, Chrome ali Edge | 1 modul, Python |
| Zapis in branje čipa, GDB | da | da | ne | da |
| Izpis čipa, reset | da | da | da | da |
| Posodobitev programatorja | da | da, s [popravkom](reference.md#patch-for-minichlink) | da | ne |
| Zapis / branje 16 kB | 2,5 s / 1 s | 4,4 s / 3 s | | pribl. 8 s / 4 s |

**Programator** je modul, ki je povezan s ciljnim čipom. **Vmesnik** (dongle) je drugi modul, priklopljen na USB računalnika.

Ukazi so za PowerShell v Windows, v mapi tega repozitorija. V Linuxu in macOS uporabi iste ukaze `minichlink`; to ni preizkušeno,
skripte `.ps1` pa so samo za Windows.

## 1. Vezava

Razvito in preizkušeno na majhni **plošči CH573F z USB-C in dvema vgrajenima tipkama** z oznakama **BOOT/B22** in **RST/B23**. Pini so
označeni brez črke P: A12 je PA12. USB, kristal in obe tipki so že na plošči, zato vmesnika ni treba nič vezati.

![Spredaj: zgoraj BOOT/B22, pod njo RST/B23, A12 in 3V3 sta v zgornji vrsti](board-front.jpg)

<details>
<summary>Zadnja stran plošče</summary>

![Zadnja stran plošče z enakimi oznakami pinov](board-back.jpg)

</details>

Programator potrebuje tri povezave in **en upor, ki ga dodaš sam**:

| Plošča | Poveži na |
|---|---|
| **A12** | SWIO ciljnega čipa (PD1 na CH32V003) |
| **A12** | **pull-up upor 10 kΩ na 3V3** plošče |
| **G** | GND ciljnega čipa |
| **A13** | SWCLK, samo za 2-žične čipe |

- **Pull-up upora na A12 ne izpusti** in ga ne nadomesti z žico: čip se potem ne odzove.
- Ciljni čip potrebuje svoje napajanje 3,3 V.

Modul upravljaš z vgrajenima tipkama:

| Tipka | Med delovanjem | |
|---|---|---|
| **BOOT/B22** | drži jo 5 s | zamenja vlogo programator ↔ vmesnik |
| **RST/B23** | drži jo 2 s | seznanjanje |

RST tukaj modula ne zažene znova: njen pin je navaden vhod, glej konec [koraka 3](#3-nalaganje-na-modul).

<details>
<summary>Druga ali lastna plošča</summary>

Potrebuje CH573F s kristalom 32 MHz in:

| Pin | Št. (QFN28) | |
|---|---|---|
| PB11, PB10 | 12, 13 | USB D+, D- |
| PB22 | 17 | tipka BOOT na GND |
| PB23 | | tipka RST na GND |
| PA8 | 6 | lučka, sveti ob nizkem nivoju |
| PA12, PA13 | 28, 27 | SWIO s pull-up uporom, SWCLK |

Lučko in tipko RST lahko izpustiš; vse se da nastaviti tudi [po USB](#brez-tipk).

</details>

## 2. Prenos firmwara

Namesti [Git](https://git-scm.com) in prenesi repozitorij s podmodulom:

```powershell
git clone --recurse-submodules https://github.com/VooDooSi/ch573-link.git
cd ch573-link
```

Pripravljen firmware je [`dist/ch573-link.bin`](../dist/ch573-link.bin), za programator in za vmesnik. Nadaljuj s korakom 3.

<details>
<summary>Lasten prevod</summary>

1. Namesti Python, make in RISC-V GCC, glej [namestitev ch32fun](https://github.com/cnlohr/ch32fun/wiki/Installation).
2. Prenesi knjižnico WCH za Bluetooth. Je zaprta, zato ni del repozitorija:

   ```powershell
   python get_wch_ble.py
   ```

   Skripta vzame paket CH573EVT 2.4 iz kopije na GitHubu in ga preveri. Če te kopije ni več, prenesi paket s strani
   [wch-ic.com](https://www.wch-ic.com) in poženi `python get_wch_ble.py CH573EVT.ZIP`.
3. Poženi `make`. Rezultat je `firmware/main.bin`; `flash.ps1` potem vzame tega namesto pripravljenega.
   `make dist` zamenja tudi pripravljenega.

</details>

## 3. Nalaganje na modul

Na USB imej samo en modul. Prvič:

1. Drži **BOOT** in priklopi USB, nato tipko spusti.
2. Z [Zadigom](https://zadig.akeo.ie) namesti gonilnik WinUSB za bootloader: izberi napravo `4348:55E0` ali `1A86:55E0` in nato WinUSB.
   Potreben je enkrat za vsak USB priključek in samo za nalaganje.
3. Poženi:

   ```powershell
   .\flash.ps1
   ```

Na koncu izpiše `Done, the module answers. Role: programmer.` Če bootloaderja ne najde, odklopi USB in ponovi
z držano tipko BOOT.

Nato na kratko pritisni **RST**. Če se modul **ne** zažene znova (lučka ne utripne), je pripravljen za seznanjanje. Če se zažene znova,
enkrat izklopi reset na tem pinu: drži BOOT, priklopi USB in poženi `.\ch32fun\minichlink\minichlink.exe -C isp -D`.

Pozneje zadošča samo `.\flash.ps1`, brez tipke BOOT. Vloga, ime in ključ ostanejo.

## 4. Uporaba po USB

V vsakem novem oknu enkrat nastavi pot:

```powershell
$m = ".\ch32fun\minichlink\minichlink.exe"
```

| Kaj želiš | Ukaz |
|---|---|
| Preveriti vezavo; izpiše `Detected CH32V003` | `& $m -C funprog -i` |
| Shraniti flash čipa | `& $m -C funprog -r backup.bin flash 16384` |
| Zapisati `main.bin` in ga zagnati | `& $m -C funprog -w main.bin flash -b` |
| Gledati izpis čipa (`printf`) | `& $m -C funprog -T` |
| Zagnati strežnik GDB | `& $m -C funprog -G` |

`minichlink` vzame prvi modul, ki ga najde, zato imej na USB samo enega. Za več modulov hkrati potrebuješ
[popravek](reference.md#patch-for-minichlink), ki modul izbere po imenu.

## 5. Brezžično z vmesnikom

1. Na drugi modul naloži firmware kot v [koraku 3](#3-nalaganje-na-modul).
2. Spremeni ga v vmesnik: tipko **BOOT** drži 5 s, da lučka ostane prižgana, nato jo spusti. Modul se znova zažene in lučka utripne
   **dvakrat**.
3. Programator odklopi z računalnika in mu daj napajanje. Vmesnik pusti na USB.
4. Na obeh 2 s drži tipko **RST**. Obe lučki utripata.
5. Ko lučka vmesnika ostane prižgana, sta seznanjena. Traja nekaj sekund in je potrebno samo enkrat.

Zdaj gredo vsi ukazi iz [koraka 4](#4-uporaba-po-usb) prek vmesnika, brez sprememb.

Vmesnik se poveže ob prvem ukazu in programator sprosti po minuti brez ukazov. Njegova lučka sveti, dokler je povezan.

### Brez tipk

Vlogo in ključ lahko nastaviš tudi po USB:

1. Na USB samo drugi modul: `& $m -X role:dongle -- -C funprog`. Vloga `programmer` ga spremeni nazaj.
2. Na USB samo vmesnik: `.\pair.ps1 miza`
3. Na USB samo programator: `.\pair.ps1 miza`, isto ime.
4. Programatorju daj napajanje, vmesnik priklopi na USB. Lučka vmesnika zasveti.

`miza` je ime po tvoji izbiri: a-z, 0-9 in -, do 16 znakov. Skripta hrani ključe v `ch573-keys.conf`; shrani si kopijo in je ne objavi.
Zamenja ime in ključ, ki ju je programator imel, zato njegove druge naprave seznani znova.

### Več programatorjev ali vmesnikov

- Vmesnik shrani do 8 programatorjev in uporablja zadnjega seznanjenega. Izbira ali odstranitev:

  ```powershell
  & $m -X use:miza -- -C funprog
  & $m -X del:miza -- -C funprog
  ```

- Programator lahko seznaniš s poljubnim številom vmesnikov in brskalnikov, z enim za drugim. Naenkrat dela z enim.
- Za seznanjanje naenkrat odpri samo en programator.

## 6. Brezžično iz brskalnika

Stran **[voodoosi.github.io/ch573-link](https://voodoosi.github.io/ch573-link/)** posodobi programator, kaže izpis čipa in ga resetira. Programov v čip **ne** zapisuje; za to
uporabi `minichlink`.

Potrebuješ Chrome ali Edge na računalniku ali Chrome na Androidu. Na iPhonu ne dela. Brez interneta odpri
isto stran z diska, [`index.html`](../index.html). Programator mora imeti firmware 1.2 ali novejši.

1. Programatorju daj napajanje in odpri stran.
2. Klikni **Connect** in na seznamu izberi programator.
3. Stran prosi za tipko: na programatorju 2 s drži **RST**. Časa imaš eno minuto.
   Brez tipke: programator pusti na USB in poženi `& $m -X pair -- -C funprog`.
4. Stran izpiše **Connected**. Ključ ostane v tem brskalniku, zato naslednjič zadoščata koraka 1 in 2.

| Gumb na strani | |
|---|---|
| **Update programmer** | posodobi programator; prej na stran spusti `dist/ch573-link.bin`. Vloga, ime in ključ ostanejo |
| **Start console** | kaže izpis čipa brez reseta; v vrstico spodaj lahko vpišeš besedilo zanj |
| **Reset**, **Halt**, **Resume** | resetira, ustavi, nadaljuje čip |
| **Chip info** | vrsta, ID in zaščita branja čipa |

Na koncu klikni **Disconnect**: dokler je stran povezana, vmesnik ali drug brskalnik programatorja ne najde.

Stran najde samo programatorje. Vmesnik posodobi [po USB](#8-posodobitev).

## 7. Brezžično z Bluetoothom računalnika

Brez vmesnika, s Pythonom in skripto `ble_bridge.py`:

1. Namesti knjižnico: `pip install bleak`
2. Na USB naj bo samo programator. Daj mu ime in ključ: `.\pair.ps1 miza`
3. Odklopi ga, daj mu napajanje in zaženi most. Pusti ga teči:

   ```powershell
   python ble_bridge.py miza
   ```

4. Ko izpiše `Ready`, v drugem oknu uporabljaj ukaze iz [koraka 4](#4-uporaba-po-usb) in spredaj dodaj `-c ws://127.0.0.1`:

   ```powershell
   & $m -c ws://127.0.0.1 -C funprog -i
   ```

Most uporablja vrata 80 tega računalnika. Za izpis čipa (`-T`) prek mostu je potreben [popravek](reference.md#patch-for-minichlink).

## 8. Posodobitev

Najprej nov firmware prevedi z `make`. Vloga, ime in ključ vedno ostanejo.

| Način | Za | |
|---|---|---|
| USB | oba | na USB samo ta modul, nato `.\flash.ps1` |
| Brskalnik | programator | [korak 6](#6-brezžično-iz-brskalnika), **Update programmer** |
| Vmesnik, potreben [popravek](reference.md#patch-for-minichlink) | programator | `& $m -X ota:dist/ch573-link.bin -- -C funprog` |
| enako | sam vmesnik | `& $m -X ota-dongle:dist/ch573-link.bin -- -C funprog` |

Po Bluetoothu traja približno pol minute. Če se prenos prekine, stari firmware dela naprej. Če nov firmware ne dela, poti nazaj ni: naloži ga
po USB z držano tipko BOOT.

## 9. Razhroščevanje z GDB

Strežnik zaženi z `& $m -C funprog -G`, nato v drugem oknu:

```powershell
riscv64-unknown-elf-gdb main.elf -ex "set osabi none" -ex "target remote :3333"
```

- Končaj z `delete` in `detach`. Prekinitvene točke se zapišejo v flash čipa; če GDB samo zapreš, ostanejo tam.
- Na CH32V003 se flash v GDB začne na naslovu 0; `0x08000000` zavrne.
- Nespremenjeni `minichlink` kaže napačne registre; to odpravi [popravek](reference.md#patch-for-minichlink).

## Tipki in lučka

| Tipka | Drži jo | |
|---|---|---|
| RST/B23 | 2 s | odpre seznanjanje za 30 s, za eno napravo |
| BOOT/B22 | 5 s med delovanjem; spusti, ko lučka ostane prižgana | zamenja vlogo programator ↔ vmesnik; imena in ključi ostanejo |
| BOOT/B22 | medtem ko priklopiš USB | zažene bootloader za nalaganje |

| Lučka | |
|---|---|
| po zagonu utripne enkrat / dvakrat | modul je programator / vmesnik |
| hitro utripa | odprt za seznanjanje |
| nato sveti 2 s | seznanjanje je uspelo |
| sveti, vmesnik | povezan s programatorjem |
| sveti, medtem ko držiš BOOT | spusti tipko: vloga se zamenja |

## Če ne dela

**Nalaganje in USB**

| Težava | Naredi to |
|---|---|
| `flash.ps1`: `No bootloader on USB` | BOOT drži, še preden priklopiš USB. |
| `flash.ps1`: `The bootloader is there but does not answer` | Z Zadigom namesti WinUSB za ta USB priključek ali uporabi tistega, s katerega si že nalagal. |
| `flash.ps1`: `Debug is enabled` | Drži BOOT, priklopi USB in enkrat poženi `& $m -C isp -n`. Vklopi tudi zaščito branja modula. |
| `Could not initialize funprog programmer` | Modul ni na USB ali pa ga uporablja drug `minichlink` (odprt izpis ali GDB). |

**Ciljni čip**

| Težava | Naredi to |
|---|---|
| Modul je najden, čip pa ne | Preveri napajanje čipa, skupni GND, SWIO na A12 in pull-up upor 10 kΩ med A12 in 3V3. |
| `Could not communicate with chip` po 4 s, z vmesnikom | Programator nima napajanja, je predaleč ali pa ga uporablja druga naprava: na odprti spletni strani, tudi na telefonu, klikni **Disconnect**. |

**Seznanjanje**

| Težava | Naredi to |
|---|---|
| Tipka RST modul znova zažene | Izklopi reset na njenem pinu, glej konec [koraka 3](#3-nalaganje-na-modul). |
| Lučki utripata 30 s in nič se ne zgodi | Oba morata biti odprta hkrati, eden mora biti programator in drugi vmesnik, drug programator ne sme biti odprt. Vmesnik z 8 programatorji je poln. |
| Prej je delalo, zdaj lučka vmesnika ne zasveti | Programator je dobil drug ključ. Seznani ju znova. |

**Brskalnik**

| Sporočilo | Naredi to |
|---|---|
| Programatorja ni na seznamu | Uporablja ga druga naprava: na drugi strani klikni **Disconnect**, pri vmesniku počakaj minuto brez ukazov. |
| `This browser has no Web Bluetooth` | Uporabi Chrome ali Edge. |
| `Nobody held the button` | Znova klikni **Connect** in RST drži polni 2 s, da lučka začne utripati. |
| `The programmer does not hand over its key` | Firmware je starejši od 1.2. Enkrat ga posodobi po USB. |

**Most**

| Sporočilo | Naredi to |
|---|---|
| `programmer … not found` | Preveri ime, napajanje programatorja in ali je Bluetooth vklopljen; zapri drug most ali počakaj, da ga vmesnik sprosti. |
| `no key for …`, `has another key` | Ponovi [korak 7](#7-brezžično-z-bluetoothom-računalnika) od točke 2 naprej. |
| Ne zažene se | Vrata 80 uporablja drug program. |
