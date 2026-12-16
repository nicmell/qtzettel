# Table Tool — Specifica funzionale (approccio clean-room)

| Campo | Valore |
|---|---|
| Prodotto analizzato | Table Tool, editor di file CSV per macOS (repository pubblico `github.com/jakob/TableTool`) |
| Versione di riferimento | 1.2.1 (build 8); ultimo commit del ramo principale: novembre 2018 |
| Piattaforma | macOS, applicazione basata su documenti (una finestra per file) |
| Licenza dell'originale | MIT |
| Data del documento | 16 dicembre 2026 |
| Destinatari | Team di implementazione che **non** ha accesso al codice sorgente originale |

---

## 0. Come leggere questo documento

**Approccio clean-room.** Il documento descrive *che cosa* fa l'applicazione dal punto di vista di chi la usa: interfaccia, input, output, regole di trasformazione dei dati, condizioni di errore. Non contiene codice, pseudocodice ricalcato sul sorgente, nomi interni (classi, metodi, variabili, file), commenti né la struttura del progetto originale. Le etichette dell'interfaccia sono riportate tra virgolette perché fanno parte del comportamento visibile. I messaggi di errore sono descritti nel significato, non trascritti.

**Convenzioni**

- **RF-nn** — requisito funzionale normativo ("deve").
- **NC-nn** — nota di compatibilità: comportamento dell'originale probabilmente non intenzionale o discutibile. Chi reimplementa decide se replicarlo (compatibilità totale) o correggerlo. Sono raccolte nel §9.
- Negli esempi: `⇥` = tabulazione, `↵` = fine riga (LF), `␣` = spazio.
- "Formato" indica sempre l'insieme dei parametri CSV definiti nel §3.3.

---

## 1. Scopo e ambito

Table Tool è un editor CSV volutamente minimale. I file CSV prodotti da programmi diversi variano per separatore di campo, uso delle virgolette, carattere di escape, separatore decimale e codifica dei caratteri; l'applicazione assorbe queste differenze al posto dell'utente.

**Obiettivi del prodotto**

1. Aprire un file CSV riconoscendone automaticamente il formato, con possibilità di correggerlo a mano.
2. Mostrare e modificare il contenuto in una griglia (celle, righe, colonne).
3. Salvare nel formato del file oppure convertirlo in un formato diverso.

**Esplicitamente fuori ambito** (scelta di prodotto dichiarata dagli autori o assenza osservata): formule, formattazione di testo e celle, più fogli per documento, ordinamento, filtri, ricerca e sostituzione, stampa, preferenze dell'applicazione, localizzazione (l'interfaccia è solo in inglese).

---

## 2. Glossario

| Termine | Significato |
|---|---|
| Documento | Una tabella aperta in una finestra, associata o no a un file su disco. |
| Formato | Insieme di: codifica, separatore di campo, stile virgolette, separatore decimale, intestazione (§3.3). |
| Separatore di campo | Carattere che divide i valori di una riga. |
| Campo racchiuso | Valore delimitato da virgolette doppie `"` nel file. |
| Stile virgolette | Regola che stabilisce se i campi possono essere racchiusi e come si rappresentano le virgolette interne. |
| Intestazione | Opzione per cui la prima riga del file contiene i titoli delle colonne invece di dati. |
| Cella numerica | Cella il cui contenuto è stato riconosciuto come numero (§3.5). |
| Ordine visualizzato | Ordine delle colonne come appare nella griglia, dopo eventuali spostamenti dell'utente. |
| Stato di errore di lettura | Condizione di un documento il cui file non è stato interpretato completamente con il formato corrente (§5.4, §6). |

---

## 3. Modello dei dati

### 3.1 Documento

- **RF-01** Un documento è una sequenza ordinata di righe; ogni riga è una sequenza ordinata di celle.
- **RF-02** Le righe possono avere lunghezze diverse. Il numero di colonne mostrate è il massimo tra 1 e la lunghezza della riga più lunga (riga di intestazione compresa). Le celle mancanti nelle righe corte si mostrano vuote.
- **RF-03** Ogni documento ha un formato corrente (§3.3) e un ordine visualizzato delle colonne.

### 3.2 Valori di cella

- **RF-04** Una cella contiene un **testo** (eventualmente vuoto) oppure un **numero** decimale.
- **RF-05** Il tipo è determinato automaticamente ogni volta che un valore entra nel documento (lettura del file, modifica, incolla) secondo la regola del §3.5. L'utente non può forzare il tipo.
- **RF-06** Le celle numeriche sono allineate a destra; le celle di testo a sinistra.

### 3.3 Formato CSV

| Attributo | Valori ammessi | Valore predefinito (documento nuovo) |
|---|---|---|
| Codifica | Le 18 codifiche del §3.4 | Unicode (UTF-8) |
| Separatore di campo | `,` · `;` · tabulazione · `\|` | `,` |
| Stile virgolette | `""` = campi racchiudibili tra `"`, virgoletta interna raddoppiata · `\"` = campi racchiudibili tra `"`, escape con backslash · `none` = nessun campo racchiuso | `""` |
| Separatore decimale | `.` · `,` | `.` |
| Intestazione | sì / no | no |

- **RF-07** Il carattere di quotatura è sempre e solo la virgoletta doppia `"`. L'apice singolo non è supportato come delimitatore.

### 3.4 Codifiche supportate

Elenco, nell'ordine in cui compare nel menu:

1. Unicode (UTF-8)
2. Western (Mac OS Roman)
3. Western (Windows Latin 1) — Windows-1252
4. Chinese (GBK) — la codifica effettivamente usata è GB 18030
5. Central European (ISO Latin 2)
6. Central European (Windows Latin 2)
7. Cyrillic (Windows)
8. Greek (Windows)
9. Turkish (Windows)
10. Japanese (EUC)
11. Japanese (Shift_JIS)
12. Japanese (ISO 2022-JP)
13. Unicode (UTF-16)
14. Unicode (UTF-16, Big Endian)
15. Unicode (UTF-16, Little Endian)
16. Unicode (UTF-32)
17. Unicode (UTF-32, Big Endian)
18. Unicode (UTF-32, Little Endian)

### 3.5 Riconoscimento dei numeri

- **RF-08** Un valore è numerico se, ignorati gli spazi bianchi iniziali e finali, è formato esattamente da:
  1. un segno facoltativo `+` o `-`;
  2. una mantissa di cifre con **al più un** separatore decimale (quello del formato corrente) e **almeno una** cifra in tutto (sono validi `5`, `5.`, `.5`, `5.25`);
  3. un esponente facoltativo: `e` o `E`, segno facoltativo, almeno una cifra.

  Qualsiasi altro carattere (separatore delle migliaia, simbolo di valuta, `%`, lettere) rende il valore testuale. Il valore vuoto è testo.
- **RF-09** Un valore numerico è conservato come numero decimale e da quel momento è mostrato, copiato e salvato nella sua **rappresentazione canonica**: niente zeri iniziali o finali non significativi, niente segno `+`, niente esponente, niente spazi, separatore decimale del formato in uso (vedi NC-01).

Esempi con separatore decimale `.`:

| Testo d'origine | Numerico? | Rappresentazione mostrata e salvata |
|---|---|---|
| `42` | sì | `42` |
| `␣42␣` | sì | `42` |
| `+3.50` | sì | `3.5` |
| `.5` | sì | `0.5` |
| `007` | sì | `7` |
| `1e3` | sì | `1000` |
| `-2.5E-2` | sì | `-0.025` |
| `1.000` | sì | `1` |
| `1,5` | no | `1,5` |
| `1 000` | no | `1 000` |
| `12a` | no | `12a` |

Con separatore decimale `,` gli stessi esempi valgono scambiando `.` e `,`.

### 3.6 Titoli delle colonne

- **RF-10** Senza intestazione, i titoli delle colonne sono lettere assegnate **per posizione**: `A`…`Z`, poi `AA`…`AZ`, `BA`…`ZZ`, `AAA`… (numerazione biiettiva in base 26, come nei fogli di calcolo). Dopo ogni spostamento, inserimento o eliminazione di colonne i titoli si ricalcolano in base alla posizione.
- **RF-11** Con intestazione, il titolo di ogni colonna è il valore della prima riga del file nella stessa posizione. Se la riga di intestazione è più corta del numero di colonne, le colonne in eccesso prendono la lettera della loro posizione. Il titolo resta legato alla colonna quando questa viene spostata.
- **RF-12** I titoli sono centrati e **non sono modificabili** dall'utente. Una colonna aggiunta mentre l'intestazione è attiva ha titolo vuoto.

---

## 4. Interfaccia utente

### 4.1 Struttura della finestra

Dall'alto verso il basso:

1. **Barra del titolo** — nome del file (o "Untitled" per un documento nuovo), con il menu standard del titolo di macOS (rinomina, sposta, versioni).
2. **Barra strumenti** (§4.2).
3. **Griglia** dei dati (§4.3), che occupa tutto lo spazio disponibile.
4. **Barra del formato** (§4.4), sotto la griglia, separata da un divisore sottile.

Un **pannello di errore** (§4.5) può comparire sopra la griglia, al centro.

### 4.2 Barra strumenti

Elementi predefiniti, da sinistra a destra:

| Etichetta | Tipo di controllo | Azione |
|---|---|---|
| "Add Column" | Coppia di pulsanti affiancati (icona colonna a sinistra / a destra) | Aggiunge una colonna a sinistra o a destra (§5.8) |
| "Delete Column" | Pulsante | Elimina le colonne selezionate |
| "Add Row" | Coppia di pulsanti affiancati (icona riga sopra / sotto) | Aggiunge una riga sopra o sotto (§5.7) |
| "Delete Row" | Pulsante | Elimina le righe selezionate |
| *(spazio flessibile)* | — | Spinge l'elemento successivo a destra |
| "Convert…" | Pulsante con icona di condivisione | Apre la conversione (§5.12) |

- **RF-13** La barra strumenti mostra icona ed etichetta, è personalizzabile con il pannello standard di macOS ("Customize Toolbar…") e si può nascondere ("Show Toolbar"). Le personalizzazioni non vengono ricordate per le finestre successive.

### 4.3 Griglia

- **RF-14** Griglia con linee orizzontali e verticali e sfondo grigio chiaro.
- **RF-15** Le colonne hanno larghezza iniziale uniforme, sono ridimensionabili trascinando il bordo dell'intestazione e non si adattano automaticamente alla finestra: se eccedono la larghezza, compare lo scorrimento orizzontale. La larghezza non viene salvata.
- **RF-16** Il testo che non entra nella cella è troncato con i puntini di sospensione; passando con il puntatore su una cella troncata si vede il contenuto completo in un suggerimento.
- **RF-17** Selezione: clic su una riga seleziona la riga; clic sull'intestazione di colonna seleziona la colonna. Sono ammesse selezioni multiple con i modificatori standard (⇧, ⌘). Righe e colonne non sono selezionabili insieme. "Select All" (⌘A) seleziona tutte le righe.
- **RF-18** Le colonne si riordinano trascinandone l'intestazione (§5.8). Le righe si riordinano trascinandole (§5.7).

### 4.4 Barra del formato

Controlli, da sinistra a destra:

| Etichetta | Controllo | Opzioni |
|---|---|---|
| "Encoding" | Menu a comparsa | Le 18 codifiche del §3.4 |
| "Separator" | Pulsanti segmentati | `,` · `;` · `⇥` (tabulazione) · `\|` |
| "Decimal" | Pulsanti segmentati | `.` · `,` |
| "Quote" | Pulsanti segmentati | `""` · `\"` · `none` |
| "Header" | Casella di spunta | — |

- **RF-19** La barra mostra sempre il formato corrente del documento. All'apertura di un file mostra il formato rilevato (§5.3).
- **RF-20** La barra è **abilitata** solo se vale una di queste condizioni:
  - il documento è nuovo e non è mai stato salvato;
  - il documento è stato aperto da un file, non contiene modifiche non salvate e non è ancora stato salvato esplicitamente ("Save…" o "Save As…") in questa sessione.

  In tutti gli altri casi i controlli sono disabilitati. Se l'utente annulla tutte le modifiche fino a tornare allo stato iniziale, la barra si riabilita (ma non dopo un salvataggio: NC-10).
- **RF-21** Ogni modifica a un controllo si applica subito, senza pulsante di conferma (effetti nel §5.5).

### 4.5 Pannello di errore

- **RF-22** Riquadro centrato sopra la griglia, con un titolo in grassetto (il problema) e una riga di suggerimento (come risolverlo). Non è modale: la finestra resta utilizzabile.
- **RF-23** Un nuovo errore sostituisce il pannello già visibile. Il pannello scompare quando l'errore di lettura è risolto da un cambio di formato riuscito (§5.5).

### 4.6 Menu

Sono visibili solo queste voci:

| Menu | Voce | Scorciatoia |
|---|---|---|
| Table Tool | About Table Tool | — |
| | Services | — |
| | Hide Table Tool / Hide Others / Show All | ⌘H / ⌥⌘H / — |
| | Quit Table Tool | ⌘Q |
| File | New | ⌘N |
| | Open… | ⌘O |
| | Open Recent ▸ (con "Clear Menu") | — |
| | Close | ⌘W |
| | Save… | ⌘S |
| | Save As… | ⇧⌘S |
| | Convert… | — |
| | Revert to Saved | — |
| | Page Setup… | ⇧⌘P |
| Edit | Undo / Redo | ⌘Z / ⇧⌘Z |
| | Copy | ⌘C |
| | Paste | ⌘V |
| | Delete | — |
| | Select All | ⌘A |
| View | Show Toolbar | ⌥⌘T |
| | Customize Toolbar… | — |
| Window | Minimize / Zoom / Bring All to Front | ⌘M / — / — |
| Help | Table Tool Help | ⌘? |

- **RF-24** Non esistono le voci Cut, Find, Print e Preferences, né il menu Format.
- **RF-25** Abilitazione: "Copy" solo con almeno una riga o colonna selezionata; "Delete" solo con almeno una riga o colonna selezionata.

---

## 5. Funzioni

### 5.1 Avvio e nuovo documento

- **RF-26** All'avvio vale il comportamento standard di macOS per le app a documenti (nuovo documento vuoto o ripristino delle finestre aperte in precedenza).
- **RF-27** "New" crea un documento con **3 colonne** (`A`, `B`, `C`), **1 riga vuota** e il formato predefinito del §3.3. La barra del formato è abilitata.
- **RF-28** In un documento nuovo, cambiare il formato non modifica il contenuto: stabilisce solo come il documento verrà salvato.

### 5.2 Apertura di un file

- **RF-29** "Open…", "Open Recent", il trascinamento di un file sull'icona dell'app e "Apri con" dal Finder aprono qualsiasi file, **con qualunque estensione**, trattandolo come CSV.
- **RF-30** All'apertura l'app:
  1. legge l'intero file in memoria e ne conserva una copia intatta dei byte originali (serve per la reinterpretazione, §5.5);
  2. rileva il formato (§5.3);
  3. interpreta il contenuto con quel formato (§5.4);
  4. mostra la griglia, aggiorna la barra del formato e azzera la cronologia di annullamento.
- **RF-31** Se l'interpretazione fallisce, il documento si apre comunque in **stato di errore di lettura**: mostra le righe lette prima dell'errore e il pannello di errore (§6). Finché l'errore persiste non è possibile salvare né convertire.

### 5.3 Rilevamento automatico del formato

#### 5.3.1 Codifica

- **RF-32** Le codifiche si provano in quest'ordine; vince la **prima** con cui l'intero file si decodifica senza errori:
  - ordine standard: UTF-8 → Western (Windows Latin 1) → Western (Mac OS Roman) → Chinese (GBK);
  - se una delle lingue preferite dell'utente nelle impostazioni di sistema è un cinese (codice che inizia con `zh`): UTF-8 → Chinese (GBK) → Western (Windows Latin 1) → Western (Mac OS Roman).
- **RF-33** Le altre codifiche (UTF-16, UTF-32, giapponesi, centro-europee, cirillico, greco, turco) non vengono mai rilevate automaticamente: l'utente deve sceglierle dalla barra del formato (NC-03).

#### 5.3.2 Separatore, virgolette, decimale

- **RF-34** L'app valuta 11 formati candidati, in quest'ordine di priorità:

| # | Separatore | Stile virgolette | Decimale |
|---|---|---|---|
| 1 | `,` | `""` | `.` |
| 2 | `,` | `\"` | `.` |
| 3 | `,` | `none` | `.` |
| 4 | `;` | `""` | `,` |
| 5 | `;` | `\"` | `,` |
| 6 | `;` | `none` | `,` |
| 7 | tab | `""` | `.` |
| 8 | tab | `none` | `.` |
| 9 | tab | `""` | `,` |
| 10 | tab | `none` | `,` |
| 11 | `,` | `""` | `,` |

  Il separatore `|` non è mai rilevato automaticamente.

- **RF-35** Per ogni candidato si interpretano, con la codifica scelta, **le prime 5 righe** del file (o meno, se il file è più corto) e si calcola un punteggio:
  1. se l'interpretazione di queste righe produce un errore, il punteggio è **0**;
  2. altrimenti il punteggio è la somma di:
     - **a.** il numero di righe lette (massimo 5);
     - **b.** per ogni riga dalla seconda in poi con un numero di campi **minore o uguale** a quello della prima riga: il numero di campi di quella riga;
     - **c.** **+5** se tutte le righe lette hanno lo stesso numero di campi della prima;
     - **d.** il numero di valori numerici (§3.5, con il separatore decimale del candidato) nelle righe lette, **fino a un massimo di 5**.
- **RF-36** Vince il punteggio più alto. A parità vince il candidato che viene prima in tabella. Se tutti valgono 0 vince il candidato 1.

#### 5.3.3 Intestazione

- **RF-37** L'intestazione si considera presente se, per il candidato vincente, valgono **entrambe** le condizioni:
  - tutte le righe esaminate hanno lo stesso numero di campi (criterio c);
  - la prima riga non contiene né valori numerici né campi vuoti.

#### 5.3.4 Esempio svolto

File (codifica UTF-8):

```
Nome;Importo;Data↵
Rossi;12,50;2024-01-03↵
Bianchi;7,00;2024-02-11
```

| Candidato | Campi per riga | a | b | c | d | Totale |
|---|---|---|---|---|---|---|
| 1, 2, 3, 11 (`,`) | 1, 2, 2 | 3 | 0 | 0 | 0 | 3 |
| 4, 5, 6 (`;` + `,`) | 3, 3, 3 | 3 | 6 | 5 | 2 (`12,50`, `7,00`) | **16** |
| 7–10 (tab) | 1, 1, 1 | 3 | 2 | 5 | 0 | 10 |

Vince il candidato 4 (primo a pari merito con 5 e 6): separatore `;`, stile `""`, decimale `,`. Intestazione: sì. Risultato: colonne "Nome", "Importo", "Data"; due righe di dati; gli importi sono numerici e mostrati come `12,5` e `7`.

### 5.4 Regole di lettura

Regole applicate per interpretare un file con un formato dato (all'apertura, durante il rilevamento e nella reinterpretazione).

- **RF-38 Decodifica.** L'intero file viene decodificato con la codifica del formato. Se fallisce → errore **E1**.
- **RF-39 Fine riga.** Sono terminatori: LF, CR, la coppia CR LF (vale come un solo terminatore), NEL (U+0085), LINE SEPARATOR (U+2028), PARAGRAPH SEPARATOR (U+2029). Tabulazione verticale e salto pagina **non** sono terminatori.
- **RF-40 Righe vuote.** Un terminatore alla fine del file non genera una riga in più. Ogni riga vuota intermedia genera una riga con una sola cella vuota. Un file completamente vuoto produce una riga con una cella vuota.
- **RF-41 Campi.** I campi sono separati dal separatore del formato. Un separatore subito prima di un terminatore o della fine del file produce un campo vuoto finale.
- **RF-42 Stile `none`.** Ogni carattere diverso da separatore e terminatore è letterale, virgolette comprese. Non si verificano errori di struttura.
- **RF-43 Stili `""` e `\"` — campo racchiuso.** Un campo è racchiuso se il suo **primo** carattere è `"`. Il contenuto prosegue fino alla virgoletta di chiusura e può contenere separatori e terminatori di riga.
  - Una `"` è di chiusura quando è seguita immediatamente da separatore, terminatore o fine del file.
  - Stile `""`: una `"` non di chiusura fa sì che il carattere successivo sia preso alla lettera. Quindi `""` → `"` (vedi anche NC-04).
  - Stile `\"`: `\` seguito da un carattere qualsiasi produce quel carattere alla lettera (`\"` → `"`, `\\` → `\`). Una `"` non di chiusura → errore **E2**. Un `\` come ultimo carattere del file → errore **E2**.
  - Fine del file prima della virgoletta di chiusura → errore **E2**.
- **RF-44 Stili `""` e `\"` — campo non racchiuso.** Prosegue fino al separatore o al terminatore. Se contiene una `"` in qualunque posizione → errore **E3**. Ne segue che anche uno spazio prima della virgoletta di apertura (`a,␣"b"`) produce E3. Il backslash è letterale.
- **RF-45 Tipi.** Ogni valore letto, racchiuso o no, passa per il riconoscimento numerico (§3.5). `"42"` diventa il numero 42.
- **RF-46 Intestazione.** Se l'intestazione è attiva, la prima riga diventa l'insieme dei titoli (§3.6) e non fa parte dei dati.
- **RF-47 Errori.** Al primo errore l'interpretazione si ferma: restano le righe complete lette fino a quel punto; il documento entra in stato di errore di lettura (RF-31).

### 5.5 Reinterpretazione con un formato diverso

- **RF-48** Su un documento aperto da file, con la barra del formato abilitata (RF-20), ogni modifica di un controllo reinterpreta i **byte originali** del file (RF-30) con il nuovo formato:
  - la griglia viene ricostruita e la cronologia di annullamento azzerata;
  - se l'interpretazione riesce, lo stato di errore viene rimosso e il pannello di errore chiuso;
  - se fallisce, il documento entra (o resta) in stato di errore e il pannello mostra il nuovo errore.
- **RF-49** Il formato impostato nella barra è anche quello usato da "Save" (§5.11): la barra descrive il formato *del file*, sia in lettura sia in scrittura. Per scrivere in un formato diverso si usa "Convert…" (§5.12).

### 5.6 Modifica delle celle

- **RF-50** Tutte le celle sono modificabili sul posto, con l'interazione standard delle tabelle di macOS (doppio clic per entrare in modifica; Invio, Tab o clic altrove per confermare; Esc per annullare).
- **RF-51** Il valore confermato passa per il riconoscimento numerico con il separatore decimale del formato corrente (§3.5).
- **RF-52** Modificare una cella oltre la lunghezza della sua riga estende la riga con celle vuote.
- **RF-53** Ogni modifica confermata è annullabile come "Edit Cell" e marca il documento come modificato.

### 5.7 Righe

- **RF-54 Aggiungi riga sopra** ("Add Row", pulsante sinistro): inserisce una riga vuota prima della **prima** riga selezionata; senza selezione, in cima al documento.
- **RF-55 Aggiungi riga sotto** ("Add Row", pulsante destro): inserisce una riga vuota dopo l'**ultima** riga selezionata; senza selezione, in fondo al documento.
- **RF-56** La nuova riga ha una cella vuota per ogni colonna, diventa l'unica riga selezionata e viene resa visibile con un'animazione. Se il documento non ha colonne, prima viene creata una colonna.
- **RF-57 Elimina righe** ("Delete Row", oppure Edit › "Delete" con righe selezionate): rimuove tutte le righe selezionate con un'animazione. Senza righe selezionate, "Delete Row" emette il segnale acustico di sistema e non fa nulla.
- **RF-58 Sposta righe**: le righe selezionate si trascinano e si rilasciano **tra** due righe della stessa finestra (non sopra una riga, non in un'altra finestra). Righe non contigue diventano contigue nel punto di rilascio, mantenendo l'ordine relativo. Annullabile come "Move Row" o "Move Rows".
- **RF-59** Prima di ogni azione della barra strumenti, una modifica di cella in corso viene confermata. Se la conferma non è possibile, l'azione non avviene e si sente il segnale acustico.

### 5.8 Colonne

- **RF-60 Aggiungi colonna a sinistra** ("Add Column", pulsante sinistro): la nuova colonna va prima della **prima** colonna selezionata. Senza colonne selezionate ma con una cella in modifica, va prima della colonna di quella cella. Altrimenti va in prima posizione.
- **RF-61 Aggiungi colonna a destra** ("Add Column", pulsante destro): la nuova colonna va dopo l'**ultima** colonna selezionata. Senza selezione ma con una cella in modifica, va dopo la colonna di quella cella. Altrimenti va in ultima posizione.
- **RF-62** La nuova colonna è vuota in tutte le righe, diventa l'unica colonna selezionata e viene resa visibile con lo scorrimento. Titolo secondo §3.6.
- **RF-63 Elimina colonne** ("Delete Column", oppure Edit › "Delete" con colonne selezionate e nessuna riga selezionata): rimuove le colonne selezionate. Dopo l'eliminazione viene selezionata la colonna che occupa ora la posizione della prima colonna eliminata, oppure l'ultima colonna se quella posizione non esiste più. Senza colonne selezionate, "Delete Column" emette il segnale acustico.
- **RF-64 Sposta colonna**: trascinando l'intestazione. Annullabile come "Move Column". I titoli si aggiornano secondo §3.6.
- **RF-65** L'ordine visualizzato è quello usato per copiare, salvare e convertire. Le colonne eliminate non vengono scritte.

### 5.9 Appunti e trascinamento

**Copia (⌘C)**

- **RF-66** Con righe selezionate: copia le righe selezionate. Con sole colonne selezionate: copia, per **tutte** le righe del documento, i valori delle colonne selezionate.
- **RF-67** Formato copiato: testo semplice; celle separate da tabulazione nell'ordine visualizzato; righe separate da LF; nessun LF finale. Tabulazioni e LF interni a una cella sono sostituiti da uno spazio. I numeri usano il separatore decimale delle **impostazioni internazionali di sistema** dell'utente, non quello del file (NC-09).

**Incolla (⌘V)**

- **RF-68** Il testo semplice negli appunti è interpretato come testo separato da tabulazioni: virgolette letterali (nessun campo racchiuso), terminatori come RF-39, separatore decimale delle impostazioni di sistema.
- **RF-69** Le righe incollate si **inseriscono come nuove righe** dopo l'ultima riga selezionata, oppure in fondo se nessuna riga è selezionata. Le celle esistenti non vengono mai sovrascritte.
- **RF-70** L'*i*-esimo valore di ogni riga incollata va nell'*i*-esima colonna in ordine visualizzato. Se una riga ha più valori delle colonne esistenti, vengono aggiunte in coda le colonne mancanti.
- **RF-71** Dopo l'incolla le righe inserite sono selezionate. L'operazione è annullabile in blocco come "Paste Data".

**Trascinamento verso altre app**

- **RF-72** Trascinando righe selezionate fuori dalla finestra (per esempio in Numbers o TextEdit) si fornisce il loro contenuto come testo separato da tabulazioni, senza virgolette, nell'ordine visualizzato, con il separatore decimale del formato del file.

### 5.10 Annulla / Ripeti

- **RF-73** Tutte le modifiche al contenuto sono annullabili e ripetibili senza limite pratico. Il nome dell'azione compare nelle voci "Undo"/"Redo":

| Azione | Nome mostrato |
|---|---|
| Modifica di una cella | Edit Cell |
| Riga sopra / sotto | Add Line Above / Add Line below |
| Colonna a sinistra / a destra | Add Column left / Add Column right |
| Eliminazione righe / colonne | Delete Row(s) / Delete Column(s) |
| Spostamento righe | Move Row / Move Rows |
| Spostamento colonna | Move Column |
| Incolla | Paste Data |

- **RF-74** Annullare un'eliminazione ripristina righe o colonne nelle posizioni originali e le riseleziona.
- **RF-75** La cronologia si azzera all'apertura del file e a ogni reinterpretazione (§5.5). Cambiare il formato non è un'azione annullabile.

### 5.11 Salvataggio

- **RF-76** Si applicano i comportamenti standard dei documenti macOS: "Save…" (⌘S), "Save As…" (⇧⌘S), salvataggio automatico sul posto, cronologia delle versioni, "Revert to Saved", indicatore di modifiche nella barra del titolo, richiesta di conferma alla chiusura.
- **RF-77** Il file è scritto con il formato corrente del documento (quello della barra del formato), secondo le regole del §5.13.
- **RF-78** Con il documento in stato di errore di lettura, ogni salvataggio, automatico compreso, è rifiutato con l'errore **E5**.
- **RF-79** Dopo il primo salvataggio esplicito nella sessione la barra del formato resta disabilitata (RF-20).

### 5.12 Conversione ("Convert…")

- **RF-80** "Convert…" (barra strumenti o menu File) apre il pannello di salvataggio standard con un pannello accessorio che riprende i controlli della barra del formato: "Encoding", "Separator", "Decimal", "Quote", "Header".
- **RF-81** Valori iniziali del pannello accessorio: UTF-8, `,`, `.`, `""`; "Header" uguale all'impostazione del documento (NC-05).
- **RF-82** Il file di destinazione ha estensione `.csv`.
- **RF-83** Alla conferma viene scritta una **copia** del documento nel formato scelto (§5.13). Il documento aperto non cambia: stesso file associato, stesso formato, stesso stato di modifica.
- **RF-84** Gli errori di scrittura (E4, errori del file system) sono presentati con un avviso standard collegato alla finestra. In stato di errore di lettura la conversione è rifiutata (E5).
- **RF-85** Usi tipici: cambiare separatore (per esempio da `;` a `,`), cambiare separatore decimale (i numeri vengono riscritti con il nuovo separatore), cambiare codifica.

### 5.13 Regole di scrittura

- **RF-86** Si scrivono tutte le righe del documento in ordine, con le colonne in ordine visualizzato.
- **RF-87** Con l'intestazione attiva, la prima riga scritta contiene i titoli delle colonne (§3.6).
- **RF-88** Ogni riga scritta ha esattamente un campo per colonna; le righe corte sono completate con campi vuoti.
- **RF-89** I numeri sono scritti nella rappresentazione canonica (RF-09) con il separatore decimale del formato di destinazione.
- **RF-90 Stile `""`:** **ogni** campo, numeri e vuoti compresi, è racchiuso tra `"`; ogni `"` interna è raddoppiata.
- **RF-91 Stile `\"`:** ogni campo è racchiuso tra `"`; ogni `\` interno diventa `\\`, ogni `"` interna diventa `\"`.
- **RF-92 Stile `none`:** i valori sono scritti così come sono, senza alcuna protezione (NC-08).
- **RF-93** I campi sono separati dal separatore del formato; le righe sono terminate da **LF**; dopo l'ultima riga **non** c'è terminatore.
- **RF-94** Se un carattere non è rappresentabile nella codifica di destinazione, non si scrive nulla e si segnala l'errore **E4**.

Esempio. Documento con intestazione "Nome", "Nota", "Importo" e una riga di dati `Rossi`, `disse "ciao"`, 12,5:

Formato `;` · `""` · decimale `,`:
```
"Nome";"Nota";"Importo"↵
"Rossi";"disse ""ciao""";"12,5"
```

Formato `,` · `\"` · decimale `.`:
```
"Nome","Nota","Importo"↵
"Rossi","disse \"ciao\"","12.5"
```

### 5.14 Aiuto e informazioni

- **RF-95** "Table Tool Help" (⌘?) apre nel browser predefinito la pagina di documentazione del progetto.
- **RF-96** "About Table Tool" mostra il pannello informazioni standard con nome, versione, copyright e riconoscimenti.

---

## 6. Errori e messaggi

| Codice | Condizione | Titolo (significato) | Suggerimento (significato) | Presentazione |
|---|---|---|---|---|
| E1 | Il file non si decodifica con la codifica scelta | Impossibile leggere i dati | Provare un'altra codifica | Pannello di errore |
| E2 | Campo racchiuso non chiuso, virgoletta o escape non validi | Impossibile leggere i dati | Provare un altro separatore o stile virgolette | Pannello di errore |
| E3 | Virgoletta dentro un campo non racchiuso | Impossibile leggere i dati | Provare un altro separatore o stile virgolette | Pannello di errore |
| E4 | Carattere non rappresentabile nella codifica di scrittura | Impossibile scrivere i dati | Scegliere un'altra codifica per l'esportazione | Pannello di errore; in "Convert…" anche avviso |
| E5 | Salvataggio o conversione in stato di errore di lettura | Impossibile salvare | Non si può salvare finché il formato di lettura dà errore: correggere il formato a mano finché l'errore scompare | Pannello di errore |

- **RF-97** Gli errori del file system (permessi, disco pieno, file non trovato) usano gli avvisi standard di macOS.

---

## 7. Requisiti non funzionali

- **RNF-01 Piattaforma.** App nativa macOS, una finestra per documento, più documenti aperti contemporaneamente.
- **RNF-02 Sicurezza.** Eseguita in sandbox: accede solo ai file che l'utente sceglie esplicitamente (pannelli Apri/Salva, trascinamento), in lettura e scrittura. Nessun accesso di rete, a parte l'apertura della pagina di aiuto nel browser.
- **RNF-03 Memoria.** Il file viene letto interamente in memoria; i byte originali restano disponibili finché il documento è aperto.
- **RNF-04 Prestazioni.** L'originale è verificato su file di circa 1.000 righe × 11–12 colonne, che si caricano senza attese percepibili. Non dichiara limiti per file più grandi (vedi §10).
- **RNF-05 Lingua.** Interfaccia solo in inglese; l'unico adattamento alla lingua di sistema è la priorità della codifica cinese (RF-32).
- **RNF-06 Accessibilità.** L'originale usa solo controlli standard di sistema e non prevede funzioni di accessibilità specifiche.

---

## 8. Criteri di accettazione

Salvo diversa indicazione: file in UTF-8, lingua di sistema non cinese, impostazioni internazionali con separatore decimale `.`. "Apri" = apertura con rilevamento automatico; "Interpreta" = lettura con il formato indicato, impostato dalla barra del formato.

| ID | Precondizione / input | Azione | Risultato atteso |
|---|---|---|---|
| T01 | `a,b,c↵1,2,3↵4,5,6` | Apri | Formato `,` · `""` · `.` · UTF-8; intestazione sì; 2 righe × 3 colonne; numeri allineati a destra |
| T02 | Esempio del §5.3.4 | Apri | `;` · `""` · `,`; intestazione sì; importi mostrati `12,5` e `7` |
| T03 | `x⇥y↵1.5⇥2.5` | Apri | Separatore tab, decimale `.`, intestazione sì |
| T04 | `1,nome↵2,Anna↵3,Bruno` | Apri | Intestazione **no** (numero nella prima riga) |
| T05 | Prima riga con 2 campi, righe seguenti con 3 | Apri | Intestazione **no**; 3 colonne |
| T06 | File con il byte 0xE8 (è in Windows-1252), non valido in UTF-8 | Apri | Codifica Western (Windows Latin 1); `è` mostrata correttamente |
| T07 | File GB 18030 con testo cinese, lingua di sistema `zh-Hans` | Apri | Codifica Chinese (GBK) |
| T08 | `1↵2↵↵↵5↵6↵` | Interpreta (`,`, senza intestazione) | 6 righe; la 3ª e la 4ª hanno una cella vuota; nessuna 7ª riga |
| T09 | `"a""b",c` con stile `""`, senza intestazione | Interpreta | Celle `a"b` e `c` |
| T10 | `"a\"b",c` con stile `\"`, senza intestazione | Interpreta | Celle `a"b` e `c` |
| T11 | `x,y↵"abc,1` | Apri | Nessun errore: il rilevamento sceglie lo stile `none` (unico senza errori); celle `"abc` e `1` |
| T12 | Come T11 | Nella barra imposta Quote `""` e togli la spunta da Header | E2 (campo non chiuso); resta visibile solo la riga `x`,`y`; "Save…" rifiutato con E5 |
| T13 | `ab"c,d` con stile `""` | Interpreta | E3 |
| T14 | `"a",b` con stile `none` | Interpreta | Celle `"a"` (virgolette comprese) e `b` |
| T15 | File con fine riga CR LF | Apri | Nessun carattere CR nei valori |
| T16 | `x,y↵1,2.50` | Apri, poi Save | File scritto: `"x","y"↵"1","2.5"` (nessun LF finale) |
| T17 | Come T16 | Convert… con `;` e decimale `,` | Copia: `"x";"y"↵"1";"2,5"`; documento originale invariato |
| T18 | Cella con `中`, conversione in Western (Windows Latin 1) | Convert… | E4; nessun file scritto |
| T19 | Righe 2–3 selezionate | Add Row › sotto | Riga vuota in posizione 4, selezionata |
| T20 | Documento con 3 colonne, nessuna selezione, nessuna modifica in corso, senza intestazione | Add Column › sinistra | Nuova colonna in prima posizione, titoli `A`,`B`,`C`,`D` ricalcolati |
| T21 | Documento con 30 colonne, senza intestazione | — | La 27ª colonna si chiama `AA`, la 30ª `AD` |
| T22 | Riga 1 selezionata, cella con `a⇥b` | Copy | Negli appunti la cella diventa `a b` |
| T23 | Documento con 2 colonne, appunti `p⇥q⇥r` | Paste senza selezione | Nuova riga in fondo; aggiunta una 3ª colonna; riga incollata selezionata |
| T24 | Righe 3 e 5 eliminate | Undo | Righe ripristinate in posizione 3 e 5 e selezionate |
| T25 | File aperto, cella modificata | — | Barra del formato disabilitata; dopo Undo fino allo stato iniziale torna abilitata |
| T26 | File aperto senza modifiche | Cambia separatore nella barra | Contenuto reinterpretato subito dai byte originali; cronologia Undo vuota |
| T27 | Documento nuovo | Osserva | 3 colonne `A` `B` `C`, 1 riga vuota, barra abilitata con valori predefiniti |

---

## 9. Note di compatibilità

Comportamenti osservati nell'originale. Per ciascuno chi reimplementa deve decidere esplicitamente se replicarlo.

- **NC-01 Normalizzazione dei numeri.** Ogni valore riconosciuto come numero perde la forma originale (RF-09): `00123` → `123`, `1.000` → `1` (con decimale `.`), `+5` → `5`, `1e3` → `1000`. Rischio concreto per CAP, codici articolo, numeri di telefono, importi con zeri finali. La precisione è limitata a circa 38 cifre significative: identificativi numerici più lunghi possono essere alterati.
- **NC-02 Il salvataggio non conserva i byte del file.** Anche senza modifiche, "Save" scrive tutti i campi tra virgolette (stili `""`/`\"`), usa LF come fine riga, toglie l'eventuale terminatore finale, completa le righe corte e normalizza i numeri.
- **NC-03 Rilevamento della codifica limitato.** Non si usa né il BOM né alcun suggerimento del sistema; si provano solo quattro codifiche. Un file UTF-16 viene quindi letto con una codifica sbagliata (UTF-8, Western (Windows Latin 1) o Western (Mac OS Roman), a seconda del contenuto), con caratteri spuri, finché l'utente non sceglie la codifica giusta.
- **NC-04 Escape permissivo nello stile `""`.** Dentro un campo racchiuso, una `"` seguita da un carattere diverso da separatore o fine riga fa prendere alla lettera quel carattere: `"a"b"` produce `ab` invece di un errore.
- **NC-05 Pannello di "Convert…".** La casella "Header" del pannello non influisce sull'output: la riga dei titoli è scritta solo se l'intestazione è attiva nel documento. I valori iniziali del pannello non riflettono il formato corrente del documento.
- **NC-06 Modifiche in stato di errore.** Le modifiche sono consentite anche in stato di errore di lettura, ma disabilitano la barra del formato mentre il salvataggio resta bloccato: per correggere il formato l'utente deve prima annullare tutte le modifiche.
- **NC-07 Intestazione in un documento nuovo.** Attivando "Header" in un documento nuovo, la riga di titoli scritta contiene le lettere delle colonne (`A`, `B`, `C`) o titoli vuoti per le colonne aggiunte dopo, perché i titoli non sono modificabili.
- **NC-08 Stile `none` in scrittura.** Valori che contengono il separatore o un fine riga producono un file che non si rilegge con la stessa struttura.
- **NC-09 Separatore decimale incoerente negli scambi.** "Copy" e "Paste" usano il separatore delle impostazioni di sistema; il trascinamento verso altre app usa quello del file.
- **NC-10 Barra del formato dopo il salvataggio.** Dopo un salvataggio esplicito la barra resta disabilitata per tutta la sessione, anche senza ulteriori modifiche.

---

## 10. Punti aperti per la reimplementazione

1. **Fedeltà dei dati:** conservare il testo originale delle celle numeriche e usare il valore numerico solo per allineamento e conversione del decimale? (Raccomandato, risolve NC-01.)
2. **Quotatura minima:** racchiudere tra virgolette solo i campi che lo richiedono e conservare il fine riga d'origine? (Risolve NC-02.)
3. **BOM:** rilevare UTF-8/16/32 dal BOM in lettura; decidere se scriverlo (oggi il comportamento in scrittura per le varianti UTF-16/UTF-32 generiche dipende dalla piattaforma).
4. **Titoli modificabili** con l'intestazione attiva (risolve NC-07).
5. **Blocco coerente in stato di errore:** impedire le modifiche oppure lasciare attiva la barra del formato (risolve NC-06).
6. **Obiettivi di prestazione** per file grandi (per esempio 100.000 righe) e strategia di caricamento.
7. **Localizzazione** dell'interfaccia e dei messaggi.
8. **Altri separatori o delimitatori** (apice singolo, separatori personalizzati): oggi fuori ambito.
