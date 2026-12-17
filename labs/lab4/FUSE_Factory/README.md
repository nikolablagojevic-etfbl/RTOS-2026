# FUSE_Factory

FUSE fajl sistem koji simulira industrijsko postrojenje. Svaki **kontroler** je
direktorijum, a svaki **parametar** kontrolera je fajl. Struktura postrojenja i
parametri se učitavaju iz XML fajlova pri pokretanju. Motori koji su u stanju
`running` se simuliraju u posebnoj niti: temperatura, brzina i ubrzanje se
mijenjaju svakih 500 ms.

Primjer mountovanog stabla:

```
mnt/
└── line-1/
    ├── state
    └── motor-a/
        ├── state
        ├── temperature
        ├── velocity
        └── acceleration
```

## Struktura projekta

| Folder / fajl | Sadržaj |
|---|---|
| `src/main.c` | `main`: čita `--role`, učitava konfiguraciju, poziva `fuse_main` |
| `src/fs/` | FUSE funkcije (`fs_ops.c`) i pretvaranje putanje u čvor stabla (`path.c`) |
| `src/model/` | tipovi i uloge (`types.c`), katalog parametara (`catalog.c`), kontroler i stanja (`controller.c`), postrojenje + mutex (`plant.c`) |
| `src/xml/` | vlastiti mali XML parser (`xml_parser.c`) |
| `src/config/` | učitavanje i provjera `plant.xml`, `parameter-catalog.xml` i `controllers/*.xml` (`config.c`) |
| `src/sim/` | simulaciona nit (`sim.c`) |
| `src/tests/` | unit testovi `test_model.c` i `test_config.c` |
| `config/` | primjer konfiguracije: `plant.xml`, `parameter-catalog.xml`, `controllers/line-1.xml`, `controllers/motor-a.xml` |
| `tests/test_fs.sh` | integracioni test koji mountuje fajl sistem i testira ga komandama iz shell-a |

## Kompajliranje

Potrebno: `cmake` (3.16+), `gcc`, `pkg-config` i biblioteka **libfuse3**
(na Ubuntu/Mint: `sudo apt install cmake build-essential pkg-config libfuse3-dev fuse3`).

Iz root foldera projekta:

```bash
cmake -S . -B build
cmake --build build
```

Nastaju tri programa: `build/fuse_factory` (fajl sistem), `build/test_model` i
`build/test_config` (unit testovi).

## Pokretanje i mountovanje

Program se **mora pokretati iz FUSE_Factory foldera projekta**, jer konfiguraciju čita iz
relativnog foldera `config`.

```bash
./build/fuse_factory --role=admin -f mnt
```

- `--role=other|user|admin` (ili `--role admin`) – uloga sa kojom se radi. Ako se
  ne navede, uloga je **admin**. Nepoznata uloga ili `--role` bez vrijednosti
  prekida program sa greškom.
- `-f` – FUSE opcija, program ostaje u prvom planu (foreground). Bez `-f` program
  ide u pozadinu. Sve ostale opcije se prosljeđuju direktno libfuse-u.
- `mnt` – mount point (prazan folder).

Pri pokretanju program ispisuje učitano stablo, npr.:

```
plant "factory", 10 parameters in catalog, role admin
line-1/  [invalid]
    motor-a/  [ready]
        temperature = 25.00
        velocity = 0.00
        acceleration = 0.00
```

Ako konfiguracija nije ispravna, ispisuje se `Error in configuration: ...` sa
imenom fajla i brojem linije, i program se završava **bez moutnovanja**.

Demountovanje (iz drugog terminala):

```bash
fusermount3 -u mnt
```

Pri demountu FUSE poziva `destroy`, simulaciona nit se zaustavlja i program
se završava, čak i ako je neki motor još u stanju `running`.

## Uloge i prava pristupa

Uloga se dodjeljuje **jednom, pri pokretanju**, argumentom `--role` i važi za
sve operacije nad mountiranim fajl sistemom (čuva se u `Plant.role`).
Uloge su poredane: `other < user < admin`.

Pravila (funkcije `can_read` i `can_write` u `src/model/catalog.c`):

- U katalogu `<Read role="..."/>` i `<Write role="..."/>` znače **najnižu ulogu**
  kojoj je dozvoljeno čitanje/pisanje. Npr. `Read role="user"` znači da mogu
  `user` i `admin`, a `other` ne može.
- Ako `<Read>` ili `<Write>` nije naveden, tu operaciju ne smije niko.
- Za pisanje mora važiti **i** `writeable="true"` **i** dovoljna uloga.
  Parametar sa `writeable="false"` ne može pisati niko, ni `admin`.
- Mijenjanje strukture – `mkdir`, `rmdir`, kreiranje (`touch`) i brisanje (`rm`)
  parametara – smije samo **admin**, ostali dobijaju `EACCES`.
- Fajl `state` mogu čitati i u njega pisati (`run`/`stop`) sve uloge.
- `ls` (spisak fajlova) vide sve uloge, čak i `other` koji ne može pročitati vrijednost.
- `chmod` i `chown` uvijek vraćaju `EPERM` (prava se ne mijenjaju, određena su katalogom).

Prava se vide i u `ls -l`: parametar sa `writeable="true"` ima `rw-r--r--`,
read-only parametar `r--r--r--`, kontroler `drwxr-xr-x`.

## Katalog parametara

Iz `config/parameter-catalog.xml` (svaki parametar ima `name`, `id`, `type`,
`defaultValue`, `writeable` i `<Access>`). Jedinice nisu navedene u katalogu.

| Ime | id | Tip | Default | Čitanje | Pisanje | writeable |
|---|---|---|---|---|---|---|
| `position` | 290 | SINT64 | 0 | user | – | false (read-only) |
| `velocity` | 291 | FLOAT32 | 0.0 | user | – | false (read-only) |
| `acceleration` | 292 | FLOAT32 | 0.0 | user | – | false (read-only) |
| `torque` | 294 | FLOAT32 | 0.0 | user | – | false (read-only) |
| `torqueActMotor` | 150 | FLOAT32 | 0.0 | user | – | false (read-only) |
| `temperature` | 1003 | FLOAT32 | 25.0 | user | – | false (read-only) |
| `velocityLimit` | 1004 | FLOAT32 | 100.0 | user | user | true |
| `accelerationLimit` | 1005 | FLOAT32 | 10.0 | user | user | true |
| `temperatureLimit` | 1006 | FLOAT32 | 80.0 | user | user | true |
| `torqueLimit` | 1007 | FLOAT32 | 10.0 | user | user | true |

Podržani tipovi: `FLOAT32` (prikaz sa 2 decimale, npr. `25.00`) i `SINT64` (cijeli broj).

## Implementirane FUSE funkcije

Sve su u `src/fs/fs_ops.c`, registrovane u strukturi `fs_operations`. Svaka
funkcija koja pristupa stablu radi pod mutexom `plant->lock`. Putanja se pretvara
u čvor (root, kontroler, parametar ili `state`) funkcijom `resolve_path`
(`src/fs/path.c`).

| Callback | Šta radi | Greške |
|---|---|---|
| `init` (`fs_init`) | zapamti vrijeme mountovanja i pokreće simulacionu nit (`sim_start`) | – |
| `destroy` (`fs_destroy`) | zaustavlja simulacionu nit i čeka je (`sim_stop` → `pthread_join`) | – |
| `getattr` | kontroler/root = direktorijum `0755`; parametar = fajl `0644` ili `0444` (po `writeable`), `st_size` = veličina tipa (4 ili 8); `state` = `0644` | `ENOENT` |
| `readdir` | ispisuje podkontrolere, a u kontroleru još `state` i parametre | `ENOENT` |
| `open` | provjerava pravo čitanja/pisanja po ulozi i postavlja `direct_io` | `ENOENT`, `EISDIR`, `EACCES` |
| `read` | vraća vrijednost kao tekst sa `\n` (npr. `25.00\n`, `ready\n`) | `ENOENT` |
| `write` | u `state`: komanda `run`/`stop`; u parametar: nova vrijednost se parsira po tipu | `EINVAL` (loša komanda/vrijednost, offset ≠ 0 tj. `>>`), `EACCES`, `EISDIR`, `ENOENT` |
| `truncate` | dozvoljen samo na 0 (potrebno za `echo x > fajl`), uz provjeru prava | `EINVAL`, `EACCES`, `EISDIR`, `ENOENT` |
| `mkdir` | pravi novi prazan kontroler (stanje `invalid`) | `EACCES` (nije admin), `EEXIST`, `EINVAL` (loše ime), `ENOENT`, `ENOTDIR`, `ENOSPC` |
| `rmdir` | briše prazan kontroler | `EACCES`, `EBUSY` (root ili `running`), `ENOTEMPTY`, `ENOENT`, `ENOTDIR` |
| `create` | (`touch`) dodaje parametar iz kataloga sa `defaultValue` | `EACCES`, `EEXIST`, `EINVAL` (nije u katalogu), `EPERM` (u root-u), `ENOENT`, `ENOTDIR`, `ENOSPC` |
| `unlink` | (`rm`) briše parametar i ponovo računa stanje | `EACCES`, `EPERM` (`state`), `EBUSY` (obavezan parametar dok je `running`), `EISDIR`, `ENOENT` |
| `utimens` | ne radi ništa, samo da `touch` postojećeg fajla uspije | `ENOENT` |
| `chmod`, `chown` | uvijek odbijeni | `EPERM`, `ENOENT` |

## Parsiranje XML-a

Projekat koristi **vlastiti mali XML parser** (`src/xml/xml_parser.c`), bez libxml2.

1. `xml_parse_file` učita cijeli fajl u memoriju (`read_file`).
2. Parser ide znak po znak (`peek`/`advance`) i broji linije, da bi greška imala broj linije.
3. Preskače `<?xml ... ?>` i komentare `<!-- -->` (`skip_misc`).
4. `parse_element` rekurzivno čita element: ime, atribute (`read_attribute`, vrijednost
   u `"` ili `'`), pa ili `/>` ili djecu do zatvarajućeg taga. Tekst između tagova se ignoriše.
5. Rezultat je stablo `XmlNode` (ime, niz atributa, niz djece, broj linije).
   Atribut se čita sa `xml_get_attr`, a memorija oslobađa sa `xml_free`.

Parser odbija: nezatvoren tag, tagove koji se ne poklapaju, atribut bez navodnika,
duplikat atributa, više root elemenata i sadržaj poslije root elementa.

Zatim `config_load` (`src/config/config.c`) od XML stabla pravi model:

- **`parameter-catalog.xml` → katalog** (`load_catalog`, `load_parameter`, `load_access`):
  root mora biti `<ParameterCatalog>`, svaki `<Parameter>` mora imati `name`, `id`,
  `type`, `defaultValue` i `writeable`, a uloge se čitaju iz `<Access>`.
- **`plant.xml` → stablo kontrolera** (`load_plant`, `load_controller`): root je
  `<Plant name="...">`, ugniježđeni `<Controller id="..." config="...">` postaju
  ugniježđeni direktorijumi.
- **`controllers/*.xml` → parametri kontrolera** (`load_controller_file`): fajl iz
  atributa `config` mora imati `<Controller id="...">` sa istim id-jem, a svaki
  `<ParameterRef name="..."/>` dodaje parametar iz kataloga sa njegovom `defaultValue`.

Provjere pri pokretanju (svaka greška zaustavlja program prije mountovanja):

- neispravan XML ili fajl koji ne postoji (i kontrolerov XML iz `config=`),
- pogrešan root element ili nepoznat element,
- nedostaje obavezan atribut, neispravan `id`,
- nepoznat tip (nije `FLOAT32`/`SINT64`) ili nepoznata uloga,
- `defaultValue` koji ne odgovara tipu, `writeable` koji nije `true`/`false`,
- parametar dva puta u katalogu ili dva puta u istom kontroleru,
- `ParameterRef` na parametar koji nije u katalogu,
- isti id kontrolera dva puta bilo gdje u stablu (`find_anywhere`) – time se
  sprečava i ciklus u stablu,
- neispravno ime (`is_valid_name`): prazno, predugo, sadrži `/`, ili je `.`, `..` ili `state`.

## Fajl `state` i stanja kontrolera

Svaki kontroler ima fajl `state`. Stanje računa `controller_update_state`
(`src/model/controller.c`):

| Stanje | Kada |
|---|---|
| `invalid` | kontroler nema nijedan parametar |
| `valid` | ima parametre, ali ne sva tri: `temperature`, `velocity`, `acceleration` |
| `ready` | ima sva tri obavezna parametra |
| `running` | poslije komande `run` |

Komande (`controller_command`), upisuju se sa `echo ... > state`:

- `run` – dozvoljeno samo iz `ready` → `running`.
- `stop` – dozvoljeno samo iz `running`: `velocity` i `acceleration` postaju 0,
  `temperature` ostaje, stanje → `ready`.
- Sve ostalo (pogrešna komanda ili stanje) vraća `EINVAL`.

Stanje se ponovo računa pri svakom `touch` i `rm` parametra. Dok je kontroler
`running`, obavezni parametri se ne mogu obrisati (`EBUSY`), a kontroler se ne
može obrisati (`EBUSY`); ostali parametri se mogu dodavati i brisati.

## Simulacija: jedna nit i jedan mutex

Kod je u `src/sim/sim.c`.

- **Jedna nit**: `sim_start` (poziva se iz `fs_init`) pravi jednu nit sa
  `pthread_create`, koja izvršava `sim_loop`.
- `sim_loop` u petlji spava 500 ms (`usleep(500000)`), zaključa mutex, prođe kroz
  cijelo stablo (`update_tree`) i za svaki kontroler u stanju `running` pozove
  `sim_step`, pa otključa mutex.
- `sim_step` mijenja vrijednosti slučajnim brojem (`rand`):
  - `temperature` ± 0.5
  - `velocity` ± 2.0, nikad ispod 0
  - `acceleration` ± 0.5, nikad ispod 0
- **Jedan mutex**: `pthread_mutex_t lock` u strukturi `Plant` (`src/model/plant.h`)
  štiti cijelo stablo. Zaključavaju ga i sve FUSE funkcije i simulaciona nit, pa se
  vrijednost nikad ne čita dok je nit napola mijenja.
- Komanda `stop` se izvršava u `fs_write` pod istim mutexom: postavi
  `velocity`/`acceleration` na 0 i stanje na `ready`. Kad nit sljedeći put dobije
  mutex, kontroler više nije `running`, pa ga ne dira – vrijednosti poslije `stop`
  ostaju 0, a temperatura se više ne mijenja.
- Ručno pisanje u `temperature`, `velocity` i `acceleration` nije moguće (ni dok
  motor radi ni kad stoji), jer su u katalogu `writeable="false"` → `EACCES`.
- Zaustavljanje niti: `sim_stop` (iz `fs_destroy`) pod mutexom postavi
  `sim_running = 0`, a zatim `pthread_join` čeka da nit izađe iz petlje.

## Veličina fajla i `direct_io`

`getattr` za parametar vraća `st_size` = veličina tipa: **4** za `FLOAT32`,
**8** za `SINT64`. Ali `read` vraća vrijednost **kao tekst** (npr. `25.00\n` je
6 bajtova, `0\n` je 2 bajta), pa broj pročitanih bajtova nije jednak `st_size`.

Zato `open` i `create` postavljaju `fi->direct_io = 1`. Sa `direct_io` kernel ne
koristi `st_size` i keš, nego svaki `read` šalje direktno našem programu i čita
dok ne dobije 0 bajtova. Tako `cat` uvijek vidi cijelu i svježu vrijednost (bitno
i zato što simulacija mijenja vrijednosti), a `echo` radi normalno.

## Primjer: pokretanje simulacije

Terminal 1 (iz root foldera projekta):

```bash
./build/fuse_factory -f mnt
```

Terminal 2:

```bash
cd mnt/line-1
mkdir motor-b
cat motor-b/state                      # invalid
touch motor-b/temperature
cat motor-b/state                      # valid
touch motor-b/velocity motor-b/acceleration
cat motor-b/state                      # ready
echo run > motor-b/state
cat motor-b/state                      # running
cat motor-b/temperature motor-b/velocity motor-b/acceleration
sleep 1
cat motor-b/temperature motor-b/velocity motor-b/acceleration   # vrijednosti su se promijenile
echo stop > motor-b/state
cat motor-b/velocity motor-b/acceleration                       # 0.00 0.00
```

`motor-a` iz konfiguracije je već `ready`, pa se može odmah pokrenuti:
`echo run > mnt/line-1/motor-a/state`.

Vrijednosti se mogu pratiti i sa `watch -n 0.5 cat mnt/line-1/motor-a/temperature`.

Na kraju: `cd` van `mnt`, pa `fusermount3 -u mnt`.

## Testovi

Prvo kompajlirati (vidi gore), pa iz root foldera projekta:

```bash
./tests/test_fs.sh
```

Skripta sama nountuje i demountuje fajl sistem. Treba joj samo
`build/fuse_factory`, `build/test_model` i `build/test_config`, plus `fusermount3`
i `python3`. Ne koristi folder `mnt/` niti mijenja `config/`: kopira konfiguraciju u
privremeni folder `/tmp/fuse_factory_test.XXXXXX` i mountuje tamo, a na kraju ga briše.
Na kraju ispisuje `ALL N CHECKS PASSED` ili broj palih provjera.

Unit testovi se mogu pokrenuti i posebno: `./build/test_model` i `./build/test_config`.

Šta se testira:

- **unit testovi**: parsiranje vrijednosti po tipu, katalog i prava, stanja i
  komande kontrolera, 1000 koraka simulacije (brzina i ubrzanje ≥ 0), XML parser
  (ispravni i neispravni fajlovi), učitavanje `config/` i neispravne konfiguracije;
- **pokretanje**: nepoznata uloga i `--role` bez vrijednosti se odbijaju;
- stablo iz XML-a, prava u `ls -l`, `st_size` = 4 za FLOAT32;
- `mkdir`, `touch` parametara, prelazi `invalid → valid → ready`;
- `run`/`stop` u pogrešnom stanju i nepoznata komanda → greška;
- vrijednosti se mijenjaju dok je `running`, brzina i ubrzanje nikad negativni;
- poslije `stop`: brzina i ubrzanje 0, temperatura se više ne mijenja;
- pisanje read-only parametra se odbija, pogrešan tip i `>>` se odbijaju;
- `rm` ponovo računa stanje, `rm state` i `rmdir` nepraznog kontrolera se odbijaju;
- `chmod`/`chown` → `Operation not permitted`;
- prava za uloge `user` i `other`;
- program se završava poslije `fusermount3 -u` i kad motor radi.
