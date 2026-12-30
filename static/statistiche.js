(function () {
    "use strict";

    const PALETTE = [
        "var(--chart-1)",
        "var(--chart-2)",
        "var(--chart-3)",
        "var(--chart-4)",
        "var(--chart-5)",
        "var(--chart-6)",
        "var(--chart-7)",
        "var(--chart-8)",
        "var(--chart-9)",
        "var(--chart-10)",
        "var(--chart-11)",
        "var(--chart-12)",
    ];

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

    function colorFor(index) {
        return PALETTE[index % PALETTE.length];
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
        $("navbar").hidden = false;
        const displayName = (user.fullName || "").trim() || (user.userName || "").trim();
        $("user-name").textContent = displayName;
        $("user-local").hidden = !user.local;
        $("logout-oidc").hidden = !!user.local;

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
                const color = colorFor(index);
                const seconds = Number(subject.minutes) * 60;
                const fraction = seconds / totalSeconds;
                const dash = fraction * circumference;
                const dashOffset = -(offsetSeconds / totalSeconds) * circumference;
                offsetSeconds += seconds;
                return `<circle class="donut-segment" data-index="${index}"
                    cx="110" cy="110" r="${radius}" fill="none"
                    style="stroke:${color}" stroke-width="28"
                    stroke-dasharray="${dash.toFixed(3)} ${(circumference - dash).toFixed(3)}"
                    stroke-dashoffset="${dashOffset.toFixed(3)}"
                    transform="rotate(-90 110 110)">
                    <title>${escapeHtml(subject.materia)}: ${escapeHtml(formatDuration(subject.minutes))} (${escapeHtml(formatPercent(subject.percentage))})</title>
                </circle>`;
            })
            .join("");

        const legend = subjects
            .map((subject, index) => {
                const color = colorFor(index);
                return `<li class="legend-item" data-index="${index}"
                    title="${escapeHtml(subject.materia)}: ${escapeHtml(formatDuration(subject.minutes))} · ${escapeHtml(String(subject.slots))} sessioni">
                    <span class="legend-dot" style="background:${color}"></span>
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

    function renderDailyChart(stats) {
        const container = $("daily-chart");
        const byDate = new Map((stats.days || []).map((d) => [d.date, d]));
        const today = new Date();
        today.setHours(0, 0, 0, 0);

        const entries = [];
        for (let i = 29; i >= 0; i--) {
            const date = new Date(today);
            date.setDate(today.getDate() - i);
            const key = dateKey(date);
            const item = byDate.get(key) || { minutes: 0, slots: 0 };
            entries.push({
                date,
                minutes: Number(item.minutes) || 0,
                slots: Number(item.slots) || 0,
            });
        }

        const max = Math.max(...entries.map((e) => e.minutes), 0);
        const periodTotal = entries.reduce((sum, e) => sum + e.minutes, 0);

        if (max <= 0) {
            container.innerHTML = `<div class="chart-empty">Nessuno studio negli ultimi 30 giorni.</div>`;
            $("daily-meta").textContent = "";
            return;
        }

        const activeDays = entries.filter((e) => e.minutes > 0).length;
        $("daily-meta").textContent = `${formatDuration(periodTotal)} · ${activeDays} giorni attivi`;

        container.innerHTML = `
            <div class="daily-bars">
                ${entries
                    .map((entry, index) => {
                        const pct = max > 0 ? Math.max((entry.minutes / max) * 100, entry.minutes > 0 ? 4 : 0) : 0;
                        const isMax = entry.minutes > 0 && entry.minutes === max;
                        const isToday = index === entries.length - 1;
                        const showLabel = isToday || index % 5 === 0 || index === 0;
                        const label = isToday
                            ? "Oggi"
                            : entry.date.toLocaleDateString("it-IT", { day: "2-digit", month: "2-digit" });
                        const title = `${formatDayLabel(entry.date)}: ${formatDuration(entry.minutes)}${entry.slots ? ` · ${entry.slots} sessioni` : ""}`;
                        return `<div class="bar-col" title="${escapeHtml(title)}">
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
                            const color = colorFor(index);
                            const pct = Math.max(0, Math.min(100, Number(subject.percentage) || 0));
                            return `<tr>
                                <td>
                                    <span class="subject-cell">
                                        <span class="legend-dot" style="background:${color}"></span>
                                        <span>${escapeHtml(subject.materia)}</span>
                                    </span>
                                </td>
                                <td class="num">${escapeHtml(String(subject.slots))}</td>
                                <td class="num">${escapeHtml(formatDuration(subject.minutes))}</td>
                                <td class="share-cell">
                                    <div class="share-wrap">
                                        <div class="share-track">
                                            <div class="share-fill" style="width:${pct.toFixed(1)}%;background:${color}"></div>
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
        renderDailyChart(stats);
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

    async function load() {
        $("error").hidden = true;
        $("empty").hidden = true;
        $("dashboard").hidden = true;
        $("loading").hidden = false;

        try {
            const [userResponse, statsResponse] = await Promise.all([
                fetch("user"),
                fetch("stats"),
            ]);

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
            $("loading").hidden = true;
            renderStats(stats);
        } catch (error) {
            console.error(error);
            showError("Impossibile caricare le statistiche. Riprova tra qualche istante.");
        }
    }

    document.addEventListener("DOMContentLoaded", () => {
        updateClock();
        setInterval(updateClock, 1000);
        $("retry-btn").addEventListener("click", load);
        load();
    });
})();
