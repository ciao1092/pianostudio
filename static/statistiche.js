(function () {
    "use strict";

    const WEEKDAYS = [
        { day: 1, short: "Lun", long: "Lunedì" },
        { day: 2, short: "Mar", long: "Martedì" },
        { day: 3, short: "Mer", long: "Mercoledì" },
        { day: 4, short: "Gio", long: "Giovedì" },
        { day: 5, short: "Ven", long: "Venerdì" },
        { day: 6, short: "Sab", long: "Sabato" },
        { day: 0, short: "Dom", long: "Domenica" },
    ];

    const $ = (id) => document.getElementById(id);

    const PRESET_TITLES = {
        today: "Attività di oggi",
        week: "Attività ultima settimana",
        month: "Attività ultimo mese",
        year: "Attività ultimo anno",
        all: "Attività complessiva",
        custom: "Attività nel periodo",
    };

    let currentRange = null;
    let loadSequence = 0;
    let currentStats = null;
    let exportBusy = false;
    let exportStatusTimer = null;

    function startOfDay(date) {
        const d = new Date(date);
        d.setHours(0, 0, 0, 0);
        return d;
    }

    function todayStart() {
        return startOfDay(new Date());
    }

    function addDays(date, amount) {
        const d = new Date(date);
        d.setDate(d.getDate() + amount);
        return d;
    }

    function computePresetRange(preset) {
        const today = todayStart();

        if (preset === "today") {
            return { preset, from: new Date(today), to: today };
        }
        if (preset === "week") {
            return { preset, from: addDays(today, -6), to: today };
        }
        if (preset === "month") {
            return { preset, from: addDays(today, -29), to: today };
        }
        if (preset === "year") {
            const start = new Date(today);
            start.setFullYear(start.getFullYear() - 1);
            start.setDate(start.getDate() + 1);
            return { preset, from: start, to: today };
        }
        if (preset === "all") {
            return { preset, from: null, to: null };
        }
        return null;
    }

    function formatRangeDate(date) {
        return date.toLocaleDateString("it-IT", {
            day: "numeric",
            month: "short",
            year: "numeric",
        });
    }

    function rangeSummaryText(range) {
        if (!range) return "";
        if (range.preset === "all") return "Tutto lo storico";
        if (range.preset === "today") {
            return `Oggi, ${formatRangeDate(range.from)}`;
        }
        return `Dal ${formatRangeDate(range.from)} al ${formatRangeDate(range.to)}`;
    }

    function updateRangeSummary(range) {
        const el = $("range-summary");
        el.classList.remove("is-error");
        el.textContent = rangeSummaryText(range);
    }

    function setRangeInputValue(id, value) {
        const input = $(id);
        if (window.PianoStudioDatePicker) {
            window.PianoStudioDatePicker.setValue(input, value);
        } else {
            input.value = value;
        }
    }

    function showRangeError(message) {
        const el = $("range-summary");
        el.textContent = message;
        el.classList.add("is-error");
    }

    function escapeHtml(value) {
        return String(value ?? "")
            .replace(/&/g, "&amp;")
            .replace(/</g, "&lt;")
            .replace(/>/g, "&gt;")
            .replace(/"/g, "&quot;")
            .replace(/'/g, "&#39;");
    }

    function formatDuration(minutes) {
        const total = Math.max(0, Math.round(Number(minutes) || 0));
        if (total === 0) return "0m";
        const h = Math.floor(total / 60);
        const m = total % 60;
        if (h === 0) return `${m}m`;
        if (m === 0) return `${h}h`;
        return `${h}h ${String(m).padStart(2, "0")}m`;
    }

    function formatShortDuration(minutes) {
        const total = Math.max(0, Math.round(Number(minutes) || 0));
        if (total === 0) return "";
        const h = Math.floor(total / 60);
        const m = total % 60;
        if (h === 0) return `${m}m`;
        if (m === 0) return `${h}h`;
        return `${h}h${String(m).padStart(2, "0")}`;
    }

    function subjectHue(name) {
        return window.PianoStudio && window.PianoStudio.subjectHue
            ? window.PianoStudio.subjectHue(name)
            : 220;
    }

    function formatPercent(value) {
        const n = Number(value) || 0;
        return `${n.toLocaleString("it-IT", { maximumFractionDigits: 1 })}%`;
    }

    function dateKey(date) {
        const y = date.getFullYear();
        const m = String(date.getMonth() + 1).padStart(2, "0");
        const d = String(date.getDate()).padStart(2, "0");
        return `${y}-${m}-${d}`;
    }

    function formatDayLabel(date) {
        return date.toLocaleDateString("it-IT", {
            weekday: "long",
            day: "numeric",
            month: "long",
            year: "numeric",
        });
    }

    function parseDayKey(key) {
        const parts = String(key).split("-").map(Number);
        if (parts.length !== 3 || parts.some(Number.isNaN)) return null;
        return new Date(parts[0], parts[1] - 1, parts[2]);
    }

    function renderUser(user) {
        if (!user) return;
        $("header-actions").hidden = false;
        const displayName = (user.fullName || "").trim() || (user.userName || "").trim();
        $("user-name").textContent = displayName;
        $("user-local").hidden = !user.local;

        const initial = displayName ? displayName.charAt(0).toUpperCase() : "?";
        $("avatar-initial").textContent = initial;

        if (user.picture) {
            const img = $("avatar-image");
            img.onload = () => {
                img.hidden = false;
                $("avatar-initial").hidden = true;
            };
            img.onerror = () => {
                img.hidden = true;
                $("avatar-initial").hidden = false;
            };
            img.src = "user/picture";
        }
    }

    function summaryCardsFor(stats) {
        const s = stats.summary || {};
        const topSubject = stats.subjects && stats.subjects.length > 0 ? stats.subjects[0] : null;

        return [
            {
                label: "Tempo totale",
                value: formatDuration(s.totalMinutes),
                hint: s.todayMinutes > 0
                    ? `Oggi: ${formatDuration(s.todayMinutes)}`
                    : "Nessuno studio oggi",
            },
            {
                label: "Sessioni",
                value: String(s.totalSlots),
                hint: s.totalSlots > 0
                    ? `Media ${formatDuration(s.averageSessionMinutes)} a sessione`
                    : "Nessuna sessione",
            },
            {
                label: "Materie",
                value: String(s.subjectCount),
                hint: topSubject
                    ? `Più studiata: ${topSubject.materia}`
                    : "Nessuna materia",
            },
            {
                label: "Giorni di studio",
                value: String(s.activeDays),
                hint: s.longestSessionMinutes > 0
                    ? `Sessione più lunga: ${formatDuration(s.longestSessionMinutes)}`
                    : "Nessuna attività",
            },
        ];
    }

    function renderSummary(stats) {
        const cards = summaryCardsFor(stats);

        $("summary-grid").innerHTML = cards
            .map(
                (card) => `
                <article class="summary-card">
                    <div class="summary-label">${escapeHtml(card.label)}</div>
                    <div class="summary-value">${escapeHtml(card.value)}</div>
                    <div class="summary-hint">${escapeHtml(card.hint)}</div>
                </article>`
            )
            .join("");
    }

    function renderSubjectChart(stats) {
        const container = $("subjects-chart");
        const subjects = (stats.subjects || []).filter((s) => Number(s.minutes) > 0);
        const totalMinutes = Number(stats.summary.totalMinutes) || 0;

        if (subjects.length === 0 || totalMinutes <= 0) {
            container.innerHTML = `<div class="chart-empty">Nessun dato per materia.</div>`;
            return;
        }

        const radius = 78;
        const circumference = 2 * Math.PI * radius;
        const totalSeconds = totalMinutes * 60;
        let offsetSeconds = 0;

        const segments = subjects
            .map((subject, index) => {
                const hue = subjectHue(subject.materia);
                const seconds = Number(subject.minutes) * 60;
                const fraction = seconds / totalSeconds;
                const dash = fraction * circumference;
                const dashOffset = -(offsetSeconds / totalSeconds) * circumference;
                offsetSeconds += seconds;
                return `<circle class="donut-segment" data-index="${index}"
                    cx="110" cy="110" r="${radius}" fill="none"
                    style="--subject-hue:${hue}" stroke-width="28"
                    stroke-dasharray="${dash.toFixed(3)} ${(circumference - dash).toFixed(3)}"
                    stroke-dashoffset="${dashOffset.toFixed(3)}"
                    transform="rotate(-90 110 110)">
                    <title>${escapeHtml(subject.materia)}: ${escapeHtml(formatDuration(subject.minutes))} (${escapeHtml(formatPercent(subject.percentage))})</title>
                </circle>`;
            })
            .join("");

        const legend = subjects
            .map((subject, index) => {
                const hue = subjectHue(subject.materia);
                return `<li class="legend-item" data-index="${index}"
                    title="${escapeHtml(subject.materia)}: ${escapeHtml(formatDuration(subject.minutes))} · ${escapeHtml(String(subject.slots))} sessioni">
                    <span class="legend-dot subject-accent" style="--subject-hue:${hue}"></span>
                    <span class="legend-name">${escapeHtml(subject.materia)}</span>
                    <span class="legend-value">${escapeHtml(formatDuration(subject.minutes))}</span>
                    <span class="legend-pct">${escapeHtml(formatPercent(subject.percentage))}</span>
                </li>`;
            })
            .join("");

        container.innerHTML = `
            <div class="pie-layout">
                <div class="donut-wrap" id="donut-wrap">
                    <svg viewBox="0 0 220 220" role="img" aria-label="Grafico a torta del tempo di studio per materia">
                        <circle cx="110" cy="110" r="${radius}" fill="none" style="stroke:var(--track)" stroke-width="28"></circle>
                        ${segments}
                    </svg>
                    <div class="donut-center">
                        <strong>${escapeHtml(formatDuration(totalMinutes))}</strong>
                        <span>totale</span>
                    </div>
                </div>
                <ul class="legend">${legend}</ul>
            </div>`;

        const wrap = $("donut-wrap");
        const items = container.querySelectorAll("[data-index]");

        function highlight(index) {
            wrap.classList.toggle("dimmed", index !== null);
            items.forEach((el) => {
                const active = index !== null && Number(el.dataset.index) === index;
                el.classList.toggle("active", active);
            });
        }

        container.querySelectorAll(".donut-segment, .legend-item").forEach((el) => {
            const index = Number(el.dataset.index);
            el.addEventListener("mouseenter", () => highlight(index));
            el.addEventListener("mouseleave", () => highlight(null));
        });
    }

    function renderWeekdayChart(stats) {
        const container = $("weekday-chart");
        const byDay = new Map((stats.weekdays || []).map((d) => [Number(d.dayOfWeek), d]));
        const entries = WEEKDAYS.map((w) => {
            const item = byDay.get(w.day) || { minutes: 0, slots: 0 };
            return { ...w, minutes: Number(item.minutes) || 0, slots: Number(item.slots) || 0 };
        });
        const max = Math.max(...entries.map((e) => e.minutes), 0);

        if (max <= 0) {
            container.innerHTML = `<div class="chart-empty">Nessun dato settimanale.</div>`;
            $("weekday-meta").textContent = "";
            return;
        }

        const best = entries.reduce((a, b) => (b.minutes > a.minutes ? b : a), entries[0]);

        container.innerHTML = `
            <div class="weekday-bars">
                ${entries
                    .map((entry) => {
                        const pct = max > 0 ? Math.max((entry.minutes / max) * 100, entry.minutes > 0 ? 3 : 0) : 0;
                        const isMax = entry.minutes > 0 && entry.minutes === max;
                        return `<div class="bar-col" title="${escapeHtml(entry.long)}: ${escapeHtml(formatDuration(entry.minutes))} · ${escapeHtml(String(entry.slots))} sessioni">
                            <span class="bar-value">${entry.minutes > 0 ? escapeHtml(formatShortDuration(entry.minutes)) : ""}</span>
                            <div class="bar-track">
                                <div class="bar-fill${isMax ? " max" : ""}" style="height:${pct.toFixed(1)}%"></div>
                            </div>
                            <span class="bar-label">${escapeHtml(entry.short)}</span>
                        </div>`;
                    })
                    .join("")}
            </div>`;

        $("weekday-meta").textContent = `Giorno top: ${best.long}`;
    }

    function renderHourChart(stats) {
        const container = $("hour-chart");
        const byHour = new Map((stats.hours || []).map((h) => [Number(h.hour), h]));
        const entries = Array.from({ length: 24 }, (_, hour) => {
            const item = byHour.get(hour) || { minutes: 0, slots: 0 };
            return { hour, minutes: Number(item.minutes) || 0, slots: Number(item.slots) || 0 };
        });
        const max = Math.max(...entries.map((e) => e.minutes), 0);

        if (max <= 0) {
            container.innerHTML = `<div class="chart-empty">Nessun dato orario.</div>`;
            $("hours-meta").textContent = "";
            return;
        }

        const best = entries.reduce((a, b) => (b.minutes > a.minutes ? b : a), entries[0]);

        container.innerHTML = `
            <div class="hour-bars">
                ${entries
                    .map((entry) => {
                        const pct = max > 0 ? Math.max((entry.minutes / max) * 100, entry.minutes > 0 ? 3 : 0) : 0;
                        const isMax = entry.minutes > 0 && entry.minutes === max;
                        const label = String(entry.hour).padStart(2, "0");
                        const primary = entry.hour % 3 === 0;
                        return `<div class="bar-col" title="${escapeHtml(label)}:00–${escapeHtml(String((entry.hour + 1) % 24).padStart(2, "0"))}:00 · ${escapeHtml(formatDuration(entry.minutes))} · ${escapeHtml(String(entry.slots))} sessioni">
                            <div class="bar-track">
                                <div class="bar-fill${isMax ? " max" : ""}" style="height:${pct.toFixed(1)}%"></div>
                            </div>
                            <span class="bar-label ${primary ? "primary" : "secondary"}">${escapeHtml(primary ? label : "")}</span>
                        </div>`;
                    })
                    .join("")}
            </div>`;

        $("hours-meta").textContent = `Fascia top: ${String(best.hour).padStart(2, "0")}:00`;
    }

    function renderDailyChart(stats, range) {
        const container = $("daily-chart");
        const today = todayStart();
        const summary = stats.summary || {};

        let chartFrom;
        let chartTo;
        if (range && range.from && range.to) {
            chartFrom = startOfDay(range.from);
            chartTo = startOfDay(range.to);
        } else if (range && range.preset === "all") {
            chartFrom = parseDayKey(summary.firstStudyDate) || today;
            chartTo = parseDayKey(summary.lastStudyDate) || today;
        } else {
            chartTo = today;
            chartFrom = addDays(today, -29);
        }

        if (chartTo < chartFrom) {
            chartTo = chartFrom;
        }

        const totalDays = Math.round((chartTo - chartFrom) / 86400000) + 1;
        const filteredDays = [];
        let activeDays = 0;
        let periodTotal = 0;

        for (const item of stats.days || []) {
            const date = parseDayKey(item.date);
            if (!date || date < chartFrom || date > chartTo) continue;
            const minutes = Number(item.minutes) || 0;
            filteredDays.push({
                date,
                key: item.date,
                minutes,
                slots: Number(item.slots) || 0,
            });
            if (minutes > 0) activeDays++;
            periodTotal += minutes;
        }

        let mode = "day";
        let entries = [];

        if (totalDays <= 62) {
            mode = "day";
            const byDate = new Map(filteredDays.map((d) => [d.key, d]));
            for (let i = 0; i < totalDays; i++) {
                const date = addDays(chartFrom, i);
                const item = byDate.get(dateKey(date)) || { minutes: 0, slots: 0 };
                entries.push({
                    date,
                    label: date.toLocaleDateString("it-IT", { day: "2-digit", month: "2-digit" }),
                    title: `${formatDayLabel(date)}: ${formatDuration(item.minutes)}${item.slots ? ` · ${item.slots} sessioni` : ""}`,
                    minutes: item.minutes,
                    slots: item.slots,
                    isToday: date.getTime() === today.getTime(),
                });
            }
        } else if (totalDays <= 600) {
            mode = "month";
            const buckets = new Map();
            const startMonth = new Date(chartFrom.getFullYear(), chartFrom.getMonth(), 1);
            const endMonth = new Date(chartTo.getFullYear(), chartTo.getMonth(), 1);
            for (let m = new Date(startMonth); m <= endMonth; m.setMonth(m.getMonth() + 1)) {
                const key = `${m.getFullYear()}-${String(m.getMonth() + 1).padStart(2, "0")}`;
                buckets.set(key, { date: new Date(m), minutes: 0, slots: 0 });
            }
            for (const day of filteredDays) {
                const key = `${day.date.getFullYear()}-${String(day.date.getMonth() + 1).padStart(2, "0")}`;
                const bucket = buckets.get(key);
                if (!bucket) continue;
                bucket.minutes += day.minutes;
                bucket.slots += day.slots;
            }
            entries = Array.from(buckets.values()).map((bucket) => {
                const sameYear = bucket.date.getFullYear() === today.getFullYear();
                return {
                    date: bucket.date,
                    label: bucket.date.toLocaleDateString("it-IT", { month: "short" }) +
                        (sameYear ? "" : ` ${String(bucket.date.getFullYear()).slice(-2)}`),
                    title: `${bucket.date.toLocaleDateString("it-IT", { month: "long", year: "numeric" })}: ${formatDuration(bucket.minutes)}${bucket.slots ? ` · ${bucket.slots} sessioni` : ""}`,
                    minutes: bucket.minutes,
                    slots: bucket.slots,
                };
            });
        } else {
            mode = "year";
            const buckets = new Map();
            for (let year = chartFrom.getFullYear(); year <= chartTo.getFullYear(); year++) {
                buckets.set(year, { date: new Date(year, 0, 1), minutes: 0, slots: 0 });
            }
            for (const day of filteredDays) {
                const bucket = buckets.get(day.date.getFullYear());
                if (!bucket) continue;
                bucket.minutes += day.minutes;
                bucket.slots += day.slots;
            }
            entries = Array.from(buckets.values()).map((bucket) => ({
                date: bucket.date,
                label: String(bucket.date.getFullYear()),
                title: `${bucket.date.getFullYear()}: ${formatDuration(bucket.minutes)}${bucket.slots ? ` · ${bucket.slots} sessioni` : ""}`,
                minutes: bucket.minutes,
                slots: bucket.slots,
            }));
        }

        $("daily-title").textContent = PRESET_TITLES[range ? range.preset : "month"] || "Attività";
        $("daily-subtitle").textContent =
            mode === "day"
                ? "Minuti di studio giorno per giorno"
                : mode === "month"
                    ? "Minuti di studio mese per mese"
                    : "Minuti di studio anno per anno";

        const max = Math.max(...entries.map((e) => e.minutes), 0);

        if (max <= 0) {
            container.innerHTML = `<div class="chart-empty">Nessuno studio nel periodo selezionato.</div>`;
            $("daily-meta").textContent = "";
            return;
        }

        $("daily-meta").textContent = `${formatDuration(periodTotal)} · ${activeDays} giorni attivi`;

        const showAllLabels = entries.length <= 12;
        const labelStep = showAllLabels ? 1 : Math.ceil(entries.length / 7);
        const labelFor = (entry) => {
            if (mode === "day" && entry.isToday) return "Oggi";
            return entry.label;
        };

        container.innerHTML = `
            <div class="daily-bars" style="grid-template-columns: repeat(${entries.length}, minmax(0, 1fr))">
                ${entries
                    .map((entry, index) => {
                        const pct = max > 0 ? Math.max((entry.minutes / max) * 100, entry.minutes > 0 ? 4 : 0) : 0;
                        const isMax = entry.minutes > 0 && entry.minutes === max;
                        const isLast = index === entries.length - 1;
                        const showLabel = showAllLabels || index === 0 || isLast || index % labelStep === 0;
                        const label = labelFor(entry);
                        return `<div class="bar-col" title="${escapeHtml(entry.title)}">
                            <div class="bar-track">
                                <div class="bar-fill${isMax ? " max" : ""}" style="height:${pct.toFixed(1)}%"></div>
                            </div>
                            <span class="bar-label ${showLabel ? "primary" : "secondary"}">${escapeHtml(showLabel ? label : "")}</span>
                        </div>`;
                    })
                    .join("")}
            </div>`;
    }

    function renderSubjectsTable(stats) {
        const container = $("subjects-table");
        const subjects = stats.subjects || [];

        if (subjects.length === 0) {
            container.innerHTML = `<div class="chart-empty">Nessuna materia registrata.</div>`;
            return;
        }

        container.innerHTML = `
            <table class="subjects-table">
                <thead>
                    <tr>
                        <th>Materia</th>
                        <th class="num">Sessioni</th>
                        <th class="num">Tempo</th>
                        <th>Quota</th>
                    </tr>
                </thead>
                <tbody>
                    ${subjects
                        .map((subject, index) => {
                            const hue = subjectHue(subject.materia);
                            const pct = Math.max(0, Math.min(100, Number(subject.percentage) || 0));
                            return `<tr>
                                <td>
                                    <span class="subject-cell subject-accent" style="--subject-hue:${hue}">
                                        <span class="legend-dot"></span>
                                        <span class="subject-name">${escapeHtml(subject.materia)}</span>
                                    </span>
                                </td>
                                <td class="num">${escapeHtml(String(subject.slots))}</td>
                                <td class="num">${escapeHtml(formatDuration(subject.minutes))}</td>
                                <td class="share-cell">
                                    <div class="share-wrap">
                                        <div class="share-track">
                                            <div class="share-fill subject-accent" style="width:${pct.toFixed(1)}%;--subject-hue:${hue}"></div>
                                        </div>
                                        <span class="share-pct">${escapeHtml(formatPercent(subject.percentage))}</span>
                                    </div>
                                </td>
                            </tr>`;
                        })
                        .join("")}
                </tbody>
            </table>`;
    }

    function setExportStatus(message, isError = false) {
        const el = $("export-status");
        if (!el) return;
        el.textContent = message || "";
        el.classList.toggle("is-error", !!isError);
        clearTimeout(exportStatusTimer);
        if (message) {
            exportStatusTimer = setTimeout(() => {
                el.textContent = "";
                el.classList.remove("is-error");
            }, 3500);
        }
    }

    function updateExportButton() {
        const button = $("export-image-btn");
        if (!button) return;
        button.disabled = exportBusy || !currentStats;
    }

    function canvasTheme() {
        const styles = getComputedStyle(document.documentElement);
        const bodyStyles = getComputedStyle(document.body);
        const read = (name, fallback) => (styles.getPropertyValue(name) || "").trim() || fallback;
        return {
            bg: read("--bg", "#f8f9fa"),
            surface: read("--surface", "#ffffff"),
            surface2: read("--surface-2", "#f5f5f5"),
            text: read("--text", "#212529"),
            textSecondary: read("--text-secondary", "#495057"),
            textMuted: read("--text-muted", "#6c757d"),
            border: read("--border", "#dee2e6"),
            track: read("--track", "#e9ecef"),
            accent: read("--accent", "#0d6efd"),
            fontFamily: bodyStyles.fontFamily || "system-ui, sans-serif",
            subjectSaturation: read("--subject-saturation", "65%"),
            subjectLightness: read("--subject-lightness", "45%"),
        };
    }

    function drawRoundedRect(ctx, x, y, width, height, radius) {
        const r = Math.min(radius, width / 2, height / 2);
        ctx.beginPath();
        ctx.moveTo(x + r, y);
        ctx.lineTo(x + width - r, y);
        ctx.quadraticCurveTo(x + width, y, x + width, y + r);
        ctx.lineTo(x + width, y + height - r);
        ctx.quadraticCurveTo(x + width, y + height, x + width - r, y + height);
        ctx.lineTo(x + r, y + height);
        ctx.quadraticCurveTo(x, y + height, x, y + height - r);
        ctx.lineTo(x, y + r);
        ctx.quadraticCurveTo(x, y, x + r, y);
        ctx.closePath();
    }

    function setCanvasFont(ctx, theme, weight, size) {
        ctx.font = `${weight} ${size}px ${theme.fontFamily}`;
    }

    function truncateCanvasText(ctx, text, maxWidth) {
        const value = String(text ?? "");
        if (ctx.measureText(value).width <= maxWidth) return value;
        let low = 0;
        let high = value.length;
        while (low < high) {
            const mid = Math.ceil((low + high) / 2);
            const candidate = value.slice(0, mid).trimEnd() + "…";
            if (ctx.measureText(candidate).width <= maxWidth) low = mid;
            else high = mid - 1;
        }
        return value.slice(0, low).trimEnd() + "…";
    }

    function drawCanvasCard(ctx, theme, x, y, width, height, radius) {
        ctx.save();
        ctx.shadowColor = "rgba(0, 0, 0, 0.12)";
        ctx.shadowBlur = 24;
        ctx.shadowOffsetY = 8;
        ctx.fillStyle = theme.surface;
        drawRoundedRect(ctx, x, y, width, height, radius);
        ctx.fill();
        ctx.restore();

        ctx.strokeStyle = theme.border;
        ctx.lineWidth = 1.5;
        drawRoundedRect(ctx, x + 0.75, y + 0.75, width - 1.5, height - 1.5, radius);
        ctx.stroke();
    }

    function subjectCanvasColor(name, theme) {
        const hue = subjectHue(name);
        return `hsl(${hue}, ${theme.subjectSaturation}, ${theme.subjectLightness})`;
    }

    function buildStatsImageCanvas(stats) {
        const canvas = document.createElement("canvas");
        canvas.width = 1080;
        canvas.height = 1920;
        const ctx = canvas.getContext("2d");
        const theme = canvasTheme();
        const W = canvas.width;
        const H = canvas.height;
        const margin = 60;
        const contentW = W - margin * 2;
        const s = stats.summary || {};

        ctx.fillStyle = theme.bg;
        ctx.fillRect(0, 0, W, H);

        // Header
        ctx.fillStyle = theme.accent;
        drawRoundedRect(ctx, margin, 68, 44, 6, 3);
        ctx.fill();
        setCanvasFont(ctx, theme, 700, 21);
        ctx.fillStyle = theme.accent;
        ctx.textAlign = "left";
        ctx.textBaseline = "alphabetic";
        ctx.fillText("PIANO DI STUDIO", margin, 104);
        setCanvasFont(ctx, theme, 800, 66);
        ctx.fillStyle = theme.text;
        ctx.fillText("Statistiche", margin, 174);
        setCanvasFont(ctx, theme, 500, 26);
        ctx.fillStyle = theme.textMuted;
        ctx.fillText(
            truncateCanvasText(ctx, rangeSummaryText(currentRange), contentW),
            margin,
            216
        );
        ctx.strokeStyle = theme.border;
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.moveTo(margin, 242);
        ctx.lineTo(W - margin, 242);
        ctx.stroke();

        // Summary cards
        const cards = summaryCardsFor(stats);
        const gridY = 278;
        const cardGap = 22;
        const summaryCardW = (contentW - cardGap) / 2;
        const summaryCardH = 166;
        cards.forEach((card, index) => {
            const col = index % 2;
            const row = Math.floor(index / 2);
            const x = margin + col * (summaryCardW + cardGap);
            const y = gridY + row * (summaryCardH + cardGap);
            drawCanvasCard(ctx, theme, x, y, summaryCardW, summaryCardH, 22);

            setCanvasFont(ctx, theme, 700, 20);
            ctx.fillStyle = theme.textMuted;
            ctx.textAlign = "left";
            ctx.fillText(card.label.toUpperCase(), x + 28, y + 42);

            setCanvasFont(ctx, theme, 800, 54);
            ctx.fillStyle = theme.accent;
            ctx.fillText(truncateCanvasText(ctx, card.value, summaryCardW - 56), x + 28, y + 102);

            setCanvasFont(ctx, theme, 500, 21);
            ctx.fillStyle = theme.textMuted;
            ctx.fillText(truncateCanvasText(ctx, card.hint, summaryCardW - 56), x + 28, y + 140);
        });

        // Subject breakdown
        const subjectCardY = 664;
        const subjectCardH = 628;
        drawCanvasCard(ctx, theme, margin, subjectCardY, contentW, subjectCardH, 24);
        setCanvasFont(ctx, theme, 700, 34);
        ctx.fillStyle = theme.text;
        ctx.textAlign = "left";
        ctx.fillText("Tempo per materia", margin + 40, subjectCardY + 58);
        setCanvasFont(ctx, theme, 500, 22);
        ctx.fillStyle = theme.textMuted;
        ctx.fillText("Ripartizione del tempo di studio", margin + 40, subjectCardY + 94);

        const subjects = (stats.subjects || []).filter((subject) => Number(subject.minutes) > 0);
        const totalMinutes = Number(s.totalMinutes) || 0;
        let legendSubjects = subjects.map((subject) => ({
            materia: subject.materia,
            minutes: Number(subject.minutes) || 0,
            percentage: Number(subject.percentage) || 0,
            aggregate: false,
        }));
        if (legendSubjects.length > 6) {
            const top = legendSubjects.slice(0, 5);
            const rest = legendSubjects.slice(5);
            const restMinutes = rest.reduce((sum, subject) => sum + subject.minutes, 0);
            top.push({
                materia: "Altri",
                minutes: restMinutes,
                percentage: totalMinutes > 0 ? (restMinutes / totalMinutes) * 100 : 0,
                aggregate: true,
            });
            legendSubjects = top;
        }

        const donutCx = margin + 210;
        const donutCy = subjectCardY + 350;
        const donutR = 132;
        ctx.beginPath();
        ctx.arc(donutCx, donutCy, donutR, 0, Math.PI * 2);
        ctx.strokeStyle = theme.track;
        ctx.lineWidth = 54;
        ctx.stroke();

        if (legendSubjects.length > 0 && totalMinutes > 0) {
            let angle = -Math.PI / 2;
            legendSubjects.forEach((subject) => {
                const fraction = Math.max(0, subject.minutes / totalMinutes);
                const span = fraction * Math.PI * 2;
                if (span <= 0) return;
                const gap = legendSubjects.length > 1 ? Math.min(0.018, span * 0.1) : 0;
                ctx.beginPath();
                ctx.arc(donutCx, donutCy, donutR, angle + gap / 2, angle + span - gap / 2);
                ctx.strokeStyle = subject.aggregate
                    ? theme.textMuted
                    : subjectCanvasColor(subject.materia, theme);
                ctx.lineWidth = 54;
                ctx.stroke();
                angle += span;
            });
        }

        setCanvasFont(ctx, theme, 800, 52);
        ctx.fillStyle = theme.text;
        ctx.textAlign = "center";
        ctx.fillText(formatDuration(s.totalMinutes), donutCx, donutCy + 8);
        setCanvasFont(ctx, theme, 700, 19);
        ctx.fillStyle = theme.textMuted;
        ctx.fillText("TOTALE", donutCx, donutCy + 42);

        const legendX = margin + 430;
        const legendW = margin + contentW - 40 - legendX;
        const legendStartY = subjectCardY + 146;
        const legendRowH = 72;
        if (legendSubjects.length === 0) {
            setCanvasFont(ctx, theme, 500, 24);
            ctx.fillStyle = theme.textMuted;
            ctx.textAlign = "left";
            ctx.fillText("Nessun dato per materia.", legendX, legendStartY + 20);
        } else {
            legendSubjects.forEach((subject, index) => {
                const y = legendStartY + index * legendRowH;
                ctx.fillStyle = subject.aggregate
                    ? theme.textMuted
                    : subjectCanvasColor(subject.materia, theme);
                ctx.beginPath();
                ctx.arc(legendX + 8, y + 20, 8, 0, Math.PI * 2);
                ctx.fill();

                setCanvasFont(ctx, theme, 600, 26);
                ctx.fillStyle = theme.text;
                ctx.textAlign = "left";
                ctx.fillText(
                    truncateCanvasText(ctx, subject.materia, legendW - 28),
                    legendX + 28,
                    y + 26
                );
                setCanvasFont(ctx, theme, 500, 21);
                ctx.fillStyle = theme.textMuted;
                ctx.fillText(
                    `${formatDuration(subject.minutes)} · ${formatPercent(subject.percentage)}`,
                    legendX + 28,
                    y + 56
                );
            });
        }

        // Weekday chart
        const weekCardY = 1316;
        const weekCardH = 416;
        drawCanvasCard(ctx, theme, margin, weekCardY, contentW, weekCardH, 24);
        const byDay = new Map((stats.weekdays || []).map((day) => [Number(day.dayOfWeek), day]));
        const dayEntries = WEEKDAYS.map((weekday) => {
            const item = byDay.get(weekday.day) || { minutes: 0 };
            return { ...weekday, minutes: Number(item.minutes) || 0 };
        });
        const maxDay = Math.max(...dayEntries.map((entry) => entry.minutes), 0);

        setCanvasFont(ctx, theme, 700, 34);
        ctx.fillStyle = theme.text;
        ctx.textAlign = "left";
        ctx.fillText("Giorni della settimana", margin + 40, weekCardY + 58);
        setCanvasFont(ctx, theme, 500, 22);
        ctx.fillStyle = theme.textMuted;
        ctx.fillText("Quando studi di più durante la settimana", margin + 40, weekCardY + 94);

        if (maxDay > 0) {
            const best = dayEntries.reduce((a, b) => (b.minutes > a.minutes ? b : a), dayEntries[0]);
            setCanvasFont(ctx, theme, 500, 21);
            ctx.fillStyle = theme.textMuted;
            ctx.textAlign = "right";
            ctx.fillText(`Giorno top: ${best.long}`, W - margin - 40, weekCardY + 58);
        }

        const chartX = margin + 44;
        const chartW = contentW - 88;
        const barGap = 16;
        const barW = (chartW - barGap * 6) / 7;
        const chartTop = weekCardY + 148;
        const chartBottom = weekCardY + 326;
        const chartH = chartBottom - chartTop;
        dayEntries.forEach((entry, index) => {
            const x = chartX + index * (barW + barGap);
            ctx.fillStyle = theme.track;
            drawRoundedRect(ctx, x, chartTop, barW, chartH, 12);
            ctx.fill();

            if (entry.minutes > 0 && maxDay > 0) {
                const barH = Math.max(10, (entry.minutes / maxDay) * chartH);
                const barY = chartBottom - barH;
                ctx.fillStyle = theme.accent;
                drawRoundedRect(ctx, x, barY, barW, barH, 10);
                ctx.fill();

                setCanvasFont(ctx, theme, 600, 18);
                ctx.fillStyle = theme.textSecondary;
                ctx.textAlign = "center";
                ctx.fillText(formatShortDuration(entry.minutes), x + barW / 2, barY - 10);
            }

            setCanvasFont(ctx, theme, 600, 22);
            ctx.fillStyle = entry.minutes > 0 ? theme.textSecondary : theme.textMuted;
            ctx.textAlign = "center";
            ctx.fillText(entry.short, x + barW / 2, chartBottom + 34);
        });

        // Footer
        const now = new Date();
        const generatedAt = `${now.toLocaleDateString("it-IT", {
            day: "numeric",
            month: "short",
            year: "numeric",
        })} alle ${now.toLocaleTimeString("it-IT", {
            hour: "2-digit",
            minute: "2-digit",
        })}`;
        ctx.strokeStyle = theme.border;
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.moveTo(margin, 1768);
        ctx.lineTo(W - margin, 1768);
        ctx.stroke();
        setCanvasFont(ctx, theme, 500, 20);
        ctx.fillStyle = theme.textMuted;
        ctx.textAlign = "left";
        ctx.fillText(`Generato il ${generatedAt}`, margin, 1814);
        setCanvasFont(ctx, theme, 700, 22);
        ctx.fillStyle = theme.accent;
        ctx.textAlign = "right";
        ctx.fillText("Piano di studio", W - margin, 1814);

        return canvas;
    }

    function buildStatsImageBlob(stats) {
        return new Promise((resolve, reject) => {
            const canvas = buildStatsImageCanvas(stats);
            if (!canvas || typeof canvas.toBlob !== "function") {
                reject(new Error("Canvas non disponibile"));
                return;
            }
            canvas.toBlob((blob) => {
                if (blob) resolve(blob);
                else reject(new Error("Impossibile creare l'immagine"));
            }, "image/png");
        });
    }

    function triggerImageDownload(blob, filename) {
        const url = URL.createObjectURL(blob);
        const link = document.createElement("a");
        link.href = url;
        link.download = filename;
        document.body.appendChild(link);
        link.click();
        link.remove();
        setTimeout(() => URL.revokeObjectURL(url), 10000);
    }

    async function shareStatsImage() {
        if (!currentStats || exportBusy) return;
        exportBusy = true;
        updateExportButton();
        setExportStatus("Preparazione immagine…");

        try {
            const blob = await buildStatsImageBlob(currentStats);
            const filename = `piano-di-studio-statistiche-${dateKey(new Date())}.png`;
            let shared = false;

            if (navigator.share && navigator.canShare) {
                let file;
                try {
                    file = new File([blob], filename, { type: "image/png" });
                } catch (error) {
                    file = null;
                }
                if (file && navigator.canShare({ files: [file] })) {
                    try {
                        await navigator.share({
                            files: [file],
                            title: "Statistiche – Piano di studio",
                            text: "Le mie statistiche di studio",
                        });
                        shared = true;
                    } catch (error) {
                        if (error && error.name === "AbortError") {
                            setExportStatus("");
                            return;
                        }
                    }
                }
            }

            if (!shared) {
                triggerImageDownload(blob, filename);
            }
            setExportStatus(shared ? "Immagine condivisa." : "Immagine salvata.");
        } catch (error) {
            console.error(error);
            setExportStatus("Impossibile creare l'immagine. Riprova.", true);
        } finally {
            exportBusy = false;
            updateExportButton();
        }
    }

    function renderStats(stats) {
        const summary = stats.summary || {};
        if ((Number(summary.totalMinutes) || 0) <= 0 && (Number(summary.totalSlots) || 0) === 0) {
            currentStats = null;
            updateExportButton();
            const isAll = !currentRange || currentRange.preset === "all";
            $("empty-title").textContent = isAll
                ? "Ancora nessuno studio registrato"
                : "Nessuno studio nel periodo selezionato";
            $("empty-text").textContent = isAll
                ? "Quando aggiungi degli slot al tuo piano di studio (esclusi quelli chiamati «Pausa»), qui vedrai le tue statistiche."
                : "Prova a scegliere un intervallo di date diverso o seleziona «Tutto».";
            $("dashboard").hidden = true;
            $("empty").hidden = false;
            return;
        }

        currentStats = stats;
        updateExportButton();
        $("empty").hidden = true;
        $("dashboard").hidden = false;

        renderSummary(stats);
        renderSubjectChart(stats);
        renderWeekdayChart(stats);
        renderHourChart(stats);
        renderDailyChart(stats, currentRange);
        renderSubjectsTable(stats);
    }

    function updateClock() {
        const now = new Date();
        const dateEl = $("current-date");
        const timeEl = $("current-time");
        if (dateEl) {
            dateEl.textContent = now.toLocaleDateString("it-IT", {
                weekday: "long",
                year: "numeric",
                month: "long",
                day: "numeric",
            });
        }
        if (timeEl) {
            timeEl.textContent = now.toLocaleTimeString("it-IT");
        }
    }

    function showError(message) {
        currentStats = null;
        updateExportButton();
        $("loading").hidden = true;
        $("dashboard").hidden = true;
        $("empty").hidden = true;
        $("error").hidden = false;
        $("error-message").textContent = message;
    }

    function readCustomRange() {
        const fromValue = $("range-from").value;
        const toValue = $("range-to").value;

        if (!fromValue || !toValue) {
            showRangeError("Seleziona sia la data di inizio sia la data di fine.");
            return null;
        }

        const from = parseDayKey(fromValue);
        const to = parseDayKey(toValue);
        if (!from || !to) {
            showRangeError("Date non valide.");
            return null;
        }
        if (from > to) {
            showRangeError("La data di inizio deve precedere la data di fine.");
            return null;
        }

        return { preset: "custom", from, to };
    }

    function applyRange(range) {
        currentRange = range;
        updateRangeSummary(range);
        load();
    }

    async function load() {
        const sequence = ++loadSequence;
        currentStats = null;
        updateExportButton();
        setExportStatus("");
        $("error").hidden = true;
        $("empty").hidden = true;
        $("dashboard").hidden = true;
        $("loading").hidden = false;

        try {
            if (window.PianoStudio && window.PianoStudio.syncExcludedStatsSlots) {
                await window.PianoStudio.syncExcludedStatsSlots();
            }

            const params = new URLSearchParams();
            if (currentRange && currentRange.from) params.set("from", dateKey(currentRange.from));
            if (currentRange && currentRange.to) params.set("to", dateKey(currentRange.to));
            const excludedIds = window.PianoStudio && window.PianoStudio.getExcludedStatsSlots
                ? window.PianoStudio.getExcludedStatsSlots()
                : [];
            if (excludedIds.length > 0) params.set("exclude", excludedIds.join(","));
            const query = params.toString();
            const statsUrl = query ? `stats?${query}` : "stats";

            const [userResponse, statsResponse] = await Promise.all([
                fetch("user"),
                fetch(statsUrl),
            ]);

            if (sequence !== loadSequence) return;

            if (userResponse.ok) {
                try {
                    renderUser(await userResponse.json());
                } catch (error) {
                    console.error(error);
                }
            }

            if (statsResponse.status === 401) {
                showError("Sessione scaduta. Ricarica la pagina o effettua nuovamente l'accesso.");
                return;
            }

            if (!statsResponse.ok) {
                throw new Error(`HTTP ${statsResponse.status}`);
            }

            const stats = await statsResponse.json();
            if (sequence !== loadSequence) return;

            $("loading").hidden = true;
            renderStats(stats);
        } catch (error) {
            if (sequence !== loadSequence) return;
            console.error(error);
            showError("Impossibile caricare le statistiche. Riprova tra qualche istante.");
        }
    }

    document.addEventListener("DOMContentLoaded", () => {
        updateClock();
        setInterval(updateClock, 1000);

        const rangePreset = $("range-preset");
        const customFields = $("range-custom");
        const initialPreset = rangePreset.value || "month";
        const initialRange = computePresetRange(initialPreset) || computePresetRange("month");

        currentRange = initialRange;
        setRangeInputValue("range-from", dateKey(initialRange.from));
        setRangeInputValue("range-to", dateKey(initialRange.to));
        updateRangeSummary(initialRange);

        rangePreset.addEventListener("change", () => {
            const preset = rangePreset.value;
            if (preset === "custom") {
                customFields.hidden = false;
                if (!currentRange || currentRange.preset !== "custom") {
                    const base = currentRange && currentRange.from && currentRange.to
                        ? currentRange
                        : computePresetRange("month");
                    setRangeInputValue("range-from", dateKey(base.from));
                    setRangeInputValue("range-to", dateKey(base.to));
                }
                return;
            }

            customFields.hidden = true;
            const range = computePresetRange(preset);
            if (range) applyRange(range);
        });

        $("range-apply").addEventListener("click", () => {
            const range = readCustomRange();
            if (range) applyRange(range);
        });

        $("fullscreen-btn").addEventListener("click", async () => {
            const fsElement = document.fullscreenElement || document.webkitFullscreenElement;
            try {
                if (fsElement) {
                    const exit = document.exitFullscreen || document.webkitExitFullscreen;
                    if (exit) await exit.call(document);
                } else {
                    const root = document.documentElement;
                    const request = root.requestFullscreen || root.webkitRequestFullscreen;
                    if (request) {
                        const result = request.call(root);
                        if (result && result.catch) await result;
                    }
                }
            } catch (error) {
                console.error("Schermo intero non disponibile:", error);
            }
        });

        $("export-image-btn").addEventListener("click", shareStatsImage);
        $("retry-btn").addEventListener("click", () => load());
        load();
    });
})();
