(() => {
    "use strict";

    const SUBJECT_HUE_STORAGE_KEY = "pianostudio.subjectHues.v1";
    let subjectHueMap = {};

    function normalizeSubjectName(name) {
        return String(name || "")
            .toLowerCase()
            .normalize("NFD")
            .replace(/[\u0300-\u036f]/g, "")
            .replace(/\u2019/g, "'")
            .trim()
            .replace(/\s+/g, " ");
    }

    function isPausaSubject(name) {
        return normalizeSubjectName(name).includes("pausa");
    }

    function readStoredSubjectHues() {
        try {
            const raw = window.localStorage.getItem(SUBJECT_HUE_STORAGE_KEY);
            const parsed = raw ? JSON.parse(raw) : {};
            return parsed && typeof parsed === "object" ? parsed : {};
        } catch (error) {
            return {};
        }
    }

    function storeSubjectHues() {
        try {
            window.localStorage.setItem(SUBJECT_HUE_STORAGE_KEY, JSON.stringify(subjectHueMap));
        } catch (error) {
            // Storage unavailable: keep the per-page mapping in memory.
        }
    }

    function hueDistance(a, b) {
        const diff = Math.abs(a - b) % 360;
        return Math.min(diff, 360 - diff);
    }

    function pickDistinctHue(usedHues) {
        if (usedHues.length === 0) return 210;
        let bestHue = 210;
        let bestScore = -1;
        // Golden-angle stepping visits every integer hue on the wheel.
        for (let i = 0; i < 360; i++) {
            const hue = (210 + i * 137) % 360;
            const score = Math.min(...usedHues.map((used) => hueDistance(hue, used)));
            if (score > bestScore) {
                bestScore = score;
                bestHue = hue;
            }
        }
        return bestHue;
    }

    function subjectHue(name) {
        const normalized = normalizeSubjectName(name);
        if (!normalized) return 210;
        if (isPausaSubject(name)) return 152;

        const stored = readStoredSubjectHues();
        Object.assign(subjectHueMap, stored);
        if (Number.isFinite(subjectHueMap[normalized])) {
            return subjectHueMap[normalized];
        }

        const usedHues = Object.values(subjectHueMap).filter((hue) => Number.isFinite(hue));
        const hue = pickDistinctHue(usedHues);
        subjectHueMap[normalized] = hue;
        storeSubjectHues();
        return hue;
    }

    subjectHueMap = readStoredSubjectHues();
    window.addEventListener("storage", (event) => {
        if (event.key === SUBJECT_HUE_STORAGE_KEY) {
            subjectHueMap = readStoredSubjectHues();
        }
    });

    const EXCLUDED_STATS_STORAGE_KEY = "pianostudio.excludedStatsSlots.v1";

    function normalizeExcludedStatsIds(ids) {
        const list = Array.isArray(ids) ? ids : [];
        const normalized = list
            .map(value => Number(value))
            .filter(value => Number.isInteger(value) && value > 0);
        return [...new Set(normalized)].sort((a, b) => a - b);
    }

    function getExcludedStatsSlots() {
        try {
            const raw = window.localStorage.getItem(EXCLUDED_STATS_STORAGE_KEY);
            const parsed = raw ? JSON.parse(raw) : [];
            return normalizeExcludedStatsIds(parsed);
        } catch (error) {
            return [];
        }
    }

    function setExcludedStatsSlots(ids) {
        const normalized = normalizeExcludedStatsIds(ids);
        try {
            window.localStorage.setItem(EXCLUDED_STATS_STORAGE_KEY, JSON.stringify(normalized));
        } catch (error) {
            // Storage unavailable: keep the change for this page view.
        }
        return normalized;
    }

    const EXCLUDED_STATS_SYNCED_KEY = "pianostudio.excludedStatsServerSync.v1";
    let excludedStatsSyncPromise = null;

    function hasExcludedStatsSyncMarker() {
        try {
            return window.localStorage.getItem(EXCLUDED_STATS_SYNCED_KEY) === "true";
        } catch (error) {
            return false;
        }
    }

    function markExcludedStatsSynced() {
        try {
            window.localStorage.setItem(EXCLUDED_STATS_SYNCED_KEY, "true");
        } catch (error) {
            // Storage unavailable: legacy sync will simply be attempted again.
        }
    }

    function syncExcludedStatsSlots() {
        if (excludedStatsSyncPromise) return excludedStatsSyncPromise;

        excludedStatsSyncPromise = (async () => {
            const localIds = getExcludedStatsSlots();
            const idsToSync = hasExcludedStatsSyncMarker() ? [] : localIds;
            try {
                const response = await fetch("slot-exclusions/sync", {
                    method: "POST",
                    headers: {
                        "Content-Type": "application/json",
                    },
                    body: JSON.stringify({ ids: idsToSync }),
                });
                if (!response.ok) return localIds;

                const data = await response.json();
                if (data && Array.isArray(data.excludedIds)) {
                    markExcludedStatsSynced();
                    return setExcludedStatsSlots(data.excludedIds);
                }
            } catch (error) {
                console.error("Impossibile sincronizzare le esclusioni statistiche:", error);
            }
            return localIds;
        })();

        return excludedStatsSyncPromise;
    }

    window.PianoStudio = window.PianoStudio || {};
    window.PianoStudio.subjectHue = subjectHue;
    window.PianoStudio.isPausa = isPausaSubject;
    window.PianoStudio.getExcludedStatsSlots = getExcludedStatsSlots;
    window.PianoStudio.setExcludedStatsSlots = setExcludedStatsSlots;
    window.PianoStudio.syncExcludedStatsSlots = syncExcludedStatsSlots;

    const COLOR_MODE_KEY = "pianostudio.colorMode";
    const UI_THEME_KEY = "pianostudio.uiTheme";
    const VALID_COLOR_MODES = ["auto", "light", "dark"];
    const VALID_UI_THEMES = ["classic", "bootstrap"];
    let appearanceModal = null;
    let appearanceReturnFocus = null;

    function readAppearanceValue(key, valid, fallback) {
        try {
            const value = window.localStorage.getItem(key);
            return valid.includes(value) ? value : fallback;
        } catch (error) {
            return fallback;
        }
    }

    function writeAppearanceValue(key, value) {
        try {
            window.localStorage.setItem(key, value);
        } catch (error) {
            // Storage unavailable: apply the change for the current page only.
        }
    }

    function getColorMode() {
        const value = document.documentElement.dataset.themeMode;
        return VALID_COLOR_MODES.includes(value)
            ? value
            : readAppearanceValue(COLOR_MODE_KEY, VALID_COLOR_MODES, "auto");
    }

    function getUiTheme() {
        const value = document.documentElement.dataset.uiTheme;
        return VALID_UI_THEMES.includes(value)
            ? value
            : readAppearanceValue(UI_THEME_KEY, VALID_UI_THEMES, "classic");
    }

    function applyAppearanceFromStorage() {
        document.documentElement.dataset.themeMode =
            readAppearanceValue(COLOR_MODE_KEY, VALID_COLOR_MODES, getColorMode());
        document.documentElement.dataset.uiTheme =
            readAppearanceValue(UI_THEME_KEY, VALID_UI_THEMES, getUiTheme());
    }

    function setColorMode(mode) {
        if (!VALID_COLOR_MODES.includes(mode)) return;
        document.documentElement.dataset.themeMode = mode;
        writeAppearanceValue(COLOR_MODE_KEY, mode);
        syncAppearanceControls();
    }

    function setUiTheme(theme) {
        if (!VALID_UI_THEMES.includes(theme)) return;
        document.documentElement.dataset.uiTheme = theme;
        writeAppearanceValue(UI_THEME_KEY, theme);
        syncAppearanceControls();
    }

    function syncAppearanceControls() {
        const mode = getColorMode();
        const theme = getUiTheme();

        document.querySelectorAll("[data-color-mode]").forEach((button) => {
            const active = button.dataset.colorMode === mode;
            button.classList.toggle("is-active", active);
            button.setAttribute("aria-pressed", active ? "true" : "false");
        });

        if (!appearanceModal) return;
        appearanceModal.querySelectorAll('input[name="appearanceColorMode"]').forEach((input) => {
            input.checked = input.value === mode;
        });
        appearanceModal.querySelectorAll('input[name="appearanceUiTheme"]').forEach((input) => {
            input.checked = input.value === theme;
        });
    }

    function closeAppearanceModal() {
        if (!appearanceModal || appearanceModal.hidden) return;
        appearanceModal.hidden = true;
        if (appearanceReturnFocus && typeof appearanceReturnFocus.focus === "function") {
            appearanceReturnFocus.focus();
        }
        appearanceReturnFocus = null;
    }

    function openAppearanceModal(trigger) {
        ensureAppearanceModal();
        appearanceReturnFocus = trigger || document.activeElement;
        syncAppearanceControls();
        appearanceModal.hidden = false;
        const closeButton = appearanceModal.querySelector(".appearance-modal-close");
        if (closeButton) closeButton.focus();
    }

    function ensureAppearanceModal() {
        if (appearanceModal) return appearanceModal;

        const backdrop = document.createElement("div");
        backdrop.className = "appearance-modal-backdrop";
        backdrop.hidden = true;
        backdrop.innerHTML = `
            <div class="appearance-modal" role="dialog" aria-modal="true" aria-labelledby="appearance-modal-title">
                <div class="appearance-modal-header">
                    <h2 id="appearance-modal-title">Impostazioni aspetto</h2>
                    <button type="button" class="appearance-modal-close" aria-label="Chiudi">×</button>
                </div>
                <p class="appearance-modal-subtitle">Scegli il tema e lo stile dell'interfaccia.</p>

                <section class="appearance-section">
                    <h3 class="appearance-section-title">Modalità colore</h3>
                    <div class="appearance-choice-grid" role="radiogroup" aria-label="Modalità colore">
                        <label class="appearance-choice">
                            <input type="radio" name="appearanceColorMode" value="auto" />
                            <span>
                                <strong>Auto</strong>
                                <small>Segue il tema del sistema</small>
                            </span>
                        </label>
                        <label class="appearance-choice">
                            <input type="radio" name="appearanceColorMode" value="light" />
                            <span>
                                <strong>Chiaro</strong>
                                <small>Interfaccia chiara</small>
                            </span>
                        </label>
                        <label class="appearance-choice">
                            <input type="radio" name="appearanceColorMode" value="dark" />
                            <span>
                                <strong>Scuro</strong>
                                <small>Interfaccia scura</small>
                            </span>
                        </label>
                    </div>
                </section>

                <section class="appearance-section">
                    <h3 class="appearance-section-title">Stile interfaccia</h3>
                    <div class="appearance-choice-grid" role="radiogroup" aria-label="Stile interfaccia">
                        <label class="appearance-choice">
                            <input type="radio" name="appearanceUiTheme" value="classic" />
                            <span>
                                <strong>Classico</strong>
                                <small>Lo stile attuale di Piano di studio</small>
                            </span>
                        </label>
                        <label class="appearance-choice">
                            <input type="radio" name="appearanceUiTheme" value="bootstrap" />
                            <span>
                                <strong>Bootstrap 5</strong>
                                <small>Aspetto ispirato a Bootstrap 5</small>
                            </span>
                        </label>
                    </div>
                </section>

                <div class="appearance-modal-footer">
                    <button type="button" class="button-primary appearance-modal-done">Fine</button>
                </div>
            </div>
        `;
        document.body.appendChild(backdrop);
        appearanceModal = backdrop;

        backdrop.addEventListener("click", (event) => {
            if (event.target === backdrop) closeAppearanceModal();
        });
        backdrop.querySelector(".appearance-modal-close")
            .addEventListener("click", closeAppearanceModal);
        backdrop.querySelector(".appearance-modal-done")
            .addEventListener("click", closeAppearanceModal);
        backdrop.querySelectorAll('input[name="appearanceColorMode"]').forEach((input) => {
            input.addEventListener("change", () => {
                if (input.checked) setColorMode(input.value);
            });
        });
        backdrop.querySelectorAll('input[name="appearanceUiTheme"]').forEach((input) => {
            input.addEventListener("change", () => {
                if (input.checked) setUiTheme(input.value);
            });
        });

        return appearanceModal;
    }

    function setupAppearanceMenu(menu) {
        const panel = menu.querySelector(".user-menu-panel");
        if (!panel || panel.querySelector(".appearance-menu-section")) return;

        const section = document.createElement("div");
        section.className = "appearance-menu-section";
        section.innerHTML = `
            <div class="user-menu-divider" role="separator"></div>
            <button type="button" class="user-menu-item appearance-settings-trigger">
                <svg class="icon" width="16" height="16" viewBox="0 0 24 24" fill="none"
                    stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"
                    aria-hidden="true">
                    <circle cx="12" cy="12" r="3"></circle>
                    <path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06A1.65 1.65 0 0 0 4.68 15a1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06A1.65 1.65 0 0 0 9 4.68a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06A1.65 1.65 0 0 0 19.32 9a1.65 1.65 0 0 0 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1Z"></path>
                </svg>
                Impostazioni aspetto
            </button>
            <div class="appearance-mode-row">
                <span class="appearance-mode-label">Tema</span>
                <div class="appearance-mode-switch" role="group" aria-label="Modalità colore">
                    <button type="button" class="mode-option" data-color-mode="auto">Auto</button>
                    <button type="button" class="mode-option" data-color-mode="light">Chiaro</button>
                    <button type="button" class="mode-option" data-color-mode="dark">Scuro</button>
                </div>
            </div>
        `;

        const logoutForm = panel.querySelector(".user-menu-logout");
        if (logoutForm) {
            panel.insertBefore(section, logoutForm);
        } else {
            panel.appendChild(section);
        }

        const trigger = section.querySelector(".appearance-settings-trigger");
        trigger.addEventListener("click", () => {
            menu.removeAttribute("open");
            openAppearanceModal(trigger);
        });
        section.querySelectorAll("[data-color-mode]").forEach((button) => {
            button.addEventListener("click", () => setColorMode(button.dataset.colorMode));
        });
    }

    function initAppearanceControls() {
        applyAppearanceFromStorage();
        document.querySelectorAll("details.user-menu").forEach(setupAppearanceMenu);
        ensureAppearanceModal();
        syncAppearanceControls();
    }

    const STATISTICHE_HINT_STORAGE_KEY = "seen_statistiche_hint_v1";
    let dismissStatisticheHint = null;

    function hasSeenStatisticheHint() {
        try {
            return window.localStorage.getItem(STATISTICHE_HINT_STORAGE_KEY) === "true";
        } catch (error) {
            return false;
        }
    }

    function markStatisticheHintSeen() {
        try {
            window.localStorage.setItem(STATISTICHE_HINT_STORAGE_KEY, "true");
        } catch (error) {
            // Storage unavailable: the hint is still hidden for this page view.
        }
    }

    function initStatisticheHint() {
        if (hasSeenStatisticheHint()) return;

        const menu = document.querySelector("details.user-menu");
        const host = menu ? menu.parentElement : null;
        if (!menu || !host) return;

        const hint = document.createElement("div");
        hint.className = "stats-discovery-hint";
        hint.setAttribute("role", "status");
        hint.innerHTML = `
            <span class="stats-hint-caret" aria-hidden="true"></span>
            <div class="stats-hint-head">
                <span class="stats-hint-dot" aria-hidden="true"></span>
                <strong class="stats-hint-title">Novità: Statistiche</strong>
                <button type="button" class="stats-hint-close" aria-label="Chiudi suggerimento">×</button>
            </div>
            <p class="stats-hint-body">Trovi le nuove statistiche di studio nel menu del tuo profilo.</p>
            <div class="stats-hint-actions">
                <button type="button" class="stats-hint-dismiss">Ho capito</button>
            </div>
        `;
        host.appendChild(hint);
        menu.classList.add("has-discovery-dot");

        function dismiss() {
            markStatisticheHintSeen();
            menu.classList.remove("has-discovery-dot");
            if (hint.parentNode) hint.parentNode.removeChild(hint);
            dismissStatisticheHint = null;
        }

        dismissStatisticheHint = dismiss;
        hint.querySelector(".stats-hint-close").addEventListener("click", dismiss);
        hint.querySelector(".stats-hint-dismiss").addEventListener("click", dismiss);
        menu.addEventListener("toggle", () => {
            if (menu.open) dismiss();
        });
    }

    function closeUserMenus(except) {
        document.querySelectorAll("details.user-menu[open]").forEach((menu) => {
            if (menu !== except) {
                menu.removeAttribute("open");
            }
        });
    }

    document.addEventListener("click", (event) => {
        const openMenu = event.target.closest("details.user-menu");
        closeUserMenus(openMenu);
        if (event.target.closest('.user-menu a[href="statistiche"]') &&
            typeof dismissStatisticheHint === "function") {
            dismissStatisticheHint();
        }
    });

    document.addEventListener("keydown", (event) => {
        if (event.key !== "Escape") return;
        if (appearanceModal && !appearanceModal.hidden) {
            closeAppearanceModal();
            return;
        }
        if (typeof dismissStatisticheHint === "function") {
            dismissStatisticheHint();
        }
        const openMenu = document.querySelector("details.user-menu[open]");
        if (openMenu) {
            openMenu.removeAttribute("open");
            const summary = openMenu.querySelector("summary");
            if (summary) summary.focus();
        }
    });

    window.addEventListener("storage", (event) => {
        if (event.key === COLOR_MODE_KEY || event.key === UI_THEME_KEY) {
            applyAppearanceFromStorage();
            syncAppearanceControls();
        }
    });

    function initAppShell() {
        syncExcludedStatsSlots();
        initStatisticheHint();
        initAppearanceControls();
    }

    if (document.readyState === "loading") {
        document.addEventListener("DOMContentLoaded", initAppShell);
    } else {
        initAppShell();
    }
})();
