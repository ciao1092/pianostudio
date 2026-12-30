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

    function updateRangeSummary(range) {
        const el = $("range-summary");
        el.classList.remove("is-error");
        if (!range) {
            el.textContent = "";
            return;
        }
        if (range.preset === "all") {
            el.textContent = "Tutto lo storico";
            return;
        }
        if (range.preset === "today") {
            el.textContent = `Oggi, ${formatRangeDate(range.from)}`;
            return;
        }
        el.textContent = `Dal ${formatRangeDate(range.from)} al ${formatRangeDate(range.to)}`;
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

    function renderSummary(stats) {
        const s = stats.summary;
        const topSubject = stats.subjects && stats.subjects.length > 0 ? stats.subjects[0] : null;

        const cards = [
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

    function renderStats(stats) {
        const summary = stats.summary || {};
        if ((Number(summary.totalMinutes) || 0) <= 0 && (Number(summary.totalSlots) || 0) === 0) {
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
        $("error").hidden = true;
        $("empty").hidden = true;
        $("dashboard").hidden = true;
        $("loading").hidden = false;

        try {
            const params = new URLSearchParams();
            if (currentRange && currentRange.from) params.set("from", dateKey(currentRange.from));
            if (currentRange && currentRange.to) params.set("to", dateKey(currentRange.to));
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
        $("range-from").value = dateKey(initialRange.from);
        $("range-to").value = dateKey(initialRange.to);
        updateRangeSummary(initialRange);

        rangePreset.addEventListener("change", () => {
            const preset = rangePreset.value;
            if (preset === "custom") {
                customFields.hidden = false;
                if (!currentRange || currentRange.preset !== "custom") {
                    const base = currentRange && currentRange.from && currentRange.to
                        ? currentRange
                        : computePresetRange("month");
                    $("range-from").value = dateKey(base.from);
                    $("range-to").value = dateKey(base.to);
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

        $("retry-btn").addEventListener("click", () => load());
        load();
    });
})();
