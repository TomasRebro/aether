// --- Tabs ---
    const tabButtons = document.querySelectorAll('.tab-btn');
    const tabPanels = {
      env: document.getElementById('tab-env'),
      home: document.getElementById('tab-home'),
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

    const unitButtons = document.querySelectorAll('.unit-btn');

    let currentFwVersion = null;
    let latestFwVersion = null;
    let updateState = 'unknown';
    let updateProgress = 0.0;
    let hasUpdate = false;
    let installFailed = false;
    let currentTempUnit = 'C';

    function formatNumber(v, digits = 1) {
      if (v === null || v === undefined || Number.isNaN(v)) return '—';
      return Number(v).toFixed(digits);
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

      if (data.home_configured) {
        items.push(
          { label: 'Battery', value: data.battery, unit: '%', decimals: 0 },
          { label: 'Boiler', value: toUnit(data.boiler, unit), unit: '°' + unit, decimals: 1 }
        );
      }

      metricsEl.innerHTML = items.map(m => {
        const val = formatNumber(m.value, m.decimals);
        return `
          <div class="metric">
            <div class="metric-label">${m.label}</div>
            <div class="metric-main">
              <div class="metric-value">${val}</div>
              <div class="metric-unit">${m.unit}</div>
            </div>
          </div>
        `;
      }).join('');

      const now = new Date();
      lastUpdatedChip.textContent =
        'Last updated: ' + now.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' });
    }

    function renderFirmwareStatus() {
      fwCurrentEl.textContent = currentFwVersion || '—';
      fwLatestEl.textContent = latestFwVersion || '—';

      if (updateState === 'installing') {
        fwBadgeEl.textContent = 'Installing update';
        fwBadgeEl.className = 'fw-badge fw-badge--warn';
        if (updateProgress > 0) {
          fwStatusTextEl.textContent = 'Installing firmware update... ' + Math.round(updateProgress) + '%';
        } else {
          fwStatusTextEl.textContent = 'Starting firmware update... device will reboot when done.';
        }
        fwUpdateBtn.disabled = true;
        fwUpdateBtn.textContent = 'Installing...';
        return;
      }

      if (!latestFwVersion) {
        fwBadgeEl.textContent = 'Status unknown';
        fwBadgeEl.className = 'fw-badge fw-badge--unknown';
        fwStatusTextEl.textContent = 'Awaiting update status from the device...';
        fwUpdateBtn.disabled = true;
        fwUpdateBtn.textContent = 'Update firmware';
        return;
      }

      if (hasUpdate) {
        fwBadgeEl.textContent = installFailed ? 'Update failed' : 'Update available';
        fwBadgeEl.className = 'fw-badge fw-badge--warn';
        fwStatusTextEl.textContent = installFailed
          ? 'The last update attempt failed. Check that the device can reach the internet, then try again.'
          : 'A newer firmware is available. Click the button to install it over Wi-Fi.';
        fwUpdateBtn.disabled = false;
        fwUpdateBtn.textContent = 'Update to ' + latestFwVersion;
      } else {
        fwBadgeEl.textContent = 'Up to date';
        fwBadgeEl.className = 'fw-badge fw-badge--ok';
        fwStatusTextEl.textContent = 'This device is running the latest known firmware.';
        fwUpdateBtn.disabled = true;
        fwUpdateBtn.textContent = 'Up to date';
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
      fwStatusTextEl.textContent = 'Starting firmware update… device will reboot when done.';

      try {
        const res = await fetch('/api/perform_update', { method: 'POST' });
        if (res.status === 409) {
          fwStatusTextEl.textContent = 'No update is available right now.';
          setTimeout(() => {
            renderFirmwareStatus();
          }, 3000);
          return;
        }
        if (!res.ok) throw new Error('bad status');
        // If the device reboots quickly, this page will drop connection anyway.
        fwStatusTextEl.textContent = 'Update started. This page may become unreachable while the device reboots.';
      } catch (e) {
        fwStatusTextEl.textContent = 'Failed to start update. Check connection and try again.';
        // Re-enable after a short delay
        setTimeout(() => {
          renderFirmwareStatus();
        }, 3000);
      }
    });

    fwCheckBtn.addEventListener('click', async () => {
      if (fwCheckBtn.disabled) return;
      const originalText = fwCheckBtn.textContent;
      fwCheckBtn.disabled = true;
      fwCheckBtn.textContent = 'Checking...';
      fwStatusTextEl.textContent = 'Checking for updates...';

      try {
        const res = await fetch('/api/check_update', { method: 'POST' });
        if (!res.ok) throw new Error('bad status');
        fwStatusTextEl.textContent = 'Check initiated.';
      } catch (e) {
        fwStatusTextEl.textContent = 'Failed to check for updates. Check connection and try again.';
      }

      setTimeout(() => {
        fwCheckBtn.textContent = originalText;
        fwCheckBtn.disabled = false;
        renderFirmwareStatus();
      }, 3000);
    });

    // --- Home Assistant ---

    const homeForm = document.getElementById('home-form');
    const homeUrl = document.getElementById('home-url');
    const homeToken = document.getElementById('home-token');
    const homeTokenHint = document.getElementById('home-token-hint');
    const homeBattery = document.getElementById('home-battery');
    const homeBoiler = document.getElementById('home-boiler');
    const homeInterval = document.getElementById('home-interval');
    const homeBadge = document.getElementById('home-badge');
    const homeMessage = document.getElementById('home-message');
    const homeSaveBtn = document.getElementById('home-save-btn');
    const homeFetchBtn = document.getElementById('home-fetch-btn');
    const homeClearBtn = document.getElementById('home-clear-btn');

    let homeLoaded = false; // the form is filled once, so polling never overwrites typing

    const homeErrors = {
      invalid_url: [homeUrl, 'Enter an address like 192.168.1.10 or http://homeassistant.local:8123.'],
      token_required: [homeToken, 'Enter the access token. It is needed again whenever the address changes.'],
      invalid_token: [homeToken, 'That token has spaces or is too long. Copy it again from Home Assistant.'],
      entity_required: [homeBattery, 'Enter at least one entity.'],
      invalid_battery_entity: [homeBattery, 'Entity IDs look like sensor.battery_level.'],
      invalid_boiler_entity: [homeBoiler, 'Entity IDs look like sensor.boiler_temperature.'],
      invalid_interval: [homeInterval, 'Choose how often to update.']
    };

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
      if (seconds < 5) return 'just now';
      if (seconds < 90) return seconds + ' s ago';
      if (seconds < 5400) return Math.round(seconds / 60) + ' min ago';
      return Math.round(seconds / 3600) + ' h ago';
    }

    function describeReading(reading, formatValue) {
      const shown = reading.value === null ? '' : formatValue(reading.value) + ', ' + formatAge(reading.age_s);
      if (reading.status === 'ok') return shown;
      const problem = homeStatusText[reading.status] || '';
      return shown && problem ? problem + ' Last value: ' + shown + '.' : problem;
    }

    function setHomeBadge(kind, text) {
      homeBadge.textContent = text;
      homeBadge.className = 'fw-badge fw-badge--' + kind;
    }

    function renderHome(data, fillForm) {
      if (fillForm) {
        homeUrl.value = data.url;
        homeToken.value = '';
        homeBattery.value = data.battery_entity;
        homeBoiler.value = data.boiler_entity;
        homeInterval.value = String(data.interval);
      }
      homeToken.placeholder = data.token_set ? 'Saved' : '';
      homeTokenHint.textContent = data.token_set
        ? 'Leave empty to keep the saved token.'
        : 'In Home Assistant, open your profile, go to Security and create a long-lived access token.';

      document.getElementById('home-battery-status').textContent =
        describeReading(data.battery, v => formatNumber(v, 0) + '%');
      document.getElementById('home-boiler-status').textContent =
        describeReading(data.boiler, v => formatNumber(toUnit(v, currentTempUnit), 1) + ' °' + currentTempUnit);

      homeFetchBtn.disabled = !data.configured;
      homeClearBtn.disabled = !data.configured;

      const used = [data.battery.status, data.boiler.status].filter(s => s !== 'not_set');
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
      homeMessage.textContent = 'Saving…';
      try {
        // Sent as a form body, so the token never appears in a URL.
        const res = await fetch('/api/home', { method: 'POST', body: new URLSearchParams(new FormData(homeForm)) });
        const json = await res.json();
        if (res.ok) {
          renderHome(json, true);
          homeMessage.textContent = 'Saved.';
          setTimeout(pollHome, 1500);
        } else {
          const [field, text] = homeErrors[json.error] || [null, 'The device did not accept these settings.'];
          homeMessage.textContent = text;
          if (field) {
            field.setAttribute('aria-invalid', 'true');
            field.focus();
          }
        }
      } catch (e) {
        homeMessage.textContent = "Couldn't save. Check your connection to the device and try again.";
      }
      homeSaveBtn.disabled = false;
    });

    async function homeAction(path, done) {
      try {
        const res = await fetch(path, { method: 'POST' });
        if (!res.ok) throw new Error('bad status');
        homeMessage.textContent = done;
      } catch (e) {
        homeMessage.textContent = 'The device did not respond. Try again.';
      }
    }

    homeFetchBtn.addEventListener('click', async () => {
      await homeAction('/api/home/fetch', 'Updating…');
      setTimeout(async () => {
        await pollHome();
        if (homeMessage.textContent === 'Updating…') homeMessage.textContent = '';
      }, 1500);
    });

    homeClearBtn.addEventListener('click', async () => {
      if (!confirm('Remove the Home Assistant address, token and entities from this device?')) return;
      clearHomeErrors();
      await homeAction('/api/home/clear', 'Disconnected.');
      homeLoaded = false;
      await pollHome();
    });

    async function pollState() {
      try {
        const res = await fetch('/api/state', { cache: 'no-store' });
        if (!res.ok) throw new Error('bad status');
        const json = await res.json();
        renderMetrics(json);
        renderFirmwareFromState(json);
        statusText.textContent = 'Live';
      } catch (e) {
        statusText.textContent = 'Loading';
      }
    }

    // The hostname carries a per-device MAC suffix, so show the one in use.
    document.getElementById('footer-ip').textContent = 'Device: ' + window.location.host;

    // Poll local state every 5s, which includes the backend's OTA status
    setInterval(() => {
      pollState();
      if (tabPanels.home.classList.contains('tab-panel--active')) pollHome();
    }, 5000);
    pollState();
