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

    window.PianoStudio = window.PianoStudio || {};
    window.PianoStudio.subjectHue = subjectHue;
    window.PianoStudio.isPausa = isPausaSubject;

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

    if (document.readyState === "loading") {
        document.addEventListener("DOMContentLoaded", initStatisticheHint);
    } else {
        initStatisticheHint();
    }
})();
