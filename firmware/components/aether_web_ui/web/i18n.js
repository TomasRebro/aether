// --- Language ---
    // Texts are written in English and looked up here. {0} is filled in.
    const slovak = {
      'Aether Air Quality Monitor': 'Aether – monitor kvality vzduchu',
      'Local live view · Air quality telemetry': 'Živý prehľad kvality vzduchu',
      'Language': 'Jazyk',
      'Live': 'Naživo',
      'Loading': 'Načítava sa',
      'Environment': 'Prostredie',
      'Firmware & updates': 'Firmvér a aktualizácie',
      'Live sensor snapshot': 'Aktuálne hodnoty zo senzorov',
      'Temperature unit': 'Jednotka teploty',
      'Last updated: {0}': 'Naposledy aktualizované: {0}',
      'Device: {0}': 'Zariadenie: {0}',

      'Temp': 'Teplota',
      'RH': 'Vlhkosť',
      'VOC Index': 'Index VOC',
      'NOx Index': 'Index NOx',

      'Show any two values on the display': 'Zobrazenie ľubovoľných dvoch hodnôt na displeji',
      'Loading…': 'Načítava sa…',
      'Address': 'Adresa',
      'Access token': 'Prístupový token',
      'First value': 'Prvá hodnota',
      'Second value': 'Druhá hodnota',
      'Entity': 'Entita',
      'Show as': 'Zobraziť ako',
      'Number': 'Číslo',
      'Level bar': 'Ukazovateľ úrovne',
      'Battery': 'Batéria',
      'Name (optional)': 'Názov (nepovinné)',
      'Unit (optional)': 'Jednotka (nepovinné)',
      'Empty at': 'Prázdny pri',
      'Full at': 'Plný pri',
      'Enter temperatures in °C.': 'Teploty zadajte v °C.',
      'Leave an entity empty to hide it. A single value uses the whole width.': 'Ak entitu nevyplníte, hodnota sa nezobrazí. Jediná hodnota zaberie celú šírku.',
      'Update every': 'Interval aktualizácie',
      '30 seconds': '30 sekúnd',
      '1 minute': '1 minúta',
      '5 minutes': '5 minút',
      '15 minutes': '15 minút',
      '30 minutes': '30 minút',
      '1 hour': '1 hodina',
      'Save': 'Uložiť',
      'Update now': 'Aktualizovať teraz',
      'Disconnect': 'Odpojiť',

      'Enter an address like 192.168.1.10 or http://homeassistant.local:8123.': 'Zadajte adresu, napríklad 192.168.1.10 alebo http://homeassistant.local:8123.',
      'Enter the access token. It is needed again whenever the address changes.': 'Zadajte prístupový token. Po každej zmene adresy ho treba zadať znova.',
      'That token has spaces or is too long. Copy it again from Home Assistant.': 'Token obsahuje medzery alebo je príliš dlhý. Skopírujte ho z Home Assistanta znova.',
      'Enter at least one entity.': 'Zadajte aspoň jednu entitu.',
      'Entity IDs look like sensor.battery_level.': 'ID entity má tvar ako sensor.battery_level.',
      'That name is too long.': 'Názov je príliš dlhý.',
      'That unit is too long.': 'Jednotka je príliš dlhá.',
      'Enter two numbers, the lower one first.': 'Zadajte dve čísla, najprv to nižšie.',
      'Choose how often to update.': 'Vyberte interval aktualizácie.',
      'The device did not accept these settings.': 'Zariadenie tieto nastavenia neprijalo.',

      'Waiting for the first value…': 'Čaká sa na prvú hodnotu…',
      "Can't reach Home Assistant at this address.": 'Home Assistant na tejto adrese nie je dostupný.',
      'Home Assistant rejected the access token.': 'Home Assistant odmietol prístupový token.',
      'Home Assistant has no entity with this ID.': 'Home Assistant nemá entitu s týmto ID.',
      'Home Assistant sent an unexpected answer.': 'Home Assistant poslal neočakávanú odpoveď.',
      'This entity has no number right now. It may be unavailable.': 'Táto entita teraz nemá číselnú hodnotu. Možno je nedostupná.',
      '{0} Last value: {1}.': '{0} Posledná hodnota: {1}.',
      'just now': 'práve teraz',
      '{0} s ago': 'pred {0} s',
      '{0} min ago': 'pred {0} min',
      '{0} h ago': 'pred {0} h',

      'Saved': 'Uložený',
      'Leave empty to keep the saved token.': 'Ak chcete ponechať uložený token, nechajte pole prázdne.',
      'In Home Assistant, open your profile, go to Security and create a long-lived access token.': 'V Home Assistante otvorte svoj profil, prejdite na Zabezpečenie a vytvorte dlhodobý prístupový token.',
      'Not set up': 'Nenastavené',
      'Connected': 'Pripojené',
      'Connecting…': 'Pripája sa…',
      'Check settings': 'Skontrolujte nastavenia',
      'Device not responding': 'Zariadenie neodpovedá',
      'Saving…': 'Ukladá sa…',
      'Saved.': 'Uložené.',
      "Couldn't save. Check your connection to the device and try again.": 'Uloženie zlyhalo. Skontrolujte spojenie so zariadením a skúste to znova.',
      'The device did not respond. Try again.': 'Zariadenie neodpovedalo. Skúste to znova.',
      'Updating…': 'Aktualizuje sa…',
      'Disconnected.': 'Odpojené.',
      'Remove the Home Assistant address, token and entities from this device?': 'Odstrániť z tohto zariadenia adresu Home Assistanta, token a entity?',

      'Network': 'Sieť',
      'IP address': 'IP adresa',
      'Static': 'Statická',
      'Subnet mask': 'Maska podsiete',
      'Gateway (router)': 'Brána (router)',
      'DNS server (optional)': 'DNS server (nepovinné)',
      'Second DNS server (optional)': 'Druhý DNS server (nepovinné)',
      'Connected to {0} as {1}': 'Pripojené k sieti {0} s adresou {1}',
      'Not connected to Wi-Fi': 'Bez pripojenia k Wi-Fi',
      "The device always uses this address on this Wi-Fi network. Pick one your router doesn't give to other devices.": 'Zariadenie bude v tejto Wi-Fi sieti vždy používať túto adresu. Vyberte takú, ktorú router neprideľuje iným zariadeniam.',
      'Your router gives the device an address. This works in almost every network.': 'Adresu zariadeniu pridelí router. Funguje to takmer v každej sieti.',
      'Connect the device to Wi-Fi first.': 'Najprv pripojte zariadenie k Wi-Fi.',
      'Enter a free address in your network, like 192.168.1.50.': 'Zadajte voľnú adresu vo vašej sieti, napríklad 192.168.1.50.',
      'Enter a subnet mask. Home networks mostly use 255.255.255.0.': 'Zadajte masku podsiete. Domáce siete väčšinou používajú 255.255.255.0.',
      "Enter your router's address. It must be in the same network as the IP address.": 'Zadajte adresu routera. Musí byť v rovnakej sieti ako IP adresa.',
      'Enter a DNS server address like 1.1.1.1, or leave it empty to use the router.': 'Zadajte adresu DNS servera, napríklad 1.1.1.1, alebo nechajte pole prázdne a použije sa router.',
      'Enter a DNS server address like 1.1.1.1, or leave it empty.': 'Zadajte adresu DNS servera, napríklad 1.1.1.1, alebo nechajte pole prázdne.',
      'Nobody opened this page on the static address in time, so the device went back to its previous settings.': 'Túto stránku nikto včas neotvoril na statickej adrese, preto sa zariadenie vrátilo k predchádzajúcim nastaveniam.',
      "The device didn't answer on {0}. It goes back to its previous settings after 3 minutes.": 'Zariadenie na adrese {0} neodpovedalo. Po 3 minútach sa vráti k predchádzajúcim nastaveniam.',
      "Moving to http://{0}. This page follows by itself. If it doesn't, open that address within 3 minutes, or the device goes back to its previous settings.": 'Zariadenie prechádza na adresu http://{0}. Stránka sa tam presunie sama. Ak nie, otvorte túto adresu do 3 minút, inak sa zariadenie vráti k predchádzajúcim nastaveniam.',
      "The device is getting an address from your router. If this page stops responding, open http://{0} or press the device's side button to see its new address.": 'Zariadenie dostáva adresu od routera. Ak táto stránka prestane reagovať, otvorte http://{0} alebo stlačte bočné tlačidlo na zariadení a pozrite si novú adresu.',

      'Firmware': 'Firmvér',
      'Firmware & Updates': 'Firmvér a aktualizácie',
      'Checking…': 'Kontroluje sa…',
      'Manage firmware here when your Aether is on your home network. When an update is available, click the button below and the device will download and install it over Wi-Fi.': 'Tu môžete spravovať firmvér, keď je Aether vo vašej domácej sieti. Ak je dostupná aktualizácia, kliknite na tlačidlo nižšie a zariadenie ju stiahne a nainštaluje cez Wi-Fi.',
      'Current firmware:': 'Aktuálny firmvér:',
      'Latest available:': 'Najnovší dostupný:',
      'Check for updates': 'Skontrolovať aktualizácie',
      'Update firmware': 'Aktualizovať firmvér',
      'Checking for updates…': 'Kontrolujú sa aktualizácie…',
      'Installing update': 'Inštaluje sa aktualizácia',
      'Installing firmware update… {0}%': 'Inštaluje sa aktualizácia firmvéru… {0} %',
      'Starting firmware update… device will reboot when done.': 'Spúšťa sa aktualizácia firmvéru… po dokončení sa zariadenie reštartuje.',
      'Installing…': 'Inštaluje sa…',
      'Status unknown': 'Stav neznámy',
      'Awaiting update status from the device…': 'Čaká sa na stav aktualizácie zo zariadenia…',
      'Update failed': 'Aktualizácia zlyhala',
      'Update available': 'Dostupná aktualizácia',
      'The last update attempt failed. Check that the device can reach the internet, then try again.': 'Posledný pokus o aktualizáciu zlyhal. Skontrolujte, či má zariadenie prístup na internet, a skúste to znova.',
      'A newer firmware is available. Click the button to install it over Wi-Fi.': 'K dispozícii je novší firmvér. Kliknutím na tlačidlo ho nainštalujete cez Wi-Fi.',
      'Update to {0}': 'Aktualizovať na {0}',
      'Up to date': 'Aktuálne',
      'This device is running the latest known firmware.': 'V zariadení je najnovší známy firmvér.',
      'No update is available right now.': 'Momentálne nie je dostupná žiadna aktualizácia.',
      'Update started. This page may become unreachable while the device reboots.': 'Aktualizácia sa začala. Počas reštartu zariadenia môže byť táto stránka nedostupná.',
      'Failed to start update. Check connection and try again.': 'Aktualizáciu sa nepodarilo spustiť. Skontrolujte pripojenie a skúste to znova.',
      'Check initiated.': 'Kontrola sa spustila.',
      'Failed to check for updates. Check connection and try again.': 'Kontrola aktualizácií zlyhala. Skontrolujte pripojenie a skúste to znova.'
    };

    let language = 'en';

    function t(text, ...args) {
      const translated = language === 'sk' && slovak[text] || text;
      return translated.replace(/\{(\d)\}/g, (_, i) => args[i]);
    }

    // Shows a text and remembers it, so a language change can redo it.
    const said = new Map();

    function say(el, text, ...args) {
      said.set(el, [text, ...args]);
      el.textContent = t(text, ...args);
    }

    document.querySelectorAll('[data-t]').forEach(el => say(el, el.textContent.replace(/\s+/g, ' ').trim()));
    const labelled = [...document.querySelectorAll('[data-t-label]')].map(el => [el, el.getAttribute('aria-label')]);

    function applyLanguage(next) {
      language = next;
      document.documentElement.lang = next;
      document.title = t('Aether Air Quality Monitor');
      said.forEach(([text, ...args], el) => { el.textContent = t(text, ...args); });
      labelled.forEach(([el, text]) => el.setAttribute('aria-label', t(text)));
      document.querySelectorAll('.lang-btn').forEach(btn => {
        const active = btn.dataset.lang === next;
        btn.classList.toggle('unit-btn--active', active);
        btn.setAttribute('aria-pressed', active ? 'true' : 'false');
      });
    }
