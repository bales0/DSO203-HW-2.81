# DSO203 HW 2.81 – zadání pro Codex

**Účel:** Opravit matematické a systémové chyby při měření a zvýšit odolnost kontroly napětí baterie při kalibraci, bez zhoršení schopnosti dokončit kalibraci na reálném HW 2.81.

Repozitář: https://github.com/bales0/DSO203-HW-2.81

Referenční audit: `main`, commit `64542ac448868a3dabe7eec75aff1b6654696b52` (22. 10. 2026, `final release`). Před zahájením ověř aktuální HEAD; pokud se liší, ověř všechna níže uvedená zjištění proti aktuálnímu kódu. Řádky odkazují na referenční commit, nikoli nutně na aktuální stav.

## 0. Závazný režim práce – souhlas před každou úpravou

**Bez výslovného souhlasu uživatele nesmíš upravovat žádný soubor projektu, generovat nebo nahrazovat artefakty v repozitáři, měnit testy, konfiguraci, binárky, vytvářet commity ani provádět flashování.** Toto zadání samo o sobě není souhlas s implementací.

1. Nejprve proveď pouze čtecí audit, `git status`, identifikaci HEAD a existujících lokálních změn. Nevracej uživatelovy změny.
2. Pro každou etapu samostatně předlož zjištění, důkaz chyby (ideálně minimální reprodukční příklad), přesný návrh změn, dotčené soubory, rizika a plán testování. Rozliš potvrzenou chybu, podezření a vlastnost původního řešení.
3. **Zastav se a výslovně požádej o souhlas s konkrétní etapou.** Teprve po výslovném souhlasu ji implementuj. Souhlas s jednou etapou neplatí pro další etapu ani pro rozšíření rozsahu.
4. Po schválené etapě proveď dohodnuté testy, zkontroluj diff, sděl výsledek, zbývající rizika a změnu FLASH/RAM. Před jakoukoli další opravou, včetně neočekávané opravy nalezené při testování, znovu požádej o souhlas, pokud není součástí výslovně schváleného rozsahu.
5. Před zápisem commitu, změnou binárek, formátu dat, FPGA, BIOSu, flashováním nebo pushem je nutný samostatný souhlas. Neprováděj automatický push.

Je dovolena čtecí analýza zdrojů a historie, matematická kontrola a neinvazivní reprodukce mimo pracovní strom. Před buildem či testem, který zapisuje do pracovního stromu, vyžádej souhlas. Pokud schválení nebylo uděleno, pokračuj pouze v analýze a neprováděj žádné změny projektu.

## 1. Nepřekročitelné požadavky a HW kontext

Na HW 2.81 se v určitých rozsazích objevovalo výrazné rušení. V minulosti bylo obtížné kalibraci vůbec dokončit; současné kompromisy filtrace, časování, DAC a mezí byly zavedeny z praktických důvodů. Nejde o nový návrh kalibračního algoritmu.

- Zachovej samostatnou absolutní kalibraci Normal A a B v osmi rozsazích a relativní kalibraci ADC B na analogové cestě A v režimu 144 MS/s. ADC A využívá kalibraci Normal. Zachovej pomalé SEPARATE snímání při DC kalibraci, společný DAC A v cestě 144 a dosavadní charakterizaci DAC při ZERO a DC REF.
- Zachovej robustní histogram/MAD, toleranci rušení, ořezávání odlehlých vzorků, kontroly rails/burst, bias, time slices, počet stabilních bloků, limity offsetu, gainu, linearity a stávající opakování. Aktuálně například 4096 vzorků/blok, 3 stabilní bloky, tolerance DAC ±2 ADC kroky, stabilita offsetu 1 krok, 4 pokusy, 300 ms ustálení, 2 s timeout ADC capture. Přesné hodnoty ověř v HEAD.
- **Neměň numerické tolerance ADC ani offsetu, algoritmus odhadu DC, timeout snímání ADC, kalibrační UI ani kalibrační postup mimo výslovně schválenou úpravu kontroly baterie.** Případné návrhy na změnu tolerancí odlož jako samostatnou neimplementovanou položku.
- Nezaměňuj rušení vzorků ADC A/B za změnu baterie měřenou interním ADC3. Změny v kontrole baterie nesmějí změnit podmínky akceptace bloků ADC A/B.
- Zachovej stávající WPT/WPB, CRC, generace, rollback a kompatibilitu existujících platných kalibrací. Nevyžaduj novou kalibraci kvůli opravě matematických vzorců. Bez samostatného souhlasu neměň formát CFG/BUF/CSV ani serializaci WPT/WPB.
- Zachovej funkčnost Normal, 144, HOLD/RUN, AUTO/NORMAL/SINGLE, alternativní trigger A/B, X-Y, chart, oversampling, kurzory, FFT, matematické kanály a exporty. Pokud některý režim vyžaduje zvláštní převod, výslovně ho popiš.
- DSO203 má omezenou FLASH a RAM. Nevytvářej druhý akviziční buffer, nepřidávej dynamické alokace, rozsáhlou diagnostiku ani nové závislosti. Používej přiměřeně široké celočíselné mezivýsledky a optimalizuj hot paths; neaplikuj 64bit dělení na každý vzorek bez vyhodnocení výkonu.
- Neřeš nesouvisející UI, reorganizaci projektu, nové funkce, změny FPGA/BIOS nebo rozsáhlý refactoring.

## 2. Etapa A – matematický audit a jednotný převod Normal

### 2.1 Ověř referenční model

Zdroje: `WildcatV6_6/UnifiedCal.c` (CalNative_Correct, Uncorrect, Threshold, Gain, GroundRange), `Process.c` (A_Posi/B_Posi, zpracování vzorků, Send_Data), `Menu.c` (Display_Value), `Files.c` (CSVdata).

V aktuálním kódu má `A_Posi`/`B_Posi` význam fyzické nuly v souřadnicích `raw - ADCoffset`, nikoli zobrazovací polohy YPOS. Příklad z auditu:

```c
A_Posi = _1_posi - native_delta_y[0] - Ka1[_A_Range];
V[A] = CalNative_Correct(V[A], A_Posi,
                         InvertA ? -Ka1[_A_Range] : Ka1[_A_Range],
                         Ka2[_A_Range]);
```

Nejdříve ověř konvence znamének pro každý spotřebitel dat a pro předem invertované vzorky. Neprováděj slepou náhradu všech výskytů A_Posi/B_Posi; některé musí nadále reprezentovat fyzickou nulu.

Pro základní Normal model, při `Y = YPOS záznamu`, `Z = Ka1/Kb1`, `G = Ka2/Kb2 (Q10)`, `O = ADCoffset záznamu`, `R = raw ADC`, ověř následující vztahy:

```text
raw_zero = O + Y - Z
raw_delta = R - raw_zero
corrected_delta_q10 = raw_delta * G
signed_delta_q10 = invert ? -corrected_delta_q10 : corrected_delta_q10
voltage_uV = signed_round(signed_delta_q10 * scale_uV_per_code * probe / 1024)
trace_y = Y_display + signed_round(signed_delta_q10 / 1024)
```

Při vypnuté amplitudové kalibraci podle stávajícího významu CalFlag používej nominální gain 1024, pokud bylo potvrzeno, že tak má daný spotřebitel fungovat. Nulová korekce zůstává zachována. Pokud historicky CalFlag záměrně ovládá pouze zobrazení a nikoli metry, neměň uživatelskou semantiku bez souhlasu; předlož varianty.

Pokud je vstup do konkrétní funkce již invertován kolem `Y-Z`, nesmí být invertován podruhé. Pro takový vzorek je odchylka od fyzické nuly již se správným znaménkem. Zaokrouhluj symetricky, až na hranici výstupu, a používej 64bit mezivýsledky tam, kde hrozí přetečení (zejména µV, x10, součty čtverců). Nepoužívej ořez na zobrazovací oblast pro fyzikální výpočty.

### 2.2 Konkrétní chyby k opravě po schválení

- Vykreslení Normal (`Process.c`, cca 1273–1276, 1816–1878): korekce gainu musí být provedena vzhledem ke skutečné nule. Současné volání `CalNative_Correct` s fyzickou nulou místo YPOS může posunout nulu o přibližně `Z*(G/1024-1)` u neinvertovaného průběhu. Ověř také interpolační vzorky, oversampling a CalFlag=0.
- Inverze (`Process.c`, cca 1483–1530, `Menu.c`, cca 400–500): pokud byl vzorek invertován již kolem fyzické nuly, další obrácení znaménka nulové korekce ve VDC/MIN/MAX přidává systematickou chybu. U VPP se konstantní offset může vyrušit, ale rozdílné zaokrouhlení krajních hodnot zůstává. Ověř všechny metry, neoznačuj VPP automaticky za stejně chybný jako VDC.
- VDC, MIN/MAX, VPP, RMS: používej konzistentní nulový bod, gain, rozsah, inverzi a probe factor; zohledni existující MinTresh, peak hold a způsob průměrování. U průměru neprováděj předčasné celočíselné zaokrouhlení na celé ADC kroky, pokud lze využít existující součty bez významného navýšení nákladů.
- Ověř, zda ořez `V[A/B] >= -15` či `Ch[A/B] >= 0` před statistikami neztrácí platné raw vzorky. Odděl omezení pro LCD od měřicích dat, ale zachovej stávající validitu FIFO, clip indikaci, oversampling a chování při přebuzení. Nevyhlašuj přesnou hodnotu mimo fyzicky měřitelný rozsah.
- CSV (`Files.c`, cca 953–965 a 1106–1128): napěťový export a metry musí používat stejný převod ze stejného záznamu. Prověř rovněž režim exportu surových/obrazových hodnot s digitálními kanály. Neměň jeho datové schéma nebo význam sloupců bez souhlasu.
- Prověř návaznost na FFT, alarmy, kurzory a A+B/A−B. Neprováděj plošnou změnu FFT nebo math algoritmů, pokud není prokázána chyba kalibračního převodu. Rozdílné rozsahy a sondy pro math vyhodnoť podle existující dokumentované semantiky.

### 2.3 Trigger a časová měření

Zdroje: `Main.c` cca 628–652, `Process.c` Update_Trig, UpdateTLevels, interpolace triggeru, `UnifiedCal.c` CalNative_Threshold/Uncorrect, `Menu.c` ClockAdjust.

Automatický trigger v Main.c aplikuje gain na minimum, ale ne na celý rozdíl min–max. Urči procentuální pozici ve fyzické/raw oblasti, pak proveď jednotný převod do zobrazovací oblasti, nebo použij ekvivalentní výpočet v korigovaných hodnotách. Ověř inverzi (včetně volby hrany), A/B, režimy AUTO, manuální trigger a saturaci mezí ADC. Příklad: raw min 50, max 150, 50 %, G=1280 => přírůstek v korigovaném prostoru 62,5 místo 50.

Pro inverzní převod triggeru se musí obnovit správný raw kód včetně O, Z, Y a gainu. Ověř round-trip na reprezentovatelných hodnotách (v rámci kvantizace), správné ošetření mezí a soulad s hardwarovou úrovní triggeru. Případný vliv CalFlag nejprve zdokumentuj.

Prověř shodu časových metrik (f, perioda, duty, TH/TL) a znaménka PPM Normal a 144. Při kladné PPM (rychlejší hodiny) má při stejném počtu vzorků vypočtená frekvence vzrůst a čas klesnout. Oprav pouze prokazatelnou nekonzistenci, nikoli celý časový algoritmus.

### 2.4 RMS při oversamplingu

`Process.c` cca 1600–1662: FPGA OS používá kvadrát průměru absolutních hodnot minima a maxima. Pro blok s 0 V a 2 V vyjde 1 V namísto 1,414 V. Z pouhých extrémů nelze přesný RMS rekonstruovat; ani průměr jejich čtverců není obecně RMS všech vzorků.

- Normální ne-OS RMS ověř proti přímému součtu čtverců fyzikální odchylky od nuly, včetně DC složky a inverze.
- U SW OS zjisti, zda jsou původní vzorky v okamžiku agregace dostupné a zda lze bez velké paměti či poklesu výkonu akumulovat správný součet čtverců. Předlož varianty a náklady; implementuj jen po schválení.
- U FPGA OS zachovej dosavadní funkci, pokud skutečný RMS není dostupný. Navrhni označení aproximace nebo omezení dostupnosti metru jako samostatnou změnu ke schválení. **Neimplementuj FPGA změny ani nevydávej odhad za přesné RMS.**

### 2.5 Kontrolní vektory (bez HW, syntetické)

Při Y=100, Z=10, O=40, G=1280, scale=2000 µV/krok, probe=1:

| R | Inverze | Fyzikální delta v korigovaných krocích | Napětí | Y trace (sym. zaokrouhlení) |
|---:|:---:|---:|---:|---:|
| 130 | ne | 0 | 0 µV | 100 |
| 130 | ano | 0 | 0 µV | 100 |
| 150 | ne | +25 | +50000 µV | 125 |
| 150 | ano | -25 | -50000 µV | 75 |
| 110 | ne | -25 | -50000 µV | 75 |
| 110 | ano | +25 | +50000 µV | 125 |

Pro sekvenci raw [110,130,150,130] bez ořezu a deadband: MIN=-50000 µV, MAX=50000 µV, VPP=100000 µV, VDC=0, RMS≈35355 µV (v toleranci odpovídající dokumentované kvantizaci výsledku). Ověř také záporné Z, nenominální gain pod 1024, jiné YPOS/ADCoffset, obě sondy, hodnoty u rails, rozdílné koeficienty A/B a krajní kalibrační hodnoty.

## 3. Etapa B – konzistence kalibrace a akvizičních dat

Tato etapa je nezbytná pro konzistenci měřicích výsledků při změně kompenzace; nezasahuje do získávání kalibrace. Samostatně vyžádej souhlas.

Zdroje: `Process.c` cca 1099–1175, 2895–2947; `Main.c` cca 434–442; `Scope144.c` Position/Select/Runtime; `Wildcat144.c` cca 790–897; `Frame144.c`.

- Normal při změně baterie >40 mV mění koeficienty i fyzický DAC. Ověř, zda přitom nejsou staré či částečně přepsané vzorky vyhodnoceny novou kalibrací a zda se aktualizuje trigger. Limit 40 mV běžného měření nyní neměň.
- Pokud je potřeba, navrhni malý neměnný snapshot kalibrace pro dokončený záznam, nikoli nový datový buffer. Musí pokrýt alespoň nulu, gain, YPOS při snímání, ADCoffset, rozsah a potřebné vlastnosti záznamu pro všechny relevantní spotřebitele. Změna prezentační inverze/sondy v HOLD nesmí zpětně změnit fyzické akviziční parametry; zachovej uživatelský význam prezentačních operací.
- Synchronizuj změnu DAC/koeficientů a přepočet triggeru na bezpečnou hranici akvizice, případně zneplatni smíšený záznam a obnov akvizici. Nezměňuj data HOLD ani nevyžaduj další dlouhé prodlevy bez důkazu z HW. Zkontroluj RUN, HOLD, pomalý SCAN, alternativní trigger A/B a oversampling.
- Normal vybírá kompenzační profily s ostrými podmínkami >2800 a <5200 a pouze pokud Hi > Lo. 144 podporuje krajní hodnoty i obrácené pořadí. Normal navíc částečně odvozuje platnost profilu z `Scope144_NativeProfiles` (platnosti 144). Navrhni jednotnou politiku výběru (jeden/dva/žádný validní profil, obrácené nebo shodné napětí, clamp mimo rozsah) bez směšování koeficientů Normal B a B144. Neodvozuj platnost Normal z platnosti B144. Pokud stávající formát neumožňuje bezpečně odlišit naměřený a výchozí Normal profil, nehádej; předlož kompatibilní variantu a vyžádej souhlas.
- Používej 2800 a 5200 mV konzistentně včetně hranic, pokud jsou podle existující kalibrace platné. Neprováděj automatické přeznačení profilů na disku. Ověř výsledky se staršími WPT/WPB a jediným profilem.
- Režim 144 již používá vlastní `Frame144.calibration`. Zachovej ho. Pouze ověř shodu převodu, časových údajů a triggeru. Dynamické korekce fáze ADC a změny analogového časování jsou mimo rozsah.

## 4. Etapa C – kontrola napětí baterie při kalibraci

Samostatně vyžádej souhlas s návrhem filtrace a přesnými limity ještě před implementací. Hodnoty níže jsou pracovní návrh, nikoli ověřené HW parametry.

### 4.1 Současný mechanismus a rizika

Zdroje: `UnifiedCal.c` Supply/Capture/Ground/Reference/Step; `inc/UnifiedCal.h`; `Calibrat.c` Calibrat_SupplyTick/SupplySnapshot/Battery/Save; `Interrupt.c` TIM3_IRQHandler; `SYS_V1.64_AlterBIOS/src/BIOS.c` V_BATTERY.

- Napětí se získává z interního ADC3 procesoru (`ADC3_DR*1400/1024`), nikoli přímým měřením stabilizované analogové napájecí větve. Převody probíhají přibližně 1x/s. Výsledek může být ovlivněn rušením/reference ADC3 a změnou odběru.
- Současný limit driftu je ±200 mV vůči pevné referenci dané fáze; dvě nevyhovující čerstvé konverze stejné kategorie mohou vyvolat chybu 14. Stáří vzorku 1,5 s, timeout 3 s. Opakované čtení stejného DR nesmí být považováno za další konverzi.
- ZERO a REF mají vlastní neměnné referenční hodnoty; postupně lze akceptovat i celkový drift 400 mV při 200 mV v každé fázi. Nejde o důvod ke slepému zpřísnění, ale o důvod rozlišit krátký výkyv, stabilní změnu fáze a skutečný dlouhodobý drift.
- Ověř integraci latch/snapshot, EOC, přetečení DWT CYCCNT a sequence, USB a retry. Zachovej zrušení K4, watchdog/IRQ obsluhu, USB mode check, neměnné baseline a ochranu proti ukládání neplatné kalibrace.

### 4.2 Navrhovaná implementace (podléhá schválení)

| Parametr | Aktuálně | Pracovní návrh |
|---|---:|---:|
| Filtr ADC3 | jednotlivé konverze + potvrzení | klouzavý medián 5 skutečně nových konverzí |
| Varování driftu | není oddělené | ±200 mV (neblokující) |
| Limit potvrzeného driftu | ±200 mV | přednostně nejprve ověřit filtr při ±200 mV; kandidát ±300 mV po schválení |
| Potvrzení driftu | 2 konverze | 3 po sobě jdoucí nové filtrované výsledky mimo limit |
| Stáří konverze | 1,5 s | kandidát 2,5 s |
| Timeout Supply | 3 s | kandidát 8 s, s omezeným čekáním |
| Absolutní rozsah | 2800–5200 mV | zachovat včetně hranic |
| Kontrola změny USB | ano | zachovat, bez potlačení mediánem |

Navrhni způsob získávání pěti vzorků průběžně v rámci existujícího 1Hz měření a zpracování mimo IRQ. Není žádoucí čekat pět sekund před každým bodem ani restartovat filtr při každém volání Supply. Pokud se používá ISR k uložení malého kruhového bufferu, ISR má zůstat krátká; výpočet mediánu mimo ISR, konzistentní snapshot, žádné dynamické alokace. Pokud se čtou pouze jednotlivé latched vzorky v hlavní smyčce, prověř ztrátu sekvencí během capture a při čekání uživatele; nepředstírej, že přeskočené sekvence byly změřeny filtrem.

- Bootstrap filtru: před stanovením baseline ZERO vyčkej na dostatečný počet čerstvých vzorků. Nezapočítávej opakovaně poslední vzorek. Při překročení limitu nevytvářej automaticky novou baseline. Filtrované napětí musí být dostupné po celou kalibraci, nikoli až při stisku K2.
- Před zahájením/závěrem capture ověř stabilitu napájení. Při přechodném podezření pozastav zahájení dalšího kalibračního bodu a vyčkej na zotavení; neukládej kandidáta pořízeného v prokazatelně nevyhovujícím intervalu. Pokud už byl bod získán během nestability, opakuj jen potřebný bezpečný krok nebo fázi podle dosavadního retry modelu. Po čistém zotavení nevyžaduj automaticky celou novou kalibraci.
- Medián nesmí maskovat změnu USB, zastavení ADC3 nebo dlouhodobé překročení absolutních mezí. Zachovej samostatný rychlý guard absolutních mezí (nejvýše stávající potvrzování dvěma čerstvými konverzemi; jediný špičkový vzorek může být odmítnut jako transient). Předem stanov priority příčin a jednoznačné rozhraní mezi transient, drift, absolute, stale, USB a cancel.
- Stáří určuj podle poslední skutečné konverze, nikoli podle času výpočtu mediánu. Po přerušení přísunu obnov okno filtru z nových vzorků. Sticky expiry a wrap-safe časování musí fungovat i po dlouhém čekání uživatele. Nepoužívej neomezené busy-wait smyčky při nefunkčním ADC nebo časovači. Zachovej reakci na K4.
- Počet potvrzení driftu zvyšuj jen při nové konverzi/filtrovaném výsledku, nikoli při opakovaném volání Supply. Při návratu do normálu vynuluj počítadlo. Potvrzovací dobu a timeout navrhni společně: medián 5 a 3 potvrzení při 1Hz obvykle potřebují až přibližně 5 nových konverzí od skokové změny, plus rezervu na bootstrap. Timeout nesmí předčasně ukončit oprávněné čekání a zároveň musí zůstat konečný.
- ZERO a REF baseline zachovej neměnné při retry. Navrhni také celkový guard od ZERO do SAVE. Nezaváděj bez souhlasu přísný nový globální limit, který by v praxi zhoršil dokončitelnost. Kandidát: varování při celkovém driftu >200 mV a hard limit ±300 mV od ZERO po HW ověření; alternativou je bezpečné pozastavení s návratem k původnímu napětí. Výběr musí být výslovně schválen.
- Při SAVE vyžaduj novou, čerstvou, stabilní a přijatelnou konverzi/filtrovanou hodnotu; zachovej současný význam uloženého napětí jako aktuální ověřené napětí profilu. Nepřepisuj kalibrační metadata během transientu ani z posledního neaktuálního vzorku. Změna významu uloženého napětí vyžaduje samostatný souhlas.
- Není třeba přidávat nové obrazovky. Použij existující chybu 14 a stávající diagnostický panel; pokud je nutné zobrazit stav čekání nebo varování, navrhni minimální úpravu UI a vyžádej souhlas. Bez samostatného souhlasu nezvyšuj logování.

### 4.3 Regresní testy kontroly baterie

Rozšiř existující `test_unified_cal.c` (SupplyTests), `test_cal_ui.c`, případně relevantní host testy, teprve po schválení změn testů. Testy musí modelovat skutečné nové 1Hz konverze, ne počet pollů.

- Stabilní napětí, bootstrap, mnoho opakovaných pollů stejné sequence, dlouhé čekání uživatele. Nezvyšuj počet fyzických konverzí ADC3.
- Jeden i dva krátké výkyvy (např. baseline 3900, 3650, 3670, následně 3890–3910 mV). Po rozběhu mediánu nesmí tato sekvence sama vyvolat chybu 14; kandidát musí zůstat konzistentní.
- Tři potvrzené filtrované výsledky mimo schválenou mez: pozastavení a případně chyba 14; žádný zápis. Ověř obě znaménka a hranice L-1/L/L+1 (L = schválený drift limit; přesná rovnost je povolena).
- Pomalý drift napříč ZERO/REF/SAVE a opakování po chybě; baseline se nesmí potichu přepsat. Test kumulace např. 4000→3800→3600 mV podle schváleného globálního guardu.
- Absolutní hranice 2799/2800/5200/5201 mV; krátké rušení vs. trvalý stav; USB změna i při platném mediánu, stale ADC3, přeskočená sequence, DWT wrap, dlouhé zastavení, K4 v každé čekací fázi, retry.
- Oba napájecí profily, stávající rollback při chybě ukládání, žádné neplatné nebo předčasné uložení.
- Ověř zachování všech dosavadních testů numerických bran ADC A/B, robustní filtrace a DAC. Případné aktualizace očekávání SupplyTests vysvětli a testy nezjednodušuj jen proto, aby prošly.

## 5. Etapa D – závěrečné ověření (po samostatném souhlasu s případnými opravami)

### Automatické testy

- Ověř aktuální testovací infrastrukturu. Audit referenčního commitu našel v `tests/wildcat144/run.ps1` odkazy na 15 chybějících C souborů (např. `test_normal_trigger.c`, `test_unified_model.c`, `test_dual_response.c`). Prověř aktuální `run_available.ps1`, nepřepisuj ani nemaž testy bez souhlasu. Použij existující spustitelný runner, pokud odpovídá HEAD, a uveď přesný rozsah testů. Oprava zastaralého runneru je samostatný návrh, nikoli automatická součást tohoto zadání.
- Využij `test_unified_cal.c`, `test_cal_ui.c`, `test_native.c`, `test_measure_passes.c`, `test_scope.c`, `test_scope_files.c` a další skutečně dostupné relevantní testy. Nové testy musí ověřovat chování produkčních funkcí, nikoli pouze duplicitní implementaci vzorce v testu.
- Vytvoř po souhlasu regresní testy konkrétních potvrzených chyb s nenulovým offsetem a nenominálním gainem. Ověř fail na původním kódu a pass po změně. Ověř časové údaje při PPM ±999/0 a přepínání režimů.
- Build cílových variant dle současných projektových skriptů, kontrola map/FLASH/RAM, stack a výkonnost zpracování. Zachovej stávající limity linkeru a cílových artefaktů. Nepovažuj host testy za náhradu HW testů. Nezapisuj release binárky bez samostatného souhlasu.

### Reálný HW 2.81 – předávací testy

| Test | Očekávaný výsledek |
|---|---|
| Stávající platná kalibrace po upgrade | Načtení bez migrace či nucené rekalibrace |
| ZERO A/B ve všech 8 rozsazích | Kalibrace dokončitelná i na dříve problematických rozsazích, bez zpřísnění tolerancí |
| REF a B144 ve všech rozsazích | Stejný nebo lepší praktický průběh, žádná změna kalibračního algoritmu |
| Uzemněný vstup, různá YPOS, inverze | Nula na správné pozici, DC hodnoty nezávislé na inverzi v rámci HW nejistoty |
| Kladné a záporné DC, sinus, obdélník | Konzistence VDC/MIN/MAX/VPP/RMS a CSV v rámci kvantizace a HW přesnosti |
| Trigger auto/manual, A/B, invert | Správná úroveň a hrana, bez skoků po změně kompenzace |
| RUN/HOLD a změna baterie | Žádná reinterpretace starých vzorků novými koeficienty |
| Normal↔144, oba napájecí profily | Funkční měření, nedochází ke ztrátě platných kalibračních dat |
| Baterie/USB, rušení, opakování | Žádné falešné ukončení krátkými špičkami, trvalá nestabilita blokuje uložení |
| K4 během čekání | Bezpečný cancel, návrat do měření, původní profil nedotčen |

Pro HW měření používej stabilní externí zdroj/reference a voltmetr odpovídající přesnosti. Zaznamenej u problematických rozsahů příčinu odmítnutí, dobu dokončení a výsledky staré i nové verze, pokud je lze bezpečně porovnat. Netvrď, že nové limity baterie jsou ověřené, dokud není znám vztah mezi indikovaným napětím ADC3 a skutečnou chybou analogového měření. HW flashování ani fyzické testy bez souhlasu neprováděj; připrav postup pro uživatele.

## 6. Výstup každé etapy

Před implementací: HEAD, zjištění, reprodukce, dotčené soubory a funkce, navržené řešení, změny testů, rizika HW, dopad na FLASH/RAM a jednoznačná otázka na souhlas.

Po implementaci: diff, seznam skutečně opravených chyb, seznam záměrně nedotčených částí, výsledky testů (včetně nespustitelných a důvodu), build a velikosti, kompatibilita kalibrace, případné nutné HW testy. Zastav se před další etapou.

**První odpověď Codexu má být pouze čtecí analýza a žádost o souhlas s první konkrétní etapou. Neprováděj předem žádnou úpravu projektu.**
