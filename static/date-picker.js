(() => {
    "use strict";

    const WEEKDAY_SHORT = ["Lun", "Mar", "Mer", "Gio", "Ven", "Sab", "Dom"];
    const MONTHS = [
        "gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno",
        "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre",
    ];
    const WEEKDAYS_LONG = [
        "domenica", "lunedì", "martedì", "mercoledì", "giovedì", "venerdì", "sabato",
    ];

    let popover = null;
    let state = null;
    const attached = new WeakMap();

    function pad(value) {
        return String(value).padStart(2, "0");
    }

    function toISODate(date) {
        return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`;
    }

    function parseISODate(value) {
        const match = /^(\d{4})-(\d{2})-(\d{2})$/.exec(String(value || "").trim());
        if (!match) return null;
        const year = Number(match[1]);
        const month = Number(match[2]) - 1;
        const day = Number(match[3]);
        const date = new Date(year, month, day);
        if (
            date.getFullYear() !== year ||
            date.getMonth() !== month ||
            date.getDate() !== day
        ) {
            return null;
        }
        return date;
    }

    function sameDay(a, b) {
        return Boolean(a && b) &&
            a.getFullYear() === b.getFullYear() &&
            a.getMonth() === b.getMonth() &&
            a.getDate() === b.getDate();
    }

    function capitalize(text) {
        return text ? text.charAt(0).toUpperCase() + text.slice(1) : text;
    }

    function formatDisplayDate(value) {
        const date = parseISODate(value);
        if (!date) return "";
        return date.toLocaleDateString("it-IT", {
            day: "2-digit",
            month: "2-digit",
            year: "numeric",
        });
    }

    function formatLongDate(date) {
        return `${WEEKDAYS_LONG[date.getDay()]} ${date.getDate()} ${MONTHS[date.getMonth()]} ${date.getFullYear()}`;
    }

    function formatTimeInput(raw) {
        const text = String(raw || "")
            .replace(/[.,]/g, ":")
            .replace(/[^\d:]/g, "");
        if (text.includes(":")) {
            const parts = text.split(":");
            const hours = parts[0].slice(0, 2);
            const minutes = parts.slice(1).join("").slice(0, 2);
            return `${hours}:${minutes}`;
        }
        const digits = text.replace(/\D/g, "").slice(0, 4);
        if (digits.length <= 2) return digits;
        return `${digits.slice(0, 2)}:${digits.slice(2)}`;
    }

    function parseTime(value) {
        const match = /^(\d{1,2}):(\d{2})$/.exec(String(value || "").trim());
        if (!match) return null;
        const hours = Number(match[1]);
        const minutes = Number(match[2]);
        if (hours > 23 || minutes > 59) return null;
        return `${pad(hours)}:${pad(minutes)}`;
    }

    function nowTime() {
        const now = new Date();
        return `${pad(now.getHours())}:${pad(now.getMinutes())}`;
    }

    function parsePickerValue(value, mode) {
        const raw = String(value || "").trim();
        const datePart = raw.slice(0, 10);
        let date = parseISODate(datePart);
        let time = null;

        if (mode === "datetime") {
            const timeMatch = /[T ](\d{1,2}:\d{2})/.exec(raw);
            time = parseTime(timeMatch ? timeMatch[1] : "");
        }

        if (!date) date = new Date();
        if (mode === "datetime" && !time) time = nowTime();
        return { date, time };
    }

    function ensurePopover() {
        if (popover) return popover;

        popover = document.createElement("div");
        popover.className = "date-picker-popover";
        popover.setAttribute("role", "dialog");
        popover.setAttribute("aria-label", "Seleziona data");
        popover.hidden = true;
        popover.innerHTML = `
            <div class="date-picker-header">
                <button type="button" class="date-picker-nav" data-dp-action="prev" aria-label="Mese precedente">
                    <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                        stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
                        <polyline points="15 18 9 12 15 6"></polyline>
                    </svg>
                </button>
                <span class="date-picker-month" data-dp-month></span>
                <button type="button" class="date-picker-nav" data-dp-action="next" aria-label="Mese successivo">
                    <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                        stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
                        <polyline points="9 18 15 12 9 6"></polyline>
                    </svg>
                </button>
            </div>
            <div class="date-picker-weekdays" aria-hidden="true">
                ${WEEKDAY_SHORT.map((day) => `<span>${day}</span>`).join("")}
            </div>
            <div class="date-picker-grid" data-dp-grid role="grid"></div>
            <div class="date-picker-time-row" data-dp-time-row hidden>
                <label for="date-picker-time-input">Ora</label>
                <input id="date-picker-time-input" type="text" class="date-picker-time-input"
                    inputmode="numeric" maxlength="5" autocomplete="off" spellcheck="false"
                    placeholder="HH:MM" data-dp-time />
            </div>
            <div class="date-picker-footer">
                <button type="button" class="date-picker-today" data-dp-action="today">Oggi</button>
                <div class="date-picker-actions" data-dp-actions hidden>
                    <button type="button" class="date-picker-cancel" data-dp-action="cancel">Annulla</button>
                    <button type="button" class="date-picker-apply" data-dp-action="apply">Applica</button>
                </div>
            </div>
        `;

        popover.addEventListener("click", handlePopoverClick);
        popover.addEventListener("input", (event) => {
            if (event.target.matches("[data-dp-time]")) {
                const formatted = formatTimeInput(event.target.value);
                if (event.target.value !== formatted) event.target.value = formatted;
                event.target.classList.remove("is-invalid");
                if (state) state.time = formatted;
            }
        });
        popover.addEventListener("keydown", (event) => {
            if (event.key === "Enter" && event.target.matches("[data-dp-time]")) {
                event.preventDefault();
                applySelection();
            }
        });

        document.body.appendChild(popover);
        return popover;
    }

    function render() {
        if (!popover || !state) return;
        const root = popover;
        const monthEl = root.querySelector("[data-dp-month]");
        const grid = root.querySelector("[data-dp-grid]");
        const timeRow = root.querySelector("[data-dp-time-row]");
        const actions = root.querySelector("[data-dp-actions]");
        const timeInput = root.querySelector("[data-dp-time]");

        const viewFirst = new Date(state.viewYear, state.viewMonth, 1);
        monthEl.textContent = `${capitalize(MONTHS[state.viewMonth])} ${state.viewYear}`;
        root.setAttribute(
            "aria-label",
            state.mode === "datetime" ? "Seleziona data e ora" : "Seleziona data"
        );

        timeRow.hidden = state.mode !== "datetime";
        actions.hidden = state.mode !== "datetime";
        if (state.mode === "datetime") {
            if (document.activeElement !== timeInput) {
                timeInput.value = state.time || "";
            }
            timeInput.classList.remove("is-invalid");
        }

        const firstOffset = (viewFirst.getDay() + 6) % 7;
        const startDate = new Date(state.viewYear, state.viewMonth, 1 - firstOffset);
        const today = new Date();
        const cells = [];
        for (let i = 0; i < 42; i++) {
            const date = new Date(
                startDate.getFullYear(),
                startDate.getMonth(),
                startDate.getDate() + i
            );
            const iso = toISODate(date);
            const classes = ["date-picker-day"];
            if (date.getMonth() !== state.viewMonth) classes.push("is-outside");
            if (sameDay(date, today)) classes.push("is-today");
            if (sameDay(date, state.selectedDate)) classes.push("is-selected");

            cells.push(`
                <button type="button" class="${classes.join(" ")}" data-dp-day="${iso}"
                    aria-label="${formatLongDate(date)}" aria-pressed="${sameDay(date, state.selectedDate) ? "true" : "false"}"
                    ${sameDay(date, today) ? 'aria-current="date"' : ""}>
                    ${date.getDate()}
                </button>
            `);
        }
        grid.innerHTML = cells.join("");
    }

    function positionPopover() {
        if (!popover || !state) return;
        const anchorRect = state.anchor.getBoundingClientRect();
        const popRect = popover.getBoundingClientRect();
        const margin = 8;

        let left = anchorRect.left;
        if (left + popRect.width > window.innerWidth - margin) {
            left = window.innerWidth - margin - popRect.width;
        }
        if (left < margin) left = margin;

        let top = anchorRect.bottom + 6;
        if (top + popRect.height > window.innerHeight - margin) {
            const above = anchorRect.top - popRect.height - 6;
            top = above >= margin
                ? above
                : Math.max(margin, window.innerHeight - margin - popRect.height);
        }

        popover.style.left = `${Math.round(left)}px`;
        popover.style.top = `${Math.round(top)}px`;
    }

    function handleDocumentPointerDown(event) {
        if (!popover || popover.hidden) return;
        if (popover.contains(event.target)) return;
        if (state && state.anchor && state.anchor.contains(event.target)) return;
        close(false);
    }

    function handleDocumentKeyDown(event) {
        if (!popover || popover.hidden) return;
        if (event.key === "Escape") {
            event.preventDefault();
            event.stopPropagation();
            close(true);
            return;
        }
        if (event.key === "Tab") {
            const focusables = [...popover.querySelectorAll("button:not([disabled]), input:not([disabled])")]
                .filter((el) => !el.closest("[hidden]"));
            if (!focusables.length) return;
            const first = focusables[0];
            const last = focusables[focusables.length - 1];
            if (event.shiftKey && document.activeElement === first) {
                event.preventDefault();
                last.focus();
            } else if (!event.shiftKey && document.activeElement === last) {
                event.preventDefault();
                first.focus();
            }
        }
    }

    function handleViewportChange() {
        if (popover && !popover.hidden) positionPopover();
    }

    function attachGlobalListeners() {
        document.addEventListener("mousedown", handleDocumentPointerDown, true);
        document.addEventListener("keydown", handleDocumentKeyDown, true);
        window.addEventListener("resize", handleViewportChange);
        window.addEventListener("scroll", handleViewportChange, true);
    }

    function detachGlobalListeners() {
        document.removeEventListener("mousedown", handleDocumentPointerDown, true);
        document.removeEventListener("keydown", handleDocumentKeyDown, true);
        window.removeEventListener("resize", handleViewportChange);
        window.removeEventListener("scroll", handleViewportChange, true);
    }

    function close(restoreFocus = true) {
        if (!popover || popover.hidden) return;
        const returnFocus = state && state.anchor;
        if (returnFocus) returnFocus.setAttribute("aria-expanded", "false");
        popover.hidden = true;
        detachGlobalListeners();
        state = null;
        if (restoreFocus && returnFocus && typeof returnFocus.focus === "function") {
            returnFocus.focus({ preventScroll: true });
        }
    }

    function open(options) {
        const anchor = options && options.anchor;
        if (!anchor) return;
        if (popover && !popover.hidden) {
            if (state && state.anchor === anchor) {
                close(true);
                return;
            }
            close(false);
        }

        const mode = options.mode === "datetime" ? "datetime" : "date";
        const parsed = parsePickerValue(options.value, mode);
        const selectedDate = parsed.date;
        const root = ensurePopover();
        const timeInput = root.querySelector("[data-dp-time]");

        state = {
            anchor,
            mode,
            selectedDate,
            time: parsed.time || "",
            viewYear: selectedDate.getFullYear(),
            viewMonth: selectedDate.getMonth(),
            onSelect: typeof options.onSelect === "function" ? options.onSelect : null,
        };

        if (timeInput) timeInput.value = state.time;
        root.hidden = false;
        anchor.setAttribute("aria-expanded", "true");
        render();
        positionPopover();
        attachGlobalListeners();

        const selectedCell = root.querySelector(".date-picker-day.is-selected");
        if (selectedCell) {
            selectedCell.focus({ preventScroll: true });
        } else {
            const firstDay = root.querySelector(".date-picker-day:not(.is-outside)");
            if (firstDay) firstDay.focus({ preventScroll: true });
        }
    }

    function selectDate(date) {
        if (!state) return;
        state.selectedDate = date;
        state.viewYear = date.getFullYear();
        state.viewMonth = date.getMonth();
        if (state.mode === "date") {
            finishSelect(toISODate(date));
            return;
        }
        render();
        positionPopover();
        const selectedCell = popover.querySelector(".date-picker-day.is-selected");
        if (selectedCell) selectedCell.focus({ preventScroll: true });
    }

    function finishSelect(value) {
        if (!state) return;
        const callback = state.onSelect;
        close(true);
        if (callback) callback(value);
    }

    function applySelection() {
        if (!state) return;
        const timeInput = popover.querySelector("[data-dp-time]");
        const time = parseTime(timeInput ? timeInput.value : state.time);
        if (!time) {
            if (timeInput) {
                timeInput.classList.add("is-invalid");
                timeInput.focus();
            }
            return;
        }
        state.time = time;
        finishSelect(`${toISODate(state.selectedDate)}T${time}`);
    }

    function handlePopoverClick(event) {
        if (!state) return;
        const actionButton = event.target.closest("[data-dp-action]");
        if (actionButton) {
            const action = actionButton.dataset.dpAction;
            if (action === "prev") {
                state.viewMonth -= 1;
                if (state.viewMonth < 0) {
                    state.viewMonth = 11;
                    state.viewYear -= 1;
                }
                render();
                positionPopover();
            } else if (action === "next") {
                state.viewMonth += 1;
                if (state.viewMonth > 11) {
                    state.viewMonth = 0;
                    state.viewYear += 1;
                }
                render();
                positionPopover();
            } else if (action === "today") {
                selectDate(new Date());
            } else if (action === "cancel") {
                close(true);
            } else if (action === "apply") {
                applySelection();
            }
            return;
        }

        const dayButton = event.target.closest("[data-dp-day]");
        if (dayButton) {
            const date = parseISODate(dayButton.dataset.dpDay);
            if (date) selectDate(date);
        }
    }

    function updateTriggerLabel(input) {
        const trigger = input ? attached.get(input) : null;
        if (!trigger) return;
        const label = trigger.querySelector("[data-date-picker-label]");
        if (label) {
            label.textContent = formatDisplayDate(input.value) || "Seleziona data";
        }
    }

    function attach(trigger, input, options = {}) {
        if (!trigger || !input || attached.has(input)) return;
        attached.set(input, trigger);
        trigger.setAttribute("aria-haspopup", "dialog");
        trigger.setAttribute("aria-expanded", "false");

        trigger.addEventListener("click", () => {
            if (popover && !popover.hidden && state && state.anchor === trigger) {
                close(true);
                return;
            }
            open({
                anchor: trigger,
                mode: options.mode || trigger.dataset.datePickerMode || "date",
                value: input.value,
                onSelect: (value) => {
                    input.value = value;
                    updateTriggerLabel(input);
                    input.dispatchEvent(new Event("input", { bubbles: true }));
                    input.dispatchEvent(new Event("change", { bubbles: true }));
                },
            });
        });

        updateTriggerLabel(input);
    }

    function resolveInput(inputOrId) {
        if (!inputOrId) return null;
        return typeof inputOrId === "string" ? document.getElementById(inputOrId) : inputOrId;
    }

    function setValue(inputOrId, value) {
        const input = resolveInput(inputOrId);
        if (!input) return;
        input.value = value || "";
        updateTriggerLabel(input);
    }

    function initAttachedPickers() {
        document.querySelectorAll("[data-date-picker-target]").forEach((trigger) => {
            const input = document.getElementById(trigger.dataset.datePickerTarget);
            if (input) attach(trigger, input);
        });
    }

    window.PianoStudioDatePicker = {
        open,
        close: () => close(true),
        attach,
        setValue,
        formatDisplayDate,
    };

    if (document.readyState === "loading") {
        document.addEventListener("DOMContentLoaded", initAttachedPickers);
    } else {
        initAttachedPickers();
    }
})();
