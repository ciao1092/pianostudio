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
    });

    document.addEventListener("keydown", (event) => {
        if (event.key !== "Escape") return;
        const openMenu = document.querySelector("details.user-menu[open]");
        if (!openMenu) return;
        openMenu.removeAttribute("open");
        const summary = openMenu.querySelector("summary");
        if (summary) summary.focus();
    });
})();
