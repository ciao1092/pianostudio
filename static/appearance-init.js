(() => {
    "use strict";

    const COLOR_MODE_KEY = "pianostudio.colorMode";
    const UI_THEME_KEY = "pianostudio.uiTheme";
    const VALID_MODES = ["auto", "light", "dark"];
    const VALID_THEMES = ["classic", "bootstrap", "bootstrap2", "material3"];

    function readValue(key, valid, fallback) {
        try {
            const value = window.localStorage.getItem(key);
            return valid.includes(value) ? value : fallback;
        } catch (error) {
            return fallback;
        }
    }

    function readUiTheme() {
        try {
            let value = window.localStorage.getItem(UI_THEME_KEY);
            if (value === "material2") {
                value = "material3";
                window.localStorage.setItem(UI_THEME_KEY, value);
            }
            return VALID_THEMES.includes(value) ? value : "bootstrap";
        } catch (error) {
            return "bootstrap";
        }
    }

    const root = document.documentElement;
    root.dataset.themeMode = readValue(COLOR_MODE_KEY, VALID_MODES, "auto");
    root.dataset.uiTheme = readUiTheme();
})();
