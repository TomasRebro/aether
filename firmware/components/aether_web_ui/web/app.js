// --- Tabs ---
    const tabButtons = document.querySelectorAll('.tab-btn');
    const tabPanels = {
      env: document.getElementById('tab-env'),
      home: document.getElementById('tab-home'),
      net: document.getElementById('tab-net'),
      fw: document.getElementById('tab-fw')
    };

    tabButtons.forEach(btn => {
      btn.addEventListener('click', () => {
        const tab = btn.dataset.tab;
        // activate button
        tabButtons.forEach(b => {
          const active = b === btn;
          b.classList.toggle('tab-btn--active', active);
          b.setAttribute('aria-selected', active ? 'true' : 'false');
        });
        // show panel
        Object.entries(tabPanels).forEach(([key, panel]) => {
          panel.classList.toggle('tab-panel--active', key === tab);
        });
        if (tab === 'home') pollHome();
        if (tab === 'net') pollNetwork();
      });
    });

    // --- Live metrics + firmware status + temp unit ---

    const metricsEl = document.getElementById('metrics');
    const lastUpdatedChip = document.getElementById('chip-last-updated');
    const statusText = document.getElementById('status-text');

    const fwCurrentEl = document.getElementById('fw-current');
    const fwLatestEl = document.getElementById('fw-latest');
    const fwBadgeEl = document.getElementById('fw-badge');
    const fwStatusTextEl = document.getElementById('fw-status-text');
    const fwUpdateBtn = document.getElementById('fw-update-btn');
    const fwCheckBtn = document.getElementById('fw-check-btn');

    const unitButtons = document.querySelectorAll('.unit-btn[data-unit]');

    let currentFwVersion = null;
    let latestFwVersion = null;
    let updateState = 'unknown';
    let updateProgress = 0.0;
    let hasUpdate = false;
    let installFailed = false;
    let currentTempUnit = 'C';

    function formatNumber(v, digits = 1) {
      if (v === null || v === undefined || Number.isNaN(v)) return '—';
      const text = Number(v).toFixed(digits);
      return language === 'sk' ? text.replace('.', ',') : text;
    }

    // The same as on the display: whole percents, one decimal for temperatures,
    // else what Home Assistant sends, up to two. Temperatures arrive in Celsius.
    function formatHomeValue(home, homeUnit) {
      const isTemperature = homeUnit === '°C';
      const digits = homeUnit === '%' ? 0 : isTemperature ? 1 : Math.min(home.decimals, 2);
      return {
        value: formatNumber(isTemperature ? toUnit(home.value, currentTempUnit) : home.value, digits),
        unit: isTemperature ? '°' + currentTempUnit : homeUnit
      };
    }

    // A number as someone would type it
    function formatPlain(v) {
      return language === 'sk' ? String(v).replace('.', ',') : String(v);
    }

    function applyUnitToUI(unit) {
      currentTempUnit = unit;
      unitButtons.forEach(btn => {
        const active = btn.dataset.unit === unit;
        btn.classList.toggle('unit-btn--active', active);
        btn.setAttribute('aria-pressed', active ? 'true' : 'false');
      });
    }

    unitButtons.forEach(btn => {
      btn.addEventListener('click', async () => {
        const unit = btn.dataset.unit;
        const previousUnit = currentTempUnit;
        applyUnitToUI(unit);
        try {
          const res = await fetch('/api/temp_unit?unit=' + encodeURIComponent(unit), {
            method: 'POST'
          });
          if (!res.ok) throw new Error('bad status');
          const json = await res.json();
          if (json.temp_unit === 'C' || json.temp_unit === 'F') {
            applyUnitToUI(json.temp_unit);
          }
          await pollState();
        } catch (e) {
          applyUnitToUI(previousUnit);
        }
      });
    });

    // The device applies a new language moments after answering, so a poll that
    // is already on its way may still report the old one.
    let languageChosenAt = -Infinity;
    let lastState = null;

    function setLanguage(next) {
      if (next === language) return;
      applyLanguage(next);
      if (lastState) {
        renderMetrics(lastState);
        renderFirmwareFromState(lastState);
      }
      if (lastHome) renderHome(lastHome, false);
      if (lastNetwork) renderNetwork(lastNetwork, false);
    }

    document.querySelectorAll('.lang-btn').forEach(btn => {
      btn.addEventListener('click', async () => {
        const previous = language;
        languageChosenAt = performance.now();
        setLanguage(btn.dataset.lang);
        try {
          const res = await fetch('/api/language?lang=' + btn.dataset.lang, { method: 'POST' });
          if (!res.ok) throw new Error('bad status');
        } catch (e) {
          setLanguage(previous);
        }
      });
    });

    // Temperatures arrive in Celsius.
    function toUnit(celsius, unit) {
      if (celsius === null || celsius === undefined || Number.isNaN(celsius)) return null;
      return unit === 'F' ? celsius * 9/5 + 32 : celsius;
    }

    function renderMetrics(data) {
      const unit = (data.temp_unit === 'C' || data.temp_unit === 'F') ? data.temp_unit : 'C';
      applyUnitToUI(unit);

      const temp = toUnit(data.temp, unit);

      const items = [
        { label: 'CO\u2082',  value: data.co2,    unit: 'ppm',      decimals: 1 },
        { label: 'Temp',      value: temp,        unit: '°' + unit, decimals: 1 },
        { label: 'RH',        value: data.rh, unit: '%',        decimals: 1 },
        { label: 'PM1.0',     value: data.pm1,    unit: 'µg/m³',    decimals: 1 },
        { label: 'PM2.5',     value: data.pm25,   unit: 'µg/m³',    decimals: 1 },
        { label: 'PM4.0',     value: data.pm4,    unit: 'µg/m³',    decimals: 1 },
        { label: 'PM10',      value: data.pm10,   unit: 'µg/m³',    decimals: 1 },
        { label: 'VOC Index', value: data.voc,    unit: '',         decimals: 0 },
        { label: 'NOx Index', value: data.nox,    unit: '',         decimals: 0 }
      ];

      const metrics = items.map(m => [t(m.label), formatNumber(m.value, m.decimals), m.unit]);
      data.home.forEach(home => {
        const { value, unit } = formatHomeValue(home, home.unit);
        metrics.push([home.name, value, unit]);
      });

      // Built from nodes, not HTML: names and units are typed by people.
      const node = (className, ...content) => {
        const el = document.createElement('div');
        el.className = className;
        el.append(...content);
        return el;
      };
      metricsEl.replaceChildren(...metrics.map(([label, value, unit]) => node('metric',
        node('metric-label', label),
        node('metric-main', node('metric-value', value), node('metric-unit', unit)))));
    }

    function renderFirmwareStatus() {
      fwCurrentEl.textContent = currentFwVersion || '—';
      fwLatestEl.textContent = latestFwVersion || '—';

      if (updateState === 'installing') {
        say(fwBadgeEl, 'Installing update');
        fwBadgeEl.className = 'fw-badge fw-badge--warn';
        if (updateProgress > 0) {
          say(fwStatusTextEl, 'Installing firmware update… {0}%', Math.round(updateProgress));
        } else {
          say(fwStatusTextEl, 'Starting firmware update… device will reboot when done.');
        }
        fwUpdateBtn.disabled = true;
        say(fwUpdateBtn, 'Installing…');
        return;
      }

      if (!latestFwVersion) {
        say(fwBadgeEl, 'Status unknown');
        fwBadgeEl.className = 'fw-badge fw-badge--unknown';
        say(fwStatusTextEl, 'Awaiting update status from the device…');
        fwUpdateBtn.disabled = true;
        say(fwUpdateBtn, 'Update firmware');
        return;
      }

      if (hasUpdate) {
        say(fwBadgeEl, installFailed ? 'Update failed' : 'Update available');
        fwBadgeEl.className = 'fw-badge fw-badge--warn';
        say(fwStatusTextEl, installFailed
          ? 'The last update attempt failed. Check that the device can reach the internet, then try again.'
          : 'A newer firmware is available. Click the button to install it over Wi-Fi.');
        fwUpdateBtn.disabled = false;
        say(fwUpdateBtn, 'Update to {0}', latestFwVersion);
      } else {
        say(fwBadgeEl, 'Up to date');
        fwBadgeEl.className = 'fw-badge fw-badge--ok';
        say(fwStatusTextEl, 'This device is running the latest known firmware.');
        fwUpdateBtn.disabled = true;
        say(fwUpdateBtn, 'Up to date');
      }
    }

    function renderFirmwareFromState(data) {
      currentFwVersion = data.fw_version || null;
      latestFwVersion = data.latest_version || null;
      updateState = data.update_state || 'unknown';
      updateProgress = data.update_progress || 0.0;
      hasUpdate = data.has_update || false;
      installFailed = data.install_failed || false;
      renderFirmwareStatus();
    }

    fwUpdateBtn.addEventListener('click', async () => {
      if (fwUpdateBtn.disabled) return;
      fwUpdateBtn.disabled = true;
      say(fwStatusTextEl, 'Starting firmware update… device will reboot when done.');

      try {
        const res = await fetch('/api/perform_update', { method: 'POST' });
        if (res.status === 409) {
          say(fwStatusTextEl, 'No update is available right now.');
          setTimeout(() => {
            renderFirmwareStatus();
          }, 3000);
          return;
        }
        if (!res.ok) throw new Error('bad status');
        // If the device reboots quickly, this page will drop connection anyway.
        say(fwStatusTextEl, 'Update started. This page may become unreachable while the device reboots.');
      } catch (e) {
        say(fwStatusTextEl, 'Failed to start update. Check connection and try again.');
        // Re-enable after a short delay
        setTimeout(() => {
          renderFirmwareStatus();
        }, 3000);
      }
    });

    fwCheckBtn.addEventListener('click', async () => {
      if (fwCheckBtn.disabled) return;
      fwCheckBtn.disabled = true;
      say(fwCheckBtn, 'Checking…');
      say(fwStatusTextEl, 'Checking for updates…');

      try {
        const res = await fetch('/api/check_update', { method: 'POST' });
        if (!res.ok) throw new Error('bad status');
        say(fwStatusTextEl, 'Check initiated.');
      } catch (e) {
        say(fwStatusTextEl, 'Failed to check for updates. Check connection and try again.');
      }

      setTimeout(() => {
        say(fwCheckBtn, 'Check for updates');
        fwCheckBtn.disabled = false;
        renderFirmwareStatus();
      }, 3000);
    });

    // --- Home Assistant ---

    const homeForm = document.getElementById('home-form');
    const homeUrl = document.getElementById('home-url');
    const homeToken = document.getElementById('home-token');
    const homeTokenHint = document.getElementById('home-token-hint');
    const homeSlots = [1, 2].map(n => {
      const field = name => document.getElementById(`home-${name}-${n}`);
      return {
        entity: field('entity'), style: field('style'), name: field('name'), unit: field('unit'),
        min: field('min'), max: field('max'), range: field('range'), status: field('status')
      };
    });
    const homeInterval = document.getElementById('home-interval');
    const homeBadge = document.getElementById('home-badge');
    const homeMessage = document.getElementById('home-message');
    const homeSaveBtn = document.getElementById('home-save-btn');
    const homeFetchBtn = document.getElementById('home-fetch-btn');
    const homeClearBtn = document.getElementById('home-clear-btn');

    let lastHome = null;
    let homeLoaded = false; // the form is filled once, so polling never overwrites typing

    const homeErrors = {
      invalid_url: [homeUrl, 'Enter an address like 192.168.1.10 or http://homeassistant.local:8123.'],
      token_required: [homeToken, 'Enter the access token. It is needed again whenever the address changes.'],
      invalid_token: [homeToken, 'That token has spaces or is too long. Copy it again from Home Assistant.'],
      entity_required: [homeSlots[0].entity, 'Enter at least one entity.'],
      invalid_interval: [homeInterval, 'Choose how often to update.']
    };
    homeSlots.forEach((slot, i) => {
      homeErrors[`invalid_entity_${i + 1}`] = [slot.entity, 'Entity IDs look like sensor.battery_level.'];
      homeErrors[`invalid_name_${i + 1}`] = [slot.name, 'That name is too long.'];
      homeErrors[`invalid_unit_${i + 1}`] = [slot.unit, 'That unit is too long.'];
      homeErrors[`invalid_range_${i + 1}`] = [slot.min, 'Enter two numbers, the lower one first.'];
    });

    function showHomeRange(slot) {
      slot.range.hidden = slot.style.value !== 'bar';
    }

    homeSlots.forEach(slot => slot.style.addEventListener('change', () => showHomeRange(slot)));

    const homeStatusText = {
      not_set: '',
      pending: 'Waiting for the first value…',
      unreachable: "Can't reach Home Assistant at this address.",
      unauthorized: 'Home Assistant rejected the access token.',
      not_found: 'Home Assistant has no entity with this ID.',
      http_error: 'Home Assistant sent an unexpected answer.',
      not_a_number: "This entity has no number right now. It may be unavailable."
    };

    function formatAge(seconds) {
      if (seconds < 5) return t('just now');
      if (seconds < 90) return t('{0} s ago', seconds);
      if (seconds < 5400) return t('{0} min ago', Math.round(seconds / 60));
      return t('{0} h ago', Math.round(seconds / 3600));
    }

    function describeReading(reading) {
      const { value, unit } = formatHomeValue(reading, reading.shown_unit);
      const shown = reading.value === null ? '' : [value, unit].join(' ').trim() + ', ' + formatAge(reading.age_s);
      if (reading.status === 'ok') return shown;
      const problem = t(homeStatusText[reading.status] || '');
      return shown && problem ? t('{0} Last value: {1}.', problem, shown) : problem;
    }

    function setHomeBadge(kind, text) {
      say(homeBadge, text);
      homeBadge.className = 'fw-badge fw-badge--' + kind;
    }

    function renderHome(data, fillForm) {
      lastHome = data;
      if (fillForm) {
        homeUrl.value = data.url;
        homeToken.value = '';
        homeSlots.forEach((slot, i) => {
          for (const key of ['entity', 'style', 'name', 'unit']) slot[key].value = data.slots[i][key];
          const { entity, min, max } = data.slots[i];
          slot.min.value = formatPlain(entity ? min : 0);
          slot.max.value = formatPlain(entity ? max : 100);
          showHomeRange(slot);
        });
        homeInterval.value = String(data.interval);
      }
      homeToken.placeholder = data.token_set ? t('Saved') : '';
      say(homeTokenHint, data.token_set
        ? 'Leave empty to keep the saved token.'
        : 'In Home Assistant, open your profile, go to Security and create a long-lived access token.');

      homeSlots.forEach((slot, i) => {
        slot.status.textContent = describeReading(data.slots[i]);
        // What an empty field falls back to
        slot.name.placeholder = data.slots[i].reported_name;
        slot.unit.placeholder = data.slots[i].unit ? '' : data.slots[i].shown_unit;
      });

      homeFetchBtn.disabled = !data.configured;
      homeClearBtn.disabled = !data.configured;

      const used = data.slots.map(slot => slot.status).filter(s => s !== 'not_set');
      if (!data.configured) setHomeBadge('unknown', 'Not set up');
      else if (used.every(s => s === 'ok')) setHomeBadge('ok', 'Connected');
      else if (used.every(s => s === 'ok' || s === 'pending')) setHomeBadge('unknown', 'Connecting…');
      else setHomeBadge('warn', 'Check settings');
    }

    async function pollHome() {
      try {
        const res = await fetch('/api/home', { cache: 'no-store' });
        if (!res.ok) throw new Error('bad status');
        renderHome(await res.json(), !homeLoaded);
        homeLoaded = true;
      } catch (e) {
        setHomeBadge('unknown', 'Device not responding');
      }
    }

    function clearHomeErrors() {
      homeForm.querySelectorAll('[aria-invalid]').forEach(el => el.removeAttribute('aria-invalid'));
    }

    homeForm.addEventListener('submit', async (event) => {
      event.preventDefault();
      clearHomeErrors();
      homeSaveBtn.disabled = true;
      say(homeMessage, 'Saving…');
      try {
        // Sent as a form body, so the token never appears in a URL.
        const res = await fetch('/api/home', { method: 'POST', body: new URLSearchParams(new FormData(homeForm)) });
        const json = await res.json();
        if (res.ok) {
          renderHome(json, true);
          say(homeMessage, 'Saved.');
          setTimeout(pollHome, 1500);
        } else {
          const [field, text] = homeErrors[json.error] || [null, 'The device did not accept these settings.'];
          say(homeMessage, text);
          if (field) {
            field.setAttribute('aria-invalid', 'true');
            field.focus();
          }
        }
      } catch (e) {
        say(homeMessage, "Couldn't save. Check your connection to the device and try again.");
      }
      homeSaveBtn.disabled = false;
    });

    async function homeAction(path, done) {
      try {
        const res = await fetch(path, { method: 'POST' });
        if (!res.ok) throw new Error('bad status');
        say(homeMessage, done);
      } catch (e) {
        say(homeMessage, 'The device did not respond. Try again.');
      }
    }

    homeFetchBtn.addEventListener('click', async () => {
      await homeAction('/api/home/fetch', 'Updating…');
      setTimeout(async () => {
        await pollHome();
        if (said.get(homeMessage)?.[0] === 'Updating…') say(homeMessage, '');
      }, 1500);
    });

    homeClearBtn.addEventListener('click', async () => {
      if (!confirm(t('Remove the Home Assistant address, token and entities from this device?'))) return;
      clearHomeErrors();
      await homeAction('/api/home/clear', 'Disconnected.');
      homeLoaded = false;
      await pollHome();
    });

    // --- Network ---

    const netForm = document.getElementById('net-form');
    const netMode = document.getElementById('net-mode');
    const netStatic = document.getElementById('net-static');
    const netSummary = document.getElementById('net-summary');
    const netIntro = document.getElementById('net-intro');
    const netMessage = document.getElementById('net-message');
    const netSaveBtn = document.getElementById('net-save-btn');
    const netFields = ['ip', 'subnet', 'gateway', 'dns1', 'dns2'];
    const netInput = name => document.getElementById('net-' + name);

    let lastNetwork = null; // the form is filled once, as for Home Assistant
    let networkMoving = false;

    const networkErrors = {
      not_connected: [null, 'Connect the device to Wi-Fi first.'],
      invalid_ip: ['ip', 'Enter a free address in your network, like 192.168.1.50.'],
      invalid_subnet: ['subnet', 'Enter a subnet mask. Home networks mostly use 255.255.255.0.'],
      invalid_gateway: ['gateway', "Enter your router's address. It must be in the same network as the IP address."],
      invalid_dns1: ['dns1', 'Enter a DNS server address like 1.1.1.1, or leave it empty to use the router.'],
      invalid_dns2: ['dns2', 'Enter a DNS server address like 1.1.1.1, or leave it empty.']
    };

    function setNetworkMode(mode) {
      netMode.value = mode;
      netStatic.hidden = mode !== 'static';
      document.querySelectorAll('.net-mode-btn').forEach(btn => {
        const active = btn.dataset.mode === mode;
        btn.classList.toggle('unit-btn--active', active);
        btn.setAttribute('aria-pressed', active ? 'true' : 'false');
      });
      say(netIntro, mode === 'static'
        ? "The device always uses this address on this Wi-Fi network. Pick one your router doesn't give to other devices."
        : 'Your router gives the device an address. This works in almost every network.');
    }

    // Number pads have a comma instead of a dot in Slovak and many other languages.
    netFields.forEach(name => {
      netInput(name).addEventListener('input', (event) => {
        if (event.target.value.includes(',')) event.target.value = event.target.value.replaceAll(',', '.');
      });
    });

    document.querySelectorAll('.net-mode-btn').forEach(btn => {
      btn.addEventListener('click', () => setNetworkMode(btn.dataset.mode));
    });

    function renderNetwork(data, fillForm) {
      const newlyReverted = data.reverted && !lastNetwork?.reverted;
      lastNetwork = data;
      if (fillForm) {
        netFields.forEach(name => { netInput(name).value = data[name]; });
        setNetworkMode(data.mode);
      }
      if (data.ssid) say(netSummary, 'Connected to {0} as {1}', data.ssid, data.ip || '—');
      else say(netSummary, 'Not connected to Wi-Fi');
      if (newlyReverted) {
        say(netMessage, "Nobody opened this page on the static address in time, so the device went back to its previous settings.");
      }
    }

    async function pollNetwork() {
      if (networkMoving) return;
      try {
        const res = await fetch('/api/network', { cache: 'no-store' });
        if (!res.ok) throw new Error('bad status');
        renderNetwork(await res.json(), !lastNetwork);
      } catch (e) {
        say(netSummary, 'Device not responding');
      }
    }

    // Waits for the device to answer on its new address, then opens it there.
    // Opening the page is also what makes the device keep a static address.
    async function followDevice(host) {
      const url = 'http://' + host + '/';
      const giveUpAt = Date.now() + 3 * 60 * 1000;
      while (Date.now() < giveUpAt) {
        await new Promise(resolve => setTimeout(resolve, 3000));
        try {
          await fetch(url, { mode: 'no-cors', cache: 'no-store', signal: AbortSignal.timeout(4000) });
          window.location.href = url + '#network';
          return;
        } catch (e) { /* not there yet */ }
      }
      networkMoving = false;
      say(netMessage, "The device didn't answer on {0}. It goes back to its previous settings after 3 minutes.", host);
      pollNetwork();
    }

    netForm.addEventListener('submit', async (event) => {
      event.preventDefault();
      netForm.querySelectorAll('[aria-invalid]').forEach(el => el.removeAttribute('aria-invalid'));
      netSaveBtn.disabled = true;
      say(netMessage, 'Saving…');
      try {
        const res = await fetch('/api/network', { method: 'POST', body: new URLSearchParams(new FormData(netForm)) });
        const json = await res.json();
        const byAddress = /^[\d.]+(:\d+)?$/.test(window.location.host);
        const newIp = netInput('ip').value.trim();
        if (!res.ok) {
          const [field, text] = networkErrors[json.error] || [null, 'The device did not accept these settings.'];
          say(netMessage, text);
          if (field) {
            netInput(field).setAttribute('aria-invalid', 'true');
            netInput(field).focus();
          }
        } else if (netMode.value === 'static' && newIp !== lastNetwork?.ip) {
          say(netMessage, "Moving to http://{0}. This page follows by itself. If it doesn't, open that address within 3 minutes, or the device goes back to its previous settings.", newIp);
          networkMoving = true;
          followDevice(newIp);
        } else if (netMode.value === 'dhcp' && lastNetwork?.mode === 'static' && byAddress) {
          say(netMessage, "The device is getting an address from your router. If this page stops responding, open http://{0} or press the device's side button to see its new address.", lastNetwork.hostname);
        } else {
          say(netMessage, 'Saved.');
        }
      } catch (e) {
        say(netMessage, "Couldn't save. Check your connection to the device and try again.");
      }
      netSaveBtn.disabled = false;
    });

    async function pollState() {
      try {
        const res = await fetch('/api/state', { cache: 'no-store' });
        if (!res.ok) throw new Error('bad status');
        const json = await res.json();
        lastState = json;
        if (performance.now() - languageChosenAt > 2000) setLanguage(json.language);
        renderMetrics(json);
        renderFirmwareFromState(json);
        say(lastUpdatedChip, 'Last updated: {0}',
          new Date().toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' }));
        say(statusText, 'Live');
      } catch (e) {
        say(statusText, 'Loading');
      }
    }

    // The hostname carries a per-device MAC suffix, so show the one in use.
    say(document.getElementById('footer-ip'), 'Device: {0}', window.location.host);

    if (window.location.hash === '#network') document.getElementById('tab-btn-net').click();

    // Poll local state every 5s, which includes the backend's OTA status
    setInterval(() => {
      pollState();
      if (tabPanels.home.classList.contains('tab-panel--active')) pollHome();
      if (tabPanels.net.classList.contains('tab-panel--active')) pollNetwork();
    }, 5000);
    pollState();
