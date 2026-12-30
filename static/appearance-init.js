(() => {
    "use strict";

    const COLOR_MODE_KEY = "pianostudio.colorMode";
    const UI_THEME_KEY = "pianostudio.uiTheme";
    const VALID_MODES = ["auto", "light", "dark"];
    const VALID_THEMES = ["classic", "bootstrap", "bootstrap2", "material2"];

    function readValue(key, valid, fallback) {
        try {
            const value = window.localStorage.getItem(key);
            return valid.includes(value) ? value : fallback;
        } catch (error) {
            return fallback;
        }
    }

    const root = document.documentElement;
    root.dataset.themeMode = readValue(COLOR_MODE_KEY, VALID_MODES, "auto");
    root.dataset.uiTheme = readValue(UI_THEME_KEY, VALID_THEMES, "bootstrap");
})();
