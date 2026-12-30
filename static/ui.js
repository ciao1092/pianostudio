(() => {
    "use strict";

    const COMMON_SUBJECT_HUES = {
        "italiano": 0,
        "latino": 12,
        "storia": 24,
        "filosofia": 45,
        "religione": 60,
        "greco": 95,
        "ed. fisica": 112,
        "educazione fisica": 112,
        "biologia": 135,
        "fisica": 180,
        "geografia": 202,
        "matematica": 221,
        "informatica": 247,
        "chimica": 270,
        "storia dell'arte": 292,
        "scienze": 315,
        "inglese": 333,
    };

    function normalizeSubjectName(name) {
        return String(name || "")
            .toLowerCase()
            .normalize("NFD")
            .replace(/[\u0300-\u036f]/g, "")
            .replace(/\u2019/g, "'")
            .trim()
            .replace(/\s+/g, " ");
    }

    function hashString(value) {
        let hash = 2166136261;
        for (let i = 0; i < value.length; i++) {
            hash ^= value.charCodeAt(i);
            hash = Math.imul(hash, 16777619);
        }
        return hash >>> 0;
    }

    function isPausaSubject(name) {
        return normalizeSubjectName(name).includes("pausa");
    }

    function subjectHue(name) {
        const normalized = normalizeSubjectName(name);
        if (!normalized) return 220;
        if (Object.prototype.hasOwnProperty.call(COMMON_SUBJECT_HUES, normalized)) {
            return COMMON_SUBJECT_HUES[normalized];
        }
        return hashString(normalized) % 360;
    }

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
