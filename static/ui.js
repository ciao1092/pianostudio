(() => {
    "use strict";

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
