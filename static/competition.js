(function () {
    "use strict";

    const $ = (id) => document.getElementById(id);

    let currentUser = null;
    let overview = null;
    let detail = null;
    let selectedChallengeId = null;
    let selectedMonth = null;
    let detailSequence = 0;
    let creatingChallenge = false;
    let abandoningChallenge = false;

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

    function formatMonth(monthKey) {
        const parts = String(monthKey || "").split("-").map(Number);
        if (parts.length !== 2 || !parts[0] || !parts[1]) return String(monthKey || "");
        const date = new Date(parts[0], parts[1] - 1, 1);
        const label = date.toLocaleDateString("it-IT", {
            month: "long",
            year: "numeric",
        });
        return label.charAt(0).toUpperCase() + label.slice(1);
    }

    function initials(name) {
        const parts = String(name || "").trim().split(/\s+/).filter(Boolean);
        if (parts.length === 0) return "?";
        const letters = parts.slice(0, 2).map((part) => part.charAt(0)).join("");
        return letters.toUpperCase() || "?";
    }

    function pictureUrlFor(user, isSelf) {
        if (!user || !user.picture) return null;
        if (isSelf) return "user/picture";
        if (!user.id) return null;
        return `user/picture?ownerId=${encodeURIComponent(user.id)}`;
    }

    function avatarContent(name, pictureUrl) {
        const initial = escapeHtml(initials(name));
        if (!pictureUrl) return initial;
        return `<span class="avatar-initial">${initial}</span><img class="avatar-photo" src="${escapeHtml(pictureUrl)}" alt="" loading="lazy" />`;
    }

    function avatarMarkup(name, pictureUrl, className) {
        return `<span class="${className}" aria-hidden="true">${avatarContent(name, pictureUrl)}</span>`;
    }

    function wireAvatarImages(root) {
        if (!root) return;
        root.querySelectorAll("img.avatar-photo").forEach((img) => {
            const showFallback = () => img.remove();
            img.addEventListener("error", showFallback, { once: true });
            if (img.complete && img.naturalWidth === 0) {
                showFallback();
            }
        });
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

    function renderUser(user) {
        if (!user) return;
        $("header-actions").hidden = false;
        const displayName = (user.fullName || "").trim() || (user.userName || "").trim();
        $("user-name").textContent = displayName || "Utente";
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

    function showError(message) {
        $("loading").hidden = true;
        $("app").hidden = true;
        $("error").hidden = false;
        $("error-message").textContent = message;
    }

    function updateUrl() {
        try {
            const url = new URL(window.location.href);
            if (selectedChallengeId) {
                url.searchParams.set("challenge", String(selectedChallengeId));
            } else {
                url.searchParams.delete("challenge");
            }
            window.history.replaceState({}, "", url);
        } catch (error) {
            // Ignore history failures and keep the current URL.
        }
    }

    async function fetchOverview() {
        const response = await fetch("competition/overview");
        if (response.status === 401) {
            throw new Error("Sessione scaduta. Ricarica la pagina o effettua nuovamente l'accesso.");
        }
        if (!response.ok) {
            throw new Error(`HTTP ${response.status}`);
        }
        return response.json();
    }

    function renderSidebar() {
        const list = $("challenge-list");
        const challenges = overview && Array.isArray(overview.challenges) ? overview.challenges : [];

        if (challenges.length === 0) {
            list.innerHTML = "";
            $("sidebar-empty").hidden = false;
            return;
        }

        $("sidebar-empty").hidden = true;
        list.innerHTML = challenges
            .map((challenge) => {
                const winner = challenge.winner;
                const stateClass = winner === "me"
                    ? "is-winning"
                    : winner === "opponent"
                        ? "is-losing"
                        : "is-tie";
                const stateLabel = winner === "me" ? "Avanti" : winner === "opponent" ? "Dietro" : "Parità";
                const active = challenge.id === selectedChallengeId;
                const opponentPicture = pictureUrlFor(challenge.opponent, false);

                return `
                    <div class="challenge-row ${active ? "is-active" : ""}" role="listitem">
                        <button type="button" class="challenge-item ${active ? "is-active" : ""}"
                            data-challenge-id="${challenge.id}"
                            aria-current="${active ? "true" : "false"}">
                            ${avatarMarkup(challenge.opponent.displayName, opponentPicture, "challenge-avatar")}
                            <span class="challenge-item-text">
                                <span class="challenge-name">${escapeHtml(challenge.opponent.displayName)}</span>
                                <span class="challenge-meta">Tu ${escapeHtml(formatDuration(challenge.me.minutes))} · ${escapeHtml(formatDuration(challenge.opponentStats.minutes))}</span>
                            </span>
                            <span class="challenge-state ${stateClass}">${stateLabel}</span>
                        </button>
                        <button type="button" class="abandon-challenge-btn challenge-abandon-btn"
                            data-challenge-id="${challenge.id}"
                            title="Abbandona la sfida con ${escapeHtml(challenge.opponent.displayName)}"
                            aria-label="Abbandona la sfida con ${escapeHtml(challenge.opponent.displayName)}">
                            <svg class="icon" width="12" height="12" viewBox="0 0 24 24" fill="none"
                                stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"
                                aria-hidden="true">
                                <path d="M18 6 6 18"></path>
                                <path d="m6 6 12 12"></path>
                            </svg>
                        </button>
                    </div>`;
            })
            .join("");
        wireAvatarImages(list);
    }

    function metricRow(label, meValue, opponentValue, format) {
        const meNumber = Number(meValue) || 0;
        const opponentNumber = Number(opponentValue) || 0;
        const meBest = meNumber > opponentNumber;
        const opponentBest = opponentNumber > meNumber;

        return `
            <div class="metric-row">
                <span class="metric-value metric-me ${meBest ? "is-best" : ""}">${escapeHtml(format(meValue))}</span>
                <span class="metric-label">${escapeHtml(label)}</span>
                <span class="metric-value metric-opp ${opponentBest ? "is-best" : ""}">${escapeHtml(format(opponentValue))}</span>
            </div>`;
    }

    function renderDetail() {
        if (!detail || !selectedChallengeId) {
            $("detail-empty").hidden = false;
            $("challenge-detail").hidden = true;
            return;
        }

        const months = Array.isArray(detail.months) ? detail.months : [];
        if (months.length === 0) {
            $("detail-empty").hidden = false;
            $("challenge-detail").hidden = true;
            return;
        }

        let activeMonth = months.find((month) => month.month === selectedMonth);
        if (!activeMonth) {
            activeMonth = months[0];
            selectedMonth = activeMonth.month;
        }

        $("detail-empty").hidden = true;
        $("challenge-detail").hidden = false;

        const opponentName = detail.opponent.displayName;
        const myName = (currentUser && ((currentUser.fullName || "").trim() || (currentUser.userName || "").trim())) || "Tu";

        const meAvatar = $("me-avatar");
        meAvatar.innerHTML = avatarContent(myName, pictureUrlFor(currentUser, true));
        wireAvatarImages(meAvatar);
        $("me-name").textContent = "Tu";
        const opponentAvatar = $("opponent-avatar");
        opponentAvatar.innerHTML = avatarContent(opponentName, pictureUrlFor(detail.opponent, false));
        wireAvatarImages(opponentAvatar);
        $("opponent-name").textContent = opponentName;
        $("opponent-name").title = opponentName;

        $("selected-month-label").textContent =
            `${formatMonth(activeMonth.month)}${activeMonth.isCurrent ? " · In corso" : ""}`;

        const statusEl = $("duel-status");
        const winnerBanner = $("winner-banner");
        let statusText;
        let statusClass;
        let bannerText;
        let bannerClass;

        if (activeMonth.winner === "tie") {
            statusText = "Parità";
            statusClass = "is-tie";
            bannerText = activeMonth.isCurrent ? "Siete in parità" : "Nessun vincitore";
            bannerClass = "is-tie";
        } else if (activeMonth.winner === "me") {
            statusText = activeMonth.isCurrent ? "Stai vincendo" : "Hai vinto";
            statusClass = "is-winning";
            bannerText = activeMonth.isCurrent ? "Sei in vantaggio" : "Vincitore: Tu";
            bannerClass = "is-winning";
        } else {
            statusText = activeMonth.isCurrent ? "Sei in svantaggio" : `Ha vinto ${opponentName}`;
            statusClass = "is-losing";
            bannerText = activeMonth.isCurrent
                ? `${opponentName} è in vantaggio`
                : `Vincitore: ${opponentName}`;
            bannerClass = "is-losing";
        }

        statusEl.textContent = statusText;
        statusEl.className = `duel-status ${statusClass}`;
        winnerBanner.textContent = bannerText;
        winnerBanner.className = `winner-banner ${bannerClass}`;

        const meMinutes = Number(activeMonth.me.minutes) || 0;
        const opponentMinutes = Number(activeMonth.opponentStats.minutes) || 0;
        const difference = Math.abs(meMinutes - opponentMinutes);

        $("me-total").textContent = formatDuration(meMinutes);
        $("opp-total").textContent = formatDuration(opponentMinutes);
        $("opp-score-name").textContent = opponentName;

        if (difference < 0.05) {
            if (activeMonth.winner === "tie") {
                $("margin-label").textContent = "Stesso tempo di studio";
            } else {
                const leader = activeMonth.winner === "me" ? "Tu" : opponentName;
                $("margin-label").textContent = `Vantaggio minimo per ${leader}`;
            }
        } else {
            const leader = meMinutes > opponentMinutes ? "Tu" : opponentName;
            $("margin-label").textContent = `+${formatDuration(difference)} per ${leader}`;
        }

        const total = meMinutes + opponentMinutes;
        const mePercent = total > 0 ? (meMinutes / total) * 100 : 50;
        const opponentPercent = total > 0 ? (opponentMinutes / total) * 100 : 50;
        $("duel-bar-me").style.width = `${mePercent}%`;
        $("duel-bar-opp").style.width = `${opponentPercent}%`;

        $("comparison-sub").textContent =
            `${formatMonth(activeMonth.month)} — ${activeMonth.isCurrent ? "mese in corso" : "risultato archiviato"}`;

        const rows = [
            metricRow("Tempo di studio", meMinutes, opponentMinutes, formatDuration),
            metricRow("Sessioni", activeMonth.me.sessions, activeMonth.opponentStats.sessions, (v) => String(Math.round(Number(v) || 0))),
            metricRow("Giorni attivi", activeMonth.me.activeDays, activeMonth.opponentStats.activeDays, (v) => String(Math.round(Number(v) || 0))),
            metricRow("Sessione più lunga", activeMonth.me.longestSessionMinutes, activeMonth.opponentStats.longestSessionMinutes, formatDuration),
            metricRow("Media sessione", activeMonth.me.averageSessionMinutes, activeMonth.opponentStats.averageSessionMinutes, formatDuration),
        ];
        $("metrics-table").innerHTML = rows.join("");

        $("history-list").innerHTML = months
            .map((month) => {
                const active = month.month === activeMonth.month;
                let winnerLabel;
                let winnerClass = "";

                if (month.isCurrent) {
                    if (month.winner === "me") {
                        winnerLabel = "In corso · avanti";
                        winnerClass = "is-me";
                    } else if (month.winner === "opponent") {
                        winnerLabel = "In corso · dietro";
                        winnerClass = "is-opponent";
                    } else {
                        winnerLabel = "In corso";
                    }
                } else if (month.winner === "me") {
                    winnerLabel = "Vincitore: Tu";
                    winnerClass = "is-me";
                } else if (month.winner === "opponent") {
                    winnerLabel = `Vincitore: ${opponentName}`;
                    winnerClass = "is-opponent";
                } else {
                    winnerLabel = "Parità";
                }

                return `
                    <button type="button" class="history-row ${active ? "is-active" : ""}"
                        data-month="${escapeHtml(month.month)}" aria-pressed="${active ? "true" : "false"}">
                        <span class="history-month">
                            ${escapeHtml(formatMonth(month.month))}
                            ${month.isCurrent ? '<span class="history-current-tag">In corso</span>' : ""}
                        </span>
                        <span class="history-score">Tu <strong>${escapeHtml(formatDuration(month.me.minutes))}</strong></span>
                        <span class="history-score">${escapeHtml(opponentName)} <strong>${escapeHtml(formatDuration(month.opponentStats.minutes))}</strong></span>
                        <span class="history-winner ${winnerClass}">${escapeHtml(winnerLabel)}</span>
                    </button>`;
            })
            .join("");
    }

    async function selectChallenge(id) {
        selectedChallengeId = id;
        selectedMonth = null;
        renderSidebar();
        updateUrl();

        const sequence = ++detailSequence;
        try {
            const response = await fetch(`competition/challenges/${id}`);
            if (sequence !== detailSequence) return;

            if (response.status === 404) {
                selectedChallengeId = null;
                detail = null;
                renderSidebar();
                renderDetail();
                return;
            }
            if (response.status === 401) {
                throw new Error("Sessione scaduta. Ricarica la pagina o effettua nuovamente l'accesso.");
            }
            if (!response.ok) {
                throw new Error(`HTTP ${response.status}`);
            }

            const data = await response.json();
            if (sequence !== detailSequence) return;
            detail = data;
            selectedMonth = detail.currentMonth;
            renderDetail();
        } catch (error) {
            if (sequence !== detailSequence) return;
            console.error(error);
            showError("Impossibile caricare la sfida. Riprova tra qualche istante.");
        }
    }

    async function applyOverview(data, selectId) {
        overview = data;
        if (selectId !== undefined && selectId !== null) {
            selectedChallengeId = selectId;
        } else if (selectedChallengeId === null) {
            const params = new URLSearchParams(window.location.search);
            const requestedId = Number(params.get("challenge"));
            if (Number.isInteger(requestedId) && requestedId > 0) {
                selectedChallengeId = requestedId;
            }
        }

        const challenges = Array.isArray(overview.challenges) ? overview.challenges : [];
        if (!challenges.some((challenge) => challenge.id === selectedChallengeId)) {
            selectedChallengeId = challenges.length > 0 ? challenges[0].id : null;
        }

        renderSidebar();
        if (selectedChallengeId !== null) {
            await selectChallenge(selectedChallengeId);
        } else {
            updateUrl();
            detail = null;
            renderDetail();
        }
    }

    async function refreshOverview(selectId) {
        const data = await fetchOverview();
        await applyOverview(data, selectId);
    }

    async function loadPage() {
        $("error").hidden = true;
        $("app").hidden = true;
        $("loading").hidden = false;

        try {
            if (window.PianoStudio && window.PianoStudio.syncExcludedStatsSlots) {
                await window.PianoStudio.syncExcludedStatsSlots();
            }

            if (!currentUser) {
                const userResponse = await fetch("user");
                if (userResponse.ok) {
                    currentUser = await userResponse.json();
                    renderUser(currentUser);
                }
            }

            const data = await fetchOverview();
            $("loading").hidden = true;
            $("app").hidden = false;
            await applyOverview(data);
        } catch (error) {
            console.error(error);
            showError("Impossibile caricare la competizione. Riprova tra qualche istante.");
        }
    }

    function renderUserPicker(query) {
        const users = overview && Array.isArray(overview.users) ? overview.users : [];
        const normalizedQuery = String(query || "").trim().toLowerCase();
        const filtered = users.filter((user) => {
            if (!normalizedQuery) return true;
            return user.displayName.toLowerCase().includes(normalizedQuery) ||
                user.id.toLowerCase().includes(normalizedQuery);
        });

        const list = $("user-picker-list");
        if (filtered.length === 0) {
            list.innerHTML = "";
            $("user-picker-empty").hidden = false;
            $("user-picker-empty").textContent = users.length === 0
                ? "Nessun altro utente disponibile da sfidare."
                : "Nessun utente corrisponde alla ricerca.";
            return;
        }

        $("user-picker-empty").hidden = true;
        const challengedIds = new Set(
            ((overview && overview.challenges) || []).map((challenge) => challenge.opponent.id)
        );

        list.innerHTML = filtered
            .map((user) => {
                const alreadyChallenged = challengedIds.has(user.id);
                const picture = pictureUrlFor(user, false);
                return `
                    <button type="button" class="user-picker-item" data-user-id="${escapeHtml(user.id)}" role="listitem">
                        ${avatarMarkup(user.displayName, picture, "challenge-avatar")}
                        <span class="user-picker-name">${escapeHtml(user.displayName)}</span>
                        <span class="user-picker-action">${alreadyChallenged ? "Apri" : "Sfida"}</span>
                    </button>`;
            })
            .join("");
        wireAvatarImages(list);
    }

    function openChallengeModal() {
        $("modal-error").hidden = true;
        $("user-search").value = "";
        renderUserPicker("");
        $("challenge-modal").hidden = false;
        document.body.style.overflow = "hidden";
        setTimeout(() => {
            $("user-search").focus();
        }, 30);
    }

    function closeChallengeModal() {
        const modal = $("challenge-modal");
        if (modal.hidden) return;
        modal.hidden = true;
        document.body.style.overflow = "";
    }

    async function createChallenge(opponentId) {
        if (creatingChallenge) return;
        creatingChallenge = true;
        $("modal-error").hidden = true;
        $("user-picker-list").querySelectorAll("button").forEach((button) => {
            button.disabled = true;
        });

        let challengeId = null;
        try {
            const response = await fetch("competition/challenges", {
                method: "POST",
                headers: {
                    "Content-Type": "application/json",
                },
                body: JSON.stringify({ opponentId }),
            });

            if (response.status === 401) {
                throw new Error("Sessione scaduta.");
            }
            if (response.status === 404) {
                throw new Error("Utente non trovato.");
            }
            if (!response.ok) {
                throw new Error(`HTTP ${response.status}`);
            }

            const data = await response.json();
            challengeId = data.id;
        } catch (error) {
            console.error(error);
            $("modal-error").textContent = error && error.message === "Utente non trovato."
                ? "L'utente selezionato non è più disponibile."
                : "Impossibile avviare la sfida. Riprova.";
            $("modal-error").hidden = false;
            $("user-picker-list").querySelectorAll("button").forEach((button) => {
                button.disabled = false;
            });
            return;
        } finally {
            creatingChallenge = false;
        }

        closeChallengeModal();
        try {
            $("loading").hidden = true;
            await refreshOverview(challengeId);
        } catch (error) {
            console.error(error);
            showError("Impossibile aggiornare la competizione. Riprova tra qualche istante.");
        }
    }

    async function abandonChallenge(challengeId, opponentName) {
        if (abandoningChallenge || !Number.isInteger(challengeId)) return;
        if (!window.confirm(`Abbandonare la sfida con ${opponentName}? La sfida in corso verrà chiusa.`)) {
            return;
        }

        abandoningChallenge = true;
        const buttons = document.querySelectorAll(".challenge-abandon-btn");
        buttons.forEach((button) => {
            button.disabled = true;
        });

        let abandoned = false;
        try {
            const response = await fetch(`competition/challenges/${challengeId}/abandon`, {
                method: "POST",
            });
            if (response.status === 401) {
                throw new Error("Sessione scaduta.");
            }
            if (response.status === 404) {
                abandoned = true;
            } else if (!response.ok) {
                throw new Error(`HTTP ${response.status}`);
            } else {
                abandoned = true;
            }
        } catch (error) {
            console.error(error);
            alert("Impossibile abbandonare la sfida. Riprova.");
            return;
        } finally {
            abandoningChallenge = false;
            buttons.forEach((button) => {
                button.disabled = false;
            });
        }

        if (!abandoned) return;

        if (selectedChallengeId === challengeId) {
            selectedChallengeId = null;
            selectedMonth = null;
            detail = null;
            updateUrl();
            renderDetail();
        }
        renderSidebar();

        try {
            const data = await fetchOverview();
            await applyOverview(data);
        } catch (error) {
            console.error(error);
            showError("Sfida abbandonata, ma non è stato possibile aggiornare l'elenco. Ricarica la pagina.");
        }
    }

    function setupEvents() {
        $("new-challenge-btn").addEventListener("click", openChallengeModal);
        $("detail-empty-new").addEventListener("click", openChallengeModal);
        $("challenge-modal-close").addEventListener("click", closeChallengeModal);
        $("challenge-modal").addEventListener("click", (event) => {
            if (event.target === $("challenge-modal")) closeChallengeModal();
        });

        $("user-search").addEventListener("input", (event) => {
            renderUserPicker(event.target.value);
        });

        $("user-picker-list").addEventListener("click", (event) => {
            const button = event.target.closest(".user-picker-item");
            if (!button || button.disabled) return;
            createChallenge(button.dataset.userId);
        });

        $("challenge-list").addEventListener("click", (event) => {
            const abandonButton = event.target.closest(".challenge-abandon-btn");
            if (abandonButton) {
                if (abandonButton.disabled) return;
                const id = Number(abandonButton.dataset.challengeId);
                if (!Number.isInteger(id)) return;
                const challenges = overview && Array.isArray(overview.challenges) ? overview.challenges : [];
                const challenge = challenges.find((item) => item.id === id);
                const opponentName = challenge && challenge.opponent
                    ? challenge.opponent.displayName
                    : "questo utente";
                abandonChallenge(id, opponentName);
                return;
            }

            const button = event.target.closest(".challenge-item");
            if (!button) return;
            const id = Number(button.dataset.challengeId);
            if (!Number.isInteger(id)) return;
            selectChallenge(id);
        });

        $("history-list").addEventListener("click", (event) => {
            const row = event.target.closest(".history-row");
            if (!row) return;
            selectedMonth = row.dataset.month;
            renderDetail();
        });

        $("retry-btn").addEventListener("click", () => loadPage());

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

        document.addEventListener("keydown", (event) => {
            if (event.key === "Escape") {
                closeChallengeModal();
            }
        });
    }

    document.addEventListener("DOMContentLoaded", () => {
        updateClock();
        setInterval(updateClock, 1000);
        setupEvents();
        loadPage();
    });
})();
